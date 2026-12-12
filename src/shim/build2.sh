#!/bin/sh
# build2.sh <release|test> <output name>   -> /mnt/user-data/outputs/<name>.dll
# release: network test switches compiled out, linked with ggpo.lib.  test: -DSPK_TEST, linked with ggpo_test.lib.
cd "$(dirname "$0")"
D=""; L=../ggpo_port/ggpo.lib
[ "$1" = test ] && D="-DSPK_TEST" && L=../ggpo_port/ggpo_test.lib
rm -f d3d9fix.obj d3d9.dll   # a failed build must not leave the previous binary to be copied out below
clang --target=i686-pc-windows-msvc -O2 -ffreestanding -fno-builtin -fno-stack-protector -mno-sse -fno-omit-frame-pointer -include stdbool.h $D -c d3d9fix.c -o d3d9fix.obj 2>&1 | grep -E -B2 -A6 "error" | head -40
lld-link /dll /nodefaultlib /entry:_DllMainCRTStartup@12 /def:d3d9.def /out:d3d9.dll /map:d3d9.map d3d9fix.obj $L ../ggpo_port/ws2_32.lib ../ggpo_port/g_k32.lib ../ggpo_port/g_u32.lib kernel32.lib user32.lib gdi32.lib advapi32.lib winmm.lib 2>&1 | head
[ -f d3d9.dll ] || { echo "BUILD FAILED - nothing copied"; exit 1; }
sha256sum d3d9.dll | cut -c1-16; cp d3d9.dll /mnt/user-data/outputs/$2.dll; cp d3d9.map $2.map
