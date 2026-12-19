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

# the first start of a big neo geo, cps-3 or pgm game writes its decoded data here, the next ones map it instead of swapping
export FBA_CACHE_PATH="$USERDATA_PATH/.fba-cache"
mkdir -p "$FBA_CACHE_PATH"
NAME=$(basename "$ROM")
GAME_CACHE="$FBA_CACHE_PATH/${NAME%.*}"
rm -f "$GAME_CACHE.tmp" # of a start that was cut off

LARGE=0
if [ $(stat -c%s "$ROM") -gt 50000000 ] ; then
	LARGE=1
	needs-swap
	blank
	export SDL_FBCON_DONT_CLEAR=1 # the screen stays black, or keeps the message, until the game draws its first frame

	# about 100 MB each, so drop those of deleted games before a new one
	if [ ! -f "$GAME_CACHE.cache" ]; then
		for CACHE in "$FBA_CACHE_PATH"/*; do
			NAME=$(basename "$CACHE")
			find "$ROMS_PATH" -name "${NAME%.*}.zip" -o -name "${NAME%.*}.7z" | grep -q . || rm -f "$CACHE"
		done
	fi
fi

# with its cache a game starts too fast to read a message, and only the core knows whether it writes one: into a .tmp first
for i in 1 2 3 4 5 6 7 8 9 10; do
	sleep 1
	pidof picoarch > /dev/null || break
	if [ -f "$GAME_CACHE.tmp" ]; then
		say "Optimizing for faster starts..."
		break
	elif [ $LARGE -eq 1 ] && [ $i -ge 4 ] && [ ! -f "$GAME_CACHE.cache" ]; then
		say "Loading large game..."
		break
	fi
done &

picoarch "$CORES_PATH/${EMU_EXE}_libretro.so" "$ROM" NONE FULL > "$LOGS_PATH/$EMU_TAG.txt" 2>&1
