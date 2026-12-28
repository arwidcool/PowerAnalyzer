//! Scripted tests: `poweranalyzer test limits.json` judges a recording, from a file or made now from the unit, prints
//! one line per check and ends with 0 when all passed, else 1. `record`, `samples` and `figures` serve clients/poweranalyzer.py.
//! The unit's settings are never changed.

pub mod csv;
pub mod limits;
mod report;
mod rows;
pub mod source;

use limits::{judge, parse, Item, Judge, Span, Verdict};
use serde_json::{json, Value};
use source::{read_file, read_unit, About};
use std::io::Write;
use std::path::{Path, PathBuf};

const SPS: f64 = pa_dsp::SPS_CHANNEL as f64;
const USAGE: &str = "poweranalyzer test limits.json --file rec.pacap | --unit ADDRESS [--seconds 10] [--out rec.pacap] [--ref good.pacap] [--json] [--junit report.xml] [--md report.md]
poweranalyzer record --unit ADDRESS [--seconds 10] [--out rec.pacap]
poweranalyzer figures --file rec.pacap [--from 0] [--to 5]
poweranalyzer samples --file rec.pacap | --unit ADDRESS [--seconds 10] [--from 0] [--to 5]";

pub fn usage() -> i32 {
    eprintln!("{USAGE}");
    2
}

#[derive(Default, Debug)]
struct Opt {
    limits: Option<PathBuf>,
    file: Option<PathBuf>,
    unit: Option<String>,
    refer: Option<PathBuf>,
    out: Option<PathBuf>,
    seconds: Option<f64>,
    from: f64,
    to: Option<f64>,
    json: bool,
    junit: Option<PathBuf>,
    md: Option<PathBuf>,
}

fn options(a: &[String]) -> Result<Opt, String> {
    let mut o = Opt::default();
    let mut it = a.iter();
    while let Some(k) = it.next() {
        let mut val = || it.next().ok_or(format!("{k} needs a value."));
        let secs = |s: &String| limits::quantity(&json!(s), "s").ok().filter(|x| *x >= 0.0).ok_or(format!("{s} is not a time."));
        match k.as_str() {
            "--file" => o.file = Some(val()?.into()),
            "--unit" => o.unit = Some(val()?.clone()),
            "--ref" => o.refer = Some(val()?.into()),
            "--out" => o.out = Some(val()?.into()),
            "--seconds" => o.seconds = Some(secs(val()?)?).filter(|x| *x > 0.0),
            "--from" => o.from = secs(val()?)?,
            "--to" => o.to = Some(secs(val()?)?),
            "--json" => o.json = true,
            "--junit" => o.junit = Some(val()?.into()),
            "--md" => o.md = Some(val()?.into()),
            x if !x.starts_with('-') && o.limits.is_none() => o.limits = Some(x.into()),
            x => return Err(format!("Unknown {x}.")),
        }
    }
    if o.file.is_some() == o.unit.is_some() {
        return Err("Give --file or --unit.".into());
    }
    if o.file.is_some() && (o.out.is_some() || o.seconds.is_some()) {
        return Err("--seconds and --out go with --unit.".into());
    }
    Ok(o)
}

fn read(o: &Opt, out: Option<&Path>, start: &mut dyn FnMut(&Value), f: &mut dyn FnMut(Item)) -> Result<About, String> {
    match (&o.file, &o.unit) {
        (Some(p), _) => read_file(p, start, f),
        (_, Some(h)) => read_unit(h, o.seconds.unwrap_or(10.0), out, start, f),
        _ => Err("Give --file or --unit.".into()),
    }
}

/// What a test found.
struct Done {
    lines: Vec<limits::Line>,
    about: About,
    out: Option<PathBuf>,
}

