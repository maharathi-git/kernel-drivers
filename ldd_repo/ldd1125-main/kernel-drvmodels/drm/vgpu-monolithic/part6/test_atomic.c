/*
 * VGPU-2000 Part 6: Atomic Modesetting Test
 *
 * Exercises the DRM atomic modesetting API:
 *
 *   Test 1: Atomic Capability   -- DRM_CLIENT_CAP_ATOMIC accepted
 *   Test 2: Property Discovery  -- enumerate CRTC/connector/plane properties
 *   Test 3: Atomic TEST_ONLY    -- validate config without committing
 *   Test 4: Atomic Commit       -- real modeset via atomic API
 *   Test 5: Atomic Disable      -- set ACTIVE=0 to disable display
 *   Test 6: Invalid Atomic      -- bad config rejected by TEST_ONLY
 *
 * Build: gcc -Wall -o test_atomic test_atomic.c -ldrm -I/usr/include/libdrm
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

/* ----------------------------------------------------------------
 * Helpers
 * ---------------------------------------------------------------- */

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
 * Look up a property ID by name on a given DRM object.
 * Returns 0 if not found.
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
 * Get current property value on an object.
 * Returns 0 on failure.
 */
static uint64_t get_prop_value(int fd, uint32_t obj_id, uint32_t obj_type,
			       uint32_t prop_id)
{
	drmModeObjectPropertiesPtr props;
	uint64_t value = 0;

	props = drmModeObjectGetProperties(fd, obj_id, obj_type);
	if (!props)
		return 0;

	for (uint32_t i = 0; i < props->count_props; i++) {
		if (props->props[i] == prop_id) {
			value = props->prop_values[i];
			break;
		}
	}

	drmModeFreeObjectProperties(props);
	return value;
}

/*
 * Find first connected connector, preferred mode, CRTC, and primary plane.
 */
struct atomic_setup {
	uint32_t conn_id;
	uint32_t crtc_id;
	uint32_t plane_id;
	drmModeModeInfo mode;
	drmModeConnectorPtr conn;
};

static int find_setup(int fd, struct atomic_setup *setup)
{
	drmModeResPtr res;
	drmModePlaneResPtr planes;

	memset(setup, 0, sizeof(*setup));

	res = drmModeGetResources(fd);
	if (!res)
		return -1;

	/* Find connected connector with modes */
	for (int i = 0; i < res->count_connectors; i++) {
		drmModeConnectorPtr c = drmModeGetConnector(fd, res->connectors[i]);
		if (!c)
			continue;
		if (c->connection == DRM_MODE_CONNECTED && c->count_modes > 0) {
			setup->conn_id = c->connector_id;
			setup->conn = c;
			setup->mode = c->modes[0];
			break;
		}
		drmModeFreeConnector(c);
	}

	if (!setup->conn_id) {
		drmModeFreeResources(res);
		return -1;
	}

	/* Use first CRTC */
	if (res->count_crtcs > 0)
		setup->crtc_id = res->crtcs[0];

	drmModeFreeResources(res);

	/* Find primary plane for the CRTC */
	planes = drmModeGetPlaneResources(fd);
	if (planes) {
		for (uint32_t i = 0; i < planes->count_planes; i++) {
			drmModePlanePtr p = drmModeGetPlane(fd, planes->planes[i]);
			if (!p)
				continue;
			/*
			 * Check plane type property; for simple_display_pipe
			 * there is typically one primary plane.
			 */
			uint32_t type_prop = get_prop_id(fd, p->plane_id,
					DRM_MODE_OBJECT_PLANE, "type");
			if (type_prop) {
				uint64_t type_val = get_prop_value(fd, p->plane_id,
						DRM_MODE_OBJECT_PLANE, type_prop);
				/* DRM_PLANE_TYPE_PRIMARY = 1 */
				if (type_val == DRM_PLANE_TYPE_PRIMARY) {
					setup->plane_id = p->plane_id;
					drmModeFreePlane(p);
					break;
				}
			}
			/* Fallback: use first plane */
			if (!setup->plane_id)
				setup->plane_id = p->plane_id;
			drmModeFreePlane(p);
		}
		drmModeFreePlaneResources(planes);
	}

	return (setup->crtc_id && setup->plane_id) ? 0 : -1;
}

/*
 * Create a dumb buffer and add a framebuffer.
 */
