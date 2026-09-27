#include <linux/module.h>
#include <linux/export-internal.h>
#include <linux/compiler.h>

MODULE_INFO(name, KBUILD_MODNAME);

__visible struct module __this_module
__section(".gnu.linkonce.this_module") = {
	.name = KBUILD_MODNAME,
	.init = init_module,
#ifdef CONFIG_MODULE_UNLOAD
	.exit = cleanup_module,
#endif
	.arch = MODULE_ARCH_INIT,
};



static const struct modversion_info ____versions[]
__used __section("__versions") = {
	{ 0x8dafa361, "drm_crtc_vblank_on" },
	{ 0xeaf555ec, "drm_crtc_vblank_get" },
	{ 0xf38e1d7c, "drm_crtc_arm_vblank_event" },
	{ 0xffb06328, "vgpu_hw_enable_vblank" },
	{ 0xd6eb6cdb, "vgpu_hw_page_flip" },
	{ 0xb3687b9d, "platform_driver_unregister" },
	{ 0x5eb367ea, "vgpu_hw_get_edid" },
	{ 0xbd03ed67, "random_kmalloc_seed" },
	{ 0x78339609, "kmalloc_caches" },
	{ 0x957c6137, "__kmalloc_cache_noprof" },
	{ 0x4151ed82, "drm_connector_update_edid_property" },
	{ 0xc1fe711e, "drm_add_edid_modes" },
	{ 0xcb8b6ec6, "kfree" },
	{ 0x8e0333c3, "drm_atomic_add_affected_planes" },
	{ 0xe4de56b4, "__ubsan_handle_load_invalid_value" },
	{ 0xd26b3a68, "__devm_drm_dev_alloc" },
	{ 0x7037d36f, "vgpu_hw_map_regs" },
	{ 0x7851be11, "vgpu_hw_get_vblank_irq" },
	{ 0x2e4e8120, "drmm_mode_config_init" },
	{ 0x54baa56a, "drm_universal_plane_init" },
	{ 0xb3a7487c, "drm_crtc_init_with_planes" },
	{ 0x150f442d, "drm_crtc_enable_color_mgmt" },
	{ 0xc5cf2433, "drm_encoder_init" },
	{ 0x878b3bbb, "drm_connector_init" },
	{ 0x3c7ec713, "drm_connector_attach_encoder" },
	{ 0xc5e13615, "drm_vblank_init" },
	{ 0xe98aa050, "drm_mode_config_reset" },
	{ 0xd65e8fd2, "drm_dev_register" },
	{ 0x5c552167, "drm_client_setup" },
	{ 0x9126ce86, "request_threaded_irq" },
	{ 0xfa4174ad, "_dev_warn" },
	{ 0xfa4174ad, "_dev_err" },
	{ 0x82fd7238, "__ubsan_handle_shift_out_of_bounds" },
	{ 0xb1d42c98, "drm_gem_shmem_prime_import_no_map" },
	{ 0xd89d8209, "drm_gem_shmem_dumb_create" },
	{ 0x8c6cccfc, "drm_fbdev_shmem_driver_fbdev_probe" },
	{ 0x0232ea06, "noop_llseek" },
	{ 0x07dc8014, "drm_read" },
	{ 0x089554af, "drm_poll" },
	{ 0x6fdec3f2, "drm_ioctl" },
	{ 0x6fdec3f2, "drm_compat_ioctl" },
	{ 0xa5c2531f, "drm_gem_mmap" },
	{ 0x0515c9ef, "drm_open" },
	{ 0x0515c9ef, "drm_release" },
	{ 0x30213e1e, "drm_gem_fb_create_with_dirty" },
	{ 0x52e8b243, "drm_atomic_helper_check" },
	{ 0x54e53746, "drm_atomic_helper_commit" },
	{ 0x3710aeb5, "drm_atomic_helper_crtc_reset" },
	{ 0x0d8be85a, "drm_crtc_cleanup" },
	{ 0xdc356675, "drm_atomic_helper_set_config" },
	{ 0xaa4736aa, "drm_atomic_helper_page_flip" },
	{ 0x7c01bc48, "drm_atomic_helper_crtc_duplicate_state" },
	{ 0xd8f210ac, "drm_atomic_helper_crtc_destroy_state" },
	{ 0x606851a8, "drm_atomic_helper_update_plane" },
	{ 0xb5eabf7f, "drm_atomic_helper_disable_plane" },
	{ 0xdd4609fe, "drm_plane_cleanup" },
	{ 0x58e8268e, "drm_atomic_helper_plane_reset" },
	{ 0xd51da9b9, "drm_atomic_helper_plane_duplicate_state" },
	{ 0xde9a9991, "drm_atomic_helper_plane_destroy_state" },
	{ 0x396a879d, "drm_gem_begin_shadow_fb_access" },
	{ 0xa53b08b7, "drm_gem_end_shadow_fb_access" },
	{ 0xd86ad08b, "drm_encoder_cleanup" },
	{ 0xc9cac6f6, "drm_atomic_helper_connector_reset" },
	{ 0x0265d426, "drm_helper_probe_single_connector_modes" },
	{ 0x751a4dd6, "drm_connector_cleanup" },
	{ 0x96177ffe, "drm_atomic_helper_connector_duplicate_state" },
	{ 0xd659efb0, "drm_atomic_helper_connector_destroy_state" },
	{ 0xd272d446, "__fentry__" },
	{ 0x0653a014, "__platform_driver_register" },
	{ 0xd272d446, "__x86_return_thunk" },
	{ 0xf12e1afc, "drm_atomic_helper_shutdown" },
	{ 0xc5ffcc11, "drm_dev_unregister" },
	{ 0x9dd4105e, "free_irq" },
	{ 0xd272d446, "vgpu_hw_unmap_regs" },
	{ 0xfa4174ad, "_dev_info" },
	{ 0xfad8f384, "iowrite32" },
	{ 0x7e2232fb, "ioread32" },
	{ 0x07b8ad9f, "drm_crtc_handle_vblank" },
	{ 0x583fc91a, "__dynamic_dev_dbg" },
	{ 0x8dafa361, "drm_crtc_vblank_off" },
	{ 0xde338d9a, "_raw_spin_lock_irq" },
	{ 0xf38e1d7c, "drm_crtc_send_vblank_event" },
	{ 0xde338d9a, "_raw_spin_unlock_irq" },
	{ 0x6b720f69, "drm_mode_vrefresh" },
	{ 0x984622ae, "module_layout" },
};

