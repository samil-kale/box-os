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

# test build: the steps of the start with the time of /proc/uptime, picoarch logs its own to $LOGS_PATH/$EMU_TAG.txt
START_LOG="$LOGS_PATH/$EMU_TAG-start.txt"
log_start() {
	echo "$(cut -d' ' -f1 /proc/uptime) $1" >> "$START_LOG"
}
log_memory() { # once a second for 3 minutes: the memory and the swap left, the pages swapped in and out since boot
	i=0
	while [ $i -lt 180 ]; do
		echo "$(cut -d' ' -f1 /proc/uptime) $(grep -E '^(MemAvailable|SwapFree):' /proc/meminfo | tr -s ' ' | tr '\n' ' ')$(grep -E '^pswp(in|out) ' /proc/vmstat | tr '\n' ' ')" >> "$START_LOG"
		sleep 1
		i=$((i+1))
	done
}
log_start "launch $(basename "$ROM") $(stat -c%s "$ROM") bytes"

if [ $(stat -c%s "$ROM") -gt 50000000 ] ; then
	log_start "needs-swap"
	needs-swap
	log_start "needs-swap done"
	blank
	say "Large ROM detected!"$'\n'"Loading with swap-file. Please wait."
	export SDL_FBCON_DONT_CLEAR=1 # the message stays until the game draws its first frame
fi

log_memory &
MEMORY_PID=$!
log_start "picoarch"
picoarch "$CORES_PATH/${EMU_EXE}_libretro.so" "$ROM" NONE FULL > "$LOGS_PATH/$EMU_TAG.txt" 2>&1
log_start "picoarch quit"
kill $MEMORY_PID 2>/dev/null
