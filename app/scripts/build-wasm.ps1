# Build the pa-wasm engine into ui/src/engine/wasm/pkg. Same steps as BetterSPICE scripts/build-wasm.ps1:
# cargo (wasm32, release) -> wasm-bindgen --target web -> wasm-opt -O3 (npm binaryen). Target dir on D: (.cargo/config.toml).
param([switch]$Debug)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
Set-Location $root

$want = [regex]::Match((Get-Content crates/pa-wasm/Cargo.toml -Raw), 'wasm-bindgen = "=([0-9.]+)"').Groups[1].Value
$have = (& wasm-bindgen --version) -replace 'wasm-bindgen ', ''
if ($have -ne $want) { cargo install wasm-bindgen-cli --version $want --locked }

$prof = if ($Debug) { 'debug' } else { 'release' }
$args = @('build', '-p', 'pa-wasm', '--target', 'wasm32-unknown-unknown', '-j', '4')
if (-not $Debug) { $args += '--release' }
# No path of this PC in the public file
$env:CARGO_ENCODED_RUSTFLAGS = "--remap-path-prefix=$HOME\.cargo\registry\src=crates"+[char]0x1f+"--remap-path-prefix=$HOME=home"
& cargo @args
if ($LASTEXITCODE) { throw 'cargo build failed' }

$tdir = if ($env:CARGO_TARGET_DIR) { $env:CARGO_TARGET_DIR } else { 'D:/pio-build/PowerAnalyzer-app/target' }
$wasm = "$tdir/wasm32-unknown-unknown/$prof/pa_wasm.wasm"
$out = 'ui/src/engine/wasm/pkg'
& wasm-bindgen $wasm --out-dir $out --target web --typescript
if ($LASTEXITCODE) { throw 'wasm-bindgen failed' }

if (-not $Debug) {
  $opt = 'D:/pio-build/PowerAnalyzer-app/ui/node_modules/binaryen/bin/wasm-opt'   # npm runs in the D: mirror (scripts/ui.mjs)
  if (Test-Path $opt) {
    & node $opt -O3 --enable-bulk-memory --enable-nontrapping-float-to-int --enable-sign-ext --enable-mutable-globals `
      --enable-reference-types --enable-multivalue "$out/pa_wasm_bg.wasm" -o "$out/pa_wasm_bg.wasm"
    if ($LASTEXITCODE) { Write-Warning 'wasm-opt failed, kept the unoptimised file' }
  } else { Write-Warning 'binaryen not installed (npm install in ui), wasm-opt skipped' }
}
'{0} {1:N0} bytes' -f "$out/pa_wasm_bg.wasm", (Get-Item "$out/pa_wasm_bg.wasm").Length
