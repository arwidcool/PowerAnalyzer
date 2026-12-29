//! What the function adds where nothing goes on: highest and lowest single point, and rms, now and with the load alone; per 1 s of one range without a change or data in it.
//! lcquiet <record> [limit uA of what is measured, from its middle]
#[path = "lcone.rs"] #[allow(dead_code)] mod one;
fn main() { let a: Vec<String> = std::env::args().collect(); let d = std::fs::read(&a[1]).unwrap(); let (v, w) = one::both(&d); println!("{}", a[1].rsplit('/').next().unwrap());
    for (r, lim) in [(0u8, 4.0), (1, 200.0)] { let n = 40_000; let (mut c, mut s) = (0, [0.0; 3]); let mut e = [(f64::MAX, f64::MIN); 3]; let mut at = [(0u64, 0u64); 3];
        for k in (0..v.len() - n).step_by(n) { let x = &v[k..k + n]; if x.iter().any(|p| p.range != r || !p.ok) || k < 8000 || v[k - 8000..k + n].iter().any(|p| p.range != r) || x[0].volts < 1.0 { continue; } let m = x.iter().map(|p| p.amps * 1e6).sum::<f64>() / n as f64; if x.iter().any(|p| (p.amps * 1e6 - m).abs() > lim) { continue; }
            // A drift of the mean over the stretch is not noise, and a message in MID shows in means of 0.25 ms.
            if r == 1 && x.chunks(100).any(|c| (c.iter().map(|p| p.amps * 1e6).sum::<f64>() / 100.0 - m).abs() > 16.0) { continue; }
            c += 1; for j in 0..n { let (p, q) = (x[j].amps * 1e6 - m, w[k + j].amps * 1e6 - m); for (i, z) in [p, q, q - p].into_iter().enumerate() { s[i] += z * z; if z < e[i].0 { e[i].0 = z; at[i].0 = x[j].t; } if z > e[i].1 { e[i].1 = z; at[i].1 = x[j].t; } } } }
        if c > 0 { let f = |i: usize| format!("{:.2} to {:+.2}, rms {:.3}", e[i].0, e[i].1, (s[i] / (c * n) as f64).sqrt()); println!("  {} {:.1} s: now {} | load {} (at {:.5}, {:.5} s) | added {} uA", ["LOW", "MID"][r as usize], c as f64 / 10.0, f(0), f(1), (at[1].0 - v[0].t) as f64 / 4e5, (at[1].1 - v[0].t) as f64 / 4e5, f(2)); } } }