static const u32 ____version_ext_crcs[]
__used __section("__version_ext_crcs") = {
	0x8dafa361,
	0xeaf555ec,
	0xf38e1d7c,
	0xffb06328,
	0xd6eb6cdb,
	0xb3687b9d,
	0x5eb367ea,
	0xbd03ed67,
	0x78339609,
	0x957c6137,
	0x4151ed82,
	0xc1fe711e,
	0xcb8b6ec6,
	0x8e0333c3,
	0xe4de56b4,
	0xd26b3a68,
	0x7037d36f,
	0x7851be11,
	0x2e4e8120,
	0x54baa56a,
	0xb3a7487c,
	0x150f442d,
	0xc5cf2433,
	0x878b3bbb,
	0x3c7ec713,
	0xc5e13615,
	0xe98aa050,
	0xd65e8fd2,
	0x5c552167,
	0x9126ce86,
	0xfa4174ad,
	0xfa4174ad,
	0x82fd7238,
	0xb1d42c98,
	0xd89d8209,
	0x8c6cccfc,
	0x0232ea06,
	0x07dc8014,
	0x089554af,
	0x6fdec3f2,
	0x6fdec3f2,
	0xa5c2531f,
	0x0515c9ef,
	0x0515c9ef,
	0x30213e1e,
	0x52e8b243,
	0x54e53746,
	0x3710aeb5,
	0x0d8be85a,
	0xdc356675,
	0xaa4736aa,
	0x7c01bc48,
	0xd8f210ac,
	0x606851a8,
	0xb5eabf7f,
	0xdd4609fe,
	0x58e8268e,
	0xd51da9b9,
	0xde9a9991,
	0x396a879d,
	0xa53b08b7,
	0xd86ad08b,
	0xc9cac6f6,
	0x0265d426,
	0x751a4dd6,
	0x96177ffe,
	0xd659efb0,
	0xd272d446,
	0x0653a014,
	0xd272d446,
	0xf12e1afc,
	0xc5ffcc11,
	0x9dd4105e,
	0xd272d446,
	0xfa4174ad,
	0xfad8f384,
	0x7e2232fb,
	0x07b8ad9f,
	0x583fc91a,
	0x8dafa361,
	0xde338d9a,
	0xf38e1d7c,
	0xde338d9a,
	0x6b720f69,
	0x984622ae,
};
static const char ____version_ext_names[]
__used __section("__version_ext_names") =
	"drm_crtc_vblank_on\0"
	"drm_crtc_vblank_get\0"
	"drm_crtc_arm_vblank_event\0"
	"vgpu_hw_enable_vblank\0"
	"vgpu_hw_page_flip\0"
	"platform_driver_unregister\0"
	"vgpu_hw_get_edid\0"
	"random_kmalloc_seed\0"
	"kmalloc_caches\0"
	"__kmalloc_cache_noprof\0"
	"drm_connector_update_edid_property\0"
	"drm_add_edid_modes\0"
	"kfree\0"
	"drm_atomic_add_affected_planes\0"
	"__ubsan_handle_load_invalid_value\0"
	"__devm_drm_dev_alloc\0"
	"vgpu_hw_map_regs\0"
	"vgpu_hw_get_vblank_irq\0"
	"drmm_mode_config_init\0"
	"drm_universal_plane_init\0"
	"drm_crtc_init_with_planes\0"
	"drm_crtc_enable_color_mgmt\0"
	"drm_encoder_init\0"
	"drm_connector_init\0"
	"drm_connector_attach_encoder\0"
	"drm_vblank_init\0"
	"drm_mode_config_reset\0"
	"drm_dev_register\0"
	"drm_client_setup\0"
	"request_threaded_irq\0"
	"_dev_warn\0"
	"_dev_err\0"
	"__ubsan_handle_shift_out_of_bounds\0"
	"drm_gem_shmem_prime_import_no_map\0"
	"drm_gem_shmem_dumb_create\0"
	"drm_fbdev_shmem_driver_fbdev_probe\0"
	"noop_llseek\0"
	"drm_read\0"
	"drm_poll\0"
	"drm_ioctl\0"
	"drm_compat_ioctl\0"
	"drm_gem_mmap\0"
	"drm_open\0"
	"drm_release\0"
	"drm_gem_fb_create_with_dirty\0"
	"drm_atomic_helper_check\0"
	"drm_atomic_helper_commit\0"
	"drm_atomic_helper_crtc_reset\0"
	"drm_crtc_cleanup\0"
	"drm_atomic_helper_set_config\0"
	"drm_atomic_helper_page_flip\0"
	"drm_atomic_helper_crtc_duplicate_state\0"
	"drm_atomic_helper_crtc_destroy_state\0"
	"drm_atomic_helper_update_plane\0"
	"drm_atomic_helper_disable_plane\0"
	"drm_plane_cleanup\0"
	"drm_atomic_helper_plane_reset\0"
	"drm_atomic_helper_plane_duplicate_state\0"
	"drm_atomic_helper_plane_destroy_state\0"
	"drm_gem_begin_shadow_fb_access\0"
	"drm_gem_end_shadow_fb_access\0"
	"drm_encoder_cleanup\0"
	"drm_atomic_helper_connector_reset\0"
	"drm_helper_probe_single_connector_modes\0"
	"drm_connector_cleanup\0"
	"drm_atomic_helper_connector_duplicate_state\0"
	"drm_atomic_helper_connector_destroy_state\0"
	"__fentry__\0"
	"__platform_driver_register\0"
	"__x86_return_thunk\0"
	"drm_atomic_helper_shutdown\0"
	"drm_dev_unregister\0"
	"free_irq\0"
	"vgpu_hw_unmap_regs\0"
	"_dev_info\0"
	"iowrite32\0"
	"ioread32\0"
	"drm_crtc_handle_vblank\0"
	"__dynamic_dev_dbg\0"
	"drm_crtc_vblank_off\0"
	"_raw_spin_lock_irq\0"
	"drm_crtc_send_vblank_event\0"
	"_raw_spin_unlock_irq\0"
	"drm_mode_vrefresh\0"
	"module_layout\0"
;

MODULE_INFO(depends, "vgpu_hw_platform");

MODULE_ALIAS("platform:vgpu");

MODULE_INFO(srcversion, "D9107FC6B28DFA77DC57129");
