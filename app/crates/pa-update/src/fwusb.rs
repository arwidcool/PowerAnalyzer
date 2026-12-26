//! A firmware file into the unit's update loader over USB 2.0 (firmware/main-h417/src/loader, include/boot_map.h): vendor
//! requests on endpoint 0, one 256 B page each. The same steps as tools/usb_update.py. The image record is erased first and
//! written last, so a cut update never starts: run it again. The front panel cannot be reached this way.
use crate::fwfile::{Firmware, Kind};

/// Control transfers to the loader. pa-usb has the Windows one.
pub trait Ep0 {
    fn send(&mut self, request: u8, value: u16, data: &[u8]) -> Result<(), String>;
    fn read(&mut self, request: u8, bytes: u16) -> Result<Vec<u8>, String>;
}

const INFO: u8 = 1;
const ERASE: u8 = 2;
const WRITE: u8 = 3;
const START: u8 = 4;
const TRY: u8 = 5;
const SHOW: u8 = 6;
const PAGE: usize = 256;
const MAGIC: u32 = 0x3149_4150;
const V5F: u32 = 0x2_0000;
const LOADER2: u32 = 0xE_E000;
const LOADER2_OK: u32 = 0xE_FF00;

#[derive(Clone, Debug, PartialEq)]
pub struct Info {
    pub proto: u32,
    pub good: bool,
    pub erase: u32,
    pub first: u32,
    pub end: u32,
    pub version: String,
    pub loader: u32,
    pub second: bool,
}

pub fn info(d: &mut dyn Ep0) -> Result<Info, String> {
    let b = d.read(INFO, 64)?;
    let w = |i: usize| b.get(4 * i..4 * i + 4).map_or(0, |w| w.iter().rev().fold(0u32, |a, &x| a << 8 | u32::from(x)));
    if b.len() != 64 || w(0) != MAGIC {
        return Err("Not the unit's loader.".into());
    }
    let new = w(1) >= 2;
    let version = b[32..if new { 56 } else { 64 }].iter().take_while(|&&c| c != 0).map(|&c| char::from(c)).collect();
    Ok(Info { proto: w(1), good: w(2) == 1, erase: w(3), first: w(4), end: w(5), version, loader: if new { w(14) } else { 1 }, second: new && w(15) == 1 })
}

fn erase(d: &mut dyn Ep0, addr: u32) -> Result<(), String> {
    d.send(ERASE, (addr / PAGE as u32) as u16, &[])
}
fn write(d: &mut dyn Ep0, addr: u32, page: &[u8]) -> Result<(), String> {
    let mut p = [0xFFu8; PAGE];
    p[..page.len()].copy_from_slice(page);
    d.send(WRITE, (addr / PAGE as u32) as u16, &p)
}

/// Both images. Returns the version the loader reads back before it starts it.
pub fn update(d: &mut dyn Ep0, f: &Firmware, mut progress: impl FnMut(u32)) -> Result<String, String> {
    let (v3, v5) = f.part(Kind::Display).zip(f.part(Kind::Main)).ok_or("No main board firmware in the file.")?;
    let i = info(d)?;
    let top = V5F + v5.len() as u32;
    if i.first != 0x2000 || top.max(0x2000 + v3.len() as u32) > i.end || i.erase == 0 {
        return Err("The firmware is larger than this loader takes. Nothing was changed.".into());
    }
    let mut pages: Vec<(u32, &[u8])> = v3.chunks(PAGE).zip((i.first..).step_by(PAGE)).map(|(p, a)| (a, p)).collect();
    pages.extend(v5.chunks(PAGE).zip((V5F..).step_by(PAGE)).map(|(p, a)| (a, p)));
    let mut sectors: Vec<u32> = pages.iter().map(|&(a, _)| a - a % i.erase).collect();
    sectors.sort_unstable();
    sectors.dedup();
    for &s in &sectors {
        erase(d, s)?; // the record's sector is the lowest: first
    }
    let record = pages.remove(0);
    pages.push(record);
    let mut shown = 0;
    for (n, &(a, p)) in pages.iter().enumerate() {
        write(d, a, p)?;
        let pct = (n * 100 / pages.len()) as u32;
        if pct != shown {
            shown = pct;
            progress(pct);
            if i.proto >= 2 {
                d.send(SHOW, pct as u16, &[])?;
            }
        }
    }
    let now = info(d)?;
    if !now.good || !f.version.starts_with(&now.version) || now.version.is_empty() {
        return Err("The unit does not take the new firmware. Try again.".into());
    }
    let _ = d.send(START, 0, &[]); // the reset may cut the answer
    progress(100);
    Ok(now.version)
}

