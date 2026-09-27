/*
 * VGPU-2000 Part 3: Simple Display Pipe -- Modesetting Test
 *
 * Uses libdrm to exercise the full modesetting path:
 *   1. Find the VGPU device
 *   2. Enumerate resources (CRTCs, connectors, encoders)
 *   3. Find a connected connector with modes
 *   4. Create a dumb buffer
 *   5. Add a framebuffer
 *   6. Set CRTC with the preferred mode
 *   7. Verify CRTC is active
 *   8. Clean up
 *
 * Build: gcc -Wall -o test_modeset test_modeset.c -ldrm -I/usr/include/libdrm
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <sys/ioctl.h>

#include <xf86drm.h>
#include <xf86drmMode.h>

static int find_vgpu_fd(char *path_out, size_t path_len)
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
			if (path_out)
				snprintf(path_out, path_len, "%s", path);
			drmFreeVersion(ver);
			return fd;
		}
		if (ver)
			drmFreeVersion(ver);
		close(fd);
	}
	return -1;
}

int main(void)
{
	char dev_path[64] = {0};
	int fd, ret;
	int result = 1;  /* assume failure */

	drmModeResPtr res = NULL;
	drmModeConnectorPtr conn = NULL;
	drmModeCrtcPtr crtc_info = NULL;
	uint32_t crtc_id = 0, conn_id = 0, fb_id = 0;
	struct drm_mode_create_dumb create = {0};
	struct drm_mode_destroy_dumb destroy = {0};
	drmModeModeInfoPtr mode = NULL;
	int found_mode = 0;

	printf("=== VGPU-2000 Part 3: Simple Display Pipe Test ===\n\n");

	/* Step 1: Find VGPU device */
	fd = find_vgpu_fd(dev_path, sizeof(dev_path));
	if (fd < 0) {
		printf("FAIL: VGPU device not found\n");
		return 1;
	}
	printf("[1] Found VGPU at %s\n", dev_path);

	/* Need master for modesetting */
	ret = drmSetMaster(fd);
	if (ret < 0) {
		printf("WARN: drmSetMaster failed (%s) -- trying anyway\n",
		       strerror(errno));
	}

	/* Step 2: Get resources */
	res = drmModeGetResources(fd);
	if (!res) {
		printf("FAIL: drmModeGetResources failed\n");
		goto out;
	}

	printf("[2] Resources: %d CRTCs, %d connectors, %d encoders\n",
	       res->count_crtcs, res->count_connectors, res->count_encoders);

	if (res->count_crtcs < 1) {
		printf("FAIL: No CRTCs found\n");
		goto out;
	}

	crtc_id = res->crtcs[0];
	printf("    Using CRTC ID: %u\n", crtc_id);

	/* Step 3: Find connected connector with modes */
	for (int i = 0; i < res->count_connectors; i++) {
		conn = drmModeGetConnector(fd, res->connectors[i]);
		if (!conn)
			continue;

		if (conn->connection == DRM_MODE_CONNECTED &&
		    conn->count_modes > 0) {
			conn_id = conn->connector_id;
			break;
		}
		drmModeFreeConnector(conn);
		conn = NULL;
	}

	if (!conn) {
		printf("FAIL: No connected connector with modes found\n");
		goto out;
	}

	printf("[3] Connector %u: %s, %d modes\n",
	       conn_id,
	       conn->connection == DRM_MODE_CONNECTED ? "connected" : "disconnected",
	       conn->count_modes);

	/* Step 4: Print modes and pick preferred */
	printf("[4] Available modes:\n");
	for (int i = 0; i < conn->count_modes; i++) {
		drmModeModeInfoPtr m = &conn->modes[i];
		printf("    %d: %s %dx%d@%dHz%s\n", i, m->name,
		       m->hdisplay, m->vdisplay, m->vrefresh,
		       (m->type & DRM_MODE_TYPE_PREFERRED) ? " (preferred)" : "");
		if (!found_mode && (m->type & DRM_MODE_TYPE_PREFERRED)) {
			mode = m;
			found_mode = 1;
		}
	}
	if (!found_mode && conn->count_modes > 0) {
		mode = &conn->modes[0];
		found_mode = 1;
	}
	if (!found_mode) {
		printf("FAIL: No usable mode\n");
		goto out;
	}
	printf("    Selected: %s %dx%d@%dHz\n",
	       mode->name, mode->hdisplay, mode->vdisplay, mode->vrefresh);

	/* Step 5: Create dumb buffer */
	create.width  = mode->hdisplay;
	create.height = mode->vdisplay;
	create.bpp    = 32;

	ret = drmIoctl(fd, DRM_IOCTL_MODE_CREATE_DUMB, &create);
	if (ret < 0) {
		printf("FAIL: CREATE_DUMB failed: %s\n", strerror(errno));
		goto out;
	}
	printf("[5] Dumb buffer: %ux%u, pitch=%u, size=%llu, handle=%u\n",
	       create.width, create.height, create.pitch,
	       (unsigned long long)create.size, create.handle);

	/* Step 6: Add framebuffer */
	ret = drmModeAddFB(fd, create.width, create.height, 24, 32,
			   create.pitch, create.handle, &fb_id);
	if (ret < 0) {
		printf("FAIL: drmModeAddFB failed: %s\n", strerror(errno));
		goto out_destroy;
	}
	printf("[6] Framebuffer ID: %u\n", fb_id);

	/* Step 7: Set CRTC */
	ret = drmModeSetCrtc(fd, crtc_id, fb_id, 0, 0,
			     &conn_id, 1, mode);
	if (ret < 0) {
		printf("FAIL: drmModeSetCrtc failed: %s\n", strerror(errno));
		goto out_rmfb;
	}
	printf("[7] CRTC set successfully\n");

	/* Step 8: Verify CRTC is active */
	crtc_info = drmModeGetCrtc(fd, crtc_id);
	if (!crtc_info) {
		printf("FAIL: drmModeGetCrtc failed\n");
		goto out_disable;
	}

	printf("[8] CRTC verification:\n");
	printf("    Active mode: %s %dx%d@%dHz\n",
	       crtc_info->mode.name,
	       crtc_info->mode.hdisplay,
	       crtc_info->mode.vdisplay,
	       crtc_info->mode.vrefresh);
	printf("    FB ID: %u\n", crtc_info->buffer_id);

	if (crtc_info->buffer_id == fb_id &&
	    crtc_info->mode.hdisplay == mode->hdisplay &&
	    crtc_info->mode.vdisplay == mode->vdisplay) {
		printf("[8] CRTC active and mode matches -- OK\n");
		result = 0;  /* PASS */
	} else {
		printf("[8] FAIL: CRTC state mismatch\n");
	}

	drmModeFreeCrtc(crtc_info);

	/* Step 9: Clean up -- disable CRTC */
out_disable:
	ret = drmModeSetCrtc(fd, crtc_id, 0, 0, 0, NULL, 0, NULL);
	if (ret < 0)
		printf("WARN: disable CRTC failed: %s\n", strerror(errno));
	else
		printf("[9] CRTC disabled\n");

out_rmfb:
	drmModeRmFB(fd, fb_id);

out_destroy:
	destroy.handle = create.handle;
	drmIoctl(fd, DRM_IOCTL_MODE_DESTROY_DUMB, &destroy);
	printf("[9] Dumb buffer destroyed\n");

out:
	if (conn)
		drmModeFreeConnector(conn);
	if (res)
		drmModeFreeResources(res);

	drmDropMaster(fd);
	close(fd);

	/* Step 10: Report */
	printf("\n=== Result: %s ===\n", result == 0 ? "PASS" : "FAIL");
	return result;
}
