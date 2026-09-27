/*
 * VGPU-2000 Part 8: Cursor Plane Test
 *
 * Exercises the explicit plane infrastructure and cursor plane:
 *
 *   Test 1: Plane Discovery -- enumerate primary + cursor planes
 *   Test 2: Primary Plane Properties -- verify standard properties
 *   Test 3: Cursor Plane Properties -- verify standard properties
 *   Test 4: Set Mode -- create dumb buffer, modeset via SetCrtc
 *   Test 5: Enable Cursor -- create 64x64 ARGB8888, set cursor plane
 *   Test 6: Move Cursor -- update cursor position via atomic
 *   Test 7: Disable Cursor -- set cursor FB_ID=0, verify
 *
 * Build: gcc -Wall -o test_planes test_planes.c -ldrm -I/usr/include/libdrm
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

/* ---- Helpers ---- */

struct buffer {
	uint32_t handle;
	uint32_t pitch;
	uint64_t size;
	uint32_t fb_id;
	uint32_t width, height;
	void    *map;
};

static int create_buffer(int fd, uint32_t w, uint32_t h, uint32_t format,
			 struct buffer *buf)
{
	struct drm_mode_create_dumb create = {0};
	struct drm_mode_map_dumb map_req = {0};
	uint32_t handles[4] = {0}, pitches[4] = {0}, offsets[4] = {0};
	int ret;

	create.width  = w;
	create.height = h;
	create.bpp    = 32;

	ret = drmIoctl(fd, DRM_IOCTL_MODE_CREATE_DUMB, &create);
	if (ret < 0)
		return -1;

	buf->handle = create.handle;
	buf->pitch  = create.pitch;
	buf->size   = create.size;
	buf->width  = w;
	buf->height = h;

	handles[0] = create.handle;
	pitches[0] = create.pitch;

	ret = drmModeAddFB2(fd, w, h, format, handles, pitches, offsets,
			    &buf->fb_id, 0);
	if (ret < 0) {
		struct drm_mode_destroy_dumb d = { .handle = create.handle };
		drmIoctl(fd, DRM_IOCTL_MODE_DESTROY_DUMB, &d);
		return -1;
	}

	map_req.handle = create.handle;
	ret = drmIoctl(fd, DRM_IOCTL_MODE_MAP_DUMB, &map_req);
	if (ret < 0) {
		buf->map = NULL;
	} else {
		buf->map = mmap(NULL, buf->size, PROT_READ | PROT_WRITE,
				MAP_SHARED, fd, map_req.offset);
		if (buf->map == MAP_FAILED)
			buf->map = NULL;
	}

	return 0;
}

static void destroy_buffer(int fd, struct buffer *buf)
{
	struct drm_mode_destroy_dumb d;

	if (buf->map)
		munmap(buf->map, buf->size);
	if (buf->fb_id)
		drmModeRmFB(fd, buf->fb_id);
	d.handle = buf->handle;
	drmIoctl(fd, DRM_IOCTL_MODE_DESTROY_DUMB, &d);
}

static void fill_solid(struct buffer *buf, uint32_t color)
{
	if (!buf->map)
		return;
	for (uint32_t y = 0; y < buf->height; y++) {
		uint32_t *row = (uint32_t *)((uint8_t *)buf->map + y * buf->pitch);
		for (uint32_t x = 0; x < buf->width; x++)
			row[x] = color;
	}
}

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

static uint64_t get_plane_prop_value(int fd, uint32_t plane_id,
				     const char *name)
{
	drmModeObjectPropertiesPtr props;
	uint64_t value = 0;

	props = drmModeObjectGetProperties(fd, plane_id,
					   DRM_MODE_OBJECT_PLANE);
	if (!props)
		return 0;

	for (uint32_t i = 0; i < props->count_props; i++) {
		drmModePropertyPtr prop = drmModeGetProperty(fd, props->props[i]);
		if (!prop)
			continue;
		if (strcmp(prop->name, name) == 0) {
			value = props->prop_values[i];
			drmModeFreeProperty(prop);
			break;
		}
		drmModeFreeProperty(prop);
	}

	drmModeFreeObjectProperties(props);
	return value;
}

