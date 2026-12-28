//! Readable launcher log pane: every status message, preparation helper output
//! and task failure, plus copy/export for support reports. Read-only; the log
//! never feeds back into settings or launch decisions.
use super::*;
use std::collections::VecDeque;
use std::sync::Mutex;

pub(super) const LABEL:i32=133;pub(super) const VIEW:i32=134;pub(super) const COPY:i32=135;pub(super) const EXPORT:i32=136;pub(super) const FOLDER:i32=137;
pub(super) const TIMER:usize=46;
const MAX_LINES:usize=5000;const SHOWN_LINES:usize=1500;const MAX_LINE:usize=2000;
const FILE_TAIL:u64=2<<20;const COPY_TAIL:u64=256<<10;

struct Log{lines:VecDeque<String>,generation:u64,shown:u64,errors:usize}
static LOG:Mutex<Log>=Mutex::new(Log{lines:VecDeque::new(),generation:0,shown:0,errors:0});

#[repr(C)]#[derive(Default)]struct SystemTime{year:u16,month:u16,weekday:u16,day:u16,hour:u16,minute:u16,second:u16,millis:u16}
#[link(name="kernel32")]unsafe extern "system"{
    fn GetLocalTime(time:*mut SystemTime);
    fn GlobalAlloc(flags:u32,bytes:usize)->*mut std::ffi::c_void;fn GlobalLock(memory:*mut std::ffi::c_void)->*mut std::ffi::c_void;
    fn GlobalUnlock(memory:*mut std::ffi::c_void)->i32;fn GlobalFree(memory:*mut std::ffi::c_void)->*mut std::ffi::c_void;
}
#[link(name="user32")]unsafe extern "system"{
    fn OpenClipboard(owner:HWND)->i32;fn EmptyClipboard()->i32;fn CloseClipboard()->i32;
    fn SetClipboardData(format:u32,memory:*mut std::ffi::c_void)->*mut std::ffi::c_void;
}
fn now()->SystemTime{let mut t=SystemTime::default();unsafe{GetLocalTime(&mut t);}t}
fn clock()->String{let t=now();format!("{:02}:{:02}:{:02}",t.hour,t.minute,t.second)}
fn stamp()->String{let t=now();format!("{:04}{:02}{:02}-{:02}{:02}{:02}",t.year,t.month,t.day,t.hour,t.minute,t.second)}

fn is_error(line:&str)->bool{
    let lower=line.to_ascii_lowercase();
    if ["0 errors","errors=0","errors: 0","failed=0","failures=0","0 failed"].iter().any(|w|lower.contains(w)){return false;}
    ["error","failed","failure","panic","traceback","exception","not found","missing","denied","refused","cannot","could not"].iter().any(|w|lower.contains(w))
}
/// Record one line. Safe from any thread; the UI picks changes up on a timer.
pub(super) fn push(line:&str){
    let clean:String=line.chars().filter(|c|!c.is_control()||*c=='\t').take(MAX_LINE).collect();
    let clean=clean.trim_end();
    let (clean,forced)=match clean.strip_prefix("ERROR  "){Some(rest)=>(rest,true),None=>(clean,false)};
    if clean.is_empty(){return;}
    let error=forced||is_error(clean);
    let Ok(mut log)=LOG.lock()else{return;};
    if log.lines.back().is_some_and(|last|last.get(9..).is_some_and(|tail|tail.trim_start_matches("ERROR  ")==clean)){return;}
    log.lines.push_back(format!("{} {}{}",clock(),if error{"ERROR  "}else{""},clean));
    if error{log.errors+=1;}
    while log.lines.len()>MAX_LINES{log.lines.pop_front();}
    log.generation+=1;
}
pub(super) fn push_error(line:&str){push(&format!("ERROR  {line}"));}
fn lines(limit:usize)->String{
    let Ok(log)=LOG.lock()else{return String::new();};
    let skip=log.lines.len().saturating_sub(limit);
    log.lines.iter().skip(skip).map(String::as_str).collect::<Vec<_>>().join("\r\n")
}

