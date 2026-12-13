#include "overrides.h"

static const struct core_override_option pcsx_rearmed_core_option_overrides[] = {
	{
		.key = "pcsx_rearmed_frameskip_type",
		.info = "Skip frames to avoid audio crackling. Improves performance at the expense of visual smoothness. Will cause graphical glitches.",
		.default_value = "disabled",
		.options = {
			[2] = {"auto_threshold", "Threshold"},
			[3] = {"fixed_interval", "Fixed"},
		}
	},
	{
		.key = "pcsx_rearmed_frameskip_threshold",
		.desc = "FS Threshold (%)",
		.info = "When 'Frameskip' is set to 'Threshold', sets how low the audio buffer can get before frames will be skipped.",
	},
	{
		.key = "pcsx_rearmed_frameskip_interval",
		.desc = "FS Interval",
		.info = "Specifies the maximum number of frames that can be skipped before a new frame is rendered.",
		.default_value = "4"
	},
	{
		.key = "pcsx_rearmed_memcard1",
		.default_value = "libretro",
		.blocked = true
	},
	{
		.key = "pcsx_rearmed_memcard2",
		.desc = "2nd Memory Card",
	},
	{
		.key = "pcsx_rearmed_dithering",
		.desc = "Dithering",
		.info = "If disabled, turns off the dithering pattern the PSX applies to combat color banding.",
		.default_value = "enabled",
	},
	{
		.key = "pcsx_rearmed_display_info",
		.desc = "Info Notifications",
	},
	{
		.key = "pcsx_rearmed_fractional_framerate",
		.desc = "Fractional FPS",
	},
	{
		.key = "pcsx_rearmed_rgb32_output",
		.default_value = "disabled",
		.blocked = true
	},
	{
		.key = "pcsx_rearmed_gpu_slow_llists",
		.desc = "Slow Linked Lists",
	},
	{
		.key = "pcsx_rearmed_show_overscan",
		.desc = "Horizontal Overscan",
	},
	{
		.key = "pcsx_rearmed_screen_centering",
		.desc = "Screen Centering",
	},
	{
		.key = "pcsx_rearmed_screen_centering_x",
		.desc = "Manual Position X",
	},
	{
		.key = "pcsx_rearmed_screen_centering_y",
		.desc = "Manual Position Y",
	},
	{
		.key = "pcsx_rearmed_screen_centering_h_adj",
		.desc = "Manual Height Adj.",
	},

	// TODO: don't apply to TRIMUI

	{
		.key = "pcsx_rearmed_neon_interlace_enable_v2",
		.default_value = "auto",
		.blocked = true
	},
	{
		.key = "pcsx_rearmed_neon_enhancement_enable",
		.default_value = "disabled",
		.blocked = true
	},
	{
		.key = "pcsx_rearmed_neon_enhancement_no_main",
		.default_value = "disabled",
		.blocked = true
	},
	
	// TODO: don't apply to MIYOOMINI
	
	{
		.key = "pcsx_rearmed_show_gpu_peops_settings",
		.desc = "P.E.Op.S. Settings",
	},
	{
		.key = "pcsx_rearmed_gpu_peops_odd_even_bit",
		.desc = "Odd/Even Hack",
	},
	{
		.key = "pcsx_rearmed_gpu_peops_expand_screen_width",
		.desc = "Exp. Screen Width",
	},
	{
		.key = "pcsx_rearmed_gpu_peops_ignore_brightness",
		.desc = "Ignore Brightness",
	},
	{
		.key = "pcsx_rearmed_gpu_peops_disable_coord_check",
		.desc = "Coordinate Check",
	},
	{
		.key = "pcsx_rearmed_gpu_peops_lazy_screen_update",
		.desc = "Lazy Screen Update",
	},
	{
		.key = "pcsx_rearmed_gpu_peops_repeated_triangles",
		.desc = "Rep. Triangles",
	},
	{
		.key = "pcsx_rearmed_gpu_peops_quads_with_triangles",
		.desc = "Quads w/ Triangles",
	},
	{
		.key = "pcsx_rearmed_gpu_peops_fake_busy_state",
		.desc = "Fake 'Busy' States",
	},
	{
		.key = "pcsx_rearmed_show_gpu_unai_settings",
		.desc = "GPU UNAI Settings",
		.info = "Shows or hides advanced gpu settings. Menu must be toggled for this setting to take effect."
	},
	{
		.key = "pcsx_rearmed_gpu_unai_blending",
		.desc = "Blending",
	},
	{
		.key = "pcsx_rearmed_gpu_unai_lighting",
		.desc = "Lighting",
	},
	{
		.key = "pcsx_rearmed_gpu_unai_fast_lighting",
		.desc = "Fast Lighting",
	},
	{
		.key = "pcsx_rearmed_spu_reverb",
		.default_value = "disabled",
	},
	{
		.key = "pcsx_rearmed_spu_interpolation",
		.default_value = "off",
	},

	{
		.key = "pcsx_rearmed_nosmccheck",
		.desc = "Disable SMC Checks",
	},
	{
		.key = "pcsx_rearmed_gteregsunneeded",
		.desc = "Unneeded GTE Regs",
	},
	{
		.key = "pcsx_rearmed_nogteflags",
		.desc = "Disable GTE Flags",
	},
	{
		.key = "pcsx_rearmed_nolddelay",
		.desc = "Disable Pipe Delays",
	},
	{
		.key = "pcsx_rearmed_drc_thread", // "auto" compiles on the second core, Colin McRae Rally 2.0 crashes in its recompiled code then (notaz/pcsx_rearmed#422)
		.default_value = "disabled",
	},
	{
		.key = "pcsx_rearmed_show_input_settings", // the input options it hides are blocked below, but vibration
		.default_value = "enabled",
		.blocked = true
	},
	{
		.key = "pcsx_rearmed_analog_combo",
		.default_value = "disabled",
		.blocked = true
	},
	{
		.key = "pcsx_rearmed_input_sensitivity",
		.blocked = true
	},
	{
		.key = "pcsx_rearmed_multitap",
		.blocked = true
	},
	{
		.key = "pcsx_rearmed_analog_axis_modifier",
		.blocked = true
	},
	{
		.key = "pcsx_rearmed_negcon_deadzone",
		.blocked = true
	},
	{
		.key = "pcsx_rearmed_negcon_response",
		.blocked = true
	},
	{
		.key = "pcsx_rearmed_crosshair1",
		.blocked = true
	},
	{
		.key = "pcsx_rearmed_crosshair2",
		.blocked = true
	},
	{
		.key = "pcsx_rearmed_konamigunadjustx",
		.blocked = true
	},
	{
		.key = "pcsx_rearmed_konamigunadjusty",
		.blocked = true
	},
	{
		.key = "pcsx_rearmed_gunconadjustx",
		.blocked = true
	},
	{
		.key = "pcsx_rearmed_gunconadjusty",
		.blocked = true
	},
	{
		.key = "pcsx_rearmed_gunconadjustratiox",
		.blocked = true
	},
	{
		.key = "pcsx_rearmed_gunconadjustratioy",
		.blocked = true
	},
	// {
	// 	.key = "pcsx_rearmed_vibration",
	// 	.blocked = true
	// },
	{
		.key = "pcsx_rearmed_display_fps_v2",
		.blocked = true
	},
	{
		.key = "pcsx_rearmed_icache_emulation",
		.blocked = true
	},
	{
		.key = "pcsx_rearmed_exception_emulation",
		.blocked = true
	},
	{ NULL }
};

