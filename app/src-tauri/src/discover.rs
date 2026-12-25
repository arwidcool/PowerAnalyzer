//! "Scan again": the units on the local network, over mDNS. One plain DNS question goes out of every network card, and
//! a unit answers it straight back (firmware src/net/Net.cpp mdnsSend). Then each unit found is asked `*IDN?` once on
//! its SCPI port, for the firmware version. It only asks: nothing is changed.
use serde::Serialize;
use std::collections::BTreeMap;
use std::io::{BufRead, BufReader, Read, Write};
use std::net::{IpAddr, Ipv4Addr, SocketAddr, TcpStream, ToSocketAddrs, UdpSocket};
use std::time::{Duration, Instant};

const SERVICE: &str = "_scpi-raw._tcp.local";
const PTR: u16 = 12;
const WAIT: Duration = Duration::from_millis(1500);

#[derive(Serialize, Clone, PartialEq, Debug)]
pub struct Found {
    pub addr: String,
    pub name: String,
    /// From `*IDN?`. None: no answer, the SCPI port is busy or closed.
    pub fw: Option<String>,
}

fn question() -> Vec<u8> {
    let mut q = vec![0x50, 0x41, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0];
    for l in SERVICE.split('.') {
        q.push(l.len() as u8);
        q.extend_from_slice(l.as_bytes());
    }
    q.extend_from_slice(&[0, 0, PTR as u8, 0, 1]);
    q
}

fn be16(m: &[u8], at: usize) -> Option<usize> {
    Some(usize::from(*m.get(at)?) << 8 | usize::from(*m.get(at + 1)?))
}

/// The labels of a (compressed) name and the offset after it. None when the packet is broken.
fn name(m: &[u8], mut at: usize) -> Option<(Vec<String>, usize)> {
    let (mut out, mut end, mut jumps) = (Vec::new(), None, 0);
    loop {
        let l = usize::from(*m.get(at)?);
        match l & 0xC0 {
            0xC0 => {
                jumps += 1;
                if jumps > 8 {
                    return None;
                }
                end.get_or_insert(at + 2);
                at = be16(m, at)? & 0x3FFF;
            }
            0 if l == 0 => return Some((out, end.unwrap_or(at + 1))),
            0 => {
                out.push(String::from_utf8_lossy(m.get(at + 1..at + 1 + l)?).into_owned());
                at += 1 + l;
            }
            _ => return None,
        }
    }
}

/// The unit's name in one answer, None for anything that is not a PowerAnalyzer.
fn unit_name(m: &[u8]) -> Option<String> {
    if m.get(2)? & 0x80 == 0 {
        return None;
    }
    let (questions, records) = (be16(m, 4)?, be16(m, 6)?);
    let mut at = 12;
    for _ in 0..questions {
        at = name(m, at)?.1 + 4;
    }
    for _ in 0..records {
        let (owner, p) = name(m, at)?;
        let (kind, len) = (be16(m, p)?, be16(m, p + 8)?);
        if kind == usize::from(PTR) && owner.join(".").eq_ignore_ascii_case(SERVICE) {
            let inst = name(m, p + 10)?.0.into_iter().next()?;
            if inst.starts_with("PowerAnalyzer") {
                return Some(inst);
            }
        }
        at = p + 10 + len;
    }
    None
}

/// Every IPv4 address of this PC: a question goes out of one card only, so each card asks for itself.
fn cards() -> Vec<Ipv4Addr> {
    let host = std::env::var("COMPUTERNAME").or_else(|_| std::env::var("HOSTNAME")).unwrap_or_default();
    let mut v: Vec<Ipv4Addr> = (host.as_str(), 0)
        .to_socket_addrs()
        .map(|a| a.filter_map(|s| if let IpAddr::V4(ip) = s.ip() { Some(ip) } else { None }).collect())
        .unwrap_or_default();
    v.push(Ipv4Addr::UNSPECIFIED);
    v.dedup();
    v
}

fn ask(from: &[Ipv4Addr], to: SocketAddr, wait: Duration) -> Result<Vec<Found>, String> {
    let q = question();
    let mut socks = Vec::new();
    let mut last = String::new();
    for ip in from {
        let r = UdpSocket::bind((*ip, 0)).and_then(|s| {
            s.set_read_timeout(Some(Duration::from_millis(20)))?;
            s.send_to(&q, to)?;
            Ok(s)
        });
        match r {
            Ok(s) => socks.push(s),
            Err(e) => last = e.to_string(),
        }
    }
    if socks.is_empty() {
        return Err(format!("No network: {last}"));
    }
    let (mut found, mut buf, end) = (BTreeMap::new(), [0u8; 1600], Instant::now() + wait);
    while Instant::now() < end {
        for s in &socks {
            if let Ok((n, SocketAddr::V4(a))) = s.recv_from(&mut buf) {
                if let Some(name) = unit_name(&buf[..n]) {
                    found.insert(*a.ip(), name);
                }
            }
        }
    }
    Ok(found.into_iter().map(|(ip, name)| Found { addr: ip.to_string(), name, fw: None }).collect())
}

