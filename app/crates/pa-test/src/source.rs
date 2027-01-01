//! Raw samples from a .pacap file or from the unit's stream, every one through the app's own converter. A CSV export is
//! read by csv.rs.

use crate::limits::Item;
use pa_dsp::{pair::Cause, reduce::Block, Pairer, Point};
use pa_link::{Scpi, Stream};
use pa_proto::Decoder;
use serde_json::{json, Value};
use std::fs::File;
use std::io::{BufReader, BufWriter, Read, Write};
use std::path::{Path, PathBuf};
use std::time::{Duration, Instant};

pub const MAGIC: &str = "PACAP1\n";
const SPS: f64 = pa_dsp::SPS_CHANNEL as f64;

/// Bytes in, points out. The time of a point is counted from the first one.
#[derive(Default)]
pub struct Reader {
    dec: Decoder,
    pair: Pairer,
    pts: Vec<Point>,
    first: Option<u64>,
    /// Time of the next point.
    next: u64,
    /// Bytes passed over before the first frame.
    early: u64,
}

impl Reader {
    pub fn feed(&mut self, b: &[u8], f: &mut dyn FnMut(Item)) {
        self.dec.feed(b);
        while let Some(fr) = self.dec.next_frame() {
            self.pts.clear();
            self.pair.push_frame(&fr, &mut self.pts);
            Self::give(&mut self.pts, &mut self.first, &mut self.next, f);
        }
        if self.dec.counters.frames == 0 {
            self.early = self.dec.counters.resync;
        }
    }
    pub fn finish(&mut self, f: &mut dyn FnMut(Item)) {
        self.pts.clear();
        self.pair.flush(&mut self.pts);
        Self::give(&mut self.pts, &mut self.first, &mut self.next, f);
    }
    /// Time without points is lost: the middle of a long hole (pair.rs), and the time before a frame without samples.
    fn give(pts: &mut [Point], first: &mut Option<u64>, next: &mut u64, f: &mut dyn FnMut(Item)) {
        for p in pts {
            let t0 = *first.get_or_insert(p.t);
            p.t = p.t.saturating_sub(t0);
            while p.t > *next {
                let n = (p.t - *next).min(u64::from(u32::MAX)) as u32;
                f(Item::Block(&Block { t: *next, n, gaps: n, lost: n, cause: Some(Cause::Lost), ..Default::default() }));
                *next += u64::from(n);
            }
            *next = p.t + 1;
            f(Item::Point(p));
        }
    }
    /// Frames missing, damaged or marked bad: samples are gone that no gap in the data tells of.
    pub fn broken(&self) -> u64 {
        let c = self.dec.counters;
        c.seq_gap + c.bad + c.resync.saturating_sub(self.early)
    }
    /// The unit's calibration has come with the samples.
    pub fn corrected(&self) -> bool {
        self.pair.conv.cal.corrected
    }
}

/// What a source says besides its samples.
#[derive(Debug, Clone)]
pub struct About {
    pub header: Value,
    /// None: the file does not tell.
    pub corrected: Option<bool>,
    /// Broken frames.
    pub broken: u64,
}

/// Name before "-p01.pacap" and the number, of a recording saved in parts.
fn part_of(path: &Path) -> Option<(String, u64)> {
    let n = path.file_name()?.to_str()?;
    let (base, k) = n.get(..n.len().checked_sub(6)?).filter(|_| n.to_ascii_lowercase().ends_with(".pacap"))?.rsplit_once("-p")?;
    (k.len() >= 2 && k.bytes().all(|c| c.is_ascii_digit())).then(|| (base.to_string(), k.parse().unwrap_or(0)))
}

/// All parts of the recording `path` belongs to, in order. Only itself when it is whole.
fn parts(path: &Path) -> Result<Vec<PathBuf>, String> {
    let Some((base, _)) = part_of(path) else { return Ok(vec![path.to_path_buf()]) };
    let dir = path.parent().filter(|d| !d.as_os_str().is_empty()).unwrap_or(Path::new("."));
    let list = std::fs::read_dir(dir).map_err(|e| format!("{}: {e}", dir.display()))?;
    let mut v: Vec<(u64, PathBuf)> = list.flatten().filter_map(|e| part_of(&e.path()).filter(|p| p.0 == base).map(|p| (p.1, e.path()))).collect();
    v.sort();
    match v.iter().zip(1..).find(|(p, k)| p.0 != *k) {
        Some((_, k)) => Err(format!("{}: part {k} missing.", path.display())),
        None if v.is_empty() => Err(format!("{}: not found.", path.display())),
        None => Ok(v.into_iter().map(|p| p.1).collect()),
    }
}

