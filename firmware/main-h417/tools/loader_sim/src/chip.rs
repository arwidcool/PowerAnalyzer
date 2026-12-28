//! The CH32H417 blocks src/loader uses, from RM V1.7: flash (46), RCC (3), CRC (5), USBHS device (25), GPIO, AFIO,
//! PFIC, SysTick0. An access the RM does not allow ends the run with a reason: this model is the test's judge.
const FLASH: usize = 960 * 1024;
const HALF: usize = 480 * 1024; // DBMODE 0, RM Table 46-2
/// BOOT_APP_END of include/boot_map.h: the end of what an update may write.
pub fn app_end() -> u32 {
    let t = include_str!("../../../include/boot_map.h");
    let v = t.lines().find_map(|l| l.strip_prefix("#define BOOT_APP_END")).expect("BOOT_APP_END").trim();
    u32::from_str_radix(v.split('u').next().unwrap().trim_start_matches("0x"), 16).expect("BOOT_APP_END")
}
const SAFE: [(usize, u32); 7] = [(0, 12), (0, 10), (4, 0), (5, 3), (3, 9), (0, 8), (3, 11)]; // port, pin: board/Pins.cpp

pub const SETUP: u8 = 0;
pub const OUT: u8 = 1;
pub const IN: u8 = 2;

const EP0_DMA: u32 = 0x20;
const EP0_MAX: u32 = 0x5C;
const RX_LEN: u32 = 0x7C;
const TX_LEN: u32 = 0x9C;
const TX_CTRL: u32 = 0x9E;
const RX_CTRL: u32 = 0x9F;
const AFIO_PCFR1: u32 = 0x4001_0000; // SDK and EVT. RM Table 9-36 prints 0x40010004, which is GPIOA_AFLR: a misprint

/// The ILI9488 as far as the loader uses it: window, memory write, on and off. gram = what a memory read would give.
pub struct Lcd { pub gram: Vec<u16>, pub on: bool, pub writes: u64, cmd: u8, n: u32, hi: u8, win: [u32; 4], x: u32, y: u32, rst_at: u64, out_at: u64, madctl: u8, fmt: u8 }
impl Lcd {
    pub fn new() -> Lcd { Lcd { gram: vec![0x1234; 480 * 320], on: false, writes: 0, cmd: 0, n: 0, hi: 0, win: [0; 4], x: 0, y: 0, rst_at: u64::MAX, out_at: u64::MAX, madctl: 0, fmt: 0 } }
    fn put(&mut self, data: bool, v: u8, ns: u64) -> R<()> {
        self.writes += 1;
        if self.rst_at == u64::MAX || ns < self.rst_at + 120_000_000 { return Err("display written in or right after its reset (13.4)".into()); }
        if !data {
            if self.out_at != u64::MAX && ns < self.out_at + 5_000_000 { return Err("display command under 5 ms after sleep out (5.2.13)".into()); }
            self.cmd = v; self.n = 0;
            match v { 0x11 => self.out_at = ns, 0x29 => self.on = true, 0x2C => { self.x = self.win[0]; self.y = self.win[2]; } _ => {} }
            return Ok(());
        }
        match self.cmd {
            0x36 => self.madctl = v,
            0x3A => self.fmt = v,
            0x2A | 0x2B => {
                let k = (self.cmd - 0x2A) as usize * 2 + self.n as usize / 2;
                if self.n > 3 { return Err("window with too many bytes".into()); }
                self.win[k] = if self.n & 1 == 0 { (v as u32) << 8 } else { self.win[k] | v as u32 };
                if self.n == 3 && (self.win[k] >= if self.cmd == 0x2A { 480 } else { 320 } || self.win[k - 1] > self.win[k]) { return Err(format!("window {:?}", self.win)); }
            }
            0x2C => {
                if self.madctl != 0x28 || self.fmt != 0x55 { return Err("pixels before the format".into()); }
                if self.n & 1 == 0 { self.hi = v; } else {
                    if self.y > self.win[3] { return Err("more pixels than the window holds".into()); }
                    self.gram[(self.y * 480 + self.x) as usize] = (self.hi as u16) << 8 | v as u16;
                    self.x += 1;
                    if self.x > self.win[1] { self.x = self.win[0]; self.y += 1; }
                }
            }
            0xB1 => {}
            c => return Err(format!("data for display command {:02x}", c)),
        }
        self.n += 1;
        Ok(())
    }
    pub fn save(&self, path: &str) {
        let mut d = b"P6\n480 320\n255\n".to_vec();
        for &p in &self.gram { let p = p as u32; d.extend_from_slice(&[((p >> 11) * 255 / 31) as u8, ((p >> 5 & 63) * 255 / 63) as u8, ((p & 31) * 255 / 31) as u8]); }
        std::fs::write(path, d).expect("picture");
    }
}

