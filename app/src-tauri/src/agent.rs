//! The agent port (mockup screen 11): one program on this PC talks to the app over a WebSocket on 127.0.0.1. This side
//! only carries text; what an agent may do is decided in the page (ui/src/state/agent.ts), behind the same limits as
//! the user's own controls. A web page can never connect: a browser always sends an Origin, and that is refused.
use std::net::{Ipv4Addr, TcpListener, TcpStream};
use std::sync::atomic::{AtomicBool, AtomicU32, Ordering};
use std::sync::mpsc::{channel, Sender, TryRecvError};
use std::sync::{Arc, Mutex, MutexGuard};
use std::time::Duration;
use tauri::Emitter;
use tungstenite::handshake::server::{ErrorResponse, Request, Response};
use tungstenite::protocol::{frame::coding::CloseCode, CloseFrame, WebSocketConfig};
use tungstenite::{Error, Message};

pub const PORT: u16 = pa_mcp::PORT;
const MAX_TEXT: usize = 64 * 1024;

pub enum Event {
    Open(u32),
    Text(u32, String),
    Closed(u32),
}

#[derive(Default)]
struct Shared {
    /// The connected agent: its number and the way to it. Dropping the sender closes the connection.
    client: Mutex<Option<(u32, Sender<String>)>>,
    count: AtomicU32,
    stop: AtomicBool,
}

/// The running port, `None` while it is off.
#[derive(Default)]
pub struct AgentPort(Mutex<Option<Arc<Shared>>>);

fn lock<T>(m: &Mutex<T>) -> MutexGuard<'_, T> {
    m.lock().unwrap_or_else(|p| p.into_inner())
}

// The size of the error is set by tungstenite's callback type.
#[allow(clippy::result_large_err)]
fn check(req: &Request, res: Response) -> Result<Response, ErrorResponse> {
    let host = req.headers().get("host").and_then(|h| h.to_str().ok()).unwrap_or("");
    let name = host.rsplit_once(':').map_or(host, |(n, _)| n);
    if req.headers().contains_key("origin") || !matches!(name, "127.0.0.1" | "localhost") {
        let mut no = ErrorResponse::new(Some("Not for web pages.".into()));
        *no.status_mut() = tungstenite::http::StatusCode::FORBIDDEN;
        return Err(no);
    }
    Ok(res)
}

