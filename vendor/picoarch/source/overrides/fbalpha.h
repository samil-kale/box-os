#include "overrides.h"

static const struct core_override_option fbalpha_core_option_overrides[] = {
	{
		.key = "fba-cyclone",
		.retro_var_value = "Cyclone (Restart); disabled|enabled",
		.default_value = "enabled",
		.info = "Uses the faster ARM assembly 68000 CPU core. Savestates are not compatible between the two cores. Disable it if a game misbehaves.",
	},
	{ NULL }
};

me_bind_action fbalpha_ctrl_actions[] =
{
	{ "UP        ",  1 << RETRO_DEVICE_ID_JOYPAD_UP},
	{ "DOWN      ",  1 << RETRO_DEVICE_ID_JOYPAD_DOWN },
	{ "LEFT      ",  1 << RETRO_DEVICE_ID_JOYPAD_LEFT },
	{ "RIGHT     ",  1 << RETRO_DEVICE_ID_JOYPAD_RIGHT },
	{ "A BUTTON  ",  1 << RETRO_DEVICE_ID_JOYPAD_A },
	{ "B BUTTON  ",  1 << RETRO_DEVICE_ID_JOYPAD_B },
	{ "X BUTTON  ",  1 << RETRO_DEVICE_ID_JOYPAD_X },
	{ "Y BUTTON  ",  1 << RETRO_DEVICE_ID_JOYPAD_Y },
	{ "START     ",  1 << RETRO_DEVICE_ID_JOYPAD_START },
	{ "SELECT    ",  1 << RETRO_DEVICE_ID_JOYPAD_SELECT },
	{ "L BUTTON  ",  1 << RETRO_DEVICE_ID_JOYPAD_L },
	{ "R BUTTON  ",  1 << RETRO_DEVICE_ID_JOYPAD_R },
	{ "L2 BUTTON ", 1 << RETRO_DEVICE_ID_JOYPAD_L2 },
	{ "R2 BUTTON ", 1 << RETRO_DEVICE_ID_JOYPAD_R2 },
	{ NULL,       0 }
};

#define fbalpha_overrides {                             \
	.core_name = "fbalpha",                         \
	.actions = fbalpha_ctrl_actions,                \
	.action_size = array_size(fbalpha_ctrl_actions),\
	.options = fbalpha_core_option_overrides        \
}