/// What the chip may do and the plain model does not (26.99x: the unit stopped in the loader, the model did not).
#[derive(Clone, Copy, Default, PartialEq, Debug)]
pub struct Odd {
    pub busy_ns: u64,      // BSY shows this long after STRT or PGSTRT
    pub wr_ns: u64,        // WRBSY shows this long after a word
    pub stale: bool,       // the 32 B read last before an operation read as before once more after it
    pub read_trap: bool,   // a flash read while it works is a bus error, not a fault of the test
    pub stuck: bool,       // BSY never goes down again after an erase or a page
    pub pll: bool,         // the PLL never runs
    pub lcd: u8,           // the display bus: 1 never answers (the core hangs), 2 bus error
}

pub struct Rng(pub u64);
impl Rng {
    pub fn next(&mut self) -> u32 { self.0 ^= self.0 << 13; self.0 ^= self.0 >> 7; self.0 ^= self.0 << 17; (self.0 >> 16) as u32 }
    pub fn below(&mut self, n: u32) -> u32 { self.next() % n }
}

pub struct Chip {
    pub flash: Vec<u8>, pub shared: Vec<u8>, pub itcm: Vec<u8>, pub dtcm: Vec<u8>,
    pub ns: u64, pub dbmode: bool, pub cable: bool, pub hse_dead: bool, pub fs_port: bool, pub hs_bad: bool, pub rng: Rng,
    pub reset_req: bool, pub rstsckr: u32, pub wakeip1: u32,
    // flash
    ctlr: u32, f_stat: u32, f_done: u32, actlr: u32, key: u8, mkey: u8, busy_until: u64, wr_until: u64, f_addr: u32,
    buf: Vec<Option<u32>>, buf_page: u32, pub weak_page: Option<u32>, pub erases: u32, pub programs: u32, pub dead_sector: Option<u32>, pub ops: u64, pub fast: bool, pub quick: bool, pub odd: Odd, pub trap: bool, pub hung: bool, fill: bool, from: u64, wr_from: u64, stale: Option<(u32, [u8; 32])>, last: (u32, [u8; 32]), pub uart: String, us_free: u64, us_end: u64, us: [u32; 4], pub kill_op: u64, pub kill_word: usize, pub killed: bool,
    pub lcd: Lcd, fmc: [u32; 2], bwtr: u32, afr: [u32; 13], iw_key: bool, iw_pr: u32, iw_rl: u32, iw_at: u64, pub iw_resets: u32,
    // rcc
    rcc: [u32; 14], pll_at: u64, hse_at: u64, upll_at: u64,
    // others
    pwr: u32, afio: u32, gpio: [[u32; 8]; 6], crc: u32, st_ctl: u32, st_base: u64,
    // usb
    ctl: u8, base: u8, int_en: u8, dev_ad: u8, bus_rst: bool, tx_en: u16, rx_en: u16, ep0_dma: u32, ep0_max: u32,
    rx_len: u16, tx_len: u16, txc: u8, rxc: u8, last_in: bool,
}

type R<T> = Result<T, String>;

