use super::*;
use crate::limits::{eng, quantity};
use pa_dsp::Point;
use pa_proto::{encode_frame, Header};
use std::io::{BufRead, BufReader};
use std::net::TcpListener;

fn pt(t: u64, amps: f64) -> Point {
    Point { t, amps, volts: 3.3, range: 0, ok: true, skip: false, v_only: false, cause: Default::default(), own: false, watts: 0.0 }
}
fn lost(t: u64) -> Point {
    Point { ok: false, ..pt(t, 0.0) }
}
fn run(checks: &str, pts: &[Point], refs: Option<&[Point]>) -> Vec<limits::Line> {
    let c = parse(&format!("{{\"checks\":[{checks}]}}")).unwrap().0;
    let fill = |p: &[Point]| {
        let mut j = Judge::new(c.clone());
        p.iter().for_each(|x| j.push(x));
        j
    };
    judge(&fill(pts), refs.map(fill).as_ref())
}
fn verdict(check: &str, pts: &[Point], refs: Option<&[Point]>) -> Verdict {
    run(check, pts, refs)[0].verdict
}
/// 1 s at 1 mA with 10 ms at 100 mA from 0.5 s: mean 1.99 mA, charge 1.99 mC.
fn device(k: f64) -> Vec<Point> {
    (0..400_000).map(|t| pt(t, if (200_000..204_000).contains(&t) { 0.1 * k } else { 0.001 * k })).collect()
}

#[test]
fn values_with_units() {
    let q = |s: &str, u: &str| quantity(&json!(s), u);
    for (s, u, x) in [("320 uA", "A", 320e-6), ("0,12", "A", 0.12), ("3.3V", "V", 3.3), ("1 mAh", "C", 3.6), ("2 Wh", "J", 7200.0), ("1.5 min", "s", 90.0), ("5 %", "%", 5.0), ("1e-3 A", "A", 1e-3), ("40 \u{b5}A", "A", 40e-6), ("-2 %", "%", -2.0)] {
        assert!((q(s, u).unwrap() / x - 1.0).abs() < 1e-12, "{s}");
    }
    for (s, u) in [("3 V", "A"), ("5", "x5"), ("fast", "s"), ("3 xA", "A"), ("", "A"), ("5 V", "%")] {
        assert!(q(s, u).is_err() || u == "x5", "{s}");
    }
    assert_eq!([eng(312.64e-6, "A"), eng(0.118, "A"), eng(3.3, "V"), eng(0.0, "A"), eng(12.3456, "s")], ["312.6 uA", "118.0 mA", "3.300 V", "0.000 A", "12.35 s"]);
}

#[test]
fn a_misspelt_file_is_an_error() {
    for t in ["", "[]", "{}", r#"{"checks":[]}"#, r#"{"checks":[{"measure":"mean"}]}"#, r#"{"checks":[{"measure":"mean","mx":1}]}"#, r#"{"checks":[{"measure":"men","max":1}]}"#,
        r#"{"check":[{"measure":"mean","max":1}]}"#, r#"{"checks":[{"measure":"mean","max":"3 V"}]}"#, r#"{"checks":[{"measure":"mean","max":1,"above":1}]}"#, r#"{"checks":[{"measure":"mean","max":1,"from":2,"to":1}]}"#] {
        assert!(parse(t).is_err(), "{t}");
    }
}

