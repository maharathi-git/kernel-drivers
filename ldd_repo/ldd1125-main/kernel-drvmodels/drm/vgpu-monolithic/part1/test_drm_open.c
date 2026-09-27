/*
 * VGPU-2000 Part 1: DRM Device Registration Test
 *
 * Scans /dev/dri/card0..card9, opens each, queries the driver version
 * via drmGetVersion(), and looks for driver name "vgpu".
 *
 * Build: gcc -Wall -o test_drm_open test_drm_open.c -ldrm -I/usr/include/libdrm
 */

#include <stdio.h>
#include <fcntl.h>
#include <unistd.h>
#include <string.h>
#include <xf86drm.h>

int main(void)
{
	int fd;
	drmVersionPtr ver;
	char path[32];

	printf("=== VGPU-2000 Part 1: DRM Device Registration Test ===\n\n");

	/* Scan for our device */
	for (int i = 0; i < 10; i++) {
		snprintf(path, sizeof(path), "/dev/dri/card%d", i);
		fd = open(path, O_RDWR);
		if (fd < 0)
			continue;

		ver = drmGetVersion(fd);
		if (ver && strcmp(ver->name, "vgpu") == 0) {
			printf("Found VGPU-2000 at %s\n\n", path);
			printf("  Driver:      %s\n", ver->name);
			printf("  Description: %s\n", ver->desc);
			printf("  Version:     %d.%d.%d\n",
			       ver->version_major,
			       ver->version_minor,
			       ver->version_patchlevel);
			printf("  Date:        %s\n", ver->date);
			drmFreeVersion(ver);
			close(fd);
			printf("\n=== Result: PASS ===\n");
			return 0;
		}
		if (ver)
			drmFreeVersion(ver);
		close(fd);
	}

	printf("FAIL: VGPU-2000 device not found\n");
	printf("\n=== Result: FAIL ===\n");
	return 1;
}
