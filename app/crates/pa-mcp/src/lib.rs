//! `poweranalyzer mcp`: an MCP server over stdio (one JSON-RPC message per line) in front of the running app's agent
//! port (src-tauri/src/agent.rs). It only carries calls: whether agents may connect, read or control, and every limit,
//! is decided in the app (ui/src/state/agent.ts). It connects at the first tool call, so a waiting agent holds nothing.
use serde_json::{json, Value};
use std::io::{BufRead, Read, Write};
use std::net::{Ipv4Addr, SocketAddr, TcpStream};
use std::sync::mpsc::channel;
use std::sync::{Arc, Mutex};
use std::time::Duration;
use tungstenite::protocol::frame::coding::CloseCode;
use tungstenite::{Error, Message, WebSocket};

/// The app's agent port.
pub const PORT: u16 = 47810;
/// Newest first. A client that asks for another one gets the newest.
const PROTOCOLS: [&str; 4] = ["2025-11-25", "2025-06-18", "2025-03-26", "2024-11-05"];
const MAX_LINE: u64 = 1 << 20;
const NOT_THERE: &str = "PowerAnalyzer is not reachable. Start the app and turn on Tools, Agent access.";
const SENT_AWAY: &str = "Disconnected by the user in PowerAnalyzer. Start this server again to reconnect.";

fn tool(name: &str, title: &str, about: &str, props: Value, need: &[&str], read: bool) -> Value {
    json!({ "name": name, "title": title, "description": about,
        "inputSchema": { "type": "object", "properties": props, "required": need, "additionalProperties": false },
        "annotations": { "readOnlyHint": read, "destructiveHint": !read, "idempotentHint": true, "openWorldHint": false } })
}

/// The tools as `tools/list` gives them. Limits named here are for the reader: the app checks them.
pub fn tools() -> Vec<Value> {
    let sec = |max: f64, about: &str| json!({ "type": "number", "minimum": 0.01, "maximum": max, "description": about });
    vec![
        tool("status", "Status", "Unit, output, set voltage, current limit, range, faults, the newest reading, the access mode and the names of the open recordings.", json!({}), &[], true),
        tool("measure", "Measure", "Mean, min and max of current, voltage and power over the last seconds, with charge, energy and lost samples. SI units.",
            json!({ "seconds": sec(600.0, "Length. Default 2."), "quantity": { "type": "string", "enum": ["current", "voltage", "power"], "description": "Only this one. Default all." } }), &[], true),
        tool("record", "Record", "Records the next seconds at the full rate and opens them as a tab in the app. Returns the recording's name and figures.",
            json!({ "seconds": sec(25.0, "Length. Default 2.") }), &[], true),
        tool("compare", "Compare", "Compares two open recordings over their whole length: mean and max current, charge, energy, and the change of a against b in percent.",
            json!({ "a": { "type": "string", "description": "Name of the recording." }, "b": { "type": "string", "description": "Name of the one to compare with." } }), &["a", "b"], true),
        tool("set_voltage", "Set voltage", "Sets the output voltage, 0 to 15 V. Only when the user has set Control. Never switches the output on.",
            json!({ "volts": { "type": "number", "minimum": 0, "maximum": 15 } }), &["volts"], false),
        tool("set_limit", "Set current limit", "Sets the current limit, 0 to 3 A. Only when the user has set Control.",
            json!({ "amps": { "type": "number", "minimum": 0, "maximum": 3 } }), &["amps"], false),
    ]
}

/// The connection to the app.
pub struct App {
    port: u16,
    name: Arc<Mutex<String>>,
    ws: Option<WebSocket<TcpStream>>,
    count: u64,
    /// The user pressed Disconnect: stay away.
    away: bool,
}

impl App {
    pub fn new(port: u16, name: Arc<Mutex<String>>) -> Self {
        App { port, name, ws: None, count: 0, away: false }
    }

    fn read_for(&mut self, t: Duration) -> Result<Option<String>, String> {
        let Some(ws) = self.ws.as_mut() else { return Err(NOT_THERE.into()) };
        ws.get_ref().set_read_timeout(Some(t)).map_err(|e| e.to_string())?;
        loop {
            return match ws.read() {
                Ok(Message::Text(s)) => Ok(Some(s.to_string())),
                Ok(Message::Close(f)) => {
                    self.ws = None;
                    if f.is_some_and(|f| f.code == CloseCode::Policy) {
                        self.away = true;
                        return Err(SENT_AWAY.into());
                    }
                    Err("PowerAnalyzer closed the connection.".into())
                }
                Ok(_) => continue,
                Err(Error::Io(e)) if matches!(e.kind(), std::io::ErrorKind::WouldBlock | std::io::ErrorKind::TimedOut) => Ok(None),
                Err(e) => {
                    self.ws = None;
                    Err(format!("PowerAnalyzer closed the connection: {e}."))
                }
            };
        }
    }