static int create_fb(int fd, uint32_t w, uint32_t h,
		     uint32_t *fb_id_out, uint32_t *handle_out)
{
	struct drm_mode_create_dumb create = {0};
	uint32_t handles[4] = {0}, pitches[4] = {0}, offsets[4] = {0};
	int ret;

	create.width = w;
	create.height = h;
	create.bpp = 32;

	ret = drmIoctl(fd, DRM_IOCTL_MODE_CREATE_DUMB, &create);
	if (ret < 0)
		return -1;

	handles[0] = create.handle;
	pitches[0] = create.pitch;

	ret = drmModeAddFB2(fd, w, h, DRM_FORMAT_XRGB8888,
			    handles, pitches, offsets, fb_id_out, 0);
	if (ret < 0) {
		struct drm_mode_destroy_dumb d = { .handle = create.handle };
		drmIoctl(fd, DRM_IOCTL_MODE_DESTROY_DUMB, &d);
		return -1;
	}

	if (handle_out)
		*handle_out = create.handle;
	return 0;
}

static void destroy_fb(int fd, uint32_t fb_id, uint32_t handle)
{
	struct drm_mode_destroy_dumb d = { .handle = handle };

	if (fb_id)
		drmModeRmFB(fd, fb_id);
	if (handle)
		drmIoctl(fd, DRM_IOCTL_MODE_DESTROY_DUMB, &d);
}

/* ================================================================
 * Test 1: Atomic Capability
 * ================================================================ */

static void test_atomic_cap(int fd)
{
	int ret;

	printf("\n--- Test 1: Atomic Capability ---\n");

	ret = drmSetClientCap(fd, DRM_CLIENT_CAP_ATOMIC, 1);
	if (ret == 0)
		TEST_PASS("DRM_CLIENT_CAP_ATOMIC accepted");
	else
		TEST_FAIL("DRM_CLIENT_CAP_ATOMIC failed: %s", strerror(errno));

	/* Also set universal planes (required for atomic) */
	ret = drmSetClientCap(fd, DRM_CLIENT_CAP_UNIVERSAL_PLANES, 1);
	if (ret == 0)
		TEST_PASS("DRM_CLIENT_CAP_UNIVERSAL_PLANES accepted");
	else
		TEST_FAIL("DRM_CLIENT_CAP_UNIVERSAL_PLANES failed: %s",
			  strerror(errno));
}

/* ================================================================
 * Test 2: Property Discovery
 * ================================================================ */

static void dump_object_props(int fd, uint32_t obj_id, uint32_t obj_type,
			      const char *label)
{
	drmModeObjectPropertiesPtr props;

	props = drmModeObjectGetProperties(fd, obj_id, obj_type);
	if (!props) {
		printf("    (no properties)\n");
		return;
	}

	printf("    %s (id=%u): %u properties\n", label, obj_id,
	       props->count_props);

	for (uint32_t i = 0; i < props->count_props; i++) {
		drmModePropertyPtr prop = drmModeGetProperty(fd, props->props[i]);
		if (!prop)
			continue;
		printf("      [%2u] %-20s id=%-4u value=%llu\n",
		       i, prop->name, prop->prop_id,
		       (unsigned long long)props->prop_values[i]);
		drmModeFreeProperty(prop);
	}

	drmModeFreeObjectProperties(props);
}

