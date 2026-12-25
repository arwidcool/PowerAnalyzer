//! Points and slots around a time, for looking at one place: near <raw.bin> <seconds> <points>
use pa_dsp::Pairer;
use pa_proto::Decoder;
fn main() {
    let a: Vec<String> = std::env::args().collect();
    let (at, n) = ((a[2].parse::<f64>().unwrap() * 4e5) as u64, a[3].parse::<u64>().unwrap());
    let d = std::fs::read(&a[1]).unwrap();
    let (mut de, mut p, mut o, mut raw) = (Decoder::new(), Pairer::default(), vec![], vec![]);
    'l: for c in d.chunks(1 << 20) { de.feed(c); while let Some(f) = de.next_frame() {
        let mut t = p.data_time(&f.hdr);
        if t / 10 > at + 8000 { break 'l; }
        if t / 10 + 2000 > at { for k in 0..f.hdr.count as usize { t += pa_dsp::pair::pause_before(&f.hdr, f.flags, k); raw.push((t, f.flags[k], f.code(k))); t += if f.hdr.sps == 1_000_000 { 4 } else { 5 }; } }
        p.push_frame(&f, &mut o); let k = o.len().saturating_sub(20000); o.drain(..k);
    } }
    for q in o.iter().filter(|q| q.t + n / 2 >= at && q.t < at + n / 2) {
        let s: Vec<String> = raw.iter().filter(|r| r.0 / 10 == q.t).map(|r| format!("{:02x}:{}", r.1, r.2)).collect();
        println!("{} r{} {:9.1} uA {:.4} V ok {} skip {} {:?}  {}", q.t, q.range, q.amps * 1e6, q.volts, q.ok as u8, q.skip as u8, q.cause, s.join(" "));
    }
}
