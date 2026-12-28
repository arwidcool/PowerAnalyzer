//! loader_sim - runs the real update loader binary (src/loader) on a model of the chip blocks it uses, with a USB host.
//!
//!   loader_sim test  <loader.elf> <firmware.pau> <main_v3f.elf>   every case below, PASS or the first FAIL
//!   loader_sim serve <loader.elf> <firmware.pau>                  tools/usb_update.py --model talks to it
//!
//!   loader_sim boot  <loader.elf> <flash in> <flash out> [cuts]   one start of a given flash, power cut at those flash operations
//!   loader_sim swap ...                                          only the staged update cases (swap.rs)
//!
//! Proven here: the loader's logic, flash and USB register sequences, and recovery from a pulled cable or a power cut.
//! Not proven: USB signalling, real flash and clock times, Windows. Those need the board.
mod chip;
mod cpu;
mod swap;
use chip::{Chip, IN, OUT, SETUP};
use cpu::Cpu;
use std::io::{BufRead, Write};

type R<T> = Result<T, String>;
const V3F: u32 = 0x2100;
const MS: u64 = 1_000_000;
const OLD_END: u32 = 0x6_0000; // BOOT_APP_END before 12-23

fn u32at(d: &[u8], o: usize) -> u32 { u32::from_le_bytes([d[o], d[o + 1], d[o + 2], d[o + 3]]) }

/// Loadable bytes of an ELF, at their flash (physical) addresses.
fn load_elf(path: &str, flash: &mut [u8]) -> Vec<u8> {
    let d = std::fs::read(path).expect("elf");
    let (ph, n) = (u32at(&d, 28) as usize, d[44] as usize);
    for k in 0..n {
        let p = ph + 32 * k;
        let (off, pa, len) = (u32at(&d, p + 4) as usize, u32at(&d, p + 12) as usize, u32at(&d, p + 16) as usize);
        if u32at(&d, p) == 1 && len != 0 { flash[pa..pa + len].copy_from_slice(&d[off..off + len]); }
    }
    d
}
fn symbol(d: &[u8], name: &str) -> u32 {
    let (sh, n) = (u32at(d, 32) as usize, d[48] as usize);
    for k in 0..n {
        let s = sh + 40 * k;
        if u32at(d, s + 4) != 2 { continue; }
        let (off, size) = (u32at(d, s + 16) as usize, u32at(d, s + 20) as usize);
        let stro = u32at(d, sh + 40 * u32at(d, s + 24) as usize + 16) as usize;
        for e in (off..off + size).step_by(16) {
            let o = stro + u32at(d, e) as usize;
            if d[o..].starts_with(name.as_bytes()) && d[o + name.len()] == 0 { return u32at(d, e + 4); }
        }
    }
    panic!("no symbol {}", name)
}

/// The chip's CRC unit (RM 5), as tools/image_pack.py has it.
fn crc(d: &[u8]) -> u32 {
    d.chunks(4).fold(!0u32, |c, w| (0..32).fold(c ^ u32at(w, 0), |c, _| if c >> 31 != 0 { c << 1 ^ 0x04C1_1DB7 } else { c << 1 }))
}

struct Pau { d: Vec<u8>, pages: Vec<(u32, usize)> }
impl Pau {
    fn read(path: &str) -> Pau {
        Pau::from(std::fs::read(path).expect("update file"))
    }
    fn from(d: Vec<u8>) -> Pau {
        let (n3, n5) = (u32at(&d, 4) as usize, u32at(&d, 12) as usize);
        assert_eq!(d.len(), 256 + n3 + n5);
        let mut pages: Vec<(u32, usize)> = (0..256 + n3).step_by(256).map(|o| (0x2000 + o as u32, o)).collect();
        pages.extend((0..n5).step_by(256).map(|o| (0x2_0000 + o as u32, 256 + n3 + o)));
        Pau { d, pages }
    }
    /// The same update with the V5F image filled up to flash address `end`: random bytes, right sizes and CRCs.
    fn grown(&self, end: u32) -> Pau {
        let mut d = self.d.clone();
        let v5 = 256 + u32at(&d, 4) as usize;
        let n5 = (end - 0x2_0000) as usize;
        let mut rng = chip::Rng(0x1234_5678_9ABC);
        d.truncate(v5 + n5); // shorter: the image of an older map
        while d.len() < v5 + n5 { d.push(rng.next() as u8); }
        let c = crc(&d[v5..]);
        d[12..16].copy_from_slice(&(n5 as u32).to_le_bytes());
        d[16..20].copy_from_slice(&c.to_le_bytes());
        let c = crc(&d[..60]);
        d[60..64].copy_from_slice(&c.to_le_bytes());
        Pau::from(d)
    }
    fn page(&self, o: usize) -> &[u8] { &self.d[o..o + 256] }
    fn put(&self, flash: &mut [u8]) { for &(a, o) in &self.pages { flash[a as usize..a as usize + 256].copy_from_slice(self.page(o)); } }
    fn is_in(&self, flash: &[u8]) -> bool { self.pages.iter().all(|&(a, o)| &flash[a as usize..a as usize + 256] == self.page(o)) }
}

