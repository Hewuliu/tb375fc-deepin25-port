export LANG=C
mountpoint -q /sys/kernel/debug || mount -t debugfs none /sys/kernel/debug
lsmod | grep -E 'ffa|isee' ; echo "-- loading ffa"
lsmod | grep -q '^ffa_module' || { insmod /root/ffa/ffa-core.ko; insmod /root/ffa/ffa-module.ko; }
sleep 1
ls /sys/bus/arm_ffa/devices/ | wc -l
dmesg -C 2>/dev/null; echo "-- loading isee-ffa"
insmod /root/fp/isee-ffa.ko; echo "insmod rc=$?"
sleep 5
dmesg | grep -vE 'audit|apparmor' | head -120
echo "== dev nodes:"; ls -l /dev/teei* /dev/tz_vfs /dev/isee_tee* /dev/ut_keymaster 2>&1
echo "== ffa driver binding:"; for d in /sys/bus/arm_ffa/devices/*; do [ -e $d/driver ] && echo "$d -> $(readlink $d/driver)"; done
echo "== kthreads:"; ps -eo pid,comm | grep -iE 'teei|tz_|isee|soter|ut_|bdrv|log' | head
echo "== gz ffa:"
lsmod | grep -q gzlog || insmod /run/gzlog.ko 2>/dev/null || { test -f /root/gzlog.ko && insmod /root/gzlog.ko; }
strings -n 6 /sys/kernel/debug/gzlog 2>/dev/null | grep -E '\[FFA|FFA-PART|mtee|TEEI|isee' | tail -15
