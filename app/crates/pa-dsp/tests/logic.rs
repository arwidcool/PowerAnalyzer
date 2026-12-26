//! The logic decoders against drawn waveforms. The generator knows nothing of the decoder: it moves the pins at real
//! times in seconds as the protocol says, then the levels are read at the sample times.

use pa_dsp::logic::{spi::Setup, uart::Parity, uart::Shape, Config, Event, Kind, Logic, *};

const SPS: f64 = 400_000.0;

/// Pins moved at times in seconds.
struct Wave {
    t: f64,
    now: u8,
    log: Vec<(f64, u8)>,
}
impl Wave {
    fn new(rest: u8) -> Wave {
        Wave { t: 0.0, now: rest, log: vec![(-1.0, rest)] }
    }
    fn pin(&mut self, p: u8, high: bool) {
        self.now = if high { self.now | 1 << p } else { self.now & !(1 << p) };
        self.log.push((self.t, self.now));
    }
    fn wait(&mut self, s: f64) {
        self.t += s;
    }
    /// Levels at the sample times, the first one `phase` samples after zero.
    fn sample(&self, sps: f64, phase: f64) -> Vec<u8> {
        let n = (self.t * sps) as usize;
        let mut k = 0;
        (0..n)
            .map(|i| {
                let t = (i as f64 + phase) / sps;
                while k + 1 < self.log.len() && self.log[k + 1].0 <= t {
                    k += 1;
                }
                self.log[k].1
            })
            .collect()
    }

    fn uart(&mut self, p: u8, baud: f64, bits: u32, par: char, stop: u32, inv: bool, v: u8) {
        let bit = 1.0 / baud;
        let send = |w: &mut Wave, one: bool| {
            w.pin(p, one != inv);
            w.wait(bit);
        };
        send(self, false);
        let mut ones = 0;
        for i in 0..bits {
            let b = v & (1 << i) != 0;
            ones += b as u32;
            send(self, b);
        }
        match par {
            'E' => send(self, ones % 2 == 1),
            'O' => send(self, ones % 2 == 0),
            _ => {}
        }
        for _ in 0..stop {
            send(self, true);
        }
    }

    // I2C: SDA on pin `d`, SCL on pin `c`, `h` half a clock.
    fn i2c_start(&mut self, d: u8, c: u8, h: f64) {
        self.pin(d, true);
        self.wait(h / 2.0);
        self.pin(c, true);
        self.wait(h);
        self.pin(d, false);
        self.wait(h);
        self.pin(c, false);
        self.wait(h / 2.0);
    }
    fn i2c_bit(&mut self, d: u8, c: u8, h: f64, one: bool) {
        self.pin(d, one);
        self.wait(h / 2.0);
        self.pin(c, true);
        self.wait(h);
        self.pin(c, false);
        self.wait(h / 2.0);
    }
    fn i2c_byte(&mut self, d: u8, c: u8, h: f64, v: u8, ack: bool) {
        for i in (0..8).rev() {
            self.i2c_bit(d, c, h, v >> i & 1 == 1);
        }
        self.i2c_bit(d, c, h, !ack);
    }
    fn i2c_stop(&mut self, d: u8, c: u8, h: f64) {
        self.pin(d, false);
        self.wait(h / 2.0);
        self.pin(c, true);
        self.wait(h);
        self.pin(d, true);
        self.wait(h);
    }

    /// SPI on D0 CS, D1 SCK, D2 MISO, D3 MOSI. Data moves half a clock before the edge it is read at.
    fn spi(&mut self, hz: f64, mode: u8, msb: bool, out: &[u8], back: &[u8]) {
        let h = 0.5 / hz;
        let idle = mode >= 2;
        for (o, b) in out.iter().zip(back) {
            for i in 0..8 {
                let k = if msb { 7 - i } else { i };
                if mode % 2 == 1 {
                    self.pin(1, !idle);
                }
                self.pin(3, o >> k & 1 == 1);
                self.pin(2, b >> k & 1 == 1);
                self.wait(h);
                self.pin(1, if mode % 2 == 1 { idle } else { !idle });
                self.wait(h);
                if mode % 2 == 0 {
                    self.pin(1, idle);
                }
            }
        }
    }
}

