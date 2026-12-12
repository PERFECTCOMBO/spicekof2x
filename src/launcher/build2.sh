#!/bin/sh
# build2.sh <release|test> -> "KOF XIII Launcher.exe" (release) or "KOF XIII Launcher test.exe" (test: also runs as
# "KOF XIII SelfTest.exe" / "KOF XIII UpdTest.exe"). No import library for winmm: it is loaded from the system folder at run time.
cd "$(dirname "$0")"
for d in c_k32 c_u32 c_gdi c_sh; do llvm-dlltool -m i386 -d $d.def -l $d.lib -k 2>/dev/null || llvm-dlltool -m i386 -d $d.def -l $d.lib; done
echo '1 ICON "spicekof2x.ico"' > app.rc && llvm-rc /fo app.res app.rc >/dev/null
D=""; O="KOF XIII Launcher.exe"; [ "$1" = test ] && D="-DSPK_TEST" && O="KOF XIII Launcher test.exe"
clang --target=i686-pc-windows-msvc -O2 -ffreestanding -fno-builtin -fno-stack-protector -mno-sse -Wall -Wno-unused-function -Wno-unused-variable -Wno-unused-but-set-variable $D -c app.c -o app.obj || exit 1
lld-link /subsystem:windows /entry:start /nodefaultlib /out:"$O" app.obj app.res c_k32.lib c_u32.lib c_gdi.lib c_sh.lib || exit 1
ls -la "$O"; sha256sum "$O" | cut -c1-16
