//! Where two versions of the page draw something else: points that differ, by the time from the nearest change between LOW and MID. lmsame <old> <new> (from lmera out)
fn rd(n: &str) -> Vec<(u64, u64, u64)> { std::fs::read(n).unwrap().chunks_exact(24).map(|c| { let g = |i: usize| u64::from_le_bytes(c[i..i + 8].try_into().unwrap()); (g(0), g(8), g(16)) }).collect() }
fn main() {
    let a: Vec<String> = std::env::args().collect(); let (x, y) = (rd(&a[1]), rd(&a[2])); assert_eq!(x.len(), y.len()); assert!(x.iter().zip(&y).all(|(p, q)| p.0 == q.0 && p.2 == q.2), "times, ranges or marks differ");
    let sw: Vec<u64> = (1..x.len()).filter(|&k| x[k].2 & 255 != x[k - 1].2 & 255).map(|k| x[k].0).collect(); let (mut n, mut before, mut after, mut far) = (0u64, 0i64, 0i64, 0f64);
    for (p, q) in x.iter().zip(&y).filter(|(p, q)| p.1 != q.1) { n += 1; let i = sw.partition_point(|s| *s <= p.0); let b = if i < sw.len() { sw[i] as i64 - p.0 as i64 } else { i64::MAX }; let c = if i > 0 { p.0 as i64 - sw[i - 1] as i64 } else { i64::MAX }; if b < c { before = before.max(b); } else { after = after.max(c); } far = far.max((f64::from_bits(p.1) - f64::from_bits(q.1)).abs() * 1e6); }
    println!("{} points, {} changes, {n} points differ, at most {:.0} us before and {:.0} us behind a change, by {far:.0} uA at most", x.len(), sw.len(), before as f64 * 2.5, after as f64 * 2.5);
}