#[derive(PartialEq, Debug, Clone)]
enum Fail { Stall, Gone, Timeout, Toggle, Model(String) }

struct Sim { c: Chip, cpu: Cpu, started: bool, resets: u32, addr: u8, kill_at: u64, repeat: bool, jit: chip::Rng }

const BOOT_FREE: u64 = 4000 * MS; // boot_map.h: no firmware, the programmer's pins stay free this long

impl Sim {
    fn new(flash: &[u8], dbmode: bool, seed: u64) -> Sim {
        Sim { c: Chip::new(flash.to_vec(), dbmode, seed), cpu: Cpu::new(0, 0), started: false, resets: 0, addr: 0, kill_at: u64::MAX, repeat: false, jit: chip::Rng(seed * 0x9E37_79B9 + 77) }
    }
    fn power_cycle(&mut self) { self.c.power_on(); self.cpu = Cpu::new(0, 0); self.started = false; self.addr = 0; self.kill_at = u64::MAX; }
    fn step(&mut self) -> R<()> {
        if self.started { self.c.ns += 1000; return Ok(()); }
        self.cpu.step(&mut self.c)?;
        self.c.tick();
        if self.c.reset_req { self.c.soft_reset(); self.cpu = Cpu::new(0, 0); self.resets += 1; self.addr = 0; }
        if self.cpu.pc == V3F { self.c.check_handover()?; self.started = true; }
        Ok(())
    }
    fn run(&mut self, ns: u64) -> R<()> { let end = self.c.ns + ns; while self.c.ns < end && !self.started { self.step()?; } Ok(()) }
    fn until(&mut self, ns: u64, f: impl Fn(&Sim) -> bool) -> R<bool> {
        let end = self.c.ns + ns;
        while self.c.ns < end { if f(self) { return Ok(true); } self.step()?; }
        Ok(f(self))
    }
    /// A token, again every 5 us until it is answered.
    fn token(&mut self, pid: u8, d1: bool, data: &[u8]) -> Result<Vec<u8>, Fail> {
        let end = self.c.ns + 500 * MS;
        loop {
            if self.c.ns >= self.kill_at || !self.c.connected() { return Err(Fail::Gone); }
            if self.c.ns > end { if std::env::var("PA_SIM_DEBUG").is_ok() { eprintln!("timeout: pid {:x} at {} ms, pc {:08x}, {}", pid, self.c.ns / MS, self.cpu.pc, self.c.usb_state()); } return Err(Fail::Timeout); }
            match self.c.token(pid, self.addr, d1, data) {
                Ok(Some(d)) => {
                    if !self.c.high() { // 12 Mbit/s: 0.67 us a byte, and the token and handshake
                        let t = self.c.ns + 8000 + 670 * (d.len() + data.len()) as u64;
                        while self.c.ns < t { self.step().map_err(Fail::Model)?; }
                    }
                    return Ok(d);
                }
                Err("STALL") => return Err(Fail::Stall),
                Err(_) => return Err(Fail::Toggle),
                Ok(None) => {}
            }
            let t = self.c.ns + if self.c.quick { 400 + self.jit.next() as u64 % 1200 } else if self.c.high() { 5000 } else { 20_000 };
            while self.c.ns < t { self.step().map_err(Fail::Model)?; }
        }
    }
    fn control(&mut self, typ: u8, req: u8, value: u16, index: u16, len: u16, data: &[u8]) -> Result<Vec<u8>, Fail> {
        let (v, i, l) = (value.to_le_bytes(), index.to_le_bytes(), len.to_le_bytes());
        if std::env::var("PA_SIM_DEBUG").is_ok() { eprintln!("{:9} us  {:02x} {:02x} value {:04x} len {}  before: {}", self.c.ns / 1000, typ, req, value, len, self.c.usb_state()); }
        self.token(SETUP, false, &[typ, req, v[0], v[1], i[0], i[1], l[0], l[1]])?;
        let mut d1 = true;
        let mut got = vec![];
        if typ & 0x80 != 0 {
            while got.len() < len as usize {
                let p = self.token(IN, d1, &[])?;
                d1 = !d1;
                got.extend_from_slice(&p);
                if p.len() < 64 { break; }
            }
            self.token(OUT, true, &[])?;
        } else {
            for p in data.chunks(64) {
                self.token(OUT, d1, p)?;
                if self.repeat { self.token(OUT, d1, p)?; } // the PC missed our ACK and sends the packet again
                d1 = !d1;
            }
            if !self.token(IN, true, &[])?.is_empty() { return Err(Fail::Toggle); }
        }
        let t = self.c.ns + if self.c.quick { self.jit.next() as u64 % 4000 } else { 20_000 };
        while self.c.ns < t { self.step().map_err(Fail::Model)?; }
        Ok(got)
    }
    fn attach(&mut self) -> R<()> {
        if !self.until(BOOT_FREE + 200 * MS, |s| s.c.connected())? { return Err("the loader did not come up on USB".into()); }
        self.c.bus_reset();
        self.addr = 0;
        self.run(MS)
    }
    fn info(&mut self) -> Result<Vec<u8>, Fail> { self.control(0xC0, 1, 0, 0, 64, &[]) }
    fn update(&mut self, p: &Pau) -> Result<(), Fail> {
        if self.addr == 0 { self.control(0x00, 5, 9, 0, 0, &[])?; self.addr = 9; }
        let e = self.info()?;
        let e = u32at(&e, 12);
        let mut s: Vec<u32> = p.pages.iter().map(|&(a, _)| a & !(e - 1)).collect();
        s.sort();
        s.dedup();
        for a in s { self.control(0x40, 2, (a >> 8) as u16, 0, 0, &[])?; }
        for &(a, o) in p.pages[1..].iter().chain(&p.pages[..1]) { self.control(0x40, 3, (a >> 8) as u16, 0, 256, p.page(o))?; }
        if u32at(&self.info()?, 8) != 1 { return Err(Fail::Model("INFO: image not good after the update".into())); }
        let _ = self.control(0x40, 4, 0, 0, 0, &[]); // the reset may cut the status stage
        Ok(())
    }
}

