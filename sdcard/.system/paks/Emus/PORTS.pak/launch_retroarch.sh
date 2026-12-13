#!/bin/sh
# RedOnion's launch_retroarch.sh (GPL-3.0), https://github.com/Amiga500/Onion/blob/3b3b041455dd6a15b159e3e9dbb94b5a758b1fa1/static/packages/Emu/Ports%20Collection/Emu/PORTS/launch_retroarch.sh
# box-os: the core runs in picoarch from PORTS.pak/cores, named by the port's shortcut, and stop_audioserver.sh is in PORTS.pak

echo -ne "\n\n"
echo --------------------------------------------------------------------
echo ":: RETROARCH PORT LAUNCH"
echo --------------------------------------------------------------------

GameName="$1"
Core="$2"
RomDir="/mnt/SDCARD/Roms/PORTS/Games/$3"
RomFile="$4"
Arguments="$5"
KillAudioserver="$6"
PerformanceMode="$7"


if [ -z "$RomFile" ]; then
	echo " No RomFile specified."
else
	find "$RomDir" -maxdepth 1 -type f -iname "$RomFile" | grep .
	if [ ! $? -eq 0 ]; then
		# box-os: names the file and its folder, Onion's names neither
		echo "$RomFile is missing in\nRoms/PORTS/Games/$3.">/tmp/MissingPortFile.tmp
		exit
	fi
	RomFullPath="$RomDir/$RomFile"
fi

echo GameName ---------- : $GameName
echo Core -------------- : $Core
echo RomFullPath ------- : $RomFullPath
echo Arguments --------- : $Arguments
echo KillAudioserver --- : $KillAudioserver
echo PerformanceMode --- : $PerformanceMode




echo --------------------------------------------------------------------
echo ":: APPLYING ADDITIONAL CONFIGURATION"
echo --------------------------------------------------------------------

if [ "$KillAudioserver" = "1" ]; then . "$(dirname "$0")/stop_audioserver.sh"; fi
if [ "$PerformanceMode" = "1" ]; then echo performance > /sys/devices/system/cpu/cpu0/cpufreq/scaling_governor; fi

echo --------------------------------------------------------------------
echo ":: RUNNING THE PORT"
echo --------------------------------------------------------------------

# box-os: as the emulators' paks run picoarch
mkdir -p "$BIOS_PATH/PORTS"
mkdir -p "$SAVES_PATH/PORTS"
HOME="$USERDATA_PATH"
cd "$HOME"


echo running "$GameName" ...


# box-os: picoarch names the port by its shortcut, which PORTS.pak's launch.sh exports, and loads RomFullPath, or no file when it is empty;
# Arguments are RetroArch's, eg. Flashback's --config, picoarch has none
echo -ne "Command line : \nCONTENT_FILE=\"$RomFullPath\" picoarch \"$(dirname "$0")/cores/${Core}_libretro.so\" \"$PORT_SHORTCUT\"\n\n\n"
CONTENT_FILE="$RomFullPath" picoarch "$(dirname "$0")/cores/${Core}_libretro.so" "$PORT_SHORTCUT"


echo --------------------------------------------------------------------
echo ":: POST RUNNING TASKS"
echo --------------------------------------------------------------------

unset LD_PRELOAD

echo -ne "\n\n"
