//! The server against a fake agent port: framing, tools, refusals, and what happens when the app is not there.
#![allow(clippy::unwrap_used)]
use pa_mcp::serve;
use serde_json::{json, Value};
use std::io::{BufReader, Cursor, Read, Write};
use std::net::TcpListener;
use std::sync::mpsc::{channel, Receiver, Sender};
use std::time::Duration;
use tungstenite::protocol::{frame::coding::CloseCode, CloseFrame};
use tungstenite::Message;

struct Out(Sender<Vec<u8>>);
impl Write for Out {
    fn write(&mut self, b: &[u8]) -> std::io::Result<usize> {
        self.0.send(b.to_vec()).map_err(|_| std::io::ErrorKind::BrokenPipe)?;
        Ok(b.len())
    }
    fn flush(&mut self) -> std::io::Result<()> {
        Ok(())
    }
}
struct In(Receiver<Vec<u8>>, Cursor<Vec<u8>>);
impl Read for In {
    fn read(&mut self, b: &mut [u8]) -> std::io::Result<usize> {
        loop {
            let n = self.1.read(b)?;
            if n > 0 {
                return Ok(n);
            }
            match self.0.recv() {
                Ok(v) => self.1 = Cursor::new(v),
                Err(_) => return Ok(0),
            }
        }
    }
}
struct Client(Option<Sender<Vec<u8>>>, Receiver<Vec<u8>>, String, Option<std::thread::JoinHandle<()>>);
impl Client {
    fn new(port: u16) -> Self {
        let ((a, b), (c, d)) = (channel(), channel());
        let h = std::thread::spawn(move || serve(BufReader::new(In(b, Cursor::new(vec![]))), Out(c), port, "9.9").unwrap());
        Client(Some(a), d, String::new(), Some(h))
    }
    fn raw(&self, s: &str) {
        self.0.as_ref().unwrap().send(format!("{s}\n").into_bytes()).unwrap();
    }
    fn next(&mut self) -> Value {
        loop {
            if let Some((l, rest)) = self.2.split_once('\n') {
                let v = serde_json::from_str(l).unwrap();
                self.2 = rest.into();
                return v;
            }
            let b = self.1.recv_timeout(Duration::from_secs(8)).expect("no answer");
            self.2 += &String::from_utf8(b).unwrap();
        }
    }
    fn ask(&mut self, id: u32, method: &str, params: Value) -> Value {
        self.raw(&json!({ "jsonrpc": "2.0", "id": id, "method": method, "params": params }).to_string());
        let v = self.next();
        assert_eq!(v["id"], id, "{v}");
        v
    }
    fn call(&mut self, id: u32, tool: &str, args: Value) -> (bool, String) {
        let v = self.ask(id, "tools/call", json!({ "name": tool, "arguments": args }));
        (v["result"]["isError"] == true, v["result"]["content"][0]["text"].as_str().unwrap_or_else(|| panic!("{v}")).into())
    }
}

/// A fake app: answers each call with `f`, `None` disconnects the way the app's Disconnect button does.
fn app(f: impl Fn(&str, &Value) -> Option<Value> + Send + 'static) -> (u16, Receiver<Value>) {
    let l = TcpListener::bind("127.0.0.1:0").unwrap();
    let port = l.local_addr().unwrap().port();
    let (tx, rx) = channel();
    std::thread::spawn(move || {
        for s in l.incoming() {
            let mut ws = tungstenite::accept(s.unwrap()).unwrap();
            while let Ok(Message::Text(t)) = ws.read() {
                let m: Value = serde_json::from_str(&t).unwrap();
                let _ = tx.send(m.clone());
                let Some(mut r) = f(m["method"].as_str().unwrap(), &m["params"]) else {
                    let _ = ws.close(Some(CloseFrame { code: CloseCode::Policy, reason: "Disconnected by the user.".into() }));
                    let _ = ws.flush();
                    while ws.read().is_ok() {}
                    break;
                };
                r["id"] = m["id"].clone();
                let _ = ws.send(Message::text(r.to_string()));
            }
        }
    });
    (port, rx)
}

