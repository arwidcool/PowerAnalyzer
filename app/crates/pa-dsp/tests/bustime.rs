//! Does a decoded message land on the current sample at which it happened? A load that switches on with the first edge of
//! each message, both read as the unit reads them: slots of 1.25 us (current, voltage) or 1 us (I V I I I V I I I I), the
//! lines once for two slots, `LAG` after the start of the first (firmware board_config.h, CFG_LOGIC_CC3_CNT).

use pa_dsp::logic::{spi::Setup, uart::Parity, uart::Shape, Config, Kind, Logic};
use pa_dsp::pair::logic_points;
use pa_dsp::Pairer;
use pa_proto::{encode_frame_logic, Decoder, Header};

const N: usize = 2048;
#[derive(Clone, Copy, PartialEq, Debug)]
enum Bus {
    Uart,
    I2c,
    Spi,
}

/// Levels as changes in time, us.
struct Wave(Vec<(f64, u8)>);
impl Wave {
    fn set(&mut self, t: f64, pin: u8, high: bool) {
        let now = self.0.last().unwrap().1;
        self.0.push((t, if high { now | 1 << pin } else { now & !(1 << pin) }));
    }
    fn at(&self, t: f64) -> u8 {
        self.0[self.0.partition_point(|x| x.0 <= t).max(1) - 1].1
    }
    /// One message that starts at `t`. Written from the protocols, not from the decoder.
    fn say(&mut self, bus: Bus, t: f64) {
        match bus {
            Bus::Uart => {
                let bit = 1e6 / 38400.0;
                for (k, b) in b"on\n".iter().enumerate() {
                    let t = t + k as f64 * 10.0 * bit;
                    self.set(t, 7, false);
                    for i in 0..8 {
                        self.set(t + (i + 1) as f64 * bit, 7, b >> i & 1 != 0);
                    }
                    self.set(t + 9.0 * bit, 7, true);
                }
            }
            Bus::I2c => {
                self.set(t, 4, false);
                self.set(t + 5.0, 5, false);
                let mut c = t + 5.0;
                for v in [0x48u32 << 1, 0x0F] {
                    for i in 0..9 {
                        self.set(c + 2.0, 4, i < 8 && v >> (7 - i) & 1 != 0);
                        self.set(c + 5.0, 5, true);
                        self.set(c + 10.0, 5, false);
                        c += 10.0;
                    }
                }
                self.set(c + 2.0, 4, false);
                self.set(c + 5.0, 5, true);
                self.set(c + 10.0, 4, true);
            }
            Bus::Spi => {
                self.set(t - 5.0, 0, false);
                for i in 0..16 {
                    let c = t + i as f64 * 10.0;
                    self.set(c, 3, 0x9F05u32 >> (15 - i) & 1 != 0);
                    self.set(c + 5.0, 1, true);
                    self.set(c + 10.0, 1, false);
                }
                self.set(t + 165.0, 0, true);
            }
        }
    }
}

