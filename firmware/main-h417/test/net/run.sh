#!/bin/bash
# test/net/run.sh - builds the stack for Linux and tests it on a TAP device in its own network namespace (no root).
# From Windows: wsl.exe -d Ubuntu-24.04 -- bash "<this file>"   Output: /tmp/pa-net
set -e
HERE=$(cd "$(dirname "$0")" && pwd); FW=$(cd "$HERE/../.." && pwd); OUT=${PA_NET_OUT:-/tmp/pa-net}; mkdir -p $OUT
cd "$FW"
g++ -std=c++17 -O1 -g -Wall -Wextra -fsanitize=address,undefined -fno-sanitize-recover=undefined -I include -I src \
    test/net/net_tap.cpp src/net/*.cpp src/v3f/FatW.cpp src/v3f/Fat32.cpp src/system/Fmt.cpp -o $OUT/net_tap
$OUT/net_tap simpack > $OUT/simpack.log & P=$!
$OUT/net_tap sim   # the clock and the PC modelled: the same result on a busy computer
wait $P || { cat $OUT/simpack.log; exit 1; }
tail -n 3 $OUT/simpack.log
exec unshare -Urn python3 -u test/net/net_test.py $OUT/net_tap "$@"