fn ok(what: &str, good: bool) -> R<()> { if good { Ok(()) } else { Err(what.to_string()) } }
fn usb<T>(r: Result<T, Fail>) -> R<T> { r.map_err(|e| format!("{:?}", e)) }

fn enumerate(s: &mut Sim) -> R<()> {
    let dev = usb(s.control(0x80, 6, 0x0100, 0, 64, &[]))?;
    ok("device descriptor", dev.len() == 18 && dev[0] == 18 && dev[1] == 1 && dev[7] == 64 && dev[8..12] == [0x09, 0x12, 0x02, 0x00])?;
    s.c.bus_reset();
    s.run(MS)?;
    usb(s.control(0x00, 5, 23, 0, 0, &[]))?;
    s.addr = 23;
    ok("18 of 18", usb(s.control(0x80, 6, 0x0100, 0, 18, &[]))?.len() == 18)?;
    let cfg = usb(s.control(0x80, 6, 0x0200, 0, 255, &[]))?;
    ok("configuration", cfg.len() == 18 && cfg[2] == 18 && cfg[4] == 1 && cfg[9] == 9 && cfg[13] == 0 && cfg[14] == 0xFF)?;
    ok("9 of 18", usb(s.control(0x80, 6, 0x0200, 0, 9, &[]))?.len() == 9)?;
    ok("other speed", usb(s.control(0x80, 6, 0x0700, 0, 18, &[]))?[1] == 7)?;
    ok("qualifier", usb(s.control(0x80, 6, 0x0600, 0, 10, &[]))?.len() == 10)?;
    let bos = usb(s.control(0x80, 6, 0x0F00, 0, 255, &[]))?;
    ok("BOS", bos.len() == 33 && bos[2] == 33 && bos[5] == 28 && bos[29] == 162 && bos[31] == 0x20)?;
    let ms = usb(s.control(0xC0, 0x20, 0, 7, 162, &[]))?;
    let text: String = ms[82..].iter().step_by(2).map(|&b| b as char).collect();
    ok("MS OS 2.0 set", ms.len() == 162 && ms[8] == 162 && &ms[14..20] == b"WINUSB" && text.starts_with("{B0260B3B-04A1-48AE-B911-2C41ABCFE3C2}\0\0"))?;
    // every sub-descriptor length adds up to the whole
    let mut o = 0;
    while o < ms.len() { let n = ms[o] as usize | (ms[o + 1] as usize) << 8; ok("MS OS 2.0 lengths", n != 0)?; o += n; }
    ok("MS OS 2.0 total", o == 162)?;
    let name = usb(s.control(0x80, 6, 0x0301, 0x409, 255, &[]))?;
    ok("product name", name[0] as usize == name.len() && name[2..].iter().step_by(2).map(|&b| b as char).collect::<String>() == "PowerAnalyzer loader")?;
    ok("languages", usb(s.control(0x80, 6, 0x0300, 0, 255, &[]))? == [4, 3, 9, 4])?;
    ok("unknown string is refused", s.control(0x80, 6, 0x0305, 0, 255, &[]) == Err(Fail::Stall))?;
    usb(s.control(0x00, 9, 1, 0, 0, &[]))?;
    ok("GET_CONFIGURATION", usb(s.control(0x80, 8, 0, 0, 1, &[]))? == [1])?;
    ok("GET_STATUS", usb(s.control(0x80, 0, 0, 0, 2, &[]))? == [1, 0])
}

struct T { pics: Vec<u8>, loader_elf: Vec<u8>, loader: Vec<u8>, good: Vec<u8>, pau: Pau, v3f: Vec<u8>, v3f_elf: Vec<u8>, n: u32, bad: u32 }

