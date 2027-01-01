//! pa-link: the desktop side of the link to the unit. std and socket2, no Tauri types, so the CLI, MCP server and the app
//! share it and it tests without a window.
//!
//! Ports (firmware src/net/Services.h): 5024 text console, 5025 SCPI socket, 5026 raw sample stream (PAS1 frames, 64 B header).
//! The stream thread puts every byte it reads into a queue the moment it arrives; `pull()` drains it once per
//! screen frame. Nothing is dropped on the PC side: if the page stops pulling, the queue grows and its size is
//! reported, never silently trimmed.

use socket2::{Domain, Socket, Type};
use std::io::{BufRead, BufReader, Read, Write};
use std::net::{TcpStream, ToSocketAddrs};
use std::sync::atomic::{AtomicBool, AtomicU64, Ordering};
use std::sync::{Arc, Mutex, MutexGuard};
use std::thread::JoinHandle;
use std::time::Duration;

pub const PORT_SCPI: u16 = 5025;
pub const PORT_STREAM: u16 = 5026;
pub const PORT_CONSOLE: u16 = 5024;
const TIMEOUT: Duration = Duration::from_secs(3);
/// Room in the PC's socket for the stream, 3 s of it. The unit holds 20 ms: with the normal 64 KB a PC that stops for
/// 0.4 s loses 266,240 samples, with this none [V] 26.450.
const STREAM_BUFFER: usize = 8 << 20;

#[derive(Debug)]
pub enum LinkError {
    Connect(String),
    Io(String),
    /// The unit answered with an error: its own words.
    Refused(String),
    Timeout,
}

impl std::fmt::Display for LinkError {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        match self {
            LinkError::Connect(s) => write!(f, "No link to the unit: {s}"),
            LinkError::Io(s) => write!(f, "Link error: {s}"),
            LinkError::Refused(s) => write!(f, "{s}"),
            LinkError::Timeout => write!(f, "The unit did not answer."),
        }
    }
}

impl std::error::Error for LinkError {}

fn lock<T>(m: &Mutex<T>) -> MutexGuard<'_, T> {
    m.lock().unwrap_or_else(|p| p.into_inner()) // poison-tolerant (BetterSPICE desktop.rs)
}

fn connect(host: &str, port: u16, buffer: Option<usize>) -> Result<TcpStream, LinkError> {
    let addr = (host, port)
        .to_socket_addrs()
        .map_err(|e| LinkError::Connect(e.to_string()))?
        .next()
        .ok_or_else(|| LinkError::Connect(format!("{host} not found")))?;
    let open = || {
        let s = Socket::new(Domain::for_address(addr), Type::STREAM, None)?;
        if let Some(n) = buffer {
            s.set_recv_buffer_size(n)?; // before connect: it sets what the unit may send
        }
        s.connect_timeout(&addr.into(), TIMEOUT)?;
        Ok(TcpStream::from(s))
    };
    let s = open().map_err(|e: std::io::Error| LinkError::Connect(e.to_string()))?;
    let _ = s.set_nodelay(true);
    Ok(s)
}

/// SCPI over the socket port. Every line gets exactly one answer back, so an answer can never be taken for the one of
/// another line (the same way as the web app, ui/src/link/device.ts).
pub struct Scpi {
    w: TcpStream,
    r: BufReader<TcpStream>,
    host: String,
    port: u16,
    /// An answer did not come. It may still come, so the link is opened again before the next line.
    late: bool,
}

/// True when the line asks something: a '?' outside quotes.
fn asks(line: &str) -> bool {
    let mut quote = None;
    for c in line.chars() {
        match quote {
            Some(q) if c == q => quote = None,
            Some(_) => {}
            None if c == '"' || c == '\'' => quote = Some(c),
            None if c == '?' => return true,
            None => {}
        }
    }
    false
}

impl Scpi {
    pub fn open(host: &str) -> Result<Scpi, LinkError> {
        Self::open_port(host, PORT_SCPI)
    }

