export LANG=C
mountpoint -q /sys/kernel/debug || mount -t debugfs none /sys/kernel/debug
# re-trigger the FF-A partition query so GenieZone logs its answer
rmmod ffa-module 2>/dev/null; rmmod ffa-core 2>/dev/null
insmod /root/ffa/ffa-core.ko && insmod /root/ffa/ffa-module.ko
sleep 1
dmesg | grep -E 'ARM FF-A' | tail -6
rmmod gzlog 2>/dev/null
insmod /run/gzlog.ko && echo gzlog-loaded
cat /sys/kernel/debug/gzlog > /run/gzlog.bin
ls -l /run/gzlog.bin
echo "== header bytes:"; od -An -tx4 -N 64 /run/gzlog.bin
echo "== printable strings count: $(strings -n 6 /run/gzlog.bin | wc -l)"
echo "== lines mentioning ffa/partition/vm/err:"
strings -n 6 /run/gzlog.bin | grep -iE 'ffa|partition|part_info|vmid|vm_id|0x84000060|0x84000068|err|fail|denied|invalid' | tail -60
echo "== last 40 strings:"
strings -n 6 /run/gzlog.bin | tail -40
