#!/bin/bash
# TB375FC: prepare the TEE modules, RPMB node and chroot device nodes at boot.
R=/opt/teeiroot
set -e
for m in ffa-core ffa-module; do
    lsmod | grep -q "^$(echo $m | tr '-' '_')" || insmod /root/ffa/$m.ko
done
lsmod | grep -q '^isee_ffa' || insmod /root/fp/isee-ffa.ko
lsmod | grep -q '^gf_tee' || insmod /root/fp/gf_tee.ko
sleep 2

# UFS RPMB LUN (user approved 2026-12-09); teei_daemon runs as uid 1000.
if [ -e /dev/bsg/0:0:0:49476 ]; then
    rm -f "$R/dev/0:0:0:49476"
    mknod "$R/dev/0:0:0:49476" c 242 1
    chmod 666 "$R/dev/0:0:0:49476"
fi

# refresh the char device nodes the Android TEE userspace expects
for n in teei_config tz_vfs teei_client isee_tee0 ut_keymaster teei_fp goodix_fp uinput; do
    [ -e /dev/$n ] || continue
    rm -f "$R/dev/$n"
    mknod "$R/dev/$n" c $((16#$(stat -c %t /dev/$n))) $((16#$(stat -c %T /dev/$n)))
done

mountpoint -q "$R/proc" || mount -t proc proc "$R/proc"
mountpoint -q "$R/sys" || mount -o bind,ro /sys "$R/sys"
exit 0
