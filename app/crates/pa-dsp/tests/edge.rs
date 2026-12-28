//! The capacitor's current at a change of range, on records made from a circuit with a known load.
//!
//! LDO with its capacitor, shunt of the range, capacitor on OUT+, load. The stream is made as the unit makes it: current and
//! voltage in turns, 1.25 us each, slots blanked at a change, codes of 16 bit, noise on the voltage.

use pa_dsp::{Pairer, Point};
use pa_proto::{encode_frame, Decoder, Header, F_CORR, F_SLOPE};

/// The unit sends 47 uF, of a clock that left out the pauses: 1.056 times that is there.
const C: f64 = 47e-6 * 1.056;
const N: usize = 1024;
const FRAMES: usize = 60;

struct Rec {
    codes: Vec<u16>,
    flags: Vec<u8>,
    /// Load and range at each point.
    load: Vec<f64>,
}

/// `load(s)` in A. `start` in V.
fn circuit(load: impl Fn(f64) -> f64, noise: f64) -> Rec {
    let (dt, set) = (1.25e-6 / 25.0, 5.0);
    // The path with its capacitors' own resistance, 0.22 ohm: 5.5 us into HIGH, as measured 12-25 with job 5 of HW-26 off
    // (raw samples 548, 360, 264, 213, 126 mA). With it: 0.133 ohm, 3.3 us. 28 mohm of it is on OUT+.
    let (path, esr) = (0.22, 28e-3);
    let r = [200.0 + 2.0 + path, 2.0 + path, path];
    let gain = [200.0, 2.0, 0.02];
    let mut range = 0usize;
    // What flows at the start, in LOW
    let i0 = load(0.0);
    let (mut ldo, mut out) = (set + i0 * r[0], set);
    let mut drive = i0;
    let (mut blank, mut over) = (0u32, 0u32);
    let (mut rec, mut rnd) = (Rec { codes: vec![], flags: vec![], load: vec![] }, 1u32);
    for slot in 0..FRAMES * N * 2 {
        let (mut i, mut now) = (0.0, 0.0);
        for k in 0..25 {
            now = load((slot * 25 + k) as f64 * dt);
            i = (ldo - out) / r[range];
            // The loop: 20 us, sources only
            let want = ((set - out) * 2.0 + i).max(0.0);
            drive += (want - drive) * dt / 20e-6;
            ldo += (drive - i) / 47e-6 * dt;
            out += (i - now) / C * dt;
        }
        if slot % 2 == 0 {
            // the comparator, 2.5 us
            over = if range < 2 && i > [0.4e-3, 40e-3][range] { over + 1 } else { 0 };
            if over == 2 {
                range += 1;
                // points without a value, as the unit has them
                blank = if range == 1 { 4 } else { 2 };
                over = 0;
            }
            let uv = 50_080.0 + i * 1e6 * gain[range] * 20.0;
            rec.codes.push((uv / 2.5e6 * 65536.0).round().clamp(0.0, 65535.0) as u16);
            rec.flags.push(range as u8 | if blank > 0 { 0x20 } else { 0 });
            blank = blank.saturating_sub(1);
            rec.load.push(load(slot as f64 * 1.25e-6));
        } else {
            rnd = rnd.wrapping_mul(1664525).wrapping_add(1013904223);
            let v = out + esr * (i - now) + ((rnd >> 16) as f64 / 65536.0 - 0.5) * noise;
            rec.codes.push((v * 0.153976 / 2.5 * 65536.0).round() as u16);
            rec.flags.push(3);
        }
    }
    rec
}

fn read(r: &Rec) -> Vec<Point> {
    let turns = [0, 0, 0, 0, 0, 0, 250_000, 47_000];
    let (mut d, mut p, mut out) = (Decoder::new(), Pairer::default(), Vec::new());
    for seq in 0..FRAMES {
        let g24 = if seq & 1 == 1 { 0 } else { turns[(seq >> 1) & 7] };
        let s = seq * 2 * N..(seq + 1) * 2 * N;
        d.feed(&encode_frame(&Header { seq: seq as u32, flags: F_CORR | F_SLOPE, g24, ..Default::default() }, &r.codes[s.clone()], &r.flags[s]));
        p.push_frame(&d.next_frame().unwrap(), &mut out);
    }
    p.flush(&mut out);
    out
}

/// The raw current of a point, A.
fn raw(r: &Rec, k: usize) -> f64 {
    (r.codes[2 * k] as f64 * 2.5 / 65536.0 - 0.050080) / 20.0 / [200.0, 2.0, 0.02][(r.flags[2 * k] & 3) as usize]
}

