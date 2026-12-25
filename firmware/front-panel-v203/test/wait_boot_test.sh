#!/usr/bin/env bash
# wait_boot_test.sh - tools/wait_boot.sh on made-up logs. No board, no programmer.
cd "$(dirname "$0")/.." || exit 1
T=$(mktemp -d); fail=0
check() { if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: $2, want $3"; fail=1; fi; }
printf 'x\n BOOT  PASS   13.7 ms\n' > "$T/there";          bash tools/wait_boot.sh "$T/there" 2;  check "verdict already there" $? 0
: > "$T/late"; (sleep 2; printf ' BOOT  DEGRADED\n' >> "$T/late") & bash tools/wait_boot.sh "$T/late" 5; check "verdict after 2 s" $? 0
: > "$T/empty";                                            bash tools/wait_boot.sh "$T/empty" 2;  check "silent board" $? 1
printf 'BOOTLOADER\n retain\n' > "$T/other";               bash tools/wait_boot.sh "$T/other" 1;  check "other text is no verdict" $? 1
bash tools/wait_boot.sh "$T/none" 1;                       check "no log file" $? 1
rm "$T/there" "$T/late" "$T/empty" "$T/other"; rmdir "$T"
[ $fail = 0 ] && echo "wait_boot_test: ok" || echo "wait_boot_test: FAILED"
exit $fail
