//! Zero-dependency cross-process JIT broker holding a single `owner_new()` context.
//! Clients (Rust, Python, JS/TS, Go, etc.) share one Coffee JIT instance over a
//! Unix domain socket (Unix) or TCP loopback using 4-byte LE length-prefixed JSON.
//!
//! Usage:
//!   cfjit-host --socket /tmp/cfjit.sock   (Unix only)
//!   cfjit-host --tcp 127.0.0.1:7878       (Linux, macOS, Windows; port 0 allowed)
//!   cfjit-host --pipe \\.\pipe\cfjit-host   (Windows native Named Pipe)

use cfjit::{Context, Mode, Module};
use std::borrow::Cow;
use std::cell::RefCell;
use std::collections::BTreeMap;
use std::ffi::c_void;
use std::io::{self, IoSlice, Read, Write};
use std::net::{TcpListener, TcpStream};
#[cfg(unix)]
use std::os::unix::net::{UnixListener, UnixStream};
#[cfg(unix)]
use std::path::Path;
use std::sync::atomic::{AtomicBool, AtomicUsize, Ordering};
use std::sync::{Arc, Mutex};
use std::thread;
use std::time::Duration;

#[cfg(any(target_os = "linux", target_os = "macos"))]
#[path = "cfjit-host/readiness.rs"]
mod readiness;
#[cfg(windows)]
#[path = "cfjit-host/readiness_windows.rs"]
mod readiness;

const MAX_FRAME_BYTES: usize = 64 * 1024 * 1024;
const MAX_CONNECTIONS: usize = 64;
const IO_TIMEOUT: Duration = Duration::from_secs(30);

type Object<'a> = BTreeMap<Cow<'a, str>, Json<'a>>;

#[derive(Clone, Debug, PartialEq)]
enum Json<'a> {
    Null,
    Bool(bool),
    Int(i64),
    Str(Cow<'a, str>),
    Array(Vec<Json<'a>>),
    Object(Object<'a>),
}

impl<'a> Json<'a> {
    fn as_obj(&self) -> Option<&Object<'a>> {
        match self {
            Json::Object(m) => Some(m),
            _ => None,
        }
    }
    fn as_str(&self) -> Option<&str> {
        match self {
            Json::Str(s) => Some(s.as_ref()),
            _ => None,
        }
    }
    fn as_i64(&self) -> Option<i64> {
        match self {
            Json::Int(n) => Some(*n),
            _ => None,
        }
    }
    fn as_array(&self) -> Option<&[Json<'a>]> {
        match self {
            Json::Array(a) => Some(a.as_slice()),
            _ => None,
        }
    }
}

struct JsonParser<'a> {
    input: &'a str,
    pos: usize,
}

// Scan whole words of an already validated UTF-8 frame. A byte below the
// threshold sets its high bit on subtraction if it started below 0x80.
// A borrow between lanes can only cause an earlier scalar recheck.
fn plain_prefix(bytes: &[u8]) -> usize {
    const ONES: u64 = 0x0101_0101_0101_0101;
    const HIGH: u64 = ONES * 0x80;
    let mut n = 0;
    while let Some(chunk) = bytes[n..].first_chunk::<8>() {
        let word = u64::from_ne_bytes(*chunk);
        let quote = word ^ (ONES * u64::from(b'"'));
        let slash = word ^ (ONES * u64::from(b'\\'));
        let special = (word.wrapping_sub(ONES * 32) & !word)
            | (quote.wrapping_sub(ONES) & !quote)
            | (slash.wrapping_sub(ONES) & !slash);
        if special & HIGH != 0 {
            break;
        }
        n += 8;
    }
    while let Some(&b) = bytes.get(n) {
        if b < 0x20 || b == b'"' || b == b'\\' {
            break;
        }
        n += 1;
    }
    n
}

impl<'a> JsonParser<'a> {
    fn new(input: &'a str) -> Self {
        Self {
            input,
            pos: 0,
        }
    }

    fn skip_ws(&mut self) {
        while self.pos < self.input.len() && matches!(self.input.as_bytes()[self.pos], b' ' | b'\t' | b'\r' | b'\n') {
            self.pos += 1;
        }
    }

    fn peek(&self) -> Option<u8> {
        self.input.as_bytes().get(self.pos).copied()
    }

    fn parse_full(mut self) -> Result<Json<'a>, &'static str> {
        self.skip_ws();
        let val = self.parse_value(0)?;
        self.skip_ws();
        if self.pos != self.input.len() {
            return Err("trailing characters after JSON value");
        }
        Ok(val)
    }

    fn parse_value(&mut self, depth: usize) -> Result<Json<'a>, &'static str> {
        if depth > 32 {
            return Err("JSON nesting too deep");
        }
        self.skip_ws();
        match self.peek().ok_or("unexpected end of JSON")? {
            b'{' => self.parse_object(depth + 1),
            b'[' => self.parse_array(depth + 1),
            b'"' => self.parse_string().map(Json::Str),
            b't' => self.expect(b"true", Json::Bool(true)),
            b'f' => self.expect(b"false", Json::Bool(false)),
            b'n' => self.expect(b"null", Json::Null),
            b'-' | b'0'..=b'9' => self.parse_int().map(Json::Int),
            _ => Err("invalid JSON token"),
        }
    }

    fn expect(&mut self, lit: &[u8], out: Json<'a>) -> Result<Json<'a>, &'static str> {
        if self.input.as_bytes().get(self.pos..self.pos + lit.len()) == Some(lit) {
            self.pos += lit.len();
            Ok(out)
        } else {
            Err("invalid JSON literal")
        }
    }

