/*
 * VGPU-2000 Part 2: Mode Configuration + Connector Test
 *
 * Scans /dev/dri/card0..card9 for the "vgpu" driver, then queries
 * DRM resources and enumerates connectors and their display modes.
 *
 * PASS criteria: at least one connector found with >= 3 modes.
 *
 * Build: gcc -Wall -o test_modes test_modes.c -ldrm -I/usr/include/libdrm
 */

#include <stdio.h>
#include <stdlib.h>
#include <fcntl.h>
#include <unistd.h>
#include <string.h>
#include <xf86drm.h>
#include <xf86drmMode.h>

static const char *connector_type_name(uint32_t type)
{
	switch (type) {
	case DRM_MODE_CONNECTOR_VGA:		return "VGA";
	case DRM_MODE_CONNECTOR_DVII:		return "DVI-I";
	case DRM_MODE_CONNECTOR_DVID:		return "DVI-D";
	case DRM_MODE_CONNECTOR_DVIA:		return "DVI-A";
	case DRM_MODE_CONNECTOR_HDMIA:		return "HDMI-A";
	case DRM_MODE_CONNECTOR_HDMIB:		return "HDMI-B";
	case DRM_MODE_CONNECTOR_DisplayPort:	return "DP";
	case DRM_MODE_CONNECTOR_VIRTUAL:	return "Virtual";
	default:				return "Unknown";
	}
}

static const char *connection_status_name(drmModeConnection status)
{
	switch (status) {
	case DRM_MODE_CONNECTED:	return "connected";
	case DRM_MODE_DISCONNECTED:	return "disconnected";
	case DRM_MODE_UNKNOWNCONNECTION:return "unknown";
	default:			return "?";
	}
}

int main(void)
{
	int fd = -1;
	char path[32];
	drmVersionPtr ver;
	drmModeResPtr res;
	drmModeConnectorPtr conn;
	int found_connector = 0;
	int max_modes = 0;

	printf("=== VGPU-2000 Part 2: Mode Configuration + Connector Test ===\n\n");

	/* Find the vgpu device */
	for (int i = 0; i < 10; i++) {
		snprintf(path, sizeof(path), "/dev/dri/card%d", i);
		fd = open(path, O_RDWR);
		if (fd < 0)
			continue;

		ver = drmGetVersion(fd);
		if (ver && strcmp(ver->name, "vgpu") == 0) {
			printf("Found VGPU-2000 at %s\n", path);
			printf("  Driver:  %s  v%d.%d.%d\n\n",
			       ver->name, ver->version_major,
			       ver->version_minor, ver->version_patchlevel);
			drmFreeVersion(ver);
			break;
		}
		if (ver)
			drmFreeVersion(ver);
		close(fd);
		fd = -1;
	}

	if (fd < 0) {
		printf("FAIL: VGPU-2000 device not found\n");
		printf("\n=== Result: FAIL ===\n");
		return 1;
	}

	/* Query DRM resources */
	res = drmModeGetResources(fd);
	if (!res) {
		printf("FAIL: drmModeGetResources() returned NULL\n");
		printf("\n=== Result: FAIL ===\n");
		close(fd);
		return 1;
	}

	printf("DRM Resources:\n");
	printf("  CRTCs:      %d\n", res->count_crtcs);
	printf("  Encoders:   %d\n", res->count_encoders);
	printf("  Connectors: %d\n", res->count_connectors);
	printf("  FBs:        %d\n\n", res->count_fbs);

	/* Enumerate connectors */
	for (int i = 0; i < res->count_connectors; i++) {
		conn = drmModeGetConnector(fd, res->connectors[i]);
		if (!conn) {
			printf("  Connector %u: failed to query\n",
			       res->connectors[i]);
			continue;
		}

		found_connector = 1;
		if (conn->count_modes > max_modes)
			max_modes = conn->count_modes;

		printf("Connector %u:\n", conn->connector_id);
		printf("  Type:       %s (%u)\n",
		       connector_type_name(conn->connector_type),
		       conn->connector_type);
		printf("  Status:     %s\n",
		       connection_status_name(conn->connection));
		printf("  Modes:      %d\n", conn->count_modes);

		for (int m = 0; m < conn->count_modes; m++) {
			drmModeModeInfoPtr mode = &conn->modes[m];
			printf("    [%d] %-14s %4ux%-4u @ %uHz  type=0x%x",
			       m, mode->name, mode->hdisplay, mode->vdisplay,
			       mode->vrefresh, mode->type);
			if (mode->type & DRM_MODE_TYPE_PREFERRED)
				printf(" (preferred)");
			printf("\n");
		}
		printf("\n");

		drmModeFreeConnector(conn);
	}

	drmModeFreeResources(res);
	close(fd);

	/* Verdict */
	if (found_connector && max_modes >= 3) {
		printf("Connector found with %d modes (>= 3 required)\n", max_modes);
		printf("\n=== Result: PASS ===\n");
		return 0;
	}

	if (!found_connector)
		printf("FAIL: No connectors found\n");
	else
		printf("FAIL: Only %d modes (need >= 3)\n", max_modes);

	printf("\n=== Result: FAIL ===\n");
	return 1;
}
