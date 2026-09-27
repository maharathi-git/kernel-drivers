/*
 * VGPU-2000 Part 7: EDID & Connector Detection Test
 *
 * Exercises EDID parsing and connector detection:
 *
 *   Test 1: Connector type is VGA (not Virtual)
 *   Test 2: Connector status is "connected"
 *   Test 3: EDID present -- connector has modes from EDID
 *   Test 4: EDID property blob -- first 8 bytes match EDID header
 *   Test 5: Mode from EDID -- at least one mode is 1024x768
 *   Test 6: Monitor name -- EDID descriptor contains "VGPU-2000"
 *   Test 7: SetCrtc with EDID mode -- modeset succeeds
 *
 * Build: gcc -Wall -o test_edid test_edid.c -ldrm -I/usr/include/libdrm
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

static drmModeConnectorPtr find_vgpu_connector(int fd, drmModeResPtr res)
{
	for (int i = 0; i < res->count_connectors; i++) {
		drmModeConnectorPtr c = drmModeGetConnector(fd, res->connectors[i]);
		if (c)
			return c;
	}
	return NULL;
}

/* ---- Test 1: Connector Type is VGA ---- */
static void test_connector_type(drmModeConnectorPtr conn)
{
	printf("\n--- Test 1: Connector Type ---\n");

	printf("  Connector type: %u", conn->connector_type);
	if (conn->connector_type == DRM_MODE_CONNECTOR_VGA) {
		printf(" (VGA)\n");
		TEST_PASS("Connector type is VGA");
	} else if (conn->connector_type == DRM_MODE_CONNECTOR_VIRTUAL) {
		printf(" (Virtual)\n");
		TEST_FAIL("Connector type is Virtual (expected VGA)");
	} else {
		printf(" (other)\n");
		TEST_FAIL("Connector type is %u (expected VGA=%d)",
			  conn->connector_type, DRM_MODE_CONNECTOR_VGA);
	}
}

/* ---- Test 2: Connector Status ---- */
static void test_connector_status(drmModeConnectorPtr conn)
{
	printf("\n--- Test 2: Connector Status ---\n");

	printf("  Status: %u", conn->connection);
	if (conn->connection == DRM_MODE_CONNECTED) {
		printf(" (connected)\n");
		TEST_PASS("Connector status is connected");
	} else if (conn->connection == DRM_MODE_DISCONNECTED) {
		printf(" (disconnected)\n");
		TEST_FAIL("Connector is disconnected (expected connected)");
	} else {
		printf(" (unknown)\n");
		TEST_FAIL("Connector status unknown (%u)", conn->connection);
	}
}

/* ---- Test 3: EDID Present (modes available) ---- */
static void test_edid_present(drmModeConnectorPtr conn)
{
	printf("\n--- Test 3: EDID Present ---\n");

	printf("  Mode count: %d\n", conn->count_modes);
	if (conn->count_modes > 0) {
		TEST_PASS("Connector has %d mode(s) from EDID", conn->count_modes);
		for (int i = 0; i < conn->count_modes && i < 5; i++) {
			printf("    [%d] %s %dx%d@%dHz\n", i,
			       conn->modes[i].name,
			       conn->modes[i].hdisplay,
			       conn->modes[i].vdisplay,
			       conn->modes[i].vrefresh);
		}
	} else {
		TEST_FAIL("No modes available (EDID not parsed?)");
	}
}

/* ---- Test 4: EDID Property Blob Header ---- */
static void test_edid_property(int fd, drmModeConnectorPtr conn)
{
	static const uint8_t edid_header[] = {0x00, 0xFF, 0xFF, 0xFF,
					      0xFF, 0xFF, 0xFF, 0x00};
	drmModeObjectPropertiesPtr props;
	int found_edid = 0;

	printf("\n--- Test 4: EDID Property Blob ---\n");

	props = drmModeObjectGetProperties(fd, conn->connector_id,
					   DRM_MODE_OBJECT_CONNECTOR);
	if (!props) {
		TEST_FAIL("Failed to get connector properties");
		return;
	}

	for (uint32_t i = 0; i < props->count_props; i++) {
		drmModePropertyPtr prop = drmModeGetProperty(fd, props->props[i]);
		if (!prop)
			continue;

		if (strcmp(prop->name, "EDID") == 0 &&
		    (prop->flags & DRM_MODE_PROP_BLOB)) {
			uint64_t blob_id = props->prop_values[i];
			if (blob_id == 0) {
				TEST_FAIL("EDID property exists but blob ID is 0");
				drmModeFreeProperty(prop);
				found_edid = 1;
				break;
			}

			drmModePropertyBlobPtr blob;
			blob = drmModeGetPropertyBlob(fd, blob_id);
			if (!blob) {
				TEST_FAIL("Failed to read EDID blob (ID=%llu)",
					  (unsigned long long)blob_id);
				drmModeFreeProperty(prop);
				found_edid = 1;
				break;
			}

			printf("  EDID blob: ID=%llu, length=%u bytes\n",
			       (unsigned long long)blob_id, blob->length);

			if (blob->length >= 8 &&
			    memcmp(blob->data, edid_header, 8) == 0) {
				TEST_PASS("EDID header matches (00 FF FF FF FF FF FF 00)");
			} else {
				TEST_FAIL("EDID header mismatch");
				if (blob->length >= 8) {
					uint8_t *d = blob->data;
					printf("    Got: %02X %02X %02X %02X %02X %02X %02X %02X\n",
					       d[0], d[1], d[2], d[3],
					       d[4], d[5], d[6], d[7]);
				}
			}

			drmModeFreePropertyBlob(blob);
			drmModeFreeProperty(prop);
			found_edid = 1;
			break;
		}
		drmModeFreeProperty(prop);
	}

	if (!found_edid)
		TEST_FAIL("EDID property not found on connector");

	drmModeFreeObjectProperties(props);
}