    fn parse_hex4(&mut self) -> Result<u16, &'static str> {
        let slice = self
            .input.as_bytes()
            .get(self.pos..self.pos + 4)
            .ok_or("truncated \\u escape")?;
        let s = std::str::from_utf8(slice).map_err(|_| "invalid \\u escape")?;
        let v = u16::from_str_radix(s, 16).map_err(|_| "invalid hex in \\u escape")?;
        self.pos += 4;
        Ok(v)
    }

    fn parse_string(&mut self) -> Result<Cow<'a, str>, &'static str> {
        if self.peek() != Some(b'"') {
            return Err("expected '\"'");
        }
        self.pos += 1;
        // The frame is already UTF-8. ASCII delimiters are always at code
        // point boundaries. Borrow entire plain strings (including modules)
        // and only allocate when an escape actually needs decoding.
        let mut out = String::new();
        loop {
            let start = self.pos;
            self.pos += plain_prefix(&self.input.as_bytes()[start..]);
            let span = &self.input[start..self.pos];
            match self.peek() {
                Some(b'"') => {
                    self.pos += 1;
                    if out.is_empty() {
                        return Ok(Cow::Borrowed(span));
                    }
                    out.push_str(span);
                    return Ok(Cow::Owned(out));
                }
                Some(b'\\') => {
                    out.push_str(span);
                    self.pos += 1;
                }
                Some(_) => return Err("unescaped control character"),
                None => return Err("unterminated string"),
            }
            let esc = *self.input.as_bytes().get(self.pos).ok_or("truncated escape")?;
            self.pos += 1;
            match esc {
                b'"' => out.push('"'),
                b'\\' => out.push('\\'),
                b'/' => out.push('/'),
                b'b' => out.push('\x08'),
                b'f' => out.push('\x0c'),
                b'n' => out.push('\n'),
                b'r' => out.push('\r'),
                b't' => out.push('\t'),
                b'u' => {
                    let hi = self.parse_hex4()?;
                    if (0xD800..=0xDBFF).contains(&hi) {
                        if self.input.as_bytes().get(self.pos..self.pos + 2) != Some(b"\\u") {
                            return Err("missing low surrogate");
                        }
                        self.pos += 2;
                        let lo = self.parse_hex4()?;
                        if !(0xDC00..=0xDFFF).contains(&lo) {
                            return Err("invalid low surrogate");
                        }
                        let cp = 0x10000 + (((hi - 0xD800) as u32) << 10) + ((lo - 0xDC00) as u32);
                        out.push(char::from_u32(cp).ok_or("invalid surrogate pair")?);
                    } else {
                        out.push(char::from_u32(hi as u32).ok_or("invalid unicode scalar")?);
                    }
                }
                _ => return Err("unknown escape sequence"),
            }
        }
    }

    fn parse_int(&mut self) -> Result<i64, &'static str> {
        let start = self.pos;
        if self.peek() == Some(b'-') {
            self.pos += 1;
        }
        let digits_start = self.pos;
        while let Some(b'0'..=b'9') = self.peek() {
            self.pos += 1;
        }
        if self.pos == digits_start {
            return Err("invalid integer");
        }
        let s = std::str::from_utf8(&self.input.as_bytes()[start..self.pos])
            .map_err(|_| "invalid integer bytes")?;
        s.parse::<i64>().map_err(|_| "integer out of i64 range")
    }

    fn parse_array(&mut self, depth: usize) -> Result<Json<'a>, &'static str> {
        self.pos += 1; // '['
        let mut items = Vec::new();
        self.skip_ws();
        if self.peek() == Some(b']') {
            self.pos += 1;
            return Ok(Json::Array(items));
        }
        loop {
            items.push(self.parse_value(depth)?);
            self.skip_ws();
            match self.peek() {
                Some(b',') => self.pos += 1,
                Some(b']') => {
                    self.pos += 1;
                    return Ok(Json::Array(items));
                }
                _ => return Err("expected ',' or ']' in array"),
            }
        }
    }

    fn parse_object(&mut self, depth: usize) -> Result<Json<'a>, &'static str> {
        self.pos += 1; // '{'
        let mut map = BTreeMap::new();
        self.skip_ws();
        if self.peek() == Some(b'}') {
            self.pos += 1;
            return Ok(Json::Object(map));
        }
        loop {
            self.skip_ws();
            let key = self.parse_string()?;
            self.skip_ws();
            if self.peek() != Some(b':') {
                return Err("expected ':' after object key");
            }
            self.pos += 1;
            let val = self.parse_value(depth)?;
            map.insert(key, val);
            self.skip_ws();
            match self.peek() {
                Some(b',') => self.pos += 1,
                Some(b'}') => {
                    self.pos += 1;
                    return Ok(Json::Object(map));
                }
                _ => return Err("expected ',' or '}' in object"),
            }
        }
    }
}

const MAX_CB_SLOTS: usize = 8;

#[derive(Clone, Default)]
struct CbSlot {
    name: String,
    arity: usize,
    used: bool,
}

type StreamCb<'a> = dyn FnMut(&str, &[i64]) -> i64 + 'a;

thread_local! {
    static ACTIVE_CB: RefCell<Option<*mut StreamCb<'static>>> = const { RefCell::new(None) };
    static CB_META: RefCell<Vec<CbSlot>> = const { RefCell::new(Vec::new()) };
}

