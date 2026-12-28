//! The result of a test as a file: JUnit XML for CI, Markdown for people. Only file names, no folders.

use crate::limits::{eng, Line, Verdict};
use std::fmt::Write;
use std::path::Path;

pub struct Report<'a> {
    /// The file of limits.
    pub limits: &'a Path,
    /// The recording judged.
    pub source: Option<&'a Path>,
    pub lines: &'a [Line],
    /// The test did not run.
    pub error: Option<&'a str>,
    pub notes: &'a [String],
}

fn name(p: &Path) -> String {
    p.file_name().map_or_else(String::new, |n| n.to_string_lossy().into_owned())
}

fn word(v: Verdict) -> &'static str {
    match v {
        Verdict::Pass => "PASS",
        Verdict::Fail => "FAIL",
        Verdict::Unknown => "UNKNOWN",
    }
}

fn xml(s: &str) -> String {
    let mut o = String::with_capacity(s.len());
    for c in s.chars() {
        match c {
            '&' => o.push_str("&amp;"),
            '<' => o.push_str("&lt;"),
            '>' => o.push_str("&gt;"),
            '"' => o.push_str("&quot;"),
            '\t' | '\n' | '\r' => o.push(' '),
            // not allowed in XML 1.0
            c if c < ' ' || c == '\u{fffe}' || c == '\u{ffff}' => o.push('?'),
            c => o.push(c),
        }
    }
    o
}

impl Report<'_> {
    fn suite(&self) -> String {
        self.limits.file_stem().map_or_else(|| "limits".into(), |n| n.to_string_lossy().into_owned())
    }

    /// A check that is unknown is an error, never a pass.
    pub fn junit(&self) -> String {
        let count = |v| self.lines.iter().filter(|l| l.verdict == v).count();
        let extra = usize::from(self.error.is_some());
        let (tests, fails, errors) = (self.lines.len() + extra, count(Verdict::Fail), count(Verdict::Unknown) + extra);
        let suite = xml(&self.suite());
        let mut o = format!("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<testsuites tests=\"{tests}\" failures=\"{fails}\" errors=\"{errors}\">\n  <testsuite name=\"{suite}\" tests=\"{tests}\" failures=\"{fails}\" errors=\"{errors}\">\n");
        for l in self.lines {
            let _ = write!(o, "    <testcase classname=\"{suite}\" name=\"{}\"", xml(&l.name));
            let text = xml(&l.text);
            let _ = match l.verdict {
                Verdict::Pass => writeln!(o, ">\n      <system-out>{text}</system-out>\n    </testcase>"),
                Verdict::Fail => writeln!(o, ">\n      <failure message=\"{text}\" type=\"FAIL\"/>\n    </testcase>"),
                Verdict::Unknown => writeln!(o, ">\n      <error message=\"{text}\" type=\"UNKNOWN\"/>\n    </testcase>"),
            };
        }
        if let Some(e) = self.error {
            let _ = writeln!(o, "    <testcase classname=\"{suite}\" name=\"run\">\n      <error message=\"{}\" type=\"ERROR\"/>\n    </testcase>", xml(e));
        }
        if !self.notes.is_empty() {
            let _ = writeln!(o, "    <system-out>{}</system-out>", xml(&self.notes.join(" ")));
        }
        o.push_str("  </testsuite>\n</testsuites>\n");
        o
    }

    pub fn markdown(&self) -> String {
        let cell = |s: &str| s.replace(['\r', '\n'], " ").replace('\\', "\\\\").replace('|', "\\|").replace('<', "&lt;");
        let passed = self.lines.iter().filter(|l| l.verdict == Verdict::Pass).count();
        let mut o = format!("# {}\n\n", cell(&self.suite()));
        let _ = match self.error {
            Some(e) => writeln!(o, "ERROR: {}", cell(e)),
            None => writeln!(o, "{}: {passed} of {} passed", if passed == self.lines.len() { "PASS" } else { "FAIL" }, self.lines.len()),
        };
        if !self.lines.is_empty() {
            o.push_str("\n| Result | Check | Value | Details |\n|---|---|---|---|\n");
            for l in self.lines {
                let value = l.value.map_or_else(|| "-".into(), |v| eng(v, l.unit));
                let _ = writeln!(o, "| {} | {} | {value} | {} |", word(l.verdict), cell(&l.name), cell(&l.text));
            }
        }
        o.push('\n');
        if let Some(s) = self.source {
            let _ = writeln!(o, "Recording: {}", cell(&name(s)));
        }
        for n in self.notes {
            let _ = writeln!(o, "{}", cell(n));
        }
        o
    }
}