impl T {
    /// Ask for the loader the way the firmware does: the two request words, then a reset.
    fn requested(&self, flash: &[u8], dbmode: bool, seed: u64) -> R<Sim> {
        let mut s = Sim::new(flash, dbmode, seed);
        s.c.rstsckr = 0;
        s.c.store(0x2017_FEF0, 0x5055_5044, 4)?;
        s.c.store(0x2017_FEF4, !0x5055_5044, 4)?;
        s.c.soft_reset();
        s.c.cable = true;
        Ok(s)
    }
    fn case(&mut self, name: &str, r: R<String>) {
        self.n += 1;
        match r {
            Ok(note) => println!("PASS {:2} {}{}{}", self.n, name, if note.is_empty() { "" } else { ": " }, note),
            Err(e) => { self.bad += 1; println!("FAIL {:2} {}: {}", self.n, name, e); if std::env::var("PA_SIM_ALL").is_err() { std::process::exit(1); } }
        }
        let _ = std::io::stdout().flush();
    }
    fn starts(&self, s: &mut Sim, max: u64) -> R<u64> {
        let t = s.c.ns;
        if !s.until(max, |s| s.started)? { return Err("the firmware was not started".into()); }
        Ok((s.c.ns - t) / 1000)
    }

    /// One update cut short. True = the firmware started because it was whole already.
    fn cut(&self, k: u64, power: bool, full: [u64; 2], pau: &Pau) -> R<bool> {
        let full = full[(k % 4 < 2) as usize];
        let mut rng = chip::Rng((k + 1) * if power { 0x9E37_79B9_7F4A } else { 0x5851_F42D_4C95 });
        for _ in 0..8 { rng.next(); }
        let mut s = self.requested(&self.good, k % 2 == 0, 100 + k)?;
        s.c.fs_port = k % 4 < 2;
        s.attach()?;
        // two thirds anywhere, one third in the last moments, around the record
        let at = if k % 3 == 2 { full - full / 200 + rng.next() as u64 % (full / 100) } else { rng.next() as u64 % full };
        s.kill_at = s.c.ns + at;
        match s.update(pau) { Ok(()) | Err(Fail::Gone) => {} Err(e) => return Err(format!("cut {} at {} us: {:?}", k, at / 1000, e)) }
        s.kill_at = u64::MAX;
        s.c.cable = false;
        if power { s.power_cycle(); }
        s.run(100 * MS)?;
        if s.started { ok(&format!("cut {}: started a half-written image", k), pau.is_in(&s.c.flash) || s.c.flash == self.good)?; return Ok(true); }
        s.c.check_pins()?;
        s.c.cable = true;
        s.attach()?;
        usb(s.update(pau)).map_err(|e| format!("cut {}: second update: {}", k, e))?;
        self.starts(&mut s, 200 * MS)?;
        ok("loader changed", s.c.flash[..0x2000] == self.good[..0x2000])?;
        Ok(false)
    }

    /// A PC that sends the next request at once, 0 to 4 us after the last: enumeration and a whole update.
    fn at_once(&self, seeds: std::ops::Range<u64>) -> R<String> {
        let mut n = 0;
        for k in seeds {
            let mut s = self.requested(&self.good, true, k)?;
            s.c.quick = true;
            s.c.fast = true;
            s.c.fs_port = k % 4 == 3;
            s.attach()?;
            enumerate(&mut s).map_err(|e| format!("seed {}: {}", k, e))?;
            for i in 0..3000 { usb(s.control(0x00, 9, 1, 0, 0, &[])).map_err(|e| format!("seed {}: request {}: {}", k, i, e))?; }
            usb(s.update(&self.pau)).map_err(|e| format!("seed {}: update, after {} pages: {}", k, s.c.programs, e))?;
            self.starts(&mut s, 200 * MS)?;
            ok("flash differs", self.pau.is_in(&s.c.flash))?;
            n += 1;
        }
        Ok(format!("{} updates, 3000 more requests before each", n))
    }

    fn one(&self, k: u64) {   // debug: one cut of case 23 alone
        let p = self.pau.grown(chip::app_end().min(480 * 1024));
        let mut full = [0; 2];
        for fs in [false, true] { let mut s = self.requested(&self.good, true, 21).unwrap(); s.c.fs_port = fs; s.attach().unwrap(); let t = s.c.ns; s.update(&p).unwrap(); full[fs as usize] = s.c.ns - t; }
        println!("cut {}: {:?}", k, self.cut(k, k & 4 != 0, full, &p));
    }