#[test]
fn figures_by_hand() {
    let l = run(r#"{"measure":"mean","max":1},{"measure":"peak","max":1},{"measure":"charge","max":1},{"measure":"energy","max":1},{"measure":"time","above":"10 mA","max":1},{"measure":"time","max":2},{"measure":"lowest_voltage","min":3},{"measure":"mean","from":0.5,"to":0.51,"max":1}"#, &device(1.0), None);
    let want = [1.99e-3, 0.1, 1.99e-3, 1.99e-3 * 3.3, 0.01, 1.0, 3.3, 0.1];
    for (l, w) in l.iter().zip(want) {
        assert!((l.value.unwrap() / w - 1.0).abs() < 1e-9, "{} {:?} {w}", l.name, l.value);
        assert_eq!(l.verdict, Verdict::Pass);
    }
}

#[test]
fn limits_both_ways() {
    let d = device(1.0);
    assert_eq!(verdict(r#"{"measure":"peak","max":"99 mA"}"#, &d, None), Verdict::Fail);
    assert_eq!(verdict(r#"{"measure":"peak","max":"100 mA"}"#, &d, None), Verdict::Pass);
    assert_eq!(verdict(r#"{"measure":"peak","min":"101 mA"}"#, &d, None), Verdict::Fail);
    assert_eq!(verdict(r#"{"measure":"time","above":"10 mA","min":"9 ms","max":"11 ms"}"#, &d, None), Verdict::Pass);
    assert_eq!(verdict(r#"{"measure":"time","above":"10 mA","max":"9 ms"}"#, &d, None), Verdict::Fail);
}

#[test]
fn against_a_reference() {
    let (d, r) = (device(1.06), device(1.0));
    assert_eq!(verdict(r#"{"measure":"mean","max_change":"5 %"}"#, &d, Some(&r)), Verdict::Fail);
    assert_eq!(verdict(r#"{"measure":"mean","max_change":7,"min_change":-7}"#, &d, Some(&r)), Verdict::Pass);
    assert_eq!(verdict(r#"{"measure":"mean","min_change":-5}"#, &r, Some(&d)), Verdict::Fail);
    let l = &run(r#"{"measure":"mean","max_change":5}"#, &d, Some(&r))[0];
    assert!(l.text.contains("+6.00 % on the reference"), "{}", l.text);
    // No reference: never a pass.
    assert_eq!(verdict(r#"{"measure":"mean","max_change":5}"#, &d, None), Verdict::Unknown);
    let mut bad = device(1.0);
    bad[7] = lost(7);
    assert_eq!(verdict(r#"{"measure":"mean","max_change":5}"#, &d, Some(&bad)), Verdict::Unknown);
}

#[test]
fn lost_samples_never_pass() {
    let mut d = device(1.0);
    d[300_000] = lost(300_000);
    for (c, v) in [(r#"{"measure":"mean","max":1}"#, Verdict::Unknown), (r#"{"measure":"mean","max":0}"#, Verdict::Unknown), (r#"{"measure":"peak","max":1}"#, Verdict::Unknown),
        (r#"{"measure":"peak","max":"50 mA"}"#, Verdict::Fail), (r#"{"measure":"charge","max":"1 mC"}"#, Verdict::Fail), (r#"{"measure":"charge","min":"3 mC"}"#, Verdict::Unknown),
        (r#"{"measure":"time","min":0.9,"max":1.1}"#, Verdict::Pass), (r#"{"measure":"mean","to":0.5,"max":1}"#, Verdict::Pass)] {
        assert_eq!(verdict(c, &d, None), v, "{c}");
    }
}

#[test]
fn samples_not_measured_fail_nothing_and_count_as_time() {
    let none = |t: usize| Point { ok: false, skip: true, cause: pa_dsp::pair::Cause::Unmeasured, own: false, watts: 0.033, ..pt(t as u64, 0.01) };
    let mut d: Vec<Point> = (0..400_000).map(|t| if t % 4000 == 2015 { none(t) } else { pt(t as u64, 0.01) }).collect();
    let checks = r#"{"measure":"mean","max":1},{"measure":"peak","max":1},{"measure":"charge","min":"9.9999 mC","max":"10.0001 mC"},{"measure":"energy","min":"32.9999 mJ","max":"33.0001 mJ"}"#;
    assert!(run(checks, &d, None).iter().all(|l| l.verdict == Verdict::Pass));
    // One lost among them is still said.
    d[300_000] = lost(300_000);
    let l = run(checks, &d, None);
    assert!(l.iter().all(|l| l.verdict == Verdict::Unknown && l.text.contains(" 1 samples lost.")), "{}", l[0].text);
    // More than a short pause: the span is not known, and it is not called lost.
    d[300_000] = Point { skip: false, ..none(300_000) };
    let l = run(checks, &d, None);
    assert!(l.iter().all(|l| l.verdict == Verdict::Unknown && l.text.contains(" 1 samples not measured.")), "{}", l[0].text);
}

#[test]
fn a_recording_shorter_than_the_window_is_unknown() {
    assert_eq!(verdict(r#"{"measure":"mean","to":2,"max":1}"#, &device(1.0), None), Verdict::Unknown);
    assert_eq!(verdict(r#"{"measure":"mean","from":2,"max":1}"#, &device(1.0), None), Verdict::Unknown);
    assert_eq!(verdict(r#"{"measure":"mean","max":1}"#, &[], None), Verdict::Unknown);
    assert_eq!(verdict(r#"{"measure":"mean","to":1,"max":1}"#, &device(1.0), None), Verdict::Pass);
}

#[test]
fn a_pause_of_the_adc_keeps_the_time_over_the_level() {
    let mut d = device(1.0);
    for t in 201_000..201_005 {
        d[t] = Point { skip: true, ..lost(t as u64) };
    }
    let l = &run(r#"{"measure":"time","above":"10 mA","max":1}"#, &d, None)[0];
    assert!((l.value.unwrap() - 0.01).abs() < 1e-12);
    assert_eq!(l.verdict, Verdict::Pass);
}

#[test]
fn dates() {
    assert_eq!([source::date(0), source::date(11_016), source::date(20_809)], [(1970, 1, 1), (2000, 2, 29), (2026, 12, 22)]);
}

/// Frames of the nominal chain: V and LOW samples in turn, `k` sets the current code.
fn frames(n: u32, skip: Option<u32>) -> Vec<u8> {
    let mut out = Vec::new();
    for q in (0..n).filter(|q| Some(*q) != skip) {
        let codes: Vec<u16> = (0..2048).map(|k| if k % 2 == 1 { 20_000 } else { 12_000 }).collect();
        let flags: Vec<u8> = (0..2048).map(|k| if k % 2 == 1 { 3 } else { 0 }).collect();
        out.extend(encode_frame(&Header { proto: 1, seq: q, run: 1, first: q * 2048, count: 2048, sps: 800_000, flags: 0x10, ..Default::default() }, &codes, &flags));
    }
    out
}
fn temp(name: &str) -> PathBuf {
    let d = std::env::temp_dir().join(format!("pa-test-{}", std::process::id()));
    std::fs::create_dir_all(&d).unwrap();
    d.join(name)
}
fn save(name: &str, bytes: &[u8]) -> PathBuf {
    let p = temp(name);
    let mut b = format!("{}{{\"app\":\"PowerAnalyzer\"}}\n", source::MAGIC).into_bytes();
    b.extend_from_slice(bytes);
    std::fs::write(&p, b).unwrap();
    p
}
fn figs(p: &Path) -> Value {
    let mut w = Vec::new();
    figures(&Opt { file: Some(p.into()), ..Default::default() }, &mut w).unwrap();
    serde_json::from_slice(&w).unwrap()
}

#[test]
fn a_file_with_a_hole_says_so() {
    let whole = figs(&save("a.pacap", &frames(40, None)));
    assert_eq!((whole["lost"].as_u64(), whole["samples"].as_u64()), (Some(0), Some(40 * 1024 - 1))); // the first has no voltage yet
    let hole = figs(&save("b.pacap", &frames(40, Some(20))));
    assert_eq!((hole["broken_frames"].as_u64(), whole["broken_frames"].as_u64()), (Some(1), Some(0)));
    let l = temp("hole.json");
    std::fs::write(&l, r#"{"checks":[{"measure":"mean","max":1},{"measure":"peak","max":0}]}"#).unwrap();
    let mut w = Vec::new();
    assert_eq!(test(&Opt { limits: Some(l), file: Some(temp("b.pacap")), ..Default::default() }, &mut w), Ok(false));
    let t = String::from_utf8(w).unwrap();
    assert!(t.starts_with("UNKNOWN Mean") && t.contains("1 frames broken") && t.contains("FAIL    Peak"), "{t}");
    // Samples the unit says it lost: gap points that keep their time.
    let mut b = frames(10, None);
    let mut late = frames(11, None).split_off(b.len());
    late[28..32].copy_from_slice(&4096u32.to_le_bytes());
    b.extend(late);
    let gap = figs(&save("g.pacap", &b));
    assert_eq!((gap["lost"].as_u64(), gap["seconds"].as_f64()), (Some(2048), Some((11.0 * 1024.0 + 2048.0) / SPS)));
    // 3 s of them: every one counts, not only those at the ends of the hole.
    let mut b = frames(10, None);
    let mut late = frames(11, None).split_off(b.len());
    late[28..32].copy_from_slice(&2_400_000u32.to_le_bytes());
    b.extend(late);
    let long = save("l.pacap", &b);
    let gap = figs(&long);
    assert_eq!((gap["lost"].as_u64(), gap["seconds"].as_f64()), (Some(1_200_000), Some((11.0 * 1024.0 + 1_200_000.0) / SPS)));
    let l = temp("long.json");
    std::fs::write(&l, r#"{"checks":[{"measure":"mean","from":1,"to":1.4,"max":1}]}"#).unwrap();
    let mut w = Vec::new();
    assert_eq!(test(&Opt { limits: Some(l), file: Some(long), ..Default::default() }, &mut w), Ok(false));
    assert!(String::from_utf8(w).unwrap().starts_with("UNKNOWN"));
    // Three frames gone before one without samples: the output was switched off meanwhile.
    let mut b = frames(10, None);
    b.extend(encode_frame(&Header { proto: 1, seq: 13, run: 1, sps: 800_000, ..Default::default() }, &[], &[]));
    b.extend(frames(20, None).split_off(14 * (b.len() - 64) / 10));
    let idle = figs(&save("i.pacap", &b));
    assert_eq!((idle["lost"].as_u64(), idle["seconds"].as_f64()), (Some(3 * 1024), Some(19.0 * 1024.0 / SPS)));
    std::fs::write(temp("c.pacap"), "hello").unwrap();
    assert!(read_file(&temp("c.pacap"), &mut |_| {}, &mut |_| {}).is_err());
}

/// Saved in parts of any length: the figures are those of the whole recording, from whichever part.
#[test]
fn a_recording_in_parts_is_read_whole() {
    let all = frames(60, None);
    let mut whole = figs(&save("whole.pacap", &all));
    let put = |name: &str, part: u64, started: &str, b: &[u8]| {
        let p = temp(name);
        let h = serde_json::json!({"app": "PowerAnalyzer", "started": started, "part": part});
        std::fs::write(&p, [format!("{}{h}\n", crate::source::MAGIC).as_bytes(), b].concat()).unwrap();
        p
    };
    let (a, b) = (all.len() / 3 + 11, all.len() / 3 * 2 + 5); // in the middle of a frame
    let one = put("s-p01.pacap", 1, "x", &all[..a]);
    let two = put("s-p02.pacap", 2, "x", &all[a..b]);
    let three = put("s-p03.pacap", 3, "x", &all[b..]);
    for p in [&one, &two, &three] {
        let mut f = figs(p);
        for x in [&mut f, &mut whole] {
            x.as_object_mut().unwrap().retain(|k, _| k != "file" && k != "header");
        }
        assert_eq!(f, whole);
    }
    let err = |p: &std::path::Path| read_file(p, &mut |_| {}, &mut |_| {}).unwrap_err();
    put("s-p02.pacap", 2, "y", &all[a..b]);
    assert!(err(&one).contains("another recording"));
    std::fs::remove_file(&two).unwrap();
    assert!(err(&one).contains("part 2 missing"), "{}", err(&one));
    assert!(err(&put("t.pacap", 2, "x", &all[..a])).contains("one part"));
}

/// A unit on this PC: SCPI and the stream, `n` frames and then `hang`.
fn unit(fault: &'static str, out: &'static str, n: u32, hang: bool) -> String {
    let (a, b) = (TcpListener::bind("127.0.0.1:0").unwrap(), TcpListener::bind("127.0.0.1:0").unwrap());
    let p = format!("{},{}", a.local_addr().unwrap().port(), b.local_addr().unwrap().port());
    std::thread::spawn(move || {
        for s in a.incoming().flatten() {
            let mut w = s.try_clone().unwrap();
            for line in BufReader::new(s).lines().map_while(Result::ok) {
                let r: Vec<&str> = line.split(';').filter_map(|c| match c {
                    "*IDN?" => Some("PowerAnalyzer,Fake,7,1.2"),
                    "OUTP?" => Some(out),
                    "VOLT?" => Some("3.3"),
                    "CURR:LIM?" => Some("0.5"),
                    "SYST:FAUL?" => Some(fault),
                    "SYST:ERR?" => Some("0,\"No error\""),
                    "*STB?" | "*OPC?" => Some("1"),
                    _ => None,
                }).collect();
                let _ = w.write_all(format!("{}\n", r.join(";")).as_bytes());
            }
        }
    });
    std::thread::spawn(move || {
        for mut s in b.incoming().flatten() {
            let _ = s.write_all(&frames(n, None));
            // still there, without samples
            for seq in (n..n + 100).filter(|_| hang) {
                let _ = s.write_all(&encode_frame(&Header { proto: 1, seq, run: 1, first: n * 2048, sps: 800_000, ..Default::default() }, &[], &[]));
                std::thread::sleep(std::time::Duration::from_millis(200));
            }
        }
    });
    p
}

/// One test: the ports are in the environment, shared by all.
#[test]
fn from_a_unit() {
    let go = |ports: String, seconds: f64, out: Option<&Path>| {
        std::env::set_var("PA_TEST_PORTS", ports);
        let mut n = 0u64;
        read_unit("127.0.0.1", seconds, out, &mut |_| {}, &mut |_| n += 1).map(|a| (n, a))
    };
    let f = temp("live.pacap");
    let _ = std::fs::remove_file(&f);
    let ok = "0,\"No fault\"";
    let (n, a) = go(unit(ok, "1", 200, true), 0.25, Some(&f)).unwrap();
    assert_eq!((n, a.header["unit"].as_str(), a.header["setV"].as_f64()), (100_000, Some("PowerAnalyzer Fake 7"), Some(3.3)));
    let back = figs(&f);
    assert!(back["samples"].as_u64().unwrap() >= 99_999 && back["lost"] == 0, "{back}");
    assert_eq!(back["header"]["limitA"], 0.5);
    assert!(go(unit(ok, "1", 200, true), 0.25, Some(&f)).unwrap_err().contains("live.pacap"), "an old recording is never written over");
    let g = temp("fault.pacap");
    let _ = std::fs::remove_file(&g);
    assert_eq!(go(unit("35,\"Current limit trip\"", "1", 200, true), 0.1, Some(&g)).unwrap_err(), "Recording refused: clear the fault first. 35,\"Current limit trip\"");
    assert!(!g.exists(), "refused before a file is made");
    assert_eq!(go(unit(ok, "0", 200, true), 0.1, None).unwrap_err(), "The output is off.");
    assert_eq!(go(unit(ok, "1", 10, false), 1.0, None).unwrap_err(), "The unit closed the stream.");
    assert_eq!(go(unit(ok, "1", 10, true), 1.0, None).unwrap_err(), "No samples for 5 s.");
}

#[test]
fn the_whole_command() {
    let rec = save("t.pacap", &frames(40, None));
    let mean = figs(&rec)["mean_amps"].as_f64().unwrap();
    let go = |limits: String| {
        let l = temp("l.json");
        std::fs::write(&l, limits).unwrap();
        let mut w = Vec::new();
        let r = test(&Opt { limits: Some(l), file: Some(rec.clone()), ..Default::default() }, &mut w);
        (r, String::from_utf8(w).unwrap())
    };
    let (r, t) = go(format!(r#"{{"reference":"t.pacap","checks":[{{"measure":"mean","max":{}}},{{"measure":"peak","max_change":1}}]}}"#, mean * 1.01));
    assert_eq!(r, Ok(true), "{t}");
    assert!(t.starts_with("PASS    Mean current") && t.contains("2 of 2 passed") && t.contains("uncorrected"), "{t}");
    let (r, t) = go(format!(r#"{{"checks":[{{"measure":"mean","max":{}}},{{"measure":"peak","max":1}}]}}"#, mean * 0.99));
    assert_eq!(r, Ok(false));
    assert!(t.starts_with("FAIL    Mean current") && t.contains("1 of 2 passed"), "{t}");
    assert!(go(r#"{"reference":"none.pacap","checks":[{"measure":"mean","max_change":1}]}"#.into()).0.unwrap_err().contains("none.pacap"));
    let a = |s: &str| options(&s.split(' ').map(String::from).collect::<Vec<_>>());
    assert!(a("l.json --file a --unit b").is_err() && a("l.json").is_err() && a("l.json --file a --sec 3").is_err() && a("--file a --seconds 3").is_err());
    assert_eq!(a("l.json --unit h --seconds 500ms").unwrap().seconds, Some(0.5));
}

#[test]
fn samples_as_floats() {
    let rec = save("s.pacap", &frames(4, None));
    let mut w = Vec::new();
    samples(&Opt { file: Some(rec.clone()), from: 0.001, to: Some(0.003), ..Default::default() }, &mut w).unwrap();
    let k = w.iter().position(|b| *b == b'\n').unwrap();
    let head: Value = serde_json::from_slice(&w[..k]).unwrap();
    assert_eq!(head["rate"], 400_000.0);
    let x: Vec<f64> = w[k + 1..].chunks(8).map(|b| f64::from_le_bytes(b.try_into().unwrap())).collect();
    assert_eq!(x.len(), 800 * 3);
    assert_eq!((x[0], x[x.len() - 3]), (0.001, 1199.0 / SPS));
    let mean = x.chunks(3).map(|c| c[1]).sum::<f64>() / 800.0;
    assert!((mean / figs(&rec)["mean_amps"].as_f64().unwrap() - 1.0).abs() < 1e-9);
}

/// The device() signal as the app's Export writes it. `per`: samples to a line, 1 every sample.
fn csv(name: &str, per: usize, top: bool, samples: bool) -> PathBuf {
    let d = device(1.0);
    let mut s = String::new();
    if top {
        s += "# PowerAnalyzer: 0.1.0\n# Unit: Fake 7\n# Firmware: 26.313\n# Started: 2026-12-23T08:00:00.000Z\n# Set voltage: 3.3 V\n# Current limit: 0.5 A\n# Range: Auto\n# Calibration: -\n# Sample rate: 400000 samples per second\n";
        s += &if per > 1 { format!("# Averaging: Mean, min and max of {} ms\n", per as f64 / 400.0) } else { "# Averaging: None\n".into() };
    }
    s += &if per > 1 { format!("Time s,Current mean A,Current min A,Current max A,Voltage mean V,Voltage min V,Voltage max V,Power mean W,Range,{}Gap\n", if samples { "Samples," } else { "" }) } else { "Time s,Current A,Voltage V,Range,Gap\n".into() };
    for c in d.chunks(per) {
        let t = c[0].t as f64 / SPS + 5.0;
        let m = c.iter().map(|p| p.amps).sum::<f64>() / c.len() as f64;
        s += &if per > 1 {
            let x = c.iter().map(|p| p.amps).fold((f64::MAX, f64::MIN), |a, v| (a.0.min(v), a.1.max(v)));
            format!("{t:.7},{m:.9},{},{},3.3,3.3,3.3,{:.9},0,{}0\n", x.0, x.1, m * 3.3, if samples { format!("{},", c.len()) } else { String::new() })
        } else {
            format!("{t:.7},{m},3.3,0,0\n")
        };
    }
    let p = temp(name);
    std::fs::write(&p, s).unwrap();
    p
}

#[test]
fn a_csv_with_and_without_its_settings_reads_the_same() {
    for (per, tag) in [(1, "all"), (400, "avg"), (300, "short")] {
        let (a, b) = (figs(&csv(&format!("{tag}-top.csv"), per, true, true)), figs(&csv(&format!("{tag}-bare.csv"), per, false, true)));
        assert_eq!((a["header"]["setV"].as_f64(), a["header"]["limitA"].as_f64(), a["header"]["unit"].as_str(), a["header"].get("calibration")), (Some(3.3), Some(0.5), Some("Fake 7"), None));
        for (k, w) in [("mean_amps", 1.99e-3), ("peak_amps", 0.1), ("coulombs", 1.99e-3), ("joules", 1.99e-3 * 3.3), ("lowest_volts", 3.3), ("seconds", 1.0), ("samples", 400_000.0)] {
            assert_eq!(a[k], b[k], "{tag} {k}");
            assert!((a[k].as_f64().unwrap() / w - 1.0).abs() < 1e-6, "{tag} {k} {}", a[k]);
        }
        assert_eq!((a["lost"].as_u64(), a["corrected"].as_bool()), (Some(0), None));
    }
    // An older export has no Samples column.
    assert!((figs(&csv("old.csv", 400, false, false))["coulombs"].as_f64().unwrap() / 1.99e-3 - 1.0).abs() < 1e-6);
}

/// One sample in 4,000 not measured counts as time, 100 lost ones do not, a run of 100 not measured neither.
#[test]
fn a_csv_tells_pauses_from_lost_samples() {
    let (mut all, mut avg) = ("Time s,Current A,Gap\n".to_string(), "Time s,Current mean A,Current min A,Current max A,Samples,Lost,Skipped,Not measured,Gap\n".to_string());
    for t in 0..40_000 {
        let g = if (8000..8100).contains(&t) { 1 } else if t % 4000 == 2015 || (20_000..20_100).contains(&t) { 4 } else { 0 };
        all += &format!("{:.7},{},{g}\n", t as f64 / SPS, if g > 0 { "" } else { "0.01" });
    }
    for b in 0..10 {
        let (lost, un, gap) = match b { 2 => (100, 1, 100), 5 => (0, 101, 100), _ => (0, 1, 0) };
        avg += &format!("{:.7},0.01,0.01,0.01,{},{lost},0,{un},{gap}\n", b as f64 / 100.0, 4000 - lost - un);
    }
    for (n, s) in [("p-all.csv", all), ("p-avg.csv", avg)] {
        let p = temp(n);
        std::fs::write(&p, s).unwrap();
        let f = figs(&p);
        // Sample by sample a pause of one has the value on the line between its neighbours (pa-dsp pair.rs, 12-28).
        let (un, ok) = if n == "p-all.csv" { (100, 39_800) } else { (110, 39_790) };
        assert_eq!((f["lost"].as_u64(), f["not_measured"].as_u64(), f["samples"].as_u64()), (Some(100), Some(un), Some(ok)), "{n}");
        // the longer run is a gap, as in the raw samples
        assert!((f["coulombs"].as_f64().unwrap() / (0.01 * 39_800.0 / SPS) - 1.0).abs() < 1e-9, "{n} {}", f["coulombs"]);
    }
}

#[test]
fn a_csv_is_judged() {
    let l = temp("csv.json");
    let go = |p: PathBuf, checks: &str| {
        std::fs::write(&l, format!("{{\"checks\":[{checks}]}}")).unwrap();
        let mut w = Vec::new();
        let _ = test(&Opt { limits: Some(l.clone()), file: Some(p), ..Default::default() }, &mut w).unwrap();
        String::from_utf8(w).unwrap()
    };
    let c = r#"{"measure":"mean","max":"2 mA"},{"measure":"peak","max":"99 mA"},{"measure":"time","above":"10 mA","min":"9 ms","max":"11 ms"},{"measure":"mean","from":0.5,"to":0.51,"min":"99 mA"}"#;
    for t in [go(csv("j1.csv", 1, true, true), c), go(csv("j2.csv", 400, true, true), c)] {
        assert!(t.starts_with("PASS") && t.contains("\nFAIL    Peak") && t.contains("PASS    Time above 10.00 mA 10.00 ms") && t.contains("3 of 4 passed") && !t.contains("uncorrected"), "{t}");
    }
    // Blocks of 7.5 ms: the 10 ms over the level lie inside two of them. The window cuts them too.
    let t = go(csv("j3.csv", 3000, false, true), r#"{"measure":"time","above":"10 mA","min":"9 ms","max":"11 ms"},{"measure":"time","above":"10 mA","max":"20 ms"},{"measure":"mean","from":0.5,"to":0.51,"max":1},{"measure":"time","above":"10 mA","min":"16 ms"}"#);
    assert!(t.contains("UNKNOWN Time above 10.00 mA") && t.contains("too long to tell") && t.contains("UNKNOWN Mean") && t.contains("cuts a block") && t.contains("PASS    Time above 10.00 mA"), "{t}");
    let mut w = Vec::new();
    assert!(samples(&Opt { file: Some(temp("j2.csv")), ..Default::default() }, &mut w).unwrap_err().contains("means"));
    let mut w = Vec::new();
    samples(&Opt { file: Some(temp("j1.csv")), ..Default::default() }, &mut w).unwrap();
    assert_eq!(w.len() - w.iter().position(|b| *b == b'\n').unwrap() - 1, 400_000 * 24);
    let g = temp("gap.csv");
    std::fs::write(&g, "Time s,Current A,Voltage V,Range,Gap\n0,1,3,0,0\n0.0000025,,,,1\n0.0000050,1,3,0,0\n0.0000125,1,3,0,0\n").unwrap();
    assert_eq!((figs(&g)["lost"].as_u64(), figs(&g)["samples"].as_u64()), (Some(3), Some(3)));
    std::fs::write(&g, "Clock time,Current A,Voltage V,Range,Gap\n2026-12-23 23:59:59.9999975,1,3,0,0\n2026-12-24 00:00:00.0000000,1,3,0,0\n").unwrap();
    assert_eq!((figs(&g)["lost"].as_u64(), figs(&g)["samples"].as_u64()), (Some(0), Some(2)));
    std::fs::write(&g, "a,b\n1,2\n").unwrap();
    assert!(read_file(&g, &mut |_| {}, &mut |_| {}).unwrap_err().contains("no time column"));
}

/// A recording of means gives the figures of the raw samples it was made from, and has no samples to give.
#[test]
fn means_have_the_figures_of_their_samples() {
    let raw = save("raw4.pacap", &frames(40, None));
    let mut red = pa_dsp::Reducer::new(1000, pa_dsp::AvgMode::Mean);
    let mut out = Vec::new();
    read_file(&raw, &mut |_| {}, &mut |i| if let Item::Point(p) = i { red.push(p, &mut out) }).unwrap();
    red.flush(&mut out);
    let mut b = format!("{}{}\n", crate::rows::MAGIC, r#"{"app":"PowerAnalyzer","rows":{"every":400,"rate":1000,"counters":[1,0,1,0,0,0,0,9,0,0],"corrected":true}}"#).into_bytes();
    for x in &out {
        for v in [x.t as f64, x.amps, x.volts, x.watts] {
            b.extend(v.to_le_bytes());
        }
        for v in [x.amps_min, x.amps_max, x.volts_min, x.volts_max, x.watts_min, x.watts_max] {
            b.extend((v as f32).to_le_bytes());
        }
        for c in [x.ok, x.gaps, x.lost, x.skipped, x.unmeasured] {
            b.extend((c as u16).to_le_bytes());
        }
        b.extend([x.range, u8::from(x.v_only > 0)]);
        b.extend(x.fill_a.to_le_bytes());
        b.extend(x.fill_w.to_le_bytes());
        b.extend([0; 4]);
    }
    b.extend([7; 30]); // cut by a crash
    let means = temp("means4.pacap");
    std::fs::write(&means, &b).unwrap();
    let (r, m) = (figs(&raw), figs(&means));
    for k in ["samples", "lost", "skipped", "not_measured", "broken_frames"] {
        assert_eq!(r[k], m[k], "{k}");
    }
    for k in ["coulombs", "joules", "mean_amps", "mean_volts", "peak_amps", "min_amps", "seconds"] {
        let (a, c) = (r[k].as_f64().unwrap(), m[k].as_f64().unwrap());
        assert!((a - c).abs() <= 1e-7 * a.abs(), "{k} {a} {c}");
    }
    let mut w = Vec::new();
    assert!(samples(&Opt { file: Some(means), ..Default::default() }, &mut w).unwrap_err().contains("means"));
}

fn cli(a: &[&str]) -> Option<i32> {
    super::cli(&std::iter::once("pa").chain(a.iter().copied()).map(String::from).collect::<Vec<_>>())
}
fn text(p: &Path) -> String {
    std::fs::read_to_string(p).unwrap()
}

#[test]
fn reports_of_a_test() {
    let rec = save("rep.pacap", &frames(200, None));
    let lim = temp("rep-limits.json");
    std::fs::write(&lim, r#"{"checks":[{"measure":"mean","max":1,"name":"a <b> & \"c\" | d"},{"measure":"peak","max":"1 nA"},{"measure":"mean","to":60,"max":1}]}"#).unwrap();
    let (x, m) = (temp("rep.xml"), temp("rep.md"));
    let s = |p: &Path| p.to_str().unwrap().to_string();
    assert_eq!(cli(&["test", &s(&lim), "--file", &s(&rec), "--junit", &s(&x), "--md", &s(&m)]), Some(1));
    let (x, m) = (text(&x), text(&m));
    assert!(x.contains(r#"<testsuite name="rep-limits" tests="3" failures="1" errors="1">"#), "{x}");
    assert!(x.contains(r#"name="a &lt;b&gt; &amp; &quot;c&quot; | d""#), "{x}");
    assert!(x.contains(r#"type="FAIL""#) && x.contains(r#"type="UNKNOWN""#), "{x}");
    assert!(m.contains("FAIL: 1 of 3 passed") && m.contains("| PASS | a &lt;b> & \"c\" \\| d |") && m.contains("Recording: rep.pacap"), "{m}");
    // No folders in a report.
    let dir = s(temp("x").parent().unwrap());
    assert!(!x.contains(&dir) && !m.contains(&dir));
}

#[test]
fn a_test_that_did_not_run_leaves_no_old_report() {
    let lim = temp("err-limits.json");
    std::fs::write(&lim, r#"{"checks":[{"measure":"mean","max":1}]}"#).unwrap();
    let (x, m) = (temp("err.xml"), temp("err.md"));
    std::fs::write(&x, "old").unwrap();
    let s = |p: &Path| p.to_str().unwrap().to_string();
    assert_eq!(cli(&["test", &s(&lim), "--file", &s(&temp("none.pacap")), "--junit", &s(&x), "--md", &s(&m)]), Some(1));
    assert!(text(&x).contains(r#"tests="1" failures="0" errors="1""#) && text(&x).contains(r#"type="ERROR""#));
    assert!(text(&m).contains("ERROR: "));
    // A report never replaces what the test reads; --junit is for test only.
    assert_eq!(cli(&["test", &s(&lim), "--file", &s(&temp("none.pacap")), "--junit", &s(&lim)]), Some(1));
    assert!(text(&lim).starts_with('{'));
    assert_eq!(cli(&["figures", "--file", &s(&temp("none.pacap")), "--md", &s(&m)]), Some(2));
}