struct Rand(u64);
impl Rand {
    fn next(&mut self) -> u64 {
        self.0 ^= self.0 << 13;
        self.0 ^= self.0 >> 7;
        self.0 ^= self.0 << 17;
        self.0
    }
    fn below(&mut self, n: u64) -> u64 {
        self.next() % n
    }
}

const PLAIN: Shape = Shape { bits: 8, parity: Parity::None, stop: 1, inverted: false };
fn uart(baud: f64, frame: Shape) -> Config {
    Config::Uart { tx: Some(6), rx: None, baud, frame }
}
const I2C: Config = Config::I2c { sda: 4, scl: 5 };
fn spi(cs: bool, mode: u8, msb: bool) -> Config {
    Config::Spi { cs: cs.then_some(0), sck: 1, miso: Some(2), mosi: Some(3), set: Setup { mode, msb, cs_high: false } }
}
fn all(l: &Logic) -> Vec<Event> {
    l.events(-1e12, 1e12).copied().collect()
}
/// The samples in uneven pieces, as the frames come.
fn run(cfg: Config, s: &[u8]) -> Logic {
    let mut l = Logic::new(SPS, 1 << 22);
    l.set(cfg);
    let mut r = Rand(77);
    let mut i = 0;
    while i < s.len() {
        let n = (1 + r.below(3000) as usize).min(s.len() - i);
        l.track.push(i as i64, 0xFF, &s[i..i + n]);
        l.advance();
        i += n;
    }
    l
}
fn data(l: &Logic, lane: u8) -> Vec<u8> {
    all(l).iter().filter(|e| e.kind == Kind::Data && e.lane == lane).map(|e| e.val as u8).collect()
}
fn errors(l: &Logic) -> usize {
    all(l).iter().filter(|e| e.err & ERRORS != 0).count()
}
fn text(n: usize, seed: u64) -> Vec<u8> {
    let mut r = Rand(seed);
    (0..n).map(|_| r.below(256) as u8).collect()
}
fn uart_wave(baud: f64, b: &[u8], bits: u32, par: char, stop: u32, inv: bool, idle: f64) -> Wave {
    let mut w = Wave::new(if inv { 0 } else { 1 << 6 });
    w.wait(20.0 / baud);
    for (i, v) in b.iter().enumerate() {
        w.uart(6, baud, bits, par, stop, inv, *v);
        // Some bytes back to back, some with a pause.
        if i % 5 == 4 {
            w.wait(idle);
        }
    }
    w.wait(20.0 / baud);
    w
}

#[test]
fn uart_speeds_and_phases() {
    let b = text(300, 5);
    for baud in [300.0, 1200.0, 9600.0, 19200.0, 38400.0, 57600.0] {
        for phase in [0.0, 0.1, 0.37, 0.5, 0.83, 0.99] {
            let w = uart_wave(baud, &b, 8, 'N', 1, false, 3.3 / baud);
            let l = run(uart(baud, PLAIN), &w.sample(SPS, phase));
            assert_eq!(data(&l, 0), b, "{baud} phase {phase}");
            assert_eq!(errors(&l), 0);
        }
    }
}

#[test]
fn uart_115200_at_three_samples_a_bit() {
    // 3.47 samples a bit: the console of most boards. Senders within 1 %, bytes back to back and apart, every phase.
    let b = text(600, 11);
    for f in [0.99, 1.0, 1.01] {
        for idle in [0.0, 0.4, 3.3] {
            for phase in [0.0, 0.17, 0.33, 0.5, 0.71, 0.93] {
                let w = uart_wave(115200.0 * f, &b, 8, 'N', 1, false, idle / 115200.0);
                let l = run(uart(115200.0, PLAIN), &w.sample(SPS, phase));
                assert_eq!((data(&l, 0), errors(&l)), (b.clone(), 0), "{f} idle {idle} phase {phase}");
            }
        }
    }
}