    fn all(&mut self) {
        let r = (|| { let mut s = Sim::new(&self.good, true, 1); let t = self.starts(&mut s, 100 * MS)?; Ok(format!("{} us of model time, no extra reset ({})", t, s.resets)) })();
        self.case("power-up, no cable: firmware starts at once", r);

        let r = (|| { let mut s = Sim::new(&self.good, true, 2); s.c.cable = true; s.c.rstsckr = 0x1000_0000; self.starts(&mut s, 100 * MS)?; ok("a reset happened", s.resets == 0)?; Ok(String::new()) })();
        self.case("reset by the firmware with the cable in: no wait", r);

        let r = (|| {
            let mut s = Sim::new(&self.good, true, 3); s.c.cable = true;
            let t = self.starts(&mut s, 4000 * MS)?;
            ok("wait is not about 2 s", (1_900_000..2_300_000).contains(&t) && s.resets == 1)?;
            ok("power-on flag lost", s.c.rstsckr & 0x0800_0000 != 0)?;
            Ok(format!("{} ms", t / 1000))
        })();
        self.case("power-up with the cable in, no PC tool: waits, then starts", r);

        let r = (|| {
            let mut s = Sim::new(&self.good, true, 4); s.c.cable = true; s.c.hse_dead = true;
            let t = self.starts(&mut s, 10_000 * MS)?;
            Ok(format!("{} ms", t / 1000))
        })();
        self.case("crystal dead: firmware still starts", r);

        for db in [true, false] {
            let r = (|| {
                let mut s = self.requested(&self.good, db, 5)?;
                s.attach()?;
                s.c.check_pins()?;
                enumerate(&mut s)?;
                let i = usb(s.info())?;
                ok("INFO", u32at(&i, 8) == 1 && u32at(&i, 12) == s.c.erase_bytes() as u32 && i[32] != 0)?;
                let t = s.c.ns;
                usb(s.update(&self.pau))?;
                let t = (s.c.ns - t) / MS;
                self.starts(&mut s, 200 * MS)?;
                ok("flash differs from the file", self.pau.is_in(&s.c.flash))?;
                ok("loader changed", s.c.flash[..0x2000] == self.good[..0x2000])?;
                ok("saved data changed", s.c.flash[chip::app_end() as usize..] == self.good[chip::app_end() as usize..])?;
                Ok(format!("{} erases, {} pages, {} ms of model time", s.c.erases, s.c.programs, t))
            })();
            self.case(if db { "whole update, 8 KB erase pages (DBMODE 1)" } else { "whole update, 4 KB erase pages (DBMODE 0)" }, r);
        }

        for db in [true, false] {
            let r = (|| {
                let mut s = self.requested(&self.good, db, 50)?;
                let end = s.c.end();
                let p = self.pau.grown(end);
                s.attach()?;
                ok("INFO: end address", u32at(&usb(s.info())?, 20) == end)?;
                for q in [2u8, 3] {
                    let n = if q == 3 { 256 } else { 0 };
                    ok("a page at the end was not refused", s.control(0x40, q, (end >> 8) as u16, 0, n as u16, &vec![0x55; n]) == Err(Fail::Stall))?;
                }
                usb(s.update(&p))?;
                self.starts(&mut s, 300 * MS)?;
                ok("flash differs from the file", p.is_in(&s.c.flash))?;
                ok("loader or saved data changed", s.c.flash[..0x2000] == self.good[..0x2000] && s.c.flash[end as usize..] == self.good[end as usize..])?;
                Ok(format!("V5F image of {} B, up to 0x{:X}", end - 0x2_0000, end))
            })();
            self.case(if db { "the largest image (DBMODE 1)" } else { "the largest image (DBMODE 0, 480 KB flash)" }, r);
        }

        let old = self.pau.grown(OLD_END);
        let r = (|| {
            for db in [true, false] {
                let mut flash = self.good.clone();
                old.put(&mut flash);
                let mut s = Sim::new(&flash, db, 52);
                self.starts(&mut s, 200 * MS)?;
                ok("flash changed", s.c.flash == flash)?;
            }
            Ok("V5F image up to 0x60000, both flash sizes".into())
        })();
        self.case("an image of the map before 12-23 in flash still starts", r);

        let r = (|| {
            let mut from = self.good.clone();
            self.pau.grown(chip::app_end()).put(&mut from);
            let mut s = self.requested(&from, true, 53)?;
            s.attach()?;
            usb(s.update(&old))?;
            self.starts(&mut s, 300 * MS)?;
            ok("flash differs from the file", old.is_in(&s.c.flash))?;
            Ok("over the largest new image".into())
        })();
        self.case("an update file of the map before 12-23 is accepted and starts", r);

        let r = (|| {
            for db in [true, false] {
                let mut bad = self.good.clone();
                let end = Sim::new(&bad, db, 51).c.end();
                self.pau.grown(end + 0x2000).put(&mut bad);
                let mut s = Sim::new(&bad, db, 51);
                s.run(300 * MS)?;
                ok("started", !s.started)?;
                s.c.check_pins()?;
            }
            Ok("right CRCs, one erase page too long: stays in the loader, controls low".into())
        })();
        self.case("an image past the end is never started", r);

        let r = (|| {
            let mut s = self.requested(&self.loader, true, 6)?;
            s.attach()?;
            s.repeat = true;
            usb(s.update(&self.pau))?;
            self.starts(&mut s, 200 * MS)?;
            ok("flash differs from the file", self.pau.is_in(&s.c.flash))?;
            Ok(String::new())
        })();
        self.case("empty chip, every data packet sent twice", r);

        let r = (|| {
            let mut s = self.requested(&self.good, true, 40)?;
            s.c.fs_port = true;
            s.attach()?;
            ok("not at 12 Mbit/s", !s.c.high())?;
            enumerate(&mut s)?;
            let t = s.c.ns;
            usb(s.update(&self.pau))?;
            let t = (s.c.ns - t) / MS;
            self.starts(&mut s, 200 * MS)?;
            ok("flash differs from the file", self.pau.is_in(&s.c.flash))?;
            Ok(format!("{} ms of model time", t))
        })();
        self.case("port or hub with 12 Mbit/s only: enumeration and whole update", r);

        let r = (|| {
            let mut s = self.requested(&self.good, true, 41)?;
            s.c.hs_bad = true;
            s.attach()?;
            ok("not at 480 Mbit/s first", s.c.high())?;
            let t = s.c.ns;
            ok("did not let go of the bus", s.until(6000 * MS, |s| !s.c.connected())?)?;
            let off = s.c.ns;
            ok("did not come back", s.until(1000 * MS, |s| s.c.connected())?)?;
            ok("off the bus too short", s.c.ns - off >= 150 * MS && !s.c.high())?;
            let back = (s.c.ns - t) / MS;
            s.attach()?;
            enumerate(&mut s)?;
            s.until(7000 * MS, |_| false)?; // an idle PC tool: the link must stay
            ok("link dropped while in use", s.c.connected() && !s.c.high())?;
            usb(s.update(&self.pau))?;
            self.starts(&mut s, 200 * MS)?;
            ok("flash differs from the file", self.pau.is_in(&s.c.flash))?;
            Ok(format!("back at 12 Mbit/s after {} ms, whole update", back))
        })();
        self.case("480 Mbit/s agreed but nothing gets through: reconnects at 12", r);

        let r = (|| {
            let mut s = self.requested(&self.loader, true, 42)?;
            s.c.hs_bad = true;
            s.attach()?;
            ok("did not let go of the bus", s.until(6000 * MS, |s| !s.c.connected())?)?;
            s.c.cable = false;
            let n = s.resets;
            ok("debug port not given back", s.until(50 * MS, |s| s.resets > n)?)?;
            Ok(String::new())
        })();
        self.case("cable pulled between the two speeds: debug port comes back", r);

        let r = (|| {
            let mut s = self.requested(&self.good, true, 7)?;
            s.attach()?;
            let end = (s.c.end() >> 8) as u16;
            for (q, a, n) in [(2u8, 0u16, 0usize), (2, 0x1F, 0), (2, 0x21, 0), (2, end, 0), (2, 0xFFFF, 0), (3, 0x00, 256), (3, 0x1F, 256), (3, end, 256),
                              (3, 0xFFFF, 256), (3, 0x21, 64), (9, 0, 0), (4, 0, 64)] {
                ok(&format!("request {} at {:x} was not refused", q, a), s.control(0x40, q, a, 0, n as u16, &vec![0x55; n]) == Err(Fail::Stall))?;
                usb(s.info()).map_err(|e| format!("INFO after request {} at {:x}: {}", q, a, e))?;
            }
            ok("flash touched", s.c.erases == 0 && s.c.programs == 0)?;
            Ok("12 requests, loader and saved data pages among them".into())
        })();
        self.case("bad requests are refused, the next one works", r);

        let r = (|| {
            let mut s = self.requested(&self.good, true, 8)?;
            s.attach()?;
            s.c.weak_page = Some(0x3300);
            ok("the bad page was not reported", s.update(&self.pau) == Err(Fail::Stall))?;
            s.c.weak_page = None;
            usb(s.update(&self.pau))?;
            self.starts(&mut s, 200 * MS)?;
            Ok(String::new())
        })();
        self.case("a flash page that reads back wrong is reported, the retry works", r);

        let r = (|| {
            let mut bad = self.good.clone();
            let mut rng = chip::Rng(99);
            for k in 0..40 {
                bad.copy_from_slice(&self.good);
                let (a, o) = self.pau.pages[rng.below(self.pau.pages.len() as u32) as usize];
                let a = if k == 0 { 0x2000 } else { a as usize + if o == 0 { rng.below(64) as usize } else { rng.below(256) as usize } };
                bad[a] ^= 1 << rng.below(8);
                let mut s = Sim::new(&bad, true, 10 + k);
                s.run(200 * MS)?;
                ok(&format!("started with a wrong bit at {:x}", a), !s.started)?;
                s.c.check_pins()?;
            }
            Ok("40 single wrong bits, never started, controls low".into())
        })();
        self.case("damaged firmware is never started", r);

        let r = (|| {
            let mut s = self.requested(&self.good, true, 9)?;
            s.attach()?;
            usb(s.info())?;
            let t = s.c.ns;
            s.until(2000 * MS, |_| false)?;
            ok("left the loader while the tool was open", s.resets == 0 && !s.started)?;
            s.c.cable = false;
            self.starts(&mut s, 100 * MS)?;
            Ok(format!("stayed {} s, cable out: firmware starts", (s.c.ns - t) / 1000 / MS))
        })();
        self.case("tool open, then the cable pulled with good firmware", r);

        let r = (|| {
            let mut s = self.requested(&self.good, true, 12)?;
            let t = self.starts(&mut s, 70_000 * MS)?;
            // the model counts 14 ns for a 70 MHz cycle (14.29): BOOT_ALONE_MS, 11 s, reads as 10.8 s
            ok("not about 11 s", (10_600_000..11_600_000).contains(&t))?;
            Ok(format!("{} s", t / 1_000_000))
        })();
        self.case("loader asked for, no PC: goes back to the firmware", r);

        // a cut at a random moment of the update, cable or power: never a wrong start, and the next update always works
        let full = [false, true].map(|fs| (|| -> R<u64> { let mut s = self.requested(&self.good, true, 20)?; s.c.fs_port = fs; s.attach()?; let t = s.c.ns; usb(s.update(&self.pau))?; Ok(s.c.ns - t) })().unwrap_or(1));
        for power in [false, true] {
            let me = &*self;
            let r = (|| {
                let parts: Vec<R<(u32, u32)>> = std::thread::scope(|sc| {
                    let hs: Vec<_> = (0..8u64).map(|w| sc.spawn(move || {
                        let mut n = (0, 0);
                        for k in (w..160).step_by(8) { if me.cut(k, power, full, &me.pau)? { n.0 += 1 } else { n.1 += 1 } }
                        Ok(n)
                    })).collect();
                    hs.into_iter().map(|h| h.join().unwrap()).collect()
                });
                let (mut whole, mut blank) = (0, 0);
                for p in parts { let p = p?; whole += p.0; blank += p.1; }
                Ok(format!("160 cuts, half at 12 Mbit/s: {} stayed in the loader and took a second update, {} had a whole image", blank, whole))
            })();
            self.case(if power { "power cut at a random moment of an update" } else { "cable pulled at a random moment of an update" }, r);
        }

        let r = (|| {
            let p = self.pau.grown(chip::app_end().min(480 * 1024)); // fits both flash sizes
            let mut full = [0; 2];
            for fs in [false, true] {
                let mut s = self.requested(&self.good, true, 21)?;
                s.c.fs_port = fs;
                s.attach()?;
                let t = s.c.ns;
                usb(s.update(&p))?;
                full[fs as usize] = s.c.ns - t;
            }
            let (me, p) = (&*self, &p);
            let whole: Vec<R<u32>> = std::thread::scope(|sc| {
                let hs: Vec<_> = (0..8u64).map(|w| sc.spawn(move || {
                    let mut n = 0;
                    for k in (w..32).step_by(8) { n += me.cut(k, k & 4 != 0, full, p)? as u32; }
                    Ok(n)
                })).collect();
                hs.into_iter().map(|h| h.join().unwrap()).collect()
            });
            let mut n = 0;
            for w in whole { n += w?; }
            Ok(format!("32 cuts, cable and power: {} stayed in the loader and took a second update, {} had a whole image", 32 - n, n))
        })();
        self.case("a longer image over a shorter one, cut at a random moment", r);

        let r = (|| {
            let mut s = self.requested(&self.good, true, 30)?;
            s.c.wakeip1 = 0;
            let mut v5 = Cpu::new(1, 0);
            for _ in 0..200 { v5.step(&mut s.c)?; }
            ok("the second core still runs from flash", (0x200A_0000..0x200A_0100).contains(&v5.pc))?;
            s.c.wakeip1 = 1;
            for _ in 0..50 { v5.step(&mut s.c)?; }
            ok("shutdown bit taken as an address", (0x200A_0000..0x200A_0100).contains(&v5.pc))?;
            s.c.wakeip1 = 0x2_0000;
            for _ in 0..20 { if v5.pc == 0x2_0000 { break; } v5.step(&mut s.c)?; }
            ok("the second core did not go to its image", v5.pc == 0x2_0000)?;
            Ok(String::new())
        })();
        self.case("second core waits outside flash, then starts at 0x20000", r);

        let r = (|| {
            // the real V3F image, from the loader's jump to main(): its startup must find everything at the new address
            let mut s = Sim::new(&self.good, true, 31);
            self.starts(&mut s, 100 * MS)?;
            let main = symbol(&self.v3f_elf, "main");
            let mut n = 0u32;
            while s.cpu.pc != main {
                s.cpu.step(&mut s.c)?;
                s.c.tick();
                n += 1;
                ok(&format!("main() not reached, pc {:08x}", s.cpu.pc), n < 3_000_000)?;
            }
            let (vma, end, lma) = (symbol(&self.v3f_elf, "_highcode_vma_start"), symbol(&self.v3f_elf, "_highcode_vma_end"), symbol(&self.v3f_elf, "_highcode_lma"));
            let (a, l, len) = ((vma - 0x2010_0000) as usize, lma as usize, (end - vma) as usize);
            ok("code in RAM differs from the image", s.c.shared[a..a + len] == self.v3f[l..l + len])?;
            Ok(format!("main() after {} instructions, {} B of code copied right", n, len))
        })();
        self.case("the V3F image starts from its new address", r);
    }
}

