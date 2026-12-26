//! Updates for PowerAnalyzer, the BetterSPICE way (copy of BetterSPICE `crates/bs-update`, 12-21).
//!
//! A patch is a zip of only the files that changed, with a signed `patch.json`. The desktop install holds the web app
//! for the unit's SD card in its `webapp/` folder, so one patch updates both. `pa-patch` is the same zip appended to a
//! small program: run it and it patches the installed copy.
//! - `patch`: make, read, apply with rollback, recover at the next start
//! - `sign`: Ed25519
//! - `net` (feature): the update check (`latest.json`, signed) and the download
//! - `schedule` (feature): at most one check a day, `update-check.json`
//! - `unit` (feature): the web app upload to a unit (docs/DEVICE-WEB.md, "Updating the web app on the card")
//! - `webapp`: the web app's version file `PA.VER`
//! - `card` (feature): one file off the unit's card, one clip onto it
//! - `fwfile`: the firmware file `.pafw`; `fwusb`: it into the unit's loader over USB
#[cfg(feature = "net")]
pub mod card;
pub mod fwfile;
pub mod fwusb;
pub mod patch;
pub mod sign;
pub mod version;
pub mod webapp;
#[cfg(feature = "net")]
pub mod net;
#[cfg(feature = "net")]
pub mod schedule;
#[cfg(feature = "net")]
pub mod unit;

/// `app` in a patch and in `latest.json`.
pub const APP: &str = "poweranalyzer";

/// Wait (at most 20 s) until process `pid` has gone: an update's restart waits for the old window's process.
#[cfg(windows)]
#[allow(unsafe_code)]
pub fn wait_for_exit(pid: u32) {
    #[link(name = "kernel32")]
    extern "system" {
        fn OpenProcess(access: u32, inherit: i32, pid: u32) -> isize;
        fn WaitForSingleObject(h: isize, ms: u32) -> u32;
        fn CloseHandle(h: isize) -> i32;
    }
    const SYNCHRONIZE: u32 = 0x0010_0000;
    // SAFETY: plain Win32 calls with a handle checked for null and closed here
    unsafe {
        let h = OpenProcess(SYNCHRONIZE, 0, pid);
        if h != 0 {
            WaitForSingleObject(h, 20_000);
            CloseHandle(h);
        }
    }
}

#[cfg(not(windows))]
pub fn wait_for_exit(pid: u32) {
    for _ in 0..200 {
        if !std::path::Path::new(&format!("/proc/{pid}")).exists() {
            return;
        }
        std::thread::sleep(std::time::Duration::from_millis(100));
    }
}