/// The two header lines: whether the file holds means, and the header.
fn head(name: &str, r: &mut dyn Read) -> Result<(bool, Value), String> {
    let mut head = Vec::new();
    let mut one = [0u8; 1];
    let mut lines = 0;
    while lines < 2 {
        if head.len() > 65536 || r.read(&mut one).map_err(|e| format!("{name}: {e}"))? == 0 {
            return Err(format!("{name}: not a PowerAnalyzer recording."));
        }
        head.push(one[0]);
        lines += usize::from(one[0] == b'\n');
    }
    let text = String::from_utf8_lossy(&head);
    let means = text.starts_with(crate::rows::MAGIC);
    let h = text.strip_prefix(if means { crate::rows::MAGIC } else { MAGIC }).and_then(|h| serde_json::from_str(h).ok()).ok_or_else(|| format!("{name}: not a PowerAnalyzer recording."))?;
    Ok((means, h))
}

/// Every point of a recording file. One saved in parts is read whole, whichever part is named.
pub fn read_file(path: &Path, start: &mut dyn FnMut(&Value), f: &mut dyn FnMut(Item)) -> Result<About, String> {
    let name = path.display();
    let open = |p: &Path| File::open(p).map(BufReader::new).map_err(|e| format!("{}: {e}", p.display()));
    if path.extension().is_some_and(|x| x.eq_ignore_ascii_case("csv")) {
        return crate::csv::read(&name.to_string(), &mut open(path)?, start, f);
    }
    let files = parts(path)?;
    let mut r: Box<dyn Read> = Box::new(std::io::empty());
    let mut first: Option<(bool, Value)> = None;
    let mut header = Value::Null;
    for (p, k) in files.iter().zip(1u64..) {
        let (mut one, n) = (open(p)?, p.display().to_string());
        let (means, h) = head(&n, &mut one)?;
        if files.len() > 1 && h["part"].as_u64() != Some(k) {
            return Err(format!("{n}: not part {k} of a recording."));
        }
        match &first {
            None => first = Some((means, h.clone())),
            Some((m, a)) if *m != means || a["started"] != h["started"] || a["rows"]["every"] != h["rows"]["every"] => return Err(format!("{n}: from another recording.")),
            _ => {}
        }
        header = h; // what is only known at the end is in the last part
        r = Box::new(r.chain(one));
    }
    let means = first.is_some_and(|f| f.0);
    if header["part"].as_u64().is_some_and(|k| k as usize != files.len()) {
        return Err(format!("{name}: one part of a recording, the others are missing."));
    }
    start(&header);
    if means {
        return crate::rows::read(&name.to_string(), header, &mut r, f);
    }
    let mut rd = Reader::default();
    let mut buf = vec![0u8; 1 << 20];
    loop {
        let n = r.read(&mut buf).map_err(|e| format!("{name}: {e}"))?;
        if n == 0 {
            break;
        }
        rd.feed(&buf[..n], f);
    }
    rd.finish(f);
    Ok(About { header, corrected: Some(rd.corrected()), broken: rd.broken() })
}

/// Ports of the unit, others only for tests.
fn ports() -> (u16, u16) {
    let v = std::env::var("PA_TEST_PORTS").unwrap_or_default();
    let mut p = v.split(',').map(|x| x.trim().parse().ok());
    (p.next().flatten().unwrap_or(pa_link::PORT_SCPI), p.next().flatten().unwrap_or(pa_link::PORT_STREAM))
}

fn faults(s: &mut Scpi, say: &str) -> Result<(), String> {
    let a = s.send("SYST:FAUL?").map_err(|e| e.to_string())?;
    let code = a.split(',').next().unwrap_or("").trim();
    if code == "0" { Ok(()) } else { Err(format!("{say} {}", a.trim())) }
}