me_bind_action pcsx_rearmed_ctrl_actions[] =
{
	{ "UP       ",  1 << RETRO_DEVICE_ID_JOYPAD_UP},
	{ "DOWN     ",  1 << RETRO_DEVICE_ID_JOYPAD_DOWN },
	{ "LEFT     ",  1 << RETRO_DEVICE_ID_JOYPAD_LEFT },
	{ "RIGHT    ",  1 << RETRO_DEVICE_ID_JOYPAD_RIGHT },
	{ "CIRCLE   ",  1 << RETRO_DEVICE_ID_JOYPAD_A },
	{ "CROSS    ",  1 << RETRO_DEVICE_ID_JOYPAD_B },
	{ "TRIANGLE ",  1 << RETRO_DEVICE_ID_JOYPAD_X },
	{ "SQUARE   ",  1 << RETRO_DEVICE_ID_JOYPAD_Y },
	{ "START    ",  1 << RETRO_DEVICE_ID_JOYPAD_START },
	{ "SELECT   ",  1 << RETRO_DEVICE_ID_JOYPAD_SELECT },
	{ "L1 BUTTON",  1 << RETRO_DEVICE_ID_JOYPAD_L },
	{ "R1 BUTTON",  1 << RETRO_DEVICE_ID_JOYPAD_R },
	{ "L2 BUTTON",  1 << RETRO_DEVICE_ID_JOYPAD_L2 },
	{ "R2 BUTTON",  1 << RETRO_DEVICE_ID_JOYPAD_R2 },
	{ NULL,       0 }
};

const struct core_override_fast_forward pcsx_rearmed_fast_forward = {
	.type_key = "pcsx_rearmed_frameskip_type",
	.interval_key = "pcsx_rearmed_frameskip_interval"
};

#define pcsx_rearmed_overrides {                               \
	.core_name = "pcsx_rearmed",                           \
	.fast_forward = &pcsx_rearmed_fast_forward,            \
	.actions = pcsx_rearmed_ctrl_actions,                  \
	.action_size = array_size(pcsx_rearmed_ctrl_actions),  \
	.options = pcsx_rearmed_core_option_overrides,         \
}

