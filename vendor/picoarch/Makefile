# Global definitions
platform   ?= $(UNION_PLATFORM)

CC        = $(CROSS_COMPILE)gcc
SYSROOT   = $(shell $(CC) --print-sysroot)

PROCS     = -j4

OBJS      = libpicofe/input.o libpicofe/in_sdl.o libpicofe/linux/in_evdev.o \
            libpicofe/linux/plat.o libpicofe/fonts.o libpicofe/readpng.o \
			libpicofe/config_file.o source/cheat.o source/config.o \
			source/content.o source/core.o source/menu.o source/main.o \
			source/options.o source/overrides.o source/patch.o source/scale.o \
			source/scaler_neon.o source/unzip.o source/util.o

BIN       = picoarch

CFLAGS     += -Wall
CFLAGS     += -fdata-sections -ffunction-sections -DPICO_HOME_DIR='"/.picoarch/"' -flto
CFLAGS     += -I./ -I./libretro-common/include/ -I./source $(shell $(SYSROOT)/usr/bin/sdl-config --cflags)

LDFLAGS    = -lc -ldl -lgcc -lm -lSDL -lpng12 -lz -Wl,--gc-sections -flto

PATCH = git apply

GIT_VER_GTE2_26 := $(shell echo `git --version | cut -f3 -d' ' | cut -f1-2 -d.` \>= 2.26 | bc )
ifeq "$(GIT_VER_GTE2_26)" "1"
	GIT_SINGLE_BRANCH=--single-branch
endif

CORES =gambatte gpsp fceumm pcsx_rearmed picodrive mednafen_supafaust
CORES+= fbalpha $(EXTRA_CORES)
# the cores of the RetroArch ports of Onion's Ports Collection, named as its shortcuts name them
CORES+= 2048 cannonball dinothawr ecwolf gong mrboom nxengine prboom reminiscence tyrquake xrick

# *_BUILD_PATH seems to assume the makefile is present in the root of the repo

mednafen_supafaust_REPO = https://github.com/libretro/supafaust
mednafen_supafaust_REVISION = 642d1d1b6684aa7e306a02a89885f3f5456a5157 # known good revision

fbalpha_REPO = https://github.com/libretro/fbalpha
fbalpha_MAKEFILE = makefile.libretro
fbalpha_REVISION = b25b724ba2046f00f6615a6ffd4eed85a7e367a0

fceumm_REPO = https://github.com/libretro/libretro-fceumm
fceumm_MAKEFILE = Makefile.libretro
fceumm_REVISION = fb919fb6fa881aaa6279b765d480220579e5c606 # known good revision

gambatte_REPO = https://github.com/libretro/gambatte-libretro
gambatte_REVISION = b14881d382d251c75dcf465ccc9e0f1e1bb39ca9 # known good revision

gpsp_REVISION = 5819380c2ffb0900219d700a382ee68c464ebb99 # known good revision

pcsx_rearmed_MAKEFILE = Makefile.libretro
pcsx_rearmed_REPO = https://github.com/libretro/pcsx_rearmed
pcsx_rearmed_REVISION = 739260736b4d6ab22921ffd2391762476199c434 # known good revision

picodrive_REPO = https://github.com/irixxxx/picodrive
picodrive_MAKEFILE = Makefile.libretro
# use known good revision
picodrive_REVISION = 91a378c503e3ae7fa1966b19b55b18f234b98f60

2048_REPO = https://github.com/libretro/libretro-2048
2048_MAKEFILE = Makefile.libretro
2048_REVISION = 39333f7b13dc4daea7c151d9c38d22b961246343

cannonball_REVISION = 0d83575d920ea4c0a280847a19d7802f673e6a68

dinothawr_REPO = https://github.com/libretro/Dinothawr
dinothawr_REVISION = 62d3e1ecf85f0feea01cad6809a80303a87e8a28

ecwolf_BUILD_PATH = cores/ecwolf/src/libretro
ecwolf_REVISION = 0cccd9a85d7ffa33fb695691a8a5db246606518c

gong_MAKEFILE = Makefile.libretro
gong_REVISION = 69ef0b69dc542af4c1cf2efcc451dd6c378281b6

mrboom_REPO = https://github.com/Javanaise/mrboom-libretro
mrboom_REVISION = 92d4edc59cfb2ee184c34bc7ebbe97eb3dbbefd2

nxengine_REPO = https://github.com/libretro/nxengine-libretro
nxengine_REVISION = fd1c0686f8b4c0aea9b5addbc077e3ad7da23bb7

prboom_REPO = https://github.com/libretro/libretro-prboom
prboom_REVISION = ab781e69a8bdb1e8b086df960b09a786f69850f1

reminiscence_REPO = https://github.com/libretro/REminiscence
reminiscence_REVISION = e6c0b0039258004f8bc377ddb88c0e931db131ce

tyrquake_REVISION = 956701d7ddddeb57f3ace660482c053c78c07418

