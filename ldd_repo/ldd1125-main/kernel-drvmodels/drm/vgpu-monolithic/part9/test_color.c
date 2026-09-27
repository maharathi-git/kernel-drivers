/*
 * VGPU-2000 Part 9: Color Management (Gamma LUT) Test
 *
 * Exercises gamma LUT color management via the atomic API:
 *
 *   Test 1: Gamma LUT Property -- verify CRTC has GAMMA_LUT property
 *   Test 2: Gamma LUT Size -- verify GAMMA_LUT_SIZE == 256
 *   Test 3: Set Linear Gamma -- identity/linear LUT via atomic commit
 *   Test 4: Set Custom Gamma -- inverted gamma LUT via atomic commit
 *   Test 5: Set Mode + Gamma -- combine modesetting + gamma in one commit
 *   Test 6: Remove Gamma -- set GAMMA_LUT to 0 (null blob)
 *   Test 7: Readback Gamma -- verify blob contents match after set
 *
 * Build: gcc -Wall -o test_color test_color.c -ldrm -I/usr/include/libdrm
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <stdint.h>
#include <sys/mman.h>
#include <sys/ioctl.h>

#include <drm_fourcc.h>
#include <xf86drm.h>
#include <xf86drmMode.h>

static int pass_count, fail_count;

#define TEST_PASS(msg, ...) do { \
	pass_count++; \
	printf("  PASS: " msg "\n", ##__VA_ARGS__); \
} while (0)

#define TEST_FAIL(msg, ...) do { \
	fail_count++; \
	printf("  FAIL: " msg "\n", ##__VA_ARGS__); \
} while (0)

#define GAMMA_LUT_SIZE 256

static int find_vgpu_fd(void)
{
	int fd;
	char path[64];
	drmVersionPtr ver;

	for (int i = 0; i < 10; i++) {
		snprintf(path, sizeof(path), "/dev/dri/card%d", i);
		fd = open(path, O_RDWR);
		if (fd < 0)
			continue;
		ver = drmGetVersion(fd);
		if (ver && strcmp(ver->name, "vgpu") == 0) {
			printf("[*] Found VGPU at %s\n", path);
			drmFreeVersion(ver);
			return fd;
		}
		if (ver)
			drmFreeVersion(ver);
		close(fd);
	}
	return -1;
}

/*
 * get_prop_id -- find a property by name on a given object
 * Returns property ID or 0 if not found.
 */
static uint32_t get_prop_id(int fd, uint32_t obj_id, uint32_t obj_type,
			    const char *name)
{
	drmModeObjectPropertiesPtr props;
	uint32_t prop_id = 0;

	props = drmModeObjectGetProperties(fd, obj_id, obj_type);
	if (!props)
		return 0;

	for (uint32_t i = 0; i < props->count_props; i++) {
		drmModePropertyPtr prop = drmModeGetProperty(fd, props->props[i]);
		if (!prop)
			continue;
		if (strcmp(prop->name, name) == 0) {
			prop_id = prop->prop_id;
			drmModeFreeProperty(prop);
			break;
		}
		drmModeFreeProperty(prop);
	}

	drmModeFreeObjectProperties(props);
	return prop_id;
}

/*
 * get_prop_value -- get current value of a property on a given object
 */
static int get_prop_value(int fd, uint32_t obj_id, uint32_t obj_type,
			  const char *name, uint64_t *value)
{
	drmModeObjectPropertiesPtr props;
	int found = -1;

	props = drmModeObjectGetProperties(fd, obj_id, obj_type);
	if (!props)
		return -1;

	for (uint32_t i = 0; i < props->count_props; i++) {
		drmModePropertyPtr prop = drmModeGetProperty(fd, props->props[i]);
		if (!prop)
			continue;
		if (strcmp(prop->name, name) == 0) {
			*value = props->prop_values[i];
			found = 0;
			drmModeFreeProperty(prop);
			break;
		}
		drmModeFreeProperty(prop);
	}

	drmModeFreeObjectProperties(props);
	return found;
}

