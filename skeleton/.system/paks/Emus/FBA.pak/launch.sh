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
	show okay.png
	say "Large ROM detected!"$'\n'"Loading with swap-file. Please wait."
	confirm only
fi

picoarch "$CORES_PATH/${EMU_EXE}_libretro.so" "$ROM" NONE FULL > "$LOGS_PATH/$EMU_TAG.txt" 2>&1
