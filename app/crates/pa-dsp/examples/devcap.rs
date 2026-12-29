//! The unit's list against the page's own steps, every point: devcap <raw.bin> <with list.bin> [show N]
//! Points far from a change of range, 5.2 ms behind and 2.8 ms ahead, are also counted alone: no line reaches so far.
//! LEFT=1: with nothing connected all that is left is error. Highest and lowest single point of both where one of them took something off, and how many lie over.
//! The second file: test/capcurrent_test.exe <raw.bin> <with list.bin>.
use pa_dsp::{Pairer, Point};
use pa_proto::Decoder;
use std::io::Read;

struct Run(std::io::BufReader<std::fs::File>, Decoder, Pairer, Vec<Point>, bool);
impl Run {
    fn new(p: &str, plain: bool) -> Run {
        let mut q = Pairer::default();
        q.plain = plain;
        Run(std::io::BufReader::with_capacity(1 << 20, std::fs::File::open(p).unwrap()), Decoder::new(), q, vec![], false)
    }
    /// At least `n` points here, or the end.
    fn fill(&mut self, n: usize) {
        let mut b = vec![0u8; 1 << 20];
        while self.3.len() < n && !self.4 {
            let k = self.0.read(&mut b).unwrap();
            self.1.feed(&b[..k]);
            while let Some(f) = self.1.next_frame() {
                self.2.push_frame(&f, &mut self.3);
            }
            if k == 0 {
                self.2.flush(&mut self.3);
                self.4 = true;
            }
        }
    }
}