fn talk(s: TcpStream, sh: &Shared, on: &(dyn Fn(Event) + Sync)) {
    let _ = s.set_read_timeout(Some(Duration::from_secs(2)));
    let _ = s.set_write_timeout(Some(Duration::from_secs(2)));
    let conf = WebSocketConfig::default().max_message_size(Some(MAX_TEXT)).max_frame_size(Some(MAX_TEXT));
    let Ok(mut ws) = tungstenite::accept_hdr_with_config(s, check, Some(conf)) else { return };
    let _ = ws.get_ref().set_read_timeout(Some(Duration::from_millis(20)));
    let (tx, rx) = channel();
    let id = {
        let mut c = lock(&sh.client);
        if c.is_some() {
            drop(c);
            let _ = ws.send(Message::text(r#"{"error":"Another agent is connected."}"#));
            let _ = ws.close(None);
            return;
        }
        let id = sh.count.fetch_add(1, Ordering::Relaxed) + 1;
        *c = Some((id, tx));
        id
    };
    on(Event::Open(id));
    let mut why = None;
    'talk: while !sh.stop.load(Ordering::Relaxed) {
        loop {
            match rx.try_recv() {
                Ok(t) => {
                    if ws.send(Message::text(t)).is_err() {
                        break 'talk;
                    }
                }
                Err(TryRecvError::Empty) => break,
                Err(TryRecvError::Disconnected) => {
                    // Disconnect in the app: said, so the agent does not come straight back
                    why = Some(CloseFrame { code: CloseCode::Policy, reason: "Disconnected by the user.".into() });
                    break 'talk;
                }
            }
        }
        match ws.read() {
            Ok(Message::Text(t)) => on(Event::Text(id, t.to_string())),
            Ok(Message::Close(_)) => break,
            Ok(_) => {}
            Err(Error::Io(e)) if matches!(e.kind(), std::io::ErrorKind::WouldBlock | std::io::ErrorKind::TimedOut) => {}
            Err(_) => break,
        }
    }
    let _ = ws.close(why);
    let _ = ws.flush();
    let mut c = lock(&sh.client);
    if c.as_ref().is_some_and(|x| x.0 == id) {
        *c = None;
    }
    drop(c);
    on(Event::Closed(id));
}

fn serve(l: TcpListener, sh: Arc<Shared>, on: Arc<dyn Fn(Event) + Send + Sync>) -> std::io::Result<()> {
    l.set_nonblocking(true)?;
    std::thread::Builder::new().name("pa-agent".into()).spawn(move || {
        while !sh.stop.load(Ordering::Relaxed) {
            let Ok((s, _)) = l.accept() else {
                std::thread::sleep(Duration::from_millis(50));
                continue;
            };
            let _ = s.set_nonblocking(false);
            let (sh, on) = (sh.clone(), on.clone());
            let _ = std::thread::Builder::new().name("pa-agent-talk".into()).spawn(move || talk(s, &sh, &*on));
        }
    })?;
    Ok(())
}

#[derive(serde::Serialize, Clone)]
struct Note {
    kind: &'static str,
    id: u32,
    text: String,
}

/// Open or close the port. Closing it drops the agent.
#[tauri::command]
pub fn agent_port(on: bool, app: tauri::AppHandle, port: tauri::State<'_, AgentPort>) -> Result<(), String> {
    let mut p = lock(&port.0);
    if let Some(sh) = p.take() {
        sh.stop.store(true, Ordering::Relaxed);
        std::thread::sleep(Duration::from_millis(80));
    }
    if !on {
        return Ok(());
    }
    let l = TcpListener::bind((Ipv4Addr::LOCALHOST, PORT)).map_err(|e| format!("Port {PORT} is taken: {e}"))?;
    let sh = Arc::new(Shared::default());
    let tell = move |e: Event| {
        let n = match e {
            Event::Open(id) => Note { kind: "open", id, text: String::new() },
            Event::Text(id, text) => Note { kind: "text", id, text },
            Event::Closed(id) => Note { kind: "closed", id, text: String::new() },
        };
        let _ = app.emit("agent", n);
    };
    serve(l, sh.clone(), Arc::new(tell)).map_err(|e| e.to_string())?;
    *p = Some(sh);
    Ok(())
}

/// Answer agent `id`. An answer for an agent that has left is dropped.
#[tauri::command]
pub fn agent_reply(id: u32, text: String, port: tauri::State<'_, AgentPort>) {
    if let Some(sh) = lock(&port.0).as_ref() {
        if let Some((_, tx)) = lock(&sh.client).as_ref().filter(|c| c.0 == id) {
            let _ = tx.send(text);
        }
    }
}

/// Close the connection of the agent.
#[tauri::command]
pub fn agent_drop(port: tauri::State<'_, AgentPort>) {
    if let Some(sh) = lock(&port.0).as_ref() {
        *lock(&sh.client) = None;
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use tungstenite::client::IntoClientRequest;

    fn port() -> (u16, Arc<Shared>, std::sync::mpsc::Receiver<Event>) {
        let l = TcpListener::bind("127.0.0.1:0").unwrap();
        let n = l.local_addr().unwrap().port();
        let sh = Arc::new(Shared::default());
        let (tx, rx) = channel();
        let tx = Mutex::new(tx);
        serve(l, sh.clone(), Arc::new(move |e| lock(&tx).send(e).unwrap())).unwrap();
        (n, sh, rx)
    }
    const W: Duration = Duration::from_secs(3);

    #[test]
    fn carries_text_both_ways_and_takes_one_agent() {
        let (n, sh, rx) = port();
        let url = format!("ws://127.0.0.1:{n}");
        let (mut a, _) = tungstenite::connect(&url).unwrap();
        assert!(matches!(rx.recv_timeout(W), Ok(Event::Open(1))));
        a.send(Message::text("hi")).unwrap();
        assert!(matches!(rx.recv_timeout(W), Ok(Event::Text(1, t)) if t == "hi"));
        lock(&sh.client).as_ref().unwrap().1.send("yo".into()).unwrap();
        assert_eq!(a.read().unwrap().to_text().unwrap(), "yo");
        let (mut b, _) = tungstenite::connect(&url).unwrap();
        assert!(b.read().unwrap().to_text().unwrap().contains("Another agent"));
        *lock(&sh.client) = None;
        assert!(matches!(rx.recv_timeout(W), Ok(Event::Closed(1))));
        assert!(matches!(a.read(), Ok(Message::Close(Some(f))) if f.code == CloseCode::Policy));
        sh.stop.store(true, Ordering::Relaxed);
    }

    #[test]
    fn refuses_web_pages() {
        let (n, sh, _rx) = port();
        for (h, v) in [("origin", "https://example.com"), ("origin", "null"), ("host", "evil.example:47810")] {
            let mut r = format!("ws://127.0.0.1:{n}").into_client_request().unwrap();
            r.headers_mut().insert(h, v.parse().unwrap());
            assert!(matches!(tungstenite::connect(r), Err(Error::Http(x)) if x.status() == 403), "{h}: {v}");
        }
        assert!(lock(&sh.client).is_none());
        sh.stop.store(true, Ordering::Relaxed);
    }

    /// The shipped client against the real port. Needs Python: `cargo test -p poweranalyzer -- --ignored`.
    #[test]
    #[ignore]
    fn python_client_talks_to_the_port() {
        let (n, sh, rx) = port();
        let code = format!("import poweranalyzer as p; c = p.connect('t', {n}); print(c.info['ok'], len(c.call('big', s='x' * 40000)))");
        let dir = concat!(env!("CARGO_MANIFEST_DIR"), "/../clients");
        let py = std::thread::spawn(move || std::process::Command::new("python").args(["-B", "-c", &code]).current_dir(dir).output().unwrap());
        for _ in 0..2 {
            let t = loop {
                match rx.recv_timeout(W).unwrap() {
                    Event::Text(_, t) => break t,
                    _ => continue,
                }
            };
            let m: serde_json::Value = serde_json::from_str(&t).unwrap();
            let result = if m["method"] == "hello" { serde_json::json!({"ok": m["params"]["name"]}) } else { serde_json::json!("y".repeat(70_000)) };
            lock(&sh.client).as_ref().unwrap().1.send(serde_json::json!({"id": m["id"], "result": result}).to_string()).unwrap();
        }
        let o = py.join().unwrap();
        assert_eq!(String::from_utf8_lossy(&o.stdout).trim(), "t 70000", "{}", String::from_utf8_lossy(&o.stderr));
        sh.stop.store(true, Ordering::Relaxed);
    }
}
