#!/bin/sh

EMU_EXE=fbalpha
PERF_LEVEL=performance

###############################

EMU_TAG=$(basename "$(dirname "$0")" .pak)
ROM="$1"
mkdir -p "$BIOS_PATH/$EMU_TAG"
mkdir -p "$SAVES_PATH/$EMU_TAG"
HOME="$USERDATA_PATH"
cd "$HOME"
echo "$PERF_LEVEL" > "$CPU_PATH"

if [ $(stat -c%s "$ROM") -gt 50000000 ] ; then
	needs-swap
	blank
	say "Large ROM detected!"$'\n'"Loading with swap-file. Please wait."
	export SDL_FBCON_DONT_CLEAR=1 # the message stays until the game draws its first frame
fi

export MALLOC_CHECK_=3 # test build: glibc checks the heap on each malloc and free, picoarch's trace logs show where it broke

picoarch "$CORES_PATH/${EMU_EXE}_libretro.so" "$ROM" NONE FULL > "$LOGS_PATH/$EMU_TAG.txt" 2>&1