/// The second loader. `again` waits for the loader after the reset and opens it: it must be the new one, then it is confirmed.
pub fn update_loader<D: Ep0>(mut d: D, f: &Firmware, again: impl FnOnce() -> Result<D, String>) -> Result<u32, String> {
    let l = f.part(Kind::Loader).filter(|l| l.len() > PAGE && l.len() <= 0x1F00).ok_or("No loader in the file.")?;
    let i = info(&mut d)?;
    if i.proto < 2 || i.erase != 0x2000 {
        return Err("This loader can only be changed with the programmer.".into());
    }
    let want = l[20..24].iter().rev().fold(0u32, |a, &x| a << 8 | u32::from(x));
    if want <= i.loader {
        return Err("Already installed.".into());
    }
    erase(&mut d, LOADER2)?;
    for (n, p) in l.chunks(PAGE).enumerate().collect::<Vec<_>>().into_iter().rev() {
        write(&mut d, LOADER2 + (n * PAGE) as u32, p)?; // the head last
    }
    let _ = d.send(TRY, 0, &[]);
    drop(d);
    let mut d = again()?;
    let now = info(&mut d)?;
    if !now.second {
        return Err("The new loader did not start. The old one runs.".into());
    }
    write(&mut d, LOADER2_OK, &l[..4].repeat(PAGE / 4))?;
    let _ = d.send(START, 0, &[]);
    Ok(now.loader)
}

#[cfg(test)]
#[allow(clippy::unwrap_used)]
mod tests {
    use super::*;
    use crate::fwfile;
    use std::io::{BufRead, BufReader, Write};
    use std::process::{Child, ChildStdin, ChildStdout, Command, Stdio};

    /// The real loader on the chip model (firmware/main-h417/tools/loader_sim). Runs when PA_LOADER_SIM = "<exe>;<loader.elf>;<file.pau>;<file.pafw>".
    struct Model(Child, ChildStdin, BufReader<ChildStdout>);
    impl Model {
        fn ask(&mut self, typ: u8, req: u8, value: u16, len: usize, data: &[u8]) -> Result<Vec<u8>, String> {
            let hex: String = if data.is_empty() { "-".into() } else { data.iter().map(|b| format!("{b:02x}")).collect() };
            writeln!(self.1, "{typ:x} {req:x} {value:x} {len} {hex}").unwrap();
            let mut l = String::new();
            self.2.read_line(&mut l).unwrap();
            let l = l.trim();
            let h = l.strip_prefix("OK").ok_or(l)?.trim();
            Ok((0..h.len() / 2).map(|i| u8::from_str_radix(&h[2 * i..2 * i + 2], 16).unwrap()).collect())
        }
    }
    impl Ep0 for Model {
        fn send(&mut self, r: u8, v: u16, d: &[u8]) -> Result<(), String> { self.ask(0x40, r, v, d.len(), d).map(|_| ()) }
        fn read(&mut self, r: u8, n: u16) -> Result<Vec<u8>, String> { self.ask(0xC0, r, 0, n as usize, &[]) }
    }