#[test]
fn uart_sender_two_percent_off() {
    let b = text(300, 6);
    for f in [0.98, 1.02] {
        let l = run(uart(9600.0, PLAIN), &uart_wave(9600.0 * f, &b, 8, 'N', 1, false, 1e-3).sample(SPS, 0.4));
        assert_eq!((data(&l, 0), errors(&l)), (b.clone(), 0), "{f}");
    }
}

#[test]
fn uart_shapes() {
    let b: Vec<u8> = text(200, 7);
    for (bits, m) in [(7u32, 0x7Fu8), (8, 0xFF)] {
        let b: Vec<u8> = b.iter().map(|v| v & m).collect();
        for (c, parity) in [('N', Parity::None), ('E', Parity::Even), ('O', Parity::Odd)] {
            for stop in [1, 2] {
                for inverted in [false, true] {
                    let w = uart_wave(19200.0, &b, bits, c, stop, inverted, 2e-4);
                    let l = run(uart(19200.0, Shape { bits, parity, stop, inverted }), &w.sample(SPS, 0.2));
                    assert_eq!((data(&l, 0), errors(&l)), (b.clone(), 0), "{bits}{c}{stop} {inverted}");
                }
            }
        }
    }
}

#[test]
fn uart_byte_times() {
    let mut w = Wave::new(1 << 6);
    w.wait(0.01);
    w.uart(6, 9600.0, 8, 'N', 1, false, 0x55);
    w.wait(0.01);
    let e = all(&run(uart(9600.0, PLAIN), &w.sample(SPS, 0.0)));
    assert_eq!(e.len(), 1);
    assert!((e[0].t0 - 4000.0).abs() <= 1.0, "{e:?}");
    assert!((e[0].t1 - 4000.0 - 10.0 * SPS / 9600.0).abs() <= 1.0, "{e:?}");
}

#[test]
fn uart_wrong_settings_are_errors() {
    let b = text(400, 8);
    // Twice too fast, twice too slow, wrong parity.
    let s = uart_wave(9600.0, &b, 8, 'N', 1, false, 1e-3).sample(SPS, 0.3);
    for baud in [4800.0, 19200.0] {
        let l = run(uart(baud, PLAIN), &s);
        let (n, bad) = (all(&l).len(), errors(&l));
        assert!(bad * 5 > n, "{baud}: {bad} of {n}");
    }
    let s = uart_wave(9600.0, &b, 8, 'E', 1, false, 1e-3).sample(SPS, 0.3);
    let l = run(uart(9600.0, Shape { parity: Parity::Odd, ..PLAIN }), &s);
    let e = all(&l);
    assert_eq!(e.len(), b.len());
    assert!(e.iter().all(|e| e.err == E_PARITY));
    // The wrong polarity.
    let l = run(uart(9600.0, Shape { inverted: true, ..PLAIN }), &s);
    assert!(errors(&l) * 5 > all(&l).len());
}

#[test]
fn uart_one_bad_stop_bit_and_break() {
    let mut w = Wave::new(1 << 6);
    w.wait(0.01);
    w.uart(6, 9600.0, 8, 'N', 1, false, b'A');
    w.uart(6, 9600.0, 8, 'N', 0, false, b'B');
    w.pin(6, false);
    w.wait(1.0 / 9600.0);
    w.pin(6, true);
    w.wait(0.01);
    w.uart(6, 9600.0, 8, 'N', 1, false, b'C');
    w.wait(0.01);
    w.pin(6, false);
    w.wait(0.02);
    w.pin(6, true);
    w.wait(0.01);
    let e: Vec<_> = all(&run(uart(9600.0, PLAIN), &w.sample(SPS, 0.6))).iter().map(|e| (e.kind, e.val as u8, e.err)).collect();
    assert_eq!(e, [(Kind::Data, b'A', 0), (Kind::Data, b'B', E_FRAME), (Kind::Data, b'C', 0), (Kind::Break, 0, E_FRAME)]);
}

