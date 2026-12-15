//! Save-source chooser: LARP, VODKA, Darner, VIctory/FoxHound and earlier
//! ProjectMandy profiles on this PC. Discovery is read-only; import copies a whole
//! profile (saves and storage) after backing up ours. Save Garage stays separate.
use super::*;
use super::save_import::json_reply;
use std::sync::atomic::{AtomicBool, AtomicIsize, Ordering::Relaxed};
const REPLY:u32=WM_APP+72;
static WINDOW:AtomicIsize=AtomicIsize::new(0);
static IMPORTING:AtomicBool=AtomicBool::new(false);
pub(super) fn route(message:&MSG)->bool{let hwnd=WINDOW.load(Relaxed)as HWND;!hwnd.is_null()&&unsafe{IsDialogMessageW(hwnd,message)!=0}}
pub(super) fn importing()->bool{IMPORTING.load(Relaxed)}
const LIST:i32=301;const DETAIL:i32=302;const BROWSE:i32=303;const REFRESH:i32=304;const IMPORT:i32=305;const CLOSE:i32=306;const GARAGE:i32=307;
const BUTTONS:[i32;6]=[LIST,BROWSE,REFRESH,IMPORT,CLOSE,GARAGE];
struct SourceState {parent:usize,settings:Settings,sources:Vec<serde_json::Value>,current:serde_json::Value,busy:bool}
enum Reply {Discovery(Result<serde_json::Value>),Imported(Result<serde_json::Value>)}
unsafe fn state(hwnd:HWND)->Option<&'static mut SourceState>{unsafe{(GetWindowLongPtrW(hwnd,GWLP_USERDATA)as *mut SourceState).as_mut()}}
fn send(hwnd:usize,reply:Reply){let data=Box::into_raw(Box::new(reply));unsafe{if PostMessageW(hwnd as HWND,REPLY,0,data as isize)==0{drop(Box::from_raw(data));}}}
fn message(hwnd:HWND,value:&str){unsafe{SetWindowTextW(GetDlgItem(hwnd,DETAIL),wide(value).as_ptr());}}
fn command(s:&Settings)->Result<Command>{
    if let Some(root)=portable_root(){
        let python=root.join("python-runtime/python.exe");let helper=root.join("tools/save_sources.py");
        anyhow::ensure!(python.is_file()&&helper.is_file(),"The save import helper is missing from this build");
        let mut cmd=Command::new(python);cmd.arg("-B").arg(helper).arg("--root").arg(&root).current_dir(&root);
        let game=portable_game(s.game.clone());if !game.trim().is_empty(){cmd.arg("--game").arg(game.trim());}return Ok(cmd);
    }
    let helper=Path::new(&s.helper).parent().context("Launch helper folder missing")?.join("save_sources.py");
    anyhow::ensure!(helper.is_file(),"The save import helper is missing from this build");
    anyhow::ensure!(!s.profile.is_empty()&&Path::new(&s.profile).is_file(),"Choose a prepared local profile before importing saves");
    let mut cmd=Command::new(if s.python.trim().is_empty(){"python"}else{&s.python});cmd.arg("-B").arg(helper).arg("--profile").arg(&s.profile);Ok(cmd)
}
fn text(value:&serde_json::Value,key:&str)->String{value[key].as_str().unwrap_or("").to_owned()}
fn day(value:&serde_json::Value)->String{value["newest"].as_str().map(|d|d.chars().take(16).collect::<String>().replace('T'," ")).unwrap_or_else(||"no saves".into())}
fn row_label(row:&serde_json::Value)->String{
    if row["kind"]=="savegarage"{return format!("Save Garage export · {} · {} · {}",text(row,"format"),day(row),text(row,"path"));}
    format!("{} · {} slot(s) · newest {} · {}{}",text(row,"label"),row["slots"].as_u64().unwrap_or(0),day(row),text(row,"path"),if row["importable"].as_bool()==Some(true){""}else{" (incomplete)"})
}
fn log_import(value:&serde_json::Value){log_panel::push(&format!("Save import: {}",text(value,"message")));for key in["source","receipt","backup"]{if let Some(v)=value[key].as_str(){log_panel::push(&format!("Save import {key}: {v}"));}}}
fn selected(hwnd:HWND)->Option<&'static serde_json::Value>{unsafe{let s=state(hwnd)?;let i=SendMessageW(GetDlgItem(hwnd,LIST),LB_GETCURSEL,0,0);if i<0{None}else{s.sources.get(i as usize)}}}
fn describe(hwnd:HWND){unsafe{
    let Some(s)=state(hwnd)else{return;};let current=&s.current;
    let ours=if current.is_object(){format!("This ProjectMandy profile: {} slot(s), newest {}\r\n{}",current["slots"].as_u64().unwrap_or(0),day(current),text(current,"path"))}else{"This ProjectMandy profile has not been created yet.".into()};
    let row=selected(hwnd);
    let detail=match row{
        Some(row)if row["kind"]=="savegarage"=>format!("{}\r\n\r\n{}\r\n\r\nUse Save Garage export... for this file.\r\n\r\n{ours}",text(row,"path"),text(row,"reason")),
        Some(row)=>format!("{}\r\n{} · {} slot(s) · {} files · {:.1} MB · newest {}\r\nFound via: {}\r\n{}\r\n\r\n{ours}\r\n\r\nImport copies saves and storage as whole folders. Your current saves move to a backup first; the source is not changed. Close the game first.",text(row,"path"),text(row,"label"),row["slots"].as_u64().unwrap_or(0),row["files"].as_u64().unwrap_or(0),row["bytes"].as_f64().unwrap_or(0.0)/1048576.0,day(row),text(row,"origin"),text(row,"reason")),
        None if s.sources.is_empty()=>format!("No other saves were found on this PC. Use Browse folder... to choose a 7952987A profile folder, or Save Garage export... for an exported save.\r\n\r\n{ours}"),
        None=>ours,
    };
    message(hwnd,&detail);EnableWindow(GetDlgItem(hwnd,IMPORT),i32::from(!s.busy&&row.is_some_and(|r|r["importable"].as_bool()==Some(true))));
}}
fn busy(hwnd:HWND,on:bool){unsafe{if let Some(s)=state(hwnd){s.busy=on;}for id in BUTTONS{EnableWindow(GetDlgItem(hwnd,id),i32::from(!on));}}}
fn discover(hwnd:HWND,folder:Option<String>){
    let Some(s)=(unsafe{state(hwnd)})else{return;};if s.busy{return;}let settings=s.settings.clone();let target=hwnd as usize;busy(hwnd,true);
    message(hwnd,"Looking for LARP, VODKA, Darner, VIctory and earlier ProjectMandy saves on this PC (up to about ten seconds)... Discovery does not change any save.");
    std::thread::spawn(move||{let result=(||{let mut cmd=command(&settings)?;cmd.arg("discover").arg("--json");if let Some(folder)=folder{cmd.arg("--folder").arg(folder);}json_reply(cmd,"save discovery helper",90)})();send(target,Reply::Discovery(result));});
}
fn browse(hwnd:HWND){unsafe{
    let mut buffer=vec![0u16;32768];let mut file=OPENFILENAMEW{lStructSize:size_of::<OPENFILENAMEW>()as u32,hwndOwner:hwnd,lpstrFile:buffer.as_mut_ptr(),nMaxFile:buffer.len()as u32,Flags:OFN_FILEMUSTEXIST|OFN_NOCHANGEDIR|OFN_HIDEREADONLY,..Default::default()};
    // Keep the title buffer alive for the entire modal call.
    let title=wide("Choose any file inside the 7952987A profile folder (for example settings.ini)");file.lpstrTitle=title.as_ptr();
    if GetOpenFileNameW(&mut file)!=0{let len=buffer.iter().position(|c|*c==0).unwrap_or(buffer.len());discover(hwnd,Some(String::from_utf16_lossy(&buffer[..len])));}
}}
fn import(hwnd:HWND){
    let Some(row)=selected(hwnd).cloned()else{return;};let Some(s)=(unsafe{state(hwnd)})else{return;};if s.busy||row["importable"].as_bool()!=Some(true){return;}
    let confirm=format!("Copy these saves into ProjectMandy?\n\n{}\n{}\n{} slot(s), newest {}\n\nYour current ProjectMandy saves (if any) move to a backup first and can be restored. The source is not changed. The game must be closed.",text(&row,"label"),text(&row,"path"),row["slots"].as_u64().unwrap_or(0),day(&row));
    if unsafe{MessageBoxW(hwnd,wide(&confirm).as_ptr(),wide("Import saves").as_ptr(),MB_OKCANCEL|MB_ICONQUESTION)}!=IDOK{return;}
    if IMPORTING.swap(true,Relaxed){message(hwnd,"Another save import is already running.");return;}
    let settings=s.settings.clone();let target=hwnd as usize;let source=text(&row,"path");busy(hwnd,true);message(hwnd,"Copying and verifying the selected saves with a backup. Do not close this window...");
    std::thread::spawn(move||{let result=(||{let mut cmd=command(&settings)?;cmd.arg("import").arg("--source").arg(source).arg("--json");json_reply(cmd,"save import helper",900)})();IMPORTING.store(false,Relaxed);send(target,Reply::Imported(result));});
}
pub(super) fn open(parent:HWND){unsafe{
    if super::state(parent).is_some_and(|s|s.busy){return;}let settings=current(parent);if settings.backend!=1{status(parent,"Save import requires the LARP local-save profile");return;}
    let class=wide("ProjectMandySaveSources");let instance=GetModuleHandleW(std::ptr::null());let wc=WNDCLASSW{lpfnWndProc:Some(proc),hInstance:instance,hCursor:LoadCursorW(std::ptr::null_mut(),IDC_ARROW),hbrBackground:(COLOR_WINDOW+1)as HBRUSH,lpszClassName:class.as_ptr(),..Default::default()};RegisterClassW(&wc);
    let initial=Box::into_raw(Box::new(SourceState{parent:parent as usize,settings,sources:Vec::new(),current:serde_json::Value::Null,busy:false}));let dpi=window_dpi(parent);let hwnd=CreateWindowExW(WS_EX_DLGMODALFRAME,class.as_ptr(),wide("Import saves").as_ptr(),WS_CAPTION|WS_SYSMENU|WS_POPUP|WS_CLIPCHILDREN,CW_USEDEFAULT,CW_USEDEFAULT,870*dpi/96,530*dpi/96,parent,std::ptr::null_mut(),instance,initial.cast());
    if hwnd.is_null(){drop(Box::from_raw(initial));status(parent,"Could not open the save chooser");return;}if let Some(s)=super::state(parent){s.busy=true;}EnableWindow(parent,0);WINDOW.store(hwnd as isize,Relaxed);ShowWindow(hwnd,SW_SHOW);discover(hwnd,None);
}}
unsafe extern "system" fn proc(hwnd:HWND,msg:u32,w:WPARAM,l:LPARAM)->LRESULT{unsafe{match msg{
    WM_CREATE=>{let create=&*(l as *const CREATESTRUCTW);SetWindowLongPtrW(hwnd,GWLP_USERDATA,create.lpCreateParams as isize);let dpi=window_dpi(hwnd);let font=state(hwnd).and_then(|s|super::state(s.parent as HWND)).map(|s|s.font).unwrap_or(std::ptr::null_mut());
        for(class,label,id,x,y,width,height,style)in[("STATIC","Saves from LARP, VODKA, Darner, VIctory/FoxHound and earlier ProjectMandy setups on this PC. Import copies the whole profile (saves and storage); the source is never changed.",310,24,14,800,42,0),("STATIC","Source · slots · newest save · folder",311,24,60,800,22,0),("LISTBOX","",LIST,24,84,806,200,WS_TABSTOP|WS_BORDER|WS_VSCROLL|WS_HSCROLL|LBS_NOTIFY as u32|LBS_NOINTEGRALHEIGHT as u32),("EDIT","",DETAIL,24,294,806,128,WS_TABSTOP|WS_VSCROLL|ES_READONLY as u32|ES_MULTILINE as u32),("BUTTON","Browse folder...",BROWSE,24,436,135,32,WS_TABSTOP),("BUTTON","Refresh",REFRESH,171,436,100,32,WS_TABSTOP),("BUTTON","Save Garage export...",GARAGE,283,436,175,32,WS_TABSTOP),("BUTTON","Import selected",IMPORT,575,436,145,32,WS_TABSTOP|BS_DEFPUSHBUTTON as u32),("BUTTON","Close",CLOSE,732,436,98,32,WS_TABSTOP)]{
            let child=CreateWindowExW(0,wide(class).as_ptr(),wide(label).as_ptr(),WS_CHILD|WS_VISIBLE|style,x*dpi/96,y*dpi/96,width*dpi/96,height*dpi/96,hwnd,id as usize as HMENU,GetModuleHandleW(std::ptr::null()),std::ptr::null());SendMessageW(child,WM_SETFONT,font as usize,1);
        }SendMessageW(GetDlgItem(hwnd,LIST),LB_SETHORIZONTALEXTENT,2400*dpi as usize/96,0);0}
    WM_COMMAND=>{match(w&0xffff)as i32{LIST=>{if(w>>16)as u32==LBN_SELCHANGE{describe(hwnd);}},BROWSE=>browse(hwnd),REFRESH=>discover(hwnd,None),IMPORT=>import(hwnd),
        GARAGE=>{if state(hwnd).is_some_and(|s|!s.busy){let parent=state(hwnd).map(|s|s.parent as HWND).unwrap_or(std::ptr::null_mut());DestroyWindow(hwnd);if !parent.is_null(){save_import::open(parent);}}},
        CLOSE=>{SendMessageW(hwnd,WM_CLOSE,0,0);},_=>{}}0}
    REPLY=>{let reply=*Box::from_raw(l as *mut Reply);if state(hwnd).is_none(){return 0;}busy(hwnd,false);let Some(s)=state(hwnd)else{return 0;};
        match reply{
            Reply::Discovery(Ok(value))=>{s.sources=value["sources"].as_array().cloned().unwrap_or_default();s.current=value["current"].clone();if s.sources.len()>512{s.sources.truncate(512);}
                let list=GetDlgItem(hwnd,LIST);SendMessageW(list,LB_RESETCONTENT,0,0);for row in &s.sources{SendMessageW(list,LB_ADDSTRING,0,wide(&row_label(row)).as_ptr()as isize);}
                if !s.sources.is_empty(){SendMessageW(list,LB_SETCURSEL,0,0);}
                let complete=s.sources.iter().filter(|r|r["importable"].as_bool()==Some(true)).count();log_panel::push(&format!("Save sources: {complete} complete profile(s), {} other item(s) found",s.sources.len()-complete));
                for note in value["notices"].as_array().into_iter().flatten().take(3).filter_map(|n|n.as_str()){log_panel::push(&format!("Save discovery: {note}"));}describe(hwnd);},
            Reply::Discovery(Err(e))=>{message(hwnd,&format!("Discovery failed: {e:#}\r\n\r\nChoose the game folder first, then Refresh or Browse folder..."));log_panel::push_error(&format!("Save discovery failed: {e:#}"));EnableWindow(GetDlgItem(hwnd,IMPORT),0);},
            Reply::Imported(Ok(value))=>{log_import(&value);let note=text(&value,"message");status(s.parent as HWND,&note);message(hwnd,&format!("{note}\r\n\r\nBackup: {}\r\nReceipt: {}\r\n\r\nTo undo: python tools/save_sources.py rollback --backup \"<backup folder>\"",text(&value,"backup"),text(&value,"receipt")));EnableWindow(GetDlgItem(hwnd,IMPORT),0);},
            Reply::Imported(Err(e))=>{log_panel::push_error(&format!("Save import was not accepted: {e:#}"));message(hwnd,&format!("Import was not accepted: {e:#}\r\n\r\nYour current saves were not replaced unless the log says otherwise. No automatic retry."));},
        }0}
    WM_CLOSE=>{if state(hwnd).is_some_and(|s|s.busy){message(hwnd,"Wait for the current save operation to finish before closing.");}else{DestroyWindow(hwnd);}0}
    WM_NCDESTROY=>{let p=GetWindowLongPtrW(hwnd,GWLP_USERDATA)as *mut SourceState;if !p.is_null(){let s=Box::from_raw(p);WINDOW.store(0,Relaxed);let parent=s.parent as HWND;if let Some(owner)=super::state(parent){owner.busy=false;}EnableWindow(parent,1);backend_controls(parent);SetForegroundWindow(parent);SetWindowLongPtrW(hwnd,GWLP_USERDATA,0);}DefWindowProcW(hwnd,msg,w,l)}
    _=>DefWindowProcW(hwnd,msg,w,l)
}}}
/// Authenticated control actions `saves.discover` and `saves.import`; the reply arrives when the helper finishes.
#[cfg(feature="launcher-control")]
pub(super) fn control(hwnd:HWND,envelope:crate::control::Envelope){
    let action=envelope.request["action"].as_str().unwrap_or("").to_owned();let quick=envelope.request["quick"].as_bool()==Some(true);
    let source=envelope.request["source"].as_str().map(str::to_owned);let settings=current(hwnd);
    let blocked=unsafe{super::state(hwnd).is_some_and(|s|s.busy)};
    if action=="saves.import"&&(blocked||IMPORTING.swap(true,Relaxed)){let _=envelope.reply.send(serde_json::json!({"ok":false,"status":"rejected","error":"Launcher task or save import is active"}));return;}
    std::thread::spawn(move||{let result=(||->Result<serde_json::Value>{let mut cmd=command(&settings)?;match action.as_str(){
        "saves.discover"=>{cmd.arg("discover").arg("--json");if quick{cmd.arg("--quick");}let mut value=json_reply(cmd,"save discovery helper",90)?;
            // Control replies are bounded to 64 KiB; keep the fields a client needs.
            if let Some(rows)=value["sources"].as_array_mut(){rows.truncate(96);for row in rows.iter_mut(){if let Some(o)=row.as_object_mut(){o.retain(|k,_|["path","kind","label","slots","newest","importable","reason"].contains(&k.as_str()));}}}Ok(value)},
        _=>{let source=source.context("saves.import requires a source profile folder")?;cmd.arg("import").arg("--source").arg(source).arg("--json");let value=json_reply(cmd,"save import helper",900);if let Ok(value)=&value{log_import(value);}value},
    }})();if action=="saves.import"{IMPORTING.store(false,Relaxed);}
        let _=envelope.reply.send(result.unwrap_or_else(|e|serde_json::json!({"ok":false,"status":"rejected","error":format!("{e:#}")})));});
}
#[cfg(test)]mod tests{use super::*;use serde_json::json;
#[test]fn labels_mark_incomplete_profiles_and_savegarage_exports(){let row=json!({"kind":"larp","label":"LARP","slots":2,"newest":"2026-12-10T03:11:40+00:00","path":"C:/x/7952987A","importable":true});assert_eq!(row_label(&row),"LARP · 2 slot(s) · newest 2026-12-10 03:11 · C:/x/7952987A");let mut partial=row.clone();partial["importable"]=json!(false);assert!(row_label(&partial).ends_with("(incomplete)"));assert!(row_label(&json!({"kind":"savegarage","format":"JSAV-v3","path":"C:/e/SARC0001"})).starts_with("Save Garage export · JSAV-v3 · no saves"));}
}
