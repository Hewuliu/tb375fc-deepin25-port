#!/bin/bash
# Setup with RPMB exposed to the TEE (user approved 2026-12-09).
R=/opt/teeiroot
set -x

mkdir -p /dev/binderfs
mountpoint -q /dev/binderfs || mount -t binder binder /dev/binderfs
[ -e $R/dev/binder ] || touch $R/dev/binder
mountpoint -q $R/dev/binder || mount --bind /dev/binderfs/binder $R/dev/binder

# RPMB node for teei_daemon (UFS); host exposes it under /dev/bsg/
if [ ! -e /dev/bsg/0:0:0:49476 ]; then echo "RPWB NODE MISSING"; exit 1; fi
[ -e "$R/dev/0:0:0:49476" ] || touch "$R/dev/0:0:0:49476"
mountpoint -q "$R/dev/0:0:0:49476" || mount --bind /dev/bsg/0:0:0:49476 "$R/dev/0:0:0:49476"

bash /root/fp/teei-up-rpmb.sh
sleep 3

pkill -x servicemanager 2>/dev/null
systemctl reset-failed svmgr 2>/dev/null
rm -f /run/svm.out
systemd-run --unit=svmgr --collect -p StandardOutput=file:/run/svm.out -p StandardError=file:/run/svm.out \
  -E LD_PRELOAD=/system/lib64/libpropshim.so chroot $R /system/bin/servicemanager
sleep 2

systemctl reset-failed gksvc 2>/dev/null
rm -f /run/gksvc.out
systemd-run --unit=gksvc --collect -p StandardOutput=file:/run/gksvc.out -p StandardError=file:/run/gksvc.out \
  -E LD_PRELOAD=/system/lib64/libpropshim.so chroot $R /vendor/bin/hw/android.hardware.gatekeeper-service.beanpod
sleep 2

echo "== states:"
systemctl is-active teei-daemon svmgr gksvc
