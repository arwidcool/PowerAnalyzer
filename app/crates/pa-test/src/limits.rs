//! The file of limits and the judging. Every figure is over every raw sample of its span. Lost samples never give a
//! pass: a fail that they cannot have undone stays a fail, the rest is unknown. The same for more than 100 us in a row
//! that the unit did not measure. Its short pauses, a supply check or a range change, are counted and change nothing.
//!
//! A recording of blocks (rows.rs, a CSV of means) gives every figure from the blocks' exact sums and extremes. What a
//! block cannot tell, the time over a level inside it, is never guessed.
//!
//! {"reference": "good.pacap", "checks": [
//!   {"measure": "mean", "max": "320 uA"},
//!   {"measure": "peak", "max": "120 mA", "from": 0, "to": 5},
//!   {"measure": "time", "above": "1 mA", "max": "40 ms"},
//!   {"measure": "charge", "max_change": "5 %"}]}

use pa_dsp::pair::Cause;
use pa_dsp::reduce::{Agg, Block};
use pa_dsp::stats::Sum;
use pa_dsp::Point;
use serde_json::{json, Map, Value};

const SPS: f64 = pa_dsp::SPS_CHANNEL as f64;

#[derive(Clone, Copy, PartialEq, Debug)]
pub enum Measure {
    Mean,
    Peak,
    Lowest,
    Charge,
    Energy,
    Time,
}
use Measure::*;

impl Measure {
    fn of(s: &str) -> Option<Measure> {
        Some(match s {
            "mean" => Mean,
            "peak" => Peak,
            "lowest_voltage" => Lowest,
            "charge" => Charge,
            "energy" => Energy,
            "time" => Time,
            _ => return None,
        })
    }
    fn unit(self) -> &'static str {
        match self {
            Mean | Peak => "A",
            Lowest => "V",
            Charge => "C",
            Energy => "J",
            Time => "s",
        }
    }
}

#[derive(Clone, Debug, Default)]
pub struct Bounds {
    pub min: Option<f64>,
    pub max: Option<f64>,
    /// Percent against the reference.
    pub min_change: Option<f64>,
    pub max_change: Option<f64>,
}
#[derive(Clone, Debug)]
pub struct Check {
    pub name: String,
    pub measure: Measure,
    pub above: Option<f64>,
    pub from: f64,
    pub to: Option<f64>,
    pub b: Bounds,
}

/// "320 uA", "3,3 V", "5 %" or a bare number in the plain unit.
pub fn quantity(v: &Value, unit: &str) -> Result<f64, String> {
    let bad = || format!("{v} is not a value in {unit}.");
    if let Some(x) = v.as_f64() {
        return Ok(x);
    }
    let s = v.as_str().ok_or_else(bad)?.trim().replace(',', ".");
    let k = s.char_indices().find(|&(i, c)| !(c.is_ascii_digit() || matches!(c, '.' | '+' | '-') || (matches!(c, 'e' | 'E') && s[i + 1..].starts_with(|d: char| d.is_ascii_digit() || d == '-')))).map_or(s.len(), |x| x.0);
    let x: f64 = s[..k].parse().map_err(|_| bad())?;
    let u = s[k..].trim();
    if u.is_empty() || u == unit {
        return Ok(x);
    }
    let (rest, by) = match unit {
        "C" if u.ends_with("Ah") => (&u[..u.len() - 2], 3600.0),
        "J" if u.ends_with("Wh") => (&u[..u.len() - 2], 3600.0),
        "s" if u == "min" => ("", 60.0),
        "s" if u == "h" => ("", 3600.0),
        "%" => return Err(bad()),
        _ => (u.strip_suffix(unit).ok_or_else(bad)?, 1.0),
    };
    let p = match rest {
        "" => 1.0,
        "p" => 1e-12,
        "n" => 1e-9,
        "u" | "\u{b5}" | "\u{3bc}" => 1e-6,
        "m" => 1e-3,
        "k" => 1e3,
        _ => return Err(bad()),
    };
    Ok(x * by * p)
}

fn known(o: &Map<String, Value>, keys: &[&str], at: &str) -> Result<(), String> {
    match o.keys().find(|k| !keys.contains(&k.as_str())) {
        Some(k) => Err(format!("{at}: unknown \"{k}\".")),
        None => Ok(()),
    }
}

