#!/usr/bin/env bash
# Tests the update loader of the current main_v3f build on the chip model (tools/loader_sim), no board: every case, the staged update
# with power cuts (swap.rs), then the real PC tool against the model. Before them the PC tool against boards with an older or a newer map.
# Then the firmware's side: test/fwupdate_test.cpp on a real update file, and both together: staged by the firmware's code, put in by
# the real loader. About 20 minutes on a busy PC. Run after any change to src/loader, net/FwUpdate or include/boot_map.h, fw_state.h, fw_file.h.
# The panel's build folder as the first argument, fwupdate_test.exe (test/part_c.bat) as the second.
set -eu
cd "$(dirname "$0")/.."
B="$(sed -n 's/^build_dir *= *//p' platformio.ini | tr -d '\r')/main_v3f"
P="${1:-D:/pio-build/PowerAnalyzer-front-panel-v203/panel_v203}"; T="${2:-}"
export CARGO_TARGET_DIR="${CARGO_TARGET_DIR:-D:/pio-build/loader_sim}"
cargo build --release -q -j 4 --manifest-path tools/loader_sim/Cargo.toml
S=$CARGO_TARGET_DIR/release/loader_sim.exe
python -u tools/usb_update_test.py "$B/firmware.pau"
"$S" test "$B/loader.elf" "$B/firmware.pau" "$B/firmware.elf"
python -u tools/usb_update.py write "$B/firmware.pau" --model "$S" "$B/loader.elf" "$B/firmware.pau"
python -u tools/fw_file.py make "$B" "$P" "$B/FW.PAF"
[ -n "$T" ] || { echo "firmware's side not run: no fwupdate_test.exe given"; exit 0; }
"$T" "$B/FW.PAF" "$B/firmware.pau"
"$T" "$B/FW.PAF" "$B/firmware.pau" "$B/t-old.bin"
"$T" stage "$B/FW.PAF" "$B/t-old.bin" "$B/t-staged.bin"
"$S" boot "$B/loader.elf" "$B/t-staged.bin" "$B/t-in.bin" 5 77 140
"$T" after "$B/t-in.bin" 0x20