struct CbGuard;
impl Drop for CbGuard {
    fn drop(&mut self) {
        ACTIVE_CB.with(|cell| {
            *cell.borrow_mut() = None;
        });
    }
}

fn dispatch_cb(slot: usize, all_args: &[i64; 8]) -> i64 {
    let (name, arity) = CB_META.with(|m| {
        let meta = m.borrow();
        match meta.get(slot) {
            Some(s) if s.used => (s.name.clone(), s.arity.min(8)),
            _ => (String::new(), 0),
        }
    });
    if name.is_empty() {
        return 0;
    }
    ACTIVE_CB.with(|cell| {
        let ptr = match *cell.borrow() {
            Some(p) => p,
            None => return 0,
        };
        // SAFETY: `ptr` is installed synchronously for the duration of the enclosing
        // `call_i64` / `call_void` frame and cleared by `CbGuard::drop`.
        unsafe { (*ptr)(&name, &all_args[..arity]) }
    })
}

macro_rules! cb_stub {
    ($fn_name:ident, $slot:expr) => {
        extern "C" fn $fn_name(
            a0: i64, a1: i64, a2: i64, a3: i64,
            a4: i64, a5: i64, a6: i64, a7: i64,
        ) -> i64 {
            dispatch_cb($slot, &[a0, a1, a2, a3, a4, a5, a6, a7])
        }
    };
}

cb_stub!(cb_stub_0, 0);
cb_stub!(cb_stub_1, 1);
cb_stub!(cb_stub_2, 2);
cb_stub!(cb_stub_3, 3);
cb_stub!(cb_stub_4, 4);
cb_stub!(cb_stub_5, 5);
cb_stub!(cb_stub_6, 6);
cb_stub!(cb_stub_7, 7);

fn cb_stub_ptr(slot: usize) -> *mut c_void {
    let fns: [extern "C" fn(i64, i64, i64, i64, i64, i64, i64, i64) -> i64; MAX_CB_SLOTS] = [
        cb_stub_0, cb_stub_1, cb_stub_2, cb_stub_3,
        cb_stub_4, cb_stub_5, cb_stub_6, cb_stub_7,
    ];
    fns[slot] as *const () as *mut c_void
}

struct HostState {
    ctx: Context,
    modules: Mutex<BTreeMap<i64, Module>>,
    next_id: Mutex<i64>,
    shutdown: AtomicBool,
    #[cfg(any(target_os = "linux", target_os = "macos", windows))]
    wake: readiness::Wake,
    active_conns: AtomicUsize,
    cb_slots: Mutex<Vec<CbSlot>>,
}

impl HostState {
    fn new() -> cfjit::Result<Self> {
        Ok(Self {
            ctx: Context::owner_new()?,
            modules: Mutex::new(BTreeMap::new()),
            next_id: Mutex::new(1),
            shutdown: AtomicBool::new(false),
            #[cfg(any(target_os = "linux", target_os = "macos", windows))]
            wake: readiness::Wake::new().expect("failed to create listener wakeup"),
            active_conns: AtomicUsize::new(0),
            cb_slots: Mutex::new(vec![CbSlot::default(); MAX_CB_SLOTS]),
        })
    }

    fn insert_module(&self, m: Module) -> Result<i64, &'static str> {
        let mut next = self.next_id.lock().map_err(|_| "lock poisoned")?;
        let id = *next;
        *next += 1;
        drop(next);
        self.modules.lock().map_err(|_| "lock poisoned")?.insert(id, m);
        Ok(id)
    }

    fn get_module(&self, id: i64) -> Option<Module> {
        self.modules.lock().ok()?.get(&id).copied()
    }

    fn replace_handle(&self, id: i64, new_m: Module) {
        if let Ok(mut map) = self.modules.lock() {
            map.insert(id, new_m);
        }
    }

    fn remove_module(&self, id: i64) -> Option<Module> {
        self.modules.lock().ok()?.remove(&id)
    }

    fn register_cb(&self, name: &str, arity: usize) -> Result<usize, &'static str> {
        let mut slots = self.cb_slots.lock().map_err(|_| "lock poisoned")?;
        if let Some((idx, _)) = slots.iter().enumerate().find(|(_, s)| s.used && s.name == name) {
            slots[idx].arity = arity;
            return Ok(idx);
        }
        let Some((idx, slot)) = slots.iter_mut().enumerate().find(|(_, s)| !s.used) else {
            return Err("callback slot table is full (max 8)");
        };
        unsafe { self.ctx.register(name, cb_stub_ptr(idx)) }
            .map_err(|_| "failed to register callback proxy")?;
        slot.name = name.to_string();
        slot.arity = arity;
        slot.used = true;
        Ok(idx)
    }

    fn snapshot_cb_slots(&self) -> Vec<CbSlot> {
        self.cb_slots.lock().map(|s| s.clone()).unwrap_or_default()
    }

    fn list_modules(&self) -> Vec<i64> {
        self.modules
            .lock()
            .map(|m| m.keys().copied().collect())
            .unwrap_or_default()
    }
}

fn read_frame<R: Read>(r: &mut R) -> io::Result<Option<Vec<u8>>> {
    let mut hdr = [0u8; 4];
    match r.read_exact(&mut hdr) {
        Ok(()) => {}
        Err(e) if e.kind() == io::ErrorKind::UnexpectedEof => return Ok(None),
        Err(e) => return Err(e),
    }
    let len = u32::from_le_bytes(hdr) as usize;
    if len > MAX_FRAME_BYTES {
        return Err(io::Error::new(
            io::ErrorKind::InvalidData,
            "frame exceeds maximum size",
        ));
    }
    let mut buf = vec![0u8; len];
    r.read_exact(&mut buf)?;
    Ok(Some(buf))
}