impl Chip {
    pub fn new(mut flash: Vec<u8>, dbmode: bool, seed: u64) -> Chip {
        flash.resize(FLASH, 0);
        let mut c = Chip {
            flash, shared: vec![0; 512 * 1024], itcm: vec![0; 128 * 1024], dtcm: vec![0; 256 * 1024], ns: 0, dbmode,
            cable: false, hse_dead: false, fs_port: false, hs_bad: false, rng: Rng(seed | 1), reset_req: false, rstsckr: 0, wakeip1: 0, ctlr: 0, f_stat: 0, f_done: 0, actlr: 0,
            key: 0, mkey: 0, busy_until: 0, wr_until: 0, f_addr: 0, buf: vec![None; 64], buf_page: 0, weak_page: None, erases: 0, programs: 0, dead_sector: None, ops: 0, fast: false, quick: false, odd: Odd::default(), trap: false, hung: false, fill: false, from: 0, wr_from: 0, stale: None, last: (!0, [0; 32]), uart: String::new(), us_free: 0, us_end: 0, us: [0; 4], kill_op: u64::MAX, kill_word: 64, killed: false,
            lcd: Lcd::new(), fmc: [0; 2], bwtr: 0, afr: [0; 13], iw_key: false, iw_pr: 0, iw_rl: 0xFFF, iw_at: u64::MAX, iw_resets: 0,
            rcc: [0; 14], pll_at: 0, hse_at: 0, upll_at: 0, pwr: 0, afio: 0, gpio: [[0; 8]; 6], crc: 0, st_ctl: 0, st_base: 0,
            ctl: 7, base: 0, int_en: 0, dev_ad: 0, bus_rst: false, tx_en: 0, rx_en: 0, ep0_dma: 0, ep0_max: 0, rx_len: 0, tx_len: 0,
            txc: 0, rxc: 0, last_in: false,
        };
        c.power_on();
        c
    }
    pub fn power_on(&mut self) {
        for w in self.shared.chunks_mut(4) { let v = self.rng.next(); w.copy_from_slice(&v.to_le_bytes()); }
        self.reset();
        self.rstsckr = 0x0C00_0000; // POR and PIN together
    }
    pub fn soft_reset(&mut self) { self.reset(); self.rstsckr |= 0x1000_0000; }
    fn reset(&mut self) {
        // a page being erased or programmed when the reset hits is left half done
        if self.ns < self.busy_until {
            let n = if self.ctlr & 2 != 0 { self.erase_bytes() } else { 256 };
            let a = (self.f_addr & 0xF_FFFF) as usize / n * n;
            for i in a..a + n { if self.rng.below(2) == 0 { self.flash[i] = self.rng.next() as u8; } }
        }
        if self.fill {
            let a = self.buf_page as usize;
            for (k, w) in self.buf.iter().enumerate() { if let Some(v) = w { self.flash[a + 4 * k..a + 4 * k + 4].copy_from_slice(&v.to_le_bytes()); } }
            self.fill = false;
        }
        self.fmc = [0; 2]; self.bwtr = 0x0FFF_FFFF; self.afr = [0; 13]; self.iw_key = false; self.iw_pr = 0; self.iw_rl = 0xFFF; self.iw_at = u64::MAX;
        self.lcd.rst_at = u64::MAX; self.lcd.out_at = u64::MAX;
        self.trap = false; self.hung = false; self.stale = None; self.last.0 = !0; self.us = [0; 4]; self.us_free = 0; self.us_end = 0; self.f_done = 0;
        self.ctlr = 0x8080; self.f_stat = 0; self.actlr = 0; self.key = 0; self.mkey = 0; self.busy_until = 0; self.wr_until = 0;
        self.buf = vec![None; 64];
        self.rcc = [0; 14]; self.rcc[0] = 3; self.pwr = 0; self.afio = 0;
        self.gpio = [[0x4444_4444, 0x4444_4444, 0, 0, 0, 0, 0, 0]; 6];
        self.crc = 0xFFFF_FFFF; self.st_ctl = 0; self.ctl = 7; self.base = 0; self.int_en = 0; self.dev_ad = 0; self.bus_rst = false;
        self.tx_en = 0; self.rx_en = 0; self.txc = 0; self.rxc = 0; self.reset_req = false; self.wakeip1 = 0;
    }
    pub fn erase_bytes(&self) -> usize { if self.dbmode { 0x2000 } else { 0x1000 } }
    fn size(&self) -> usize { if self.dbmode { FLASH } else { HALF } }
    /// The end this chip's loader must keep to.
    pub fn end(&self) -> u32 { app_end().min(self.size() as u32) }
    pub fn hclk70(&self) -> bool { self.rcc[1] & 3 == 2 }
    pub fn tick(&mut self) {
        // waiting for the flash is most of an update: with `fast` one instruction then counts as 40 (same order of events)
        self.ns += if self.hclk70() { 14 } else { 40 } * if self.fast && self.ns < self.busy_until { 40 } else { 1 };
        if self.ns >= self.iw_at { self.iw_resets += 1; self.reset_req = true; }
    }
    /// The independent watchdog runs: a firmware that never feeds it is reset at this time.
    pub fn watchdog(&self) -> Option<u64> { if self.iw_at == u64::MAX { None } else { Some(self.iw_at) } }
    /// A flash operation starts: the power cut of a test may hit it.
    fn op(&mut self, ns: u64) {
        self.busy_until = self.ns + ns;
        self.from = self.ns;
        if self.odd.stale && self.last.0 != !0 { self.stale = Some(self.last); }
        self.ops += 1;
        if self.ops == self.kill_op { self.killed = true; }
    }
    pub fn flash_busy(&self) -> bool { self.ns < self.busy_until }
    /// Seen on the unit 12-26: BSY goes up with the first word of a page and stays until the page is programmed. A flash read in
    /// between never comes back, only a reset helps, and the words taken by then are in the flash.
    fn shows_busy(&self) -> bool { self.fill || self.odd.stuck && self.busy_until != 0 || self.flash_busy() && self.ns >= self.from + self.odd.busy_ns }
    fn shows_wr(&self) -> bool { self.ns < self.wr_until && self.ns >= self.wr_from + self.odd.wr_ns }
    /// What the firmware must find when the loader starts it.
    pub fn check_handover(&self) -> R<()> {
        if self.rcc[0] & 0x0100_0000 != 0 || self.rcc[1] & 3 != 0 { return Err("PLL on at the jump".into()); }
        if self.rcc[8] & 0x80 != 0 || self.gpio[1][0] != 0x4444_4444 { return Err("debug UART not as after reset at the jump".into()); }
        if self.ctl != 7 || self.ctlr != 0x8080 || self.st_ctl != 0 || self.actlr != 0 || self.rcc[6] & 0x840 != 0 || self.afio != 0 || self.fmc[0] != 0 {
            return Err("display bus, USB, flash, CRC or SysTick not as after reset at the jump".into());
        }
        self.check_pins()
    }
    pub fn check_pins(&self) -> R<()> {
        for (p, n) in SAFE {
            let m = self.gpio[p][if n < 8 { 0 } else { 1 }] >> ((n & 7) * 4) & 15;
            if m != 1 || self.gpio[p][3] >> n & 1 != 0 { return Err(format!("P{}{} is not a low output", (b'A' + p as u8) as char, n)); }
        }
        Ok(())
    }