/// The checks of a file of limits, and the reference it names. A misspelt word is an error, never a check left out.
pub fn parse(text: &str) -> Result<(Vec<Check>, Option<String>), String> {
    let v: Value = serde_json::from_str(text).map_err(|e| format!("Limits: {e}"))?;
    let o = v.as_object().ok_or("Limits: not an object.")?;
    known(o, &["checks", "reference"], "Limits")?;
    let list = o.get("checks").and_then(Value::as_array).filter(|l| !l.is_empty()).ok_or("Limits: no checks.")?;
    let mut out = Vec::new();
    for (i, c) in list.iter().enumerate() {
        let at = format!("Check {}", i + 1);
        let c = c.as_object().ok_or(format!("{at}: not an object."))?;
        known(c, &["measure", "name", "above", "from", "to", "min", "max", "min_change", "max_change"], &at)?;
        let word = c.get("measure").and_then(Value::as_str).unwrap_or("");
        let measure = Measure::of(word).ok_or(format!("{at}: measure is mean, peak, lowest_voltage, charge, energy or time."))?;
        let get = |k: &str, u: &str| c.get(k).map(|x| quantity(x, u).map_err(|e| format!("{at}, {k}: {e}"))).transpose();
        let u = measure.unit();
        let b = Bounds { min: get("min", u)?, max: get("max", u)?, min_change: get("min_change", "%")?, max_change: get("max_change", "%")? };
        if b.min.is_none() && b.max.is_none() && b.min_change.is_none() && b.max_change.is_none() {
            return Err(format!("{at}: no limit."));
        }
        let above = get("above", "A")?;
        if above.is_some() && measure != Time {
            return Err(format!("{at}: above goes with time."));
        }
        let (from, to) = (get("from", "s")?.unwrap_or(0.0), get("to", "s")?);
        if from < 0.0 || to.is_some_and(|t| t <= from) {
            return Err(format!("{at}: to must be after from."));
        }
        let plain = match measure {
            Mean => "Mean current".into(),
            Peak => "Peak current".into(),
            Lowest => "Lowest voltage".into(),
            Charge => "Charge".into(),
            Energy => "Energy".into(),
            Time => above.map_or("Length".into(), |a| format!("Time above {}", eng(a, "A"))),
        };
        out.push(Check { name: c.get("name").and_then(Value::as_str).map_or(plain, Into::into), measure, above, from, to, b });
    }
    Ok((out, o.get("reference").map(|r| r.as_str().map(Into::into).ok_or("Limits: reference is a file name.")).transpose()?))
}

/// The figures of one span.
#[derive(Clone)]
pub struct Span {
    g: Agg,
    /// The voltage also where only the current has no value.
    vs: Sum,
    vn: u64,
    vmin: f64,
    pub lost: u64,
    /// Longer runs without a value, not lost.
    pub none: u64,
    /// Every sample skipped or not measured, the short pauses too.
    skipped: u64,
    unmeasured: u64,
    first: Option<u64>,
    end: u64,
    /// Slots held over the level, and the sample that is over it now.
    over: u64,
    on: Option<u64>,
    /// Slots of blocks that were over the level for a part of their length.
    maybe: u64,
    /// Blocks across an end of the window, left out.
    cut: u64,
}
impl Default for Span {
    fn default() -> Self {
        Span { g: Agg::new(), vs: Sum::default(), vn: 0, vmin: f64::MAX, lost: 0, none: 0, skipped: 0, unmeasured: 0, first: None, end: 0, over: 0, on: None, maybe: 0, cut: 0 }
    }
}
impl Span {
    fn volts(&mut self, mean: f64, n: u64, min: f64) {
        if mean.is_finite() {
            self.vs.add(mean * n as f64);
            self.vn += n;
            self.vmin = self.vmin.min(min);
        }
    }
    pub fn push(&mut self, p: &Point, above: Option<f64>) {
        self.first.get_or_insert(p.t);
        self.end = p.t + 1;
        if !p.ok && p.cause == Cause::Skipped {
            self.skipped += 1;
        } else if !p.ok && (p.v_only || p.cause == Cause::Unmeasured) {
            self.unmeasured += 1;
        }
        self.g.add_point(p);
        if p.skip {
            return; // a planned pause of the ADC: the level before it goes on
        }
        if let Some(t) = self.on.take() {
            self.over += if p.ok { p.t - t } else { 1 };
        }
        if p.ok || p.v_only {
            self.volts(p.volts, 1, p.volts);
        }
        if !p.ok {
            if p.v_only || p.cause != Cause::Lost {
                self.none += 1;
            } else {
                self.lost += 1;
            }
            return;
        }
        if above.is_some_and(|x| p.amps > x) {
            self.on = Some(p.t);
        }
    }
    /// A block of the window. One across an end of it is left out and counted.
    pub fn window(&mut self, b: &Block, from: f64, to: Option<f64>, above: Option<f64>) {
        let (a, e) = (b.t as f64, (b.t + b.n as u64) as f64);
        let (from, to) = (from * SPS, to.map_or(f64::MAX, |t| t * SPS));
        // half a sample for the rounding of the times
        if a >= from - 0.5 && e <= to + 0.5 {
            self.push_block(b, above);
        } else if a < to - 0.5 && e > from + 0.5 {
            self.cut += 1;
        }
    }
    pub fn push_block(&mut self, b: &Block, above: Option<f64>) {
        self.first.get_or_insert(b.t);
        self.end = b.t + b.n as u64;
        self.lost += b.lost as u64 + b.more;
        self.none += b.gaps.saturating_sub(b.lost) as u64;
        self.skipped += b.skipped as u64;
        self.unmeasured += b.unmeasured as u64;
        self.g.add_block(b);
        let n = if b.ok > 0 { b.ok } else { b.v_only };
        if n > 0 {
            self.volts(b.volts, n as u64, b.volts_min);
        }
        if let Some(x) = above.filter(|_| b.ok > 0) {
            // a pause of the ADC keeps the level before it, a lost sample does not
            let slots = b.n.saturating_sub(b.gaps) as u64;
            if b.amps_min > x {
                self.over += slots;
            } else if b.amps_max > x {
                self.maybe += slots;
            }
        }
    }
    /// Seconds from the first to the last sample slot.
    pub fn seconds(&self) -> f64 {
        self.first.map_or(0.0, |f| (self.end - f) as f64 / SPS)
    }
    pub fn value(&self, m: Measure, above: Option<f64>) -> Option<f64> {
        if m == Time {
            let on = self.over + self.on.map_or(0, |t| self.end - t);
            return self.first.map(|_| if above.is_some() { on as f64 / SPS } else { self.seconds() });
        }
        if m == Lowest {
            return (self.vn > 0).then_some(self.vmin);
        }
        (self.g.ok > 0).then(|| match m {
            Mean => self.g.mean_amps().unwrap_or(f64::NAN),
            Peak => self.g.amax,
            Charge => self.g.coulombs(),
            _ => self.g.joules(),
        }).filter(|x| x.is_finite())
    }
    pub fn json(&self) -> Value {
        let g = |m| self.value(m, None);
        json!({"cut_blocks": self.cut, "seconds": self.seconds(), "samples": self.g.ok, "lost": self.lost, "skipped": self.skipped, "not_measured": self.unmeasured, "mean_amps": g(Mean), "peak_amps": g(Peak), "min_amps": (self.g.ok > 0).then_some(self.g.amin),
            "mean_volts": (self.vn > 0).then(|| self.vs.get() / self.vn as f64), "lowest_volts": g(Lowest), "coulombs": g(Charge), "joules": g(Energy)})
    }
}