#[test]
fn uart_single_sample_glitches() {
    let b = text(300, 9);
    let mut s = uart_wave(9600.0, &b, 8, 'N', 1, false, 1e-3).sample(SPS, 0.3);
    let mut r = Rand(3);
    let mut n = 0;
    let mut i = 50;
    while i + 50 < s.len() {
        // Away from the edges: a flip next to an edge moves the edge, it is no glitch.
        if (i - 3..i + 4).all(|k| s[k] == s[i]) {
            s[i] ^= 1 << 6;
            n += 1;
        }
        i += 60 + r.below(200) as usize;
    }
    let l = run(uart(9600.0, PLAIN), &s);
    assert_eq!((data(&l, 0), errors(&l), l.glitches()), (b, 0, n));
    assert!(n > 500, "{n}");
}

#[test]
fn uart_start_inside_a_frame() {
    // Back to back text, cut at every place inside the first bytes. No byte that was not sent may show.
    let b: Vec<u8> = b"The quick brown fox jumps over the lazy dog. 0123456789\r\n".repeat(4);
    let mut w = Wave::new(1 << 6);
    for v in &b {
        w.uart(6, 19200.0, 8, 'N', 1, false, *v);
    }
    w.wait(0.002);
    let s = w.sample(SPS, 0.3);
    let mut late = 0;
    for cut in 0..420 {
        let l = run(uart(19200.0, PLAIN), &s[cut..]);
        let got = data(&l, 0);
        assert!(b.ends_with(&got), "cut {cut}: {:?}", String::from_utf8_lossy(&got));
        late = late.max(b.len() - got.len());
        assert_eq!(errors(&l), 0, "cut {cut}");
    }
    assert!(late <= 60, "{late} bytes left out");
}

#[test]
fn uart_lost_samples() {
    let b = b"0123456789ABCDEF".repeat(10);
    let mut w = Wave::new(1 << 6);
    w.wait(0.01);
    for v in &b {
        w.uart(6, 9600.0, 8, 'N', 1, false, *v);
        w.wait(0.0015);
    }
    let s = w.sample(SPS, 0.3);
    let byte = (10.0 / 9600.0 + 0.0015) * SPS;
    let at = |k: f64| (0.01 * SPS + k * byte) as usize;
    let mut l = Logic::new(SPS, 1 << 20);
    l.set(uart(9600.0, PLAIN));
    // From the middle of byte 20 to the middle of byte 23.
    let (c0, c1) = (at(20.2), at(23.2));
    l.track.push(0, 0xFF, &s[..c0]);
    l.advance();
    l.track.push(c1 as i64, 0xFF, &s[c1..]);
    l.advance();
    let e = all(&l);
    let cut: Vec<_> = e.iter().filter(|e| e.err & E_CUT != 0).collect();
    assert_eq!(cut.len(), 1);
    assert_eq!((cut[0].kind, cut[0].t1), (Kind::Fault, c0 as f64));
    assert!(e.iter().all(|e| e.t1 <= c0 as f64 || e.t0 >= c1 as f64), "nothing is read across the hole");
    let got = data(&l, 0);
    assert_eq!(&got[..20], &b[..20]);
    assert!(b[20..].ends_with(&got[20..]) && got.len() >= 154, "{}", got.len());
}