xrick_REPO = https://github.com/libretro/xrick-libretro
xrick_MAKEFILE = Makefile.libretro
xrick_REVISION = fcfde3623a04b4e986548e06d46630fcd0bd1e18

ifeq ($(platform), miyoomini)
	OBJS += source/plat_miyoomini.o
	CFLAGS += -marm -mtune=cortex-a7 -mfpu=neon-vfpv4 -mfloat-abi=hard -march=armv7ve+simd -fPIC -DCONTENT_DIR='"/mnt/SDCARD/Roms"'
	LDFLAGS += -fPIC -lmi_sys -lmi_gfx
	MMENU=1
	# PATCH=patch
endif

ifeq ($(DEBUG), 1)
	CFLAGS += -Og -g
	LDFLAGS += -g
else
	CFLAGS += -Ofast -DNDEBUG

ifneq ($(PROFILE), 1)
	LDFLAGS += -s
endif

endif

ifeq ($(PROFILE), 1)
	CFLAGS += -fno-omit-frame-pointer -pg -g
	LDFLAGS += -pg -g
else ifeq ($(PROFILE), GENERATE)
	CFLAGS	+= -fprofile-generate=./profile/picoarch
	LDFLAGS	+= -lgcov
else ifeq ($(PROFILE), APPLY)
	CFLAGS	+= -fprofile-use -fprofile-dir=./profile/picoarch -fbranch-probabilities
endif

ifeq ($(MINUI), 1)
	MMENU = 1
	CFLAGS += -DMINUI
endif

ifeq ($(MMENU), 1)
	CFLAGS += -DMMENU
	LDFLAGS += -lSDL_image -lSDL_ttf -ldl
endif

CFLAGS += $(EXTRA_CFLAGS)

SOFILES = $(foreach core,$(CORES),$(core)_libretro.so)

print-%:
	@echo '$*=$($*)'

all: $(BIN) cores

plat_miyoomini.o: plat_sdl.c

$(BIN): $(OBJS)
	mkdir -p output
	$(CC) $(OBJS) $(LDFLAGS) -o output/$(BIN)

define CORE_template =

$1_REPO ?= https://github.com/libretro/$(1)/

$1_BUILD_PATH ?= cores/$(1)

$1_MAKE = make $(and $($1_MAKEFILE),-f $($1_MAKEFILE)) platform=$(platform) $(and $(DEBUG),DEBUG=$(DEBUG)) $(and $(PROFILE),PROFILE=$(PROFILE)) $($(1)_FLAGS)

clone-$(1):
	mkdir -p cores
	$(if $($1_REVISION),cd cores && git init $(1) && cd $(1) && git remote add origin $$($(1)_REPO) && git fetch --no-tags --prune --no-recurse-submodules --depth=1 origin $($1_REVISION) && git reset --hard FETCH_HEAD && git submodule sync --recursive && git submodule update --init --depth=1 $(GIT_SINGLE_BRANCH) --recursive,cd cores && git clone --depth=1 --recurse-submodules --shallow-submodules $$($(1)_REPO) $(1))

cores/$(1):
	mkdir -p cores
	$(if $($1_REVISION),cd cores && git init $(1) && cd $(1) && git remote add origin $$($(1)_REPO) && git fetch --no-tags --prune --no-recurse-submodules --depth=1 origin $($1_REVISION) && git reset --hard FETCH_HEAD && git submodule sync --recursive && git submodule update --init --depth=1 $(GIT_SINGLE_BRANCH) --recursive,cd cores && git clone --depth=1 --recurse-submodules --shallow-submodules $$($(1)_REPO) $(1))
	(test ! -d patches/$(1)) || (cd cores/$(1) && $(foreach patch, $(sort $(wildcard patches/$(1)/*.patch)), $(PATCH) -p1 < ../../$(patch) &&) true)
	# using ../../patches assumes that patch basepath is cores/$(1), not BUILD_PATH

$(1): cores/$(1)

$(1)_libretro.so: $(1)
	mkdir -p output
	cd $$($1_BUILD_PATH) && $$($1_MAKE) $(PROCS)
	cp $$($1_BUILD_PATH)/$(if $($(1)_CORE),$($(1)_CORE),$(1)_libretro.so) output/$(1)_libretro.so

clean-$(1):
	test ! -d cores/$(1) || (cd $$($1_BUILD_PATH) && $$($1_MAKE) clean && rm -f $(1)_libretro.so)
endef

$(foreach core,$(CORES),$(eval $(call CORE_template,$(core))))

cores: $(SOFILES)

clean-picoarch:
	rm -f $(OBJS)
	test ! -d output || (cd output && rm -f $(BIN) $(SOFILES))

clean: clean-picoarch
	rm -f $(SOFILES)

clean-all: $(foreach core,$(CORES),clean-$(core)) clean

force-clean: clean
	rm -rf $(CORES)
