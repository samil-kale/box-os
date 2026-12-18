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

	# the first start of a neo geo game writes its decoded sprites and samples here, the next ones map them instead of swapping
	export NEOGEO_CACHE_PATH="$USERDATA_PATH/.neogeo-cache"
	mkdir -p "$NEOGEO_CACHE_PATH"
	NAME=$(basename "$ROM")
	if [ ! -f "$NEOGEO_CACHE_PATH/${NAME%.*}.cache" ]; then # about 80 MB each, so drop those of deleted games before a new one
		for CACHE in "$NEOGEO_CACHE_PATH"/*; do
			NAME=$(basename "$CACHE")
			find "$ROMS_PATH" -name "${NAME%.*}.zip" -o -name "${NAME%.*}.7z" | grep -q . || rm -f "$CACHE"
		done
	fi
fi

picoarch "$CORES_PATH/${EMU_EXE}_libretro.so" "$ROM" NONE FULL > "$LOGS_PATH/$EMU_TAG.txt" 2>&1