    pub fn open_port(host: &str, port: u16) -> Result<Scpi, LinkError> {
        let w = connect(host, port, None)?;
        w.set_read_timeout(Some(TIMEOUT)).map_err(|e| LinkError::Io(e.to_string()))?;
        let r = BufReader::new(w.try_clone().map_err(|e| LinkError::Io(e.to_string()))?);
        Ok(Scpi { w, r, host: host.to_string(), port, late: false })
    }

    fn put(&mut self, text: &str) -> Result<(), LinkError> {
        self.w.write_all(text.as_bytes()).map_err(|e| {
            self.late = true;
            LinkError::Io(e.to_string())
        })
    }

    fn get(&mut self) -> Result<String, LinkError> {
        let mut s = String::new();
        let r = self.r.read_line(&mut s);
        self.late = !matches!(r, Ok(n) if n > 0);
        match r {
            Ok(0) => Err(LinkError::Io("closed".into())),
            Ok(_) => Ok(s.trim_end().to_string()),
            Err(e) if matches!(e.kind(), std::io::ErrorKind::WouldBlock | std::io::ErrorKind::TimedOut) => Err(LinkError::Timeout),
            Err(e) => Err(LinkError::Io(e.to_string())),
        }
    }

    /// The answer of `SYST:ERR?` as an error, Ok when the unit has none.
    fn refusal(&mut self) -> Result<(), LinkError> {
        let a = self.get()?;
        let (code, text) = a.split_once(',').unwrap_or((a.as_str(), ""));
        match code.trim().parse::<i32>() {
            Ok(0) => Ok(()),
            _ => Err(LinkError::Refused(format!("{}.", text.trim().trim_matches('"')))),
        }
    }

    /// Send a line. A line that asks something returns its answer, a command returns "". A refusal is an error with the
    /// unit's own words.
    pub fn send(&mut self, line: &str) -> Result<String, LinkError> {
        let line = line.trim();
        if self.late {
            *self = Self::open_port(&self.host, self.port)?;
        }
        if !asks(line) {
            self.put(&format!("{line}\nSYST:ERR?\n"))?;
            return self.refusal().map(|()| String::new());
        }
        // A refused query has no answer. *STB? always has one, so an answer with only the status byte is a refusal.
        self.put(&format!("{line};*STB?\n"))?;
        let a = self.get()?;
        if let Some((answer, status)) = a.rsplit_once(';') {
            // Bit 2: a question in the line was refused. Its error is read here, or the next setting gets it as its own.
            let mut left = if status.trim().parse::<u32>().is_ok_and(|s| s & 4 != 0) { 8 } else { 0 };
            while left > 0 {
                self.put("SYST:ERR?\n")?;
                left = if matches!(self.refusal(), Err(LinkError::Refused(_))) { left - 1 } else { 0 };
            }
            return Ok(answer.to_string());
        }
        self.put("SYST:ERR?\n")?;
        self.refusal()?;
        Err(LinkError::Refused("No answer from the unit.".into()))
    }
}

/// The unit's text console (port 5024): lines out, and whatever it prints.
pub struct Console {
    w: TcpStream,
    text: Arc<Mutex<Vec<u8>>>,
}

/// Console text kept for the page, bytes. Older text goes first.
const CONSOLE_KEEP: usize = 256 * 1024;

impl Console {
    pub fn open(host: &str) -> Result<Console, LinkError> {
        Self::open_port(host, PORT_CONSOLE)
    }

    pub fn open_port(host: &str, port: u16) -> Result<Console, LinkError> {
        let w = connect(host, port, None)?;
        let mut r = w.try_clone().map_err(|e| LinkError::Io(e.to_string()))?;
        let text = Arc::new(Mutex::new(Vec::new()));
        let t = text.clone();
        std::thread::Builder::new()
            .name("pa-console".into())
            .spawn(move || {
                let mut b = [0u8; 4096];
                while let Ok(n @ 1..) = r.read(&mut b) {
                    let mut v = lock(&t);
                    v.extend_from_slice(&b[..n]);
                    let over = v.len().saturating_sub(CONSOLE_KEEP);
                    v.drain(..over);
                }
            })
            .map_err(|e| LinkError::Io(e.to_string()))?;
        Ok(Console { w, text })
    }