/*
 * find_crtc_conn -- find first connected connector and its CRTC
 */
static int find_crtc_conn(int fd, uint32_t *crtc_id, uint32_t *conn_id,
			  drmModeModeInfoPtr *mode_out,
			  drmModeConnectorPtr *conn_out)
{
	drmModeResPtr res = drmModeGetResources(fd);
	if (!res)
		return -1;

	for (int i = 0; i < res->count_connectors; i++) {
		drmModeConnectorPtr c = drmModeGetConnector(fd, res->connectors[i]);
		if (!c)
			continue;
		if (c->connection == DRM_MODE_CONNECTED && c->count_modes > 0) {
			*conn_id = c->connector_id;
			*crtc_id = res->crtcs[0];
			*mode_out = &c->modes[0];
			*conn_out = c;
			drmModeFreeResources(res);
			return 0;
		}
		drmModeFreeConnector(c);
	}
	drmModeFreeResources(res);
	return -1;
}

/*
 * create_dumb_fb -- create a dumb buffer and framebuffer
 */
static int create_dumb_fb(int fd, uint32_t w, uint32_t h, uint32_t *fb_id,
			  uint32_t *handle)
{
	struct drm_mode_create_dumb create = {0};
	int ret;

	create.width  = w;
	create.height = h;
	create.bpp    = 32;

	ret = drmIoctl(fd, DRM_IOCTL_MODE_CREATE_DUMB, &create);
	if (ret < 0)
		return -1;

	*handle = create.handle;

	ret = drmModeAddFB(fd, w, h, 24, 32, create.pitch, create.handle, fb_id);
	if (ret < 0) {
		struct drm_mode_destroy_dumb d = { .handle = create.handle };
		drmIoctl(fd, DRM_IOCTL_MODE_DESTROY_DUMB, &d);
		return -1;
	}

	return 0;
}

static void destroy_dumb_fb(int fd, uint32_t fb_id, uint32_t handle)
{
	struct drm_mode_destroy_dumb d = { .handle = handle };
	if (fb_id)
		drmModeRmFB(fd, fb_id);
	drmIoctl(fd, DRM_IOCTL_MODE_DESTROY_DUMB, &d);
}

/* ---- Test 1: Gamma LUT Property ---- */
static void test_gamma_lut_property(int fd, uint32_t crtc_id)
{
	uint32_t prop_id;

	printf("\n--- Test 1: Gamma LUT Property ---\n");

	prop_id = get_prop_id(fd, crtc_id, DRM_MODE_OBJECT_CRTC, "GAMMA_LUT");
	if (prop_id > 0)
		TEST_PASS("CRTC has GAMMA_LUT property (ID=%u)", prop_id);
	else
		TEST_FAIL("CRTC missing GAMMA_LUT property");
}

/* ---- Test 2: Gamma LUT Size ---- */
static void test_gamma_lut_size(int fd, uint32_t crtc_id)
{
	uint64_t value = 0;
	int ret;

	printf("\n--- Test 2: Gamma LUT Size ---\n");

	ret = get_prop_value(fd, crtc_id, DRM_MODE_OBJECT_CRTC,
			     "GAMMA_LUT_SIZE", &value);
	if (ret < 0) {
		TEST_FAIL("CRTC missing GAMMA_LUT_SIZE property");
		return;
	}

	printf("  GAMMA_LUT_SIZE = %llu\n", (unsigned long long)value);

	if (value == GAMMA_LUT_SIZE)
		TEST_PASS("GAMMA_LUT_SIZE == %d", GAMMA_LUT_SIZE);
	else
		TEST_FAIL("GAMMA_LUT_SIZE = %llu (expected %d)",
			  (unsigned long long)value, GAMMA_LUT_SIZE);
}

