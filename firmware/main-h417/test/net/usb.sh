#!/bin/bash
# test/net/usb.sh - the USB cable as a second network, on the PC. wsl.exe -d Ubuntu-24.04 -- bash "<this file>"
set -e
FW=$(cd "$(dirname "$0")/../.." && pwd); OUT=/tmp/pa-net; mkdir -p $OUT; cd "$FW"
g++ -std=c++17 -O1 -g -Wall -Wextra -fsanitize=address,undefined -fno-sanitize-recover=undefined -I include -I src \
    test/net/net_tap.cpp src/net/*.cpp src/v3f/FatW.cpp src/v3f/Fat32.cpp src/system/Fmt.cpp -o $OUT/net_tap_usb
exec unshare -Urn timeout 80 python3 -u test/net/usb_net_test.py $OUT/net_tap_usb