#[test]
fn uart_auto_speed() {
    let b = b"sleep 1000\r\nwake\r\nadc=2048 t=21.5\r\n".repeat(6);
    for baud in [300.0, 1200.0, 2400.0, 4800.0, 9600.0, 14400.0, 19200.0, 38400.0, 57600.0, 115200.0] {
        for phase in [0.0, 0.45, 0.8] {
            let s = uart_wave(baud, &b, 8, 'N', 1, false, 7.7 / baud).sample(SPS, phase);
            let l = run(uart(0.0, PLAIN), &s);
            assert_eq!(l.speed(), baud, "phase {phase}");
            assert_eq!((data(&l, 0), errors(&l)), (b.clone(), 0), "{baud}");
        }
    }
    // Not a usual speed.
    let l = run(uart(0.0, PLAIN), &uart_wave(12_345.0, &b, 8, 'N', 1, false, 1e-3).sample(SPS, 0.1));
    assert!((l.speed() / 12_345.0 - 1.0).abs() < 0.01, "{}", l.speed());
    assert_eq!((data(&l, 0), errors(&l)), (b.clone(), 0));
    // The speed changes on the way: found again.
    let mut s = uart_wave(9600.0, &b, 8, 'N', 1, false, 1e-3).sample(SPS, 0.1);
    s.extend(uart_wave(38400.0, &b.repeat(8), 8, 'N', 1, false, 1e-3).sample(SPS, 0.1));
    let l = run(uart(0.0, PLAIN), &s);
    assert_eq!(l.speed(), 38400.0);
    // No pulses, no speed.
    let l = run(uart(0.0, PLAIN), &[0xFF; 100_000]);
    assert_eq!((l.speed(), all(&l).len()), (0.0, 0));
}

#[test]
fn uart_random_bytes_auto_speed() {
    let b = text(500, 12);
    for baud in [9600.0, 19200.0, 57600.0] {
        let l = run(uart(0.0, PLAIN), &uart_wave(baud, &b, 8, 'N', 1, false, 9.1 / baud).sample(SPS, 0.6));
        assert_eq!((l.speed(), errors(&l)), (baud, 0));
        assert_eq!(data(&l, 0), b);
    }
}

#[test]
fn uart_long_idle() {
    let mut w = Wave::new(1 << 6);
    w.wait(30.0);
    w.uart(6, 9600.0, 8, 'N', 1, false, b'x');
    w.wait(30.0);
    w.uart(6, 9600.0, 8, 'N', 1, false, b'y');
    w.wait(0.1);
    let l = run(uart(9600.0, PLAIN), &w.sample(SPS, 0.5));
    assert_eq!((data(&l, 0), errors(&l)), (b"xy".to_vec(), 0));
}

/// Write 2 bytes, repeated start, read 3 bytes.
fn i2c_wave(hz: f64) -> Wave {
    let (d, c, h) = (4, 5, 0.5 / hz);
    let mut w = Wave::new(1 << d | 1 << c);
    w.wait(20.0 / hz);
    w.i2c_start(d, c, h);
    w.i2c_byte(d, c, h, 0x50 << 1, true);
    w.i2c_byte(d, c, h, 0x12, true);
    w.i2c_byte(d, c, h, 0xA5, true);
    w.i2c_start(d, c, h);
    w.i2c_byte(d, c, h, 0x50 << 1 | 1, true);
    w.i2c_byte(d, c, h, 0x00, true);
    w.i2c_byte(d, c, h, 0xFF, true);
    w.i2c_byte(d, c, h, 0x3C, false);
    w.i2c_stop(d, c, h);
    w.wait(20.0 / hz);
    w
}
const I2C_WANT: [(Kind, u16, u8); 10] = [
    (Kind::Start, 0, 0),
    (Kind::AddrWrite, 0x50, 0),
    (Kind::Data, 0x12, 0),
    (Kind::Data, 0xA5, 0),
    (Kind::Restart, 0, 0),
    (Kind::AddrRead, 0x50, 0),
    (Kind::Data, 0x00, 0),
    (Kind::Data, 0xFF, 0),
    (Kind::Data, 0x3C, N_LAST),
    (Kind::Stop, 0, 0),
];
fn short(l: &Logic) -> Vec<(Kind, u16, u8)> {
    all(l).iter().map(|e| (e.kind, e.val, e.err)).collect()
}

