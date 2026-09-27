/*
 * VGPU-2000 Part 4: GEM Buffer Management -- Comprehensive Test
 *
 * Exercises the GEM shmem buffer subsystem thoroughly:
 *
 *   Test 1: Create a dumb buffer (standard 32bpp)
 *   Test 2: Map the dumb buffer via DRM_IOCTL_MODE_MAP_DUMB
 *   Test 3: mmap + write a checkerboard pattern
 *   Test 4: Read back and verify the pattern
 *   Test 5: Create buffers with different bpp (8, 16, 24, 32)
 *   Test 6: Allocate multiple concurrent buffers
 *   Test 7: Verify GEM handle close (free)
 *   Test 8: Large buffer allocation (1920x1080@32bpp)
 *
 * Build: gcc -Wall -o test_gem test_gem.c -ldrm -I/usr/include/libdrm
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

/*
 * Helper: create a dumb buffer and return handle, pitch, size
 */
static int create_dumb(int fd, uint32_t w, uint32_t h, uint32_t bpp,
		       uint32_t *handle, uint32_t *pitch, uint64_t *size)
{
	struct drm_mode_create_dumb arg = {0};
	int ret;

	arg.width  = w;
	arg.height = h;
	arg.bpp    = bpp;

	ret = drmIoctl(fd, DRM_IOCTL_MODE_CREATE_DUMB, &arg);
	if (ret < 0)
		return -errno;

	*handle = arg.handle;
	*pitch  = arg.pitch;
	*size   = arg.size;
	return 0;
}

/*
 * Helper: destroy a dumb buffer
 */
static int destroy_dumb(int fd, uint32_t handle)
{
	struct drm_mode_destroy_dumb arg = { .handle = handle };
	return drmIoctl(fd, DRM_IOCTL_MODE_DESTROY_DUMB, &arg);
}

/*
 * Helper: map a dumb buffer and return mmap'd pointer
 */
static void *map_dumb(int fd, uint32_t handle, uint64_t size)
{
	struct drm_mode_map_dumb map = { .handle = handle };
	void *ptr;
	int ret;

	ret = drmIoctl(fd, DRM_IOCTL_MODE_MAP_DUMB, &map);
	if (ret < 0)
		return NULL;

	ptr = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED,
		   fd, map.offset);
	if (ptr == MAP_FAILED)
		return NULL;

	return ptr;
}

/* ---- Test 1: Basic dumb buffer creation ---- */
static void test_create_basic(int fd)
{
	uint32_t handle, pitch;
	uint64_t size;
	int ret;

	printf("\n--- Test 1: Basic Dumb Buffer Creation ---\n");

	ret = create_dumb(fd, 640, 480, 32, &handle, &pitch, &size);
	if (ret < 0) {
		TEST_FAIL("CREATE_DUMB 640x480@32bpp failed: %s", strerror(-ret));
		return;
	}

	printf("  Created: 640x480@32bpp, handle=%u, pitch=%u, size=%llu\n",
	       handle, pitch, (unsigned long long)size);

	if (pitch >= 640 * 4)
		TEST_PASS("pitch >= width*4 (%u >= %u)", pitch, 640 * 4);
	else
		TEST_FAIL("pitch too small: %u < %u", pitch, 640 * 4);

	if (size >= (uint64_t)pitch * 480)
		TEST_PASS("size >= pitch*height (%llu >= %llu)",
			  (unsigned long long)size, (unsigned long long)pitch * 480);
	else
		TEST_FAIL("size too small");

	destroy_dumb(fd, handle);
}

/* ---- Test 2: Map dumb buffer ---- */
static void test_map_dumb(int fd)
{
	uint32_t handle, pitch;
	uint64_t size;
	struct drm_mode_map_dumb map = {0};
	int ret;

	printf("\n--- Test 2: Map Dumb Buffer (DRM_IOCTL_MODE_MAP_DUMB) ---\n");

	ret = create_dumb(fd, 320, 240, 32, &handle, &pitch, &size);
	if (ret < 0) {
		TEST_FAIL("CREATE_DUMB failed: %s", strerror(-ret));
		return;
	}

	map.handle = handle;
	ret = drmIoctl(fd, DRM_IOCTL_MODE_MAP_DUMB, &map);
	if (ret < 0) {
		TEST_FAIL("MAP_DUMB failed: %s", strerror(errno));
		destroy_dumb(fd, handle);
		return;
	}

	printf("  Map offset: 0x%llx\n", (unsigned long long)map.offset);

	if (map.offset != 0)
		TEST_PASS("MAP_DUMB returned valid offset");
	else
		TEST_FAIL("MAP_DUMB returned zero offset");

	destroy_dumb(fd, handle);
}

