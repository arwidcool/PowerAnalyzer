#!/usr/bin/env bash
# Tests the update loader of the current main_v3f build on the chip model (tools/loader_sim), no board: every case,
# then the real PC tool against the model. Before them the PC tool against boards with an older or a newer map. About 4 minutes. Run after any change to src/loader or include/boot_map.h.
set -eu
cd "$(dirname "$0")/.."
B="$(sed -n 's/^build_dir *= *//p' platformio.ini | tr -d '\r')/main_v3f"
export CARGO_TARGET_DIR=D:/pio-build/loader_sim
cargo build --release -q -j 4 --manifest-path tools/loader_sim/Cargo.toml
S=$CARGO_TARGET_DIR/release/loader_sim.exe
python -u tools/usb_update_test.py "$B/firmware.pau"
"$S" test "$B/loader.elf" "$B/firmware.pau" "$B/firmware.elf"
python -u tools/usb_update.py write "$B/firmware.pau" --model "$S" "$B/loader.elf" "$B/firmware.pau"