fn run_test(o: &Opt) -> Result<Done, String> {
    let p = o.limits.as_ref().ok_or("No file of limits.")?;
    let (checks, named) = parse(&std::fs::read_to_string(p).map_err(|e| format!("{}: {e}", p.display()))?)?;
    // A name in the file is beside the file.
    let refer = o.refer.clone().or(named.map(|n| p.parent().unwrap_or(Path::new("")).join(n)));
    let wants = checks.iter().any(|c| c.b.min_change.is_some() || c.b.max_change.is_some());
    let mut refs = None;
    if let (true, Some(r)) = (wants, &refer) {
        let mut j = Judge::new(checks.clone());
        j.broken = read_file(r, &mut |_| {}, &mut |x| j.take(x))?.broken;
        refs = Some(j);
    }
    let out = o.unit.as_ref().map(|_| o.out.clone().unwrap_or_else(source::new_name));
    let mut j = Judge::new(checks);
    let about = read(o, out.as_deref(), &mut |_| {}, &mut |x| j.take(x))?;
    j.broken = about.broken;
    Ok(Done { lines: judge(&j, refs.as_ref()), about, out })
}

/// A report never goes over a file the test reads or records to.
fn report_paths(o: &Opt) -> Result<(), String> {
    let same = |a: &Path, b: &Path| a == b || matches!((a.canonicalize(), b.canonicalize()), (Ok(x), Ok(y)) if x == y);
    for p in o.junit.iter().chain(&o.md) {
        if [&o.limits, &o.file, &o.refer, &o.out].into_iter().flatten().any(|x| same(p, x)) {
            return Err(format!("{}: a report cannot replace an input.", p.display()));
        }
    }
    match (&o.junit, &o.md) {
        (Some(a), Some(b)) if same(a, b) => Err("--junit and --md need two files.".into()),
        _ => Ok(()),
    }
}

fn write_reports(o: &Opt, r: &Result<Done, String>) -> Result<(), String> {
    let Some(limits) = o.limits.as_deref() else { return Ok(()) };
    let mut notes = Vec::new();
    if let Ok(d) = r {
        if d.about.corrected == Some(false) {
            notes.push("Readings uncorrected: no calibration in the recording.".to_string());
        }
    }
    let report = report::Report {
        limits,
        source: r.as_ref().ok().and_then(|d| d.out.as_deref().or(o.file.as_deref())),
        lines: r.as_ref().map_or(&[], |d| &d.lines),
        error: r.as_ref().err().map(String::as_str),
        notes: &notes,
    };
    for (path, text) in [(&o.junit, report.junit()), (&o.md, report.markdown())] {
        if let Some(p) = path {
            std::fs::write(p, text).map_err(|e| format!("{}: {e}", p.display()))?;
        }
    }
    Ok(())
}

fn test(o: &Opt, w: &mut dyn Write) -> Result<bool, String> {
    report_paths(o)?;
    let r = run_test(o);
    // Also when the test did not run: an old report must not stand as this run's.
    let written = write_reports(o, &r);
    let Done { lines, about, out } = r?;
    written?;
    let n = lines.iter().filter(|l| l.verdict == Verdict::Pass).count();
    let word = |v| match v {
        Verdict::Pass => "PASS",
        Verdict::Fail => "FAIL",
        Verdict::Unknown => "UNKNOWN",
    };
    let io = |e: std::io::Error| format!("Output: {e}");
    if o.json {
        let l: Vec<Value> = lines.iter().map(|l| json!({"result": word(l.verdict), "name": l.name, "value": l.value, "reference": l.reference, "text": l.text})).collect();
        writeln!(w, "{}", json!({"ok": n == lines.len(), "checks": l, "corrected": about.corrected, "broken_frames": about.broken, "file": out.as_ref().or(o.file.as_ref())})).map_err(io)?;
    } else {
        for l in &lines {
            writeln!(w, "{:<8}{}", word(l.verdict), l.text).map_err(io)?;
        }
        if about.corrected == Some(false) {
            writeln!(w, "Readings uncorrected: no calibration in the recording.").map_err(io)?;
        }
        if let Some(f) = &out {
            writeln!(w, "Recorded {}", f.display()).map_err(io)?;
        }
        writeln!(w, "{n} of {} passed", lines.len()).map_err(io)?;
    }
    Ok(n == lines.len())
}