fn main() {
    let a: Vec<String> = std::env::args().collect();
    let show: usize = a.get(3).map_or(6, |x| x.parse().unwrap());
    let (mut web, mut dev, mut raw) = (Run::new(&a[1], false), Run::new(&a[2], false), Run::new(&a[1], true));
    let mut plain = Run::new(&a[2], true);
    let (mut n, mut other, mut taken, mut same) = (0u64, 0u64, [0u64; 2], true);
    let code = [0.009537e-6, 0.9537e-6, 95.37e-6];
    let mut over = [[0u64; 4]; 3];
    let mut worst: Vec<(f64, Point, f64, f64, i64)> = vec![];
    let (mut last_range, mut change) = (9u8, i64::MIN / 2);
    let mut by = [(0.0f64, 0u64); 3];
    // Page and unit: highest, lowest, how many over the limits. By range.
    let left = std::env::var("LEFT").is_ok();
    let over_at = [[2e-6, 5e-6, 10e-6, 30e-6], [100e-6, 150e-6, 250e-6, 1000e-6], [5e-3, 7e-3, 10e-3, 20e-3]];
    let mut rest = [[([(0.0f64, 0u64); 2], [0u64; 4]); 2]; 3];
    let mut rest_n = [0u64; 3];
    // Those that wait for a change ahead: time, range, difference, value measured.
    let mut wait: std::collections::VecDeque<(u64, usize, f64, f64)> = Default::default();
    let (mut far, mut far_n, mut far_by) = ([[0u64; 4]; 3], [0u64; 3], [(0.0f64, 0u64, 0.0f64); 3]);
    loop {
        for r in [&mut web, &mut dev, &mut raw, &mut plain] {
            r.fill(400_000);
        }
        let k = [web.3.len(), dev.3.len(), raw.3.len(), plain.3.len()].into_iter().min().unwrap();
        if k == 0 {
            break;
        }
        for i in 0..k {
            let (w, d, r, q) = (web.3[i], dev.3[i], raw.3[i], plain.3[i]);
            same &= q.amps.to_bits() == r.amps.to_bits() && q.volts.to_bits() == r.volts.to_bits();
            n += 1;
            if w.t != d.t || w.ok != d.ok || w.range != d.range || w.volts.to_bits() != d.volts.to_bits() {
                other += 1;
            }
            if w.range != last_range {
                (last_range, change) = (w.range, w.t as i64);
                wait.clear();
            }
            while let Some(&(t, g, x, m)) = wait.front().filter(|z| z.0 + 1120 < w.t) {
                wait.pop_front();
                far_n[g] += 1;
                for (o, l) in far[g].iter_mut().zip([0.5, 1.0, 4.0, 16.0]) {
                    *o += (x > l * code[g]) as u64;
                }
                if x > far_by[g].0 {
                    far_by[g] = (x, t, m);
                }
            }
            if !w.ok {
                continue;
            }
            if left && (w.amps != r.amps || d.amps != r.amps) && w.volts > 0.0 {
                let g = w.range.min(2) as usize;
                rest_n[g] += 1;
                for (e, x) in rest[g].iter_mut().zip([w.amps, d.amps]) {
                    if x > e.0[0].0 { e.0[0] = (x, w.t); }
                    if x < e.0[1].0 { e.0[1] = (x, w.t); }
                    for (n, l) in e.1.iter_mut().zip(over_at[g]) { *n += (x.abs() > l) as u64; }
                }
            }
            taken[0] += (w.amps != r.amps) as u64;
            taken[1] += (d.amps != r.amps) as u64;
            let x = (w.amps - d.amps).abs();
            let g = w.range.min(2) as usize;
            for (o, l) in over[g].iter_mut().zip([0.5, 1.0, 4.0, 16.0]) {
                *o += (x > l * code[g]) as u64;
            }
            if w.t as i64 - change > 2080 {
                wait.push_back((w.t, g, x, r.amps));
            }
            if x > by[g].0 {
                by[g] = (x, w.t);
            }
            // The largest of each 5 ms.
            if x > 0.5 * code[g] {
                match worst.last_mut().filter(|z| w.t - z.1.t < 2000) {
                    Some(z) => {
                        if x / code[g] > z.0 / code[z.1.range.min(2) as usize] {
                            *z = (x, w, d.amps, r.amps, w.t as i64 - change);
                        }
                    }
                    None => worst.push((x, w, d.amps, r.amps, w.t as i64 - change)),
                }
            }
        }
        for r in [&mut web, &mut dev, &mut raw, &mut plain] {
            r.3.drain(..k);
        }
    }
    println!("{}: {n} points, changed by the page {}, by the unit {}. State, voltage or time different: {other}. As measured {}", a[1].rsplit(['/', '\\']).next().unwrap(), taken[0], taken[1], if same { "the same bits" } else { "DIFFERS" });
    for g in 0..3 {
        println!("  {}: largest {:.4} uA at {:.6} s. Points over 0.5, 1, 4, 16 codes: {:?}", ["LOW", "MID", "HIGH"][g], by[g].0 * 1e6, by[g].1 as f64 * 2.5e-6, over[g]);
        println!("       far from a change: {} points, largest {:.4} uA at {:.6} s, measured {:.1} uA there. Over 0.5, 1, 4, 16 codes: {:?}", far_n[g], far_by[g].0 * 1e6, far_by[g].1 as f64 * 2.5e-6, far_by[g].2 * 1e6, far[g]);
    }
    if left {
        for g in (0..3).filter(|&g| rest_n[g] > 0) {
            for (who, e) in ["page", "unit"].iter().zip(&rest[g]) {
                println!("  left {} {who}: {:9.1} uA at {:.6} s, {:9.1} at {:.6} s; of {} points over {:?} uA: {:?}", ["LOW ", "MID ", "HIGH"][g], e.0[0].0 * 1e6, e.0[0].1 as f64 * 2.5e-6, e.0[1].0 * 1e6, e.0[1].1 as f64 * 2.5e-6, rest_n[g], over_at[g].map(|x| (x * 1e6) as u32), e.1);
            }
        }
    }
    worst.sort_by(|a, b| (b.0 / code[b.1.range.min(2) as usize]).total_cmp(&(a.0 / code[a.1.range.min(2) as usize])));
    for (x, w, d, r, c) in worst.iter().take(show) {
        println!("  {:.6} s {} {:.3} V: measured {:.3}, page {:.3}, unit {:.3} uA, off {:.3}, {} points behind a change", w.t as f64 * 2.5e-6, ["LOW", "MID", "HIGH"][w.range.min(2) as usize], w.volts, r * 1e6, w.amps * 1e6, d * 1e6, x * 1e6, c);
    }
}