#[test]
fn i2c_speeds_phases_and_repeated_start() {
    for hz in [10_000.0, 50_000.0, 100_000.0] {
        for phase in [0.0, 0.2, 0.45, 0.7, 0.95] {
            let l = run(I2C, &i2c_wave(hz).sample(SPS, phase));
            assert_eq!(short(&l), I2C_WANT, "{hz} phase {phase}");
            assert!((l.clock() / hz - 1.0).abs() < 0.05, "{} for {hz}", l.clock());
        }
    }
}

#[test]
fn i2c_no_answer_and_glitches() {
    let (d, c, h) = (4, 5, 0.5 / 20_000.0);
    let mut w = Wave::new(0x30);
    for _ in 0..30 {
        w.wait(1e-3);
        w.i2c_start(d, c, h);
        w.i2c_byte(d, c, h, 0x3C << 1, false);
        w.i2c_stop(d, c, h);
    }
    w.wait(1e-3);
    let mut s = w.sample(SPS, 0.3);
    let one = [(Kind::Start, 0, 0), (Kind::AddrWrite, 0x3C, E_NACK), (Kind::Stop, 0, 0)];
    assert_eq!(short(&run(I2C, &s)), one.repeat(30));
    let mut n = 0;
    for i in (3000..s.len() - 9).step_by(97) {
        if (i - 3..i + 4).all(|k| s[k] == s[i]) {
            s[i] ^= if i % 2 == 0 { 1 << d } else { 1 << c };
            n += 1;
        }
    }
    let l = run(I2C, &s);
    assert_eq!(short(&l), one.repeat(30));
    assert_eq!(l.glitches(), n);
    assert!(n > 100);
}

#[test]
fn i2c_start_in_the_middle_and_lost_samples() {
    let mut w = i2c_wave(50_000.0);
    let one = w.t;
    let again = i2c_wave(50_000.0);
    w.log.extend(again.log[1..].iter().map(|(t, v)| (t + one, *v)));
    w.t += again.t;
    let s = w.sample(SPS, 0.3);
    let n1 = (one * SPS) as usize;
    // Every start inside the first transfer: only what comes after a start that was seen.
    for cut in (0..n1).step_by(3) {
        let mut got = short(&run(I2C, &s[cut..]));
        // A repeated start is the first one when the start before it was not seen.
        if got[0].0 == Kind::Start && got[1].0 == Kind::AddrRead {
            got[0].0 = Kind::Restart;
        }
        let want = [I2C_WANT, I2C_WANT].concat();
        assert!(got.len() >= 10 && want.ends_with(&got), "cut {cut} {got:?}");
    }
    let mut l = Logic::new(SPS, 1 << 20);
    l.set(I2C);
    let (a, b) = (n1 / 2, n1 / 2 + 60);
    l.track.push(0, 0xFF, &s[..a]);
    l.track.push(b as i64, 0xFF, &s[b..]);
    l.advance();
    let e = all(&l);
    assert_eq!(e.iter().filter(|e| e.err & E_CUT != 0).count(), 1);
    assert!(e.iter().all(|e| e.t1 <= a as f64 || e.t0 >= b as f64));
    assert!(short(&l).ends_with(&I2C_WANT));
}

#[test]
fn i2c_wrong_pins_give_no_data() {
    // SDA and SCL swapped: no whole byte without an error.
    let l = run(Config::I2c { sda: 5, scl: 4 }, &i2c_wave(50_000.0).sample(SPS, 0.3));
    let good = all(&l).iter().filter(|e| matches!(e.kind, Kind::Data | Kind::AddrRead | Kind::AddrWrite) && e.err == 0).count();
    assert_eq!(good, 0, "{:?}", short(&l));
}