/* ---- Test 5: Mode from EDID (1024x768) ---- */
static void test_mode_from_edid(drmModeConnectorPtr conn)
{
	int found = 0;

	printf("\n--- Test 5: Mode from EDID (1024x768) ---\n");

	for (int i = 0; i < conn->count_modes; i++) {
		if (conn->modes[i].hdisplay == 1024 &&
		    conn->modes[i].vdisplay == 768) {
			TEST_PASS("Found 1024x768 mode: %s @%dHz",
				  conn->modes[i].name,
				  conn->modes[i].vrefresh);
			found = 1;
			break;
		}
	}

	if (!found)
		TEST_FAIL("1024x768 mode not found in EDID modes");
}

/* ---- Test 6: Monitor Name from EDID ---- */
static void test_monitor_name(int fd, drmModeConnectorPtr conn)
{
	drmModeObjectPropertiesPtr props;
	int found = 0;

	printf("\n--- Test 6: Monitor Name ---\n");

	props = drmModeObjectGetProperties(fd, conn->connector_id,
					   DRM_MODE_OBJECT_CONNECTOR);
	if (!props) {
		TEST_FAIL("Failed to get connector properties");
		return;
	}

	for (uint32_t i = 0; i < props->count_props; i++) {
		drmModePropertyPtr prop = drmModeGetProperty(fd, props->props[i]);
		if (!prop)
			continue;

		if (strcmp(prop->name, "EDID") == 0 &&
		    (prop->flags & DRM_MODE_PROP_BLOB)) {
			uint64_t blob_id = props->prop_values[i];
			drmModePropertyBlobPtr blob;

			if (blob_id == 0) {
				drmModeFreeProperty(prop);
				break;
			}

			blob = drmModeGetPropertyBlob(fd, blob_id);
			if (!blob || blob->length < 128) {
				TEST_FAIL("EDID blob too short for descriptor parsing");
				if (blob)
					drmModeFreePropertyBlob(blob);
				drmModeFreeProperty(prop);
				break;
			}

			/*
			 * EDID descriptors start at byte 54.  Each descriptor
			 * is 18 bytes.  A monitor name descriptor has tag
			 * 0x00 0x00 0x00 0xFC 0x00 at bytes [0..4].
			 * The name string is at bytes [5..17] (13 chars max),
			 * padded with 0x0A (newline).
			 */
			uint8_t *edid = blob->data;
			char name[14];
			int name_found = 0;

			for (int d = 0; d < 4; d++) {
				int offset = 54 + d * 18;
				if (edid[offset] == 0x00 &&
				    edid[offset + 1] == 0x00 &&
				    edid[offset + 2] == 0x00 &&
				    edid[offset + 3] == 0xFC &&
				    edid[offset + 4] == 0x00) {
					memcpy(name, &edid[offset + 5], 13);
					name[13] = '\0';
					/* Strip trailing newline/padding */
					for (int k = 12; k >= 0; k--) {
						if (name[k] == '\n' ||
						    name[k] == ' ')
							name[k] = '\0';
						else
							break;
					}
					name_found = 1;
					break;
				}
			}

			if (name_found) {
				printf("  Monitor name: \"%s\"\n", name);
				if (strstr(name, "VGPU-2000"))
					TEST_PASS("Monitor name contains \"VGPU-2000\"");
				else
					TEST_FAIL("Monitor name \"%s\" does not contain \"VGPU-2000\"",
						  name);
			} else {
				TEST_FAIL("No monitor name descriptor (tag 0xFC) found in EDID");
			}

			drmModeFreePropertyBlob(blob);
			drmModeFreeProperty(prop);
			found = 1;
			break;
		}
		drmModeFreeProperty(prop);
	}

	if (!found)
		TEST_FAIL("EDID property not found for name parsing");

	drmModeFreeObjectProperties(props);
}

