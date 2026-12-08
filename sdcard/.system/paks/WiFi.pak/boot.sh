#!/bin/sh
# WiFi.pak

mkdir -p "$USERDATA_PATH/.wifi"

if [ -f "$USERDATA_PATH/.wifi/wifi_on.txt" ]; then
	/mnt/SDCARD/.system/paks/WiFi.pak/wifi.sh on
else
	killall telnetd > /dev/null 2>&1 &
fi
