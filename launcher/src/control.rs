//! Authenticated local launcher API. It never injects keyboard or mouse input.
#![cfg(windows)]
use serde_json::{Value, json};
use std::{collections::{HashMap, VecDeque}, ffi::c_void, fs, io::{Read, Write}, net::{TcpListener, TcpStream}, path::{Path, PathBuf}, sync::mpsc::{self, Receiver, SyncSender}, time::Duration};

pub struct Envelope { pub request: Value, pub reply: SyncSender<Value> }
const MESSAGE: u32 = 0x8000 + 40;
const LIMIT: usize = 65536;
const ACTIONS: &[&str] = &["status", "settings.get", "settings.set", "gtamcp.set", "preload.start", "launch.start", "cancel", "logs", "close", "ui.inspect", "ui.page", "ui.capture", "preset.apply", "saves.discover", "saves.import"];
fn read_only(action: &str) -> bool { matches!(action, "status" | "settings.get" | "logs" | "ui.inspect") }
#[repr(C)] struct FileTime { lo: u32, hi: u32 }
#[link(name="kernel32")]
unsafe extern "system" {
    fn GetCurrentProcess() -> *mut c_void;
    fn GetCurrentProcessId() -> u32;
    fn GetProcessTimes(p: *mut c_void, a: *mut FileTime, b: *mut FileTime, c: *mut FileTime, d: *mut FileTime) -> i32;
    fn CloseHandle(p: *mut c_void) -> i32;
    fn LocalFree(p: *mut c_void) -> *mut c_void;
}
#[link(name="advapi32")]
unsafe extern "system" {
    #[link_name="SystemFunction036"] fn random(p: *mut c_void, n: u32) -> u8;
    fn OpenProcessToken(p: *mut c_void, access: u32, out: *mut *mut c_void) -> i32;
    fn GetTokenInformation(p: *mut c_void, class: u32, out: *mut c_void, len: u32, needed: *mut u32) -> i32;
    fn ConvertSidToStringSidW(sid: *mut c_void, out: *mut *mut u16) -> i32;
    fn ConvertStringSecurityDescriptorToSecurityDescriptorW(s: *const u16, revision: u32, out: *mut *mut c_void, len: *mut u32) -> i32;
    fn GetSecurityDescriptorDacl(s: *mut c_void, present: *mut i32, acl: *mut *mut c_void, defaulted: *mut i32) -> i32;
    fn SetNamedSecurityInfoW(name: *const u16, kind: u32, info: u32, owner: *mut c_void, group: *mut c_void, dacl: *mut c_void, sacl: *mut c_void) -> u32;
}
#[link(name="user32")]
unsafe extern "system" {
    fn PostMessageW(hwnd: usize, message: u32, wparam: usize, lparam: isize) -> i32;
    fn IsWindow(hwnd: usize) -> i32;
}
fn wide(s: &str) -> Vec<u16> { s.encode_utf16().chain(Some(0)).collect() }
fn fail() -> String { std::io::Error::last_os_error().to_string() }
fn protect(path: &Path) -> Result<(), String> {
    // SAFETY: Every Win32 output points to owned storage of the documented
    // size. Token/SID/security allocations remain live until their final use.
    unsafe {
        let mut token = std::ptr::null_mut();
        if OpenProcessToken(GetCurrentProcess(), 8, &mut token) == 0 { return Err(fail()); }
        let mut needed = 0;
        GetTokenInformation(token, 1, std::ptr::null_mut(), 0, &mut needed);
        if needed < std::mem::size_of::<usize>() as u32 { CloseHandle(token); return Err("Cannot read current token owner".into()); }
        let mut storage = vec![0usize; (needed as usize).div_ceil(std::mem::size_of::<usize>())];
        if GetTokenInformation(token, 1, storage.as_mut_ptr().cast(), needed, &mut needed) == 0 { CloseHandle(token); return Err(fail()); }
        let sid = *(storage.as_ptr() as *const *mut c_void);
        let mut text = std::ptr::null_mut();
        if ConvertSidToStringSidW(sid, &mut text) == 0 { CloseHandle(token); return Err(fail()); }
        let mut len = 0; while *text.add(len) != 0 { len += 1; }
        let sid = String::from_utf16_lossy(std::slice::from_raw_parts(text, len));
        LocalFree(text.cast()); CloseHandle(token);
        let sddl = wide(&format!("D:P(A;OICI;FA;;;{sid})"));
        let mut descriptor = std::ptr::null_mut();
        if ConvertStringSecurityDescriptorToSecurityDescriptorW(sddl.as_ptr(), 1, &mut descriptor, std::ptr::null_mut()) == 0 { return Err(fail()); }
        let (mut present, mut defaulted, mut acl) = (0, 0, std::ptr::null_mut());
        let ok = GetSecurityDescriptorDacl(descriptor, &mut present, &mut acl, &mut defaulted);
        let name = wide(&path.to_string_lossy());
        let result = if ok != 0 && present != 0 && !acl.is_null() {
            SetNamedSecurityInfoW(name.as_ptr(), 1, 4 | 0x80000000, std::ptr::null_mut(), std::ptr::null_mut(), acl, std::ptr::null_mut())
        } else { 87 };
        LocalFree(descriptor);
        if result != 0 { return Err(format!("Private launcher ACL failed:{result}")); }
    }
    Ok(())
}
struct Entry { request: Value, rx: Receiver<Value>, result: Option<Value> }
fn refresh(entry: &mut Entry) { if entry.result.is_none() { if let Ok(value) = entry.rx.try_recv() { entry.result = Some(value); } } }
fn response(id: &str, entry: &mut Entry) -> Value {
    refresh(entry);
    match &entry.result {
        Some(result) => json!({"version":1,"id":id,"state":"completed","result":result}),
        None => json!({"version":1,"id":id,"state":"pending"}),
    }
}
fn valid_id(s: &str) -> bool { !s.is_empty() && s.len() <= 64 && s.bytes().all(|b| b.is_ascii_alphanumeric() || b == b'-' || b == b'_') }
fn same_token(a: &str, b: &str) -> bool { a.len() == b.len() && a.bytes().zip(b.bytes()).fold(0u8, |n,(a,b)| n | (a ^ b)) == 0 }
fn read_request(stream: &mut TcpStream) -> Result<Value, String> {
    stream.set_read_timeout(Some(Duration::from_secs(2))).map_err(|e|e.to_string())?;
    let mut bytes = Vec::new();
    for _ in 0..LIMIT {
        let mut b = [0]; stream.read_exact(&mut b).map_err(|e|e.to_string())?;
        if b[0] == b'\n' { return serde_json::from_slice(&bytes).map_err(|e|e.to_string()); }
        bytes.push(b[0]);
    }
    Err("Request exceeds64KiB".into())
}
fn handle(stream: &mut TcpStream, hwnd: usize, token: &str, entries: &mut HashMap<String,Entry>, order: &mut VecDeque<String>) -> Value {
    let Ok(mut request) = read_request(stream) else { return json!({"version":1,"state":"rejected","error":"invalid_frame"}); };
    if request["version"] != 1 || !same_token(request["token"].as_str().unwrap_or(""), token) {
        return json!({"version":1,"state":"rejected","error":"unauthorized"});
    }
    let id = request["id"].as_str().unwrap_or("").to_owned();
    if !valid_id(&id) { return json!({"version":1,"state":"rejected","error":"invalid_id"}); }
    let action = request["action"].as_str().unwrap_or("").to_owned();
    if !ACTIONS.contains(&action.as_str()) { return json!({"version":1,"id":id,"state":"rejected","error":"unsupported_action"}); }
    if let Some(object) = request.as_object_mut() { object.remove("token"); }
    if action == "status" && request.get("lookup").is_some() {
        let target = request["lookup"].as_str().unwrap_or("");
        return match entries.get_mut(target) {
            Some(entry) => json!({"version":1,"id":id,"state":"completed","result":response(target,entry)}),
            None => json!({"version":1,"id":id,"state":"completed","result":{"id":target,"state":"unknown"}}),
        };
    }
    if let Some(entry) = entries.get_mut(&id) {
        return if entry.request == request { response(&id, entry) }
        else { json!({"version":1,"id":id,"state":"rejected","error":"id_conflict"}) };
    }
    // Never forget a mutation id and accidentally execute it twice. Observing
    // progress has no side effects and must not exhaust the mutation history.
    // Lookups above remain available even when mutation history is full.
    let observation = read_only(&action);
    if !observation && entries.len() >= 128 { return json!({"version":1,"id":id,"state":"rejected","error":"session_request_limit"}); }
    let (tx, rx) = mpsc::sync_channel(1);
    let envelope = Box::new(Envelope { request: request.clone(), reply: tx });
    let raw = Box::into_raw(envelope);
    // SAFETY: LPARAM transfers exactly one Box to the owned GUI. On failure no
    // transfer occurred, so this thread reclaims it; UI must Box::from_raw once.
    if unsafe { PostMessageW(hwnd, MESSAGE, 0, raw as isize) } == 0 {
        // SAFETY: Posting failed, so the GUI never received ownership.
        unsafe { drop(Box::from_raw(raw)); }
        return json!({"version":1,"id":id,"state":"rejected","error":"ui_unavailable"});
    }
    let result = rx.recv_timeout(Duration::from_secs(3)).ok();
    if observation {
        return response(&id, &mut Entry { request, rx, result });
    }
    entries.insert(id.clone(), Entry { request, rx, result }); order.push_back(id.clone());
    response(&id, entries.get_mut(&id).unwrap())
}
/// Process-lifetime server. Receipts contain authentication secrets: never log them.
pub fn start(hwnd: usize) -> Result<(), String> {
    let base = std::env::var_os("PROJECTMANDY_PRIVATE_DIR").map(PathBuf::from)
        .or_else(|| std::env::var_os("LOCALAPPDATA").map(|p|PathBuf::from(p).join("ProjectMandy")))
        .ok_or("Set PROJECTMANDY_PRIVATE_DIR or LOCALAPPDATA")?;
    let dir = base.join("launcher-control"); fs::create_dir_all(&dir).map_err(|e|e.to_string())?; protect(&dir)?;
    let listener = TcpListener::bind(("127.0.0.1",0)).map_err(|e|e.to_string())?;
    listener.set_nonblocking(true).map_err(|e|e.to_string())?;
    let mut nonce = [0u8;32];
    let (mut a, mut b, mut c, mut d) = (FileTime{lo:0,hi:0},FileTime{lo:0,hi:0},FileTime{lo:0,hi:0},FileTime{lo:0,hi:0});
    // SAFETY: RNG and process-time outputs point to correctly sized owned buffers.
    let pid = unsafe {
        if random(nonce.as_mut_ptr().cast(),32) == 0 || GetProcessTimes(GetCurrentProcess(),&mut a,&mut b,&mut c,&mut d) == 0 { return Err(fail()); }
        GetCurrentProcessId()
    };
    let token: String = nonce.iter().map(|b|format!("{b:02x}")).collect();
    let created = (u64::from(a.hi)<<32)|u64::from(a.lo);
    let receipt = dir.join(format!("session-{pid}-{created}.json"));
    let data = json!({"version":1,"transport":"tcp-loopback","address":listener.local_addr().map_err(|e|e.to_string())?.to_string(),"pid":pid,"created":created,"token":token});
    fs::write(&receipt,serde_json::to_vec_pretty(&data).map_err(|e|e.to_string())?).map_err(|e|e.to_string())?; protect(&receipt)?;
    std::thread::spawn(move || {
        let (mut entries,mut order) = (HashMap::new(),VecDeque::new());
        // SAFETY: IsWindow reads only the supplied opaque window identifier.
        while unsafe { IsWindow(hwnd) } != 0 {
            match listener.accept() {
                Ok((mut stream, peer)) if peer.ip().is_loopback() => {
                    let value = handle(&mut stream,hwnd,&token,&mut entries,&mut order);
                    let mut bytes = serde_json::to_vec(&value).unwrap_or_default();
                    if bytes.len() >= LIMIT { bytes = br#"{"version":1,"state":"rejected","error":"response_too_large"}"#.to_vec(); }
                    bytes.push(b'\n'); let _ = stream.set_write_timeout(Some(Duration::from_secs(2))); let _ = stream.write_all(&bytes);
                },
                _ => std::thread::sleep(Duration::from_millis(50)),
            }
        }
        let _ = fs::remove_file(receipt);
    });
    Ok(())
}

#[cfg(test)] mod tests {
    use super::*;
    #[test] fn tokens_and_request_ids_are_bounded() {
        assert!(valid_id("req_123-a")); assert!(!valid_id("")); assert!(!valid_id("a\n")); assert!(!valid_id(&"a".repeat(65)));
        assert!(same_token("abc","abc")); assert!(!same_token("abc","abd")); assert!(!same_token("abc","ab"));
    }
}