fn write_frame<W: Write>(w: &mut W, payload: &str) -> io::Result<()> {
    let bytes = payload.as_bytes();
    let len = u32::try_from(bytes.len())
        .map_err(|_| io::Error::new(io::ErrorKind::InvalidData, "response too large"))?;
    // One scatter/gather write for small replies on sockets. Named pipes
    // and other writers may consume only the header or a partial slice.
    let header = len.to_le_bytes();
    let mut parts = [IoSlice::new(&header), IoSlice::new(bytes)];
    let mut pending = if bytes.is_empty() { &mut parts[..1] } else { &mut parts[..] };
    while !pending.is_empty() {
        match w.write_vectored(pending) {
            Ok(0) => return Err(io::ErrorKind::WriteZero.into()),
            Ok(n) => IoSlice::advance_slices(&mut pending, n),
            Err(e) if e.kind() == io::ErrorKind::Interrupted => continue,
            Err(e) => return Err(e),
        }
    }
    w.flush()
}

fn json_escape(s: &str) -> String {
    let mut out = String::with_capacity(s.len());
    for ch in s.chars() {
        match ch {
            '"' => out.push_str("\\\""),
            '\\' => out.push_str("\\\\"),
            '\n' => out.push_str("\\n"),
            '\r' => out.push_str("\\r"),
            '\t' => out.push_str("\\t"),
            c if (c as u32) < 0x20 => out.push_str(&format!("\\u{:04x}", c as u32)),
            c => out.push(c),
        }
    }
    out
}

fn ok_json(body: &str) -> String {
    format!("{{\"ok\":true,{body}}}")
}

fn err_json(code: i64, msg: &str) -> String {
    format!(
        "{{\"ok\":false,\"code\":{code},\"error\":\"{}\"}}",
        json_escape(msg)
    )
}

fn format_i64_array(vals: &[i64]) -> String {
    let mut out = String::from("[");
    for (i, v) in vals.iter().enumerate() {
        if i > 0 {
            out.push(',');
        }
        out.push_str(&v.to_string());
    }
    out.push(']');
    out
}

fn parse_i64_vec(obj: &Object<'_>, key: &str, max_len: Option<usize>) -> Result<Vec<i64>, &'static str> {
    let Some(val) = obj.get(key) else {
        return Ok(Vec::new());
    };
    let arr = val.as_array().ok_or("expected integer array")?;
    if let Some(limit) = max_len {
        if arr.len() > limit {
            return Err("too many integer arguments");
        }
    }
    let mut out = Vec::with_capacity(arr.len());
    for item in arr {
        out.push(item.as_i64().ok_or("array element must be an integer")?);
    }
    Ok(out)
}

fn base64_decode(input: &str) -> Result<Vec<u8>, &'static str> {
    fn val(b: u8) -> Option<u8> {
        match b {
            b'A'..=b'Z' => Some(b - b'A'),
            b'a'..=b'z' => Some(b - b'a' + 26),
            b'0'..=b'9' => Some(b - b'0' + 52),
            b'+' => Some(62),
            b'/' => Some(63),
            _ => None,
        }
    }
    let clean: Cow<'_, [u8]> = if input.as_bytes().iter().any(u8::is_ascii_whitespace) {
        Cow::Owned(input.bytes().filter(|b| !b.is_ascii_whitespace()).collect())
    } else {
        Cow::Borrowed(input.as_bytes())
    };
    if clean.len() % 4 != 0 {
        return Err("invalid base64 length");
    }
    let mut out = Vec::with_capacity(clean.len() / 4 * 3);
    for chunk in clean.chunks_exact(4) {
        let a = val(chunk[0]).ok_or("invalid base64 char")?;
        let b = val(chunk[1]).ok_or("invalid base64 char")?;
        out.push((a << 2) | (b >> 4));
        if chunk[2] != b'=' {
            let c = val(chunk[2]).ok_or("invalid base64 char")?;
            out.push((b << 4) | (c >> 2));
            if chunk[3] != b'=' {
                let d = val(chunk[3]).ok_or("invalid base64 char")?;
                out.push((c << 6) | d);
            }
        } else if chunk[3] != b'=' {
            return Err("invalid base64 padding");
        }
    }
    Ok(out)
}

