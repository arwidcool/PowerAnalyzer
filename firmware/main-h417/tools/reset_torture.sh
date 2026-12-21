#!/usr/bin/env bash
# Reset torture: N reset-pin pulses PERIOD s apart on the flashed soak image; every boot must reach full load.
# Usage: tools/reset_torture.sh N [PERIOD=6]
cd "$(dirname "$0")/.."; N="$1"; PER="${2:-6}"; L=$TEMP/torture.txt; rm -f $L
python tools/serlive.py COM17 $((N * PER + 10)) $L > /dev/null 2>&1 & SP=$!; sleep 1
( . ../tools/wlink.sh && wlink_use h417 > /dev/null && cd tools && /c/Windows/SysWOW64/WindowsPowerShell/v1.0/powershell.exe -NoProfile -ExecutionPolicy Bypass -File wch_rst.ps1 -Index "$WCH_LINK_INDEX" -Count $N -PeriodS $PER < /dev/null > /dev/null )
sleep $((PER + 2)); kill $SP 2>/dev/null
B=$(grep -c "dual-core soak (reset" $L); OK=$(grep -c "V5F load on" $L)
echo "resets $N  boots $B  reached full load $OK  $([ "$OK" -ge "$N" ] && echo PASS || echo FAIL)"