/* ---- Test 3: Set Linear Gamma ---- */
static void test_linear_gamma(int fd, uint32_t crtc_id)
{
	struct drm_color_lut lut[GAMMA_LUT_SIZE];
	uint32_t blob_id = 0;
	uint32_t gamma_prop;
	drmModeAtomicReqPtr req;
	int ret;

	printf("\n--- Test 3: Set Linear Gamma ---\n");

	gamma_prop = get_prop_id(fd, crtc_id, DRM_MODE_OBJECT_CRTC, "GAMMA_LUT");
	if (!gamma_prop) {
		TEST_FAIL("GAMMA_LUT property not found");
		return;
	}

	/* Build identity/linear LUT: entry[i] = i << 8 */
	for (int i = 0; i < GAMMA_LUT_SIZE; i++) {
		lut[i].red   = i << 8;
		lut[i].green = i << 8;
		lut[i].blue  = i << 8;
		lut[i].reserved = 0;
	}

	ret = drmModeCreatePropertyBlob(fd, lut, sizeof(lut), &blob_id);
	if (ret < 0) {
		TEST_FAIL("drmModeCreatePropertyBlob failed: %s", strerror(errno));
		return;
	}
	printf("  Created linear gamma blob ID=%u\n", blob_id);

	req = drmModeAtomicAlloc();
	if (!req) {
		TEST_FAIL("drmModeAtomicAlloc failed");
		drmModeDestroyPropertyBlob(fd, blob_id);
		return;
	}

	drmModeAtomicAddProperty(req, crtc_id, gamma_prop, blob_id);

	ret = drmModeAtomicCommit(fd, req, DRM_MODE_ATOMIC_TEST_ONLY, NULL);
	if (ret == 0)
		TEST_PASS("Linear gamma TEST_ONLY commit accepted");
	else
		TEST_FAIL("Linear gamma TEST_ONLY rejected: %s", strerror(errno));

	ret = drmModeAtomicCommit(fd, req, DRM_MODE_ATOMIC_ALLOW_MODESET, NULL);
	if (ret == 0)
		TEST_PASS("Linear gamma commit succeeded");
	else
		TEST_FAIL("Linear gamma commit failed: %s", strerror(errno));

	drmModeAtomicFree(req);
	drmModeDestroyPropertyBlob(fd, blob_id);
}

/* ---- Test 4: Set Custom Gamma (Inverted) ---- */
static void test_inverted_gamma(int fd, uint32_t crtc_id)
{
	struct drm_color_lut lut[GAMMA_LUT_SIZE];
	uint32_t blob_id = 0;
	uint32_t gamma_prop;
	drmModeAtomicReqPtr req;
	int ret;

	printf("\n--- Test 4: Set Custom Gamma (Inverted) ---\n");

	gamma_prop = get_prop_id(fd, crtc_id, DRM_MODE_OBJECT_CRTC, "GAMMA_LUT");
	if (!gamma_prop) {
		TEST_FAIL("GAMMA_LUT property not found");
		return;
	}

	/* Build inverted LUT: entry[i] = (255 - i) << 8 */
	for (int i = 0; i < GAMMA_LUT_SIZE; i++) {
		lut[i].red   = (255 - i) << 8;
		lut[i].green = (255 - i) << 8;
		lut[i].blue  = (255 - i) << 8;
		lut[i].reserved = 0;
	}

	ret = drmModeCreatePropertyBlob(fd, lut, sizeof(lut), &blob_id);
	if (ret < 0) {
		TEST_FAIL("drmModeCreatePropertyBlob failed: %s", strerror(errno));
		return;
	}
	printf("  Created inverted gamma blob ID=%u\n", blob_id);

	req = drmModeAtomicAlloc();
	if (!req) {
		TEST_FAIL("drmModeAtomicAlloc failed");
		drmModeDestroyPropertyBlob(fd, blob_id);
		return;
	}

	drmModeAtomicAddProperty(req, crtc_id, gamma_prop, blob_id);

	ret = drmModeAtomicCommit(fd, req, DRM_MODE_ATOMIC_ALLOW_MODESET, NULL);
	if (ret == 0)
		TEST_PASS("Inverted gamma commit succeeded");
	else
		TEST_FAIL("Inverted gamma commit failed: %s", strerror(errno));

	drmModeAtomicFree(req);
	drmModeDestroyPropertyBlob(fd, blob_id);
}

