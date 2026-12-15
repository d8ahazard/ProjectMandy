//! Original asynchronous local SaveGarage chooser. No save writes on discovery.
use super::*;
const REPLY:u32=WM_APP+71;
static WINDOW:std::sync::atomic::AtomicIsize=std::sync::atomic::AtomicIsize::new(0);
pub(super) fn route(message:&MSG)->bool{let hwnd=WINDOW.load(std::sync::atomic::Ordering::Relaxed)as HWND;!hwnd.is_null()&&unsafe{IsDialogMessageW(hwnd,message)!=0}}
const LIST:i32=201;const DETAIL:i32=202;const BROWSE:i32=203;const REFRESH:i32=204;const IMPORT:i32=205;const CLOSE:i32=206;const TARGET:i32=207;
struct ImportState {parent:usize,settings:Settings,candidates:Vec<serde_json::Value>,targets:Vec<serde_json::Value>,busy:bool}
enum Reply {Discovery(Result<(Settings,serde_json::Value)>),Imported(Result<serde_json::Value>)}
unsafe fn state(hwnd:HWND)->Option<&'static mut ImportState>{unsafe{(GetWindowLongPtrW(hwnd,GWLP_USERDATA)as *mut ImportState).as_mut()}}
fn send(hwnd:usize,reply:Reply){let data=Box::into_raw(Box::new(reply));unsafe{if PostMessageW(hwnd as HWND,REPLY,0,data as isize)==0{drop(Box::from_raw(data));}}}
fn message(hwnd:HWND,value:&str){unsafe{SetWindowTextW(GetDlgItem(hwnd,DETAIL),wide(value).as_ptr());}}
fn json_command(cmd:Command)->Result<serde_json::Value>{json_reply(cmd,"SaveGarage helper",90)}
pub(super) fn json_reply(mut cmd:Command,name:&str,seconds:u64)->Result<serde_json::Value>{
    cmd.creation_flags(0x08000000).stdin(Stdio::null()).stdout(Stdio::piped()).stderr(Stdio::null());
    let mut child=cmd.spawn().with_context(||format!("Starting the {name}"))?;
    let pipe=child.stdout.take().with_context(||format!("{name} reply pipe missing"))?;
    let output=std::thread::spawn(move||{let mut bytes=Vec::new();pipe.take((2<<20)+1).read_to_end(&mut bytes).map(|_|bytes)});
    let until=std::time::Instant::now()+std::time::Duration::from_secs(seconds);
    let code=loop{if let Some(code)=child.try_wait()?{break code;}if std::time::Instant::now()>=until{let _=child.kill();let _=child.wait();anyhow::bail!("{name} exceeded its {seconds}-second deadline; inspect any receipt or backup before retrying an import");}std::thread::sleep(std::time::Duration::from_millis(30));};
    let bytes=output.join().map_err(|_|anyhow::anyhow!("{name} reply reader failed"))??;
    anyhow::ensure!(bytes.len()<=2<<20,"{name} reply exceeded 2 MiB");
    let value:serde_json::Value=serde_json::from_slice(&bytes).with_context(||format!("{name} did not return valid JSON"))?;
    anyhow::ensure!(code.success()&&value["ok"].as_bool()==Some(true),"{}",value["error"].as_str().or_else(||value["message"].as_str()).unwrap_or("The helper refused this operation"));Ok(value)
}
fn command(s:&Settings)->Result<Command>{
    let helper=if let Some(root)=portable_root(){root.join("tools/savegarage_import.py")}else{Path::new(&s.helper).parent().context("Launch helper folder missing")?.join("savegarage_import.py")};
    anyhow::ensure!(helper.is_file(),"The SaveGarage import helper is missing from this build");
    anyhow::ensure!(!s.profile.is_empty()&&Path::new(&s.profile).is_file(),"Choose a prepared local profile before importing a save");
    let mut cmd=Command::new(if s.python.trim().is_empty(){"python"}else{&s.python});cmd.arg("-B").arg(helper).arg("--profile").arg(&s.profile);Ok(cmd)
}
fn discover(hwnd:HWND,source:Option<String>){
    let Some(s)=(unsafe{state(hwnd)})else{return;};if s.busy{return;}s.busy=true;let settings=s.settings.clone();let parent=s.parent;let target=hwnd as usize;
    for id in[LIST,TARGET,BROWSE,REFRESH,IMPORT,CLOSE]{unsafe{EnableWindow(GetDlgItem(hwnd,id),0);}}
    message(hwnd,"Looking for local SaveGarage exports and compatible local save slots... Discovery does not modify saves.");
    std::thread::spawn(move||{let result=(||{let(s,env,cwd)=prepared_settings(settings,parent)?;let mut cmd=command(&s)?;cmd.envs(env);if let Some(cwd)=cwd{cmd.current_dir(cwd);}cmd.arg("discover").arg("--json");if let Some(source)=source{cmd.arg("--source").arg(source);}let value=json_command(cmd)?;Ok((s,value))})();send(target,Reply::Discovery(result));});
}
fn slot(value:&serde_json::Value)->String{value.get("slot").map(|v|v.as_str().map(str::to_owned).unwrap_or_else(||v.to_string())).unwrap_or_default()}
fn target_for(candidate:&serde_json::Value,targets:&[serde_json::Value])->Option<String>{
    if candidate["compatible"].as_bool()!=Some(true){return None;}let selected=slot(candidate);
    let explicit=candidate["target_scope"].as_str()==Some("explicit_local_story_slot")||candidate["slot_source"].as_str()==Some("filename_hint");
    let mut matches=targets.iter().filter(|t|t["compatible"].as_bool()==Some(true)&&(explicit||(!selected.is_empty()&&slot(t)==selected))).filter_map(|t|t["path"].as_str());let target=matches.next()?;if matches.next().is_some(){None}else{Some(target.into())}
}
fn selected(hwnd:HWND)->Option<(String,String)>{unsafe{let s=state(hwnd)?;let i=SendMessageW(GetDlgItem(hwnd,LIST),CB_GETCURSEL,0,0);let j=SendMessageW(GetDlgItem(hwnd,TARGET),CB_GETCURSEL,0,0);if i<0||j<0{return None;}let row=s.candidates.get(i as usize)?;let target=s.targets.get(j as usize)?;if row["compatible"].as_bool()!=Some(true)||target["compatible"].as_bool()!=Some(true){return None;}Some((row["path"].as_str()?.into(),target["path"].as_str()?.into()))}}
fn describe(hwnd:HWND){unsafe{
    let Some(s)=state(hwnd)else{return;};let i=SendMessageW(GetDlgItem(hwnd,LIST),CB_GETCURSEL,0,0);let row=if i>=0{s.candidates.get(i as usize)}else{None};
    let chosen=selected(hwnd);
    let detail=if let Some(row)=row{format!("{}\r\n\r\n{}\r\n\r\n{}",row["path"].as_str().unwrap_or(""),row["reason"].as_str().unwrap_or("Local export inspected"),chosen.as_ref().map(|(_,t)|format!("Destination: {t}\r\nImport makes a backup first. Close the game. ASAV/container slots must match; decoded JSAV uses your explicit destination choice.")).unwrap_or_else(||"Choose a decoded export and validated local destination. Encrypted exports need a decoded SaveGarage export. No import occurs until you confirm.".into()))}else{"No local exports found. Browse for a decoded SaveGarage SARC export.\r\nDiscovery and browsing do not change saves. Import requires an existing validated local template and a closed game.".into()};
    message(hwnd,&detail);EnableWindow(GetDlgItem(hwnd,IMPORT),i32::from(!s.busy&&chosen.is_some()));
}}
fn choose_default_target(hwnd:HWND){unsafe{let Some(s)=state(hwnd)else{return;};let i=SendMessageW(GetDlgItem(hwnd,LIST),CB_GETCURSEL,0,0);let selected=if i>=0{s.candidates.get(i as usize).and_then(|c|target_for(c,&s.targets))}else{None};let index=selected.and_then(|path|s.targets.iter().position(|t|t["path"].as_str()==Some(path.as_str()))).map(|i|i as usize).unwrap_or(usize::MAX);SendMessageW(GetDlgItem(hwnd,TARGET),CB_SETCURSEL,index,0);describe(hwnd);}}