    #[test]
    fn a_whole_update_into_the_real_loader_on_the_chip_model() {
        let Ok(v) = std::env::var("PA_LOADER_SIM") else { println!("not run: PA_LOADER_SIM not set"); return };
        let a: Vec<&str> = v.split(';').collect();
        let mut c = Command::new(a[0]).args(["serve", a[1], a[2]]).current_dir(env!("CARGO_MANIFEST_DIR")).stdin(Stdio::piped()).stdout(Stdio::piped()).spawn().unwrap();
        let (i, o) = (c.stdin.take().unwrap(), BufReader::new(c.stdout.take().unwrap()));
        let mut m = Model(c, i, o);
        let b = std::fs::read(a[3]).unwrap();
        let f = fwfile::check(&b).unwrap();
        let before = info(&mut m).unwrap();
        assert!(!before.good && before.loader == 2 && !before.second);
        let mut last = 0;
        let v = update(&mut m, &f, |p| last = p).unwrap();
        assert!(f.version.starts_with(&v) && last == 100);
        drop(m.1);
        assert!(m.0.wait().unwrap().success(), "the model: flash is not the file");
    }

    /// A made-up loader that keeps what it is sent.
    struct Fake { flash: std::collections::BTreeMap<u32, Vec<u8>>, log: Vec<(u8, u32)>, second: bool, fail: Option<usize>, proto: u8 }
    impl Ep0 for Fake {
        fn send(&mut self, r: u8, v: u16, d: &[u8]) -> Result<(), String> {
            if self.fail == Some(self.log.len()) { return Err("Stall".into()); }
            let a = u32::from(v) * 256;
            self.log.push((r, a));
            if r == WRITE { self.flash.insert(a, d.to_vec()); }
            Ok(())
        }
        fn read(&mut self, _: u8, _: u16) -> Result<Vec<u8>, String> {
            let good = self.flash.contains_key(&0x2000);
            let mut b = vec![0u8; 64];
            for (i, w) in [MAGIC, self.proto.into(), good.into(), 0x2000, 0x2000, 0x8_0000, 256, 0].into_iter().enumerate() { b[4 * i..4 * i + 4].copy_from_slice(&u32::to_le_bytes(w)); }
            if good { b[32..37].copy_from_slice(b"1.2.3"); }
            b[56] = 2;
            b[60] = self.second.into();
            Ok(b)
        }
    }
    fn fake() -> Fake { Fake { flash: Default::default(), log: vec![], second: false, fail: None, proto: 2 } }

    #[test]
    fn order_refusals_and_the_loader() {
        let mut ld = vec![7u8; 1000];
        ld[20..24].copy_from_slice(&3u32.to_le_bytes());
        let b = fwfile::tests::make(&[(Kind::Display, vec![1; 9000], ""), (Kind::Main, vec![2; 20_000], ""), (Kind::Loader, ld, "3")]);
        let f = fwfile::check(&b).unwrap();
        let mut d = fake();
        update(&mut d, &f, |_| ()).unwrap();
        assert_eq!(d.log[0], (ERASE, 0x2000), "the record first");
        assert_eq!(d.log.iter().rfind(|l| l.0 == WRITE), Some(&(WRITE, 0x2000)), "the record last");
        let mut d = Fake { fail: Some(30), ..fake() };
        assert!(update(&mut d, &f, |_| ()).is_err() && !d.flash.contains_key(&0x2000));
        let big = fwfile::tests::make(&[(Kind::Display, vec![1; 9000], ""), (Kind::Main, vec![2; 0x6_0100], "")]);
        let mut d = fake();
        assert!(update(&mut d, &fwfile::check(&big).unwrap(), |_| ()).is_err() && d.log.is_empty(), "too large: nothing erased");
        assert_eq!(update_loader(fake(), &f, || Ok(Fake { second: true, ..fake() })), Ok(2));
        assert!(update_loader(fake(), &f, || Ok(fake())).unwrap_err().contains("did not start"));
        assert!(update_loader(Fake { proto: 1, ..fake() }, &f, || Ok(fake())).unwrap_err().contains("programmer"));
    }
}
