//! What a reading of OUT+ is over the charge that went into the unit's own capacitor, by the current code read just before it, for each set voltage: nothing
//! connected, from the mark of a step on, while the current stays in LOW (or `mid`: from the start of MID on, level taken there).
//! vecho <step uA> <low|mid> <record>.. or - for a list. One row a current, one column a voltage: mV, and how many readings.
use pa_dsp::pair::{pause_before, Slot};
use pa_dsp::Pairer;
use pa_proto::{Channel, Decoder, SampleState, F_MOVE, MOVE_OFF};
use std::collections::BTreeMap;
use std::io::BufRead;

struct S { at: u64, ch: u8, code: u16, x: f64 }

fn main() {
    let a: Vec<String> = std::env::args().collect();
    let (bin, mid): (f64, bool) = (a[1].parse().unwrap(), a[2] == "mid");
    let files: Vec<String> = if a[3] == "-" { std::io::stdin().lock().lines().map(|l| l.unwrap()).collect() } else { a[3..].to_vec() };
    // By volts x 2 and current bin: sum, squares, number, lowest, highest.
    let mut g: BTreeMap<(i64, i64), [f64; 5]> = BTreeMap::new();
    let mut steps: BTreeMap<i64, u32> = BTreeMap::new();
    for f in files {
        let Ok(d) = std::fs::read(&f) else { continue };
        let (mut de, mut p, mut o) = (Decoder::new(), Pairer::default(), vec![]);
        let (mut s, mut marks): (Vec<S>, Vec<u64>) = (vec![], vec![]);
        let (mut moves, mut on) = (vec![], false);
        for c in d.chunks(1 << 20) {
            de.feed(c);
            while let Some(f) = de.next_frame() {
                let mut at = p.data_time(&f.hdr);
                let slot = Slot::of(&f.hdr).0;
                if slot != 4 { continue; }
                // A record cut from the range check has no marks: the first frame of the move.
                let m = f.hdr.flags & F_MOVE != 0;
                if m && !on { moves.push(at); }
                on = m;
                p.push_frame(&f, &mut o);
                o.clear();
                for k in 0..f.hdr.count as usize {
                    at += pause_before(&f.hdr, f.flags, k);
                    if f.hdr.move_at != 0 && f.hdr.move_at & MOVE_OFF == 0 && k + 1 == f.hdr.move_at as usize { marks.push(at); }
                    let ok = SampleState::from_flag(f.flags[k]) == SampleState::Valid;
                    let code = f.code(k);
                    let (ch, x) = match Channel::from_flag(f.flags[k]) {
                        Channel::Volt => (3, p.conv.volts(code)),
                        c @ (Channel::Low | Channel::Mid | Channel::High) => ([Channel::Low, Channel::Mid, Channel::High].iter().position(|x| *x == c).unwrap() as u8, p.conv.amps(c, code, 3.3).unwrap_or(0.0)),
                        _ => (9, 0.0),
                    };
                    s.push(S { at, ch: if ok { ch } else { 9 }, code, x });
                    at += slot;
                }
            }
        }
        let cap = p.conv.cal.cap_f;
        if cap <= 0.0 { continue; }
        if marks.is_empty() { marks = moves; }
        for t in marks {
            let k = s.partition_point(|q| q.at < t);
            if k < 2000 { continue; }
            let rest = &s[k - 1500..k];
            if rest.iter().any(|q| q.ch != 0 && q.ch != 3) || rest.iter().any(|q| q.ch == 0 && q.x.abs() > 8e-6) { continue; }
            let lev = |ch: u8| { let (a, n) = rest.iter().filter(|q| q.ch == ch).fold((0.0, 0.0), |z, q| (z.0 + q.x, z.1 + 1.0)); a / n };
            let (mut v, i0) = (lev(3), lev(0));
            let from = v;
            // VE_SET=fit|proof: steps of 5, 20, 100 mV or of 10, 50, 200 mV, both ways. Less than 3.5 mV is a trim of the unit.
            if let Ok(z) = std::env::var("VE_SET") {
                let (sum, n) = s[k..].iter().skip_while(|q| q.at < t + 80_000).take_while(|q| q.at < t + 160_000).filter(|q| q.ch == 3).fold((0.0, 0.0), |a, q| (a.0 + q.x, a.1 + 1.0));
                let mv = (sum / n - v).abs() * 1e3;
                let set = [5.0f64, 10.0, 20.0, 50.0, 100.0, 200.0].iter().position(|m| (mv / m - 1.0).abs() < 0.3);
                if !set.is_some_and(|k| (k % 2 == 0) == (z == "fit")) { continue; }
            }
            let (mut late, mut last, mut code, mut on) = ([v, v], t, 0.0, !mid);
            let (mut wait, mut count, mut lead) = (0.0, 0, vec![]);
            let w = std::env::var("VE_AT").map_or((from * 2.0).round() as i64, |_| [1.0f64, 2.0, 3.3, 4.0, 5.0, 8.0, 10.0, 12.0, 14.8].iter().map(|x| x * 10.0).min_by(|a, b| (a - from * 10.0).abs().total_cmp(&(b - from * 10.0).abs())).unwrap() as i64);
            for q in s[k..].iter().take_while(|q| q.at < t + 12_000_0) {
                if q.ch == 9 { if mid { continue; } else { break; } }
                if !mid && q.ch != 0 && q.ch != 3 { break; }
                if q.ch == 3 {
                    if code == 0.0 { continue; }
                    if mid && !on { if q.at > t && lead.len() < 40 && wait > 0.0 { lead.push(q.x - v); if lead.len() == 40 { v += lead.iter().sum::<f64>() / 40.0; on = true; } } continue; }
                    let e = g.entry((w, (code / bin).round() as i64)).or_insert([0.0, 0.0, 0.0, f64::MAX, f64::MIN]);
                    let y = (q.x - v) * 1e3;
                    if let Ok(z) = std::env::var("VE_SHOW") { if (q.at - t) as f64 / 4e3 < z.parse().unwrap() && code.abs() > 8.0 { println!("  {:.3} ms code {code:7.1} read {:+7.2} charge {:+7.2} over {y:+6.2} mV", (q.at - t) as f64 / 4e3, (q.x - from) * 1e3, (v - from) * 1e3); } }
                    e[0] += y; e[1] += y * y; e[2] += 1.0; e[3] = e[3].min(y); e[4] = e[4].max(y);
                    continue;
                }
                if q.ch == 1 { wait = 1.0; }
                let dt = (q.at - last) as f64 / 4e6;
                last = q.at;
                let i = q.x - i0;
                // slope.rs: at once and two later parts, for a rise and a fall.
                let l = [(v - late[0]) / 0.3e-3, (v - late[1]) / 10e-3];
                let up = i > 0.0;
                let (c0, c1, c2) = if up { (1.00663 + 0.00207 * v - 0.00092 * from, 0.0939, 0.0028 - 0.00045 * v) } else { (1.0092 + 0.00119 * v, 0.0964, -0.0064 + 0.00043 * v) };
                v += dt * (i / cap - c1 * l[0] - c2 * l[1]) / c0;
                late[0] += dt * l[0];
                late[1] += dt * l[1];
                code = (q.code as f64 - 7745.0) / 102.02;
                count += 1;
            }
            if count > 100 { *steps.entry(w).or_default() += 1; }
        }
    }
    if std::env::var("VE_OUT").is_ok() {
        for ((v, i), x) in &g { println!("{} {} {:.4} {}", *v as f64 / if std::env::var("VE_AT").is_ok() { 10.0 } else { 2.0 }, *i as f64 * bin, x[0] / x[2], x[2]); }
        return;
    }
    let vs: Vec<i64> = steps.keys().copied().collect();
    println!("code, as uA in LOW | mV over the charge (readings) by the voltage before; steps {steps:?}");
    println!("      {}", vs.iter().map(|v| format!("{:>14.1}", *v as f64 / 2.0)).collect::<String>());
    let (lo, hi) = (g.keys().map(|k| k.1).min().unwrap_or(0), g.keys().map(|k| k.1).max().unwrap_or(0));
    for i in lo..=hi {
        println!("{:6.0}{}", i as f64 * bin, vs.iter().map(|v| g.get(&(*v, i)).filter(|x| x[2] > 3.0).map_or("             -".into(), |x| format!("{:+7.2} ({:4})", x[0] / x[2], x[2]))).collect::<String>());
    }
}