static void test_property_discovery(int fd)
{
	struct atomic_setup setup;
	int found_active = 0, found_mode_id = 0, found_crtc_id = 0;

	printf("\n--- Test 2: Property Discovery ---\n");

	if (find_setup(fd, &setup) < 0) {
		TEST_FAIL("No usable connector/CRTC/plane");
		return;
	}

	/* Dump CRTC properties */
	dump_object_props(fd, setup.crtc_id, DRM_MODE_OBJECT_CRTC, "CRTC");

	/* Dump connector properties */
	dump_object_props(fd, setup.conn_id, DRM_MODE_OBJECT_CONNECTOR,
			  "Connector");

	/* Dump plane properties */
	dump_object_props(fd, setup.plane_id, DRM_MODE_OBJECT_PLANE, "Plane");

	/* Verify key atomic properties exist */
	if (get_prop_id(fd, setup.crtc_id, DRM_MODE_OBJECT_CRTC, "ACTIVE")) {
		found_active = 1;
		TEST_PASS("CRTC has ACTIVE property");
	} else {
		TEST_FAIL("CRTC missing ACTIVE property");
	}

	if (get_prop_id(fd, setup.crtc_id, DRM_MODE_OBJECT_CRTC, "MODE_ID")) {
		found_mode_id = 1;
		TEST_PASS("CRTC has MODE_ID property");
	} else {
		TEST_FAIL("CRTC missing MODE_ID property");
	}

	if (get_prop_id(fd, setup.conn_id, DRM_MODE_OBJECT_CONNECTOR,
			"CRTC_ID")) {
		found_crtc_id = 1;
		TEST_PASS("Connector has CRTC_ID property");
	} else {
		TEST_FAIL("Connector missing CRTC_ID property");
	}

	/* Plane properties */
	if (get_prop_id(fd, setup.plane_id, DRM_MODE_OBJECT_PLANE, "FB_ID"))
		TEST_PASS("Plane has FB_ID property");
	else
		TEST_FAIL("Plane missing FB_ID property");

	if (get_prop_id(fd, setup.plane_id, DRM_MODE_OBJECT_PLANE, "CRTC_ID"))
		TEST_PASS("Plane has CRTC_ID property");
	else
		TEST_FAIL("Plane missing CRTC_ID property");

	if (get_prop_id(fd, setup.plane_id, DRM_MODE_OBJECT_PLANE, "type"))
		TEST_PASS("Plane has type property");
	else
		TEST_FAIL("Plane missing type property");

	(void)found_active;
	(void)found_mode_id;
	(void)found_crtc_id;

	if (setup.conn)
		drmModeFreeConnector(setup.conn);
}

/* ================================================================
 * Test 3: Atomic TEST_ONLY
 * ================================================================ */