    fn slice(&mut self, a: u32) -> Option<(&mut Vec<u8>, usize)> {
        match a {
            0x2010_0000..=0x2017_FFFF => Some((&mut self.shared, (a - 0x2010_0000) as usize)),
            0x200A_0000..=0x200B_FFFF => Some((&mut self.itcm, (a - 0x200A_0000) as usize)),
            0x200C_0000..=0x200F_FFFF => Some((&mut self.dtcm, (a - 0x200C_0000) as usize)),
            _ => None,
        }
    }
    fn flash_read(&self, a: u32, n: usize, what: &str) -> R<Option<u32>> {
        let o = if a >= 0x0800_0000 { a - 0x0800_0000 } else { a } as usize;
        if o >= self.size() { return Ok(None); }
        if self.flash_busy() { return Err(format!("{} from flash {:08x} while it is erased or programmed", what, a)); }
        Ok(Some((0..n).fold(0, |v, i| v | (self.flash[o + i] as u32) << (8 * i))))
    }
    pub fn fetch(&mut self, a: u32) -> R<u32> {
        if a < 0x1000_0000 { if let Some(v) = self.flash_read(a, 2, "fetch")? { return Ok(v); } }
        match self.slice(a) { Some((m, o)) => Ok(m[o] as u32 | (m[o + 1] as u32) << 8), None => Err(format!("fetch from {:08x}", a)) }
    }
    pub fn load(&mut self, a: u32, n: usize) -> R<u32> {
        if a as usize % n != 0 { return Err(format!("unaligned load {:08x}", a)); }
        if a < 0x1000_0000 && self.fill { self.hung = true; return Ok(0); }
        if a < 0x1000_0000 && self.odd.read_trap && self.flash_busy() { self.trap = true; return Ok(0); }
        if a < 0x1000_0000 && self.odd.stale {
            let (l, o) = ((a & 0xF_FFE0), (a & 31) as usize);
            if let Some((sl, d)) = self.stale { self.stale = None; if sl == l { return Ok((0..n).fold(0, |v, i| v | (d[o + i] as u32) << (8 * i))); } }
            if self.last.0 != l { let s = l as usize; if s + 32 <= self.flash.len() { let mut d = [0; 32]; d.copy_from_slice(&self.flash[s..s + 32]); self.last = (l, d); } }
        }
        if a < 0x1000_0000 { if let Some(v) = self.flash_read(a, n, "read")? { return Ok(v); } }
        if let Some((m, o)) = self.slice(a) { return Ok((0..n).fold(0, |v, i| v | (m[o + i] as u32) << (8 * i))); }
        self.io_read(a, n)
    }
    pub fn store(&mut self, a: u32, v: u32, n: usize) -> R<()> {
        if a as usize % n != 0 { return Err(format!("unaligned store {:08x}", a)); }
        if a < 0x1000_0000 { return self.flash_store(a, v, n); }
        if let Some((m, o)) = self.slice(a) { m[o..o + n].copy_from_slice(&v.to_le_bytes()[..n]); return Ok(()); }
        self.io_write(a, v, n)
    }

