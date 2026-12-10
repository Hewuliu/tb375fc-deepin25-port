#!/bin/bash
# Run the MicroTrust TEE daemon once per boot inside the chroot.
R=/opt/teeiroot
ARGS="$(sed -n '/^service teei_daemon/,/class core/p' "$R/vendor/etc/init/microtrust.rc" | grep -oE '\-[rt] [0-9a-f]{32}' | tr '\n' ' ')"
export LD_PRELOAD=/system/lib64/libpropshim.so
exec /usr/sbin/chroot "$R" /vendor/bin/teei_daemon $ARGS