    pub fn send(&mut self, line: &str) -> Result<(), LinkError> {
        self.w.write_all(format!("{}\n", line.trim()).as_bytes()).map_err(|e| LinkError::Io(e.to_string()))
    }

    pub fn pull(&self) -> String {
        String::from_utf8_lossy(&std::mem::take(&mut *lock(&self.text))).into_owned()
    }
}

impl Drop for Console {
    fn drop(&mut self) {
        let _ = self.w.shutdown(std::net::Shutdown::Both);
    }
}

/// The raw stream: a reader thread fills a byte queue; `pull` drains it.
pub struct Stream {
    queue: Arc<Mutex<Vec<u8>>>,
    run: Arc<AtomicBool>,
    bytes: Arc<AtomicU64>,
    alive: Arc<AtomicBool>,
    sock: TcpStream,
    thread: Option<JoinHandle<()>>,
}

impl Stream {
    pub fn open(host: &str) -> Result<Stream, LinkError> {
        Self::open_port(host, PORT_STREAM)
    }

    pub fn open_port(host: &str, port: u16) -> Result<Stream, LinkError> {
        let sock = connect(host, port, Some(STREAM_BUFFER))?;
        let mut rd = sock.try_clone().map_err(|e| LinkError::Io(e.to_string()))?;
        // Three times smaller: beside the web page the plain stream lost data whenever the PC was busy for 20 ms [V] 26.1043.
        (&sock).write_all(pa_proto::unpack::ASK).map_err(|e| LinkError::Io(e.to_string()))?;
        let queue = Arc::new(Mutex::new(Vec::with_capacity(1 << 22)));
        let run = Arc::new(AtomicBool::new(true));
        let bytes = Arc::new(AtomicU64::new(0));
        let alive = Arc::new(AtomicBool::new(true));
        let (q, r, b, a) = (queue.clone(), run.clone(), bytes.clone(), alive.clone());
        let thread = std::thread::Builder::new()
            .name("pa-stream".into())
            .spawn(move || {
                let mut buf = vec![0u8; 1 << 16];
                let (mut un, mut plain) = (pa_proto::unpack::Unpacker::default(), Vec::new());
                while r.load(Ordering::Relaxed) {
                    match rd.read(&mut buf) {
                        Ok(0) | Err(_) => break,
                        Ok(n) => {
                            un.feed(&buf[..n], &mut plain);
                            lock(&q).append(&mut plain);
                            b.fetch_add(n as u64, Ordering::Relaxed);
                        }
                    }
                }
                a.store(false, Ordering::Relaxed);
            })
            .map_err(|e| LinkError::Io(e.to_string()))?;
        Ok(Stream { queue, run, bytes, alive, sock, thread: Some(thread) })
    }

    /// Every byte received since the last pull.
    pub fn pull(&self) -> Vec<u8> {
        std::mem::take(&mut *lock(&self.queue))
    }

    pub fn bytes(&self) -> u64 {
        self.bytes.load(Ordering::Relaxed)
    }

    pub fn alive(&self) -> bool {
        self.alive.load(Ordering::Relaxed)
    }

    pub fn queued(&self) -> usize {
        lock(&self.queue).len()
    }
}