fn parse_mode(obj: &Object<'_>) -> Result<Mode, &'static str> {
    match obj.get("mode").and_then(Json::as_str).unwrap_or("worker") {
        "worker" => Ok(Mode::Worker),
        "sandbox" => {
            let heap_mb = obj.get("heap_mb").and_then(Json::as_i64).unwrap_or(0);
            if !(0..=4096).contains(&heap_mb) {
                return Err("heap_mb must be in 0..=4096");
            }
            Ok(Mode::Sandbox { heap_mb })
        }
        _ => Err("mode must be 'worker' or 'sandbox'"),
    }
}

fn handle_request<S: Read + Write>(state: &HostState, req: &str, stream: &mut S, stop: &mut bool) -> String {
    let parsed = match JsonParser::new(req).parse_full() {
        Ok(v) => v,
        Err(e) => return err_json(-1, e),
    };
    let Some(obj) = parsed.as_obj() else {
        return err_json(-1, "request must be a JSON object");
    };
    let Some(op) = obj.get("op").and_then(Json::as_str) else {
        return err_json(-1, "missing op");
    };
    match op {
        "ping" => ok_json("\"pong\":true"),
        "register_cb" => {
            let Some(name) = obj.get("name").and_then(Json::as_str) else {
                return err_json(-1, "missing callback name");
            };
            let arity = obj.get("arity").and_then(Json::as_i64).unwrap_or(1);
            if !(0..=8).contains(&arity) {
                return err_json(-1, "callback arity must be in 0..=8");
            }
            match state.register_cb(name, arity as usize) {
                Ok(slot) => ok_json(&format!("\"slot\":{slot}")),
                Err(e) => err_json(-1, e),
            }
        }
        "caps" => ok_json(&format!("\"caps\":{}", cfjit::caps())),
        "list_modules" => ok_json(&format!(
            "\"modules\":{}",
            format_i64_array(&state.list_modules())
        )),
        "shutdown" => {
            *stop = true;
            ok_json("\"shutting_down\":true")
        }
        "load" => {
            let Some(b64) = obj.get("data").and_then(Json::as_str) else {
                return err_json(-1, "missing base64 data");
            };
            let bytes = match base64_decode(b64) {
                Ok(b) => b,
                Err(e) => return err_json(-1, e),
            };
            match unsafe { state.ctx.load(&bytes) } {
                Ok(m) => match state.insert_module(m) {
                    Ok(id) => ok_json(&format!("\"module\":{id}")),
                    Err(e) => err_json(-1, e),
                },
                Err(e) => err_json(e.code, &e.message),
            }
        }
        "replace" => {
            let Some(id) = obj.get("module").and_then(Json::as_i64) else {
                return err_json(-1, "missing module id");
            };
            let Some(old) = state.get_module(id) else {
                return err_json(-1, "unknown module id");
            };
            let Some(b64) = obj.get("data").and_then(Json::as_str) else {
                return err_json(-1, "missing base64 data");
            };
            let bytes = match base64_decode(b64) {
                Ok(b) => b,
                Err(e) => return err_json(-1, e),
            };
            match unsafe { state.ctx.owner_replace(old, &bytes) } {
                Ok(new_m) => {
                    state.replace_handle(id, new_m);
                    ok_json(&format!("\"module\":{id}"))
                }
                Err(e) => err_json(e.code, &e.message),
            }
        }
        "drain" => match state.ctx.owner_drain() {
            Ok(()) => ok_json("\"drained\":true"),
            Err(e) => err_json(e.code, &e.message),
        },
        "unload" => {
            let Some(id) = obj.get("module").and_then(Json::as_i64) else {
                return err_json(-1, "missing module id");
            };
            let Some(m) = state.remove_module(id) else {
                return err_json(-1, "unknown module id");
            };
            match state.ctx.unload(m) {
                Ok(()) => ok_json(&format!("\"module\":{id}")),
                Err(e) => {
                    if let Ok(mut map) = state.modules.lock() {
                        map.insert(id, m);
                    }
                    err_json(e.code, &e.message)
                }
            }
        }
        "call_i64" => {
            let Some(name) = obj.get("name").and_then(Json::as_str) else {
                return err_json(-1, "missing entry name");
            };
            let args = match parse_i64_vec(obj, "args", Some(8)) {
                Ok(v) => v,
                Err(e) => return err_json(-1, e),
            };
            let mut bridge = |cb_name: &str, cb_args: &[i64]| -> i64 {
                let req = format!(
                    "{{\"op\":\"callback\",\"name\":\"{}\",\"args\":{}}}",
                    json_escape(cb_name),
                    format_i64_array(cb_args)
                );
                if write_frame(stream, &req).is_err() {
                    return 0;
                }
                let Ok(Some(frame)) = read_frame(stream) else {
                    return 0;
                };
                let Ok(text) = std::str::from_utf8(&frame) else {
                    return 0;
                };
                JsonParser::new(text)
                    .parse_full()
                    .ok()
                    .and_then(|v| v.as_obj().and_then(|o| o.get("value")).and_then(Json::as_i64))
                    .unwrap_or(0)
            };
            CB_META.with(|m| *m.borrow_mut() = state.snapshot_cb_slots());
            let bridge_ptr: *mut StreamCb<'_> = &mut bridge;
            let bridge_static: *mut StreamCb<'static> = unsafe { std::mem::transmute(bridge_ptr) };
            ACTIVE_CB.with(|c| *c.borrow_mut() = Some(bridge_static));
            let _guard = CbGuard;
            match unsafe { state.ctx.call_i64(name, &args) } {
                Ok(v) => ok_json(&format!("\"value\":{v}")),
                Err(e) => err_json(e.code, &e.message),
            }
        }
        "call_void" => {
            let Some(name) = obj.get("name").and_then(Json::as_str) else {
                return err_json(-1, "missing entry name");
            };
            let args = match parse_i64_vec(obj, "args", Some(8)) {
                Ok(v) => v,
                Err(e) => return err_json(-1, e),
            };
            match unsafe { state.ctx.call_void(name, &args) } {
                Ok(()) => ok_json("\"done\":true"),
                Err(e) => err_json(e.code, &e.message),
            }
        }
        "map_i64" => {
            let Some(name) = obj.get("name").and_then(Json::as_str) else {
                return err_json(-1, "missing entry name");
            };
            let inputs = match parse_i64_vec(obj, "inputs", None) {
                Ok(v) if !v.is_empty() => v,
                Ok(_) => return err_json(-1, "map inputs must be nonempty"),
                Err(e) => return err_json(-1, e),
            };
            let workers = obj.get("workers").and_then(Json::as_i64).unwrap_or(1);
            if !(1..=16).contains(&workers) {
                return err_json(-1, "workers must be in 1..=16");
            }
            match unsafe { state.ctx.map_i64(name, &inputs, workers) } {
                Ok(values) => ok_json(&format!("\"values\":{}", format_i64_array(&values))),
                Err(e) => err_json(e.code, &e.message),
            }
        }
        "run_i64" | "run_void" => {
            let Some(exe) = obj.get("exe").and_then(Json::as_str) else {
                return err_json(-1, "missing exe path");
            };
            let Some(name) = obj.get("name").and_then(Json::as_str) else {
                return err_json(-1, "missing entry name");
            };
            let Some(b64) = obj.get("data").and_then(Json::as_str) else {
                return err_json(-1, "missing base64 data");
            };
            let bytes = match base64_decode(b64) {
                Ok(b) => b,
                Err(e) => return err_json(-1, e),
            };
            let args = match parse_i64_vec(obj, "args", Some(8)) {
                Ok(v) => v,
                Err(e) => return err_json(-1, e),
            };
            let mode = match parse_mode(obj) {
                Ok(m) => m,
                Err(e) => return err_json(-1, e),
            };
            let timeout_ms = obj.get("timeout_ms").and_then(Json::as_i64).unwrap_or(0);
            if op == "run_i64" {
                match cfjit::run_i64(exe, &bytes, name, &args, mode, timeout_ms) {
                    Ok(v) => ok_json(&format!("\"value\":{v}")),
                    Err(e) => err_json(e.code, &e.message),
                }
            } else {
                match cfjit::run_void(exe, &bytes, name, &args, mode, timeout_ms) {
                    Ok(()) => ok_json("\"done\":true"),
                    Err(e) => err_json(e.code, &e.message),
                }
            }
        }
        _ => err_json(-1, "unknown op"),
    }
}

fn serve_stream<S: Read + Write>(state: Arc<HostState>, mut stream: S) {
    while let Ok(Some(frame)) = read_frame(&mut stream) {
        let mut stop = false;
        let reply = match std::str::from_utf8(&frame) {
            Ok(req) => handle_request(&state, req, &mut stream, &mut stop),
            Err(_) => err_json(-1, "invalid UTF-8 frame"),
        };
        // The accept loop owns process exit. Finish the acknowledgement
        // before waking it, even when the requesting peer has gone away.
        let sent = write_frame(&mut stream, &reply);
        if stop {
            state.shutdown.store(true, Ordering::Release);
            #[cfg(any(target_os = "linux", target_os = "macos", windows))]
            state.wake.signal();
            break;
        }
        if sent.is_err() || state.shutdown.load(Ordering::Acquire) {
            break;
        }
    }
    state.active_conns.fetch_sub(1, Ordering::AcqRel);
}

fn try_spawn_client<S: Read + Write + Send + 'static>(state: &Arc<HostState>, mut stream: S) {
    if state.active_conns.fetch_add(1, Ordering::AcqRel) >= MAX_CONNECTIONS {
        state.active_conns.fetch_sub(1, Ordering::AcqRel);
        let _ = write_frame(&mut stream, &err_json(-6, "too many concurrent clients"));
        return;
    }
    let st = Arc::clone(state);
    thread::spawn(move || serve_stream(st, stream));
}

