.PHONY: clean

###########################################################

ifeq (,$(PLATFORM))
PLATFORM=$(UNION_PLATFORM)
endif

ifeq (,$(PLATFORM))
$(error please specify PLATFORM, eg. PLATFORM=trimui make)
endif

###########################################################

BUILD_GCC:=$(shell $(CROSS_COMPILE)gcc -dumpfullversion -dumpversion)

RELEASE_TIME!=date +%Y%m%d
RELEASE_BASE=box-os-$(RELEASE_TIME)
RELEASE_DOT!=find ./releases/. -regex ".*/$(RELEASE_BASE)-[0-9]+-base\.zip" -printf '.' | wc -m
RELEASE_NAME=$(RELEASE_BASE)-$(RELEASE_DOT)

LIBC_LIB=/opt/miyoomini-toolchain/arm-none-linux-gnueabihf/libc/lib
BUNDLE_LIBS=

GCC_VER_GTE9_0 := $(shell echo `gcc -dumpversion | cut -f1-2 -d.` \>= 9.0 | bc )
ifeq "$(GCC_VER_GTE9_0)" "1"
  BUNDLE_LIBS=bundle
endif

all: lib sdl deps core emu payload $(BUNDLE_LIBS) zip

lib:
	cd ./src/libmsettings && make
	cd ./src/libmmenu && make
	cd ./vendor/latency_reduction && make
	cd ./vendor/libmamedb && make
	cd ./vendor/mbedtls && make -j

deps:
	cd ./vendor/minizip && make miniunz
	cd ./vendor/redonion/cpuclock && make

sdl: lib
	cd ./vendor/SDL-1.2 && MSETTINGS=1 ./make.sh

core: lib
	cd ./src/batmon && make
	cd ./src/keymon && make
	cd ./src/miniui && make
	cd ./src/say && make
	cd ./src/blank && make
	cd ./src/powersave && make

emu:
	cd ./vendor/picoarch && make platform=miyoomini -j

