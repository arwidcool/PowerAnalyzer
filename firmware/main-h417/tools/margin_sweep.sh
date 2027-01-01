#!/usr/bin/env bash
# Margin sweep: soak at SYSCLK 25 MHz x MUL (V5F) and half (V3F + bus), RUN_S each, stop at first failure.
# Usage: tools/margin_sweep.sh RUN_S MULNAME... (e.g. 45 RCC_PLLMUL17 RCC_PLLMUL18)
cd "$(dirname "$0")/.."; RUN="$1"; shift; P=D:/pio-build/PowerAnalyzer-main-h417
for M in "$@"; do
  PLATFORMIO_BUILD_FLAGS="-DSOAK_PLLMUL=$M -DSOAK_RUN_S=$RUN" timeout 200 pio run -e test_soak_noguard < /dev/null > /dev/null 2>&1 || { echo "$M BUILD FAILED"; exit 1; }
  L=$TEMP/margin_$M.txt; rm -f $L
  bash tools/flash_run.sh $P/test_soak_v5f/firmware.elf $P/test_soak_noguard/firmware.elf 1 > "$L" 2>&1; R=$?   # thrown away, the sweep judged what was on the board before
  if [ $R != 0 ] || grep -q "Error" "$L"; then echo "$M NOT FLASHED: $(grep -E "REFUSED|Error" "$L" | sed -n 1p)"; exit 1; fi
  rm -f "$L"
  python tools/serlive.py COM17 $((RUN + 30)) $L > /dev/null 2>&1 & SP=$!; sleep 1
  ( . ../tools/wlink.sh && wlink_use h417 > /dev/null && cd tools && /c/Windows/SysWOW64/WindowsPowerShell/v1.0/powershell.exe -NoProfile -ExecutionPolicy Bypass -File wch_rst.ps1 -Index "$WCH_LINK_INDEX" < /dev/null > /dev/null )
  sleep 12
  if ! grep -q "V5F load on" $L; then kill $SP 2>/dev/null; echo "$M NO START: $(grep -E 'V5F [0-9]+ MHz|stage' $L | tail -1)"; exit 1; fi
  echo "$M started: $(grep -E 'V5F [0-9]+ MHz' $L)"
  wait $SP
  echo "$M $(grep -E 'RESULT' $L)  $(grep -E '^V5F  passes|^V3F  passes' $L | tr '\n' ' ')"
  grep -q "RESULT: PASS" $L || exit 1
done