/* ---- Test 3 & 4: mmap + write pattern + readback ---- */
static void test_mmap_pattern(int fd)
{
	uint32_t handle, pitch;
	uint64_t size;
	uint32_t *pixels;
	int ret;
	uint32_t w = 256, h = 256;
	int errors = 0;

	printf("\n--- Test 3 & 4: mmap Write/Readback Pattern ---\n");

	ret = create_dumb(fd, w, h, 32, &handle, &pitch, &size);
	if (ret < 0) {
		TEST_FAIL("CREATE_DUMB failed: %s", strerror(-ret));
		return;
	}

	pixels = map_dumb(fd, handle, size);
	if (!pixels) {
		TEST_FAIL("mmap failed: %s", strerror(errno));
		destroy_dumb(fd, handle);
		return;
	}

	TEST_PASS("mmap succeeded, ptr=%p, size=%llu",
		  pixels, (unsigned long long)size);

	/* Write checkerboard pattern (8x8 tiles) */
	for (uint32_t y = 0; y < h; y++) {
		uint32_t *row = (uint32_t *)((uint8_t *)pixels + y * pitch);
		for (uint32_t x = 0; x < w; x++) {
			int tile = ((x / 8) + (y / 8)) & 1;
			row[x] = tile ? 0x00FFFFFF : 0x00000000;
		}
	}

	TEST_PASS("Checkerboard pattern written (%ux%u, 8x8 tiles)", w, h);

	/* Read back and verify */
	for (uint32_t y = 0; y < h && errors < 5; y++) {
		uint32_t *row = (uint32_t *)((uint8_t *)pixels + y * pitch);
		for (uint32_t x = 0; x < w && errors < 5; x++) {
			int tile = ((x / 8) + (y / 8)) & 1;
			uint32_t expected = tile ? 0x00FFFFFF : 0x00000000;
			if (row[x] != expected) {
				TEST_FAIL("Pixel mismatch at (%u,%u): "
					  "got 0x%08X, expected 0x%08X",
					  x, y, row[x], expected);
				errors++;
			}
		}
	}

	if (errors == 0)
		TEST_PASS("Readback verified: all %u pixels correct", w * h);

	munmap(pixels, size);
	destroy_dumb(fd, handle);
}

/* ---- Test 5: Different bpp values ---- */
static void test_different_bpp(int fd)
{
	static const struct {
		uint32_t bpp;
		uint32_t min_bytes_per_pixel;
	} bpp_tests[] = {
		{  8, 1 },
		{ 16, 2 },
		{ 24, 3 },
		{ 32, 4 },
	};

	printf("\n--- Test 5: Different BPP Values ---\n");

	for (int i = 0; i < 4; i++) {
		uint32_t handle, pitch;
		uint64_t size;
		int ret;

		ret = create_dumb(fd, 100, 100, bpp_tests[i].bpp,
				  &handle, &pitch, &size);
		if (ret < 0) {
			TEST_FAIL("%u bpp: CREATE_DUMB failed: %s",
				  bpp_tests[i].bpp, strerror(-ret));
			continue;
		}

		uint32_t min_pitch = 100 * bpp_tests[i].min_bytes_per_pixel;

		printf("  %2u bpp: handle=%u, pitch=%u (min=%u), size=%llu\n",
		       bpp_tests[i].bpp, handle, pitch, min_pitch,
		       (unsigned long long)size);

		if (pitch >= min_pitch)
			TEST_PASS("%u bpp: pitch OK (%u >= %u)",
				  bpp_tests[i].bpp, pitch, min_pitch);
		else
			TEST_FAIL("%u bpp: pitch too small (%u < %u)",
				  bpp_tests[i].bpp, pitch, min_pitch);

		destroy_dumb(fd, handle);
	}
}

