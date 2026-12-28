//! The staged update: swap, trial, way back, second loader, with power cuts at any flash operation. The staging area is
//! filled here the way net/FwUpdate does it (include/fw_state.h).
use super::*;

const STATE: usize = 0x7_A000;
const SWAP: usize = 0x7_C000;
const STAGE: usize = 0x7_E000;
const LDR2: usize = 0xE_E000;
const SEC: usize = 0x2000;
const MAX: usize = 56;
const BLANK: u32 = 0xE339_E339;
pub const DONE: u32 = 1;
pub const TRY: u32 = 2;
pub const GOOD: u32 = 3;
pub const NO_START: u32 = 4;
pub const ASKED: u32 = 5;
pub const FLASH_BAD: u32 = 6;
pub const DAMAGED: u32 = 7;
pub const BACK_DONE: u32 = 8;
pub const DROP: u32 = 9;

fn put(f: &mut [u8], a: usize, w: &[u32]) { for (i, v) in w.iter().enumerate() { f[a + 4 * i..a + 4 * i + 4].copy_from_slice(&v.to_le_bytes()); } }
fn at(n3: usize, k: usize) -> usize { if k < n3 { 0x2000 + k * SEC } else { 0x2_0000 + (k - n3) * SEC } }

/// The check of a sector, include/fw_state.h: CRC32 plus the sum of the words.
fn check(d: &[u8]) -> u32 { d.chunks(4).fold(crc(d), |s, w| s.wrapping_add(u32at(w, 0))) }

/// Only the V5F image is new, by one byte: the V3F image and most sectors are the same.
pub fn v5f_only(p: &Pau) -> Pau {
    let mut d = p.d.clone();
    let v5 = 256 + u32at(&d, 4) as usize;
    d[v5 + 4000] ^= 0x55;
    let n5 = u32at(&d, 12);
    Pau { d, pages: vec![] }.grown(0x2_0000 + n5)
}

/// Another firmware: other bytes everywhere, `more` sectors longer, right CRCs.
pub fn other(p: &Pau, seed: u64, more: i32) -> Pau {
    let mut d = p.d.clone();
    let mut rng = chip::Rng(seed);
    for w in d[256..].chunks_mut(97) { w[0] ^= rng.next() as u8 | 1; }
    let v5 = 256 + u32at(&d, 4) as usize;
    let c = crc(&d[256..v5]);
    d[8..12].copy_from_slice(&c.to_le_bytes());
    let n5 = u32at(&d, 12) as i32 + more * SEC as i32;
    Pau { d, pages: vec![] }.grown(0x2_0000 + n5 as u32)
}

pub struct Staged { pub flash: Vec<u8>, pub n3: usize, pub n: usize, pub new_app: Vec<u8>, pub old_app: Vec<u8> }

/// `old` runs, `new` is staged.
pub fn stage(old: &[u8], new: &Pau, pics: &[u8]) -> Staged {
    let mut f = old.to_vec();
    let mut want = old.to_vec();
    let (b3, b5) = (256 + u32at(&new.d, 4) as usize, u32at(&new.d, 12) as usize);
    let (o3, o5) = (256 + u32at(old, 0x2004) as usize, u32at(old, 0x200C) as usize);
    let n3 = b3.max(o3).div_ceil(SEC);
    let n5 = b5.max(o5).div_ceil(SEC);
    assert!(n3 + n5 <= MAX);
    for k in 0..n3 { want[at(n3, k)..at(n3, k) + SEC].fill(0xFF); }
    for k in n3..n3 + n5 { want[at(n3, k)..at(n3, k) + SEC].fill(0xFF); }
    new.put(&mut want);
    let mut table = [0u32; 128];
    for k in 0..n3 + n5 {
        let a = at(n3, k);
        f[STAGE + k * SEC..STAGE + (k + 1) * SEC].copy_from_slice(&want[a..a + SEC]);
        table[k] = check(&want[a..a + SEC]);
        table[MAX + k] = check(&old[a..a + SEC]);
    }
    for w in f[STATE..STATE + SEC].chunks_mut(4) { w.copy_from_slice(&BLANK.to_le_bytes()); }
    put(&mut f, STATE + 256, &table);
    f[STATE + 13 * 256..STATE + SEC].copy_from_slice(pics);
    let mut h = [0u32; 64];
    h[0] = 0x3153_4150;
    h[1] = n3 as u32;
    h[2] = n5 as u32;
    h[3] = u32at(&new.d, 60);
    h[4] = u32at(old, 0x203C);
    h[5] = crc(&f[STATE + 256..STATE + 768]);
    let mut b = vec![0u8; 256];
    put(&mut b, 0, &h);
    h[63] = crc(&b[..252]);
    put(&mut f, STATE, &h);
    Staged { flash: f, n3, n: n3 + n5, new_app: want, old_app: old.to_vec() }
}

