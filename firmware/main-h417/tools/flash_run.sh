#!/usr/bin/env bash
# Flash a V5F + V3F image pair with the USB update loader in front (tools/image_pack.py), open serial, reset, print what the board says in the first SECONDS.
# Usage: tools/flash_run.sh build|debug|build100|prev|known-good [SECONDS=8] [COMPORT=COM17]   (flashes the current build; explicit ELF paths must be in build_dir)
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"
# Image check (owner rule 2026-12-14: a stale .pio/build image was flashed once). Only the current build:
# the ELFs must be the ones in platformio.ini build_dir, and newer than every source and config file.
BD="$(sed -n 's/^build_dir *= *//p' "$HERE/../platformio.ini" | tr -d '\r')"
# "build" first runs pio (builds both cores, fw_rules gate), so the images are always the current source.
if [ "${1:-}" = "" ] || [ "${1:-}" = "build" ]; then
  # tools/build.sh leaves a stamp from the start of the last good build of both images: no source newer than it = nothing to build.
  if [ -f "$BD/built.stamp" ] && [ -z "$(find "$HERE/../src" "$HERE/../include" "$HERE/../lib" "$HERE/../ldscripts" "$HERE/../platformio.ini" "$HERE"/*.py -newer "$BD/built.stamp" -type f 2>/dev/null | sed -n 1p)" ]; then echo "built already: $(date -r "$BD/built.stamp" '+%F %T')"
  else bash "$HERE/build.sh" > /dev/null || { echo "REFUSED: build failed" >&2; exit 3; }; fi
  set -- "$BD/main_v5f/firmware.elf" "$BD/main_v3f/firmware.elf" "${2:-8}" "${3:-COM17}"; BUILT=1; fi
# "debug": the default clock with the test screens ('lcd screen bars', 'anim'): main_v3f_debug + main_v5f
if [ "${1:-}" = "debug" ]; then
  (cd "$HERE/.." && pio run -e main_v3f_debug 2>&1 | tail -4) | grep -q "main_v3f_debug *SUCCESS" || { echo "REFUSED: build failed" >&2; exit 3; }
  set -- "$BD/main_v5f/firmware.elf" "$BD/main_v3f_debug/firmware.elf" "${2:-8}" "${3:-COM17}"; BUILT=1; fi
# "build100": the 400/100 MHz fallback clock (main_v3f_100 + main_v5f_100)
if [ "${1:-}" = "build100" ]; then
  (cd "$HERE/.." && pio run -e main_v3f_100 2>&1 | tail -4) | grep -q "main_v3f_100 *SUCCESS" || { echo "REFUSED: build failed" >&2; exit 3; }
  set -- "$BD/main_v5f_100/firmware.elf" "$BD/main_v3f_100/firmware.elf" "${2:-8}" "${3:-COM17}"; BUILT=1; fi
# "prev" / "known-good": flash a saved image pair from D:/pio-build/known-good (rollback), no path or age check.
KG=D:/pio-build/known-good; SAVED=0
if [ "${1:-}" = "prev" ]; then set -- "$KG/prev/main_v5f.elf" "$KG/prev/main_v3f.elf" "${2:-8}" "${3:-COM17}"; SAVED=1; fi
if [ "${1:-}" = "known-good" ]; then set -- "$KG/main_v5f.elf" "$KG/main_v3f.elf" "${2:-8}" "${3:-COM17}"; SAVED=1; fi
V5F="$1"; V3F="$2"; SEC="${3:-8}"; PORT="${4:-COM17}"
for E in "$V5F" "$V3F"; do
  [ "$SAVED" = 1 ] && { [ -f "$E" ] || { echo "REFUSED: $E missing" >&2; exit 3; }; continue; }
  case "$(cd "$(dirname "$E")" 2>/dev/null && pwd -W 2>/dev/null || echo X)/" in
    "$(cd "$BD" && pwd -W)"/main_v5f/|"$(cd "$BD" && pwd -W)"/main_v3f/) ;;
    "$(cd "$BD" && pwd -W)"/main_v3f_debug/|"$(cd "$BD" && pwd -W)"/main_v5f_100/|"$(cd "$BD" && pwd -W)"/main_v3f_100/) ;;
    *) echo "REFUSED: $E is not in the build folder $BD (platformio.ini build_dir). Flash with: tools/flash_run.sh build" >&2; exit 3;;
  esac
  [ "$E" = "$V5F" ] && continue   # V5F relinks only when its own sources change
  [ "${BUILT:-0}" = 1 ] && continue   # pio just built it: current, even when a V5F-only change left the V3F ELF as it was
  NEWER="$(find "$HERE/../src" "$HERE/../include" "$HERE/../platformio.ini" -newer "$E" -type f 2>/dev/null | head -3)"
  if [ -n "$NEWER" ]; then echo "REFUSED: $E is older than: $NEWER. Build first: pio run -e main_v3f" >&2; exit 3; fi
done
echo "image: $V5F ($(date -r "$V5F" '+%F %T')), $V3F ($(date -r "$V3F" '+%F %T'))"
PACK="$(python "$HERE/image_pack.py" "$V3F" "$V5F" "$BD/flash")" || { echo "REFUSED: image_pack failed" >&2; exit 3; }
W5="$(echo "$PACK" | tr -d '\r' | sed -n 1p)"; W3="$(echo "$PACK" | tr -d '\r' | sed -n 2p)"
[ -f "$W5" ] && [ -f "$W3" ] || { echo "REFUSED: image_pack made no files" >&2; exit 3; }
echo "writes: $W5, $W3"
[ "${FLASH_CHECK_ONLY:-}" = 1 ] && exit 0
# The H417's own WCH-LinkE by its USB serial, so the panel's can stay plugged in (../../tools/wlink.sh).
. "$HERE/../../tools/wlink.sh"; wlink_use h417 || { echo "REFUSED: no H417 link" >&2; exit 3; }
B="$WLINK_OCD"
OCD() { "$B/bin/openocd.exe" -c "debug_level 1" -s "$B/bin" -s "$B/scripts" -f wch-dual-core.cfg \
        -c "gdb_port disabled; tcl_port disabled; telnet_port disabled" -c init "$@" -c shutdown < /dev/null 2>&1; }
OCD -c halt -c "program $W5 verify" -c "program $W3 verify" | grep -E "Verified|Error"
LOG="${TEMP:-/tmp}/flash_run.txt"; rm -f "$LOG"
python "$HERE/serlive.py" "$PORT" "$SEC" "$LOG" > /dev/null 2>&1 & SP=$!; sleep 1
OCD -c "reset run" | grep -E "Error"; wait $SP
cat "$LOG"
