#!/bin/sh
# PORTS.pak, starts a shortcut of Roms/PORTS/Shortcuts as Onion's Emu/PORTS/launch.sh does

###############################

EMU_TAG=$(basename "$(dirname "$0")" .pak)
PAK_PATH=$(dirname "$0")
ROM="$1"
PORT_PATH=/tmp/port.sh

# as on Onion: swap for the ports that need more than the RAM, cpuclock for those that ask for a clock, and the model they read
needs-swap
export PATH="$PAK_PATH/bin:$PATH"
echo 354 > /tmp/deviceModel

# the shortcuts of Onion's Ports Collection call its launch_standalone.sh and launch_retroarch.sh, a copy calls this pak's
sed -e "s|/mnt/SDCARD/Emu/PORTS/launch_standalone.sh|$PAK_PATH/launch_standalone.sh|g" \
	-e "s|/mnt/SDCARD/Emu/PORTS/launch_retroarch.sh|$PAK_PATH/launch_retroarch.sh|g" "$ROM" > "$PORT_PATH"
export PORT_SHORTCUT="$ROM" # picoarch names a RetroArch port by it, as the launcher does

# miyoo64's games turn the picture themselves, for Onion's SDL that leaves the panel as mounted, so the system's SDL doesn't
grep -q "a launcher (Onion Ports) that only hands over to App/" "$ROM" && export SDL_NO_ROTATE=1

pgrep audioserver.mod > /dev/null && AUDIOSERVER=1
cd "$(dirname "$ROM")"
sh "$PORT_PATH" > "$LOGS_PATH/$EMU_TAG.txt" 2>&1
rm -f "$PORT_PATH"

# a port with KillAudioserver=1 stopped it, the emulators' sound goes through it
if [ "$AUDIOSERVER" = "1" ] && ! pgrep audioserver.mod > /dev/null; then
	LD_PRELOAD=as_preload.so audioserver.mod &
fi