static void test_atomic_test_only(int fd)
{
	struct atomic_setup setup;
	drmModeAtomicReqPtr req;
	uint32_t fb_id = 0, handle = 0, blob_id = 0;
	uint32_t active_prop, mode_prop, conn_crtc_prop;
	uint32_t plane_fb_prop, plane_crtc_prop;
	uint32_t src_x_prop, src_y_prop, src_w_prop, src_h_prop;
	uint32_t crtc_x_prop, crtc_y_prop, crtc_w_prop, crtc_h_prop;
	int ret;

	printf("\n--- Test 3: Atomic TEST_ONLY ---\n");

	if (find_setup(fd, &setup) < 0) {
		TEST_FAIL("No usable connector/CRTC/plane");
		return;
	}

	ret = create_fb(fd, setup.mode.hdisplay, setup.mode.vdisplay,
			&fb_id, &handle);
	if (ret < 0) {
		TEST_FAIL("create_fb failed");
		if (setup.conn) drmModeFreeConnector(setup.conn);
		return;
	}

	/* Create mode blob */
	ret = drmModeCreatePropertyBlob(fd, &setup.mode, sizeof(setup.mode),
					&blob_id);
	if (ret < 0) {
		TEST_FAIL("drmModeCreatePropertyBlob failed: %s",
			  strerror(errno));
		destroy_fb(fd, fb_id, handle);
		if (setup.conn) drmModeFreeConnector(setup.conn);
		return;
	}

	/* Get property IDs */
	active_prop    = get_prop_id(fd, setup.crtc_id,
				     DRM_MODE_OBJECT_CRTC, "ACTIVE");
	mode_prop      = get_prop_id(fd, setup.crtc_id,
				     DRM_MODE_OBJECT_CRTC, "MODE_ID");
	conn_crtc_prop = get_prop_id(fd, setup.conn_id,
				     DRM_MODE_OBJECT_CONNECTOR, "CRTC_ID");
	plane_fb_prop  = get_prop_id(fd, setup.plane_id,
				     DRM_MODE_OBJECT_PLANE, "FB_ID");
	plane_crtc_prop = get_prop_id(fd, setup.plane_id,
				      DRM_MODE_OBJECT_PLANE, "CRTC_ID");
	src_x_prop     = get_prop_id(fd, setup.plane_id,
				     DRM_MODE_OBJECT_PLANE, "SRC_X");
	src_y_prop     = get_prop_id(fd, setup.plane_id,
				     DRM_MODE_OBJECT_PLANE, "SRC_Y");
	src_w_prop     = get_prop_id(fd, setup.plane_id,
				     DRM_MODE_OBJECT_PLANE, "SRC_W");
	src_h_prop     = get_prop_id(fd, setup.plane_id,
				     DRM_MODE_OBJECT_PLANE, "SRC_H");
	crtc_x_prop    = get_prop_id(fd, setup.plane_id,
				     DRM_MODE_OBJECT_PLANE, "CRTC_X");
	crtc_y_prop    = get_prop_id(fd, setup.plane_id,
				     DRM_MODE_OBJECT_PLANE, "CRTC_Y");
	crtc_w_prop    = get_prop_id(fd, setup.plane_id,
				     DRM_MODE_OBJECT_PLANE, "CRTC_W");
	crtc_h_prop    = get_prop_id(fd, setup.plane_id,
				     DRM_MODE_OBJECT_PLANE, "CRTC_H");

	req = drmModeAtomicAlloc();
	if (!req) {
		TEST_FAIL("drmModeAtomicAlloc failed");
		goto cleanup;
	}

	/* CRTC: ACTIVE=1, MODE_ID=blob */
	drmModeAtomicAddProperty(req, setup.crtc_id, active_prop, 1);
	drmModeAtomicAddProperty(req, setup.crtc_id, mode_prop, blob_id);

	/* Connector: CRTC_ID */
	drmModeAtomicAddProperty(req, setup.conn_id, conn_crtc_prop,
				 setup.crtc_id);

	/* Plane: FB_ID, CRTC_ID, SRC rect, CRTC rect */
	drmModeAtomicAddProperty(req, setup.plane_id, plane_fb_prop, fb_id);
	drmModeAtomicAddProperty(req, setup.plane_id, plane_crtc_prop,
				 setup.crtc_id);
	/* SRC coords are in 16.16 fixed point */
	drmModeAtomicAddProperty(req, setup.plane_id, src_x_prop, 0);
	drmModeAtomicAddProperty(req, setup.plane_id, src_y_prop, 0);
	drmModeAtomicAddProperty(req, setup.plane_id, src_w_prop,
				 (uint64_t)setup.mode.hdisplay << 16);
	drmModeAtomicAddProperty(req, setup.plane_id, src_h_prop,
				 (uint64_t)setup.mode.vdisplay << 16);
	/* CRTC coords are integer pixels */
	drmModeAtomicAddProperty(req, setup.plane_id, crtc_x_prop, 0);
	drmModeAtomicAddProperty(req, setup.plane_id, crtc_y_prop, 0);
	drmModeAtomicAddProperty(req, setup.plane_id, crtc_w_prop,
				 setup.mode.hdisplay);
	drmModeAtomicAddProperty(req, setup.plane_id, crtc_h_prop,
				 setup.mode.vdisplay);

	/* TEST_ONLY commit */
	ret = drmModeAtomicCommit(fd, req,
				  DRM_MODE_ATOMIC_TEST_ONLY |
				  DRM_MODE_ATOMIC_ALLOW_MODESET, NULL);
	if (ret == 0)
		TEST_PASS("Atomic TEST_ONLY commit succeeded");
	else
		TEST_FAIL("Atomic TEST_ONLY commit failed: %s",
			  strerror(errno));

	drmModeAtomicFree(req);

cleanup:
	drmModeDestroyPropertyBlob(fd, blob_id);
	destroy_fb(fd, fb_id, handle);
	if (setup.conn)
		drmModeFreeConnector(setup.conn);
}

/* ================================================================
 * Test 4: Atomic Commit (real modeset)
 * ================================================================ */

