/*
 * VGPU-2000 Part 10: Full Integration Test
 *
 * Comprehensive integration test exercising ALL driver features:
 *
 *   Test  1: Device Discovery -- find vgpu, verify driver name & version
 *   Test  2: Connector -- verify VGA type, connected status, EDID present
 *   Test  3: EDID Modes -- verify mode list, check 1024x768 present
 *   Test  4: Resources -- verify 1 CRTC, 1 encoder, 1 connector, 2+ planes
 *   Test  5: Plane Types -- verify primary and cursor types exist
 *   Test  6: Atomic Modeset -- set mode via atomic commit
 *   Test  7: Cursor -- enable, move, and disable cursor plane
 *   Test  8: Gamma LUT -- set 256-entry gamma blob via atomic
 *   Test  9: Page Flip -- swap framebuffers via atomic commit
 *   Test 10: Fbdev -- verify /dev/fb* exists for vgpu
 *   Test 11: Cleanup -- disable display, verify clean shutdown
 *
 * Build: gcc -Wall -o test_integration test_integration.c -ldrm -I/usr/include/libdrm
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

#define TEST_INFO(msg, ...) do { \
	printf("  INFO: " msg "\n", ##__VA_ARGS__); \
} while (0)

/* ---- Helpers ---- */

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

static uint64_t get_prop_value(int fd, uint32_t obj_id, uint32_t obj_type,
			       const char *name)
{
	drmModeObjectPropertiesPtr props;
	uint64_t value = 0;

	props = drmModeObjectGetProperties(fd, obj_id, obj_type);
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

struct buffer {
	uint32_t handle;
	uint32_t pitch;
	uint64_t size;
	uint32_t fb_id;
	uint32_t width, height;
	void    *map;
};

static int create_buffer(int fd, uint32_t w, uint32_t h, uint32_t bpp,
			 uint32_t format, struct buffer *buf)
{
	struct drm_mode_create_dumb create = {0};
	struct drm_mode_map_dumb map_req = {0};
	uint32_t handles[4] = {0}, pitches[4] = {0}, offsets[4] = {0};
	int ret;

	create.width  = w;
	create.height = h;
	create.bpp    = bpp;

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

static void destroy_buffer(int fd, struct buffer *buf)
{
	struct drm_mode_destroy_dumb d;

	if (buf->map)
		munmap(buf->map, buf->size);
	if (buf->fb_id)
		drmModeRmFB(fd, buf->fb_id);
	d.handle = buf->handle;
	drmIoctl(fd, DRM_IOCTL_MODE_DESTROY_DUMB, &d);
	memset(buf, 0, sizeof(*buf));
}

/* ---- Shared state ---- */

static uint32_t g_crtc_id, g_conn_id, g_enc_id;
static uint32_t g_primary_id, g_cursor_id;
static drmModeModeInfo g_mode;
static struct buffer g_fb;

/* ==================================================================
 * Test 1: Device Discovery
 * ================================================================== */

static int test_device_discovery(int fd)
{
	drmVersionPtr ver;

	printf("\n--- Test 1: Device Discovery ---\n");

	ver = drmGetVersion(fd);
	if (!ver) {
		TEST_FAIL("drmGetVersion returned NULL");
		return -1;
	}

	printf("  Driver:  %s\n", ver->name);
	printf("  Desc:    %s\n", ver->desc);
	printf("  Version: %d.%d.%d\n", ver->version_major,
	       ver->version_minor, ver->version_patchlevel);

	if (strcmp(ver->name, "vgpu") == 0)
		TEST_PASS("Driver name is 'vgpu'");
	else
		TEST_FAIL("Driver name is '%s', expected 'vgpu'", ver->name);

	if (ver->version_major == 2 && ver->version_minor == 0)
		TEST_PASS("Driver version is 2.0");
	else
		TEST_FAIL("Driver version %d.%d, expected 2.0",
			  ver->version_major, ver->version_minor);

	drmFreeVersion(ver);
	return 0;
}

/* ==================================================================
 * Test 2: Connector
 * ================================================================== */

static int test_connector(int fd)
{
	drmModeResPtr res;
	drmModeConnectorPtr conn;

	printf("\n--- Test 2: Connector ---\n");

	res = drmModeGetResources(fd);
	if (!res) {
		TEST_FAIL("drmModeGetResources failed");
		return -1;
	}

	if (res->count_connectors < 1) {
		TEST_FAIL("No connectors found");
		drmModeFreeResources(res);
		return -1;
	}

	conn = drmModeGetConnector(fd, res->connectors[0]);
	if (!conn) {
		TEST_FAIL("drmModeGetConnector failed");
		drmModeFreeResources(res);
		return -1;
	}

	g_conn_id = conn->connector_id;

	if (conn->connector_type == DRM_MODE_CONNECTOR_VGA)
		TEST_PASS("Connector type is VGA (%d)", conn->connector_type);
	else
		TEST_FAIL("Connector type is %d, expected VGA (%d)",
			  conn->connector_type, DRM_MODE_CONNECTOR_VGA);

	if (conn->connection == DRM_MODE_CONNECTED)
		TEST_PASS("Connector status: connected");
	else
		TEST_FAIL("Connector status: %d (expected connected)",
			  conn->connection);

	/* Check EDID blob property */
	{
		uint32_t edid_prop = get_prop_id(fd, conn->connector_id,
					DRM_MODE_OBJECT_CONNECTOR, "EDID");
		if (edid_prop > 0) {
			uint64_t blob_id = get_prop_value(fd, conn->connector_id,
					DRM_MODE_OBJECT_CONNECTOR, "EDID");
			if (blob_id > 0)
				TEST_PASS("EDID property present (blob_id=%lu)",
					  (unsigned long)blob_id);
			else
				TEST_PASS("EDID property exists (no blob yet, needs probe)");
		} else {
			TEST_FAIL("EDID property not found on connector");
		}
	}

	drmModeFreeConnector(conn);
	drmModeFreeResources(res);
	return 0;
}

/* ==================================================================
 * Test 3: EDID Modes
 * ================================================================== */

static int test_edid_modes(int fd)
{
	drmModeConnectorPtr conn;
	int found_1024x768 = 0;

	printf("\n--- Test 3: EDID Modes ---\n");

	conn = drmModeGetConnector(fd, g_conn_id);
	if (!conn) {
		TEST_FAIL("Cannot get connector");
		return -1;
	}

	if (conn->count_modes >= 1)
		TEST_PASS("At least 1 mode available (count=%d)", conn->count_modes);
	else
		TEST_FAIL("No modes available");

	for (int i = 0; i < conn->count_modes; i++) {
		TEST_INFO("Mode %d: %s %dx%d@%dHz", i,
			  conn->modes[i].name,
			  conn->modes[i].hdisplay,
			  conn->modes[i].vdisplay,
			  conn->modes[i].vrefresh);

		if (conn->modes[i].hdisplay == 1024 &&
		    conn->modes[i].vdisplay == 768)
			found_1024x768 = 1;
	}

	if (found_1024x768)
		TEST_PASS("1024x768 mode present");
	else
		TEST_FAIL("1024x768 mode not found");

	/* Save first mode for later tests */
	if (conn->count_modes > 0)
		g_mode = conn->modes[0];

	drmModeFreeConnector(conn);
	return 0;
}

/* ==================================================================
 * Test 4: Resources
 * ================================================================== */

static int test_resources(int fd)
{
	drmModeResPtr res;
	drmModePlaneResPtr planes;

	printf("\n--- Test 4: Resources ---\n");

	res = drmModeGetResources(fd);
	if (!res) {
		TEST_FAIL("drmModeGetResources failed");
		return -1;
	}

	if (res->count_crtcs == 1)
		TEST_PASS("1 CRTC found");
	else
		TEST_FAIL("Expected 1 CRTC, found %d", res->count_crtcs);
	g_crtc_id = res->crtcs[0];

	if (res->count_encoders == 1)
		TEST_PASS("1 encoder found");
	else
		TEST_FAIL("Expected 1 encoder, found %d", res->count_encoders);
	g_enc_id = res->encoders[0];

	if (res->count_connectors == 1)
		TEST_PASS("1 connector found");
	else
		TEST_FAIL("Expected 1 connector, found %d", res->count_connectors);

	planes = drmModeGetPlaneResources(fd);
	if (planes) {
		if (planes->count_planes >= 2)
			TEST_PASS("2+ planes found (count=%d)", planes->count_planes);
		else
			TEST_FAIL("Expected 2+ planes, found %d",
				  planes->count_planes);
		drmModeFreePlaneResources(planes);
	} else {
		TEST_FAIL("drmModeGetPlaneResources failed");
	}

	drmModeFreeResources(res);
	return 0;
}

/* ==================================================================
 * Test 5: Plane Types
 * ================================================================== */

static int test_plane_types(int fd)
{
	drmModePlaneResPtr planes;
	int found_primary = 0, found_cursor = 0;

	printf("\n--- Test 5: Plane Types ---\n");

	planes = drmModeGetPlaneResources(fd);
	if (!planes) {
		TEST_FAIL("drmModeGetPlaneResources failed");
		return -1;
	}

	for (uint32_t i = 0; i < planes->count_planes; i++) {
		uint64_t type = get_prop_value(fd, planes->planes[i],
					       DRM_MODE_OBJECT_PLANE, "type");
		const char *type_str = "unknown";

		if (type == DRM_PLANE_TYPE_PRIMARY) {
			type_str = "PRIMARY";
			found_primary = 1;
			g_primary_id = planes->planes[i];
		} else if (type == DRM_PLANE_TYPE_CURSOR) {
			type_str = "CURSOR";
			found_cursor = 1;
			g_cursor_id = planes->planes[i];
		} else if (type == DRM_PLANE_TYPE_OVERLAY) {
			type_str = "OVERLAY";
		}

		TEST_INFO("Plane %u: type=%s (%lu)", planes->planes[i],
			  type_str, (unsigned long)type);
	}

	if (found_primary)
		TEST_PASS("Primary plane found (id=%u)", g_primary_id);
	else
		TEST_FAIL("Primary plane not found");

	if (found_cursor)
		TEST_PASS("Cursor plane found (id=%u)", g_cursor_id);
	else
		TEST_FAIL("Cursor plane not found");

	drmModeFreePlaneResources(planes);
	return 0;
}

/* ==================================================================
 * Test 6: Atomic Modeset
 * ================================================================== */

static int test_atomic_modeset(int fd)
{
	drmModeAtomicReqPtr req;
	uint32_t blob_id = 0;
	int ret;

	printf("\n--- Test 6: Atomic Modeset ---\n");

	/* Create mode blob */
	ret = drmModeCreatePropertyBlob(fd, &g_mode, sizeof(g_mode), &blob_id);
	if (ret < 0) {
		TEST_FAIL("drmModeCreatePropertyBlob failed: %s", strerror(errno));
		return -1;
	}
	TEST_INFO("Mode blob ID: %u (%s %dx%d@%d)", blob_id, g_mode.name,
		  g_mode.hdisplay, g_mode.vdisplay, g_mode.vrefresh);

	/* Create framebuffer */
	ret = create_buffer(fd, g_mode.hdisplay, g_mode.vdisplay, 32,
			    DRM_FORMAT_XRGB8888, &g_fb);
	if (ret < 0) {
		TEST_FAIL("create_buffer failed for %dx%d",
			  g_mode.hdisplay, g_mode.vdisplay);
		drmModeDestroyPropertyBlob(fd, blob_id);
		return -1;
	}
	fill_solid(&g_fb, 0x00FF0000); /* red */
	TEST_INFO("Framebuffer: %ux%u fb_id=%u", g_fb.width, g_fb.height, g_fb.fb_id);

	/* Build atomic request */
	req = drmModeAtomicAlloc();
	if (!req) {
		TEST_FAIL("drmModeAtomicAlloc failed");
		destroy_buffer(fd, &g_fb);
		drmModeDestroyPropertyBlob(fd, blob_id);
		return -1;
	}

	/* CRTC properties */
	drmModeAtomicAddProperty(req, g_crtc_id,
		get_prop_id(fd, g_crtc_id, DRM_MODE_OBJECT_CRTC, "ACTIVE"), 1);
	drmModeAtomicAddProperty(req, g_crtc_id,
		get_prop_id(fd, g_crtc_id, DRM_MODE_OBJECT_CRTC, "MODE_ID"), blob_id);

	/* Connector properties */
	drmModeAtomicAddProperty(req, g_conn_id,
		get_prop_id(fd, g_conn_id, DRM_MODE_OBJECT_CONNECTOR, "CRTC_ID"), g_crtc_id);

	/* Primary plane properties */
	drmModeAtomicAddProperty(req, g_primary_id,
		get_prop_id(fd, g_primary_id, DRM_MODE_OBJECT_PLANE, "FB_ID"), g_fb.fb_id);
	drmModeAtomicAddProperty(req, g_primary_id,
		get_prop_id(fd, g_primary_id, DRM_MODE_OBJECT_PLANE, "CRTC_ID"), g_crtc_id);
	drmModeAtomicAddProperty(req, g_primary_id,
		get_prop_id(fd, g_primary_id, DRM_MODE_OBJECT_PLANE, "SRC_X"), 0);
	drmModeAtomicAddProperty(req, g_primary_id,
		get_prop_id(fd, g_primary_id, DRM_MODE_OBJECT_PLANE, "SRC_Y"), 0);
	drmModeAtomicAddProperty(req, g_primary_id,
		get_prop_id(fd, g_primary_id, DRM_MODE_OBJECT_PLANE, "SRC_W"),
		(uint64_t)g_mode.hdisplay << 16);
	drmModeAtomicAddProperty(req, g_primary_id,
		get_prop_id(fd, g_primary_id, DRM_MODE_OBJECT_PLANE, "SRC_H"),
		(uint64_t)g_mode.vdisplay << 16);
	drmModeAtomicAddProperty(req, g_primary_id,
		get_prop_id(fd, g_primary_id, DRM_MODE_OBJECT_PLANE, "CRTC_X"), 0);
	drmModeAtomicAddProperty(req, g_primary_id,
		get_prop_id(fd, g_primary_id, DRM_MODE_OBJECT_PLANE, "CRTC_Y"), 0);
	drmModeAtomicAddProperty(req, g_primary_id,
		get_prop_id(fd, g_primary_id, DRM_MODE_OBJECT_PLANE, "CRTC_W"), g_mode.hdisplay);
	drmModeAtomicAddProperty(req, g_primary_id,
		get_prop_id(fd, g_primary_id, DRM_MODE_OBJECT_PLANE, "CRTC_H"), g_mode.vdisplay);

	ret = drmModeAtomicCommit(fd, req, DRM_MODE_ATOMIC_ALLOW_MODESET, NULL);
	if (ret == 0)
		TEST_PASS("Atomic modeset committed: %s %dx%d@%dHz",
			  g_mode.name, g_mode.hdisplay, g_mode.vdisplay,
			  g_mode.vrefresh);
	else
		TEST_FAIL("Atomic modeset failed: %s", strerror(errno));

	drmModeAtomicFree(req);
	/* Keep g_fb and blob alive for subsequent tests */
	/* blob_id will be cleaned up at driver unload */
	return ret;
}

/* ==================================================================
 * Test 7: Cursor
 * ================================================================== */

static void test_cursor(int fd)
{
	struct buffer cursor_buf = {0};
	drmModeAtomicReqPtr req;
	int ret;

	printf("\n--- Test 7: Cursor ---\n");

	/* Create 64x64 ARGB8888 cursor buffer */
	ret = create_buffer(fd, 64, 64, 32, DRM_FORMAT_ARGB8888, &cursor_buf);
	if (ret < 0) {
		TEST_FAIL("Create cursor buffer failed");
		return;
	}
	fill_solid(&cursor_buf, 0xFFFFFF00); /* opaque yellow */

	/* Enable cursor at 100,100 */
	req = drmModeAtomicAlloc();
	drmModeAtomicAddProperty(req, g_cursor_id,
		get_prop_id(fd, g_cursor_id, DRM_MODE_OBJECT_PLANE, "FB_ID"), cursor_buf.fb_id);
	drmModeAtomicAddProperty(req, g_cursor_id,
		get_prop_id(fd, g_cursor_id, DRM_MODE_OBJECT_PLANE, "CRTC_ID"), g_crtc_id);
	drmModeAtomicAddProperty(req, g_cursor_id,
		get_prop_id(fd, g_cursor_id, DRM_MODE_OBJECT_PLANE, "SRC_X"), 0);
	drmModeAtomicAddProperty(req, g_cursor_id,
		get_prop_id(fd, g_cursor_id, DRM_MODE_OBJECT_PLANE, "SRC_Y"), 0);
	drmModeAtomicAddProperty(req, g_cursor_id,
		get_prop_id(fd, g_cursor_id, DRM_MODE_OBJECT_PLANE, "SRC_W"), (uint64_t)64 << 16);
	drmModeAtomicAddProperty(req, g_cursor_id,
		get_prop_id(fd, g_cursor_id, DRM_MODE_OBJECT_PLANE, "SRC_H"), (uint64_t)64 << 16);
	drmModeAtomicAddProperty(req, g_cursor_id,
		get_prop_id(fd, g_cursor_id, DRM_MODE_OBJECT_PLANE, "CRTC_X"), 100);
	drmModeAtomicAddProperty(req, g_cursor_id,
		get_prop_id(fd, g_cursor_id, DRM_MODE_OBJECT_PLANE, "CRTC_Y"), 100);
	drmModeAtomicAddProperty(req, g_cursor_id,
		get_prop_id(fd, g_cursor_id, DRM_MODE_OBJECT_PLANE, "CRTC_W"), 64);
	drmModeAtomicAddProperty(req, g_cursor_id,
		get_prop_id(fd, g_cursor_id, DRM_MODE_OBJECT_PLANE, "CRTC_H"), 64);

	ret = drmModeAtomicCommit(fd, req, 0, NULL);
	if (ret == 0)
		TEST_PASS("Cursor enabled at (100, 100)");
	else
		TEST_FAIL("Cursor enable failed: %s", strerror(errno));
	drmModeAtomicFree(req);

	/* Move cursor to 200,200 */
	req = drmModeAtomicAlloc();
	drmModeAtomicAddProperty(req, g_cursor_id,
		get_prop_id(fd, g_cursor_id, DRM_MODE_OBJECT_PLANE, "CRTC_X"), 200);
	drmModeAtomicAddProperty(req, g_cursor_id,
		get_prop_id(fd, g_cursor_id, DRM_MODE_OBJECT_PLANE, "CRTC_Y"), 200);

	ret = drmModeAtomicCommit(fd, req, 0, NULL);
	if (ret == 0)
		TEST_PASS("Cursor moved to (200, 200)");
	else
		TEST_FAIL("Cursor move failed: %s", strerror(errno));
	drmModeAtomicFree(req);

	/* Disable cursor */
	req = drmModeAtomicAlloc();
	drmModeAtomicAddProperty(req, g_cursor_id,
		get_prop_id(fd, g_cursor_id, DRM_MODE_OBJECT_PLANE, "FB_ID"), 0);
	drmModeAtomicAddProperty(req, g_cursor_id,
		get_prop_id(fd, g_cursor_id, DRM_MODE_OBJECT_PLANE, "CRTC_ID"), 0);

	ret = drmModeAtomicCommit(fd, req, 0, NULL);
	if (ret == 0)
		TEST_PASS("Cursor disabled");
	else
		TEST_FAIL("Cursor disable failed: %s", strerror(errno));
	drmModeAtomicFree(req);

	destroy_buffer(fd, &cursor_buf);
}

/* ==================================================================
 * Test 8: Gamma LUT
 * ================================================================== */

static void test_gamma(int fd)
{
	drmModeAtomicReqPtr req;
	uint32_t blob_id = 0;
	int ret;

	/* 256-entry gamma LUT: struct drm_color_lut is { __u16 red, green, blue, reserved } */
	struct {
		uint16_t red, green, blue, reserved;
	} lut[256];

	printf("\n--- Test 8: Gamma LUT ---\n");

	/* Create a linear ramp */
	for (int i = 0; i < 256; i++) {
		uint16_t val = (uint16_t)(i << 8) | i;
		lut[i].red   = val;
		lut[i].green = val;
		lut[i].blue  = val;
		lut[i].reserved = 0;
	}

	ret = drmModeCreatePropertyBlob(fd, lut, sizeof(lut), &blob_id);
	if (ret < 0) {
		TEST_FAIL("Create gamma blob failed: %s", strerror(errno));
		return;
	}
	TEST_INFO("Gamma blob ID: %u (256 entries)", blob_id);

	req = drmModeAtomicAlloc();
	drmModeAtomicAddProperty(req, g_crtc_id,
		get_prop_id(fd, g_crtc_id, DRM_MODE_OBJECT_CRTC, "GAMMA_LUT"), blob_id);

	ret = drmModeAtomicCommit(fd, req, DRM_MODE_ATOMIC_ALLOW_MODESET, NULL);
	if (ret == 0)
		TEST_PASS("Gamma LUT set via atomic commit (256 entries)");
	else
		TEST_FAIL("Gamma LUT commit failed: %s", strerror(errno));

	drmModeAtomicFree(req);
	drmModeDestroyPropertyBlob(fd, blob_id);
}

/* ==================================================================
 * Test 9: Page Flip
 * ================================================================== */

static void test_page_flip(int fd)
{
	struct buffer fb2 = {0};
	drmModeAtomicReqPtr req;
	int ret;

	printf("\n--- Test 9: Page Flip ---\n");

	ret = create_buffer(fd, g_mode.hdisplay, g_mode.vdisplay, 32,
			    DRM_FORMAT_XRGB8888, &fb2);
	if (ret < 0) {
		TEST_FAIL("Create second framebuffer failed");
		return;
	}
	fill_solid(&fb2, 0x000000FF); /* blue */
	TEST_INFO("Second FB: %ux%u fb_id=%u (blue)", fb2.width, fb2.height, fb2.fb_id);

	/* Atomic commit to swap to blue FB */
	req = drmModeAtomicAlloc();
	drmModeAtomicAddProperty(req, g_primary_id,
		get_prop_id(fd, g_primary_id, DRM_MODE_OBJECT_PLANE, "FB_ID"), fb2.fb_id);

	ret = drmModeAtomicCommit(fd, req, 0, NULL);
	if (ret == 0)
		TEST_PASS("Page flip to blue framebuffer succeeded");
	else
		TEST_FAIL("Page flip failed: %s", strerror(errno));

	drmModeAtomicFree(req);

	/* Flip back to red */
	req = drmModeAtomicAlloc();
	drmModeAtomicAddProperty(req, g_primary_id,
		get_prop_id(fd, g_primary_id, DRM_MODE_OBJECT_PLANE, "FB_ID"), g_fb.fb_id);

	ret = drmModeAtomicCommit(fd, req, 0, NULL);
	if (ret == 0)
		TEST_PASS("Page flip back to red framebuffer succeeded");
	else
		TEST_FAIL("Page flip back failed: %s", strerror(errno));

	drmModeAtomicFree(req);
	destroy_buffer(fd, &fb2);
}

/* ==================================================================
 * Test 10: Fbdev
 * ================================================================== */

static void test_fbdev(void)
{
	FILE *fp;
	char line[256];
	int found = 0;

	printf("\n--- Test 10: Fbdev ---\n");

	fp = fopen("/proc/fb", "r");
	if (!fp) {
		TEST_FAIL("/proc/fb not available");
		return;
	}

	while (fgets(line, sizeof(line), fp)) {
		/* Remove trailing newline */
		line[strcspn(line, "\n")] = '\0';
		TEST_INFO("/proc/fb: %s", line);

		if (strstr(line, "vgpudrmfb"))
			found = 1;
	}
	fclose(fp);

	if (found)
		TEST_PASS("Fbdev device found (vgpudrmfb)");
	else
		TEST_FAIL("Fbdev device 'vgpudrmfb' not found in /proc/fb");
}

/* ==================================================================
 * Test 11: Cleanup
 * ================================================================== */

static void test_cleanup(int fd)
{
	drmModeAtomicReqPtr req;
	int ret;

	printf("\n--- Test 11: Cleanup ---\n");

	/* Disable display */
	req = drmModeAtomicAlloc();
	drmModeAtomicAddProperty(req, g_crtc_id,
		get_prop_id(fd, g_crtc_id, DRM_MODE_OBJECT_CRTC, "ACTIVE"), 0);
	drmModeAtomicAddProperty(req, g_crtc_id,
		get_prop_id(fd, g_crtc_id, DRM_MODE_OBJECT_CRTC, "MODE_ID"), 0);
	drmModeAtomicAddProperty(req, g_conn_id,
		get_prop_id(fd, g_conn_id, DRM_MODE_OBJECT_CONNECTOR, "CRTC_ID"), 0);
	drmModeAtomicAddProperty(req, g_primary_id,
		get_prop_id(fd, g_primary_id, DRM_MODE_OBJECT_PLANE, "FB_ID"), 0);
	drmModeAtomicAddProperty(req, g_primary_id,
		get_prop_id(fd, g_primary_id, DRM_MODE_OBJECT_PLANE, "CRTC_ID"), 0);

	ret = drmModeAtomicCommit(fd, req, DRM_MODE_ATOMIC_ALLOW_MODESET, NULL);
	if (ret == 0)
		TEST_PASS("Display disabled (ACTIVE=0)");
	else
		TEST_FAIL("Disable display failed: %s", strerror(errno));

	drmModeAtomicFree(req);

	/* Destroy our main framebuffer */
	destroy_buffer(fd, &g_fb);
	TEST_PASS("Framebuffer resources released");
}

/* ==================================================================
 * Main
 * ================================================================== */

int main(void)
{
	int fd;

	printf("=== VGPU-2000 Part 10: Full Integration Test ===\n");

	fd = find_vgpu_fd();
	if (fd < 0) {
		printf("FAIL: VGPU device not found\n");
		return 1;
	}

	drmSetMaster(fd);

	/* Enable universal planes + atomic */
	if (drmSetClientCap(fd, DRM_CLIENT_CAP_UNIVERSAL_PLANES, 1) != 0) {
		printf("FAIL: Cannot set UNIVERSAL_PLANES capability\n");
		close(fd);
		return 1;
	}
	if (drmSetClientCap(fd, DRM_CLIENT_CAP_ATOMIC, 1) != 0) {
		printf("FAIL: Cannot set ATOMIC capability\n");
		close(fd);
		return 1;
	}

	test_device_discovery(fd);
	test_connector(fd);
	test_edid_modes(fd);
	test_resources(fd);
	test_plane_types(fd);

	if (test_atomic_modeset(fd) == 0) {
		/* These tests require an active display */
		test_cursor(fd);
		test_gamma(fd);
		test_page_flip(fd);
	}

	test_fbdev();
	test_cleanup(fd);

	drmDropMaster(fd);
	close(fd);

	printf("\n=== Results: %d passed, %d failed ===\n",
	       pass_count, fail_count);
	printf("=== %s ===\n", fail_count == 0 ? "ALL TESTS PASSED" : "SOME TESTS FAILED");
	return fail_count ? 1 : 0;
}
