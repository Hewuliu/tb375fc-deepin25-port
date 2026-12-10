W=/root/tb375fc/src/ext/ffa-probe
O=/root/tb375fc/build/tb375fc/out
cd $W
rm -f *.o *.ko arm-ffa.*
printf 'obj-m := ffa-core.o ffa-module.o\nffa-core-y := bus.o\nffa-module-y := driver.o smccc.o\nccflags-y += -DCONFIG_ARM_FFA_SMCCC=1 -DCONFIG_ARM_FFA_TRANSPORT_MODULE=1\n' > Makefile
make -C $O M=$W ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- modules 2>&1 | grep -E 'error|WARNING|LD \[M\]' | head
ls -l $W/*.ko
for k in ffa-core ffa-module; do
	for s in $(aarch64-linux-gnu-nm -u $k.ko | awk '{print $2}'); do
		grep -qP "\t$s\t" $O/Module.symvers || grep -q " T $s$" <(aarch64-linux-gnu-nm ffa-core.ko) || echo "$k UNRESOLVED: $s"
	done
done | head
tar -C $W -cf /tmp/ffa.tar ffa-core.ko ffa-module.ko; sha256sum /tmp/ffa.tar | cut -c1-16