/// `seconds` of samples from the unit. Settings are read, never changed. With `out` the bytes also go to a new file.
pub fn read_unit(host: &str, seconds: f64, out: Option<&Path>, start: &mut dyn FnMut(&Value), f: &mut dyn FnMut(Item)) -> Result<About, String> {
    let (ps, pd) = ports();
    let mut s = Scpi::open_port(host, ps).map_err(|e| e.to_string())?;
    let mut ask = |q: &str| s.send(q).map_err(|e| format!("{q}: {e}"));
    let idn = ask("*IDN?")?;
    let on = ask("OUTP?")?;
    let (set, lim) = (ask("VOLT?")?, ask("CURR:LIM?")?);
    faults(&mut s, "Recording refused: clear the fault first.")?;
    if !matches!(on.trim(), "1" | "ON") {
        return Err("The output is off.".into());
    }
    let id: Vec<&str> = idn.split(',').map(str::trim).collect();
    let unit = [id.first(), id.get(1), id.get(2)].into_iter().flatten().copied().collect::<Vec<_>>().join(" ");
    let num = |x: &str| x.trim().parse::<f64>().map_or(Value::Null, |v| json!(v));
    let header = json!({"app": "PowerAnalyzer", "version": env!("CARGO_PKG_VERSION"), "unit": unit, "started": utc(), "setV": num(&set), "limitA": num(&lim), "firmware": id.get(3)});
    let mut file = match out {
        None => None,
        Some(p) => {
            let h = File::options().write(true).create_new(true).open(p).map_err(|e| format!("{}: {e}", p.display()))?;
            let mut w = BufWriter::with_capacity(1 << 20, h);
            w.write_all(format!("{MAGIC}{header}\n").as_bytes()).map_err(|e| format!("{}: {e}", p.display()))?;
            Some(w)
        }
    };
    start(&header);
    let st = Stream::open_port(host, pd).map_err(|e| e.to_string())?;
    let end = (seconds * SPS).round() as u64;
    let mut rd = Reader::default();
    let (mut last, mut at) = (None::<u64>, Instant::now());
    loop {
        let alive = st.alive();
        let b = st.pull();
        let quiet = |at: Instant| if at.elapsed() > Duration::from_secs(5) { Err("No samples for 5 s.".to_string()) } else { Ok(()) };
        if b.is_empty() {
            if !alive {
                return Err("The unit closed the stream.".into());
            }
            quiet(at)?;
            std::thread::sleep(Duration::from_millis(5));
            continue;
        }
        if let Some(w) = &mut file {
            w.write_all(&b).map_err(|e| format!("Recording not written: {e}"))?;
        }
        rd.feed(&b, &mut |i| {
            let Item::Point(p) = i else { return f(i) };
            last = Some(p.t);
            at = Instant::now(); // frames without samples do not count
            if p.t < end {
                f(i);
            }
        });
        if last.is_some_and(|t| t + 1 >= end) {
            break;
        }
        quiet(at)?;
    }
    if let Some(mut w) = file {
        w.flush().map_err(|e| format!("Recording not written: {e}"))?;
    }
    faults(&mut s, "Fault during the recording:")?;
    Ok(About { header, corrected: Some(rd.corrected()), broken: rd.broken() })
}

fn civil() -> (i64, i64, i64, u64) {
    let d = std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).unwrap_or_default().as_secs();
    let (y, m, day) = date((d / 86400) as i64);
    (y, m, day, d % 86400)
}
/// Year, month and day of a day number since 1970 (Howard Hinnant, civil_from_days).
pub fn date(days: i64) -> (i64, i64, i64) {
    let z = days + 719_468;
    let era = z.div_euclid(146_097);
    let doe = z.rem_euclid(146_097);
    let yoe = (doe - doe / 1460 + doe / 36524 - doe / 146_096) / 365;
    let doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    let mp = (5 * doy + 2) / 153;
    let m = if mp < 10 { mp + 3 } else { mp - 9 };
    (yoe + era * 400 + i64::from(m <= 2), m, doy - (153 * mp + 2) / 5 + 1)
}
/// The day number since 1970 of a date (days_from_civil).
pub fn date_days(y: i64, m: i64, d: i64) -> i64 {
    let y = if m <= 2 { y - 1 } else { y };
    let era = y.div_euclid(400);
    let yoe = y.rem_euclid(400);
    let doy = (153 * (if m > 2 { m - 3 } else { m + 9 }) + 2) / 5 + d - 1;
    era * 146_097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719_468
}
fn utc() -> String {
    let (y, m, d, s) = civil();
    format!("{y:04}-{m:02}-{d:02}T{:02}:{:02}:{:02}Z", s / 3600, s / 60 % 60, s % 60)
}
/// A name no earlier recording has.
pub fn new_name() -> PathBuf {
    let (y, m, d, s) = civil();
    PathBuf::from(format!("test-{y:04}{m:02}{d:02}-{:02}{:02}{:02}.pacap", s / 3600, s / 60 % 60, s % 60))
}
