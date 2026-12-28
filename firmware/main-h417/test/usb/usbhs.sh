#!/bin/bash
# test/usb/usbhs.sh - board/Usb.cpp with USB 2.0 against a PC in software. wsl.exe -d Ubuntu-24.04 -- bash "<this file>"
set -e
FW=$(cd "$(dirname "$0")/../.." && pwd); O=/tmp/pa-usbhs; rm -rf $O; mkdir -p $O; cd "$FW"
SDK=$(ls -d /mnt/c/Users/*/.platformio/packages/framework-wch-noneos-sdk 2>/dev/null | sed -n 1p)
# RISC-V lines out, the rest is the shipped file
mkdir -p $O/stub; touch $O/stub/debug.h
sed -e 's/__asm volatile("csrr %0, 0x800" : "=r"(g));/g = 0u;/' -e 's/~Crit() {.*}/~Crit() {}/' -e 's/__disable_irq();//' -e 's/ PA_IRQ;/;/' -e 's/NVIC_[A-Za-z]*(/nv(/' src/board/Usb.cpp > $O/Usb_pc.cpp
g++ -std=c++17 -O1 -g -w -fpermissive -no-pie -fno-pie -DCore_V5F -DCFG_PC_TEST -include test/usb/pc.h -I $O -I include -I src \
    -I $SDK/Peripheral/ch32h417/inc -I $SDK/Core/ch32h417 -I $SDK/System/ch32h417/v5f -I $O/stub test/usb/usbhs_test.cpp src/system/Fmt.cpp -o $O/t 2> $O/err || { grep -E "error|undefined" $O/err | sort | uniq -c | sort -rn | sed -n 1,30p; exit 1; }
timeout 60 $O/t
