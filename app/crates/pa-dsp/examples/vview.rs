//! Single points of a step: vview <record> <mark at s> <from ms> <to ms> [every n-th]: ms from the mark, range, OUT+ read over the level mV, uA as measured, normal, load alone.
#[path = "vsteps.rs"] #[allow(dead_code)] mod vs;
fn main() {
    let a: Vec<String> = std::env::args().collect();
    let d = std::fs::read(&a[1]).unwrap();
    let g = |i: usize| a[i].parse::<f64>().unwrap();
    let (m, t0) = vs::marks(&d);
    let k = m.iter().min_by(|x, y| ((x.0 - t0) as f64 / 4e5 - g(2)).abs().total_cmp(&((y.0 - t0) as f64 / 4e5 - g(2)).abs())).copied().unwrap();
    let v: Vec<_> = (0..3).map(|h| vs::read(&d, h, &[k])).collect();
    let i = v[0].partition_point(|p| p.t < k.0);
    let v0 = vs::level(&v[0][i.saturating_sub(1000)..i], |p| p.volts);
    let n = a.get(5).map_or(1, |x| x.parse().unwrap());
    for j in (0..v[0].len()).step_by(n) {
        let p = &v[0][j];
        let ms = (p.t as f64 - k.0 as f64) / 400.0;
        if ms < g(3) || ms > g(4) { continue; }
        println!("{ms:8.4} {}{} {:+9.2} | {:9.1} {:9.1} {:9.1}", ["L", "M", "H"][p.range as usize], if p.ok { " " } else { "x" }, (p.volts - v0) * 1e3, p.amps * 1e6, v[1][j].amps * 1e6, v[2][j].amps * 1e6);
    }
}