fn spi_wave(hz: f64, mode: u8, msb: bool, cs: bool) -> (Wave, Vec<u8>, Vec<u8>) {
    let (o, b) = (text(240, 21), text(240, 22));
    let mut w = Wave::new(if mode >= 2 { 3 } else { 1 });
    for (o, b) in o.chunks(4).zip(b.chunks(4)) {
        w.wait(12.0 / hz);
        if cs {
            w.pin(0, false);
        }
        w.wait(1.0 / hz);
        w.spi(hz, mode, msb, o, b);
        w.wait(1.0 / hz);
        w.pin(0, true);
    }
    w.wait(12.0 / hz);
    (w, o, b)
}

#[test]
fn spi_modes_orders_speeds() {
    for hz in [5_000.0, 40_000.0, 100_000.0] {
        for mode in 0..4 {
            for msb in [true, false] {
                let (w, o, b) = spi_wave(hz, mode, msb, true);
                for phase in [0.05, 0.4, 0.8] {
                    let l = run(spi(true, mode, msb), &w.sample(SPS, phase));
                    assert_eq!(errors(&l), 0, "{hz} mode {mode} phase {phase}");
                    assert_eq!((data(&l, 0), data(&l, 1)), (o.clone(), b.clone()), "{hz} mode {mode} phase {phase}");
                    assert!((l.clock() / hz - 1.0).abs() < 0.05, "{} for {hz}", l.clock());
                }
            }
        }
    }
}

#[test]
fn spi_without_cs_splits_at_the_pause() {
    let (w, o, b) = spi_wave(20_000.0, 0, true, false);
    let s = w.sample(SPS, 0.2);
    let l = run(spi(false, 0, true), &s);
    assert_eq!(errors(&l), 0);
    let (got, back) = (data(&l, 0), data(&l, 1));
    // The usual clock is known only after some clocks.
    assert!(o.ends_with(&got) && b.ends_with(&back) && got.len() >= 232, "{}", got.len());
}

#[test]
fn spi_errors() {
    // The wrong idle level of the clock.
    let (w, o, _) = spi_wave(20_000.0, 0, true, true);
    let l = run(spi(true, 2, true), &w.sample(SPS, 0.2));
    assert!(all(&l).iter().filter(|e| e.err & E_CLOCK != 0).count() >= o.len() / 4);
    // CS goes away after 5 bits.
    let mut w = Wave::new(1);
    w.wait(1e-3);
    w.pin(0, false);
    w.wait(1e-4);
    w.spi(20_000.0, 0, true, &[0x9F], &[0]);
    for _ in 0..5 {
        w.wait(2.5e-5);
        w.pin(1, true);
        w.wait(2.5e-5);
        w.pin(1, false);
    }
    w.wait(1e-4);
    w.pin(0, true);
    w.wait(1e-3);
    let l = run(spi(true, 0, true), &w.sample(SPS, 0.2));
    let e: Vec<_> = all(&l).iter().filter(|e| e.lane == 0).map(|e| (e.kind, e.val, e.err)).collect();
    assert_eq!(e, [(Kind::Data, 0x9F, 0), (Kind::Fault, 0, E_SHORT)]);
}

#[test]
fn spi_start_in_the_middle_and_glitches() {
    let (w, o, b) = spi_wave(20_000.0, 0, true, true);
    let s = w.sample(SPS, 0.2);
    for cut in (0..1500).step_by(7) {
        let l = run(spi(true, 0, true), &s[cut..]);
        let got = data(&l, 0);
        assert!(o.ends_with(&got) && b.ends_with(&data(&l, 1)) && got.len() % 4 == 0 && got.len() >= 228, "cut {cut}");
    }
    let mut s = s;
    let mut n = 0;
    for i in (2000..s.len() - 9).step_by(101) {
        if (i - 3..i + 4).all(|k| s[k] == s[i]) {
            s[i] ^= 1 << (i % 4);
            n += 1;
        }
    }
    let l = run(spi(true, 0, true), &s);
    assert_eq!((data(&l, 0), data(&l, 1), errors(&l)), (o, b, 0));
    assert!(n > 100);
}

