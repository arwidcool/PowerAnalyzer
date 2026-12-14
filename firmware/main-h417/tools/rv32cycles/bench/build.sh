#!/bin/sh
# Builds the bench ELF with the firmware's compiler and -Os, RV32IM + Zba/Zbb/Zbs (the V3F's -march without the C
# and xw compressed forms, which rv32cycles does not decode: same instructions, longer encodings). Then runs it.
set -e
cd "$(dirname "$0")/../../.."
T=~/.platformio/packages/toolchain-riscv/bin/riscv-wch-elf-g++
OUT=D:/pio-build/rv32cycles-bench
mkdir -p $OUT
$T -Os -g -march=rv32im_zba_zbb_zbs -mabi=ilp32 -std=gnu++17 -fno-rtti -fno-exceptions -fno-threadsafe-statics \
  -ffunction-sections -fdata-sections -ffreestanding -fno-builtin -nostdlib -DPA_TEST_SCREENS=1 \
  -Iinclude -Isrc -Isrc/display -Wl,--gc-sections -T tools/rv32cycles/bench/bench.ld \
  tools/rv32cycles/bench/bench.cpp src/display/Gfx.cpp src/display/Frame.cpp src/display/Home.cpp \
  src/display/TestScreens.cpp src/display/FontPack.cpp src/display/Shot.cpp src/display/Ili9488.cpp -lgcc \
  -o $OUT/bench.elf
D:/pio-build/rv32cycles-target/release/rv32cycles.exe $OUT/bench.elf sdcard/FONTS.BIN
