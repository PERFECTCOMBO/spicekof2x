#!/bin/sh
# rebuild one ggpo object and put it back into ggpo.lib:  ./build_obj.sh backends/p2p.cpp obj_p2p.o
cd /home/claude/ggpo_port
clang++ --target=i686-pc-windows-msvc -O2 -ffreestanding -fno-builtin -fno-stack-protector -mno-sse -fno-exceptions -fno-rtti -Ishim -Isrc/include -Isrc/lib/ggpo -D_WINDOWS -DWIN32 -c src/lib/ggpo/$1 -o $2 && llvm-ar r ggpo.lib $2
