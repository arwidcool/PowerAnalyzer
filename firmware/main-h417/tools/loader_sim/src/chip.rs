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
    ctlr: u32, f_stat: u32, actlr: u32, key: u8, mkey: u8, busy_until: u64, wr_until: u64, f_addr: u32,
    buf: Vec<Option<u32>>, buf_page: u32, pub weak_page: Option<u32>, pub erases: u32, pub programs: u32,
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
            cable: false, hse_dead: false, fs_port: false, hs_bad: false, rng: Rng(seed | 1), reset_req: false, rstsckr: 0, wakeip1: 0, ctlr: 0, f_stat: 0, actlr: 0,
            key: 0, mkey: 0, busy_until: 0, wr_until: 0, f_addr: 0, buf: vec![None; 64], buf_page: 0, weak_page: None, erases: 0, programs: 0,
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
    pub fn tick(&mut self) { self.ns += if self.hclk70() { 14 } else { 40 }; }
    pub fn flash_busy(&self) -> bool { self.ns < self.busy_until }
    /// What the firmware must find when the loader starts it.
    pub fn check_handover(&self) -> R<()> {
        if self.rcc[0] & 0x0100_0000 != 0 || self.rcc[1] & 3 != 0 { return Err("PLL on at the jump".into()); }
        if self.ctl != 7 || self.ctlr != 0x8080 || self.st_ctl != 0 || self.actlr != 0 || self.rcc[6] & 0x840 != 0 || self.afio != 0 {
            return Err("USB, flash, CRC or SysTick not as after reset at the jump".into());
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
        self.wr_until = self.ns + 120;
        Ok(())
    }
    fn guard(&self, a: u32) -> R<()> {
        if (0x2000..self.end()).contains(&a) { Ok(()) } else { Err(format!("flash {:05x} touched: loader or saved data", a)) }
    }
    fn flash_ctl(&mut self, v: u32) -> R<()> {
        if self.ctlr & 0x80 != 0 { return Err("FLASH_CTLR written while locked".into()); }
        if self.flash_busy() { return Err("FLASH_CTLR written while busy".into()); }
        let slow = !self.hclk70() || self.actlr & 3 == 1; // RM 46.4.1: /1 to 60 MHz, /2 to 120 MHz
        let lock = (self.ctlr | v) & 0x8080;
        if v & 1 << 6 != 0 && self.ctlr & 2 != 0 {
            // STRT with PER
            if !slow { return Err("erase with the flash clock too fast".into()); }
            let n = self.erase_bytes() as u32;
            if self.f_addr < 0x0800_0000 { return Err("erase address outside 0x08000000".into()); }
            let a = (self.f_addr - 0x0800_0000) & !(n - 1);
            self.guard(a)?;
            for w in self.flash[a as usize..(a + n) as usize].chunks_mut(4) { w.copy_from_slice(&0xE339_E339u32.to_le_bytes()); }
            self.busy_until = self.ns + 3_000_000;
            self.f_stat |= 1 << 5;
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
            self.busy_until = self.ns + 400_000;
            self.f_stat |= 1 << 5;
            self.programs += 1;
        }
        self.ctlr = (v & !(1 << 6 | 1 << 21)) & !0x8080 | lock;
        Ok(())
    }

    /* ---- USB, host side ---- */
    pub fn connected(&self) -> bool {
        self.cable && self.ctl & 0x3F == 0x38 && self.rcc[6] & 0x800 != 0 && self.rcc[1] & 1 << 23 != 0 && self.upll_ok() && self.afio >> 24 & 7 == 4
    }
    /// 480 Mbit/s: the device asks for it and the port can do it.
    pub fn high(&self) -> bool { self.base == 1 && !self.fs_port }
    fn upll_ok(&self) -> bool { self.rcc[0] & 1 << 20 != 0 && !self.hse_dead && self.ns >= self.upll_at && self.rcc[0] & 1 << 16 != 0 }
    pub fn bus_reset(&mut self) { self.bus_rst = true; self.dev_ad = 0xFF; } // 0xFF: the firmware must write 0
    fn pending(&self) -> bool { (self.txc | self.rxc) & 0x80 != 0 || self.bus_rst }
    /// One token from the host. Ok(None) = NAK or no answer.
    pub fn token(&mut self, pid: u8, addr: u8, data1: bool, data: &[u8]) -> Result<Option<Vec<u8>>, &'static str> {
        if !self.connected() || self.high() && self.hs_bad || self.pending() || self.dev_ad != addr { return Ok(None); }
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
            0x4002_2000 => self.actlr,
            0x4002_200C => self.f_stat | self.flash_busy() as u32 | ((self.ns < self.wr_until) as u32) << 1,
            0x4002_2010 => self.ctlr,
            0x4002_202C => (self.dbmode as u32) << 28,
            0x4002_1000..=0x4002_1037 if n == 4 => {
                let i = (a - 0x4002_1000) as usize / 4;
                let mut v = self.rcc[i];
                if i == 0 {
                    v &= !(1 << 25 | 1 << 17 | 1 << 21);
                    v |= ((v >> 24 & 1 != 0 && self.ns >= self.pll_at) as u32) << 25;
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
            0x4002_200C => self.f_stat &= !(v & 0x30),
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
                match r { 4 => self.gpio[p][3] |= v & 0xFFFF, 5 => self.gpio[p][3] &= !v, _ => self.gpio[p][r] = v }
                for (sp, sn) in SAFE {
                    let m = self.gpio[sp][if sn < 8 { 0 } else { 1 }] >> ((sn & 7) * 4) & 3;
                    if m != 0 && self.gpio[sp][3] >> sn & 1 != 0 { return Err(format!("control pin {}{} driven high", sp, sn)); }
                }
            }
        }
        Ok(())
    }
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
