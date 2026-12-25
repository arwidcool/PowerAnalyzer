#!/usr/bin/env bash
# wait_boot.sh LOG SECONDS - after a reset: wait until LOG has the boot verdict, SECONDS at most. 0 = found, 1 = not.
# Call it when the reset command has returned, so a slow OpenOCD does not eat the time (12-24: the reset took 14 s of
# a 15 s window on a busy PC, the panel ran and the flash script said "board silent"). Test: test/wait_boot_test.sh
LOG=$1
END=$((SECONDS + $2))
while :; do
    if grep -aq "BOOT  [A-Z]" "$LOG" 2>/dev/null; then
        sleep 1   # the lines after the verdict
        exit 0
    fi
    [ "$SECONDS" -ge "$END" ] && exit 1
    sleep 0.2
done