/* ---- Test 5: Set Mode + Gamma ---- */
static void test_mode_plus_gamma(int fd, uint32_t crtc_id, uint32_t conn_id,
				 drmModeModeInfoPtr mode)
{
	struct drm_color_lut lut[GAMMA_LUT_SIZE];
	uint32_t blob_id = 0, mode_blob = 0, fb_id = 0, handle = 0;
	uint32_t gamma_prop, active_prop, mode_prop, crtc_prop;
	uint32_t conn_crtc_prop;
	drmModeAtomicReqPtr req;
	drmModeResPtr res;
	uint32_t plane_id = 0;
	uint32_t plane_fb_prop, plane_crtc_prop;
	uint32_t plane_src_x, plane_src_y, plane_src_w, plane_src_h;
	uint32_t plane_crtc_x, plane_crtc_y, plane_crtc_w, plane_crtc_h;
	int ret;

	printf("\n--- Test 5: Set Mode + Gamma ---\n");

	/* Get all needed property IDs */
	gamma_prop    = get_prop_id(fd, crtc_id, DRM_MODE_OBJECT_CRTC, "GAMMA_LUT");
	active_prop   = get_prop_id(fd, crtc_id, DRM_MODE_OBJECT_CRTC, "ACTIVE");
	mode_prop     = get_prop_id(fd, crtc_id, DRM_MODE_OBJECT_CRTC, "MODE_ID");
	conn_crtc_prop = get_prop_id(fd, conn_id, DRM_MODE_OBJECT_CONNECTOR, "CRTC_ID");

	if (!gamma_prop || !active_prop || !mode_prop || !conn_crtc_prop) {
		TEST_FAIL("Missing required properties");
		return;
	}

	/* Find primary plane */
	res = drmModeGetResources(fd);
	if (!res) {
		TEST_FAIL("drmModeGetResources failed");
		return;
	}

	{
		drmModePlaneResPtr planes = drmModeGetPlaneResources(fd);
		if (planes) {
			for (uint32_t i = 0; i < planes->count_planes; i++) {
				drmModePlanePtr p = drmModeGetPlane(fd, planes->planes[i]);
				if (!p) continue;
				uint64_t type_val = 0;
				get_prop_value(fd, p->plane_id, DRM_MODE_OBJECT_PLANE,
					       "type", &type_val);
				if (type_val == DRM_PLANE_TYPE_PRIMARY) {
					plane_id = p->plane_id;
					drmModeFreePlane(p);
					break;
				}
				drmModeFreePlane(p);
			}
			drmModeFreePlaneResources(planes);
		}
	}
	drmModeFreeResources(res);

	if (!plane_id) {
		TEST_FAIL("Primary plane not found");
		return;
	}

	plane_fb_prop   = get_prop_id(fd, plane_id, DRM_MODE_OBJECT_PLANE, "FB_ID");
	plane_crtc_prop = get_prop_id(fd, plane_id, DRM_MODE_OBJECT_PLANE, "CRTC_ID");
	plane_src_x     = get_prop_id(fd, plane_id, DRM_MODE_OBJECT_PLANE, "SRC_X");
	plane_src_y     = get_prop_id(fd, plane_id, DRM_MODE_OBJECT_PLANE, "SRC_Y");
	plane_src_w     = get_prop_id(fd, plane_id, DRM_MODE_OBJECT_PLANE, "SRC_W");
	plane_src_h     = get_prop_id(fd, plane_id, DRM_MODE_OBJECT_PLANE, "SRC_H");
	plane_crtc_x    = get_prop_id(fd, plane_id, DRM_MODE_OBJECT_PLANE, "CRTC_X");
	plane_crtc_y    = get_prop_id(fd, plane_id, DRM_MODE_OBJECT_PLANE, "CRTC_Y");
	plane_crtc_w    = get_prop_id(fd, plane_id, DRM_MODE_OBJECT_PLANE, "CRTC_W");
	plane_crtc_h    = get_prop_id(fd, plane_id, DRM_MODE_OBJECT_PLANE, "CRTC_H");

	/* Create framebuffer */
	ret = create_dumb_fb(fd, mode->hdisplay, mode->vdisplay, &fb_id, &handle);
	if (ret < 0) {
		TEST_FAIL("create_dumb_fb failed");
		return;
	}

	/* Build linear LUT */
	for (int i = 0; i < GAMMA_LUT_SIZE; i++) {
		lut[i].red   = i << 8;
		lut[i].green = i << 8;
		lut[i].blue  = i << 8;
		lut[i].reserved = 0;
	}

	ret = drmModeCreatePropertyBlob(fd, lut, sizeof(lut), &blob_id);
	if (ret < 0) {
		TEST_FAIL("create gamma blob failed");
		destroy_dumb_fb(fd, fb_id, handle);
		return;
	}

	ret = drmModeCreatePropertyBlob(fd, mode, sizeof(*mode), &mode_blob);
	if (ret < 0) {
		TEST_FAIL("create mode blob failed");
		drmModeDestroyPropertyBlob(fd, blob_id);
		destroy_dumb_fb(fd, fb_id, handle);
		return;
	}

	/* Build atomic request: mode + gamma + plane */
	req = drmModeAtomicAlloc();
	if (!req) {
		TEST_FAIL("drmModeAtomicAlloc failed");
		drmModeDestroyPropertyBlob(fd, blob_id);
		drmModeDestroyPropertyBlob(fd, mode_blob);
		destroy_dumb_fb(fd, fb_id, handle);
		return;
	}

	/* CRTC properties */
	drmModeAtomicAddProperty(req, crtc_id, active_prop, 1);
	drmModeAtomicAddProperty(req, crtc_id, mode_prop, mode_blob);
	drmModeAtomicAddProperty(req, crtc_id, gamma_prop, blob_id);

	/* Connector */
	drmModeAtomicAddProperty(req, conn_id, conn_crtc_prop, crtc_id);

	/* Primary plane */
	drmModeAtomicAddProperty(req, plane_id, plane_fb_prop, fb_id);
	drmModeAtomicAddProperty(req, plane_id, plane_crtc_prop, crtc_id);
	drmModeAtomicAddProperty(req, plane_id, plane_src_x, 0);
	drmModeAtomicAddProperty(req, plane_id, plane_src_y, 0);
	drmModeAtomicAddProperty(req, plane_id, plane_src_w,
				 (uint64_t)mode->hdisplay << 16);
	drmModeAtomicAddProperty(req, plane_id, plane_src_h,
				 (uint64_t)mode->vdisplay << 16);
	drmModeAtomicAddProperty(req, plane_id, plane_crtc_x, 0);
	drmModeAtomicAddProperty(req, plane_id, plane_crtc_y, 0);
	drmModeAtomicAddProperty(req, plane_id, plane_crtc_w, mode->hdisplay);
	drmModeAtomicAddProperty(req, plane_id, plane_crtc_h, mode->vdisplay);

	ret = drmModeAtomicCommit(fd, req, DRM_MODE_ATOMIC_ALLOW_MODESET, NULL);
	if (ret == 0)
		TEST_PASS("Mode + gamma combined atomic commit succeeded");
	else
		TEST_FAIL("Mode + gamma commit failed: %s", strerror(errno));

	/* Disable the CRTC */
	drmModeAtomicFree(req);
	req = drmModeAtomicAlloc();
	if (req) {
		drmModeAtomicAddProperty(req, crtc_id, active_prop, 0);
		drmModeAtomicAddProperty(req, crtc_id, mode_prop, 0);
		drmModeAtomicAddProperty(req, conn_id, conn_crtc_prop, 0);
		drmModeAtomicAddProperty(req, plane_id, plane_fb_prop, 0);
		drmModeAtomicAddProperty(req, plane_id, plane_crtc_prop, 0);
		drmModeAtomicCommit(fd, req, DRM_MODE_ATOMIC_ALLOW_MODESET, NULL);
		drmModeAtomicFree(req);
	}

	drmModeDestroyPropertyBlob(fd, blob_id);
	drmModeDestroyPropertyBlob(fd, mode_blob);
	destroy_dumb_fb(fd, fb_id, handle);
}

