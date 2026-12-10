#!/bin/bash
# Build fpbridge for bionic on the tablet (run from WSL).
set -e
SRC=/tmp/fpsrc
mkdir -p $SRC
cp -f "/mnt/c/Users/hzz20/Desktop/平板系统/fp-work/crt.S" $SRC/crt.S
cp -f "/mnt/c/Users/hzz20/Desktop/平板系统/fp-work/fpbridge.c" $SRC/fpbridge.c
cd $SRC
aarch64-linux-gnu-gcc -O1 -fPIE -pie -nostdlib -fno-stack-protector -fno-builtin \
  -fno-asynchronous-unwind-tables -Wl,--dynamic-linker=/system/bin/linker64 \
  -Wl,--hash-style=both -Wl,-z,noexecstack -Wl,--allow-shlib-undefined \
  -o /tmp/fpbridge crt.S fpbridge.c \
  -L/tmp/vrd/system/lib64 -l:libc.so -l:libdl.so -l:libbinder_ndk.so
echo "build ok"
aarch64-linux-gnu-readelf -d /tmp/fpbridge | grep -E 'NEEDED'