static void test_atomic_commit(int fd)
{
	struct atomic_setup setup;
	drmModeAtomicReqPtr req;
	uint32_t fb_id = 0, handle = 0, blob_id = 0;
	drmModeCrtcPtr crtc_info;
	int ret;

	printf("\n--- Test 4: Atomic Commit ---\n");

	if (find_setup(fd, &setup) < 0) {
		TEST_FAIL("No usable connector/CRTC/plane");
		return;
	}

	ret = create_fb(fd, setup.mode.hdisplay, setup.mode.vdisplay,
			&fb_id, &handle);
	if (ret < 0) {
		TEST_FAIL("create_fb failed");
		if (setup.conn) drmModeFreeConnector(setup.conn);
		return;
	}

	ret = drmModeCreatePropertyBlob(fd, &setup.mode, sizeof(setup.mode),
					&blob_id);
	if (ret < 0) {
		TEST_FAIL("drmModeCreatePropertyBlob failed");
		destroy_fb(fd, fb_id, handle);
		if (setup.conn) drmModeFreeConnector(setup.conn);
		return;
	}

	req = drmModeAtomicAlloc();
	if (!req) {
		TEST_FAIL("drmModeAtomicAlloc failed");
		goto cleanup;
	}

	/* CRTC properties */
	drmModeAtomicAddProperty(req, setup.crtc_id,
		get_prop_id(fd, setup.crtc_id, DRM_MODE_OBJECT_CRTC, "ACTIVE"),
		1);
	drmModeAtomicAddProperty(req, setup.crtc_id,
		get_prop_id(fd, setup.crtc_id, DRM_MODE_OBJECT_CRTC, "MODE_ID"),
		blob_id);

	/* Connector */
	drmModeAtomicAddProperty(req, setup.conn_id,
		get_prop_id(fd, setup.conn_id, DRM_MODE_OBJECT_CONNECTOR,
			    "CRTC_ID"),
		setup.crtc_id);

	/* Plane */
	drmModeAtomicAddProperty(req, setup.plane_id,
		get_prop_id(fd, setup.plane_id, DRM_MODE_OBJECT_PLANE,
			    "FB_ID"),
		fb_id);
	drmModeAtomicAddProperty(req, setup.plane_id,
		get_prop_id(fd, setup.plane_id, DRM_MODE_OBJECT_PLANE,
			    "CRTC_ID"),
		setup.crtc_id);
	drmModeAtomicAddProperty(req, setup.plane_id,
		get_prop_id(fd, setup.plane_id, DRM_MODE_OBJECT_PLANE,
			    "SRC_X"), 0);
	drmModeAtomicAddProperty(req, setup.plane_id,
		get_prop_id(fd, setup.plane_id, DRM_MODE_OBJECT_PLANE,
			    "SRC_Y"), 0);
	drmModeAtomicAddProperty(req, setup.plane_id,
		get_prop_id(fd, setup.plane_id, DRM_MODE_OBJECT_PLANE,
			    "SRC_W"),
		(uint64_t)setup.mode.hdisplay << 16);
	drmModeAtomicAddProperty(req, setup.plane_id,
		get_prop_id(fd, setup.plane_id, DRM_MODE_OBJECT_PLANE,
			    "SRC_H"),
		(uint64_t)setup.mode.vdisplay << 16);
	drmModeAtomicAddProperty(req, setup.plane_id,
		get_prop_id(fd, setup.plane_id, DRM_MODE_OBJECT_PLANE,
			    "CRTC_X"), 0);
	drmModeAtomicAddProperty(req, setup.plane_id,
		get_prop_id(fd, setup.plane_id, DRM_MODE_OBJECT_PLANE,
			    "CRTC_Y"), 0);
	drmModeAtomicAddProperty(req, setup.plane_id,
		get_prop_id(fd, setup.plane_id, DRM_MODE_OBJECT_PLANE,
			    "CRTC_W"),
		setup.mode.hdisplay);
	drmModeAtomicAddProperty(req, setup.plane_id,
		get_prop_id(fd, setup.plane_id, DRM_MODE_OBJECT_PLANE,
			    "CRTC_H"),
		setup.mode.vdisplay);

	/* Real commit */
	ret = drmModeAtomicCommit(fd, req,
				  DRM_MODE_ATOMIC_ALLOW_MODESET, NULL);
	if (ret == 0)
		TEST_PASS("Atomic commit succeeded (modeset applied)");
	else
		TEST_FAIL("Atomic commit failed: %s", strerror(errno));

	drmModeAtomicFree(req);

	/* Verify CRTC is now active */
	crtc_info = drmModeGetCrtc(fd, setup.crtc_id);
	if (crtc_info) {
		if (crtc_info->mode_valid)
			TEST_PASS("CRTC active: %dx%d@%dHz",
				  crtc_info->mode.hdisplay,
				  crtc_info->mode.vdisplay,
				  crtc_info->mode.vrefresh);
		else
			TEST_FAIL("CRTC mode not valid after commit");

		if (crtc_info->buffer_id == fb_id)
			TEST_PASS("CRTC scanout FB matches (ID=%u)", fb_id);
		else
			printf("  INFO: CRTC FB=%u (expected %u)\n",
			       crtc_info->buffer_id, fb_id);
		drmModeFreeCrtc(crtc_info);
	}

cleanup:
	drmModeDestroyPropertyBlob(fd, blob_id);
	destroy_fb(fd, fb_id, handle);
	if (setup.conn)
		drmModeFreeConnector(setup.conn);
}

