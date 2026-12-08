#include "overrides.h"
#include "overrides/fake-08.h"
#include "overrides/fbalpha.h"
#include "overrides/fceumm.h"
#include "overrides/gambatte.h"
#include "overrides/gpsp.h"
#include "overrides/mame2000.h"
#include "overrides/mednafen_supafaust.h"
#include "overrides/mgba.h"
#include "overrides/mgba_sgb.h"
#include "overrides/pcsx_rearmed.h"
#include "overrides/picodrive.h"
#include "overrides/smsplus.h"
#include "util.h"

static const struct core_override overrides[] = {
	fake_08_overrides,
	fbalpha_overrides,
	fceumm_overrides,
	gambatte_overrides,
	gpsp_overrides,
	mame2000_overrides,
	mednafen_supafaust_overrides,
	mgba_overrides,
	mgba_sgb_overrides,
	pcsx_rearmed_overrides,
	picodrive_overrides,
	smsplus_overrides,
};

static const struct core_override *override;

const struct core_override *get_overrides(void) {
	return override;
}

void set_overrides(const char *core_name) {
	override = NULL;

	for (int i = 0; i < array_size(overrides); i++) {
		if (!strcmp(core_name, overrides[i].core_name)) {
			override = &overrides[i];
			break;
		}
	}
}