    fn open(&mut self) -> Result<(), String> {
        // was the connection closed while nobody was asking?
        if self.ws.is_some() {
            let _ = self.read_for(Duration::from_millis(1));
        }
        if self.away {
            return Err(SENT_AWAY.into());
        }
        if self.ws.is_some() {
            return Ok(());
        }
        let at = SocketAddr::from((Ipv4Addr::LOCALHOST, self.port));
        let s = TcpStream::connect_timeout(&at, Duration::from_secs(3)).map_err(|_| NOT_THERE.to_string())?;
        let _ = s.set_nodelay(true);
        let limit = Some(Duration::from_secs(5));
        s.set_read_timeout(limit).and_then(|()| s.set_write_timeout(limit)).map_err(|e| e.to_string())?;
        let (ws, _) = tungstenite::client(format!("ws://127.0.0.1:{}/", self.port), s).map_err(|e| format!("PowerAnalyzer refused the connection: {e}."))?;
        self.ws = Some(ws);
        let name = self.name.lock().unwrap_or_else(|p| p.into_inner()).clone();
        self.ask("hello", &json!({ "name": name }), Duration::from_secs(5)).inspect_err(|_| self.ws = None).map(|_| ())
    }

    fn ask(&mut self, method: &str, params: &Value, wait: Duration) -> Result<Value, String> {
        self.count += 1;
        let id = self.count;
        let Some(ws) = self.ws.as_mut() else { return Err(NOT_THERE.into()) };
        if let Err(e) = ws.send(Message::text(json!({ "id": id, "method": method, "params": params }).to_string())) {
            self.ws = None;
            return Err(format!("PowerAnalyzer closed the connection: {e}."));
        }
        loop {
            let Some(t) = self.read_for(wait)? else {
                // a late answer must never be taken for the next call's
                self.ws = None;
                return Err("PowerAnalyzer did not answer in time.".into());
            };
            let mut m: Value = serde_json::from_str(&t).map_err(|e| format!("Unreadable answer: {e}."))?;
            // the busy port answers without a number, then closes
            if m["id"] != json!(id) && !m["id"].is_null() {
                continue;
            }
            return match m["error"].as_str() {
                Some(e) => Err(e.to_string()),
                None => Ok(m["result"].take()),
            };
        }
    }

    /// One tool call, passed on under the same name.
    pub fn call(&mut self, tool: &str, args: &Value) -> Result<Value, String> {
        self.open()?;
        let secs = if tool == "record" { args["seconds"].as_f64().unwrap_or(2.0).clamp(0.0, 600.0) } else { 0.0 };
        self.ask(tool, args, Duration::from_secs_f64(secs + 15.0))
    }
}

/// What to do with one line.
pub enum Next {
    Say(Value),
    Call { id: Value, tool: String, args: Value },
    Nothing,
}

fn fail(id: Value, code: i32, text: &str) -> Next {
    Next::Say(json!({ "jsonrpc": "2.0", "id": id, "error": { "code": code, "message": text } }))
}