#[cfg(unix)]
fn serve_unix(state: Arc<HostState>, path: &str) {
    let _ = std::fs::remove_file(path);
    let listener = UnixListener::bind(path).expect("failed to bind unix socket");
    listener.set_nonblocking(true).expect("set_nonblocking failed");
    println!("listening unix:{path}");
    let _ = io::stdout().flush();
    while !state.shutdown.load(Ordering::Acquire) {
        match listener.accept() {
            Ok((stream, _)) => {
                let _ = stream.set_nonblocking(false);
                let _ = stream.set_read_timeout(Some(IO_TIMEOUT));
                let _ = stream.set_write_timeout(Some(IO_TIMEOUT));
                try_spawn_client(&state, stream);
            }
            Err(e) if e.kind() == io::ErrorKind::Interrupted => continue,
            Err(e) if e.kind() == io::ErrorKind::WouldBlock => {
                #[cfg(any(target_os = "linux", target_os = "macos"))]
                if !state.wake.wait(&listener).expect("listener poll failed") {
                    break;
                }
                #[cfg(not(any(target_os = "linux", target_os = "macos")))]
                thread::sleep(Duration::from_millis(20));
            }
            Err(_) => break,
        }
    }
    if Path::new(path).exists() {
        let _ = std::fs::remove_file(path);
    }
}

fn serve_tcp(state: Arc<HostState>, addr: &str) {
    let listener = TcpListener::bind(addr).expect("failed to bind tcp address");
    let local = listener.local_addr().expect("failed to read local addr");
    listener.set_nonblocking(true).expect("set_nonblocking failed");
    #[cfg(windows)]
    state.wake.register(&listener).expect("listener registration failed");
    println!("listening tcp:{local}");
    let _ = io::stdout().flush();
    while !state.shutdown.load(Ordering::Acquire) {
        match listener.accept() {
            Ok((stream, _)) => {
                #[cfg(windows)]
                if readiness::detach(&stream).is_err() {
                    continue;
                }
                if stream.set_nonblocking(false).is_err() {
                    continue;
                }
                let _ = stream.set_read_timeout(Some(IO_TIMEOUT));
                let _ = stream.set_write_timeout(Some(IO_TIMEOUT));
                let _ = stream.set_nodelay(true);
                try_spawn_client(&state, stream);
            }
            Err(e) if e.kind() == io::ErrorKind::Interrupted => continue,
            Err(e) if e.kind() == io::ErrorKind::WouldBlock => {
                #[cfg(any(target_os = "linux", target_os = "macos", windows))]
                if !state.wake.wait(&listener).expect("listener poll failed") {
                    break;
                }
                #[cfg(not(any(target_os = "linux", target_os = "macos", windows)))]
                thread::sleep(Duration::from_millis(20));
            }
            Err(_) => break,
        }
    }
}

