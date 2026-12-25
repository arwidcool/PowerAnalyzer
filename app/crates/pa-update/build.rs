// pa-patch runs on PCs, on PCs that may not have the VC++ redistributable yet: link the VC runtime statically,
// as BetterSPICE does. No-op on other targets and toolchains.
fn main() {
    static_vcruntime::metabuild();
}
