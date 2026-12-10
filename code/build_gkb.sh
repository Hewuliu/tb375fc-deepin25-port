#!/bin/bash
# Build gkbridge for bionic on the tablet (run from WSL).
set -e
SRC=/tmp/gksrc
mkdir -p $SRC
cp -f "/mnt/c/Users/hzz20/Desktop/平板系统/fp-work/crt.S" $SRC/crt.S
cp -f "/mnt/c/Users/hzz20/Desktop/平板系统/fp-work/gkbridge.c" $SRC/gkbridge.c
cd $SRC
aarch64-linux-gnu-gcc -O1 -fPIE -pie -nostdlib -fno-stack-protector -fno-builtin \
  -fno-asynchronous-unwind-tables -Wl,--dynamic-linker=/system/bin/linker64 \
  -Wl,--hash-style=both -Wl,-z,noexecstack -Wl,--allow-shlib-undefined \
  -o /tmp/gkbridge crt.S gkbridge.c \
  -L/tmp/vrd/system/lib64 -l:libc.so -l:libbinder_ndk.so
echo "build ok"
aarch64-linux-gnu-readelf -d /tmp/gkbridge | grep -E 'NEEDED|INTERP'
