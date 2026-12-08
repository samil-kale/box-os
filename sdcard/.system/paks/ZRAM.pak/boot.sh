#!/bin/sh
# ZRAM.pak, test build: checks once whether the stock kernel loads zram, see TODO.md
# its log $LOGS_PATH/zram-check.txt marks the check as done, delete it to check again

DIR=$(dirname "$0")
LOG="$LOGS_PATH/zram-check.txt"
[ -f "$LOG" ] && exit 0

# what the kernel offers, before anything is loaded
{
	echo "== uname -a"; uname -a
	echo "== /proc/cmdline"; cat /proc/cmdline
	echo "== /proc/meminfo"; cat /proc/meminfo
	echo "== /proc/swaps"; cat /proc/swaps
	echo "== /proc/modules"; cat /proc/modules
	echo "== /proc/crypto"; cat /proc/crypto
	echo "== /proc/config.gz"; zcat /proc/config.gz 2>&1 | head -5000
	echo "== exported symbols"; grep ' __ksymtab_' /proc/kallsyms | sed 's/.* __ksymtab_//' | sort
} > "$LOG" 2>&1
sync # the log exists before a module could crash the kernel, so the next boot doesn't try again

# load the modules, try /dev/zram0 as a block device and as swap, then unload them
{
	echo "== insmod zsmalloc.ko"; insmod "$DIR/zsmalloc.ko"; echo "exit $?"
	echo "== insmod zram.ko"; insmod "$DIR/zram.ko" num_devices=1; echo "exit $?"
	sync
	if [ ! -b /dev/zram0 ]; then # without a device manager, the node is made by hand
		MAJOR=$(sed -n 's/^ *\([0-9]*\) zram$/\1/p' /proc/devices)
		[ -n "$MAJOR" ] && mknod /dev/zram0 b "$MAJOR" 0
	fi
	echo "== /dev/zram0"; ls -l /dev/zram0
	echo "== comp_algorithm"; cat /sys/block/zram0/comp_algorithm

	echo "== write picoarch and read it back"
	FILE=/mnt/SDCARD/.system/bin/picoarch
	echo 32M > /sys/block/zram0/disksize; echo "disksize exit $?"
	cat "$FILE" > /dev/zram0; echo "write exit $?"
	sync
	echo 3 > /proc/sys/vm/drop_caches # the read back comes from zram, not from the page cache
	md5sum < "$FILE"
	head -c "$(stat -c%s "$FILE")" /dev/zram0 | md5sum
	echo "mm_stat: $(cat /sys/block/zram0/mm_stat)" # the original and the compressed size come first

	echo "== swap"
	echo 1 > /sys/block/zram0/reset
	echo 32M > /sys/block/zram0/disksize; echo "disksize exit $?"
	mkswap /dev/zram0; echo "mkswap exit $?"
	swapon /dev/zram0; echo "swapon exit $?"
	cat /proc/swaps
	swapoff /dev/zram0; echo "swapoff exit $?"
	echo 1 > /sys/block/zram0/reset

	echo "== rmmod"
	rmmod zram; echo "zram exit $?"
	rmmod zsmalloc; echo "zsmalloc exit $?"
	echo "== dmesg"; dmesg | tail -60
} >> "$LOG" 2>&1
sync
