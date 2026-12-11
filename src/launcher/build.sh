#!/bin/sh
cd "$(dirname "$0")"
for d in c_k32 c_u32 c_gdi c_sh winmm; do llvm-dlltool -m i386 -d $d.def -l $d.lib -k 2>/dev/null || llvm-dlltool -m i386 -d $d.def -l $d.lib; done
echo '1 ICON "spicekof2x.ico"' > app.rc && llvm-rc /fo app.res app.rc >/dev/null
clang --target=i686-pc-windows-msvc -O2 -ffreestanding -fno-builtin -fno-stack-protector -mno-sse -Wall -Wno-unused-function -Wno-unused-variable -c app.c -o app.obj || exit 1
lld-link /subsystem:windows /entry:start /nodefaultlib /out:"KOF XIII Launcher.exe" app.obj app.res c_k32.lib c_u32.lib c_gdi.lib c_sh.lib winmm.lib || exit 1
ls -la "KOF XIII Launcher.exe"