fn browse(hwnd:HWND){unsafe{
    let mut buffer=vec![0u16;32768];let mut file=OPENFILENAMEW{lStructSize:size_of::<OPENFILENAMEW>()as u32,hwndOwner:hwnd,lpstrFile:buffer.as_mut_ptr(),nMaxFile:buffer.len()as u32,Flags:OFN_FILEMUSTEXIST|OFN_NOCHANGEDIR|OFN_HIDEREADONLY,..Default::default()};
    // Keep the title buffer alive for the entire modal call.
    let title=wide("Choose a SaveGarage save export");file.lpstrTitle=title.as_ptr();
    if GetOpenFileNameW(&mut file)!=0{let len=buffer.iter().position(|c|*c==0).unwrap_or(buffer.len());discover(hwnd,Some(String::from_utf16_lossy(&buffer[..len])));}
}}
fn import(hwnd:HWND){
    let Some((source,target_version))=selected(hwnd)else{return;};let Some(s)=(unsafe{state(hwnd)})else{return;};if s.busy{return;}
    let confirm=format!("Import this SaveGarage export?\n\n{source}\n\nLocal slot:\n{target_version}\n\nThe existing slot will be backed up first. The game must be closed.");
    if unsafe{MessageBoxW(hwnd,wide(&confirm).as_ptr(),wide("Import SaveGarage save").as_ptr(),MB_OKCANCEL|MB_ICONQUESTION)}!=IDOK{return;}
    s.busy=true;let settings=s.settings.clone();let target=hwnd as usize;for id in[LIST,TARGET,BROWSE,REFRESH,IMPORT,CLOSE]{unsafe{EnableWindow(GetDlgItem(hwnd,id),0);}}message(hwnd,"Staging, validating and importing the selected save with a backup. Do not close this window...");
    std::thread::spawn(move||{let result=(||{let mut cmd=command(&settings)?;cmd.arg("import").arg("--source").arg(source).arg("--target-version").arg(target_version).arg("--json");json_command(cmd)})();send(target,Reply::Imported(result));});
}
pub(super) fn open(parent:HWND){unsafe{
    if super::state(parent).is_some_and(|s|s.busy){return;}let settings=current(parent);if settings.backend!=1{status(parent,"Save import requires the LARP local-save profile");return;}
    let class=wide("ProjectMandySaveImport");let instance=GetModuleHandleW(std::ptr::null());let wc=WNDCLASSW{lpfnWndProc:Some(proc),hInstance:instance,hCursor:LoadCursorW(std::ptr::null_mut(),IDC_ARROW),hbrBackground:(COLOR_WINDOW+1)as HBRUSH,lpszClassName:class.as_ptr(),..Default::default()};RegisterClassW(&wc);
    let initial=Box::into_raw(Box::new(ImportState{parent:parent as usize,settings,candidates:Vec::new(),targets:Vec::new(),busy:false}));let dpi=window_dpi(parent);let hwnd=CreateWindowExW(WS_EX_DLGMODALFRAME,class.as_ptr(),wide("Import SaveGarage save").as_ptr(),WS_CAPTION|WS_SYSMENU|WS_POPUP|WS_CLIPCHILDREN,CW_USEDEFAULT,CW_USEDEFAULT,780*dpi/96,470*dpi/96,parent,std::ptr::null_mut(),instance,initial.cast());
    if hwnd.is_null(){drop(Box::from_raw(initial));status(parent,"Could not open save import chooser");return;}if let Some(s)=super::state(parent){s.busy=true;}EnableWindow(parent,0);WINDOW.store(hwnd as isize,std::sync::atomic::Ordering::Relaxed);ShowWindow(hwnd,SW_SHOW);discover(hwnd,None);
}}
unsafe extern "system" fn proc(hwnd:HWND,msg:u32,w:WPARAM,l:LPARAM)->LRESULT{unsafe{match msg{
    WM_CREATE=>{let create=&*(l as *const CREATESTRUCTW);SetWindowLongPtrW(hwnd,GWLP_USERDATA,create.lpCreateParams as isize);let dpi=window_dpi(hwnd);let font=state(hwnd).and_then(|s|super::state(s.parent as HWND)).map(|s|s.font).unwrap_or(std::ptr::null_mut());
        for(class,label,id,x,y,width,height,style)in[("STATIC","Choose a local export. Import validates it and backs up the matching local slot.",210,24,20,710,45,0),("STATIC","Save export · date · format · compatibility",211,24,70,710,22,0),("COMBOBOX","",LIST,24,96,710,250,WS_TABSTOP|CBS_DROPDOWNLIST as u32|WS_VSCROLL),("STATIC","Destination local slot (backup before import)",212,24,139,710,22,0),("COMBOBOX","",TARGET,24,165,710,200,WS_TABSTOP|CBS_DROPDOWNLIST as u32|WS_VSCROLL),("EDIT","",DETAIL,24,211,710,136,WS_TABSTOP|WS_VSCROLL|ES_READONLY as u32|ES_MULTILINE as u32),("BUTTON","Browse...",BROWSE,24,372,115,32,WS_TABSTOP),("BUTTON","Refresh",REFRESH,151,372,115,32,WS_TABSTOP),("BUTTON","Import selected",IMPORT,482,372,145,32,WS_TABSTOP|BS_DEFPUSHBUTTON as u32),("BUTTON","Close",CLOSE,639,372,95,32,WS_TABSTOP)]{
            let child=CreateWindowExW(0,wide(class).as_ptr(),wide(label).as_ptr(),WS_CHILD|WS_VISIBLE|style,x*dpi/96,y*dpi/96,width*dpi/96,height*dpi/96,hwnd,id as usize as HMENU,GetModuleHandleW(std::ptr::null()),std::ptr::null());SendMessageW(child,WM_SETFONT,font as usize,1);
        }0}
    WM_COMMAND=>{match(w&0xffff)as i32{LIST=>{if(w>>16)as u32==CBN_SELCHANGE{choose_default_target(hwnd);}},TARGET=>{if(w>>16)as u32==CBN_SELCHANGE{describe(hwnd);}},BROWSE=>browse(hwnd),REFRESH=>discover(hwnd,None),IMPORT=>import(hwnd),CLOSE=>{SendMessageW(hwnd,WM_CLOSE,0,0);},_=>{}}0}
    REPLY=>{let reply=*Box::from_raw(l as *mut Reply);let Some(s)=state(hwnd)else{return 0;};s.busy=false;for id in[LIST,TARGET,BROWSE,REFRESH,CLOSE]{EnableWindow(GetDlgItem(hwnd,id),1);}
        match reply{Reply::Discovery(result)=>match result{Ok((settings,value))=>{s.settings=settings;s.candidates=value["candidates"].as_array().cloned().unwrap_or_default();s.targets=value["targets"].as_array().cloned().unwrap_or_default();if s.candidates.len()>512||s.targets.len()>512{s.candidates.clear();s.targets.clear();message(hwnd,"Save discovery exceeded its512-entry bound");return 0;}SendMessageW(GetDlgItem(hwnd,LIST),CB_RESETCONTENT,0,0);for row in &s.candidates{let label=format!("{} · {} · {} · {}",row["name"].as_str().unwrap_or("Save export"),row["modified"].as_str().unwrap_or("date unknown"),row["format"].as_str().unwrap_or("unknown format"),if row["compatible"].as_bool()==Some(true){"Compatible"}else{"Needs decoded / compatible export"});SendMessageW(GetDlgItem(hwnd,LIST),CB_ADDSTRING,0,wide(&label).as_ptr()as isize);}SendMessageW(GetDlgItem(hwnd,TARGET),CB_RESETCONTENT,0,0);for target in &s.targets{let label=format!("{} · {}",target["slot"].as_str().unwrap_or("Local slot"),target["path"].as_str().unwrap_or(""));SendMessageW(GetDlgItem(hwnd,TARGET),CB_ADDSTRING,0,wide(&label).as_ptr()as isize);}if !s.candidates.is_empty(){SendMessageW(GetDlgItem(hwnd,LIST),CB_SETCURSEL,0,0);}choose_default_target(hwnd);},Err(e)=>{message(hwnd,&format!("Discovery failed: {e:#}\r\n\r\nChoose the game folder/profile first, then Refresh or Browse."));EnableWindow(GetDlgItem(hwnd,IMPORT),0);}},Reply::Imported(result)=>{EnableWindow(GetDlgItem(hwnd,IMPORT),0);match result{Ok(value)=>{let note=value["message"].as_str().unwrap_or("Save imported. Choose the imported manual slot in Load Game; Continue selection is not changed.");let output=format!("{note}\r\n\r\nBackup: {}\r\nInstalled: {}",value["backup"],value["installed_version"]);message(hwnd,&output);status(s.parent as HWND,note);},Err(e)=>message(hwnd,&format!("Import was not accepted: {e:#}\r\n\r\nNo automatic retry. Review any staging/backup report before trying again."))}}}0}
    WM_CLOSE=>{if state(hwnd).is_some_and(|s|s.busy){message(hwnd,"Wait for the current save operation to finish before closing.");}else{DestroyWindow(hwnd);}0}
    WM_NCDESTROY=>{let p=GetWindowLongPtrW(hwnd,GWLP_USERDATA)as *mut ImportState;if !p.is_null(){let s=Box::from_raw(p);WINDOW.store(0,std::sync::atomic::Ordering::Relaxed);let parent=s.parent as HWND;if let Some(owner)=super::state(parent){owner.busy=false;}EnableWindow(parent,1);backend_controls(parent);SetForegroundWindow(parent);SetWindowLongPtrW(hwnd,GWLP_USERDATA,0);}DefWindowProcW(hwnd,msg,w,l)}
    _=>DefWindowProcW(hwnd,msg,w,l)
}}}

#[cfg(test)]mod tests{use super::*;use serde_json::json;
#[test]fn authoritative_slot_requires_exact_unique_match(){let c=json!({"compatible":true,"slot":"SARC0015"});let targets=vec![json!({"compatible":true,"slot":"SARC0001","path":"one"}),json!({"compatible":true,"slot":"SARC0015","path":"fifteen"})];assert_eq!(target_for(&c,&targets).as_deref(),Some("fifteen"));assert!(target_for(&c,&targets[..1]).is_none());let mut ambiguous=targets.clone();ambiguous.push(targets[1].clone());assert!(target_for(&c,&ambiguous).is_none());}
#[test]fn raw_decoded_save_uses_explicit_validated_destination(){let c=json!({"compatible":true,"slot":null,"source_slot_hint":"SARC0015","target_scope":"explicit_local_story_slot"});let t=vec![json!({"compatible":true,"slot":"SARC0001","path":"one"})];assert_eq!(target_for(&c,&t).as_deref(),Some("one"));assert!(target_for(&json!({"compatible":false,"slot":"SARC0001"}),&t).is_none());}
}