/* ---- Test 7: SetCrtc with EDID mode ---- */
static void test_setcrtc_edid_mode(int fd, drmModeResPtr res,
				   drmModeConnectorPtr conn)
{
	struct drm_mode_create_dumb create = {0};
	struct drm_mode_destroy_dumb destroy = {0};
	uint32_t fb_id = 0;
	uint32_t crtc_id;
	drmModeModeInfoPtr mode;
	int ret;

	printf("\n--- Test 7: SetCrtc with EDID Mode ---\n");

	if (conn->count_modes == 0) {
		TEST_FAIL("No modes available for SetCrtc");
		return;
	}
	if (res->count_crtcs == 0) {
		TEST_FAIL("No CRTCs available");
		return;
	}

	crtc_id = res->crtcs[0];
	mode = &conn->modes[0];

	printf("  Using mode: %s %dx%d@%dHz\n", mode->name,
	       mode->hdisplay, mode->vdisplay, mode->vrefresh);

	/* Create dumb buffer */
	create.width  = mode->hdisplay;
	create.height = mode->vdisplay;
	create.bpp    = 32;

	ret = drmIoctl(fd, DRM_IOCTL_MODE_CREATE_DUMB, &create);
	if (ret < 0) {
		TEST_FAIL("CREATE_DUMB failed: %s", strerror(errno));
		return;
	}

	ret = drmModeAddFB(fd, mode->hdisplay, mode->vdisplay,
			   24, 32, create.pitch, create.handle, &fb_id);
	if (ret < 0) {
		TEST_FAIL("AddFB failed: %s", strerror(errno));
		goto cleanup;
	}

	/* Set CRTC */
	uint32_t conn_id = conn->connector_id;
	ret = drmModeSetCrtc(fd, crtc_id, fb_id, 0, 0,
			     &conn_id, 1, mode);
	if (ret == 0) {
		TEST_PASS("SetCrtc with EDID mode succeeded (%dx%d)",
			  mode->hdisplay, mode->vdisplay);

		/* Verify CRTC is active */
		drmModeCrtcPtr crtc_info = drmModeGetCrtc(fd, crtc_id);
		if (crtc_info) {
			if (crtc_info->buffer_id == fb_id)
				TEST_PASS("CRTC active with correct FB (ID=%u)", fb_id);
			else
				printf("  INFO: CRTC FB=%u (expected %u)\n",
				       crtc_info->buffer_id, fb_id);
			drmModeFreeCrtc(crtc_info);
		}

		/* Disable CRTC */
		drmModeSetCrtc(fd, crtc_id, 0, 0, 0, NULL, 0, NULL);
	} else {
		TEST_FAIL("SetCrtc failed: %s", strerror(errno));
	}

	drmModeRmFB(fd, fb_id);

cleanup:
	destroy.handle = create.handle;
	drmIoctl(fd, DRM_IOCTL_MODE_DESTROY_DUMB, &destroy);
}

int main(void)
{
	int fd;
	drmModeResPtr res;
	drmModeConnectorPtr conn;

	printf("=== VGPU-2000 Part 7: EDID & Connector Detection Test ===\n");

	fd = find_vgpu_fd();
	if (fd < 0) {
		printf("FAIL: VGPU device not found\n");
		return 1;
	}

	drmSetMaster(fd);

	res = drmModeGetResources(fd);
	if (!res) {
		printf("FAIL: drmModeGetResources failed\n");
		close(fd);
		return 1;
	}

	conn = find_vgpu_connector(fd, res);
	if (!conn) {
		printf("FAIL: No connector found\n");
		drmModeFreeResources(res);
		close(fd);
		return 1;
	}

	test_connector_type(conn);
	test_connector_status(conn);
	test_edid_present(conn);
	test_edid_property(fd, conn);
	test_mode_from_edid(conn);
	test_monitor_name(fd, conn);
	test_setcrtc_edid_mode(fd, res, conn);

	drmModeFreeConnector(conn);
	drmModeFreeResources(res);
	drmDropMaster(fd);
	close(fd);

	printf("\n=== Results: %d passed, %d failed ===\n",
	       pass_count, fail_count);
	printf("=== %s ===\n", fail_count == 0 ? "PASS" : "FAIL");
	return fail_count ? 1 : 0;
}