static int get_plane_prop_id(int fd, uint32_t plane_id, const char *name)
{
	drmModeObjectPropertiesPtr props;
	int prop_id = -1;

	props = drmModeObjectGetProperties(fd, plane_id,
					   DRM_MODE_OBJECT_PLANE);
	if (!props)
		return -1;

	for (uint32_t i = 0; i < props->count_props; i++) {
		drmModePropertyPtr prop = drmModeGetProperty(fd, props->props[i]);
		if (!prop)
			continue;
		if (strcmp(prop->name, name) == 0) {
			prop_id = props->props[i];
			drmModeFreeProperty(prop);
			break;
		}
		drmModeFreeProperty(prop);
	}

	drmModeFreeObjectProperties(props);
	return prop_id;
}

static int get_crtc_prop_id(int fd, uint32_t crtc_id, const char *name)
{
	drmModeObjectPropertiesPtr props;
	int prop_id = -1;

	props = drmModeObjectGetProperties(fd, crtc_id,
					   DRM_MODE_OBJECT_CRTC);
	if (!props)
		return -1;

	for (uint32_t i = 0; i < props->count_props; i++) {
		drmModePropertyPtr prop = drmModeGetProperty(fd, props->props[i]);
		if (!prop)
			continue;
		if (strcmp(prop->name, name) == 0) {
			prop_id = props->props[i];
			drmModeFreeProperty(prop);
			break;
		}
		drmModeFreeProperty(prop);
	}

	drmModeFreeObjectProperties(props);
	return prop_id;
}

static int get_conn_prop_id(int fd, uint32_t conn_id, const char *name)
{
	drmModeObjectPropertiesPtr props;
	int prop_id = -1;

	props = drmModeObjectGetProperties(fd, conn_id,
					   DRM_MODE_OBJECT_CONNECTOR);
	if (!props)
		return -1;

	for (uint32_t i = 0; i < props->count_props; i++) {
		drmModePropertyPtr prop = drmModeGetProperty(fd, props->props[i]);
		if (!prop)
			continue;
		if (strcmp(prop->name, name) == 0) {
			prop_id = props->props[i];
			drmModeFreeProperty(prop);
			break;
		}
		drmModeFreeProperty(prop);
	}

	drmModeFreeObjectProperties(props);
	return prop_id;
}

/* Find plane by type: DRM_PLANE_TYPE_PRIMARY=1, DRM_PLANE_TYPE_CURSOR=2 */
static uint32_t find_plane_by_type(int fd, uint64_t type)
{
	drmModePlaneResPtr planes;
	uint32_t result = 0;

	planes = drmModeGetPlaneResources(fd);
	if (!planes)
		return 0;

	for (uint32_t i = 0; i < planes->count_planes; i++) {
		uint64_t ptype = get_plane_prop_value(fd, planes->planes[i],
						      "type");
		if (ptype == type) {
			result = planes->planes[i];
			break;
		}
	}

	drmModeFreePlaneResources(planes);
	return result;
}

/* ---- Test 1: Plane Discovery ---- */
static void test_plane_discovery(int fd)
{
	drmModePlaneResPtr planes;
	uint32_t primary_id, cursor_id;

	printf("\n--- Test 1: Plane Discovery ---\n");

	planes = drmModeGetPlaneResources(fd);
	if (!planes) {
		TEST_FAIL("drmModeGetPlaneResources failed");
		return;
	}

	printf("  Plane count: %u\n", planes->count_planes);
	if (planes->count_planes >= 2)
		TEST_PASS("Found %u planes (expected >= 2)", planes->count_planes);
	else
		TEST_FAIL("Only %u planes (expected >= 2)", planes->count_planes);

	for (uint32_t i = 0; i < planes->count_planes; i++) {
		uint64_t type = get_plane_prop_value(fd, planes->planes[i],
						     "type");
		const char *tname = (type == 1) ? "PRIMARY" :
				    (type == 2) ? "CURSOR" :
				    (type == 0) ? "OVERLAY" : "UNKNOWN";
		drmModePlanePtr p = drmModeGetPlane(fd, planes->planes[i]);
		if (p) {
			printf("  Plane %u: type=%s, possible_crtcs=0x%x, formats=%u\n",
			       p->plane_id, tname, p->possible_crtcs,
			       p->count_formats);
			drmModeFreePlane(p);
		}
	}

	primary_id = find_plane_by_type(fd, 1 /* PRIMARY */);
	cursor_id  = find_plane_by_type(fd, 2 /* CURSOR */);

	if (primary_id)
		TEST_PASS("Primary plane found (ID=%u)", primary_id);
	else
		TEST_FAIL("Primary plane not found");

	if (cursor_id)
		TEST_PASS("Cursor plane found (ID=%u)", cursor_id);
	else
		TEST_FAIL("Cursor plane not found");

	drmModeFreePlaneResources(planes);
}