impl Staged {
    /// The firmware area equals `app`, sector by sector.
    fn is(&self, f: &[u8], app: &[u8]) -> bool { (0..self.n).all(|k| { let a = at(self.n3, k); f[a..a + SEC] == app[a..a + SEC] }) }
    fn kept(&self, f: &[u8], app: &[u8]) -> bool { (0..self.n).all(|k| { let a = at(self.n3, k); f[STAGE + k * SEC..STAGE + (k + 1) * SEC] == app[a..a + SEC] }) }
}

pub fn log(f: &[u8]) -> Vec<u32> {
    (3..13).filter_map(|p| {
        let a = STATE + p * 256;
        let v = u32at(f, a);
        if v & !255 == 0x474F_4C00 && f[a..a + 256].chunks(4).all(|w| u32at(w, 0) == v) { Some(v & 255) } else { None }
    }).collect()
}
/// As the firmware adds an entry.
pub fn add(f: &mut [u8], e: u32) {
    let p = (3..13).find(|p| f[STATE + p * 256..STATE + p * 256 + 256].chunks(4).all(|w| u32at(w, 0) == BLANK)).expect("log full");
    put(f, STATE + p * 256, &[0x474F_4C00 | e; 64]);
}

/// The second loader in its place: head and RAM image from the ELF.
pub fn second(f: &mut [u8], elf: &[u8], version: u32) {
    let (lma, start, end) = (symbol(elf, "_ram_lma") as usize, symbol(elf, "_ram_start"), symbol(elf, "_ram_end"));
    let n = (end - start) as usize;
    assert!(n <= 0x1E00, "second loader is {} B", n);
    for w in f[LDR2..LDR2 + SEC].chunks_mut(4) { w.copy_from_slice(&BLANK.to_le_bytes()); }
    f[LDR2..LDR2 + 256].fill(0);
    let code = f[lma..lma + n].to_vec();
    f[LDR2 + 256..LDR2 + 256 + n].copy_from_slice(&code);
    put(f, LDR2 + 4, &[0x3244_4C50, n as u32, symbol(elf, "_bss_end"), symbol(elf, "loaderEntry"), version]);
    let c = crc(&f[LDR2 + 4..LDR2 + 256 + n]);
    put(f, LDR2, &[c]);
}
pub fn confirm(f: &mut [u8]) { let c = u32at(f, LDR2); put(f, LDR2 + SEC - 256, &[c; 64]); }

impl Sim {
    /// The firmware that runs is reset, by itself or by its watchdog.
    fn again(&mut self) { self.c.soft_reset(); self.cpu = Cpu::new(0, 0); self.started = false; self.addr = 0; }
    fn note(&mut self) -> R<u32> {
        let (a, b) = (self.c.load(0x2017_FEF8, 4)?, self.c.load(0x2017_FEFC, 4)?);
        ok("loader's note", a == !b && a >> 16 == 0x4C44)?;
        Ok(a & 0xFFFF)
    }
    pub fn boot(&mut self, cuts: &[u64]) -> R<()> { self.through(cuts, 15_000 * MS) }
    /// Runs until the firmware starts, with the power cut at the flash operations `cuts` (counted from here).
    fn through(&mut self, cuts: &[u64], max: u64) -> R<()> {
        let end = self.c.ns + max;
        let mut left = cuts.to_vec();
        self.c.kill_op = left.first().map_or(u64::MAX, |n| self.c.ops + n);
        self.c.kill_word = self.c.rng.below(128) as usize; // from 64: in the erase or the program
        while !self.started {
            if self.c.ns > end { return Err("the firmware was not started".into()); }
            self.step()?;
            if self.c.killed {
                // some time into the operation, never after it
                let part = self.c.rng.below(100) as u64;
                self.c.ns += if self.c.rng.below(4) == 0 { 0 } else { part * 10_000 };
                self.c.killed = false;
                left.remove(0);
                self.power_cycle();
                self.c.kill_op = left.first().map_or(u64::MAX, |n| self.c.ops + n);
                self.c.kill_word = self.c.rng.below(128) as usize; // from 64: in the erase or the program
            }
        }
        Ok(())
    }
}

