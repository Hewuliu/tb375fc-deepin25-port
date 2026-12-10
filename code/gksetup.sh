#!/bin/bash
# One-shot gatekeeper experiment setup. Run after every boot on the tablet.
R=/opt/teeiroot
set -x

mkdir -p /dev/binderfs
mountpoint -q /dev/binderfs || mount -t binder binder /dev/binderfs
[ -e $R/dev/binder ] || touch $R/dev/binder
mountpoint -q $R/dev/binder || mount --bind /dev/binderfs/binder $R/dev/binder

# TEE: only once per boot (teei_daemon cannot be restarted)
bash /root/fp/teei-up.sh
sleep 3

# servicemanager
pkill -x servicemanager 2>/dev/null
systemctl reset-failed svmgr 2>/dev/null
rm -f /run/svm.out
systemd-run --unit=svmgr --collect -p StandardOutput=file:/run/svm.out -p StandardError=file:/run/svm.out \
  -E LD_PRELOAD=/system/lib64/libpropshim.so chroot $R /system/bin/servicemanager
sleep 2

# vendor gatekeeper HAL service
systemctl reset-failed gksvc 2>/dev/null
rm -f /run/gksvc.out
systemd-run --unit=gksvc --collect -p StandardOutput=file:/run/gksvc.out -p StandardError=file:/run/gksvc.out \
  -E LD_PRELOAD=/system/lib64/libpropshim.so chroot $R /vendor/bin/hw/android.hardware.gatekeeper-service.beanpod
sleep 2

echo "== states:"
systemctl is-active teei-daemon svmgr gksvc