/// One JSON line, then for each sample its time, current and voltage as 8 byte floats, little-endian. NaN: no value.
fn samples(o: &Opt, w: &mut dyn Write) -> Result<bool, String> {
    let mut buf: Vec<u8> = Vec::with_capacity(1 << 17);
    let gone = std::cell::Cell::new(false);
    let mut means = false;
    let w = std::cell::RefCell::new(w);
    let put = |b: &mut Vec<u8>| {
        // the reader has enough: the pipe is closed
        let mut w = w.borrow_mut();
        if w.write_all(b).and_then(|()| w.flush()).is_err() {
            gone.set(true);
        }
        b.clear();
    };
    let r = read(o, o.out.as_deref(), &mut |h| put(&mut format!("{}\n", json!({"rate": SPS, "header": h})).into_bytes()), &mut |x| {
        let p = match x {
            Item::Point(p) => p,
            Item::Block(b) => {
                // all lost: lines missing in a CSV
                means |= b.ok > 0;
                return;
            }
        };
        let t = p.t as f64 / SPS;
        if means || p.skip || t < o.from || o.to.is_some_and(|e| t >= e) || gone.get() {
            return;
        }
        let (a, v) = (if p.ok { p.amps } else { f64::NAN }, if p.ok || p.v_only { p.volts } else { f64::NAN });
        for x in [t, a, v] {
            buf.extend_from_slice(&x.to_le_bytes());
        }
        if buf.len() >= 24 * 4096 {
            put(&mut buf);
        }
    });
    if means {
        return Err("This file holds means, no samples.".into());
    }
    put(&mut buf);
    r.map(|_| true)
}

fn figures(o: &Opt, w: &mut dyn Write) -> Result<bool, String> {
    let mut s = Span::default();
    let about = read(o, None, &mut |_| {}, &mut |x| match x {
        Item::Point(p) => {
            let t = p.t as f64 / SPS;
            if t >= o.from && o.to.is_none_or(|e| t < e) {
                s.push(p, None);
            }
        }
        Item::Block(b) => s.window(b, o.from, o.to, None),
    })?;
    let mut v = s.json();
    v["corrected"] = json!(about.corrected);
    v["broken_frames"] = json!(about.broken);
    v["header"] = about.header;
    writeln!(w, "{v}").map_err(|e| format!("Output: {e}"))?;
    Ok(true)
}

fn record(o: &Opt, w: &mut dyn Write) -> Result<bool, String> {
    if o.unit.is_none() {
        return Err("Give --unit.".into());
    }
    let out = o.out.clone().unwrap_or_else(source::new_name);
    read(o, Some(&out), &mut |_| {}, &mut |_| {})?;
    writeln!(w, "{}", out.display()).map_err(|e| format!("Output: {e}"))?;
    Ok(true)
}

/// The exit code when the program was started for one of these commands, else None.
pub fn cli(args: &[String]) -> Option<i32> {
    let f = match args.get(1).map(String::as_str) {
        Some("test") => test,
        Some("samples") => samples,
        Some("figures") => figures,
        Some("record") => record,
        _ => return None,
    };
    let mut w = std::io::stdout().lock();
    let only_test = |o: Opt| {
        if args[1] != "test" && (o.junit.is_some() || o.md.is_some()) {
            return Err("--junit and --md go with test.".to_string());
        }
        Ok(o)
    };
    let r = options(&args[2..]).and_then(only_test).map_err(|e| (e, 2)).and_then(|o| f(&o, &mut w).map_err(|e| (e, 1)));
    Some(match r {
        Ok(true) => 0,
        Ok(false) => 1,
        Err((e, c)) => {
            eprintln!("{e}");
            c
        }
    })
}

#[cfg(test)]
mod tests;
