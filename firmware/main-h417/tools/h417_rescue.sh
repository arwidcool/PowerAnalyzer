#!/usr/bin/env bash
# Recover a CH32H417 that the debugger cannot reach ("WCH-Link failed to connect with riscvchip").
# 1. Clear all code flash through the RST pin (wch_erase_rst.ps1, same as WCH-LinkUtility Alt+N).
# 2. Check the debugger attaches and flash reads erased (e339e339).
# 3. Flash the known-good main images (or the two ELFs given), verify, open serial, reset, print the boot.
# Usage: tools/h417_rescue.sh [V5F.elf V3F.elf] [COMPORT]
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"
V5F="${1:-D:/pio-build/known-good/main_v5f.elf}"; V3F="${2:-D:/pio-build/known-good/main_v3f.elf}"; PORT="${3:-COM17}"
# The H417's own WCH-LinkE by its serial (no attach check: a locked-out chip fails it), ../../tools/wlink.sh
. "$HERE/../../tools/wlink.sh"; wlink_use_serial h417 || { echo "NO H417 LINK"; exit 1; }
B="$WLINK_OCD"
OCD() { "$B/bin/openocd.exe" -c "debug_level 1" -s "$B/bin" -s "$B/scripts" -f wch-dual-core.cfg \
        -c "gdb_port disabled; tcl_port disabled; telnet_port disabled" -c init "$@" -c shutdown < /dev/null 2>&1; }
PACK="$(python "$HERE/image_pack.py" "$V3F" "$V5F" D:/pio-build/PowerAnalyzer-main-h417/flash)" || { echo "IMAGE PACK FAILED"; exit 1; }
W5="$(echo "$PACK" | tr -d '\r' | sed -n 1p)"; W3="$(echo "$PACK" | tr -d '\r' | sed -n 2p)"
echo "== 1 erase by RST pin"
( cd "$HERE" && /c/Windows/SysWOW64/WindowsPowerShell/v1.0/powershell.exe -NoProfile -ExecutionPolicy Bypass -File wch_erase_rst.ps1 -Index "$WCH_LINK_INDEX" < /dev/null ) || { echo "ERASE FAILED"; exit 1; }
echo "== 2 attach"
OUT=$(OCD -c halt -c "mdw 0x00000000 1" -c "mdw 0x00020000 1"); echo "$OUT" | grep -E "0x000|rror"
echo "$OUT" | grep -q "e339e339" || { echo "NOT ERASED OR NO ATTACH"; exit 1; }
echo "== 3 flash $W5 + $W3"
OCD -c halt -c "program $W5 verify" -c "program $W3 verify" | grep -E "Verified|rror"
LOG="${TEMP:-/tmp}/h417_rescue_boot.txt"; rm -f "$LOG"
python "$HERE/serlive.py" "$PORT" 10 "$LOG" > /dev/null 2>&1 & SP=$!; sleep 1
OCD -c "reset run" | grep -i rror; wait $SP
echo "== boot ($PORT)"; head -20 "$LOG"
grep -q "BOOT  PASS" "$LOG" && echo "RESCUE OK" || { echo "NO BOOT PASS LINE"; exit 1; }
