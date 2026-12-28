//! The first samples of each change up to HIGH in a fall: what the page shows around it.  fallstart <raw.bin> [before] [after]
use pa_dsp::Pairer;
use pa_proto::Decoder;
fn main() {
    let a: Vec<String> = std::env::args().collect();
    let data = std::fs::read(&a[1]).unwrap();
    let n = |i: usize, d: usize| a.get(i).and_then(|x| x.parse().ok()).unwrap_or(d);
    let (mut d, mut p, mut o) = (Decoder::new(), Pairer::default(), Vec::new());
    d.feed(&data);
    while let Some(f) = d.next_frame() { p.push_frame(&f, &mut o); }
    p.flush(&mut o);
    let mut i = 1;
    while i < o.len() {
        if o[i].range == 2 && o[i - 1].range != 2 {
            let e = i + o[i..].iter().take_while(|q| q.range == 2).count();
            if e - i > 4000 && o[e - 1].volts < o[i].volts - 1.0 {
                let low = (i..i + 2000).min_by(|x, y| o[*x].amps.total_cmp(&o[*y].amps)).unwrap();
                println!("change at {:.6} s, lowest {:.2} mA {} samples after it", o[i].t as f64 / 4e5, o[low].amps * 1e3, low - i);
                for (name, c) in [("change", i), ("lowest", low)] {
                    print!("  {name}:");
                    for k in c.saturating_sub(n(2, 6))..c + n(3, 14) { print!(" {}{:.2}/{:.3}{}", ["L", "M", "H"][o[k].range.clamp(0, 2) as usize], o[k].amps * 1e3, o[k].volts, if o[k].ok { "" } else { "x" }); }
                    println!();
                }
            }
            i = e;
        }
        i += 1;
    }
}
