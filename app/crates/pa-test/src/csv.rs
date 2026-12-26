//! A CSV made by the app's Export, with or without its settings lines: every sample, or the mean, min and max of blocks.
//! Its figures have the seven digits of the file. Times are counted from the first line.

use crate::limits::Item;
use crate::source::{date_days, About};
use pa_dsp::pair::{Cause, Pause};
use pa_dsp::{Block, Point};
use serde_json::{json, Map, Value};
use std::io::BufRead;

const SPS: f64 = pa_dsp::SPS_CHANNEL as f64;
/// Lines read before the length of a block is known, when no settings line tells it.
const AHEAD: usize = 64;

/// The columns, by name. None: not in the file.
#[derive(Default)]
struct Cols {
    time: usize,
    clock: bool,
    amps: Option<usize>,
    amin: Option<usize>,
    amax: Option<usize>,
    volts: Option<usize>,
    vmin: Option<usize>,
    watts: Option<usize>,
    range: Option<usize>,
    samples: Option<usize>,
    /// Lost, skipped, not measured: exports since 12-23. Gap is then a count, a flag before.
    kinds: Option<[usize; 3]>,
    gap: Option<usize>,
}

struct Line {
    t: f64,
    amps: f64,
    amin: f64,
    amax: f64,
    volts: f64,
    vmin: f64,
    watts: f64,
    range: u8,
    samples: Option<u32>,
    kinds: Option<[u32; 3]>,
    gap: u32,
}

fn cells(l: &str, sep: char) -> Vec<&str> {
    l.split(sep).map(|c| c.trim().trim_matches('"')).collect()
}
fn number(s: &str) -> Option<f64> {
    s.replace(',', ".").parse().ok()
}
/// Seconds since 1970 of "2026-12-23 09:15:30.1234567".
fn clock(s: &str) -> Option<f64> {
    let (d, h) = s.split_once(' ')?;
    let d: Vec<i64> = d.split('-').map(|x| x.parse().ok()).collect::<Option<_>>()?;
    let h: Vec<f64> = h.split(':').map(|x| x.parse().ok()).collect::<Option<_>>()?;
    match (d.as_slice(), h.as_slice()) {
        ([y, m, d], [h, n, s]) => Some(date_days(*y, *m, *d) as f64 * 86400.0 + h * 3600.0 + n * 60.0 + s),
        _ => None,
    }
}
fn columns(c: &[&str]) -> Result<Cols, String> {
    let at = |n: &str| c.iter().position(|x| x.eq_ignore_ascii_case(n));
    let time = at("Time s").or(at("Clock time")).ok_or("no time column.")?;
    let k = Cols {
        time,
        clock: at("Time s").is_none(),
        amps: at("Current A").or(at("Current mean A")),
        amin: at("Current min A"),
        amax: at("Current max A"),
        volts: at("Voltage V").or(at("Voltage mean V")),
        vmin: at("Voltage min V"),
        watts: at("Power mean W"),
        range: at("Range"),
        samples: at("Samples"),
        kinds: at("Lost").zip(at("Skipped")).zip(at("Not measured")).map(|((a, b), c)| [a, b, c]),
        gap: at("Gap"),
    };
    if k.amps.is_none() {
        return Err("no current column.".into());
    }
    if k.amin.is_some() != k.amax.is_some() || (at("Current mean A").is_some() && k.amin.is_none()) {
        return Err("no min and max of the current.".into());
    }
    Ok(k)
}
fn line(c: &[&str], k: &Cols, base: &mut Option<f64>) -> Option<Line> {
    let text = |i: Option<usize>| i.and_then(|i| c.get(i)).copied().unwrap_or("");
    let val = |i: Option<usize>| if text(i).is_empty() { Some(f64::NAN) } else { number(text(i)) };
    // Day numbers of clock times are large: counted from the first one, so no digit of a sample's time is lost.
    let t = if k.clock { clock(text(Some(k.time)))? } else { number(text(Some(k.time)))? };
    let t = t - *base.get_or_insert(t);
    Some(Line {
        t,
        amps: val(k.amps)?,
        amin: val(k.amin)?,
        amax: val(k.amax)?,
        volts: val(k.volts)?,
        vmin: val(k.vmin)?,
        watts: val(k.watts)?,
        range: val(k.range)?.max(0.0) as u8,
        samples: k.samples.map(|_| val(k.samples)).unwrap_or(Some(f64::NAN)).filter(|x| x.is_finite()).map(|x| x as u32),
        kinds: match k.kinds {
            Some(c) => Some([val(Some(c[0]))? as u32, val(Some(c[1]))? as u32, val(Some(c[2]))? as u32]),
            None => None,
        },
        gap: val(k.gap)?.max(0.0) as u32,
    })
}