/* ---- Test 2: Primary Plane Properties ---- */
static void test_primary_props(int fd)
{
	uint32_t plane_id;
	const char *props[] = { "FB_ID", "CRTC_ID", "SRC_X", "SRC_Y",
				"SRC_W", "SRC_H", "CRTC_X", "CRTC_Y",
				"CRTC_W", "CRTC_H", "type" };
	int found = 0;

	printf("\n--- Test 2: Primary Plane Properties ---\n");

	plane_id = find_plane_by_type(fd, 1);
	if (!plane_id) {
		TEST_FAIL("No primary plane");
		return;
	}

	for (int i = 0; i < (int)(sizeof(props) / sizeof(props[0])); i++) {
		int pid = get_plane_prop_id(fd, plane_id, props[i]);
		if (pid >= 0) {
			found++;
			printf("  Property '%s': ID=%d\n", props[i], pid);
		} else {
			printf("  Property '%s': NOT FOUND\n", props[i]);
		}
	}

	if (found == (int)(sizeof(props) / sizeof(props[0])))
		TEST_PASS("All %d primary plane properties found", found);
	else
		TEST_FAIL("Only %d/%d primary plane properties found",
			  found, (int)(sizeof(props) / sizeof(props[0])));
}

/* ---- Test 3: Cursor Plane Properties ---- */
static void test_cursor_props(int fd)
{
	uint32_t plane_id;
	const char *props[] = { "FB_ID", "CRTC_ID", "SRC_X", "SRC_Y",
				"SRC_W", "SRC_H", "CRTC_X", "CRTC_Y",
				"CRTC_W", "CRTC_H", "type" };
	int found = 0;

	printf("\n--- Test 3: Cursor Plane Properties ---\n");

	plane_id = find_plane_by_type(fd, 2);
	if (!plane_id) {
		TEST_FAIL("No cursor plane");
		return;
	}

	for (int i = 0; i < (int)(sizeof(props) / sizeof(props[0])); i++) {
		int pid = get_plane_prop_id(fd, plane_id, props[i]);
		if (pid >= 0) {
			found++;
			printf("  Property '%s': ID=%d\n", props[i], pid);
		} else {
			printf("  Property '%s': NOT FOUND\n", props[i]);
		}
	}

	if (found == (int)(sizeof(props) / sizeof(props[0])))
		TEST_PASS("All %d cursor plane properties found", found);
	else
		TEST_FAIL("Only %d/%d cursor plane properties found",
			  found, (int)(sizeof(props) / sizeof(props[0])));
}

/* ---- Test 4: Set Mode ---- */
static uint32_t saved_crtc_id, saved_conn_id;
static drmModeConnectorPtr saved_conn;
static struct buffer primary_buf;

static void test_set_mode(int fd)
{
	drmModeModeInfoPtr mode = NULL;
	int ret;

	printf("\n--- Test 4: Set Mode ---\n");

	ret = find_crtc_conn(fd, &saved_crtc_id, &saved_conn_id,
			     &mode, &saved_conn);
	if (ret < 0) {
		TEST_FAIL("No usable connector/CRTC");
		return;
	}

	ret = create_buffer(fd, mode->hdisplay, mode->vdisplay,
			    DRM_FORMAT_XRGB8888, &primary_buf);
	if (ret < 0) {
		TEST_FAIL("create primary buffer failed");
		drmModeFreeConnector(saved_conn);
		saved_conn = NULL;
		return;
	}

	/* Fill with dark blue background */
	fill_solid(&primary_buf, 0xFF000040);

	ret = drmModeSetCrtc(fd, saved_crtc_id, primary_buf.fb_id, 0, 0,
			     &saved_conn_id, 1, mode);
	if (ret == 0)
		TEST_PASS("Mode set: %dx%d@%dHz (FB=%u)",
			  mode->hdisplay, mode->vdisplay,
			  mode->vrefresh, primary_buf.fb_id);
	else
		TEST_FAIL("drmModeSetCrtc failed: %s", strerror(errno));
}