/* ================================================================
 * Test 5: Atomic Disable
 * ================================================================ */

static void test_atomic_disable(int fd)
{
	struct atomic_setup setup;
	drmModeAtomicReqPtr req;
	uint32_t fb_id = 0, handle = 0, blob_id = 0;
	drmModeCrtcPtr crtc_info;
	int ret;

	printf("\n--- Test 5: Atomic Disable ---\n");

	if (find_setup(fd, &setup) < 0) {
		TEST_FAIL("No usable connector/CRTC/plane");
		return;
	}

	/* First enable via atomic */
	ret = create_fb(fd, setup.mode.hdisplay, setup.mode.vdisplay,
			&fb_id, &handle);
	if (ret < 0) {
		TEST_FAIL("create_fb failed");
		if (setup.conn) drmModeFreeConnector(setup.conn);
		return;
	}

	ret = drmModeCreatePropertyBlob(fd, &setup.mode, sizeof(setup.mode),
					&blob_id);
	if (ret < 0) {
		TEST_FAIL("drmModeCreatePropertyBlob failed");
		destroy_fb(fd, fb_id, handle);
		if (setup.conn) drmModeFreeConnector(setup.conn);
		return;
	}

	/* Enable commit */
	req = drmModeAtomicAlloc();
	if (!req) {
		TEST_FAIL("drmModeAtomicAlloc failed");
		goto cleanup;
	}

	drmModeAtomicAddProperty(req, setup.crtc_id,
		get_prop_id(fd, setup.crtc_id, DRM_MODE_OBJECT_CRTC, "ACTIVE"),
		1);
	drmModeAtomicAddProperty(req, setup.crtc_id,
		get_prop_id(fd, setup.crtc_id, DRM_MODE_OBJECT_CRTC, "MODE_ID"),
		blob_id);
	drmModeAtomicAddProperty(req, setup.conn_id,
		get_prop_id(fd, setup.conn_id, DRM_MODE_OBJECT_CONNECTOR,
			    "CRTC_ID"),
		setup.crtc_id);
	drmModeAtomicAddProperty(req, setup.plane_id,
		get_prop_id(fd, setup.plane_id, DRM_MODE_OBJECT_PLANE,
			    "FB_ID"),
		fb_id);
	drmModeAtomicAddProperty(req, setup.plane_id,
		get_prop_id(fd, setup.plane_id, DRM_MODE_OBJECT_PLANE,
			    "CRTC_ID"),
		setup.crtc_id);
	drmModeAtomicAddProperty(req, setup.plane_id,
		get_prop_id(fd, setup.plane_id, DRM_MODE_OBJECT_PLANE,
			    "SRC_X"), 0);
	drmModeAtomicAddProperty(req, setup.plane_id,
		get_prop_id(fd, setup.plane_id, DRM_MODE_OBJECT_PLANE,
			    "SRC_Y"), 0);
	drmModeAtomicAddProperty(req, setup.plane_id,
		get_prop_id(fd, setup.plane_id, DRM_MODE_OBJECT_PLANE,
			    "SRC_W"),
		(uint64_t)setup.mode.hdisplay << 16);
	drmModeAtomicAddProperty(req, setup.plane_id,
		get_prop_id(fd, setup.plane_id, DRM_MODE_OBJECT_PLANE,
			    "SRC_H"),
		(uint64_t)setup.mode.vdisplay << 16);
	drmModeAtomicAddProperty(req, setup.plane_id,
		get_prop_id(fd, setup.plane_id, DRM_MODE_OBJECT_PLANE,
			    "CRTC_X"), 0);
	drmModeAtomicAddProperty(req, setup.plane_id,
		get_prop_id(fd, setup.plane_id, DRM_MODE_OBJECT_PLANE,
			    "CRTC_Y"), 0);
	drmModeAtomicAddProperty(req, setup.plane_id,
		get_prop_id(fd, setup.plane_id, DRM_MODE_OBJECT_PLANE,
			    "CRTC_W"),
		setup.mode.hdisplay);
	drmModeAtomicAddProperty(req, setup.plane_id,
		get_prop_id(fd, setup.plane_id, DRM_MODE_OBJECT_PLANE,
			    "CRTC_H"),
		setup.mode.vdisplay);

	ret = drmModeAtomicCommit(fd, req,
				  DRM_MODE_ATOMIC_ALLOW_MODESET, NULL);
	drmModeAtomicFree(req);

	if (ret < 0) {
		TEST_FAIL("Enable commit failed, cannot test disable");
		goto cleanup;
	}
	printf("  INFO: Display enabled for disable test\n");

	/* Now disable: ACTIVE=0, MODE_ID=0, plane FB_ID=0/CRTC_ID=0 */
	req = drmModeAtomicAlloc();
	if (!req) {
		TEST_FAIL("drmModeAtomicAlloc failed for disable");
		goto cleanup;
	}

	drmModeAtomicAddProperty(req, setup.crtc_id,
		get_prop_id(fd, setup.crtc_id, DRM_MODE_OBJECT_CRTC, "ACTIVE"),
		0);
	drmModeAtomicAddProperty(req, setup.crtc_id,
		get_prop_id(fd, setup.crtc_id, DRM_MODE_OBJECT_CRTC, "MODE_ID"),
		0);
	drmModeAtomicAddProperty(req, setup.conn_id,
		get_prop_id(fd, setup.conn_id, DRM_MODE_OBJECT_CONNECTOR,
			    "CRTC_ID"),
		0);
	drmModeAtomicAddProperty(req, setup.plane_id,
		get_prop_id(fd, setup.plane_id, DRM_MODE_OBJECT_PLANE,
			    "FB_ID"),
		0);
	drmModeAtomicAddProperty(req, setup.plane_id,
		get_prop_id(fd, setup.plane_id, DRM_MODE_OBJECT_PLANE,
			    "CRTC_ID"),
		0);

	ret = drmModeAtomicCommit(fd, req,
				  DRM_MODE_ATOMIC_ALLOW_MODESET, NULL);
	if (ret == 0)
		TEST_PASS("Atomic disable (ACTIVE=0) succeeded");
	else
		TEST_FAIL("Atomic disable failed: %s", strerror(errno));

	drmModeAtomicFree(req);

	/* Verify CRTC is disabled */
	crtc_info = drmModeGetCrtc(fd, setup.crtc_id);
	if (crtc_info) {
		if (!crtc_info->mode_valid)
			TEST_PASS("CRTC mode_valid=0 after disable");
		else
			TEST_FAIL("CRTC still has valid mode after disable");
		drmModeFreeCrtc(crtc_info);
	}

cleanup:
	drmModeDestroyPropertyBlob(fd, blob_id);
	destroy_fb(fd, fb_id, handle);
	if (setup.conn)
		drmModeFreeConnector(setup.conn);
}

