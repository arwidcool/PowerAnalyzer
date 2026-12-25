fn main() {
    // The Common-Controls v6 manifest is embedded by us for EVERY artifact, not by tauri-build for the app binary
    // only: test binaries without it die at load with STATUS_ENTRYPOINT_NOT_FOUND (0xc0000139, TaskDialogIndirect),
    // so `cargo test -p poweranalyzer` never ran on Windows.
    #[cfg(windows)]
    {
        let manifest = std::path::Path::new(env!("CARGO_MANIFEST_DIR")).join("windows-app-manifest.xml");
        println!("cargo:rerun-if-changed={}", manifest.display());
        if std::env::var("CARGO_CFG_TARGET_ENV").as_deref() == Ok("msvc") {
            println!("cargo:rustc-link-arg=/MANIFEST:EMBED");
            println!("cargo:rustc-link-arg=/MANIFESTINPUT:{}", manifest.display());
        }
    }
    // The UI is embedded by generate_context! at compile time; cargo cannot see those files, so a new UI build left
    // the old one in the exe (12-21). Watch the folder tauri.conf.json `frontendDist` names, and the config.
    println!("cargo:rerun-if-changed=D:/pio-build/PowerAnalyzer-app/ui/dist");
    println!("cargo:rerun-if-changed=tauri.conf.json");
    // scripts/package.mjs: the version (update test N+1) and the UI folder of its own mirror
    println!("cargo:rerun-if-env-changed=PA_BUILD_VERSION");
    println!("cargo:rerun-if-env-changed=TAURI_CONFIG");
    if let Ok(d) = std::env::var("PA_UI_DIST") {
        println!("cargo:rerun-if-changed={d}");
    }
    println!("cargo:rerun-if-env-changed=PA_UI_DIST");
    let windows = tauri_build::WindowsAttributes::new_without_app_manifest();
    tauri_build::try_build(tauri_build::Attributes::new().windows_attributes(windows)).expect("tauri-build failed");
}
