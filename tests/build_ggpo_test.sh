#!/bin/sh
# build_ggpo_test.sh <ggpo source root (the folder holding src/lib/ggpo, patched)>  -> /tmp/spk_test_ggpo
set -e
T="$(cd "$(dirname "$0")" && pwd)"; cd "$1/src/lib/ggpo"; mkdir -p /tmp/spk_gg
O="-std=c++14 -fpermissive -w -g -O1 -fsanitize=address,undefined -D_WINDOWS -DWIN32 -I$T/ggpo_h -I../../include -I. -Inetwork -Ibackends"
sed 's/sin_addr\.S_un\.S_addr/sin_addr.s_addr/g' network/udp_proto.cpp > /tmp/spk_gg/udp_proto.cpp
for f in main.cpp backends/p2p.cpp sync.cpp input_queue.cpp game_input.cpp bitvector.cpp timesync.cpp poll.cpp log.cpp platform_windows.cpp /tmp/spk_gg/udp_proto.cpp backends/spectator.cpp backends/synctest.cpp "$T/test_ggpo.cpp"; do
  g++ $O -c "$f" -o /tmp/spk_gg/$(basename "$f" .cpp).o; done
g++ -fsanitize=address,undefined /tmp/spk_gg/*.o -o /tmp/spk_test_ggpo
