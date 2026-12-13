#!/bin/sh
# PORTS.pak, starts a shortcut of Roms/PORTS/Shortcuts as Onion's Emu/PORTS/launch.sh does

###############################

EMU_TAG=$(basename "$(dirname "$0")" .pak)
PAK_PATH=$(dirname "$0")
ROM="$1"
PORT_PATH=/tmp/port.sh

# the shortcuts of Onion's Ports Collection call its launch_standalone.sh, a copy calls this pak's
sed "s|/mnt/SDCARD/Emu/PORTS/launch_standalone.sh|$PAK_PATH/launch_standalone.sh|g" "$ROM" > "$PORT_PATH"

pgrep audioserver.mod > /dev/null && AUDIOSERVER=1
cd "$(dirname "$ROM")"
sh "$PORT_PATH" > "$LOGS_PATH/$EMU_TAG.txt" 2>&1
rm -f "$PORT_PATH"

# a port with KillAudioserver=1 stopped it, the emulators' sound goes through it
if [ "$AUDIOSERVER" = "1" ] && ! pgrep audioserver.mod > /dev/null; then
	LD_PRELOAD=as_preload.so audioserver.mod &
fi