#[allow(dead_code)]
fn _touch_tcp_type(_: TcpStream) {}
#[cfg(unix)]
#[allow(dead_code)]
fn _touch_unix_type(_: UnixStream) {}

#[cfg(windows)]
mod win_pipe {
    use std::ffi::c_void;
    use std::io;
    use std::os::windows::ffi::OsStrExt;
    use std::ptr;

    type HANDLE = *mut c_void;
    const INVALID_HANDLE_VALUE: HANDLE = (-1isize) as HANDLE;
    const PIPE_ACCESS_DUPLEX: u32 = 0x0000_0003;
    const PIPE_TYPE_BYTE: u32 = 0x0000_0000;
    const PIPE_WAIT: u32 = 0x0000_0000;
    const PIPE_UNLIMITED_INSTANCES: u32 = 255;
    const ERROR_PIPE_CONNECTED: u32 = 535;
    const ERROR_BROKEN_PIPE: u32 = 109;

    #[link(name = "kernel32")]
    unsafe extern "system" {
        fn CreateNamedPipeW(
            name: *const u16,
            open_mode: u32,
            pipe_mode: u32,
            max_instances: u32,
            out_buf: u32,
            in_buf: u32,
            default_timeout: u32,
            security: *mut c_void,
        ) -> HANDLE;
        fn ConnectNamedPipe(pipe: HANDLE, overlapped: *mut c_void) -> i32;
        fn ReadFile(pipe: HANDLE, buf: *mut c_void, len: u32, read: *mut u32, ov: *mut c_void) -> i32;
        fn WriteFile(pipe: HANDLE, buf: *const c_void, len: u32, written: *mut u32, ov: *mut c_void) -> i32;
        fn FlushFileBuffers(pipe: HANDLE) -> i32;
        fn DisconnectNamedPipe(pipe: HANDLE) -> i32;
        fn CloseHandle(h: HANDLE) -> i32;
        fn GetLastError() -> u32;
    }

    pub struct PipeStream(HANDLE);
    unsafe impl Send for PipeStream {}

    impl Drop for PipeStream {
        fn drop(&mut self) {
            unsafe {
                let _ = FlushFileBuffers(self.0);
                let _ = DisconnectNamedPipe(self.0);
                let _ = CloseHandle(self.0);
            }
        }
    }

    impl io::Read for PipeStream {
        fn read(&mut self, buf: &mut [u8]) -> io::Result<usize> {
            let mut got = 0u32;
            let len = buf.len().min(u32::MAX as usize) as u32;
            let ok = unsafe { ReadFile(self.0, buf.as_mut_ptr().cast(), len, &mut got, ptr::null_mut()) };
            if ok == 0 {
                let err = unsafe { GetLastError() };
                if err == ERROR_BROKEN_PIPE {
                    return Ok(0);
                }
                return Err(io::Error::from_raw_os_error(err as i32));
            }
            Ok(got as usize)
        }
    }

    impl io::Write for PipeStream {
        fn write(&mut self, buf: &[u8]) -> io::Result<usize> {
            let mut put = 0u32;
            let len = buf.len().min(u32::MAX as usize) as u32;
            let ok = unsafe { WriteFile(self.0, buf.as_ptr().cast(), len, &mut put, ptr::null_mut()) };
            if ok == 0 {
                return Err(io::Error::from_raw_os_error(unsafe { GetLastError() as i32 }));
            }
            Ok(put as usize)
        }

        fn flush(&mut self) -> io::Result<()> {
            let ok = unsafe { FlushFileBuffers(self.0) };
            if ok == 0 {
                return Err(io::Error::from_raw_os_error(unsafe { GetLastError() as i32 }));
            }
            Ok(())
        }
    }

    pub fn serve(state: std::sync::Arc<super::HostState>, pipe_name: &str) {
        let wide: Vec<u16> = std::ffi::OsStr::new(pipe_name)
            .encode_wide()
            .chain(std::iter::once(0))
            .collect();
        println!("listening pipe:{pipe_name}");
        let _ = io::Write::flush(&mut io::stdout());
        while !state.shutdown.load(std::sync::atomic::Ordering::Acquire) {
            let h = unsafe {
                CreateNamedPipeW(
                    wide.as_ptr(),
                    PIPE_ACCESS_DUPLEX,
                    PIPE_TYPE_BYTE | PIPE_WAIT,
                    PIPE_UNLIMITED_INSTANCES,
                    65536,
                    65536,
                    0,
                    ptr::null_mut(),
                )
            };
            if h == INVALID_HANDLE_VALUE {
                break;
            }
            let ok = unsafe { ConnectNamedPipe(h, ptr::null_mut()) };
            if ok != 0 || unsafe { GetLastError() } == ERROR_PIPE_CONNECTED {
                super::try_spawn_client(&state, PipeStream(h));
            } else {
                unsafe { let _ = CloseHandle(h); }
            }
        }
    }
}