/// "1 ms" of the Averaging line, in seconds.
fn length(s: &str) -> Option<f64> {
    crate::limits::quantity(&json!(s.rsplit_once(" of ")?.1), "s").ok()
}

/// The settings lines in the words of a recording's header.
fn told(h: &mut Map<String, Value>, l: &str) {
    let Some((k, v)) = l.trim_start_matches('#').trim().split_once(": ") else { return };
    if v == "-" {
        return;
    }
    let num = |u: &str| crate::limits::quantity(&json!(v), u).map_or(Value::Null, |x| json!(x));
    let (k, v) = match k {
        "Unit" => ("unit", json!(v)),
        "Firmware" => ("firmware", json!(v)),
        "Started" => ("started", json!(v)),
        "Set voltage" => ("setV", num("V")),
        "Current limit" => ("limitA", num("A")),
        "Range" => ("range", json!(v)),
        "Calibration" => ("calibration", json!(v)),
        "Averaging" => ("averaging", json!(v)),
        _ => return,
    };
    h.insert(k.into(), v);
}

struct Out<'a> {
    f: &'a mut dyn FnMut(Item),
    blocks: bool,
    per: u64,
    next: u64,
    /// Short pauses of the unit count for charge as in the raw samples.
    pause: Pause,
    pts: Vec<Point>,
}
impl Out<'_> {
    fn give(&mut self, l: &Line, last: bool) {
        let t = (l.t * SPS).round().max(0.0) as u64;
        if !self.blocks {
            if t > self.next {
                // lines taken out of the file
                self.pause.end(&mut self.pts);
                self.pass();
                let n = (t - self.next).min(u32::MAX as u64) as u32;
                (self.f)(Item::Block(&Block { t: self.next, n, gaps: n, lost: n, cause: Some(Cause::Lost), ..Default::default() }));
            }
            self.next = t + 1;
            let ok = l.gap == 0 && l.amps.is_finite();
            // Gap as in ui/src/state/gapkind.ts.
            let cause = match l.gap {
                2 => Cause::Skipped,
                3 | 4 => Cause::Unmeasured,
                _ => Cause::Lost,
            };
            let v_only = !ok && l.gap == 3;
            let p = Point { t, amps: l.amps, volts: l.volts, range: l.range, ok, skip: !ok && !v_only && cause != Cause::Lost, v_only, cause, own: false, watts: 0.0 };
            self.pause.push(p, &mut self.pts);
            self.pass();
            return;
        }
        if let Some([lost, skipped, unmeasured]) = l.kinds {
            let ok = l.samples.unwrap_or(0);
            // The short pauses count with the mean of their block, the file does not hold their neighbours.
            let quiet = if ok > 0 { (lost + skipped + unmeasured).saturating_sub(l.gap) as f64 } else { 0.0 };
            let fill = |x: f64| if quiet > 0.0 { x * quiet } else { 0.0 };
            (self.f)(Item::Block(&Block { n: (ok + lost + skipped + unmeasured).max(1), ok, fill_a: fill(l.amps), fill_w: fill(l.watts), gaps: l.gap, lost, skipped, unmeasured, ..Self::block(t, l) }));
            return;
        }
        // The last block may be a short one: its samples tell.
        let whole = self.per.min(u32::MAX as u64) as u32;
        let n = if last && l.gap == 0 { l.samples.map_or(whole, |s| s.min(whole)) } else { whole };
        let gaps = if l.gap == 0 { 0 } else { l.samples.map_or(1, |s| n.saturating_sub(s).max(1)) };
        let ok = if l.amps.is_finite() { l.samples.unwrap_or(n - gaps.min(n)) } else { 0 };
        (self.f)(Item::Block(&Block { n, ok, gaps, lost: gaps, ..Self::block(t, l) }));
    }
    fn pass(&mut self) {
        for p in self.pts.drain(..) {
            (self.f)(Item::Point(&p));
        }
    }
    fn block(t: u64, l: &Line) -> Block {
        Block { t, range: l.range, amps: l.amps, amps_min: l.amin, amps_max: l.amax, volts: l.volts, volts_min: l.vmin, watts: l.watts, watts_min: f64::NAN, watts_max: f64::NAN, volts_max: f64::NAN, ..Default::default() }
    }
}