impl Drop for Stream {
    fn drop(&mut self) {
        self.run.store(false, Ordering::Relaxed);
        let _ = self.sock.shutdown(std::net::Shutdown::Both);
        if let Some(t) = self.thread.take() {
            let _ = t.join();
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::net::TcpListener;

    /// A unit that answers as the firmware does: answers of one line joined by ';', nothing for a refused query.
    fn unit(conns: usize, slow: &'static str) -> u16 {
        let l = TcpListener::bind("127.0.0.1:0").unwrap();
        let port = l.local_addr().unwrap().port();
        std::thread::spawn(move || {
            for _ in 0..conns {
                let (s, _) = l.accept().unwrap();
                let mut w = s.try_clone().unwrap();
                let mut err = "0,\"No error\"";
                for line in BufReader::new(s).lines().map_while(Result::ok) {
                    let mut out: Vec<&str> = Vec::new();
                    for c in line.split(';') {
                        match c {
                            "*IDN?" => out.push("PowerAnalyzer,Fake,1,0"),
                            "SOUR:SEQ:ADD? 1" => out.push("STEP"),
                            "*OPC?" => out.push("1"),
                            "*STB?" => out.push(if err.starts_with('0') { "0" } else { "4" }),
                            "SYST:ERR?" => out.push(std::mem::replace(&mut err, "0,\"No error\"")),
                            "OUTP OFF" => {}
                            "*CLS" => err = "0,\"No error\"",
                            _ => err = "-113,\"Undefined header\"",
                        }
                    }
                    if !slow.is_empty() && line.starts_with(slow) {
                        std::thread::sleep(TIMEOUT + Duration::from_millis(300));
                    }
                    if !out.is_empty() && w.write_all(format!("{}\n", out.join(";")).as_bytes()).is_err() {
                        break;
                    }
                }
            }
        });
        port
    }

    #[test]
    fn every_line_gets_its_own_answer() {
        let mut s = Scpi::open_port("127.0.0.1", unit(1, "")).unwrap();
        assert_eq!(s.send("OUTP OFF").unwrap(), "");
        // The first line of the app: a refused query, one that answers, then a command at the end.
        assert_eq!(s.send("SYST:CAP?;*OPC?;*CLS").unwrap(), "1");
        assert_eq!(s.send("*IDN?").unwrap(), "PowerAnalyzer,Fake,1,0");
        assert_eq!(s.send("SOUR:SEQ:ADD? 1").unwrap(), "STEP");
        assert_eq!(s.send("NOPE?").unwrap_err().to_string(), "Undefined header.");
        assert_eq!(s.send("NOPE 1").unwrap_err().to_string(), "Undefined header.");
        assert_eq!(s.send("*IDN?").unwrap(), "PowerAnalyzer,Fake,1,0");
    }

    /// Several questions in one line, one of them refused: the next setting must not be told off for it.
    #[test]
    fn the_error_of_a_question_is_not_that_of_the_next_setting() {
        let mut s = Scpi::open_port("127.0.0.1", unit(1, "")).unwrap();
        assert_eq!(s.send("*IDN?;NOPE?").unwrap(), "PowerAnalyzer,Fake,1,0");
        assert_eq!(s.send("OUTP OFF").unwrap(), "");
    }

    #[test]
    fn a_late_answer_is_never_read_as_the_next_one() {
        let mut s = Scpi::open_port("127.0.0.1", unit(2, "SOUR")).unwrap();
        assert!(matches!(s.send("SOUR:SEQ:ADD? 1"), Err(LinkError::Timeout)));
        assert_eq!(s.send("*IDN?").unwrap(), "PowerAnalyzer,Fake,1,0");
    }

    #[test]
    fn a_question_mark_in_quotes_asks_nothing() {
        assert!(!asks("DISP:TEXT \"ok?\""));
        assert!(asks("DISP:TEXT 'a?';*IDN?"));
    }

    #[test]
    fn console_prints_come_back() {
        let l = TcpListener::bind("127.0.0.1:0").unwrap();
        let port = l.local_addr().unwrap().port();
        let t = std::thread::spawn(move || {
            let (s, _) = l.accept().unwrap();
            let mut line = String::new();
            BufReader::new(s.try_clone().unwrap()).read_line(&mut line).unwrap();
            (&s).write_all(format!("got {line}").as_bytes()).unwrap();
        });
        let mut c = Console::open_port("127.0.0.1", port).unwrap();
        c.send("help").unwrap();
        t.join().unwrap();
        let mut got = String::new();
        for _ in 0..100 {
            got += &c.pull();
            if got.ends_with('\n') {
                break;
            }
            std::thread::sleep(Duration::from_millis(10));
        }
        assert_eq!(got, "got help\n");
    }

    #[test]
    fn stream_keeps_every_byte() {
        let l = TcpListener::bind("127.0.0.1:0").unwrap();
        let port = l.local_addr().unwrap().port();
        let t = std::thread::spawn(move || {
            let (mut s, _) = l.accept().unwrap();
            let mut ask = [0u8; 5]; // as the unit: read, or Windows resets the connection at its close
            s.read_exact(&mut ask).unwrap();
            assert_eq!(&ask, pa_proto::unpack::ASK);
            for k in 0..100u8 {
                s.write_all(&[k; 1000]).unwrap();
            }
        });
        let st = Stream::open_port("127.0.0.1", port).unwrap();
        t.join().unwrap();
        let mut got = Vec::new();
        for _ in 0..200 {
            got.extend(st.pull());
            if got.len() == 100_000 {
                break;
            }
            std::thread::sleep(Duration::from_millis(5));
        }
        assert_eq!(got.len(), 100_000);
        assert_eq!(got[99_999], 99);
    }

    /// The reader stands still, as when Windows gives the app no time: what the unit sends meanwhile must fit in the socket.
    #[test]
    fn a_stalled_reader_does_not_hold_the_unit_up() {
        let l = TcpListener::bind("127.0.0.1:0").unwrap();
        let port = l.local_addr().unwrap().port();
        let t = std::thread::spawn(move || {
            let (mut s, _) = l.accept().unwrap();
            let mut ask = [0u8; 5];
            s.read_exact(&mut ask).unwrap();
            socket2::SockRef::from(&s).set_send_buffer_size(4096).unwrap();
            s.set_write_timeout(Some(Duration::from_millis(1500))).unwrap();
            (0..6 << 10).all(|_| (&s).write_all(&[7u8; 1024]).is_ok()) // Windows takes one large write whole
        });
        let st = Stream::open_port("127.0.0.1", port).unwrap();
        let held = lock(&st.queue);
        let fits = t.join().unwrap();
        drop(held);
        assert!(fits, "the sender had to wait");
        for _ in 0..200 {
            if st.queued() == 6 << 20 {
                break;
            }
            std::thread::sleep(Duration::from_millis(5));
        }
        assert_eq!(st.queued(), 6 << 20);
    }

    /// On a real unit, output untouched: `PA_UNIT=<host> cargo test -p pa-link --release unit_stall -- --ignored --nocapture`.
    #[test]
    #[ignore]
    fn unit_stall() {
        let host = std::env::var("PA_UNIT").expect("PA_UNIT");
        let mut c = Scpi::open(&host).unwrap();
        assert!(c.send("SYST:FAUL?").unwrap().starts_with('0'), "the unit has a fault");
        for ms in [100u64, 400, 1000] {
            let st = Stream::open(&host).unwrap();
            c.send("ACQ ON").unwrap();
            std::thread::sleep(Duration::from_millis(1500));
            let held = lock(&st.queue);
            std::thread::sleep(Duration::from_millis(ms));
            drop(held);
            std::thread::sleep(Duration::from_millis(1500));
            let d = st.pull();
            let w = |o: usize| u32::from_le_bytes(d[o..o + 4].try_into().unwrap());
            let (mut o, mut frames, mut lost) = (0, 0, 0u64);
            while o + 64 <= d.len() && w(o) == 0x3153_4150 {
                lost += w(o + 28) as u64;
                frames += 1;
                o += w(o + 8) as usize;
            }
            println!("stall {ms} ms: {frames} frames, {lost} samples lost");
            assert!(frames > 1000 && o + 65536 > d.len(), "stream not read to its end");
            assert_eq!(lost, 0);
            drop(st);
            std::thread::sleep(Duration::from_millis(700));
        }
        assert!(c.send("SYST:FAUL?").unwrap().starts_with('0'));
    }
}
