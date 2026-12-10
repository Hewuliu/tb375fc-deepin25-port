#!/bin/bash
# Build fpbridge for bionic (run from a Linux host with aarch64-linux-gnu-gcc).
# SRC   : directory containing crt.S / fpbridge.c (default: this script's dir)
# BIONIC: bionic system/lib64 extracted from the device's vendor_boot ramdisk
# OUT   : output binary
set -e
SRC=${SRC:-$(cd "$(dirname "$0")" && pwd)}
BIONIC=${BIONIC:-/tmp/vrd/system/lib64}
OUT=${OUT:-/tmp/fpbridge}
cd "$SRC"
aarch64-linux-gnu-gcc -O1 -fPIE -pie -nostdlib -fno-stack-protector -fno-builtin \
  -fno-asynchronous-unwind-tables -Wl,--dynamic-linker=/system/bin/linker64 \
  -Wl,--hash-style=both -Wl,-z,noexecstack -Wl,--allow-shlib-undefined \
  -o "$OUT" crt.S fpbridge.c \
  -L"$BIONIC" -l:libc.so -l:libdl.so -l:libbinder_ndk.so
echo "build ok: $OUT"
aarch64-linux-gnu-readelf -d "$OUT" | grep -E 'NEEDED'
