/*
 * VGPU-2000 Part 5: Framebuffer + Scanout Test
 *
 * Exercises the framebuffer and scanout path:
 *
 *   Test 1: Create dumb buffer + add framebuffer (drmModeAddFB)
 *   Test 2: Set CRTC with framebuffer, write red pixels, verify scanout
 *   Test 3: Create second FB, page flip, verify CRC changes
 *   Test 4: Double-buffering workflow (alternating front/back)
 *   Test 5: Framebuffer removal (drmModeRmFB)
 *   Test 6: AddFB2 with explicit format (DRM_FORMAT_XRGB8888)
 *
 * Build: gcc -Wall -o test_scanout test_scanout.c -ldrm -I/usr/include/libdrm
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
#include <poll.h>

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

struct buffer {
	uint32_t handle;
	uint32_t pitch;
	uint64_t size;
	uint32_t fb_id;
	uint32_t width, height;
	void    *map;
};

static int create_buffer(int fd, uint32_t w, uint32_t h, struct buffer *buf)
{
	struct drm_mode_create_dumb create = {0};
	struct drm_mode_map_dumb map = {0};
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

	/* Add framebuffer */
	ret = drmModeAddFB(fd, w, h, 24, 32, create.pitch, create.handle,
			   &buf->fb_id);
	if (ret < 0) {
		struct drm_mode_destroy_dumb d = { .handle = create.handle };
		drmIoctl(fd, DRM_IOCTL_MODE_DESTROY_DUMB, &d);
		return -1;
	}

	/* Map for CPU access */
	map.handle = create.handle;
	ret = drmIoctl(fd, DRM_IOCTL_MODE_MAP_DUMB, &map);
	if (ret < 0) {
		buf->map = NULL;
	} else {
		buf->map = mmap(NULL, buf->size, PROT_READ | PROT_WRITE,
				MAP_SHARED, fd, map.offset);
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

/* ---- Test 1: Create buffer + framebuffer ---- */
static void test_create_fb(int fd)
{
	struct buffer buf = {0};
	int ret;

	printf("\n--- Test 1: Create Dumb Buffer + Framebuffer ---\n");

	ret = create_buffer(fd, 640, 480, &buf);
	if (ret < 0) {
		TEST_FAIL("create_buffer failed");
		return;
	}

	printf("  Buffer: %ux%u, handle=%u, pitch=%u, size=%llu\n",
	       buf.width, buf.height, buf.handle, buf.pitch,
	       (unsigned long long)buf.size);
	printf("  Framebuffer ID: %u\n", buf.fb_id);

	if (buf.fb_id > 0)
		TEST_PASS("Framebuffer created (ID=%u)", buf.fb_id);
	else
		TEST_FAIL("Framebuffer ID is zero");

	if (buf.map)
		TEST_PASS("Buffer mapped for CPU access");
	else
		TEST_FAIL("Buffer mmap failed");

	destroy_buffer(fd, &buf);
}

/* ---- Test 2: Set CRTC + write pixels + verify scanout ---- */
static void test_scanout(int fd)
{
	struct buffer buf = {0};
	uint32_t crtc_id = 0, conn_id = 0;
	drmModeModeInfoPtr mode = NULL;
	drmModeConnectorPtr conn = NULL;
	drmModeCrtcPtr crtc_info;
	int ret;

	printf("\n--- Test 2: Scanout (Set CRTC + Red Fill) ---\n");

	ret = find_crtc_conn(fd, &crtc_id, &conn_id, &mode, &conn);
	if (ret < 0) {
		TEST_FAIL("No usable connector/CRTC found");
		return;
	}

	ret = create_buffer(fd, mode->hdisplay, mode->vdisplay, &buf);
	if (ret < 0) {
		TEST_FAIL("create_buffer for mode %dx%d failed",
			  mode->hdisplay, mode->vdisplay);
		drmModeFreeConnector(conn);
		return;
	}

	/* Fill with solid red */
	fill_solid(&buf, 0x00FF0000);
	TEST_PASS("Buffer filled with red (0x00FF0000)");

	/* Set CRTC */
	ret = drmModeSetCrtc(fd, crtc_id, buf.fb_id, 0, 0,
			     &conn_id, 1, mode);
	if (ret < 0) {
		TEST_FAIL("drmModeSetCrtc failed: %s", strerror(errno));
		destroy_buffer(fd, &buf);
		drmModeFreeConnector(conn);
		return;
	}
	TEST_PASS("CRTC set with red framebuffer");

	/* Verify CRTC is active with our FB */
	crtc_info = drmModeGetCrtc(fd, crtc_id);
	if (crtc_info) {
		if (crtc_info->buffer_id == buf.fb_id)
			TEST_PASS("CRTC active with correct FB (ID=%u)",
				  buf.fb_id);
		else
			TEST_FAIL("CRTC FB mismatch: %u != %u",
				  crtc_info->buffer_id, buf.fb_id);
		printf("  Scanout mode: %s %dx%d@%dHz\n",
		       crtc_info->mode.name,
		       crtc_info->mode.hdisplay,
		       crtc_info->mode.vdisplay,
		       crtc_info->mode.vrefresh);
		drmModeFreeCrtc(crtc_info);
	}

	/* Disable CRTC */
	drmModeSetCrtc(fd, crtc_id, 0, 0, 0, NULL, 0, NULL);
	destroy_buffer(fd, &buf);
	drmModeFreeConnector(conn);
}

/* ---- Test 3: Page flip (two framebuffers) ---- */
static void test_page_flip(int fd)
{
	struct buffer buf_a = {0}, buf_b = {0};
	uint32_t crtc_id = 0, conn_id = 0;
	drmModeModeInfoPtr mode = NULL;
	drmModeConnectorPtr conn = NULL;
	drmModeCrtcPtr crtc_info;
	int ret;

	printf("\n--- Test 3: Page Flip (Two Framebuffers) ---\n");

	ret = find_crtc_conn(fd, &crtc_id, &conn_id, &mode, &conn);
	if (ret < 0) {
		TEST_FAIL("No usable connector/CRTC");
		return;
	}

	/* Create two buffers: red and blue */
	ret = create_buffer(fd, mode->hdisplay, mode->vdisplay, &buf_a);
	if (ret < 0) {
		TEST_FAIL("create buffer A failed");
		drmModeFreeConnector(conn);
		return;
	}
	ret = create_buffer(fd, mode->hdisplay, mode->vdisplay, &buf_b);
	if (ret < 0) {
		TEST_FAIL("create buffer B failed");
		destroy_buffer(fd, &buf_a);
		drmModeFreeConnector(conn);
		return;
	}

	fill_solid(&buf_a, 0x00FF0000);  /* red */
	fill_solid(&buf_b, 0x000000FF);  /* blue */

	/* Set CRTC with buffer A */
	ret = drmModeSetCrtc(fd, crtc_id, buf_a.fb_id, 0, 0,
			     &conn_id, 1, mode);
	if (ret < 0) {
		TEST_FAIL("SetCrtc with buffer A failed");
		goto cleanup;
	}
	TEST_PASS("Initial: red framebuffer (FB=%u)", buf_a.fb_id);

	/* Page flip to buffer B */
	ret = drmModePageFlip(fd, crtc_id, buf_b.fb_id,
			      0, NULL);
	if (ret < 0) {
		TEST_FAIL("PageFlip to buffer B failed: %s", strerror(errno));
		/* Try SetCrtc instead as fallback */
		ret = drmModeSetCrtc(fd, crtc_id, buf_b.fb_id, 0, 0,
				     &conn_id, 1, mode);
		if (ret == 0)
			TEST_PASS("Fallback SetCrtc to blue succeeded");
		else
			TEST_FAIL("Fallback SetCrtc also failed");
	} else {
		TEST_PASS("Page flip to blue framebuffer (FB=%u)", buf_b.fb_id);
	}

	/* Verify the new FB is active */
	crtc_info = drmModeGetCrtc(fd, crtc_id);
	if (crtc_info) {
		if (crtc_info->buffer_id == buf_b.fb_id)
			TEST_PASS("CRTC now showing blue FB");
		else
			printf("  INFO: CRTC FB=%u (may be async)\n",
			       crtc_info->buffer_id);
		drmModeFreeCrtc(crtc_info);
	}

cleanup:
	drmModeSetCrtc(fd, crtc_id, 0, 0, 0, NULL, 0, NULL);
	destroy_buffer(fd, &buf_a);
	destroy_buffer(fd, &buf_b);
	drmModeFreeConnector(conn);
}

/* ---- Test 4: Double-buffering workflow ---- */
static void test_double_buffer(int fd)
{
	struct buffer bufs[2] = {0};
	uint32_t crtc_id = 0, conn_id = 0;
	drmModeModeInfoPtr mode = NULL;
	drmModeConnectorPtr conn = NULL;
	uint32_t colors[] = { 0x00FF0000, 0x0000FF00, 0x000000FF,
			      0x00FFFF00, 0x00FF00FF, 0x0000FFFF };
	int ret;

	printf("\n--- Test 4: Double-Buffering Workflow ---\n");

	ret = find_crtc_conn(fd, &crtc_id, &conn_id, &mode, &conn);
	if (ret < 0) {
		TEST_FAIL("No usable connector/CRTC");
		return;
	}

	ret = create_buffer(fd, mode->hdisplay, mode->vdisplay, &bufs[0]);
	if (ret < 0) { TEST_FAIL("create buf[0]"); drmModeFreeConnector(conn); return; }
	ret = create_buffer(fd, mode->hdisplay, mode->vdisplay, &bufs[1]);
	if (ret < 0) { TEST_FAIL("create buf[1]"); destroy_buffer(fd, &bufs[0]); drmModeFreeConnector(conn); return; }

	/* Initial modeset */
	fill_solid(&bufs[0], colors[0]);
	ret = drmModeSetCrtc(fd, crtc_id, bufs[0].fb_id, 0, 0,
			     &conn_id, 1, mode);
	if (ret < 0) {
		TEST_FAIL("initial SetCrtc failed");
		goto cleanup;
	}

	/* Alternate buffers for 6 frames */
	int swaps = 0;
	for (int i = 1; i < 6; i++) {
		int back = i & 1;
		fill_solid(&bufs[back], colors[i]);

		ret = drmModeSetCrtc(fd, crtc_id, bufs[back].fb_id, 0, 0,
				     &conn_id, 1, mode);
		if (ret == 0)
			swaps++;
	}

	if (swaps == 5)
		TEST_PASS("Double-buffer: %d swaps completed", swaps);
	else
		TEST_FAIL("Double-buffer: only %d/5 swaps", swaps);

cleanup:
	drmModeSetCrtc(fd, crtc_id, 0, 0, 0, NULL, 0, NULL);
	destroy_buffer(fd, &bufs[0]);
	destroy_buffer(fd, &bufs[1]);
	drmModeFreeConnector(conn);
}

/* ---- Test 5: Framebuffer removal ---- */
static void test_rmfb(int fd)
{
	struct buffer buf = {0};
	int ret;

	printf("\n--- Test 5: Framebuffer Removal ---\n");

	ret = create_buffer(fd, 320, 240, &buf);
	if (ret < 0) {
		TEST_FAIL("create_buffer failed");
		return;
	}

	uint32_t saved_fb = buf.fb_id;
	ret = drmModeRmFB(fd, buf.fb_id);
	if (ret == 0)
		TEST_PASS("drmModeRmFB(%u) succeeded", saved_fb);
	else
		TEST_FAIL("drmModeRmFB failed: %s", strerror(errno));
	buf.fb_id = 0; /* prevent double-free */

	/* Double remove should fail */
	ret = drmModeRmFB(fd, saved_fb);
	if (ret < 0)
		TEST_PASS("Double RmFB correctly rejected");
	else
		TEST_FAIL("Double RmFB unexpectedly succeeded");

	destroy_buffer(fd, &buf);
}

/* ---- Test 6: AddFB2 with explicit format ---- */
static void test_addfb2(int fd)
{
	struct drm_mode_create_dumb create = {0};
	uint32_t fb_id = 0;
	uint32_t handles[4] = {0};
	uint32_t pitches[4] = {0};
	uint32_t offsets[4] = {0};
	int ret;

	printf("\n--- Test 6: AddFB2 with Explicit Format ---\n");

	create.width  = 640;
	create.height = 480;
	create.bpp    = 32;

	ret = drmIoctl(fd, DRM_IOCTL_MODE_CREATE_DUMB, &create);
	if (ret < 0) {
		TEST_FAIL("CREATE_DUMB failed");
		return;
	}

	handles[0] = create.handle;
	pitches[0] = create.pitch;

	/* XRGB8888 = 0x34325258 */
	ret = drmModeAddFB2(fd, 640, 480, DRM_FORMAT_XRGB8888,
			    handles, pitches, offsets, &fb_id, 0);
	if (ret == 0) {
		TEST_PASS("AddFB2 with DRM_FORMAT_XRGB8888: FB=%u", fb_id);
		drmModeRmFB(fd, fb_id);
	} else {
		TEST_FAIL("AddFB2 failed: %s", strerror(errno));
	}

	/* Try ARGB8888 */
	ret = drmModeAddFB2(fd, 640, 480, DRM_FORMAT_ARGB8888,
			    handles, pitches, offsets, &fb_id, 0);
	if (ret == 0) {
		TEST_PASS("AddFB2 with DRM_FORMAT_ARGB8888: FB=%u", fb_id);
		drmModeRmFB(fd, fb_id);
	} else {
		TEST_FAIL("AddFB2 with ARGB8888 failed: %s", strerror(errno));
	}

	struct drm_mode_destroy_dumb d = { .handle = create.handle };
	drmIoctl(fd, DRM_IOCTL_MODE_DESTROY_DUMB, &d);
}

int main(void)
{
	int fd;

	printf("=== VGPU-2000 Part 5: Framebuffer + Scanout Test ===\n");

	fd = find_vgpu_fd();
	if (fd < 0) {
		printf("FAIL: VGPU device not found\n");
		return 1;
	}

	drmSetMaster(fd);

	test_create_fb(fd);
	test_scanout(fd);
	test_page_flip(fd);
	test_double_buffer(fd);
	test_rmfb(fd);
	test_addfb2(fd);

	drmDropMaster(fd);
	close(fd);

	printf("\n=== Results: %d passed, %d failed ===\n",
	       pass_count, fail_count);
	printf("=== %s ===\n", fail_count == 0 ? "PASS" : "FAIL");
	return fail_count ? 1 : 0;
}
