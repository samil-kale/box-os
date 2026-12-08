#!/bin/sh
# WiFi.pak, switches the wifi hardware and its services for the launcher
# which keeps the setting in $USERDATA_PATH/.wifi/wifi_on.txt
# usage: wifi.sh on|off|renew|ftp|ntp|powersave

DIR=$(dirname "$0")
CONF=/appconfigs/wpa_supplicant.conf

# the launcher switches FTP and NTP too, $USERDATA_PATH/.wifi/ftp_on.txt keeps the setting of FTP, NTP is on unless ntp_off.txt
update_ftp() {
	killall ftpd > /dev/null 2>&1
	killall tcpsvd > /dev/null 2>&1
	if [ -f "$USERDATA_PATH/.wifi/ftp_on.txt" ]; then
		tcpsvd -E 0.0.0.0 21 ftpd -w /mnt/SDCARD > /dev/null 2>&1 &
	fi
}
update_ntp() {
	killall ntpd > /dev/null 2>&1
	if [ ! -f "$USERDATA_PATH/.wifi/ntp_off.txt" ]; then
		ntpd -p 216.239.35.12 -S "/sbin/hwclock -w -u" > /dev/null 2>&1 &
	fi
}
# power save is on unless $USERDATA_PATH/.wifi/powersave_off.txt, the launcher turns it off while it loads covers
update_powersave() {
	if [ -f "$USERDATA_PATH/.wifi/powersave_off.txt" ]; then
		powersave off
	else
		powersave on
	fi
}

case "$1" in
on)
	if ! cat /proc/modules | grep -c 8188fu; then
		insmod "$DIR/8188fu.ko"
	fi
	ifconfig lo up
	/customer/app/axp_test wifion
	sleep 2
	ifconfig wlan0 up

	# the launcher scans and joins networks over the control interface, wpa_supplicant saves them
	if ! grep -q '^ctrl_interface=' "$CONF" 2>/dev/null || ! grep -q '^update_config=1' "$CONF"; then
		{
			echo "ctrl_interface=/var/run/wpa_supplicant"
			echo "update_config=1"
			grep -v -e '^ctrl_interface=' -e '^update_config=' "$CONF" 2>/dev/null
		} > /tmp/wpa_supplicant.conf
		mv /tmp/wpa_supplicant.conf "$CONF"
	fi
	/customer/app/wpa_supplicant -B -D nl80211 -iwlan0 -c "$CONF"
	ln -sf /dev/null /tmp/udhcpc.log
	udhcpc -i wlan0 -s /etc/init.d/udhcpc.script > /dev/null 2>&1 &

	killall telnetd > /dev/null 2>&1 &

	update_ftp
	update_ntp
	update_powersave
	;;
off)
	killall ntpd > /dev/null 2>&1 &
	killall telnetd > /dev/null 2>&1 &
	killall ftpd > /dev/null 2>&1 &
	killall tcpsvd > /dev/null 2>&1 &
	killall wpa_supplicant > /dev/null 2>&1 &
	killall udhcpc > /dev/null 2>&1 &
	ifconfig wlan0 down
	/customer/app/axp_test wifioff
	;;
renew)
	# after joining another network
	killall udhcpc > /dev/null 2>&1
	udhcpc -i wlan0 -s /etc/init.d/udhcpc.script > /dev/null 2>&1 &
	;;
ftp)
	update_ftp
	;;
ntp)
	update_ntp
	;;
powersave)
	update_powersave
	;;
esac