pub fn read(name: &str, r: &mut dyn BufRead, start: &mut dyn FnMut(&Value), f: &mut dyn FnMut(Item)) -> Result<About, String> {
    let bad = |n: usize, e: &str| format!("{name}, line {n}: {e}");
    let mut head = Map::new();
    let (mut cols, mut sep, mut base) = (None::<Cols>, ',', None);
    let mut wait: std::collections::VecDeque<Line> = Default::default();
    let mut out = Out { f, blocks: false, per: 0, next: 0, pause: Pause::default(), pts: Vec::new() };
    let (mut n, mut buf, mut any) = (0, String::new(), false);
    let step = |w: &std::collections::VecDeque<Line>| w.iter().zip(w.iter().skip(1)).map(|(a, b)| ((b.t - a.t) * SPS).round() as u64).filter(|x| *x > 0).min().unwrap_or(1);
    loop {
        buf.clear();
        if r.read_line(&mut buf).map_err(|e| format!("{name}: {e}"))? == 0 {
            break;
        }
        n += 1;
        let l = buf.trim_start_matches('\u{feff}').trim();
        if l.is_empty() {
            continue;
        }
        if l.starts_with('#') {
            told(&mut head, l);
            continue;
        }
        let Some(k) = &cols else {
            sep = if l.contains(';') { ';' } else if l.contains('\t') { '\t' } else { ',' };
            let k = columns(&cells(l, sep)).map_err(|e| format!("{name}: {e}"))?;
            out.blocks = k.amin.is_some();
            cols = Some(k);
            if out.blocks {
                head.entry("averaging").or_insert(json!("Mean, min and max"));
                out.per = head["averaging"].as_str().and_then(length).map_or(0, |s| (s * SPS).round() as u64);
            }
            start(&Value::Object(head.clone()));
            continue;
        };
        let x = line(&cells(l, sep), k, &mut base).ok_or_else(|| bad(n, "not a line of this file."))?;
        if x.t < 0.0 || wait.back().is_some_and(|b| x.t < b.t) {
            return Err(bad(n, "the time goes back."));
        }
        any = true;
        wait.push_back(x);
        let hold = if out.blocks && out.per == 0 { AHEAD } else { 1 };
        if wait.len() > hold {
            if out.blocks && out.per == 0 {
                out.per = step(&wait);
            }
            while wait.len() > 1 {
                if let Some(x) = wait.pop_front() {
                    out.give(&x, false);
                }
            }
        }
    }
    if !any {
        return Err(format!("{name}: no samples."));
    }
    if out.blocks && out.per == 0 {
        out.per = step(&wait);
    }
    while let Some(x) = wait.pop_front() {
        out.give(&x, wait.is_empty());
    }
    out.pause.end(&mut out.pts);
    out.pass();
    Ok(About { header: Value::Object(head), corrected: None, broken: 0 })
}