    fn flash_store(&mut self, a: u32, v: u32, n: usize) -> R<()> {
        let off = a.wrapping_sub(0x0800_0000);
        if n != 4 || off as usize >= self.size() { return Err(format!("flash word write at {:08x} size {}", a, n)); }
        if self.ctlr & 0x8080 != 0 || self.ctlr & 1 << 16 == 0 { return Err("flash word write while locked or not in page mode".into()); }
        if self.ns < self.wr_until || self.flash_busy() { return Err("flash word write while busy".into()); }
        let i = (off / 4 % 64) as usize;
        if i == 0 { self.buf = vec![None; 64]; self.buf_page = off & !255; }
        if off & !255 != self.buf_page || self.buf[i].is_some() { return Err("flash word outside the page, or written twice".into()); }
        self.buf[i] = Some(v);
        self.fill = true;
        if self.ops + 1 == self.kill_op && i == self.kill_word { self.killed = true; } // the cut hits the page while it is filled
        self.wr_until = self.ns + 120 + self.odd.wr_ns;
        self.wr_from = self.ns;
        Ok(())
    }
    fn guard(&self, a: u32) -> R<()> {
        if (0x2000..self.end()).contains(&a) || self.dbmode && (app_end()..0xF_0000).contains(&a) { Ok(()) } else { Err(format!("flash {:05x} touched: loader or saved data", a)) }
    }
    fn flash_ctl(&mut self, v: u32) -> R<()> {
        if self.ctlr & 0x80 != 0 { return Err("FLASH_CTLR written while locked".into()); }
        if self.flash_busy() { return Err("FLASH_CTLR written while busy".into()); }
        let slow = !self.hclk70() || self.actlr & 3 == 1; // RM 46.4.1: /1 to 60 MHz, /2 to 120 MHz
        let lock = (self.ctlr | v) & 0x8080;
        if v & 1 << 6 != 0 && self.ctlr & 2 != 0 {
            // STRT with PER
            if self.fill { return Err("erase in the middle of a page".into()); }
            if !slow { return Err("erase with the flash clock too fast".into()); }
            let n = self.erase_bytes() as u32;
            if self.f_addr < 0x0800_0000 { return Err("erase address outside 0x08000000".into()); }
            let a = (self.f_addr - 0x0800_0000) & !(n - 1);
            self.guard(a)?;
            for w in self.flash[a as usize..(a + n) as usize].chunks_mut(4) { w.copy_from_slice(&0xE339_E339u32.to_le_bytes()); }
            self.op(3_000_000); // DS Table 3-17, typical
            self.f_done = 1 << 5;
            self.erases += 1;
        }
        if v & 1 << 21 != 0 {
            // PGSTRT
            if v & 1 << 16 == 0 || self.ctlr & 0x8000 != 0 { return Err("page program without page mode or fast unlock".into()); }
            if !slow { return Err("program with the flash clock too fast".into()); }
            if self.ns < self.wr_until { return Err("page program before the last word was taken".into()); }
            if self.buf.iter().any(|w| w.is_none()) { return Err("page program with words missing".into()); }
            let a = self.buf_page as usize;
            self.guard(a as u32)?;
            self.f_addr = 0x0800_0000 + a as u32;
            for (k, w) in self.flash[a..a + 256].chunks_mut(4).enumerate() {
                let old = u32::from_le_bytes([w[0], w[1], w[2], w[3]]);
                let new = self.buf[k].unwrap();
                w.copy_from_slice(&if old == 0xE339_E339 { new } else { old & new }.to_le_bytes());
            }
            if self.weak_page == Some(a as u32) { self.flash[a + 77] ^= 4; }
            if self.dead_sector == Some(a as u32 / 0x2000) { self.flash[a + 9] ^= 0x10; }
            self.fill = false;
            self.op(1_500_000); // DS Table 3-17, typical
            self.f_done = 1 << 5;
            self.programs += 1;
        }
        self.ctlr = (v & !(1 << 6 | 1 << 21)) & !0x8080 | lock;
        Ok(())
    }