#[test]
fn handshake_framing_and_errors() {
    let mut c = Client::new(1);
    let v = c.ask(1, "initialize", json!({ "protocolVersion": "2025-06-18", "capabilities": {}, "clientInfo": { "name": "t", "version": "1" } }));
    assert_eq!((&v["jsonrpc"], &v["result"]["protocolVersion"], &v["result"]["serverInfo"]["version"]), (&json!("2.0"), &json!("2025-06-18"), &json!("9.9")));
    assert_eq!(c.ask(2, "initialize", json!({ "protocolVersion": "1999-01-01" }))["result"]["protocolVersion"], "2025-11-25");
    c.raw(r#"{"jsonrpc":"2.0","method":"notifications/initialized"}"#);
    c.raw("");
    assert_eq!(c.ask(3, "ping", json!({}))["result"], json!({}), "a notice and an empty line get no answer");
    for (line, code) in [("{", -32700), ("[]", -32600), (r#"{"id":1,"method":"ping"}"#, -32600), (r#"{"jsonrpc":"2.0","id":null,"method":"ping"}"#, -32600), (r#"{"jsonrpc":"2.0","id":4,"method":"nope"}"#, -32601),
        (r#"{"jsonrpc":"2.0","id":4,"method":"tools/call","params":{"name":"scpi"}}"#, -32602), (r#"{"jsonrpc":"2.0","id":4,"method":"tools/call","params":{"name":"status","arguments":[1]}}"#, -32602),
        (r#"{"jsonrpc":"2.0","id":4,"method":"tools/call","params":{"name":"set_voltage","arguments":{"volts":1,"force":true}}}"#, -32602)] {
        c.raw(line);
        assert_eq!(c.next()["error"]["code"], code, "{line}");
    }
    let v = c.ask(5, "tools/list", json!({}));
    let l = v["result"]["tools"].as_array().unwrap();
    let names: Vec<_> = l.iter().map(|t| t["name"].as_str().unwrap()).collect();
    assert_eq!(names, ["status", "measure", "record", "compare", "set_voltage", "set_limit"]);
    let writes: Vec<_> = l.iter().filter(|t| t["annotations"]["readOnlyHint"] == false).map(|t| t["name"].as_str().unwrap()).collect();
    assert_eq!(writes, ["set_voltage", "set_limit"]);
    // the client closes its end: the server ends
    c.0 = None;
    c.3.take().unwrap().join().unwrap();
}

#[test]
fn no_app_is_a_tool_error() {
    let port = TcpListener::bind("127.0.0.1:0").unwrap().local_addr().unwrap().port();
    let (bad, t) = Client::new(port).call(1, "status", json!({}));
    assert!(bad && t.contains("not reachable"), "{t}");
}

#[test]
fn calls_reach_the_app_and_refusals_come_back() {
    let (port, seen) = app(|m, p| Some(match m {
        "hello" => json!({ "result": {} }),
        "set_voltage" => json!({ "error": "Read only. Set Control in Agent access." }),
        _ => json!({ "result": { "echo": p } }),
    }));
    let mut c = Client::new(port);
    c.ask(1, "initialize", json!({ "clientInfo": { "name": "claude-code", "title": "Claude Code" } }));
    assert_eq!(c.call(2, "measure", json!({ "seconds": 2 })), (false, r#"{"echo":{"seconds":2}}"#.into()));
    assert_eq!(c.call(3, "set_voltage", json!({ "volts": 5 })), (true, "Read only. Set Control in Agent access.".into()));
    let got: Vec<_> = seen.try_iter().map(|m| (m["method"].as_str().unwrap().to_string(), m["params"].clone())).collect();
    assert_eq!(got, [("hello".into(), json!({ "name": "Claude Code" })), ("measure".into(), json!({ "seconds": 2 })), ("set_voltage".into(), json!({ "volts": 5 }))]);
}

#[test]
fn ping_is_answered_during_a_call() {
    let (port, _s) = app(|m, _| {
        if m == "record" {
            std::thread::sleep(Duration::from_millis(600));
        }
        Some(json!({ "result": {} }))
    });
    let mut c = Client::new(port);
    c.raw(r#"{"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"name":"record","arguments":{"seconds":0.5}}}"#);
    c.raw(r#"{"jsonrpc":"2.0","id":2,"method":"ping"}"#);
    assert_eq!((c.next()["id"].clone(), c.next()["id"].clone()), (json!(2), json!(1)));
}

#[test]
fn after_disconnect_it_stays_away() {
    let (port, seen) = app(|m, _| (m == "hello").then(|| json!({ "result": {} })));
    let mut c = Client::new(port);
    let (bad, t) = c.call(1, "status", json!({}));
    assert!(bad && t.contains("Disconnected by the user"), "{t}");
    assert!(c.call(2, "status", json!({})).1.contains("Disconnected by the user"));
    assert_eq!(seen.try_iter().count(), 2, "hello and one status, no second connection");
}

#[test]
fn a_busy_port_says_so() {
    let l = TcpListener::bind("127.0.0.1:0").unwrap();
    let port = l.local_addr().unwrap().port();
    std::thread::spawn(move || {
        let mut ws = tungstenite::accept(l.accept().unwrap().0).unwrap();
        let _ = ws.send(Message::text(r#"{"error":"Another agent is connected."}"#));
        let _ = ws.close(None);
        while ws.read().is_ok() {}
    });
    assert_eq!(Client::new(port).call(1, "status", json!({})), (true, "Another agent is connected.".into()));
}