/// Root mean square and worst error over points `a..b`: raw, then as read.
fn errors(r: &Rec, o: &[Point], a: usize, b: usize) -> [f64; 4] {
    let mut e = [0.0f64; 4];
    let mut n = 0.0;
    for k in (a..b).filter(|&k| o[k].ok) {
        let (x, y) = (raw(r, k) - r.load[k], o[k].amps - r.load[k]);
        e = [e[0] + x * x, e[1].max(x.abs()), e[2] + y * y, e[3].max(y.abs())];
        n += 1.0;
    }
    assert!(n > 0.7 * (b - a) as f64);
    [(e[0] / n).sqrt(), e[1], (e[2] / n).sqrt(), e[3]]
}

fn first(r: &Rec, range: u8) -> usize {
    r.flags.iter().step_by(2).position(|&f| f == range).unwrap()
}

/// A load of 20 mA comes on in LOW, over 2 ms. The raw samples miss by far, before and after the change to MID.
#[test]
fn a_load_that_comes_on_in_low() {
    let r = circuit(|t| 100e-6 + 20e-3 * ((t - 0.1) / 2e-3).clamp(0.0, 1.0), 2e-3);
    let (o, k) = (read(&r), first(&r, 1));
    let e = errors(&r, &o, k, k + 160);
    println!("into MID: raw rms {:.1} worst {:.1}, read rms {:.1} worst {:.1} mA", e[0] * 1e3, e[1] * 1e3, e[2] * 1e3, e[3] * 1e3);
    assert!(e[2] < 0.2 * e[0] && e[3] < 0.35 * e[1], "{e:?}");
}

/// 30 mA, then 60 mA more: MID to HIGH. And a real edge of 100 mA, 60 us after the change, which has to stay.
#[test]
fn a_load_edge_after_the_change_stays() {
    for edge in [0.0, 100e-3] {
        let load = |t: f64| 100e-6 + 25e-3 * ((t - 0.08) / 2e-3).clamp(0.0, 1.0) + if t > 0.1 { 30e-3 } else { 0.0 } + if t > 0.10009 { edge } else { 0.0 };
        let r = circuit(load, 2e-3);
        let (o, k) = (read(&r), first(&r, 2));
        let at = (0.10009f64 * 4e5) as usize;
        assert!(k > 40_000 && k + 8 < at, "the change is at {k}");
        let e = errors(&r, &o, k, k + 160);
        println!("into HIGH, edge {edge}: raw rms {:.1} worst {:.1}, read rms {:.1} worst {:.1} mA", e[0] * 1e3, e[1] * 1e3, e[2] * 1e3, e[3] * 1e3);
        assert!(e[2] < 0.4 * e[0], "{e:?}");
        // the edge: level before and after it, and all of its charge
        let m = |a: usize, b: usize| (a..b).filter(|&k| o[k].ok).map(|k| o[k].amps).sum::<f64>() / (a..b).filter(|&k| o[k].ok).count() as f64;
        let step = m(at + 16, at + 56) - m(at - 16, at - 4);
        assert!((step - edge).abs() < 0.1 * edge + 8e-3, "edge {edge} reads {step}");
    }
}

/// What comes off depends on the voltage and the changes of range only: with other current samples it is the same.
#[test]
fn the_current_samples_do_not_change_what_comes_off() {
    let r = circuit(|t| 100e-6 + 25e-3 * ((t - 0.08) / 2e-3).clamp(0.0, 1.0) + if t > 0.1 { 30e-3 } else { 0.0 }, 2e-3);
    let mut q = Rec { codes: r.codes.clone(), flags: r.flags.clone(), load: r.load.clone() };
    let mut rnd = 7u32;
    for k in (0..q.codes.len()).step_by(2).filter(|&k| r.codes[k] >= 107) {
        rnd = rnd.wrapping_mul(1664525).wrapping_add(1013904223);
        q.codes[k] = 2_000 + (rnd >> 17) as u16;
    }
    let (a, b) = (read(&r), read(&q));
    let mut most = 0.0f64;
    for k in 0..a.len() {
        assert_eq!(a[k].ok, b[k].ok);
        // Points of a range change are on the line between their neighbours: nothing comes off of a sample there.
        if a[k].ok && r.flags[2 * k] & 0x30 == 0 {
            let (x, y) = (raw(&r, k) - a[k].amps, raw(&q, k) - b[k].amps);
            assert!((x - y).abs() < 1e-9, "{k}: {x} {y}");
            most = most.max(x.abs());
        }
    }
    assert!(most > 20e-3, "nothing came off");
}

/// OUT+ still, no change of range: a load edge stays sample for sample.
#[test]
fn an_edge_without_a_change_is_untouched() {
    let r = circuit(|_| 100e-6, 0.0);
    let mut q = Rec { codes: vec![], flags: vec![], load: vec![] };
    for k in 0..FRAMES * N {
        q.codes.extend([if k < 40_000 { 5_000 } else { 9_000 }, 20_000]);
        q.flags.extend([2, 3]);
    }
    let o = read(&q);
    let worst = (0..o.len()).filter(|&k| o[k].ok).map(|k| (o[k].amps - raw(&q, k)).abs()).fold(0.0, f64::max);
    assert!(worst < 1e-9, "{worst}");
    drop(r);
}