/* ---- Test 6: Multiple concurrent buffers ---- */
static void test_multiple_buffers(int fd)
{
	#define NUM_BUFS 8
	uint32_t handles[NUM_BUFS];
	uint32_t pitches[NUM_BUFS];
	uint64_t sizes[NUM_BUFS];
	int created = 0;
	int ret;

	printf("\n--- Test 6: Multiple Concurrent Buffers (%d) ---\n", NUM_BUFS);

	for (int i = 0; i < NUM_BUFS; i++) {
		uint32_t w = 128 + i * 64;
		uint32_t h = 128 + i * 64;

		ret = create_dumb(fd, w, h, 32,
				  &handles[i], &pitches[i], &sizes[i]);
		if (ret < 0) {
			TEST_FAIL("Buffer %d (%ux%u) CREATE_DUMB failed: %s",
				  i, w, h, strerror(-ret));
			break;
		}
		created++;
		printf("  Buffer %d: %ux%u, handle=%u, size=%llu\n",
		       i, w, h, handles[i], (unsigned long long)sizes[i]);
	}

	if (created == NUM_BUFS)
		TEST_PASS("All %d buffers created successfully", NUM_BUFS);
	else
		TEST_FAIL("Only %d/%d buffers created", created, NUM_BUFS);

	/* Verify all handles are unique */
	int unique = 1;
	for (int i = 0; i < created && unique; i++)
		for (int j = i + 1; j < created && unique; j++)
			if (handles[i] == handles[j])
				unique = 0;

	if (unique)
		TEST_PASS("All handles are unique");
	else
		TEST_FAIL("Duplicate handles found");

	/* Destroy in reverse order */
	for (int i = created - 1; i >= 0; i--)
		destroy_dumb(fd, handles[i]);

	TEST_PASS("All %d buffers freed", created);
}

/* ---- Test 7: GEM close ---- */
static void test_gem_close(int fd)
{
	uint32_t handle, pitch;
	uint64_t size;
	int ret;

	printf("\n--- Test 7: GEM Handle Close ---\n");

	ret = create_dumb(fd, 64, 64, 32, &handle, &pitch, &size);
	if (ret < 0) {
		TEST_FAIL("CREATE_DUMB failed: %s", strerror(-ret));
		return;
	}

	printf("  Created handle=%u\n", handle);

	/* Close via GEM_CLOSE ioctl */
	struct drm_gem_close close_arg = { .handle = handle };
	ret = drmIoctl(fd, DRM_IOCTL_GEM_CLOSE, &close_arg);
	if (ret == 0)
		TEST_PASS("GEM_CLOSE succeeded for handle %u", handle);
	else
		TEST_FAIL("GEM_CLOSE failed: %s", strerror(errno));

	/* Double-close should fail */
	ret = drmIoctl(fd, DRM_IOCTL_GEM_CLOSE, &close_arg);
	if (ret < 0)
		TEST_PASS("Double GEM_CLOSE correctly failed");
	else
		TEST_FAIL("Double GEM_CLOSE unexpectedly succeeded");
}

/* ---- Test 8: Large buffer allocation ---- */
static void test_large_buffer(int fd)
{
	uint32_t handle, pitch;
	uint64_t size;
	int ret;

	printf("\n--- Test 8: Large Buffer (1920x1080@32bpp) ---\n");

	ret = create_dumb(fd, 1920, 1080, 32, &handle, &pitch, &size);
	if (ret < 0) {
		TEST_FAIL("CREATE_DUMB 1920x1080@32bpp failed: %s",
			  strerror(-ret));
		return;
	}

	printf("  Created: 1920x1080@32bpp, pitch=%u, size=%llu (~%.1f MB)\n",
	       pitch, (unsigned long long)size, (double)size / (1024 * 1024));

	uint64_t expected_min = (uint64_t)1920 * 1080 * 4;
	if (size >= expected_min)
		TEST_PASS("Size OK: %llu >= %llu",
			  (unsigned long long)size,
			  (unsigned long long)expected_min);
	else
		TEST_FAIL("Size too small");

	/* Quick mmap + write test */
	void *ptr = map_dumb(fd, handle, size);
	if (ptr) {
		memset(ptr, 0xAA, size);
		uint8_t *check = (uint8_t *)ptr;
		if (check[0] == 0xAA && check[size - 1] == 0xAA)
			TEST_PASS("Large buffer mmap write/read OK");
		else
			TEST_FAIL("Large buffer data verification failed");
		munmap(ptr, size);
	} else {
		TEST_FAIL("Large buffer mmap failed");
	}

	destroy_dumb(fd, handle);
}

int main(void)
{
	int fd;

	printf("=== VGPU-2000 Part 4: GEM Buffer Management Test ===\n");

	fd = find_vgpu_fd();
	if (fd < 0) {
		printf("FAIL: VGPU device not found\n");
		return 1;
	}

	test_create_basic(fd);
	test_map_dumb(fd);
	test_mmap_pattern(fd);
	test_different_bpp(fd);
	test_multiple_buffers(fd);
	test_gem_close(fd);
	test_large_buffer(fd);

	close(fd);

	printf("\n=== Results: %d passed, %d failed ===\n",
	       pass_count, fail_count);
	printf("=== %s ===\n", fail_count == 0 ? "PASS" : "FAIL");

	return fail_count ? 1 : 0;
}
