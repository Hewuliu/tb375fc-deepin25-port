export LANG=C
cd /root && mkdir -p ffa && tar -C ffa -xf /run/ffa.tar
dmesg -C
insmod /root/ffa/ffa-core.ko && echo core-ok
insmod /root/ffa/ffa-module.ko && echo module-ok
sleep 1
dmesg | cut -c1-170
echo "== devices:"
for d in /sys/bus/arm_ffa/devices/*; do
	[ -e "$d" ] || continue
	echo "${d##*/}: uuid=$(cat $d/uuid 2>/dev/null) id=$(cat $d/partition_id 2>/dev/null) modalias=$(cat $d/modalias 2>/dev/null)"
done