/* ---- Test 5: Enable Cursor ---- */
static struct buffer cursor_buf;

static void fill_cursor_cross(struct buffer *buf)
{
	/* White cross on transparent background */
	if (!buf->map)
		return;

	uint32_t w = buf->width;
	uint32_t h = buf->height;
	uint32_t cx = w / 2;
	uint32_t cy = h / 2;

	/* Clear to fully transparent */
	memset(buf->map, 0, buf->size);

	for (uint32_t y = 0; y < h; y++) {
		uint32_t *row = (uint32_t *)((uint8_t *)buf->map + y * buf->pitch);
		for (uint32_t x = 0; x < w; x++) {
			/* Draw a cross: horizontal and vertical lines */
			if (x == cx || y == cy) {
				row[x] = 0xFFFFFFFF; /* white, fully opaque */
			}
			/* Draw a 1px border */
			if (x == 0 || x == w - 1 || y == 0 || y == h - 1) {
				row[x] = 0xFF808080; /* gray border */
			}
		}
	}
}

static void test_enable_cursor(int fd)
{
	uint32_t cursor_plane_id;
	drmModeAtomicReqPtr req;
	int ret;

	printf("\n--- Test 5: Enable Cursor ---\n");

	if (!saved_conn) {
		TEST_FAIL("No active mode (test 4 failed)");
		return;
	}

	cursor_plane_id = find_plane_by_type(fd, 2);
	if (!cursor_plane_id) {
		TEST_FAIL("No cursor plane");
		return;
	}

	ret = create_buffer(fd, 64, 64, DRM_FORMAT_ARGB8888, &cursor_buf);
	if (ret < 0) {
		TEST_FAIL("create cursor buffer failed");
		return;
	}

	fill_cursor_cross(&cursor_buf);
	TEST_PASS("Cursor buffer created: 64x64 ARGB8888 (FB=%u)",
		  cursor_buf.fb_id);

	/* Enable cursor at position (100, 100) via atomic */
	req = drmModeAtomicAlloc();
	if (!req) {
		TEST_FAIL("drmModeAtomicAlloc failed");
		return;
	}

	drmModeAtomicAddProperty(req, cursor_plane_id,
		get_plane_prop_id(fd, cursor_plane_id, "FB_ID"),
		cursor_buf.fb_id);
	drmModeAtomicAddProperty(req, cursor_plane_id,
		get_plane_prop_id(fd, cursor_plane_id, "CRTC_ID"),
		saved_crtc_id);
	drmModeAtomicAddProperty(req, cursor_plane_id,
		get_plane_prop_id(fd, cursor_plane_id, "SRC_X"), 0);
	drmModeAtomicAddProperty(req, cursor_plane_id,
		get_plane_prop_id(fd, cursor_plane_id, "SRC_Y"), 0);
	drmModeAtomicAddProperty(req, cursor_plane_id,
		get_plane_prop_id(fd, cursor_plane_id, "SRC_W"),
		64 << 16);
	drmModeAtomicAddProperty(req, cursor_plane_id,
		get_plane_prop_id(fd, cursor_plane_id, "SRC_H"),
		64 << 16);
	drmModeAtomicAddProperty(req, cursor_plane_id,
		get_plane_prop_id(fd, cursor_plane_id, "CRTC_X"), 100);
	drmModeAtomicAddProperty(req, cursor_plane_id,
		get_plane_prop_id(fd, cursor_plane_id, "CRTC_Y"), 100);
	drmModeAtomicAddProperty(req, cursor_plane_id,
		get_plane_prop_id(fd, cursor_plane_id, "CRTC_W"), 64);
	drmModeAtomicAddProperty(req, cursor_plane_id,
		get_plane_prop_id(fd, cursor_plane_id, "CRTC_H"), 64);

	ret = drmModeAtomicCommit(fd, req, DRM_MODE_ATOMIC_ALLOW_MODESET, NULL);
	if (ret == 0)
		TEST_PASS("Cursor enabled at (100, 100)");
	else
		TEST_FAIL("Cursor atomic commit failed: %s", strerror(errno));

	drmModeAtomicFree(req);
}

