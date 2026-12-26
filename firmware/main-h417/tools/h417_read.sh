#!/usr/bin/env bash
# Reads the CH32H417, writes nothing: stops the core, prints where it is and the flash controller, copies the 960 KB flash to a file, lets it go on.
# For a unit that does not talk. The programmer is picked by its USB serial and the chip is checked, as in flash_run.sh. Usage: tools/h417_read.sh OUT.bin
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"; OUT="${1:?OUT.bin}"; [ -e "$OUT" ] && { echo "REFUSED: $OUT exists"; exit 1; }
. "$HERE/../../tools/wlink.sh"
# QUICK=1: no attach check first, for a chip that is open only right after its power-up (the loader gives the debug pins to USB)
if [ "${QUICK:-}" = 1 ]; then wlink_use_serial h417; else wlink_use h417; fi || { echo "REFUSED: no H417 link" >&2; exit 3; }
B="$WLINK_OCD"
"$B/bin/openocd.exe" -c "debug_level 1" -s "$B/bin" -s "$B/scripts" -f wch-dual-core.cfg -c "gdb_port disabled; tcl_port disabled; telnet_port disabled" -c init \
  -c halt -c "reg pc" -c "reg ra" -c "reg sp" -c "mdw 0x40022000 8" -c "mdw 0x40021000 12" -c "mdw 0x20100000 4" -c "dump_image $OUT 0x08000000 0xF0000" -c resume -c shutdown < /dev/null 2>&1
