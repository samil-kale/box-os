#!/bin/sh

EMU_EXE=pcsx_rearmed
PERF_LEVEL=performance

###############################

EMU_TAG=$(basename "$(dirname "$0")" .pak)
ROM="$1"
mkdir -p "$BIOS_PATH/$EMU_TAG"
mkdir -p "$SAVES_PATH/$EMU_TAG"
HOME="$USERDATA_PATH"
cd "$HOME"
echo "$PERF_LEVEL" > "$CPU_PATH"

# test build: a crash writes its core dump to $LOGS_PATH, what the system had set and how picoarch quit go to $LOGS_PATH/$EMU_TAG-core.txt
CORE_LOG="$LOGS_PATH/$EMU_TAG-core.txt"
CORE_PATTERN=$(cat /proc/sys/kernel/core_pattern)
echo "core_pattern: $CORE_PATTERN, ulimit -c: $(ulimit -c)" > "$CORE_LOG"
ulimit -c unlimited
# the kernel leaves a core file on the card empty, FAT can't give it mode 0600, so the dump is piped to cat
# the kernel starts the pipe's shell without an environment, so it sets PATH itself
echo "|/bin/sh -c PATH=/bin:/sbin:/usr/bin:/usr/sbin;cat>$LOGS_PATH/core.%e.%p" > /proc/sys/kernel/core_pattern

picoarch "$CORES_PATH/${EMU_EXE}_libretro.so" "$ROM" SCANLINE > "$LOGS_PATH/$EMU_TAG.txt" 2>&1
echo "picoarch exit: $?" >> "$CORE_LOG"
echo "$CORE_PATTERN" > /proc/sys/kernel/core_pattern
