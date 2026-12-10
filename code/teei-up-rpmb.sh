#!/bin/bash
# Same as teei-up.sh but allows the UFS RPMB node in the chroot (user approved).
export LANG=C
R=/opt/teeiroot
if [ -e $R/dev/block ] || [ -e $R/dev/bsg ]; then echo "ABORT: unexpected block/bsg node in chroot"; exit 1; fi
lsmod | grep -q '^ffa_module' || { insmod /root/ffa/ffa-core.ko && insmod /root/ffa/ffa-module.ko; } || exit 1
lsmod | grep -q '^isee_ffa' || insmod /root/fp/isee-ffa.ko || exit 1
lsmod | grep -q '^gf_tee' || insmod /root/fp/gf_tee.ko || exit 1
sleep 2
ls /dev/teei_config /dev/tz_vfs /dev/goodix_fp >/dev/null || exit 1
# refresh char nodes in the chroot (majors are dynamic)
for n in teei_config tz_vfs teei_client isee_tee0 ut_keymaster teei_fp goodix_fp uinput; do
	rm -f $R/dev/$n
	mknod $R/dev/$n c $((16#$(stat -c %t /dev/$n))) $((16#$(stat -c %T /dev/$n)))
done
mountpoint -q $R/proc || mount -t proc proc $R/proc
mountpoint -q $R/sys || mount -o bind,ro /sys $R/sys
pgrep -x teei_daemon >/dev/null && { echo "daemon already running"; exit 0; }
ARGS="$(sed -n '/^service teei_daemon/,/class core/p' $R/vendor/etc/init/microtrust.rc | grep -oE '\-[rt] [0-9a-f]{32}' | tr '\n' ' ')"
systemd-run --unit=teei-daemon --collect -p StandardOutput=file:/run/teei.out -p StandardError=file:/run/teei.out \
	-E LD_PRELOAD=/system/lib64/libpropshim.so chroot $R /vendor/bin/teei_daemon $ARGS
echo started