payload:
	rm -rf ./build
	mkdir -p ./releases
	mkdir -p ./build
	cp -R ./sdcard/. ./build/PAYLOAD
	mv ./build/PAYLOAD/miyoo354/app/keymon.sh ./build/PAYLOAD/miyoo354/app/keymon
	cd ./build && find . -type f -name '.keep' -delete
	cd ./build && find . -type f -name '.DS_Store' -delete
	cp ./src/libmsettings/libmsettings.so ./build/PAYLOAD/.system/lib/
	cp ./src/libmmenu/libmmenu.so ./build/PAYLOAD/.system/lib/
	cp ./vendor/latency_reduction/as_preload.so ./build/PAYLOAD/.system/lib/
	cp ./vendor/latency_reduction/audioserver.mod ./build/PAYLOAD/.system/bin/
	cp ./vendor/redonion/lib/* ./build/PAYLOAD/.system/paks/Emus/PORTS.pak/lib/
	cp ./vendor/redonion/cpuclock/cpuclock ./build/PAYLOAD/.system/paks/Emus/PORTS.pak/bin/
	cp ./vendor/SDL-1.2/build/.libs/libSDL-1.2.so.0.11.5 ./build/PAYLOAD/.system/lib/libSDL-1.2.so.0
	cp ./vendor/libmamedb/libmamedb.so ./build/PAYLOAD/.system/lib/
	cp ./src/batmon/batmon ./build/PAYLOAD/.system/bin/
	cp ./src/keymon/keymon ./build/PAYLOAD/.system/bin/
	cp ./src/miniui/MiniUI ./build/PAYLOAD/.system/paks/MiniUI.pak/
	cp ./src/say/say ./build/PAYLOAD/.system/bin/
	cp ./src/blank/blank ./build/PAYLOAD/.system/bin/
	cp ./src/powersave/powersave ./build/PAYLOAD/.system/bin/
	cp ./vendor/minizip/miniunz ./build/PAYLOAD/.system/bin/
	cp ./src/say/say ./build/PAYLOAD/miyoo354/app/
	cp ./src/blank/blank ./build/PAYLOAD/miyoo354/app/
	cp ./vendor/minizip/miniunz ./build/PAYLOAD/miyoo354/app/
	cp ./vendor/picoarch/output/picoarch ./build/PAYLOAD/.system/bin/
	cp ./vendor/picoarch/output/fceumm_libretro.so ./build/PAYLOAD/.system/cores/
	cp ./vendor/picoarch/output/gambatte_libretro.so ./build/PAYLOAD/.system/cores/
	cp ./vendor/picoarch/output/gpsp_libretro.so ./build/PAYLOAD/.system/cores/
	cp ./vendor/picoarch/output/pcsx_rearmed_libretro.so ./build/PAYLOAD/.system/cores/
	cp ./vendor/picoarch/output/picodrive_libretro.so ./build/PAYLOAD/.system/cores/
	cp ./vendor/picoarch/output/mednafen_supafaust_libretro.so ./build/PAYLOAD/.system/cores/
	cp ./vendor/picoarch/output/fbalpha_libretro.so ./build/PAYLOAD/.system/cores/
	cp ./vendor/picoarch/output/2048_libretro.so ./build/PAYLOAD/.system/paks/Emus/PORTS.pak/cores/
	cp ./vendor/picoarch/output/cannonball_libretro.so ./build/PAYLOAD/.system/paks/Emus/PORTS.pak/cores/
	cp ./vendor/picoarch/output/dinothawr_libretro.so ./build/PAYLOAD/.system/paks/Emus/PORTS.pak/cores/
	cp ./vendor/picoarch/output/ecwolf_libretro.so ./build/PAYLOAD/.system/paks/Emus/PORTS.pak/cores/
	cp ./vendor/picoarch/output/gong_libretro.so ./build/PAYLOAD/.system/paks/Emus/PORTS.pak/cores/
	cp ./vendor/picoarch/output/mrboom_libretro.so ./build/PAYLOAD/.system/paks/Emus/PORTS.pak/cores/
	cp ./vendor/picoarch/output/nxengine_libretro.so ./build/PAYLOAD/.system/paks/Emus/PORTS.pak/cores/
	cp ./vendor/picoarch/output/prboom_libretro.so ./build/PAYLOAD/.system/paks/Emus/PORTS.pak/cores/
	cp ./vendor/picoarch/output/reminiscence_libretro.so ./build/PAYLOAD/.system/paks/Emus/PORTS.pak/cores/
	cp ./vendor/picoarch/output/tyrquake_libretro.so ./build/PAYLOAD/.system/paks/Emus/PORTS.pak/cores/
	cp ./vendor/picoarch/output/xrick_libretro.so ./build/PAYLOAD/.system/paks/Emus/PORTS.pak/cores/

bundle:
	cp -L $(LIBC_LIB)/ld-linux-armhf.so.3 ./build/PAYLOAD/.system/lib/
	cp -L $(LIBC_LIB)/libc.so.6 ./build/PAYLOAD/.system/lib/
	cp -L $(LIBC_LIB)/libcrypt.so.1 ./build/PAYLOAD/.system/lib/
	cp -L $(LIBC_LIB)/libdl.so.2 ./build/PAYLOAD/.system/lib/
	cp -L $(LIBC_LIB)/libgcc_s.so.1 ./build/PAYLOAD/.system/lib/
	cp -L $(LIBC_LIB)/libm.so.6 ./build/PAYLOAD/.system/lib/
	cp -L $(LIBC_LIB)/libpcprofile.so ./build/PAYLOAD/.system/lib/
	cp -L $(LIBC_LIB)/libpthread.so.0 ./build/PAYLOAD/.system/lib/
	cp -L $(LIBC_LIB)/libresolv.so.2 ./build/PAYLOAD/.system/lib/
	cp -L $(LIBC_LIB)/librt.so.1 ./build/PAYLOAD/.system/lib/
	cp -L $(LIBC_LIB)/libstdc++.so.6 ./build/PAYLOAD/.system/lib/

zip:
	cd ./build/PAYLOAD/.system/paks/MiniUI.pak && echo "$(RELEASE_NAME)" > version.txt
	cd ./build/PAYLOAD && zip -r MiniUI.zip .system .tmp_update
	mv ./build/PAYLOAD/MiniUI.zip ./build/PAYLOAD/miyoo354/app/
	cd ./build/PAYLOAD && zip -r ../../releases/$(RELEASE_NAME)-base.zip Bios Roms Saves miyoo354 COVERS.md
	echo "$(RELEASE_NAME)" > ./build/latest.txt

rezip: payload $(BUNDLE_LIBS) zip

clean:
	rm -rf ./build
	cd ./src/libmsettings && make clean
	cd ./src/libmmenu && make clean
	cd ./vendor/SDL-1.2 && make distclean || :
	cd ./src/batmon && make clean
	cd ./src/keymon && make clean
	cd ./src/miniui && make clean
	cd ./src/say && make clean
	cd ./src/blank && make clean
	cd ./src/powersave && make clean
	cd ./vendor/minizip && make clean
	cd ./vendor/libmamedb && make clean
	cd ./vendor/mbedtls && make clean
	cd ./vendor/latency_reduction && make clean
	cd ./vendor/picoarch && make platform=miyoomini clean-all

info:
	@uname -srmo
	@echo "CROSS_COMPILE=$(CROSS_COMPILE)"
	@"$(CROSS_COMPILE)gcc" --version | head -1
	@echo "$(BUILD_GCC)"