fn main() {
    let args: Vec<String> = std::env::args().collect();
    if args.len() != 3 {
        eprintln!("usage: cfjit-host --socket <path> | --tcp <addr:port> | --pipe <\\\\.\\pipe\\name>");
        std::process::exit(2);
    }
    let state = Arc::new(HostState::new().expect("failed to create owner JIT context"));

    match args[1].as_str() {
        #[cfg(unix)]
        "--socket" => serve_unix(state, &args[2]),
        #[cfg(windows)]
        "--pipe" => win_pipe::serve(state, &args[2]),
        "--tcp" => serve_tcp(state, &args[2]),
        other => {
            eprintln!("unsupported flag: {other}");
            std::process::exit(2);
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::io::Cursor;

    #[test]
    fn word_scan_matches_each_byte_at_every_alignment() {
        for len in 0..=25 {
            let mut input = vec![b'a'; len];
            assert_eq!(plain_prefix(&input), len);
            for i in 0..len {
                for b in 0..=255 {
                    input[i] = b;
                    let expected = input.iter().position(|&c| c < 32 || c == b'"' || c == b'\\');
                    assert_eq!(plain_prefix(&input), expected.unwrap_or(len));
                }
                input[i] = b'a';
            }
        }
        let value = "☕é".repeat(19);
        let frame = format!("\"{value}\\n{value}\"");
        assert_eq!(JsonParser::new(&frame).parse_full().unwrap().as_str().unwrap(),
                   format!("{value}\n{value}"));
    }

    #[test]
    fn json_parser_handles_decoys_escapes_and_utf8() {
        let j = r#"{"msg":"\"op\":\"fake\"","op":"call_i64","name":"eight","args":[1,-2,3,42],"u":"\u6d4b\u8bd5"}"#;
        let val = JsonParser::new(j).parse_full().unwrap();
        let obj = val.as_obj().unwrap();
        assert_eq!(obj.get("op").and_then(Json::as_str), Some("call_i64"));
        assert_eq!(obj.get("name").and_then(Json::as_str), Some("eight"));
        assert_eq!(obj.get("u").and_then(Json::as_str), Some("测试"));
        assert_eq!(parse_i64_vec(obj, "args", Some(8)).unwrap(), vec![1, -2, 3, 42]);
    }

    #[test]
    fn json_parser_rejects_malformed_and_bad_args() {
        assert!(JsonParser::new(r#"{"op":"ping"} trailing"#).parse_full().is_err());
        assert!(JsonParser::new(r#"{"op":"ping""#).parse_full().is_err());
        let val = JsonParser::new(r#"{"args":[1,"two"]}"#).parse_full().unwrap();
        assert!(parse_i64_vec(val.as_obj().unwrap(), "args", Some(8)).is_err());
    }

    #[test]
    fn base64_decode_valid_and_invalid() {
        assert_eq!(base64_decode("Y2ZsaWI=").unwrap(), b"cflib");
        assert_eq!(base64_decode("YQ==\n").unwrap(), b"a");
        assert_eq!(base64_decode("YWJj").unwrap(), b"abc");
        assert!(base64_decode("abc").is_err());
        assert!(base64_decode("ab*d").is_err());
        assert!(base64_decode("YQ=a").is_err());
    }

    #[test]
    fn json_borrows_module_text_and_decodes_only_escapes() {
        let data = "QUJD".repeat(65536);
        let frame = format!(r#"{{"data":"{data}","name":"研究🍵\tα\u03b2!"}}"#);
        let parsed = JsonParser::new(&frame).parse_full().unwrap();
        let obj = parsed.as_obj().unwrap();
        assert!(matches!(&obj["data"], Json::Str(Cow::Borrowed(text)) if *text == data));
        assert_eq!(obj["name"].as_str(), Some("研究🍵\tαβ!"));
        assert!(JsonParser::new("\"é\n\"").parse_full().is_err());
        assert!(JsonParser::new("\"☕").parse_full().is_err());
    }

    #[test]
    fn frame_retries_interruptions_and_short_writes() {
        #[derive(Default)]
        struct Short(Vec<u8>, bool);
        impl Write for Short {
            fn write(&mut self, bytes: &[u8]) -> io::Result<usize> {
                self.1 = !self.1;
                if self.1 {
                    return Err(io::ErrorKind::Interrupted.into());
                }
                self.0.write(&bytes[..bytes.len().min(2)])
            }
            fn flush(&mut self) -> io::Result<()> { Ok(()) }
        }
        let mut sink = Short::default();
        write_frame(&mut sink, "hello").unwrap();
        write_frame(&mut sink, "").unwrap();
        let mut cur = Cursor::new(sink.0);
        assert_eq!(read_frame(&mut cur).unwrap().unwrap(), b"hello");
        assert_eq!(read_frame(&mut cur).unwrap().unwrap(), b"");
    }

    #[test]
    fn frame_round_trip() {
        let mut buf = Vec::new();
        write_frame(&mut buf, r#"{"ok":true}"#).unwrap();
        let mut cur = Cursor::new(buf);
        assert_eq!(read_frame(&mut cur).unwrap().unwrap(), br#"{"ok":true}"#.to_vec());
        assert!(read_frame(&mut cur).unwrap().is_none());
    }

    #[test]
    fn json_escape_handles_specials() {
        assert_eq!(json_escape("a\"b\\c\nd"), "a\\\"b\\\\c\\nd");
    }
}