    /* ---- USB, host side ---- */
    pub fn debug_on(&self) -> bool { self.afio >> 24 & 7 != 4 }
    pub fn connected(&self) -> bool {
        self.cable && self.ctl & 0x3F == 0x38 && self.rcc[6] & 0x800 != 0 && self.rcc[1] & 1 << 23 != 0 && self.upll_ok() && self.afio >> 24 & 7 == 4
    }
    /// 480 Mbit/s: the device asks for it and the port can do it.
    pub fn high(&self) -> bool { self.base == 1 && !self.fs_port }
    fn upll_ok(&self) -> bool { self.rcc[0] & 1 << 20 != 0 && !self.hse_dead && self.ns >= self.upll_at && self.rcc[0] & 1 << 16 != 0 }
    pub fn bus_reset(&mut self) { self.bus_rst = true; self.dev_ad = 0xFF; } // 0xFF: the firmware must write 0
    pub fn usb_state(&self) -> String { format!("dev_ad {}, txc {:02x}, rxc {:02x}, bus_rst {}, flash busy {}, ctl {:02x}, erases {}", self.dev_ad, self.txc, self.rxc, self.bus_rst, self.flash_busy(), self.ctl, self.erases) }
    /// quick: as the chip (RM chapter 25), DONE holds its own side only: a SETUP comes in while the answer before it is not read yet.
    fn held(&self, pid: u8) -> bool {
        if !self.quick { return self.pending(); }
        self.bus_rst || if pid == IN { self.txc & 0x80 != 0 || self.rxc & 0x88 == 0x88 } else { self.rxc & 0x80 != 0 }
    }
    fn pending(&self) -> bool { (self.txc | self.rxc) & 0x80 != 0 || self.bus_rst }
    /// One token from the host. Ok(None) = NAK or no answer.
    pub fn token(&mut self, pid: u8, addr: u8, data1: bool, data: &[u8]) -> Result<Option<Vec<u8>>, &'static str> {
        if !self.connected() || self.high() && self.hs_bad || self.held(pid) || self.dev_ad != addr { return Ok(None); }
        if self.tx_en & 1 == 0 || self.rx_en & 1 == 0 || self.ep0_max != 64 { return Ok(None); }
        let at = self.ep0_dma.wrapping_sub(0x2010_0000) as usize;
        if pid == IN {
            match self.txc & 3 { 1 => return Err("STALL"), 2 => {} _ => return Ok(None) }
            if (self.txc & 4 != 0) != data1 { return Err("wrong data toggle"); }
            let d = self.shared[at..at + self.tx_len as usize].to_vec();
            self.txc |= 0x80;
            self.last_in = true;
            return Ok(Some(d));
        }
        if pid == OUT { match self.rxc & 3 { 1 => return Err("STALL"), 2 => {} _ => return Ok(None) } }
        self.shared[at..at + data.len()].copy_from_slice(data);
        self.rx_len = data.len() as u16;
        let matches = pid == SETUP || (self.rxc & 4 != 0) == data1;
        self.rxc = self.rxc & 0x07 | 0x80 | if pid == SETUP { 8 } else { 0 } | if matches { 0x10 } else { 0 };
        self.last_in = false;
        Ok(Some(vec![]))
    }

    /* ---- registers ---- */
    fn io_read(&mut self, a: u32, n: usize) -> R<u32> {
        Ok(match a {
            0x4002_5400 | 0x4002_5404 => self.fmc[(a as usize & 4) / 4],
            0x4002_2000 => self.actlr,
            0x4002_200C => 0x9000 | self.f_stat | if self.flash_busy() { 0 } else { self.f_done } | self.shows_busy() as u32 | (self.shows_wr() as u32) << 1,
            0x4002_2010 => self.ctlr,
            0x4002_202C => (self.dbmode as u32) << 28,
            0x4002_1000..=0x4002_1037 if n == 4 => {
                let i = (a - 0x4002_1000) as usize / 4;
                let mut v = self.rcc[i];
                if i == 0 {
                    v &= !(1 << 25 | 1 << 17 | 1 << 21);
                    v |= ((v >> 24 & 1 != 0 && self.ns >= self.pll_at && !self.odd.pll) as u32) << 25;
                    v |= ((v >> 16 & 1 != 0 && !self.hse_dead && self.ns >= self.hse_at) as u32) << 17;
                    v |= (self.upll_ok() as u32) << 21;
                }
                if i == 1 { v = v & !(3 << 2) | (v & 3) << 2; }
                if i == 10 { v = self.rstsckr; }
                v
            }
            0x4000_7000 => self.pwr,
            0x4002_3000 => { self.clocked(0x40, "CRC")?; self.crc }
            0x4003_0000..=0x4003_0FFF => { self.clocked(0x800, "USBHS")?; self.usb_read(a - 0x4003_0000, n)? }
            0xE000_E724 => self.wakeip1,
            0xE000_F008 => {
                if self.st_ctl & 1 == 0 { return Err("SysTick read while stopped".into()); }
                ((self.ns - self.st_base) / if self.hclk70() { 14 } else { 40 }) as u32
            }
            AFIO_PCFR1 => self.afio & !(7 << 24), // SW_CFG is write only
            0x4001_0004..=0x4001_0033 => self.afr[(a - 0x4001_0000) as usize / 4],
            0x4000_3000..=0x4000_300C => 0,
            0x4000_1C00 => ((self.ns >= self.us_free) as u32) << 7 | ((self.ns >= self.us_end) as u32) << 6,
            0x4000_1C04..=0x4000_1C10 => self.us[(a as usize & 15) / 4],
            _ => match Chip::gpio_at(a) {
                Some((p, 2)) => if p == 4 && self.cable { 4 } else { 0 },
                Some((p, r)) => self.gpio[p][r],
                None => return Err(format!("read of register {:08x} (not modelled)", a)),
            },
        })
    }
    fn io_write(&mut self, a: u32, v: u32, n: usize) -> R<()> {
        match a {
            0x4002_2000 => self.actlr = v,
            0x4002_2004 => match (self.key, v) {
                (0, 0x4567_0123) => self.key = 1,
                (1, 0xCDEF_89AB) => { self.key = 2; self.ctlr &= !0x80; }
                _ => return Err("wrong flash key: locked until the next reset".into()),
            },
            0x4002_2024 => match (self.mkey, v) {
                (0, 0x4567_0123) => self.mkey = 1,
                (1, 0xCDEF_89AB) => { self.mkey = 2; self.ctlr &= !0x8000; }
                _ => return Err("wrong fast-mode key".into()),
            },
            0x4002_200C => { self.f_stat &= !(v & 0x30); if v & 0x20 != 0 { self.f_done = 0; } }
            0x4002_2010 => return self.flash_ctl(v),
            0x4002_2014 => {
                if self.ctlr & 0x80 != 0 { return Err("FLASH_ADDR while locked".into()); }
                self.f_addr = v;
            }
            0x4002_1000..=0x4002_1037 if n == 4 => {
                let i = (a - 0x4002_1000) as usize / 4;
                let on = v & !self.rcc[i];
                if i == 0 {
                    if on & 1 << 24 != 0 { self.pll_at = self.ns + 200_000; }
                    if on & 1 << 16 != 0 { self.hse_at = self.ns + 2_000_000; }
                    if on & 1 << 20 != 0 {
                        if self.hse_dead || self.ns < self.hse_at || self.rcc[0] & 1 << 16 == 0 { return Err("USB PLL on before the crystal runs".into()); }
                        if self.rcc[13] & 0x1F0F != 0 { return Err("USB PLL source is not the 25 MHz crystal".into()); }
                        self.upll_at = self.ns + 200_000;
                    }
                }
                if i == 1 && v & 3 == 2 && (self.rcc[0] & 1 << 24 == 0 || self.ns < self.pll_at || self.rcc[2] >> 31 == 0) {
                    return Err("SYSCLK to a PLL that does not run".into());
                }
                if i == 2 && self.rcc[0] & 1 << 24 != 0 && (v ^ self.rcc[2]) & 0x7FFF_FFFF != 0 { return Err("PLL changed while it runs".into()); }
                if i == 10 { if v & 0x0100_0000 != 0 { self.rstsckr = 0; } return Ok(()); }
                if i == 1 && (v ^ self.rcc[1]) & 3 != 0 && self.st_ctl & 1 != 0 {
                    let c = (self.ns - self.st_base) / if self.hclk70() { 14 } else { 40 }; // the count goes on at the new rate
                    self.rcc[1] = v;
                    self.st_base = self.ns.wrapping_sub(c * if self.hclk70() { 14 } else { 40 });
                }
                self.rcc[i] = v;
            }
            0x4000_7000 => {
                if self.rcc[8] & 1 << 28 == 0 { return Err("PWR without its clock".into()); }
                self.pwr = v;
            }
            0x4002_3000 => {
                self.clocked(0x40, "CRC")?;
                self.crc ^= v;
                for _ in 0..32 { self.crc = if self.crc >> 31 != 0 { self.crc << 1 ^ 0x04C1_1DB7 } else { self.crc << 1 }; }
            }
            0x4002_3008 => { self.clocked(0x40, "CRC")?; if v & 1 != 0 { self.crc = 0xFFFF_FFFF; } }
            0x4003_0000..=0x4003_0FFF => { self.clocked(0x800, "USBHS")?; return self.usb_write(a - 0x4003_0000, v, n); }
            0x6000_0000 | 0x6008_0000 if self.odd.lcd != 0 => { if self.odd.lcd == 1 { self.hung = true } else { self.trap = true } }
            0x6000_0000 | 0x6008_0000 => {
                self.clocked(0x100, "FMC")?;
                if self.fmc[0] != 0x8000_1001 || self.fmc[1] & 0xFF0F != 0x0202 || self.bwtr != 0x0202 { return Err("display written before its bus is set".into()); }
                // D0 to D7, WRX, CSX, D/CX on alternate function 12, buffer on, reset released
                for (p, m) in [(3usize, 0xC0A3u32), (4, 0x0788)] { for b in 0..16 { if m >> b & 1 != 0 {
                    let (h, sh) = (b / 8, (b & 7) * 4);
                    if self.gpio[p][h] >> sh & 15 != 9 || self.afr[1 + p * 2 + h] >> sh & 15 != 12 { return Err(format!("display pin P{}{} not on its bus", (b'A' + p as u8) as char, b)); }
                } } }
                if self.gpio[5][1] >> 16 & 0xFF != 0x11 || self.gpio[5][3] >> 12 & 3 != 2 { return Err("display buffer off or display in reset".into()); }
                if n != 1 { return Err("display bus: one byte a write".into()); }
                let ns = self.ns;
                self.ns += 56; // 2 + 2 cycles of 14 ns
                return self.lcd.put(a & 1 << 19 != 0, v as u8, ns);
            }
            0x4002_5400 => { self.clocked(0x100, "FMC")?; self.fmc[0] = v; }
            0x4002_5404 => { self.clocked(0x100, "FMC")?; self.fmc[1] = v; }
            0x4002_5504 => { self.clocked(0x100, "FMC")?; self.bwtr = v; }
            0x4001_0004..=0x4001_0033 => { if self.rcc[7] & 1 == 0 { return Err("AFIO without its clock".into()); } self.afr[(a - 0x4001_0000) as usize / 4] = v; }
            // USART7, transmit only: 921600 baud at the clock of the moment, one byte in the shift register, one waiting
            0x4000_1C00..=0x4000_1C10 => {
                if self.rcc[8] >> 7 & 1 == 0 { return Err("USART7 without its clock".into()); }
                match a & 31 {
                    4 => {
                        if self.us[3] & 0x2008 != 0x2008 || self.gpio[1][0] >> 24 & 15 != 9 || self.afr[3] >> 24 & 15 != 14 { return Err("USART7 not set up or its pin not on it".into()); }
                        let want = if self.hclk70() { 76 } else { 27 };
                        if self.us[2] != want { return Err(format!("USART7 BRR {} at this clock, want {}", self.us[2], want)); }
                        if self.ns < self.us_free { return Err("USART7 byte lost: the last one still waits".into()); }
                        self.us_end = self.us_end.max(self.ns) + 10_850;
                        self.us_free = self.us_end - 10_850;
                        self.uart.push(v as u8 as char);
                    }
                    8 => self.us[2] = v,
                    12 => self.us[3] = v,
                    _ => return Err("USART7 register".into()),
                }
            }
            0x4000_3000 => match v {
                0x5555 => self.iw_key = true,
                0xAAAA => { self.iw_key = false; if self.iw_at != u64::MAX { self.iw_at = self.ns + self.iw_ns(); } }
                0xCCCC => self.iw_at = self.ns + self.iw_ns(),
                _ => return Err("IWDG key".into()),
            },
            0x4000_3004 | 0x4000_3008 => {
                if !self.iw_key { return Err("IWDG register locked".into()); }
                if a & 4 != 0 { self.iw_pr = v & 7 } else { self.iw_rl = v & 0xFFF }
            }
            0xE000_E048 => {
                if v != 0xBEEF_0080 { return Err(format!("PFIC_CFGR {:08x}", v)); }
                self.reset_req = true;
            }
            0xE000_F000 => {
                if v != 0 && v & 4 == 0 { return Err("SysTick not on HCLK".into()); }
                if v & 1 != 0 && self.st_ctl & 1 == 0 { self.st_base = self.ns; }
                self.st_ctl = v;
            }
            0xE000_F010 => {}
            AFIO_PCFR1 => {
                if self.rcc[7] & 1 == 0 { return Err("AFIO without its clock".into()); }
                if v >> 24 & 7 == 4 && !self.cable { return Err("debug port off with no USB cable".into()); }
                self.afio = v;
            }
            _ => {
                let Some((p, r)) = Chip::gpio_at(a) else { return Err(format!("write {:08x} to register {:08x} (not modelled)", v, a)) };
                if self.rcc[7] >> (p + 2) & 1 == 0 { return Err(format!("GPIO{} without its clock", (b'A' + p as u8) as char)); }
                if self.pwr & 0x1C00 != 0x1C00 { return Err("pin set before the I/O supply (VIO18)".into()); }
                if p == 5 && r == 4 && v & 1 << 13 != 0 { self.lcd.rst_at = self.ns; }
                if p == 5 && r == 5 && v & 1 << 13 != 0 { self.lcd.rst_at = u64::MAX; self.lcd.on = false; }
                match r { 4 => self.gpio[p][3] |= v & 0xFFFF, 5 => self.gpio[p][3] &= !v, _ => self.gpio[p][r] = v }
                for (sp, sn) in SAFE {
                    let m = self.gpio[sp][if sn < 8 { 0 } else { 1 }] >> ((sn & 7) * 4) & 3;
                    if m != 0 && self.gpio[sp][3] >> sn & 1 != 0 { return Err(format!("control pin {}{} driven high", sp, sn)); }
                }
            }
        }
        Ok(())
    }
    fn iw_ns(&self) -> u64 { (self.iw_rl as u64 + 1) * (4u64 << self.iw_pr) * 25_000 } // LSI 40 kHz typical
    fn clocked(&self, bit: u32, what: &str) -> R<()> { if self.rcc[6] & bit == 0 { Err(format!("{} without its clock", what)) } else { Ok(()) } }
    fn gpio_at(a: u32) -> Option<(usize, usize)> {
        let o = a.wrapping_sub(0x4001_0800);
        if o < 0x1800 && o & 0x3FF < 32 { Some((o as usize >> 10, (o as usize & 31) / 4)) } else { None }
    }
    fn usb_read(&mut self, o: u32, n: usize) -> R<u32> {
        Ok(match (o, n) {
            (0x00, 1) => self.ctl as u32,
            (0x03, 1) => self.dev_ad as u32,
            (0x08, 1) => self.bus_rst as u32 | if (self.txc | self.rxc) & 0x80 != 0 { 0x10 } else { 0 },
            (0x09, 1) => if self.last_in { 0x10 } else { 0 },
            (RX_LEN, 2) => self.rx_len as u32,
            (TX_CTRL, 1) => self.txc as u32,
            (RX_CTRL, 1) => self.rxc as u32,
            _ => return Err(format!("USBHS read +{:x} size {} (not modelled)", o, n)),
        })
    }
    fn usb_write(&mut self, o: u32, v: u32, n: usize) -> R<()> {
        match (o, n) {
            (0x00, 1) => {
                if v & 0x20 != 0 && !self.upll_ok() { return Err("USB device on before its PLL".into()); }
                if v & 0x20 != 0 && self.base > 1 { return Err("USB device on at low speed".into()); }
                self.ctl = v as u8;
            }
            (0x01, 1) => {
                if self.ctl & 0x20 != 0 { return Err("USB speed changed while the device is on".into()); }
                self.base = v as u8;
            }
            (0x02, 1) => self.int_en = v as u8,
            (0x03, 1) => self.dev_ad = v as u8,
            (0x08, 1) => if v & 1 != 0 { self.bus_rst = false; },
            (0x10, 2) => self.tx_en = v as u16,
            (0x12, 2) => self.rx_en = v as u16,
            (EP0_DMA, 4) => {
                if v & 3 != 0 || !(0x2010_0000..0x2018_0000).contains(&v) { return Err("EP0 buffer address".into()); }
                self.ep0_dma = v;
            }
            (EP0_MAX, 4) => self.ep0_max = v,
            (TX_LEN, 2) => self.tx_len = v as u16,
            (TX_CTRL, 1) => self.txc = v as u8,
            (RX_CTRL, 1) => self.rxc = v as u8,
            _ => return Err(format!("USBHS write +{:x} size {} (not modelled)", o, n)),
        }
        Ok(())
    }
}