fn exists(path:&Path)->&'static str{if path.exists(){"ok"}else{"MISSING"}}
fn shown(path:&Path)->String{let raw=path.display().to_string();raw.strip_prefix(r"\\?\").map(str::to_owned).unwrap_or(raw)}
fn os_version()->String{
    Command::new("cmd").args(["/d","/c","ver"]).creation_flags(0x0800_0000).stdin(Stdio::null()).output().ok()
        .map(|o|String::from_utf8_lossy(&o.stdout).trim().to_owned()).filter(|s|!s.is_empty()).unwrap_or_else(||"Windows (version unavailable)".into())
}
/// Environment summary that makes a pasted report actionable on its own.
fn product_version()->String{
    portable_root().and_then(|root|std::fs::read(root.join("portable-manifest.json")).ok())
        .and_then(|raw|serde_json::from_slice::<serde_json::Value>(raw.strip_prefix(b"\xEF\xBB\xBF").unwrap_or(&raw)).ok())
        .and_then(|m|m.get("product_version").and_then(|v|v.as_str()).map(|v|format!("{v} (launcher {})",env!("CARGO_PKG_VERSION"))))
        .unwrap_or_else(||format!("launcher {}",env!("CARGO_PKG_VERSION")))
}
pub(super) fn diagnostics(hwnd:HWND)->String{
    let mut out=vec![format!("ProjectMandy {} — log report {}",product_version(),stamp()),os_version()];
    if let Some(s)=unsafe{state(hwnd)}{out.push(s.hardware.summary().replace('\n',"  ·  "));}
    if let Ok(exe)=std::env::current_exe(){out.push(format!("Executable: {}",shown(&exe)));}
    match portable_root(){
        Some(root)=>{
            out.push(format!("Portable data: {}",shown(&root)));
            for rel in["portable-manifest.json","app/bin/ProjectMandy.exe","app/bin/vcruntime140.dll","python-runtime/python.exe","tools/portable_launch.py","tools/pm_larp_backend.py","payload/catalog-reader.exe","payload/addon"]{
                out.push(format!("  {:<8} Data/{rel}",exists(&root.join(rel))));
            }
        }
        None=>out.push("Portable data: not detected (developer launcher)".into()),
    }
    if let Some(dir)=std::env::var_os("PROJECTMANDY_PRIVATE_DIR"){let dir=PathBuf::from(dir);let writable=std::fs::create_dir_all(&dir).and_then(|_|std::fs::write(dir.join(".write-test"),b"ok")).is_ok();let _=std::fs::remove_file(dir.join(".write-test"));out.push(format!("User data: {} ({})",shown(&dir),if writable{"writable"}else{"NOT WRITABLE"}));}
    let game=text(hwnd,GAME);
    if !game.trim().is_empty(){let folder=Path::new(game.trim());let folder=if folder.is_file(){folder.parent().unwrap_or(folder)}else{folder};out.push(format!("Game folder: {} (game_scarlett_master.exe {})",shown(folder),exists(&folder.join("game_scarlett_master.exe"))));}
    else{out.push("Game folder: not selected".into());}
    if let Ok(home)=home(){out.push(format!("Launcher logs: {}",shown(&home)));}
    if let Ok(log)=LOG.lock(){out.push(format!("Errors recorded this session: {}",log.errors));}
    out.join("\r\n")
}
fn tail(path:&Path,limit:u64)->Option<String>{
    let mut file=std::fs::File::open(path).ok()?;let len=file.metadata().ok()?.len();
    if len>limit{use std::io::Seek;file.seek(std::io::SeekFrom::Start(len-limit)).ok()?;}
    let mut bytes=Vec::new();file.take(limit).read_to_end(&mut bytes).ok()?;
    let text=String::from_utf8_lossy(&bytes).replace("\r\n","\n").replace('\n',"\r\n");
    Some(if len>limit{format!("[… first {} KiB omitted …]\r\n{text}",(len-limit)>>10)}else{text})
}
/// Newest launch session folder and its log files, for exported reports.
fn session_logs()->Vec<PathBuf>{
    let Ok(home)=home()else{return Vec::new();};
    let newest=std::fs::read_dir(&home).ok().into_iter().flatten().flatten()
        .filter(|e|e.file_name().to_string_lossy().starts_with("larp-session-")&&e.path().is_dir())
        .max_by_key(|e|e.metadata().and_then(|m|m.modified()).ok());
    let Some(session)=newest else{return Vec::new();};
    let mut files=Vec::new();let mut pending=vec![session.path()];
    while let Some(dir)=pending.pop(){for entry in std::fs::read_dir(dir).into_iter().flatten().flatten(){let path=entry.path();
        if path.is_dir(){if files.len()<64{pending.push(path);}}
        else if path.extension().is_some_and(|x|x.eq_ignore_ascii_case("log")||x.eq_ignore_ascii_case("txt")){files.push(path);}}}
    files.sort();files.truncate(8);files
}
fn report(hwnd:HWND,file_limit:u64,full:bool)->String{
    let mut out=format!("{}\r\n\r\n=== Launcher log ===\r\n{}\r\n",diagnostics(hwnd),lines(MAX_LINES));
    if let Ok(home)=home(){let output=home.join("launcher-output.log");if let Some(text)=tail(&output,file_limit).filter(|t|!t.trim().is_empty()){out.push_str(&format!("\r\n=== {} ===\r\n{text}\r\n",shown(&output)));}}
    if full{for path in session_logs(){if let Some(text)=tail(&path,file_limit/2).filter(|t|!t.trim().is_empty()){out.push_str(&format!("\r\n=== {} ===\r\n{text}\r\n",shown(&path)));}}}
    out
}
fn copy_text(hwnd:HWND,text:&str)->Result<()>{unsafe{
    let utf16:Vec<u16>=text.encode_utf16().chain([0]).collect();let bytes=utf16.len()*2;
    let memory=GlobalAlloc(0x0002,bytes);anyhow::ensure!(!memory.is_null(),"Clipboard memory unavailable");
    let target=GlobalLock(memory);if target.is_null(){GlobalFree(memory);anyhow::bail!("Clipboard memory unavailable");}
    std::ptr::copy_nonoverlapping(utf16.as_ptr(),target.cast::<u16>(),utf16.len());GlobalUnlock(memory);
    if OpenClipboard(hwnd)==0{GlobalFree(memory);anyhow::bail!("The clipboard is in use by another application");}
    EmptyClipboard();
    // CF_UNICODETEXT; on success the clipboard owns the memory.
    let placed=!SetClipboardData(13,memory).is_null();CloseClipboard();
    if !placed{GlobalFree(memory);anyhow::bail!("Windows refused the clipboard text");}
    Ok(())
}}
fn export(hwnd:HWND)->Result<Option<PathBuf>>{unsafe{
    let name=format!("ProjectMandy-logs-{}.txt",stamp());
    let mut buffer=vec![0u16;32768];for(i,c)in name.encode_utf16().enumerate(){buffer[i]=c;}
    let filter:Vec<u16>="Text file (*.txt)\0*.txt\0All files\0*.*\0\0".encode_utf16().collect();
    let title=wide("Export ProjectMandy logs");let extension=wide("txt");
    let mut file=OPENFILENAMEW{lStructSize:size_of::<OPENFILENAMEW>()as u32,hwndOwner:hwnd,lpstrFilter:filter.as_ptr(),lpstrFile:buffer.as_mut_ptr(),nMaxFile:buffer.len()as u32,lpstrTitle:title.as_ptr(),lpstrDefExt:extension.as_ptr(),Flags:OFN_OVERWRITEPROMPT|OFN_NOCHANGEDIR|OFN_HIDEREADONLY|OFN_PATHMUSTEXIST,..Default::default()};
    if GetSaveFileNameW(&mut file)==0{return Ok(None);}
    let len=buffer.iter().position(|c|*c==0).unwrap_or(buffer.len());let path=PathBuf::from(String::from_utf16_lossy(&buffer[..len]));
    std::fs::write(&path,report(hwnd,FILE_TAIL,true).as_bytes()).with_context(||format!("Writing {}",path.display()))?;
    Ok(Some(path))
}}

pub(super) fn controls(hwnd:HWND){unsafe{
    add(hwnd,"STATIC","Logs",LABEL,0,0,100,23,0);
    let view=add(hwnd,"EDIT","",VIEW,0,0,300,200,ES_MULTILINE as u32|ES_READONLY as u32|ES_AUTOVSCROLL as u32|WS_VSCROLL|WS_TABSTOP);
    SendMessageW(view,EM_SETLIMITTEXT,8<<20,0);
    for(id,label)in[(COPY,"Copy logs"),(EXPORT,"Export logs…"),(FOLDER,"Open log folder")]{add(hwnd,"BUTTON",label,id,0,0,100,30,WS_TABSTOP);}
    SetTimer(hwnd,TIMER,300,None);
}}
/// Refresh the visible tail when new lines arrived; keep the reader's scroll
/// position unless they were already following the newest line.
pub(super) fn refresh(hwnd:HWND){unsafe{
    let generation=match LOG.lock(){Ok(mut log)=>{if log.generation==log.shown{return;}log.shown=log.generation;log.generation}Err(_)=>return};
    let _=generation;let view=GetDlgItem(hwnd,VIEW);
    let mut info=SCROLLINFO{cbSize:size_of::<SCROLLINFO>()as u32,fMask:SIF_ALL,..Default::default()};
    let following=GetScrollInfo(view,SB_VERT as i32,&mut info)==0||info.nPage==0||info.nPos+info.nPage as i32>=info.nMax;
    let first=SendMessageW(view,EM_GETFIRSTVISIBLELINE,0,0);
    SendMessageW(view,WM_SETREDRAW,0,0);SetWindowTextW(view,wide(&lines(SHOWN_LINES)).as_ptr());
    SendMessageW(view,WM_SETREDRAW,1,0);
    // Scrolled after redraw resumes: the edit ignores caret scrolling while redraw is off.
    const WM_VSCROLL_MSG:u32=0x0115;const SB_BOTTOM_CODE:usize=7;
    if following{let end=GetWindowTextLengthW(view)as usize;SendMessageW(view,EM_SETSEL,end,end as isize);SendMessageW(view,WM_VSCROLL_MSG,SB_BOTTOM_CODE,0);}
    else{SendMessageW(view,EM_LINESCROLL,0,first);}
    InvalidateRect(view,std::ptr::null(),1);
}}
pub(super) fn command(hwnd:HWND,id:i32)->bool{
    match id{
        COPY=>{match copy_text(hwnd,&report(hwnd,COPY_TAIL,false)){Ok(())=>status(hwnd,"Logs copied to the clipboard. Paste them into an email or issue report."),Err(e)=>status(hwnd,&format!("Logs not copied: {e:#}"))}true}
        EXPORT=>{match export(hwnd){Ok(Some(path))=>status(hwnd,&format!("Logs exported to {}",path.display())),Ok(None)=>{},Err(e)=>status(hwnd,&format!("Logs not exported: {e:#}"))}true}
        FOLDER=>{match home(){Ok(dir)=>{let _=std::fs::create_dir_all(&dir);if let Err(e)=Command::new("explorer.exe").arg(&dir).spawn(){status(hwnd,&format!("Could not open the log folder: {e}"));}}Err(e)=>status(hwnd,&format!("Log folder unavailable: {e:#}"))}true}
        _=>false,
    }
}
/// Newest part of the report for the authenticated control API, whose replies
/// are bounded to 64 KiB.
pub(super) fn text_report(hwnd:HWND)->String{
    let full=format!("{}\r\n\r\n=== Launcher log ===\r\n{}",diagnostics(hwnd),lines(400));
    let chars:Vec<char>=full.chars().collect();
    if chars.len()<=24_000{full}else{chars[chars.len()-24_000..].iter().collect()}
}

#[cfg(test)]mod tests{
    use super::*;
    #[test]fn errors_are_marked_and_duplicates_collapsed(){
        push("Original synthetic preparation step");push("Original synthetic preparation step");
        push("Portable preparation failed (exit code: 1)");
        let all=lines(MAX_LINES);
        assert_eq!(all.matches("Original synthetic preparation step").count(),1);
        assert!(all.lines().any(|l|l.contains("ERROR  Portable preparation failed")));
    }
    #[test]fn control_characters_and_long_lines_are_bounded(){
        push(&format!("\u{1b}[31mcolour{}",  "x".repeat(MAX_LINE*2)));
        let last=lines(1);assert!(!last.contains('\u{1b}'));assert!(last.chars().count()<=MAX_LINE+20);
    }
}