/// What a recording holds: raw samples, or blocks of them.
#[derive(Clone, Copy)]
pub enum Item<'a> {
    Point(&'a Point),
    Block(&'a Block),
}

/// One span for each check, filled in one pass.
pub struct Judge {
    pub checks: Vec<Check>,
    spans: Vec<Span>,
    end: u64,
    /// Broken frames in the data: nothing passes.
    pub broken: u64,
}
impl Judge {
    pub fn new(checks: Vec<Check>) -> Judge {
        let spans = vec![Span::default(); checks.len()];
        Judge { checks, spans, end: 0, broken: 0 }
    }
    pub fn push(&mut self, p: &Point) {
        self.end = p.t + 1;
        for (c, s) in self.checks.iter().zip(&mut self.spans) {
            if p.t as f64 >= c.from * SPS && c.to.is_none_or(|t| (p.t as f64) < t * SPS) {
                s.push(p, c.above);
            }
        }
    }
    pub fn push_block(&mut self, b: &Block) {
        self.end = b.t + b.n as u64;
        for (c, s) in self.checks.iter().zip(&mut self.spans) {
            s.window(b, c.from, c.to, c.above);
        }
    }
    pub fn take(&mut self, x: Item) {
        match x {
            Item::Point(p) => self.push(p),
            Item::Block(b) => self.push_block(b),
        }
    }
}

#[derive(Clone, Copy, PartialEq, Debug)]
pub enum Verdict {
    Pass,
    Fail,
    Unknown,
}
#[derive(Clone, Debug)]
pub struct Line {
    pub verdict: Verdict,
    pub text: String,
    pub name: String,
    pub value: Option<f64>,
    pub reference: Option<f64>,
    /// Of the value.
    pub unit: &'static str,
}

/// The verdict of each check, against the reference where one is asked for.
pub fn judge(j: &Judge, refs: Option<&Judge>) -> Vec<Line> {
    j.checks.iter().enumerate().map(|(i, c)| one(c, &j.spans[i], (j.end, j.broken), refs.map(|r| (&r.spans[i], r.end, r.broken)))).collect()
}

fn covered(c: &Check, end: u64) -> bool {
    // the last sample slot of the window may be up to one short through rounding
    c.to.map_or((end as f64) > c.from * SPS, |t| end as f64 + 1.0 >= t * SPS)
}

fn one(c: &Check, s: &Span, (end, broken): (u64, u64), r: Option<(&Span, u64, u64)>) -> Line {
    let (m, u) = (c.measure, c.measure.unit());
    let rel = c.b.min_change.is_some() || c.b.max_change.is_some();
    let value = s.value(m, c.above);
    let base = r.filter(|_| rel).and_then(|(x, _, _)| x.value(m, c.above));
    let mut why = String::new();
    let mut unsure = false;
    let mut say = |t: String| {
        why.push(' ');
        why.push_str(&t);
        unsure = true;
    };
    if value.is_none() || !covered(c, end) {
        say(if s.first.is_none() { "Recording too short.".into() } else if value.is_none() { "No current value.".into() } else { "Recording too short.".into() });
    }
    // The length is known whatever was lost.
    let clock = m == Time && c.above.is_none();
    if s.lost > 0 && !clock {
        say(format!("{} samples lost.", s.lost));
    }
    if s.none > 0 && !clock {
        say(format!("{} samples not measured.", s.none));
    }
    if broken > 0 {
        say(format!("{broken} frames broken."));
    }
    if s.cut > 0 {
        say("The window cuts a block.".into());
    }
    // The time over a level lies between `value` and `top`.
    let part = |s: &Span| if m == Time && c.above.is_some() { s.maybe as f64 / SPS } else { 0.0 };
    let top = value.map(|v| v + part(s));
    let mut ref_unsure = false;
    if rel {
        match r {
            None => say("No reference.".into()),
            Some((x, e, broken)) => {
                if !covered(c, e) || base.is_none() {
                    say("Reference too short.".into());
                    ref_unsure = true;
                } else if base == Some(0.0) {
                    say("Reference is zero.".into());
                    ref_unsure = true;
                } else if broken > 0 {
                    say(format!("{broken} frames broken in the reference."));
                    ref_unsure = true;
                } else if x.lost > 0 && !clock {
                    say(format!("{} samples lost in the reference.", x.lost));
                    ref_unsure = true;
                } else if x.none > 0 && !clock {
                    say(format!("{} samples not measured in the reference.", x.none));
                    ref_unsure = true;
                } else if x.cut > 0 || part(s) + part(x) > 0.0 {
                    say("The blocks are too long to compare.".into());
                    ref_unsure = true;
                }
            }
        }
    }
    let change = value.zip(base).filter(|b| b.1 != 0.0).map(|(v, b)| (v - b) / b.abs() * 100.0);
    let hi = |v: Option<f64>, l: Option<f64>| v.zip(l).is_some_and(|(v, l)| v > l + l.abs() * 1e-9);
    let lo = |v: Option<f64>, l: Option<f64>| v.zip(l).is_some_and(|(v, l)| v < l - l.abs() * 1e-9);
    let over = hi(value, c.b.max) || (!ref_unsure && hi(change, c.b.max_change));
    let under = lo(top, c.b.min) || (!ref_unsure && lo(change, c.b.min_change));
    if (hi(top, c.b.max) && !hi(value, c.b.max)) || (lo(value, c.b.min) && !lo(top, c.b.min)) {
        say("The blocks are too long to tell.".into());
    }
    // What lost samples cannot have undone: more of them only add to a peak, a charge or a time, and only lower the lowest.
    let sure = match m {
        Lowest => under,
        Mean => false,
        _ => over,
    };
    let verdict = if unsure { if sure { Verdict::Fail } else { Verdict::Unknown } } else if over || under { Verdict::Fail } else { Verdict::Pass };
    let mut text = format!("{} {}", c.name, value.map_or("-".into(), |v| eng(v, u)));
    if let Some(t) = top.filter(|t| value.is_some_and(|v| *t > v)) {
        text += &format!(" to {}", eng(t, u));
    }
    if let Some(d) = change {
        text += &format!(", {d:+.2} % on the reference");
    }
    for (w, l) in [("min", c.b.min), ("max", c.b.max)] {
        if let Some(l) = l {
            text += &format!(", {w} {}", eng(l, u));
        }
    }
    for (w, l) in [("min", c.b.min_change), ("max", c.b.max_change)] {
        if let Some(l) = l {
            text += &format!(", {w} {l:+} %");
        }
    }
    text.push('.');
    Line { verdict, text: text + &why, name: c.name.clone(), value, reference: base, unit: u }
}

/// "312.6 uA": four digits, plain letters for any console.
pub fn eng(v: f64, unit: &str) -> String {
    let a = v.abs();
    let (k, p) = if a == 0.0 || a >= 0.9995 { (1.0, "") } else if a >= 0.9995e-3 { (1e-3, "m") } else if a >= 0.9995e-6 { (1e-6, "u") } else { (1e-9, "n") };
    let x = v / k;
    let whole = (x.abs().max(1.0).log10().floor() as usize) + 1;
    format!("{x:.*} {p}{unit}", 4usize.saturating_sub(whole))
}