/* ---- Test 6: Remove Gamma ---- */
static void test_remove_gamma(int fd, uint32_t crtc_id)
{
	uint32_t gamma_prop;
	drmModeAtomicReqPtr req;
	int ret;

	printf("\n--- Test 6: Remove Gamma ---\n");

	gamma_prop = get_prop_id(fd, crtc_id, DRM_MODE_OBJECT_CRTC, "GAMMA_LUT");
	if (!gamma_prop) {
		TEST_FAIL("GAMMA_LUT property not found");
		return;
	}

	req = drmModeAtomicAlloc();
	if (!req) {
		TEST_FAIL("drmModeAtomicAlloc failed");
		return;
	}

	/* Set GAMMA_LUT to 0 (null blob) to remove gamma correction */
	drmModeAtomicAddProperty(req, crtc_id, gamma_prop, 0);

	ret = drmModeAtomicCommit(fd, req, DRM_MODE_ATOMIC_ALLOW_MODESET, NULL);
	if (ret == 0)
		TEST_PASS("Remove gamma (GAMMA_LUT=0) succeeded");
	else
		TEST_FAIL("Remove gamma failed: %s", strerror(errno));

	drmModeAtomicFree(req);
}

/* ---- Test 7: Readback Gamma ---- */
static void test_readback_gamma(int fd, uint32_t crtc_id)
{
	struct drm_color_lut lut[GAMMA_LUT_SIZE];
	struct drm_color_lut *readback;
	uint32_t blob_id = 0;
	uint32_t gamma_prop;
	drmModeAtomicReqPtr req;
	drmModePropertyBlobPtr blob;
	uint64_t gamma_val = 0;
	int ret, mismatch = 0;

	printf("\n--- Test 7: Readback Gamma ---\n");

	gamma_prop = get_prop_id(fd, crtc_id, DRM_MODE_OBJECT_CRTC, "GAMMA_LUT");
	if (!gamma_prop) {
		TEST_FAIL("GAMMA_LUT property not found");
		return;
	}

	/* Build a distinctive LUT: ramp with offset */
	for (int i = 0; i < GAMMA_LUT_SIZE; i++) {
		lut[i].red   = ((i * 3) & 0xFF) << 8;
		lut[i].green = ((i * 5) & 0xFF) << 8;
		lut[i].blue  = ((i * 7) & 0xFF) << 8;
		lut[i].reserved = 0;
	}

	ret = drmModeCreatePropertyBlob(fd, lut, sizeof(lut), &blob_id);
	if (ret < 0) {
		TEST_FAIL("create gamma blob failed: %s", strerror(errno));
		return;
	}

	req = drmModeAtomicAlloc();
	if (!req) {
		TEST_FAIL("drmModeAtomicAlloc failed");
		drmModeDestroyPropertyBlob(fd, blob_id);
		return;
	}

	drmModeAtomicAddProperty(req, crtc_id, gamma_prop, blob_id);
	ret = drmModeAtomicCommit(fd, req, DRM_MODE_ATOMIC_ALLOW_MODESET, NULL);
	drmModeAtomicFree(req);

	if (ret < 0) {
		TEST_FAIL("set gamma for readback failed: %s", strerror(errno));
		drmModeDestroyPropertyBlob(fd, blob_id);
		return;
	}
	TEST_PASS("Gamma set for readback verification");

	/* Read back GAMMA_LUT property */
	ret = get_prop_value(fd, crtc_id, DRM_MODE_OBJECT_CRTC,
			     "GAMMA_LUT", &gamma_val);
	if (ret < 0 || gamma_val == 0) {
		TEST_FAIL("Could not read back GAMMA_LUT property value");
		drmModeDestroyPropertyBlob(fd, blob_id);
		return;
	}

	blob = drmModeGetPropertyBlob(fd, (uint32_t)gamma_val);
	if (!blob) {
		TEST_FAIL("drmModeGetPropertyBlob(%u) failed", (uint32_t)gamma_val);
		drmModeDestroyPropertyBlob(fd, blob_id);
		return;
	}

	if (blob->length != sizeof(lut)) {
		TEST_FAIL("Blob size mismatch: %u vs %zu",
			  blob->length, sizeof(lut));
		drmModeFreePropertyBlob(blob);
		drmModeDestroyPropertyBlob(fd, blob_id);
		return;
	}

	readback = (struct drm_color_lut *)blob->data;
	for (int i = 0; i < GAMMA_LUT_SIZE; i++) {
		if (readback[i].red != lut[i].red ||
		    readback[i].green != lut[i].green ||
		    readback[i].blue != lut[i].blue) {
			mismatch++;
			if (mismatch <= 3)
				printf("  Mismatch at [%d]: "
				       "set=(%u,%u,%u) got=(%u,%u,%u)\n",
				       i, lut[i].red, lut[i].green, lut[i].blue,
				       readback[i].red, readback[i].green,
				       readback[i].blue);
		}
	}

	if (mismatch == 0)
		TEST_PASS("Gamma LUT readback matches (%d entries verified)",
			  GAMMA_LUT_SIZE);
	else
		TEST_FAIL("Gamma LUT readback: %d/%d entries mismatched",
			  mismatch, GAMMA_LUT_SIZE);

	drmModeFreePropertyBlob(blob);
	drmModeDestroyPropertyBlob(fd, blob_id);
}