/// The firmware version of the unit at `to`: "maker,model,serial,firmware" of `*IDN?`.
fn firmware(to: SocketAddr, wait: Duration) -> Option<String> {
    let mut s = TcpStream::connect_timeout(&to, wait).ok()?;
    s.set_read_timeout(Some(wait)).ok()?;
    s.set_write_timeout(Some(wait)).ok()?;
    s.write_all(b"*IDN?\n").ok()?;
    let mut line = String::new();
    BufReader::new(s).take(256).read_line(&mut line).ok()?;
    line.trim().split(',').nth(3).map(|f| f.trim().to_string()).filter(|f| !f.is_empty())
}

/// `skip`: the unit in use here, which is known already and is not asked a second time.
#[tauri::command]
pub async fn scan_units(skip: Option<String>) -> Result<Vec<Found>, String> {
    tauri::async_runtime::spawn_blocking(move || {
        let mut f = ask(&cards(), SocketAddr::from(([224, 0, 0, 251], 5353)), WAIT)?;
        std::thread::scope(|s| {
            for u in f.iter_mut().filter(|u| Some(&u.addr) != skip.as_ref()) {
                s.spawn(move || {
                    if let Ok(ip) = u.addr.parse::<IpAddr>() {
                        u.fw = firmware(SocketAddr::new(ip, pa_link::PORT_SCPI), Duration::from_millis(1000));
                    }
                });
            }
        });
        Ok(f)
    })
    .await
    .map_err(|e| e.to_string())?
}

#[cfg(test)]
mod tests {
    use super::*;

    /// An answer laid out as Net.cpp mdnsSend writes it: the question back, an A record, then the service's PTR.
    fn answer(inst: &str) -> Vec<u8> {
        let q = question();
        let mut m = q[..2].to_vec();
        m.extend_from_slice(&[0x84, 0, 0, 1, 0, 2, 0, 0, 0, 0]);
        m.extend_from_slice(&q[12..]);
        m.extend_from_slice(b"\x02pa\x05local\x00\x00\x01\x00\x01\x00\x00\x00\x0a\x00\x04\x0a\x00\x00\x07");
        let owner = &q[12..q.len() - 4];
        m.extend_from_slice(owner);
        m.extend_from_slice(&[0, 12, 0, 1, 0, 0, 0, 10, 0, (1 + inst.len() + owner.len()) as u8, inst.len() as u8]);
        m.extend_from_slice(inst.as_bytes());
        m.extend_from_slice(owner);
        m
    }

    #[test]
    fn reads_the_unit_and_skips_others() {
        assert_eq!(unit_name(&answer("PowerAnalyzer 1A2B")).as_deref(), Some("PowerAnalyzer 1A2B"));
        assert_eq!(unit_name(&answer("Other scope")), None);
        assert_eq!(unit_name(&question()), None);
        let whole = answer("PowerAnalyzer 1A2B");
        for n in 0..whole.len() {
            assert_eq!(unit_name(&whole[..n]), None, "cut at {n}");
        }
    }

    #[test]
    fn a_name_that_points_at_itself_ends() {
        assert_eq!(name(&[0xC0, 0], 0), None);
    }

    #[test]
    fn finds_a_unit_that_answers() {
        let unit = UdpSocket::bind("127.0.0.1:0").unwrap();
        let to = unit.local_addr().unwrap();
        let t = std::thread::spawn(move || {
            let mut b = [0u8; 200];
            let (n, from) = unit.recv_from(&mut b).unwrap();
            assert_eq!(&b[..n], &question()[..]);
            unit.send_to(&answer("PowerAnalyzer 1A2B"), from).unwrap();
        });
        let got = ask(&[Ipv4Addr::LOCALHOST], to, Duration::from_millis(300)).unwrap();
        t.join().unwrap();
        assert_eq!(got, vec![Found { addr: "127.0.0.1".into(), name: "PowerAnalyzer 1A2B".into(), fw: None }]);
    }

    #[test]
    fn asks_a_found_unit_for_its_firmware() {
        let l = std::net::TcpListener::bind("127.0.0.1:0").unwrap();
        let to = l.local_addr().unwrap();
        let t = std::thread::spawn(move || {
            let (mut s, _) = l.accept().unwrap();
            let mut b = [0u8; 64];
            let n = s.read(&mut b).unwrap();
            s.write_all(b"ARS,PowerAnalyzer,PA-0142,26.313\n").unwrap();
            b[..n].to_vec()
        });
        assert_eq!(firmware(to, Duration::from_millis(500)).as_deref(), Some("26.313"));
        assert_eq!(t.join().unwrap(), b"*IDN?\n");
        // A unit that takes the call and says nothing: no version, and no wait past the limit.
        let quiet = std::net::TcpListener::bind("127.0.0.1:0").unwrap();
        let t0 = Instant::now();
        assert_eq!(firmware(quiet.local_addr().unwrap(), Duration::from_millis(200)), None);
        assert!(t0.elapsed() < Duration::from_millis(1500));
    }
}