fn serve(loader: &[u8], pau: &Pau) -> R<()> {
    // an older firmware in flash: the same image with another version text would do, a blank one is the harder case
    let mut s = Sim::new(loader, true, 77);
    s.c.cable = true;
    s.attach()?;
    let mut started = false;
    for line in std::io::stdin().lock().lines() {
        let line = line.map_err(|e| e.to_string())?;
        let f: Vec<&str> = line.split_whitespace().collect();
        if f.len() != 5 { return Err("bad line".into()); }
        let h = |t: &str| u32::from_str_radix(t, 16).unwrap_or(0);
        let data: Vec<u8> = if f[4] == "-" { vec![] } else { (0..f[4].len() / 2).map(|i| h(&f[4][2 * i..2 * i + 2]) as u8).collect() };
        match s.control(h(f[0]) as u8, h(f[1]) as u8, h(f[2]) as u16, 0, f[3].parse().unwrap_or(0), &data) {
            Ok(d) => println!("OK {}", d.iter().map(|b| format!("{:02x}", b)).collect::<String>()),
            Err(Fail::Gone) if h(f[1]) == 4 => println!("OK"),
            Err(e) => println!("{:?}", e),
        }
        let _ = std::io::stdout().flush();
        if h(f[1]) == 4 { s.until(200 * MS, |s| s.started)?; started = s.started; }
    }
    if started && pau.is_in(&s.c.flash) { eprintln!("model: firmware started, flash equals the file"); Ok(()) } else { Err("firmware not started or flash differs".into()) }
}