impl T {
    fn pics(&self) -> &[u8] { &self.pics }
    fn version(&self) -> u32 { u32at(&self.loader, 8) }
    /// After everything: the new firmware in, the old one kept, or the other way round.
    fn settled(&self, g: &Staged, f: &[u8], new: bool) -> R<()> {
        let (a, b) = if new { (&g.new_app, &g.old_app) } else { (&g.old_app, &g.new_app) };
        ok("firmware area is not the wanted firmware", g.is(f, a))?;
        ok("staging area is not the other firmware", g.kept(f, b))?;
        ok("first loader changed", f[..SEC] == self.good[..SEC])?;
        ok("something else changed", f[LDR2..] == g.flash[LDR2..])
    }

    pub fn swaps(&mut self) {
        assert_eq!(STATE, chip::app_end() as usize, "the map in this file is not that of include/boot_map.h");
        let new = other(&self.pau, 0xABCD_1234, 0);   // 56 of 56 are in use: no room for a longer one
        let g = stage(&self.good, &new, self.pics());

        let r = (|| {
            let mut s = Sim::new(&g.flash, true, 200);
            let t = s.c.ns;
            let mut shot = false;
            while !s.started && s.c.ns < t + 60_000 * MS {
                s.step()?;
                if !shot && s.c.ns > t + 4_000 * MS { s.c.lcd.save("updating.ppm"); shot = true; ok("display is on", s.c.lcd.on)?; }
            }
            ok("the firmware was not started", s.started)?;
            self.settled(&g, &s.c.flash, true)?;
            ok("log", log(&s.c.flash) == [DONE, TRY])?;
            let w = s.c.watchdog().ok_or("no watchdog on a trial start")?;
            ok("watchdog time", (4_000..30_000).contains(&((w - s.c.ns) / MS)))?;
            ok("note", s.note()? == self.version() << 4)?;
            Ok(format!("{} ms, {} erases, {} pages, {} display writes", (s.c.ns - t) / MS, s.c.erases, s.c.programs, s.c.lcd.writes))
        })();
        self.case("staged firmware goes in, the old one is kept, trial start", r);

        let r = (|| {
            // the image record's own CRC hides every change of the record from the CRC32 of its sector: found 12-26
            let g = stage(&self.good, &v5f_only(&self.pau), self.pics());
            let mut s = Sim::new(&g.flash, true, 204);
            s.c.fast = true;
            s.through(&[], 15_000 * MS)?;
            self.settled(&g, &s.c.flash, true)?;
            for e in [GOOD, ASKED] { add(&mut s.c.flash, e); }
            s.again();
            s.through(&[2, 5], 15_000 * MS)?;
            self.settled(&g, &s.c.flash, false)?;
            Ok(format!("{} erases there and back", s.c.erases))
        })();
        self.case("only the V5F image is new", r);

        let r = (|| {
            // a firmware whose own record does not fit its images: staged by a faulty tool
            let mut bad = other(&self.pau, 0x4242_4242, 0);
            let n = bad.d.len();
            bad.d[n - 1000] ^= 1;
            let g = stage(&self.good, &bad, self.pics());
            let mut s = Sim::new(&g.flash, true, 205);
            s.c.fast = true;
            s.through(&[], 30_000 * MS)?;
            self.settled(&g, &s.c.flash, false)?;
            ok("log", log(&s.c.flash) == [DONE, NO_START, BACK_DONE])?;
            Ok(String::new())
        })();
        self.case("a new firmware that is not whole is never started: the old one is back", r);

        let r = (|| {
            let mut s = Sim::new(&g.flash, true, 201);
            s.through(&[], 60_000 * MS)?;
            add(&mut s.c.flash, GOOD);
            let f = s.c.flash.clone();
            for k in 0..5 { if k & 1 == 0 { s.power_cycle() } else { s.again() } s.through(&[], 200 * MS)?; ok("watchdog on", s.c.watchdog().is_none())?; }
            ok("flash written by a normal start", s.c.flash == f)?;
            // asked for by the user, and then for good
            add(&mut s.c.flash, ASKED);
            s.again();
            s.through(&[], 60_000 * MS)?;
            self.settled(&g, &s.c.flash, false)?;
            ok("log", log(&s.c.flash) == [DONE, TRY, GOOD, ASKED, BACK_DONE])?;
            let f = s.c.flash.clone();
            s.again();
            s.through(&[], 200 * MS)?;
            ok("flash written by a normal start", s.c.flash == f)?;
            Ok(String::new())
        })();
        self.case("confirmed: stays over 5 starts. Asked back: the old one is in", r);

        let r = (|| {
            let mut s = Sim::new(&g.flash, true, 202);
            s.c.fast = true;
            for k in 0..3 {
                s.through(&[], 60_000 * MS)?;
                ok("not the new firmware", g.is(&s.c.flash, &g.new_app))?;
                if k == 1 { s.power_cycle() } else { s.again() }
            }
            s.through(&[], 60_000 * MS)?;
            self.settled(&g, &s.c.flash, false)?;
            ok("log", log(&s.c.flash) == [DONE, TRY, TRY, TRY, NO_START, BACK_DONE])?;
            ok("watchdog on for the old firmware", s.c.watchdog().is_none())?;
            Ok(String::new())
        })();
        self.case("new firmware never confirmed: the old one is back at the 4th start", r);

        // power cuts: `runs` of them, forward, and on the way back
        // The chip behaves worse than the plain model (chip.rs, Odd). On the unit the loader of 12-26 09:30 stopped for good in a swap.
        let small_old = self.pau.grown(0x2_0000 + 2 * SEC as u32);
        let mut small = self.loader.clone();
        small_old.put(&mut small);
        let odd_g = stage(&small, &other(&small_old, 0x1357_2468, 0), self.pics());
        use chip::Odd;
        let o = Odd::default();
        for (name, odd) in [
            ("BSY late by 2 us, reads meanwhile are bus errors", Odd { busy_ns: 2_000, read_trap: true, ..o }),
            ("BSY late by 20 us, reads meanwhile are bus errors", Odd { busy_ns: 20_000, read_trap: true, ..o }),
            ("WRBSY late by 1 us", Odd { wr_ns: 1_000, ..o }),
            ("the last line read comes back old once after an operation", Odd { stale: true, ..o }),
            ("the display bus is a bus error", Odd { lcd: 2, ..o }),
            ("the display bus never answers", Odd { lcd: 1, ..o }),
            ("all of it", Odd { busy_ns: 5_000, wr_ns: 500, stale: true, read_trap: true, lcd: 1, ..o }),
            ("the PLL never runs: on the reset clock after three starts", Odd { pll: true, ..o }),
        ] {
            let r = (|| {
                let mut s = Sim::new(&odd_g.flash, true, 900);
                s.c.odd = odd;
                s.c.fast = true;
                let t = s.c.ns;
                s.through(&[], 60_000 * MS).map_err(|e| format!("{} after {} resets, {} erases, pc {:08x}, hung {}\n{}", e, s.resets, s.c.erases, s.cpu.pc, s.c.hung, s.c.uart))?;
                self.settled(&odd_g, &s.c.flash, true)?;
                Ok(format!("{} ms, {} resets, {} erases", (s.c.ns - t) / MS, s.resets, s.c.erases))
            })();
            self.case(&format!("chip: {}", name), r);
        }
        let r = (|| {
            // the display bus hangs: the console says where it stopped, and the next start goes on without it
            let mut s = Sim::new(&odd_g.flash, true, 901);
            s.c.odd = Odd { lcd: 1, ..o };
            s.c.fast = true;
            s.through(&[], 60_000 * MS)?;
            let u = std::mem::take(&mut s.c.uart);
            let l: Vec<&str> = u.lines().map(|l| l.get(..5).unwrap_or(l)).collect();
            ok(&format!("console lines\n{}", u), l == ["LDR S", "LDR C", "LDR S", "LDR G", "LDR E", "LDR S"])?;
            Ok(format!("\n{}", u.trim_end()))
        })();
        self.case("the console tells a stopped start", r);

        let r = (|| {
            let mut s = Sim::new(&odd_g.flash, true, 904);
            s.c.odd = Odd { stuck: true, ..o };
            let t = s.c.ns;
            s.through(&[], 60_000 * MS)?;
            ok("the old firmware is not whole", odd_g.is(&s.c.flash, &odd_g.old_app))?;
            let n = s.c.uart.lines().filter(|l| l.starts_with("LDR F")).count();
            ok(&format!("{} lines, {} resets", n, s.resets), n == 6 && s.resets == 6)?;
            Ok(format!("{} ms, 6 new starts, then the old firmware: {}", (s.c.ns - t) / MS, s.c.uart.lines().find(|l| l.starts_with("LDR F")).unwrap()))
        })();
        self.case("the flash is never ready again: six tries, then the old firmware", r);

        for cable in [true, false] {
            let r = (|| {
                let mut f = self.loader.clone();
                f[0x2_0000..0x2_2000].fill(0); // no whole firmware, nothing staged
                let mut s = Sim::new(&f, true, 902);
                s.c.cable = cable;
                let (mut free, mut all) = (0u64, 0u64);
                let end = s.c.ns + 32_000 * MS;
                while s.c.ns < end {
                    let t = s.c.ns;
                    s.step()?;
                    all += s.c.ns - t;
                    if s.c.debug_on() { free += s.c.ns - t; }
                    if s.resets == 0 && s.c.ns < 3_900 * MS { ok("debug pins taken in the first 3.9 s", s.c.debug_on())?; }
                }
                if cable { ok("no new start", s.resets >= 2)?; ok("USB never on", free < all)?; } else { ok("pins taken with no cable", free == all)?; }
                Ok(format!("programmer's pins free {} ms of {}, {} new starts", free / MS, all / MS, s.resets))
            })();
            self.case(if cable { "no firmware, USB-B power but no PC: the programmer gets in, everything is tried again" } else { "no firmware, no USB-B cable: the pins are never taken" }, r);
        }

        let r = (|| {
            // a sector that takes no data for a while: both ways fail, then it works again
            let mut n = vec![];
            for wait in [true, false] {
                let mut s = Sim::new(&odd_g.flash, true, 903);
                s.c.fast = true;
                s.c.dead_sector = Some(0x2_0000 / SEC as u32);
                s.until(20_000 * MS, |s| s.c.uart.contains("LDR E 00000000"))?;
                ok("a broken firmware was started", !s.started)?;
                ok("no line for the failed sector", s.c.uart.contains("LDR F"))?;
                s.c.dead_sector = None;
                let t = s.c.ns;
                if !wait { s.power_cycle(); }
                s.through(&[], 70_000 * MS)?;
                // the new one is lost with the sector that failed: only the old one counts here
                ok("the old firmware is not whole", odd_g.is(&s.c.flash, &odd_g.old_app))?;
                ok("log", log(&s.c.flash).last() == Some(&BACK_DONE))?;
                n.push(format!("{} ms", (s.c.ns - t) / MS));
            }
            Ok(format!("old firmware back by itself after {}, by a power cycle after {}", n[0], n[1]))
        })();
        self.case("both ways failed: tried again, no dead end", r);
        let small_old = self.pau.grown(0x2_0000 + 3 * SEC as u32 + 100 * 256);
        let mut small = self.loader.clone();
        small_old.put(&mut small);
        let tiny = stage(&small, &other(&small_old, 0x5555_AAAA, 1), self.pics());
        for (g, runs, back) in [(&tiny, 320u64, false), (&tiny, 320, true), (&g, 12, false), (&g, 12, true)] {
            let runs = if std::env::var("PA_SIM_QUICK").is_ok() { 4 } else { runs }; // a look at every case, not the proof
            let r = (|| {
                let mut from = Sim::new(&g.flash, true, 203);
                from.c.fast = true;
                if back { from.through(&[], 60_000 * MS)?; add(&mut from.c.flash, GOOD); add(&mut from.c.flash, ASKED); from.again(); }
                let start = from.c.flash.clone();
                let o = from.c.ops;
                from.through(&[], 60_000 * MS)?;
                let ops = from.c.ops - o;
                let thr: u64 = std::env::var("PA_SIM_THREADS").ok().and_then(|v| v.parse().ok()).unwrap_or(4);
                let (me, start) = (&*self, &start);
                let res: Vec<R<u64>> = std::thread::scope(|sc| {
                    let hs: Vec<_> = (0..thr).map(|w| sc.spawn(move || {
                        let mut total = 0;
                        for k in (w..runs).step_by(thr as usize) {
                            let mut rng = chip::Rng(0x9E37_79B9_7F4A * (k + 1));
                            for _ in 0..8 { rng.next(); }
                            let n = 1 + rng.below(4) as usize;
                            let mut cuts: Vec<u64> = (0..n).map(|_| 1 + rng.below(if k % 3 == 0 { 12 } else { ops as u32 }) as u64).collect();
                            if k % 5 == 0 { cuts[0] = ops - rng.below(4) as u64; } // the record's sector, the log
                            let mut s = Sim::new(start, true, 5000 + k);
                            s.c.fast = true;
                            s.through(&cuts, 200_000 * MS).map_err(|e| format!("run {} cuts {:?}: {}", k, cuts, e))?;
                            me.settled(g, &s.c.flash, !back).map_err(|e| format!("run {} cuts {:?}: {}", k, cuts, e))?;
                            ok("watchdog", s.c.watchdog().is_some() != back)?;
                            total += n as u64;
                        }
                        Ok(total)
                    })).collect();
                    hs.into_iter().map(|h| h.join().unwrap()).collect()
                });
                let mut n = 0;
                for r in res { n += r?; }
                Ok(format!("{} runs, {} cuts in all, {} flash operations each", runs, n, ops))
            })();
            self.case(&format!("power cuts {}, {} sectors", if back { "on the way back: always the old firmware, whole" } else { "in the swap: always the new firmware, whole" }, g.n), r);
        }

        let r = (|| {
            // the head missing, or its page half written, or a byte of the table wrong
            for k in 0..60u64 {
                let mut f = g.flash.clone();
                let mut rng = chip::Rng(77 + k * 1_000_003);
                for _ in 0..8 { rng.next(); }
                let a = STATE + if k % 3 == 0 { 256 + rng.below(512) as usize } else { rng.below(256) as usize };
                match k % 3 { 2 => for i in STATE..STATE + 256 { if rng.below(2) == 0 { f[i] = 0x39; } }, _ => f[a] ^= 1 << rng.below(8) }
                let mut s = Sim::new(&f, true, 300 + k);
                s.through(&[], 200 * MS).map_err(|e| format!("{}: {}", k, e))?;
                ok("flash written", s.c.flash == f)?;
            }
            Ok("60 damaged heads and tables: nothing written".into())
        })();
        self.case("a staging that never got finished is ignored", r);

        let r = (|| {
            for k in 0..20u64 {
                let mut f = g.flash.clone();
                let mut rng = chip::Rng(99 + k * 7_000_003);
                for _ in 0..8 { rng.next(); }
                f[STAGE + rng.below((g.n * SEC) as u32) as usize] ^= 1 << rng.below(8);
                let mut s = Sim::new(&f, true, 400 + k);
                s.through(&[], 60_000 * MS)?;
                ok("firmware changed", g.is(&s.c.flash, &g.old_app))?;
                ok("log", log(&s.c.flash) == [DAMAGED, BACK_DONE])?;
                s.again();
                s.through(&[], 200 * MS)?;
            }
            Ok("20 single wrong bits".into())
        })();
        self.case("a damaged staging area never goes in", r);

        for (name, sector) in [("staging", STAGE / SEC + 5), ("swap", SWAP / SEC)] {
            let r = (|| {
                let mut s = Sim::new(&g.flash, true, 500);
                s.c.fast = true;
                s.c.dead_sector = Some(sector as u32);
                s.through(&[], 60_000 * MS)?;
                ok("the old firmware is not whole", g.is(&s.c.flash, &g.old_app))?;
                ok("log", log(&s.c.flash) == [FLASH_BAD, BACK_DONE])?;
                Ok(String::new())
            })();
            self.case(&format!("a {} sector that does not take data: the old firmware stays", name), r);
        }

        let r = (|| {
            let mut s = Sim::new(&g.flash, true, 501);
            s.c.fast = true;
            s.c.dead_sector = Some(0x2_0000 / SEC as u32 + 3);
            s.run(60_000 * MS)?;
            ok("a broken firmware was started", !s.started)?;
            s.c.check_pins()?;
            ok("display is on", s.c.lcd.on)?;
            s.c.lcd.save("nofw.ppm");
            // USB takes over: the sector works again, as after a second try
            s.c.dead_sector = None;
            s.c.cable = true;
            s.attach()?;
            usb(s.update(&self.pau))?;
            self.starts(&mut s, 200 * MS)?;
            ok("flash differs from the file", self.pau.is_in(&s.c.flash))?;
            ok("the update state is still there", u32at(&s.c.flash, STATE) != 0x3153_4150)?;
            Ok("screen on, controls low, then repaired over USB".into())
        })();
        self.case("a firmware sector that does not take data: stays in the loader", r);

        let r = (|| {
            let third = other(&self.pau, 0x7777_1111, 0);
            for cut in [0u64, 40, 900] {
                let mut s = Sim::new(&g.flash, true, 502 + cut);
                if cut != 0 { let t = s.c.ops + cut; while s.c.ops < t { s.step()?; } while s.c.flash_busy() { s.step()?; } }
                third.put(&mut s.c.flash); // the programmer
                s.power_cycle();
                s.through(&[], 60_000 * MS)?;
                ok("the programmer's firmware was changed", third.is_in(&s.c.flash))?;
                ok("log", log(&s.c.flash) == [DROP])?;
                ok("watchdog on", s.c.watchdog().is_none())?;
            }
            Ok("before and in the middle of a swap".into())
        })();
        self.case("another firmware by programmer over a pending update: it starts, the update is dropped", r);

        let r = (|| {
            // once more over a log that is nearly full of torn pages
            for torn in [6usize, 8, 9, 10] {
                let mut f = g.flash.clone();
                for p in 0..torn { f[STATE + (3 + p) * 256 + 17] ^= 0x40; }
                let mut s = Sim::new(&f, true, 520 + torn as u64);
                s.c.fast = true;
                for _ in 0..6 { s.through(&[], 60_000 * MS).map_err(|e| format!("{} torn: {}", torn, e))?; s.again(); }
                s.through(&[], 60_000 * MS)?;
                ok(&format!("{} torn: not the right firmware", torn), g.is(&s.c.flash, if torn == 10 { &g.new_app } else { &g.old_app }))?;
                ok("watchdog on", s.c.watchdog().is_none())?;
            }
            Ok("6 to 9 torn pages, never confirmed: ends on the old firmware. No room at all: the new one, untried".into())
        })();
        self.case("a log without room never loops", r);

        let elf = self.loader_elf.clone();
        let r = (|| {
            let mut f = self.good.clone();
            second(&mut f, &elf, self.version() + 1);
            let mut s = Sim::new(&f, true, 600);
            s.through(&[], 200 * MS)?;
            ok("an unconfirmed second loader ran", s.note()? & 1 == 0)?;
            s.c.store(0x2017_FEF0, 0x3252_444C, 4)?;
            s.c.store(0x2017_FEF4, !0x3252_444C, 4)?;
            s.again();
            s.through(&[], 200 * MS)?;
            ok("the trial did not go through the second loader", s.note()? & 3 == 3 && s.c.watchdog().is_some())?;
            s.again(); // the firmware did not come up: no confirmation
            s.through(&[], 200 * MS)?;
            ok("the trial happened twice", s.note()? & 3 == 0 && s.c.watchdog().is_none())?;
            confirm(&mut s.c.flash);
            s.power_cycle();
            let t = s.c.ns;
            s.through(&[], 200 * MS)?;
            ok("a confirmed second loader did not run", s.note()? & 3 == 1)?;
            let us = (s.c.ns - t) / 1000;
            // older than the first one: never
            let mut f = self.good.clone();
            second(&mut f, &elf, self.version());
            confirm(&mut f);
            let mut s = Sim::new(&f, true, 601);
            s.through(&[], 200 * MS)?;
            ok("a second loader that is not newer ran", s.note()? & 1 == 0)?;
            Ok(format!("trial, confirmed, not newer. Start through it {} us", us))
        })();
        self.case("second loader: only confirmed and newer, one trial by request", r);

        let r = (|| {
            let mut f = self.good.clone();
            second(&mut f, &elf, self.version() + 1);
            confirm(&mut f);
            for k in 0..120u64 {
                let mut h = f.clone();
                let mut rng = chip::Rng(31 + k * 5_000_011);
                for _ in 0..8 { rng.next(); }
                let used = 256 + symbol(&elf, "_ram_end") as usize - symbol(&elf, "_ram_start") as usize;
                if k & 1 == 0 { h[LDR2 + rng.below(used as u32) as usize] ^= 1 << rng.below(8); }
                else { let from = LDR2 + rng.below(used as u32) as usize; for i in from..LDR2 + SEC { h[i] = if rng.below(2) == 0 { 0x39 } else { rng.next() as u8 }; } } // cut while written
                let mut s = Sim::new(&h, true, 700 + k);
                if k % 3 == 0 { s.c.store(0x2017_FEF0, 0x3252_444C, 4)?; s.c.store(0x2017_FEF4, !0x3252_444C, 4)?; }
                s.through(&[], 200 * MS).map_err(|e| format!("{}: {}", k, e))?;
                ok(&format!("{}: a damaged second loader ran", k), s.note()? & 1 == 0)?;
            }
            Ok("120 damaged ones: the first loader runs".into())
        })();
        self.case("a cut in the loader update leaves the first loader", r);

        let r = (|| {
            // an update through the second loader
            let mut f = g.flash.clone();
            second(&mut f, &elf, self.version() + 1);
            confirm(&mut f);
            let mut s = Sim::new(&f, true, 602);
            s.through(&[200, 900], 60_000 * MS)?;
            ok("firmware", g.is(&s.c.flash, &g.new_app) && s.note()? & 1 == 1)?;
            // the loader over USB: written by the running one, tried, looked at, confirmed
            let mut s = self.requested(&self.good, true, 603)?;
            s.attach()?;
            let mut f = self.good.clone();
            second(&mut f, &elf, self.version() + 1);
            usb(s.control(0x00, 5, 9, 0, 0, &[]))?;
            s.addr = 9;
            ok("INFO", u32at(&usb(s.info())?, 4) == 2)?;
            usb(s.control(0x40, 2, (LDR2 >> 8) as u16, 0, 0, &[]))?;
            for p in (0..31).rev() { let a = LDR2 + p * 256; usb(s.control(0x40, 3, (a >> 8) as u16, 0, 256, &f[a..a + 256]))?; }
            let _ = s.control(0x40, 5, 0, 0, 0, &[]);
            s.attach()?;
            usb(s.control(0x00, 5, 9, 0, 0, &[]))?;
            s.addr = 9;
            ok("not the second loader", u32at(&usb(s.info())?, 60) == 1)?;
            let c = u32at(&f, LDR2);
            let page: Vec<u8> = (0..64).flat_map(|_| c.to_le_bytes()).collect();
            usb(s.control(0x40, 3, ((LDR2 + SEC - 256) >> 8) as u16, 0, 256, &page))?;
            let _ = s.control(0x40, 4, 0, 0, 0, &[]);
            self.starts(&mut s, 200 * MS)?;
            ok("not confirmed", s.note()? & 3 == 1)?;
            Ok("swap with two cuts through it; written, tried and confirmed over USB".into())
        })();
        self.case("second loader at work", r);
    }
}