/* ---- Test 6: Move Cursor ---- */
static void test_move_cursor(int fd)
{
	uint32_t cursor_plane_id;
	drmModeAtomicReqPtr req;
	int ret;

	printf("\n--- Test 6: Move Cursor ---\n");

	if (!saved_conn) {
		TEST_FAIL("No active mode");
		return;
	}

	cursor_plane_id = find_plane_by_type(fd, 2);
	if (!cursor_plane_id) {
		TEST_FAIL("No cursor plane");
		return;
	}

	/* Move cursor to (300, 200) */
	req = drmModeAtomicAlloc();
	if (!req) {
		TEST_FAIL("drmModeAtomicAlloc failed");
		return;
	}

	drmModeAtomicAddProperty(req, cursor_plane_id,
		get_plane_prop_id(fd, cursor_plane_id, "CRTC_X"), 300);
	drmModeAtomicAddProperty(req, cursor_plane_id,
		get_plane_prop_id(fd, cursor_plane_id, "CRTC_Y"), 200);

	ret = drmModeAtomicCommit(fd, req, 0, NULL);
	if (ret == 0)
		TEST_PASS("Cursor moved to (300, 200)");
	else
		TEST_FAIL("Cursor move failed: %s", strerror(errno));

	drmModeAtomicFree(req);
}

/* ---- Test 7: Disable Cursor ---- */
static void test_disable_cursor(int fd)
{
	uint32_t cursor_plane_id;
	drmModeAtomicReqPtr req;
	int ret;

	printf("\n--- Test 7: Disable Cursor ---\n");

	if (!saved_conn) {
		TEST_FAIL("No active mode");
		return;
	}

	cursor_plane_id = find_plane_by_type(fd, 2);
	if (!cursor_plane_id) {
		TEST_FAIL("No cursor plane");
		return;
	}

	req = drmModeAtomicAlloc();
	if (!req) {
		TEST_FAIL("drmModeAtomicAlloc failed");
		return;
	}

	/* Disable cursor: set FB_ID=0 and CRTC_ID=0 */
	drmModeAtomicAddProperty(req, cursor_plane_id,
		get_plane_prop_id(fd, cursor_plane_id, "FB_ID"), 0);
	drmModeAtomicAddProperty(req, cursor_plane_id,
		get_plane_prop_id(fd, cursor_plane_id, "CRTC_ID"), 0);

	ret = drmModeAtomicCommit(fd, req, 0, NULL);
	if (ret == 0)
		TEST_PASS("Cursor disabled (FB_ID=0)");
	else
		TEST_FAIL("Cursor disable failed: %s", strerror(errno));

	drmModeAtomicFree(req);
}

int main(void)
{
	int fd;

	printf("=== VGPU-2000 Part 8: Cursor Plane Test ===\n");

	fd = find_vgpu_fd();
	if (fd < 0) {
		printf("FAIL: VGPU device not found\n");
		return 1;
	}

	drmSetMaster(fd);

	/* Enable universal planes + atomic */
	if (drmSetClientCap(fd, DRM_CLIENT_CAP_UNIVERSAL_PLANES, 1) != 0) {
		printf("FAIL: DRM_CLIENT_CAP_UNIVERSAL_PLANES not supported\n");
		close(fd);
		return 1;
	}
	if (drmSetClientCap(fd, DRM_CLIENT_CAP_ATOMIC, 1) != 0) {
		printf("FAIL: DRM_CLIENT_CAP_ATOMIC not supported\n");
		close(fd);
		return 1;
	}

	test_plane_discovery(fd);
	test_primary_props(fd);
	test_cursor_props(fd);
	test_set_mode(fd);
	test_enable_cursor(fd);
	test_move_cursor(fd);
	test_disable_cursor(fd);

	/* Cleanup */
	drmModeSetCrtc(fd, saved_crtc_id, 0, 0, 0, NULL, 0, NULL);
	if (cursor_buf.fb_id)
		destroy_buffer(fd, &cursor_buf);
	if (primary_buf.fb_id)
		destroy_buffer(fd, &primary_buf);
	if (saved_conn)
		drmModeFreeConnector(saved_conn);

	drmDropMaster(fd);
	close(fd);

	printf("\n=== Results: %d passed, %d failed ===\n",
	       pass_count, fail_count);
	printf("=== %s ===\n", fail_count == 0 ? "PASS" : "FAIL");
	return fail_count ? 1 : 0;
}