/// For each message: start of its point less the true time in us, and its point less the first one with the load on.
/// `volts`: places of the voltage in `cycle` slots.
fn errors(bus: Bus, five: bool, volts: &[usize], cycle: usize, lag: f64, pauses: bool) -> Vec<(f64, i64)> {
    let slot = if five { 1.0 } else { 1.25 };
    let (mask, rest) = match bus {
        Bus::Uart => (0xC0, 0xC0),
        Bus::I2c => (0x30, 0x30),
        Bus::Spi => (0x0F, 0x01),
    };
    let starts: Vec<f64> = (0..180).map(|k| 700.0 + k as f64 * 1511.37).collect();
    let mut w = Wave(vec![(-1.0, rest)]);
    starts.iter().for_each(|t| w.say(bus, *t));
    let on = |t: f64| starts[..starts.partition_point(|s| *s <= t)].last().is_some_and(|s| t < s + 400.0);
    let (mut d, mut p, mut pts, mut log) = (Decoder::new(), Pairer::default(), Vec::new(), Logic::new(400_000.0, 1 << 20));
    log.set(match bus {
        Bus::Uart => Config::Uart { tx: Some(6), rx: Some(7), baud: 38400.0, frame: Shape { bits: 8, parity: Parity::None, stop: 1, inverted: false } },
        Bus::I2c => Config::I2c { sda: 4, scl: 5 },
        Bus::Spi => Config::Spi { cs: Some(0), sck: 1, miso: None, mosi: Some(3), set: Setup { mode: 0, msb: true, cs_high: false } },
    });
    let mut t = 0.0;
    for seq in 0..((starts.last().unwrap() + 2000.0) / (N as f64 * slot)).ceil() as usize {
        let (mut codes, mut flags, mut lines) = (vec![], vec![], vec![]);
        for k in 0..N {
            let i = seq * N + k;
            // The clock runs on for whole us before a sample: bits 7, 6 and 3.
            let ran = if pauses && five && i % 5003 == 5002 { 5u8 } else { 0 };
            t += ran as f64;
            if k % 2 == 0 {
                lines.push(w.at(t + lag) & mask);
            }
            let volt = if five { volts.contains(&(i as usize % cycle)) } else { i % 2 == 1 };
            codes.push(if volt { 13_000 } else if on(t) { 30_000 } else { 2_000 });
            flags.push(if volt { 3 } else { 2 } | (ran & 6) << 5 | (ran & 1) << 3);
            t += slot;
        }
        let h = Header { seq: seq as u32, first: (seq * N) as u32, sps: if five { 1_000_000 } else { 800_000 }, ..Default::default() };
        d.feed(&encode_frame_logic(&h, &codes, &flags, mask, &lines));
        let f = d.next_frame().unwrap();
        // As pa-wasm logic.rs feeds them.
        for (q, b) in logic_points(&f, p.data_time(&f.hdr)) {
            if q as i64 > log.track.end() {
                let from = log.track.end();
                log.track.push_none(from, q as i64 - from);
            }
            log.track.push(q as i64, mask, &[b]);
        }
        p.push_frame(&f, &mut pts);
    }
    p.flush(&mut pts);
    log.advance();
    let first = |e: &&pa_dsp::logic::Event| match bus {
        Bus::Uart => e.kind == Kind::Data && e.val == b'o' as u16,
        Bus::I2c => e.kind == Kind::Start,
        Bus::Spi => e.kind == Kind::Data && e.val == 0x9F,
    };
    let ev: Vec<i64> = log.events(-1e9, 1e12).filter(first).map(|e| (e.t0 - 1e-6).ceil() as i64).collect();
    let mut o = Vec::new();
    for s in &starts {
        let load = pts.iter().find(|x| x.t as f64 * 2.5 > s - 10.0 && x.ok && x.amps > 0.5).unwrap().t as i64;
        // A pause inside the first byte costs that message, never moves it.
        if let Some(e) = ev.iter().find(|e| (**e as f64 * 2.5 - s).abs() < 60.0) {
            o.push((*e as f64 * 2.5 - s, e - load));
        }
    }
    o
}

#[test]
fn messages_land_on_the_sample_of_the_load_they_switch() {
    // 1 us: every 4 us five times and every 6 us five times, as the unit sends it, and 4 and 6 in turns in older recordings.
    for (five, volts, cycle, lag) in [(true, &[1, 5, 9, 13, 17, 21, 27, 33, 39, 45][..], 50, 0.77), (true, &[1, 5][..], 10, 0.77), (false, &[][..], 1, 0.98)] {
        for bus in [Bus::Uart, Bus::I2c, Bus::Spi] {
            for pauses in [false, true] {
                let e = errors(bus, five, volts, cycle, lag, pauses);
                let (lo, hi) = e.iter().fold((9e9f64, -9e9f64), |(a, b), x| (a.min(x.0), b.max(x.0)));
                let (a, b) = (e.iter().map(|x| x.1).min().unwrap(), e.iter().map(|x| x.1).max().unwrap());
                println!("{bus:?} {} pauses {pauses}: {} of 180, {lo:.2} to {hi:.2} us, {a} to {b} samples from the load", if five { "1 us" } else { "1.25 us" }, e.len());
                assert!(e.len() >= if pauses { 160 } else { 180 }, "{bus:?} {}", e.len());
                assert!(lo > -2.6 && hi < 2.6 && a >= -1 && b <= 1, "{bus:?} {five} {pauses}: {lo} {hi} us, {a} {b}");
            }
        }
    }
}
