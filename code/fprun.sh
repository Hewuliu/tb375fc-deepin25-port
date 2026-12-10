export LANG=C
ps -o user,uid,pid,comm -C teei_daemon
ls -ld /opt/teeiroot/data/vendor/thh /opt/teeiroot/data/gf_data
grep -c TEEI_BOOT_OK /dev/null; dmesg | grep -E 'TEEI_BOOT_OK|verify device model' | head -3
dmesg -C
LD_PRELOAD=/system/lib64/libpropshim.so timeout -s TERM 90 chroot /opt/teeiroot /vendor/bin/fpbridge info 10 > /run/fpb.out 2>&1; echo "rc=$?"
echo "== fpbridge+HAL output:"; grep -vE 'cannot be preloaded|linker configuration|\[shim\] get (libc\.|heapprofd|ro\.arch)' /run/fpb.out | head -200
echo "== dmesg (gf + fp_ta + errors):"; dmesg | grep -E '\[gf\]|fp_ta|<err>|Oops|SIGSEGV' | grep -vE 'fp_ta   \| *$' | head -200
for r in /sys/class/regulator/regulator.*; do [ "$(cat $r/name)" = mt6368_vfp ] && echo "vfp state=$(cat $r/state) uV=$(cat $r/microvolts)"; done
grep -iE 'goodix' /proc/interrupts
echo "== daemon:"; systemctl is-active teei-daemon; grep -E 'SIGSEGV|Fatal|EACCES|errno = 13' /run/teei.out | tail -10
echo "== storage:"; ls -l /opt/teeiroot/data/vendor/thh | grep -v '^d' ; ls -l /opt/teeiroot/data/gf_data
