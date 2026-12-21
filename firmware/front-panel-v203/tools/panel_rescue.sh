#!/usr/bin/env bash
# panel_rescue.sh - recover a front panel (CH32V203) the debugger cannot reach
# ("Timed out ... waiting for busy to go low", "Failed to read s0", "error writing to flash").
#   bash tools/panel_rescue.sh [PORT]
# 1. Clear all code flash through the RST pin (main-h417/tools/wch_erase_rst.ps1, chip 0x05 = CH32V20X in
#    ch32-rs/wlink; same as WCH-LinkUtility "Clear All Code Flash-By Pin NRST").
# 2. Check the debugger attaches and flash reads erased (e339e339).
# 3. Flash the current build (loader + record + firmware) with tools/flash_run.sh and read the boot.
# Proven 12-20 twice: a loader stuck in a fast page program locked the debugger out; this brought it back.
set -u
cd "$(dirname "$0")/.."
PORT=${1:-${SMU_PANEL_PORT:-COM7}}
# The panel's own WCH-LinkE by its serial (no attach check: a locked-out chip fails it), ../tools/wlink.sh
. ../tools/wlink.sh; wlink_use_serial panel || { echo "NO PANEL LINK"; exit 1; }
B="$WLINK_OCD"
echo "== 1 erase by RST pin"
( cd ../main-h417/tools && /c/Windows/SysWOW64/WindowsPowerShell/v1.0/powershell.exe -NoProfile -ExecutionPolicy Bypass \
    -File wch_erase_rst.ps1 -Index "$WCH_LINK_INDEX" -Chip 5 < /dev/null ) || { echo "ERASE FAILED"; exit 1; }
echo "== 2 attach"
OUT=$("$B/bin/openocd" -c "debug_level 1" -s "$B/bin" -s "$B/scripts" -f wch-riscv.cfg \
    -c "gdb_port disabled; tcl_port disabled; telnet_port disabled" -c init -c halt -c "mdw 0x00000000 1" -c shutdown < /dev/null 2>&1)
echo "$OUT" | grep -E "0x000|rror"
echo "$OUT" | grep -q "e339e339" || { echo "NOT ERASED OR NO ATTACH"; exit 1; }
echo "== 3 flash"
bash tools/flash_run.sh build "$PORT" 8