/// One line from the client. `name` takes the client's own name.
pub fn read_line(line: &str, name: &Mutex<String>, version: &str) -> Next {
    let Ok(m) = serde_json::from_str::<Value>(line) else { return fail(Value::Null, -32700, "Not JSON.") };
    let id = m.get("id").cloned();
    if !m.is_object() || m["jsonrpc"] != "2.0" || !matches!(id, None | Some(Value::String(_) | Value::Number(_))) {
        return fail(Value::Null, -32600, "Not a JSON-RPC 2.0 message.");
    }
    let Some(method) = m["method"].as_str() else {
        // an answer to something this server never asks
        return if m.get("result").is_some() || m.get("error").is_some() { Next::Nothing } else { fail(id.unwrap_or_default(), -32600, "No method.") };
    };
    // a message without a number is a notice: never answered
    let Some(id) = id else { return Next::Nothing };
    let p = &m["params"];
    let ok = |r: Value| Next::Say(json!({ "jsonrpc": "2.0", "id": id, "result": r }));
    match method {
        "initialize" => {
            let c = &p["clientInfo"];
            if let Some(n) = c["title"].as_str().or(c["name"].as_str()).map(str::trim).filter(|n| !n.is_empty()) {
                *name.lock().unwrap_or_else(|e| e.into_inner()) = n.chars().take(32).collect();
            }
            let v = PROTOCOLS.iter().find(|v| p["protocolVersion"] == **v).unwrap_or(&PROTOCOLS[0]);
            ok(json!({ "protocolVersion": v, "capabilities": { "tools": {} },
                "serverInfo": { "name": "poweranalyzer", "title": "PowerAnalyzer", "version": version },
                "instructions": "Measures with the PowerAnalyzer that is open on this PC. Values are in volts, amps, watts, coulombs and joules. A refusal is the user's choice or a limit: report it, do not work around it." }))
        }
        "ping" => ok(json!({})),
        "tools/list" => ok(json!({ "tools": tools() })),
        "tools/call" => {
            let t = p["name"].as_str().unwrap_or("");
            let args = match p.get("arguments") {
                None | Some(Value::Null) => json!({}),
                Some(a) if a.is_object() => a.clone(),
                Some(_) => return fail(id, -32602, "Arguments must be an object."),
            };
            let Some(def) = tools().into_iter().find(|x| x["name"] == t) else { return fail(id, -32602, "Unknown tool.") };
            let props = &def["inputSchema"]["properties"];
            if let Some(k) = args.as_object().and_then(|a| a.keys().find(|k| props.get(k.as_str()).is_none())) {
                return fail(id, -32602, &format!("Unknown argument: {}.", k.chars().take(40).collect::<String>()));
            }
            Next::Call { id, tool: t.into(), args }
        }
        _ => fail(id, -32601, "Unknown method."),
    }
}

/// The result of a call. A refusal is a tool error the agent can read, not a protocol error.
pub fn result(id: Value, r: Result<Value, String>) -> Value {
    let r = match r {
        Ok(v) => json!({ "content": [{ "type": "text", "text": v.to_string() }], "structuredContent": if v.is_object() { v } else { json!({ "value": v }) } }),
        Err(e) => json!({ "content": [{ "type": "text", "text": e }], "isError": true }),
    };
    json!({ "jsonrpc": "2.0", "id": id, "result": r })
}

/// Runs until the client closes its end. Calls run one after another, `ping` is answered meanwhile.
pub fn serve(input: impl BufRead, out: impl Write + Send + 'static, port: u16, version: &str) -> std::io::Result<()> {
    let out = Arc::new(Mutex::new(out));
    let say = |out: &Mutex<dyn Write + Send>, v: &Value| -> std::io::Result<()> {
        let mut o = out.lock().unwrap_or_else(|p| p.into_inner());
        writeln!(o, "{v}")?;
        o.flush()
    };
    let name = Arc::new(Mutex::new("agent".to_string()));
    let (tx, rx) = channel::<(Value, String, Value)>();
    let (o2, mut app) = (out.clone(), App::new(port, name.clone()));
    std::thread::spawn(move || {
        for (id, tool, args) in rx {
            let r = app.call(&tool, &args);
            if say(&*o2, &result(id, r)).is_err() {
                return;
            }
        }
    });
    let mut input = input;
    let mut line = Vec::new();
    loop {
        line.clear();
        if input.by_ref().take(MAX_LINE).read_until(b'\n', &mut line)? == 0 {
            return Ok(());
        }
        if line.len() as u64 == MAX_LINE && line.last() != Some(&b'\n') {
            return Err(std::io::Error::new(std::io::ErrorKind::InvalidData, "Line over 1 MB."));
        }
        let text = String::from_utf8_lossy(&line);
        if text.trim().is_empty() {
            continue;
        }
        match read_line(text.trim(), &name, version) {
            Next::Say(v) => say(&*out, &v)?,
            Next::Call { id, tool, args } => {
                if tx.send((id, tool, args)).is_err() {
                    return Ok(());
                }
            }
            Next::Nothing => {}
        }
    }
}

/// True when the program was started as `poweranalyzer mcp`; returns after the client has gone.
pub fn cli(args: &[String], version: &str) -> bool {
    if args.get(1).map(String::as_str) != Some("mcp") {
        return false;
    }
    // another port only for tests
    let port = std::env::var("PA_AGENT_PORT").ok().and_then(|p| p.parse().ok()).unwrap_or(PORT);
    if let Err(e) = serve(std::io::stdin().lock(), std::io::stdout(), port, version) {
        eprintln!("poweranalyzer mcp: {e}");
        std::process::exit(1);
    }
    true
}