#[test]
fn samples_without_logic_are_not_levels() {
    let b = b"hello".to_vec();
    let s = uart_wave(9600.0, &b, 8, 'N', 1, false, 1e-3).sample(SPS, 0.1);
    let n = s.len() as i64;
    let mut l = Logic::new(SPS, 1 << 20);
    l.set(uart(9600.0, PLAIN));
    l.track.push(0, 0xC0, &s);
    l.track.push_none(n, 5000);
    l.track.push(n + 5000, 0xC0, &s);
    // Only the lines of another bus.
    l.track.push(2 * n + 5000, 0x30, &s);
    l.advance();
    assert_eq!((data(&l, 0), errors(&l)), (b.repeat(2), 0));
    let (mut hi, mut lo, mut f) = ([0u8; 4], [0u8; 4], [0u8; 4]);
    l.track.columns(n as f64 + 1000.0, 1000.0, &mut hi, &mut lo, &mut f);
    assert_eq!((hi, lo, f), ([0; 4], [0; 4], [2; 4]));
    l.track.columns(0.0, 100.0, &mut hi, &mut lo, &mut f);
    // Idle: D6 high, D7 low, the others not sampled.
    assert_eq!((hi[0], lo[0], f[0]), (0x40, 0x80, 0));
}

#[test]
fn columns_levels_and_shares() {
    let mut l = Logic::new(SPS, 1 << 20);
    // D0: 3 high, 5 low, then lost, then 2 high.
    l.track.push(10, 1, &[1, 1, 1, 0, 0, 0, 0, 0]);
    l.track.push(22, 1, &[1, 1]);
    let (mut hi, mut lo, mut f) = ([0u8; 7], [0u8; 7], [0u8; 7]);
    l.track.columns(8.0, 2.0, &mut hi, &mut lo, &mut f);
    assert_eq!(hi, [0, 1, 1, 0, 0, 0, 0]);
    assert_eq!(lo, [0, 0, 1, 1, 1, 0, 0]);
    assert_eq!(f, [0, 0, 0, 0, 0, 1, 1]);
    let (mut v, mut ok) = ([9u8; 6], [9u8; 6]);
    l.track.levels(16, &mut v, &mut ok);
    assert_eq!(ok, [1, 1, 0, 0, 0, 0]);
    let mut s = [0f32; 16];
    l.track.shares(10.0, 6.0, &mut s);
    assert_eq!((s[0], s[8]), (0.5, 0.0));
    assert!(s[1].is_nan());
}

#[test]
fn old_samples_go_and_events_stay_in_order() {
    let b = text(400, 30);
    let s = uart_wave(19200.0, &b, 8, 'N', 1, false, 1e-3).sample(SPS, 0.1);
    let mut l = Logic::new(SPS, 1 << 20);
    l.set(uart(19200.0, PLAIN));
    let mut seen = 0;
    for (i, c) in s.chunks(2000).enumerate() {
        l.track.push((i * 2000) as i64, 0xFF, c);
        l.advance();
        seen = seen.max(l.track.changes());
        l.prune((i as i64 - 10) * 2000);
    }
    let e = all(&l);
    assert!(e.windows(2).all(|w| w[0].t0 <= w[1].t0));
    assert!(b.ends_with(&data(&l, 0)) && data(&l, 0).len() < b.len() && data(&l, 0).len() > 30);
    assert!(seen < 1200);
}

#[test]
#[ignore = "speed, release only"]
fn speed() {
    let mut w = Wave::new(1);
    for _ in 0..3000 {
        w.wait(1e-4);
        w.pin(0, false);
        w.spi(100_000.0, 0, true, &[0x9F, 0x55, 0xAA], &[1, 2, 3]);
        w.pin(0, true);
    }
    let s = w.sample(SPS, 0.3);
    let t = std::time::Instant::now();
    let l = run(spi(true, 0, true), &s);
    println!("{:.2} s of busy SPI in {:.1} ms, {} bytes", s.len() as f64 / SPS, t.elapsed().as_secs_f64() * 1e3, data(&l, 0).len());
}