fn main() {
    let a: Vec<String> = std::env::args().collect();
    if a.len() < 4 { eprintln!("usage: loader_sim test|swap <loader.elf> <firmware.pau> <main_v3f.elf> | serve <loader.elf> <firmware.pau>"); std::process::exit(2); }
    if a[1] == "boot" { // a flash made by test/fwupdate_test.cpp, the real loader in front: to the start of the firmware
        let mut flash = vec![0xFF; 960 * 1024];
        load_elf(&a[2], &mut flash);
        let given = std::fs::read(&a[3]).expect("flash");
        flash[0x2000..].copy_from_slice(&given[0x2000..]);
        let cuts: Vec<u64> = a[5..].iter().map(|c| c.parse().expect("cut")).collect();
        let mut s = Sim::new(&flash, true, 9);
        s.c.fast = true;
        if let Err(e) = s.boot(&cuts) { std::fs::write(&a[4], &s.c.flash).expect("out"); println!("{}", s.c.uart); println!("BOOT FAIL: {}. pc {:08x}, {} resets, {} erases, {} pages, log {:?}, display on {}", e, s.cpu.pc, s.resets, s.c.erases, s.c.programs, swap::log(&s.c.flash), s.c.lcd.on); std::process::exit(1); }
        std::fs::write(&a[4], &s.c.flash).expect("out");
        println!("{}", s.c.uart);
        println!("started, note {:x}, watchdog {}, log {:?}", s.c.load(0x2017_FEF8, 4).unwrap() & 0xFFFF, s.c.watchdog().is_some(), swap::log(&s.c.flash));
        return;
    }
    let mut loader = vec![0xFF; 960 * 1024];
    let loader_elf = load_elf(&a[2], &mut loader);
    let pics = std::fs::read(concat!(env!("CARGO_MANIFEST_DIR"), "/../../src/loader/pics.bin")).expect("pics.bin");
    for w in loader[0x2000..chip::app_end() as usize].chunks_mut(4) { w.copy_from_slice(&0xE339_E339u32.to_le_bytes()); }
    let pau = Pau::read(&a[3]);
    if a[1] == "serve" {
        if let Err(e) = serve(&loader, &pau) { eprintln!("model: {}", e); std::process::exit(1); }
        return;
    }
    let mut good = loader.clone();
    pau.put(&mut good);
    let mut v3f = vec![0xFF; 960 * 1024];
    let v3f_elf = load_elf(&a[4], &mut v3f);
    let mut t = T { pics, loader_elf, loader, good, pau, v3f, v3f_elf, n: 0, bad: 0 };
    if let Ok(k) = std::env::var("PA_SIM_CUT") { t.one(k.parse().expect("number")); return; }
    if a[1] == "quick" {
        for k in 0..8 { let r = t.at_once(k..k + 1); t.case("requests one after the other with no pause", r); }
        std::process::exit((t.bad != 0) as i32);
    }
    if a[1] != "swap" { let r = t.at_once(0..4); t.case("requests one after the other with no pause", r); t.all(); }
    t.swaps();
    if t.bad != 0 { println!("LOADER SIM FAIL: {} of {} cases", t.bad, t.n); std::process::exit(1); }
    println!("LOADER SIM PASS: {} cases", t.n);
}