/* ================================================================
 * Test 6: Invalid Atomic (TEST_ONLY rejects bad config)
 * ================================================================ */

static void test_atomic_invalid(int fd)
{
	struct atomic_setup setup;
	drmModeAtomicReqPtr req;
	uint32_t blob_id = 0;
	int ret;

	printf("\n--- Test 6: Invalid Atomic (TEST_ONLY rejection) ---\n");

	if (find_setup(fd, &setup) < 0) {
		TEST_FAIL("No usable connector/CRTC/plane");
		return;
	}

	ret = drmModeCreatePropertyBlob(fd, &setup.mode, sizeof(setup.mode),
					&blob_id);
	if (ret < 0) {
		TEST_FAIL("drmModeCreatePropertyBlob failed");
		if (setup.conn) drmModeFreeConnector(setup.conn);
		return;
	}

	req = drmModeAtomicAlloc();
	if (!req) {
		TEST_FAIL("drmModeAtomicAlloc failed");
		goto cleanup;
	}

	/*
	 * Set ACTIVE=1 with MODE_ID but use an invalid FB_ID (0xDEAD)
	 * on the plane.  The atomic check should reject this.
	 */
	drmModeAtomicAddProperty(req, setup.crtc_id,
		get_prop_id(fd, setup.crtc_id, DRM_MODE_OBJECT_CRTC, "ACTIVE"),
		1);
	drmModeAtomicAddProperty(req, setup.crtc_id,
		get_prop_id(fd, setup.crtc_id, DRM_MODE_OBJECT_CRTC, "MODE_ID"),
		blob_id);
	drmModeAtomicAddProperty(req, setup.conn_id,
		get_prop_id(fd, setup.conn_id, DRM_MODE_OBJECT_CONNECTOR,
			    "CRTC_ID"),
		setup.crtc_id);
	/* Invalid FB_ID */
	drmModeAtomicAddProperty(req, setup.plane_id,
		get_prop_id(fd, setup.plane_id, DRM_MODE_OBJECT_PLANE,
			    "FB_ID"),
		0xDEAD);
	drmModeAtomicAddProperty(req, setup.plane_id,
		get_prop_id(fd, setup.plane_id, DRM_MODE_OBJECT_PLANE,
			    "CRTC_ID"),
		setup.crtc_id);
	drmModeAtomicAddProperty(req, setup.plane_id,
		get_prop_id(fd, setup.plane_id, DRM_MODE_OBJECT_PLANE,
			    "SRC_X"), 0);
	drmModeAtomicAddProperty(req, setup.plane_id,
		get_prop_id(fd, setup.plane_id, DRM_MODE_OBJECT_PLANE,
			    "SRC_Y"), 0);
	drmModeAtomicAddProperty(req, setup.plane_id,
		get_prop_id(fd, setup.plane_id, DRM_MODE_OBJECT_PLANE,
			    "SRC_W"),
		(uint64_t)setup.mode.hdisplay << 16);
	drmModeAtomicAddProperty(req, setup.plane_id,
		get_prop_id(fd, setup.plane_id, DRM_MODE_OBJECT_PLANE,
			    "SRC_H"),
		(uint64_t)setup.mode.vdisplay << 16);
	drmModeAtomicAddProperty(req, setup.plane_id,
		get_prop_id(fd, setup.plane_id, DRM_MODE_OBJECT_PLANE,
			    "CRTC_X"), 0);
	drmModeAtomicAddProperty(req, setup.plane_id,
		get_prop_id(fd, setup.plane_id, DRM_MODE_OBJECT_PLANE,
			    "CRTC_Y"), 0);
	drmModeAtomicAddProperty(req, setup.plane_id,
		get_prop_id(fd, setup.plane_id, DRM_MODE_OBJECT_PLANE,
			    "CRTC_W"),
		setup.mode.hdisplay);
	drmModeAtomicAddProperty(req, setup.plane_id,
		get_prop_id(fd, setup.plane_id, DRM_MODE_OBJECT_PLANE,
			    "CRTC_H"),
		setup.mode.vdisplay);

	ret = drmModeAtomicCommit(fd, req,
				  DRM_MODE_ATOMIC_TEST_ONLY |
				  DRM_MODE_ATOMIC_ALLOW_MODESET, NULL);
	if (ret < 0)
		TEST_PASS("Invalid config rejected by TEST_ONLY (errno=%d: %s)",
			  errno, strerror(errno));
	else
		TEST_FAIL("Invalid config was NOT rejected (bad FB_ID=0xDEAD accepted)");

	drmModeAtomicFree(req);

cleanup:
	drmModeDestroyPropertyBlob(fd, blob_id);
	if (setup.conn)
		drmModeFreeConnector(setup.conn);
}

/* ================================================================
 * Main
 * ================================================================ */

int main(void)
{
	int fd;

	printf("=== VGPU-2000 Part 6: Atomic Modesetting Test ===\n");

	fd = find_vgpu_fd();
	if (fd < 0) {
		printf("FAIL: VGPU device not found\n");
		return 1;
	}

	drmSetMaster(fd);

	test_atomic_cap(fd);
	test_property_discovery(fd);
	test_atomic_test_only(fd);
	test_atomic_commit(fd);
	test_atomic_disable(fd);
	test_atomic_invalid(fd);

	drmDropMaster(fd);
	close(fd);

	printf("\n=== Results: %d passed, %d failed ===\n",
	       pass_count, fail_count);
	printf("=== %s ===\n", fail_count == 0 ? "PASS" : "FAIL");
	return fail_count ? 1 : 0;
}
