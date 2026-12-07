#!/bin/sh
# WiFi.pak, switches the wifi hardware and its services for the launcher
# which keeps the setting in $USERDATA_PATH/.wifi/wifi_on.txt
# usage: wifi.sh on|off|renew|ftp|ntp

DIR=$(dirname "$0")
CONF=/appconfigs/wpa_supplicant.conf

# the launcher switches FTP and NTP too, $USERDATA_PATH/.wifi/ftp_on.txt and ntp_on.txt keep the settings
update_ftp() {
	killall ftpd > /dev/null 2>&1
	killall tcpsvd > /dev/null 2>&1
	if [ -f "$USERDATA_PATH/.wifi/ftp_on.txt" ]; then
		tcpsvd -E 0.0.0.0 21 ftpd -w /mnt/SDCARD > /dev/null 2>&1 &
	fi
}
update_ntp() {
	killall ntpd > /dev/null 2>&1
	if [ -f "$USERDATA_PATH/.wifi/ntp_on.txt" ]; then
		ntpd -p 216.239.35.12 -S "/sbin/hwclock -w -u" > /dev/null 2>&1 &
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

	# Telnet
	if [ -f "$USERDATA_PATH/.wifi/telnet_on.txt" ] && [ -f "$TOOLS_PATH/Telnet.pak/launch.sh" ]; then
		(cd / && telnetd -l sh)
	else
		killall telnetd > /dev/null 2>&1 &
	fi

	update_ftp
	update_ntp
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
esac
