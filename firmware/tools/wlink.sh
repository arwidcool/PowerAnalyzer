#!/usr/bin/env bash
# wlink.sh - pick a WCH-LinkE by board name, so both programmers can stay plugged in.
# Source it, then:  wlink_use h417 || exit 3     (or panel): sets WCH_LINK_INDEX for the OpenOCD in $WLINK_OCD.
# The WCH driver DLL numbers the links; that order is not the USB order and changes when a link is plugged in.
# wlink_list.ps1 reads each number's device path from the same DLL and turns it into the link's USB serial;
# wlink_serials.txt says which serial is on which board. WCH's OpenOCD ignores wlink_set_index past 0 (it opens
# link N, then talks to link 0: 12-21), so the scripts run the OpenOCD copy in D:/pio-build/openocd-wlink, whose
# WCHLinkDll.dll (wlink_shim/) sends every call to link $WCH_LINK_INDEX. wlink_pick returns that number only after
# one attach (OpenOCD init: no halt, no reset) shows the core is that board's (misa), before any write.
# Also a command:  bash wlink.sh list | bash wlink.sh pick <board>
WLINK_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
WLINK_OCD=D:/pio-build/openocd-wlink                                 # tools/wlink_shim/build.bat makes it
WLINK_PS=/c/Windows/SysWOW64/WindowsPowerShell/v1.0/powershell.exe   # 32-bit: WCHLinkDLL.DLL is 32-bit

wlink_list() { (cd "$WLINK_DIR" && "$WLINK_PS" -NoProfile -ExecutionPolicy Bypass -File wlink_list.ps1 < /dev/null) | tr -d '\r'; }

# wlink_pick <board>: prints the link index of that board, or says why not and returns 3.
wlink_pick() {
  local name="$1" want misa cfg idx out
  want=$(awk -v n="$name" '$1 == n { print $2 }' "$WLINK_DIR/wlink_serials.txt")
  misa=$(awk -v n="$name" '$1 == n { print $3 }' "$WLINK_DIR/wlink_serials.txt")
  cfg=$(awk -v n="$name" '$1 == n { print $4 }' "$WLINK_DIR/wlink_serials.txt")
  [ -n "$want" ] || { echo "wlink: no board '$name' in wlink_serials.txt" >&2; return 3; }
  [ -f "$WLINK_OCD/bin/WCHLinkDll.dll" ] || { echo "wlink: no $WLINK_OCD: run tools/wlink_shim/build.bat" >&2; return 3; }
  idx=$(wlink_list | awk -v s="$want" '$2 == s { print $1 }')
  [ -n "$idx" ] || { echo "wlink: $name's WCH-LinkE ($want) is not plugged in" >&2; return 3; }
  out=$(WCH_LINK_INDEX=$idx "$WLINK_OCD/bin/openocd.exe" -c "debug_level 2" -s "$WLINK_OCD/bin" -f "$cfg" \
        -c "gdb_port disabled; tcl_port disabled; telnet_port disabled" -c init -c shutdown < /dev/null 2>&1)
  echo "$out" | grep -q "misa=$misa" || {
    echo "wlink: link $want (index $idx) does not reach the $name chip (want misa=$misa):" >&2
    echo "$out" | grep -E "misa|harts|rror" >&2; return 3; }
  echo "$idx"
}

# wlink_use <board>: pick it and export WCH_LINK_INDEX, so every OpenOCD call from $WLINK_OCD reaches that board.
wlink_use() {
  local idx
  idx=$(wlink_pick "$1") || return 3
  export WCH_LINK_INDEX=$idx
  echo "wlink: $1 on link index $idx"
}

# wlink_use_serial <board>: the same by the serial alone, no attach check. Only for the lock-out rescues: a chip the
# debugger cannot reach fails the check, and the RST-pin erase must still go to that board's link.
wlink_use_serial() {
  local want idx
  want=$(awk -v n="$1" '$1 == n { print $2 }' "$WLINK_DIR/wlink_serials.txt")
  [ -n "$want" ] || { echo "wlink: no board '$1' in wlink_serials.txt" >&2; return 3; }
  idx=$(wlink_list | awk -v s="$want" '$2 == s { print $1 }')
  [ -n "$idx" ] || { echo "wlink: $1's WCH-LinkE ($want) is not plugged in" >&2; return 3; }
  export WCH_LINK_INDEX=$idx
  echo "wlink: $1 on link index $idx (serial only)"
}

if [ "${BASH_SOURCE[0]}" = "$0" ]; then
  case "${1:-}" in
    list) wlink_list ;;
    pick) wlink_pick "${2:-}" ;;
    *) echo "usage: bash wlink.sh list | pick <board>"; exit 2 ;;
  esac
fi
