//! The pulse after each change up to HIGH in a fall: its charge as shown, against 44 uF times the drop of OUT+ beyond the slope.  fallcharge <raw.bin>
use pa_dsp::Pairer;
use pa_proto::Decoder;
fn main() {
    let data = std::fs::read(std::env::args().nth(1).unwrap()).unwrap();
    let (mut d, mut p, mut o) = (Decoder::new(), Pairer::default(), Vec::new());
    d.feed(&data);
    while let Some(f) = d.next_frame() { p.push_frame(&f, &mut o); }
    p.flush(&mut o);
    let (mut i, mut xy, mut xx, mut yy, mut n) = (1, 0.0, 0.0, 0.0, 0);
    while i < o.len() {
        if o[i].range == 2 && o[i - 1].range != 2 {
            let e = i + o[i..].iter().take_while(|q| q.range == 2).count();
            if e - i > 4000 && o[e - 1].volts < o[i].volts - 1.0 {
                // lines through OUT+ before and after, both read at the change
                let line = |a: usize, b: usize| { let m = (b - a) as f64; let (tx, ty) = ((a + b - 1) as f64 / 2.0, o[a..b].iter().map(|q| q.volts).sum::<f64>() / m);
                    let (mut u, mut w) = (0.0, 0.0); for k in a..b { u += (k as f64 - tx) * (o[k].volts - ty); w += (k as f64 - tx).powi(2); } (ty, tx, u / w) };
                let rest = o[i + 60..i + 460].iter().map(|q| q.amps).sum::<f64>() / 400.0;
                let q: f64 = o[i + 1..i + 9].iter().map(|q| q.amps - rest).sum::<f64>() * 2.5e-6;
                let l = line(i + 9, i + 89); let after = l.0 + l.2 * (i as f64 + 1.0 - l.1);
                let at = (o[i].volts + o[i - 1].volts) / 2.0;
                let c = 44e-6 * (after - at);
                println!("{:.3} s: shown {:.0} nC, 44 uF x {:.1} mV = {:.0} nC", o[i].t as f64 / 4e5, q * 1e9, (after - at) * 1e3, c * 1e9);
                xy += q * c; xx += c * c; yy += q * q; n += 1;
            }
            i = e;
        }
        i += 1;
    }
    println!("{n} falls: slope {:.2}, correlation {:.2}", xy / xx, xy / (xx * yy).sqrt());
}
