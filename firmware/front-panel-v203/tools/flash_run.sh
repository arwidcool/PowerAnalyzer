#!/usr/bin/env bash
# flash_run.sh - build check, flash and first serial lines of the FRONT PANEL (CH32V203C8T6). Owner's OK first.
#
#   bash tools/flash_run.sh build [PORT] [SECONDS]
#
# Same steps as main-h417's flash_run.sh, one core: the image must be the current build (newer than src, include
# and platformio.ini), OpenOCD programs and verifies it over the WCH-LinkE on [H3], serlive.py starts reading the
# debug UART (UART4 on H3 pins 5/7, 115200) BEFORE the reset, so the boot table is caught from its first line.
set -u
cd "$(dirname "$0")/.."

MODE=${1:-}
PORT=${2:-${SMU_PANEL_PORT:-}}
SEC=${3:-15}
ELF=D:/pio-build/PowerAnalyzer-front-panel-v203/panel_v203/firmware.elf
LOG=D:/pio-build/PowerAnalyzer-front-panel-v203/flash-$(date +%Y%m%d-%H%M%S).log

if [ "$MODE" != "build" ]; then
    echo "usage: bash tools/flash_run.sh build [PORT] [SECONDS]"; exit 2
fi
if [ -z "$PORT" ]; then
    echo "no debug port: give PORT or set SMU_PANEL_PORT (the USB-serial on H3 pins 5/7)"; exit 2
fi
if [ ! -f "$ELF" ]; then
    echo "no build: pio run -e panel_v203"; exit 1
fi
NEWER=$(find src include platformio.ini -newer "$ELF" -type f -not -path "src/loader/*" 2>/dev/null | head -1)
if [ -n "$NEWER" ]; then
    echo "build is older than $NEWER: pio run -e panel_v203 first"; exit 1
fi
# The set the board gets: update loader + record + firmware (tools/loader_pack.py, every build). Never the ELF alone.
HEX=$(dirname "$ELF")/panel_full.hex
NEWER=$(find src include platformio.ini "$ELF" -newer "$HEX" -type f 2>/dev/null | head -1)
if [ ! -f "$HEX" ] || [ -n "$NEWER" ]; then
    echo "panel_full.hex is missing or older than ${NEWER:-the build}: pio run -e panel_v203 first"; exit 1
fi

python ../tools/version_gate.py panel "$ELF" || exit 1   # every new one has a higher number
# The panel's own WCH-LinkE by its USB serial, so the H417's can stay plugged in (../../tools/wlink.sh).
. ../tools/wlink.sh; wlink_use panel || { echo "FLASH REFUSED: no panel link"; exit 3; }
OCD="$WLINK_OCD"
"$OCD/bin/openocd" -c "debug_level 1" -s "$OCD/bin" -s "$OCD/scripts" -f wch-riscv.cfg \
    -c "gdb_port disabled; tcl_port disabled; telnet_port disabled" -c init -c "reset halt" \
    -c "program $HEX verify" -c shutdown < /dev/null || { echo "FLASH FAILED"; exit 1; }

# The panel lets PWR_HOLD go while it is halted: the main board loses power and starts again with every flash.
SMU_BAUD=115200 python -u tools/serlive.py "$PORT" $((SEC + 120)) "$LOG" &
LIVE=$!
sleep 1   # serlive opens the port before the reset
"$OCD/bin/openocd" -c "debug_level 1" -s "$OCD/bin" -s "$OCD/scripts" -f wch-riscv.cfg \
    -c "gdb_port disabled; tcl_port disabled; telnet_port disabled" -c init -c "reset run" -c shutdown < /dev/null \
    || echo "RESET FAILED"
bash tools/wait_boot.sh "$LOG" "$SEC"   # SEC counts from here, after the reset
BOOTED=$?
kill "$LIVE" 2>/dev/null; wait "$LIVE" 2>/dev/null
cat "$LOG"
[ "$BOOTED" = 0 ] && echo "image started" || echo "NO BOOT LINE: board silent"
