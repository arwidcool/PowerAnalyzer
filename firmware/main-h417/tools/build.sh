#!/usr/bin/env bash
# Build both images (fw_rules and size gates included) and leave a stamp for flash_run.sh. Output: the build log, last line the time.
H="$(cd "$(dirname "$0")/.." && pwd)"; BD="$(sed -n 's/^build_dir *= *//p' "$H/platformio.ini" | tr -d '\r')"; s=$(date +%s)
PIO=/c/Users/$USERNAME/.platformio/penv/Scripts/pio.exe; [ -x "$PIO" ] || PIO=pio
mkdir -p "$BD"; rm -f "$BD/built.stamp"; touch "$BD/built.next"
(cd "$H" && "$PIO" run -e main_v5f -e main_v3f 2>&1); r=$?
[ $r = 0 ] && { python -u "$(cygpath -m "$H")/tools/v3f_ram.py" || r=1; }   # an update stands still if the display core reads flash
[ $r = 0 ] && { python -u "$(cygpath -m "$H")/tools/isr_flash.py" "$BD/main_v5f/firmware.elf" || r=1; }   # an interrupt that reads flash stops the core while a page is filled
[ $r = 0 ] && { python -u "$(cygpath -m "$H")/tools/irq_flash.py" "$BD/main_v5f/firmware.elf" || r=1; }   # nor runs code there, nor with interrupts off
[ $r = 0 ] && { python -u "$(cygpath -m "$H")/tools/null_calls.py" "$BD/main_v5f/firmware.elf" "$BD/main_v3f/firmware.elf" || r=1; }   # a function the linker dropped: 0.1.72 stopped at its start
[ $r = 0 ] && { python -u "$(cygpath -m "$H")/tools/fmt_pack.py" check "$BD/main_v5f/firmware.elf" || r=1; }   # printf texts are folded: the image must unfold them with the same pairs
[ $r = 0 ] && { python -u "$(cygpath -m "$H")/tools/outline.py" check "$BD/main_v5f/firmware.elf" || r=1; }   # repeated runs of cold code stand once: how each is entered and left
[ $r = 0 ] && mv "$BD/built.next" "$BD/built.stamp"
echo "build exit $r in $(( $(date +%s)-s )) s"; exit $r