int main(void)
{
	int fd;
	uint32_t crtc_id = 0, conn_id = 0;
	drmModeModeInfoPtr mode = NULL;
	drmModeConnectorPtr conn = NULL;

	printf("=== VGPU-2000 Part 9: Color Management (Gamma LUT) Test ===\n");

	fd = find_vgpu_fd();
	if (fd < 0) {
		printf("FAIL: VGPU device not found\n");
		return 1;
	}

	drmSetMaster(fd);

	if (drmSetClientCap(fd, DRM_CLIENT_CAP_ATOMIC, 1) != 0) {
		printf("FAIL: Cannot set DRM_CLIENT_CAP_ATOMIC\n");
		close(fd);
		return 1;
	}

	if (drmSetClientCap(fd, DRM_CLIENT_CAP_UNIVERSAL_PLANES, 1) != 0) {
		printf("FAIL: Cannot set DRM_CLIENT_CAP_UNIVERSAL_PLANES\n");
		close(fd);
		return 1;
	}

	if (find_crtc_conn(fd, &crtc_id, &conn_id, &mode, &conn) < 0) {
		printf("FAIL: No connected connector found\n");
		close(fd);
		return 1;
	}

	printf("[*] CRTC=%u, Connector=%u, Mode=%s %dx%d@%dHz\n",
	       crtc_id, conn_id, mode->name,
	       mode->hdisplay, mode->vdisplay, mode->vrefresh);

	test_gamma_lut_property(fd, crtc_id);
	test_gamma_lut_size(fd, crtc_id);
	test_linear_gamma(fd, crtc_id);
	test_inverted_gamma(fd, crtc_id);
	test_mode_plus_gamma(fd, crtc_id, conn_id, mode);
	test_remove_gamma(fd, crtc_id);
	test_readback_gamma(fd, crtc_id);

	drmModeFreeConnector(conn);
	drmDropMaster(fd);
	close(fd);

	printf("\n=== Results: %d passed, %d failed ===\n",
	       pass_count, fail_count);
	printf("=== %s ===\n", fail_count == 0 ? "PASS" : "FAIL");
	return fail_count ? 1 : 0;
}
