#!/bin/sh
cd "$(dirname "$0")"
clang --target=i686-pc-windows-msvc -O2 -ffreestanding -fno-builtin -fno-stack-protector -mno-sse -fno-omit-frame-pointer -include stdbool.h -c d3d9fix.c -o d3d9fix.obj 2>&1 | grep -E -A3 "error" | head -20
lld-link /dll /nodefaultlib /entry:_DllMainCRTStartup@12 /def:d3d9.def /out:d3d9.dll /map:d3d9.map d3d9fix.obj ../ggpo_port/ggpo.lib ../ggpo_port/ws2_32.lib ../ggpo_port/g_k32.lib ../ggpo_port/g_u32.lib kernel32.lib user32.lib gdi32.lib advapi32.lib winmm.lib 2>&1 | head
md5sum d3d9.dll
