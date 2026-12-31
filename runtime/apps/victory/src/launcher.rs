//! ProjectMandy native launch/settings window, adapted from the ReVictory
//! contributors' Win32 frontend and child-job pattern (GPL-3.0-or-later).
//! Uses our existing play/preload commands rather than importing donor presets,
//! cache formats, save-profile APIs, pagefile edits or binary artwork.
#[path = "launcher/artwork.rs"]
mod artwork;
#[path = "launcher/settings_choices.rs"]
mod choices;
#[path = "launcher/graphics_catalog.rs"]mod graphics_catalog;
#[path = "launcher/settings_model.rs"]mod settings_model;
#[path = "launcher/window_layout.rs"]mod window_layout;
#[path = "launcher/ui_panels.rs"]mod panels;
#[path = "launcher/tab_strip.rs"]mod tab_strip;
#[path = "launcher/control_paint.rs"]mod control_paint;
#[path = "launcher/hardware.rs"]mod hardware;
#[path = "launcher/presets.rs"]mod presets;
#[path = "launcher/saved_config.rs"]mod saved_config;
#[path = "launcher/preparation_progress.rs"]mod preparation_progress;
#[path = "launcher/save_import.rs"]mod save_import;
#[path = "launcher/save_sources.rs"]mod save_sources;
#[path = "launcher/creator_tools.rs"]mod creator_tools;
#[path = "launcher/log_panel.rs"]mod log_panel;
#[cfg(feature="launcher-control")]
#[path = "launcher/inspection.rs"]mod inspection;
use choices::*;
use std::{collections::BTreeMap, io::{BufRead, BufReader, Read, Write}, path::{Path, PathBuf}, process::{Command, Stdio}};
use std::os::windows::process::CommandExt;
use anyhow::{Context, Result};
use windows_sys::Win32::{Foundation::*, Graphics::Gdi::*, System::LibraryLoader::GetModuleHandleW,
    UI::{Controls::{*,Dialogs::*}, Input::KeyboardAndMouse::EnableWindow, WindowsAndMessaging::*}};
const SS_OWNERDRAW:u32=13; // WinUser.h static-control style; bindings gate it behind SystemServices.
const FINISHED:u32=WM_APP+31; const LINE:u32=WM_APP+32;const STAGE:u32=WM_APP+33;
const BRIDGE:&str=include_str!("launcher/profile_bridge.py");
const GAME:i32=101;const PROFILE:i32=102;const HELPER:i32=103;const PYTHON:i32=104;
const CONSOLE:i32=110;const RES:i32=111;const DLSS:i32=112;const FG:i32=113;const PRELOAD:i32=114;
const CHARACTER:i32=115;const CHARACTER_PROFILE:i32=116;const CHARACTER_REDIRECT:i32=117;
const BACKEND:i32=118;
const INPUT:i32=119;const PROMPTS:i32=124;const FRAME_RATE:i32=125;const GENERATOR:i32=126;
const AI_TECH:i32=127;
const TABS:i32=140;const PRESET:i32=141;const HARDWARE_CARD:i32=142;const AUTO_CONFIG:i32=143;const AUTOSAVE_TIMER:usize=44;
const SEARCH:i32=160;const GROUP:i32=161;const CATALOG:i32=162;const CATALOG_VALUE:i32=163;const UNTESTED:i32=164;const DETAILS:i32=165;
const STREAM_MB:i32=170;const CARD_MB:i32=171;const RAM_MB:i32=172;const CORES:i32=173;const TEXTURE_CACHE:i32=174;
const CORE_CHOICES:&[&str]=&["Automatic (fast cores)","Fast cores","Console thread masks","No affinity"];
const CACHE_CHOICES:&[&str]=&["Off (automatic)","Off","On (experimental)"];
const IMPORT_SAVE:i32=180;
const CREATOR_TOOLS:i32=181;
// The launcher owns one local broker. Dropping the input pipe also tells
// the broker to exit if Windows tears down the parent unexpectedly.
const GTAMCP:i32=182;
const GTAMCP_TIMER:usize=96;
thread_local! {
    static MCP_CHILD:std::cell::RefCell<Option<std::process::Child>>=const{std::cell::RefCell::new(None)};
}
fn mcp_running()->bool{
    MCP_CHILD.with(|slot|slot.borrow_mut().as_mut().is_some_and(|c|matches!(c.try_wait(),Ok(None))))
}
fn set_mcp(hwnd:HWND,enabled:bool)->Result<()>{
    if !enabled||!mcp_running(){
        MCP_CHILD.with(|slot|->Result<()>{
            if let Some(mut child)=slot.borrow_mut().take(){
                drop(child.stdin.take());
                if child.try_wait()?.is_none(){let _=child.kill();}
                let _=child.wait();
            }
            if enabled{
                let root=portable_root().context("GTAMCP needs the portable launcher")?;
                let dir=std::env::var_os("PROJECTMANDY_PRIVATE_DIR").context("Missing launcher data directory")?;
                let helper=root.join("tools/gtamcp.py");
                anyhow::ensure!(helper.is_file(),"Missing GTAMCP helper");
                let child=Command::new(root.join("python-runtime/python.exe"))
                    .args(["-I","-B"]).arg(helper).arg("--serve").arg("--state-root").arg(dir)
                    .stdin(Stdio::piped()).stdout(Stdio::null()).stderr(Stdio::null())
                    .creation_flags(0x08000000).spawn().context("Could not start GTAMCP")?;
                *slot.borrow_mut()=Some(child);
            }
            Ok(())
        })?;
    }
    unsafe{
        SendMessageW(GetDlgItem(hwnd,GTAMCP),BM_SETCHECK,usize::from(enabled),0);
        if enabled{SetTimer(hwnd,GTAMCP_TIMER,1000,None);}else{KillTimer(hwnd,GTAMCP_TIMER);}
    }
    Ok(())
}

const PLAY:i32=120;const WARM:i32=121;const SAVE:i32=122;const STATUS:i32=130;
const PREPARATION_BAR:i32=131;const PREPARATION_FOOTER:i32=132;const PREPARATION_TIMER:usize=45;
#[link(name="uxtheme")]
unsafe extern "system"{fn SetWindowTheme(hwnd:HWND,app:*const u16,id:*const u16)->i32;}
fn runtime_path()->Result<PathBuf>{
    if let Some(path)=std::env::var_os("PROJECTMANDY_RUNTIME"){return Ok(path.into());}
    let current=std::env::current_exe()?;
    if env!("CARGO_PKG_NAME")=="projectmandy-launcher" {
        Ok(current.parent().context("Launcher folder missing")?.join("victory.exe"))
    }else{Ok(current)}
}
// A complete preparation includes creations recorded at world entry, even if
// no earlier draw selected them. A smaller used-only pass remains explicit.
fn preload_scope()->&'static str {if std::env::var("PROJECTMANDY_PRELOAD_SCOPE").as_deref()==Ok("used"){"used"}else{"all"}}
fn progress_message(line:&str)->Option<String>{
    if let Some(message)=line.strip_prefix("LARP_PROGRESS "){return Some(message.into());}
    if line.starts_with('{') || line.starts_with('['){return None;}
    if line.contains("shaders in the cache"){return Some("Preparing shaders from the recorded workload…".into());}
    if line.contains("pipelines known")||line.contains("to make"){return Some("Preparing recorded pipelines…".into());}
    if line.starts_with("PROGRESS "){return Some("Preparing the selected workload…".into());}
    None
}
fn wide(s:&str)->Vec<u16>{s.encode_utf16().chain([0]).collect()}
fn portable_root()->Option<PathBuf>{std::env::var_os("PROJECTMANDY_PORTABLE_ROOT").filter(|value|!value.is_empty()).map(PathBuf::from)}
fn portable_game(saved:String)->String{
    if !saved.trim().is_empty(){let path=Path::new(saved.trim());return if path.is_file(){path.parent().map(|p|p.to_string_lossy().into_owned()).unwrap_or(saved)}else{saved};}
    std::env::var_os("PROJECTMANDY_PRIVATE_DIR").map(PathBuf::from)
        .map(|root|root.join("portable-settings.json")).filter(|path|path.is_file())
        .or_else(||portable_root().map(|root|root.join("portable-settings.json")))
        .and_then(|path|std::fs::read(path).ok())
        .and_then(|raw|serde_json::from_slice::<serde_json::Value>(&raw).ok())
        .and_then(|value|value.get("game_directory").and_then(|v|v.as_str()).map(str::to_owned)).unwrap_or_default()
}
struct PortablePrepared {profile:String,cwd:PathBuf,environment:BTreeMap<String,String>}
fn portable_prepared(value:&serde_json::Value)->Result<PortablePrepared>{
    anyhow::ensure!(value.get("schema").and_then(|v|v.as_str())==Some("ProjectMandy.PortablePreparation")&&value.get("version").and_then(|v|v.as_u64())==Some(1),"The bundled preparation helper returned an unsupported reply");
    anyhow::ensure!(value.get("ok").and_then(|v|v.as_bool())==Some(true),"{}",value.get("error").and_then(|v|v.as_str()).unwrap_or("Portable preparation failed"));
    let path=|name:&str|->Result<String>{let path=value.get(name).and_then(|v|v.as_str()).context("Portable preparation path missing")?;anyhow::ensure!(!path.is_empty()&&path.len()<=32760&&!path.contains('\0')&&Path::new(path).is_absolute(),"Invalid portable preparation path: {name}");Ok(path.into())};
    let profile=path("profile")?;let cwd=PathBuf::from(path("cwd")?);let _frontend=path("frontend")?;
    let supplied=value.get("environment").and_then(|v|v.as_object()).context("Portable preparation environment missing")?;
    anyhow::ensure!(supplied.len()<=256,"Portable preparation environment exceeds its bound");
    let mut environment=BTreeMap::new();for(key,value)in supplied{let value=value.as_str().context("Portable preparation environment must contain text")?;
        anyhow::ensure!(!key.is_empty()&&key.len()<=256&&!key.contains(['=','\0'])&&value.len()<=32760&&!value.contains('\0'),"Invalid portable preparation environment entry");environment.insert(key.clone(),value.into());}
    Ok(PortablePrepared{profile,cwd,environment})
}
#[derive(Clone)]
struct Settings { game:String,profile:String,helper:String,python:String,backend:usize,console:usize,res:usize,dlss:usize,fg:usize,input:usize,prompts:usize,frame_rate:usize,generator:usize,preload:bool,character:usize,character_profile:String,character_redirect:bool,options:settings_model::Options }
impl Settings {
    fn load()->Self {
        let mut cfg=read_settings();
        // First-run controls show the packaged choices before any game/profile
        // exists. Saved user choices always win; no game inputs are read here.
        if let Some(root)=portable_root(){
            let path=root.join("profile-template.json");
            if std::fs::metadata(&path).is_ok_and(|m|m.len()<=4*1024*1024){
                if let Ok(bytes)=std::fs::read(path){if let Ok(value)=serde_json::from_slice(&bytes){portable_defaults(&mut cfg,&value);}}
            }
        }
        let env_or=|k:&str,n:&str|std::env::var(k).ok().filter(|v|!v.is_empty()).or_else(||cfg.get(n).cloned()).unwrap_or_default();
        let backend=if portable_root().is_some()||std::env::var("PROJECTMANDY_BACKEND").as_deref()==Ok("larp"){1}else{cfg.get("backend").and_then(|v|v.parse::<usize>().ok()).filter(|n|*n<BACKENDS.len()).unwrap_or(0)};
        // A nonempty field is an explicit override. Do not promote a legacy
        // Config fallback into an unintended LARP game-path change.
        let game=cfg.get("game").cloned().unwrap_or_default();let game=if portable_root().is_some(){portable_game(game)}else{game};
        let number=|k:&str,max:usize|cfg.get(k).and_then(|v|v.parse::<usize>().ok()).filter(|n|*n<max).unwrap_or(0);
        let mut options=settings_model::Options::load(&cfg);
        let profile=if portable_root().is_some(){String::new()}else{env_or("PROJECTMANDY_LAUNCH_PROFILE","profile")};options.saved_graphics=saved_config::load(&profile);
        // Migrate earlier launcher choices once into the shared graphics map.
        if cfg.get("graphics_model").is_none(){for(key,pick,group)in[("resolution",number("resolution",RESOLUTIONS.len()),"resolution"),("frame_generation",number("framegen",GENERATION.len()),"framegen"),("frame_rate",number("frame_rate",FRAME_RATES.len()),"frame_rate"),("frame_generator",number("frame_generator",GENERATORS.len()),"frame_generator")]{
            if !options.graphics.contains_key(key){let mut picks=[0;8];if let Some(i)=choices::KEYS.iter().position(|k|*k==group){picks[i]=pick;if let Ok(v)=choices::typed(picks){if let Some(value)=v.get(group){let _=options.set_graphic(key,value);}}}}
        }
        let mode=number("dlss",UPSCALERS.len());if mode>0&&!options.graphics.contains_key("upscaler"){let _=options.set_graphic("upscaler",if mode==1{"off"}else{"dlss"});if mode>1{let _=options.set_graphic("upscaler_mode",["","","native","quality","balanced","performance","ultra quality","ultra performance"][mode]);}}
        }
        Self {game,profile,helper:env_or("PROJECTMANDY_LAUNCH_HELPER","helper"),
            python:env_or("PROJECTMANDY_PYTHON","python"),backend,console:number("console",CONSOLES.len()),res:number("resolution",RESOLUTIONS.len()),
            dlss:number("dlss",UPSCALERS.len()),fg:number("framegen",GENERATION.len()),input:number("input",INPUTS.len()),prompts:number("prompts",choices::PROMPTS.len()),frame_rate:number("frame_rate",FRAME_RATES.len()),generator:number("frame_generator",GENERATORS.len()),preload:cfg.get("preload").map_or_else(||portable_root().is_none(),|v|v!="0"),character:number("character",CHARACTERS.len()),
            character_profile:env_or("PROJECTMANDY_LAUNCH_REPLACEMENT_PROFILE","character_profile"),character_redirect:cfg.get("character_redirect").is_some_and(|v|v=="1"),options}
    }
    fn save(&self)->Result<()> {
        let home=home()?;std::fs::create_dir_all(&home)?;
        let values=[("game",self.game.clone()),("profile",self.profile.clone()),("helper",self.helper.clone()),("python",self.python.clone()),("backend",self.backend.to_string()),
            ("console",self.console.to_string()),("resolution",self.res.to_string()),("dlss",self.dlss.to_string()),("framegen",self.fg.to_string()),("input",self.input.to_string()),("prompts",self.prompts.to_string()),("frame_rate",self.frame_rate.to_string()),("frame_generator",self.generator.to_string()),("preload",u8::from(self.preload).to_string()),("character",self.character.to_string()),
            ("character_profile",self.character_profile.clone()),("character_redirect",u8::from(self.character_redirect).to_string())];
        let mut text=values.into_iter().map(|(k,v)|format!("{k}={}\n",v.replace(['\n','\r'],""))).collect::<String>();
        for(prefix,map)in[("graphics",&self.options.graphics),("performance",&self.options.performance)]{for(k,v)in map{text.push_str(&format!("{prefix}.{k}={v}\n"));}}
        text.push_str("graphics_model=1\n");
        std::fs::write(home.join("settings.ini"),text)?;Ok(())
    }
    fn overrides(&self)->BTreeMap<String,String> {
        let mut env=BTreeMap::new();
        if self.res>0 {env.insert("VICTORY_OUTPUT".into(),RESOLUTIONS[self.res].into());}
        if self.dlss>0 {
            let mode=["","off","dlaa","quality","balanced","performance","ultra_quality","ultra_performance"][self.dlss];
            env.insert("VICTORY_DLSS".into(),if mode=="off"{"0"}else{"1"}.into());
            env.insert("VICTORY_DLSS_MODE".into(),mode.into());env.insert("VICTORY_MENU_DLSS".into(),mode.into());
        }
        if self.fg>0 {
            let n=if self.fg==1 {0}else{self.fg};
            env.insert("VICTORY_FRAMEGEN".into(),if n==0{"0"}else{"1"}.into());
            env.insert("VICTORY_FRAMEGEN_X".into(),n.to_string());env.insert("VICTORY_MENU_FRAMEGEN".into(),n.to_string());
        }
        if self.character>0 {
            let target=["","off","mandy","vicki"][self.character];
            let start=self.character>1;
            env.insert("PROJECT_MANDY_REPLACEMENT_TARGET".into(),target.into());
            env.insert("PROJECT_MANDY_REPLACEMENT_AUTOSTART".into(),u8::from(start).to_string());
            env.insert("PROJECT_MANDY_REPLACEMENT_REDIRECT".into(),u8::from(start&&self.character_redirect).to_string());
            if start {
                env.insert("PROJECT_MANDY_EXPERIMENTAL".into(),"1".into());
                if !self.character_profile.trim().is_empty(){env.insert("PROJECT_MANDY_REPLACEMENT_PROFILE".into(),self.character_profile.trim().into());}
            }
        }
        env
    }
    fn larp_settings(&self)->Result<BTreeMap<String,String>>{
        let picks=[self.console,0,0,0,self.input,self.prompts,0,0];
        let mut values:BTreeMap<String,String>=choices::typed(picks).map_err(anyhow::Error::msg)?.into_iter().map(|(k,v)|(k.into(),v.into())).collect();
        if !self.game.trim().is_empty(){values.insert("game".into(),self.game.trim().into());}
        if self.character>0{values.insert("character".into(),["","off","mandy","vicki"][self.character].into());}
        Ok(values)
    }
}
fn portable_defaults(cfg:&mut BTreeMap<String,String>,value:&serde_json::Value){
    let Some(settings)=value.get("launcher_settings")else{return;};
    for group in ["graphics","performance"]{if let Some(values)=settings.get(group).and_then(|v|v.as_object()){
        for(key,value)in values{let scalar=match value{serde_json::Value::String(s)=>Some(s.clone()),serde_json::Value::Number(n)=>Some(n.to_string()),serde_json::Value::Bool(b)=>Some(b.to_string()),_=>None};if let Some(value)=scalar{cfg.entry(format!("{group}.{key}")).or_insert(value);}}
    }}
    if let Some(console)=settings.get("console").and_then(|v|v.as_str()){
        if let Some(value)=match console{"series-s"=>Some("1"),"series-x"=>Some("2"),_=>None}{cfg.entry("console".into()).or_insert_with(||value.into());}
    }
    if let Some(character)=settings.get("character").and_then(|v|v.as_str()){
        if let Some(value)=match character{"off"=>Some("1"),"mandy"=>Some("2"),"vicki"=>Some("3"),_=>None}{cfg.entry("character".into()).or_insert_with(||value.into());}
    }
    cfg.entry("backend".into()).or_insert_with(||"1".into());
    cfg.entry("graphics_model".into()).or_insert_with(||"1".into());
}
fn home()->Result<PathBuf>{Ok(victory_core::Config::load()?.cache_dir.join("launcher"))}
#[link(name="user32")]
unsafe extern "system"{
    fn GetDpiForWindow(hwnd:HWND)->u32;
    fn GetDpiForSystem()->u32;
    fn SetProcessDpiAwarenessContext(value:*mut std::ffi::c_void)->i32;
    fn AdjustWindowRectExForDpi(rect:*mut RECT,style:u32,menu:i32,exstyle:u32,dpi:u32)->i32;
}
fn window_dpi(hwnd:HWND)->i32{unsafe{GetDpiForWindow(hwnd).max(96)as i32}}
fn read_settings()->BTreeMap<String,String>{home().ok().and_then(|p|std::fs::read_to_string(p.join("settings.ini")).ok()).unwrap_or_default()
    .lines().filter_map(|s|s.split_once('=')).map(|(k,v)|(k.to_owned(),v.to_owned())).collect()}
struct State { message:String,busy:bool,page:usize,backend_seen:usize,font:HFONT,field_brush:HBRUSH,art:artwork::Artwork,options:settings_model::Options,catalog_indices:Vec<usize>,catalog_selected:Option<usize>,catalog_updating:bool,hardware:hardware::Hardware,dirty:bool,updating_controls:bool,last_saved_graphics:BTreeMap<String,String>,preparation:preparation_progress::Progress,clock:std::time::Instant }
unsafe fn state(hwnd:HWND)->Option<&'static mut State>{
    // SAFETY: window owns this boxed State between WM_CREATE and WM_NCDESTROY.
    unsafe { (GetWindowLongPtrW(hwnd,GWLP_USERDATA) as *mut State).as_mut() }
}
fn text(hwnd:HWND,id:i32)->String {
    // SAFETY: child handle belongs to this live window; sized UTF16 buffer.
    unsafe {let child=GetDlgItem(hwnd,id);let len=GetWindowTextLengthW(child).max(0) as usize;
        let mut s=vec![0u16;len+1];let n=GetWindowTextW(child,s.as_mut_ptr(),s.len() as i32);String::from_utf16_lossy(&s[..n.max(0) as usize])}
}
fn selection(hwnd:HWND,id:i32)->usize {
    // SAFETY: synchronous selection query on an owned live combo child.
    unsafe {SendMessageW(GetDlgItem(hwnd,id),CB_GETCURSEL,0,0).max(0) as usize}}
fn current(hwnd:HWND)->Settings {Settings {game:text(hwnd,GAME),profile:text(hwnd,PROFILE),helper:text(hwnd,HELPER),python:text(hwnd,PYTHON),
    backend:selection(hwnd,BACKEND),console:selection(hwnd,CONSOLE),res:selection(hwnd,RES),dlss:selection(hwnd,DLSS),fg:selection(hwnd,FG),input:selection(hwnd,INPUT),prompts:selection(hwnd,PROMPTS),frame_rate:selection(hwnd,FRAME_RATE),generator:selection(hwnd,GENERATOR),
    // SAFETY: synchronous check-state query on the owned live checkbox.
    preload:unsafe{SendMessageW(GetDlgItem(hwnd,PRELOAD),BM_GETCHECK,0,0)==1},
    character:selection(hwnd,CHARACTER),character_profile:text(hwnd,CHARACTER_PROFILE),
    // SAFETY: synchronous query on this owned checkbox.
    character_redirect:unsafe{SendMessageW(GetDlgItem(hwnd,CHARACTER_REDIRECT),BM_GETCHECK,0,0)==1},
    options:unsafe{state(hwnd).map(|s|s.options.clone()).unwrap_or_default()}}}
fn mark_dirty(hwnd:HWND){unsafe{if let Some(s)=state(hwnd){if s.busy||s.updating_controls{return;}s.dirty=true;}SetTimer(hwnd,AUTOSAVE_TIMER,450,None);}status(hwnd,"Unsaved changes…");}
fn save_changes(hwnd:HWND){unsafe{KillTimer(hwnd,AUTOSAVE_TIMER);}match panels::validate(hwnd).and_then(|_|current(hwnd).save()){Ok(())=>{unsafe{if let Some(s)=state(hwnd){s.dirty=false;s.last_saved_graphics=s.options.graphics.clone();}}if unsafe{state(hwnd).is_some_and(|s|s.page==1)}{panels::refresh_catalog(hwnd);}status(hwnd,"Saved · applies next launch");},Err(e)=>status(hwnd,&format!("Not saved: {e:#}"))}}
fn status(hwnd:HWND,s:&str){
    if !s.starts_with("Unsaved changes"){for line in s.lines(){log_panel::push(line);}}
    show_status(hwnd,s);
}
fn show_status(hwnd:HWND,s:&str){
    // SAFETY: owned live status child; the NUL-terminated string lives through the call.
    unsafe {if let Some(state)=state(hwnd){state.message=s.into();}
        let child=GetDlgItem(hwnd,STATUS);SetWindowTextW(child,wide(s).as_ptr());
        let mut rect=RECT::default();GetWindowRect(child,&mut rect);MapWindowPoints(std::ptr::null_mut(),hwnd,(&mut rect as *mut RECT).cast::<POINT>(),2);
        InvalidateRect(hwnd,&rect,1);InvalidateRect(child,std::ptr::null(),1);UpdateWindow(child);}}
fn preparation_snapshot(hwnd:HWND)->serde_json::Value{unsafe{state(hwnd).map(|s|s.preparation.snapshot(s.clock.elapsed().as_millis().min(u128::from(u64::MAX))as u64)).unwrap_or(serde_json::Value::Null)}}
fn refresh_preparation(hwnd:HWND){unsafe{
    let Some((progress,now))=state(hwnd).map(|s|(s.preparation.clone(),s.clock.elapsed().as_millis().min(u128::from(u64::MAX))as u64))else{return;};
    let bar=GetDlgItem(hwnd,PREPARATION_BAR);let marquee=progress.running()&&progress.ratio().is_none();
    let style=GetWindowLongW(bar,GWL_STYLE)as u32;let style=if marquee{style|PBS_MARQUEE}else{style&!PBS_MARQUEE};SetWindowLongW(bar,GWL_STYLE,style as i32);
    SendMessageW(bar,PBM_SETRANGE32,0,1000);SendMessageW(bar,PBM_SETBKCOLOR,0,0x0032232b);
    let color=if progress.phase==preparation_progress::Phase::Failed{0x006e629c}else if progress.stage==Some(preparation_progress::Stage::Pipelines){0x00df8dcc}else{0x00ffffa0};
    SendMessageW(bar,PBM_SETBARCOLOR,0,color);SendMessageW(bar,PBM_SETMARQUEE,usize::from(marquee),60);
    let position=progress.ratio().unwrap_or(if progress.phase==preparation_progress::Phase::Ready{1000}else{0});SendMessageW(bar,PBM_SETPOS,position as usize,0);
    let accessible=format!("{}: {}",progress.heading(),progress.footer(now));SetWindowTextW(bar,wide(&accessible).as_ptr());
    SetWindowTextW(GetDlgItem(hwnd,PREPARATION_FOOTER),wide(&progress.footer(now)).as_ptr());
    if progress.running(){SetTimer(hwnd,PREPARATION_TIMER,1000,None);}else{KillTimer(hwnd,PREPARATION_TIMER);}
    InvalidateRect(bar,std::ptr::null(),1);InvalidateRect(GetDlgItem(hwnd,PREPARATION_FOOTER),std::ptr::null(),1);
}}
fn post(hwnd:usize,message:u32,s:String){
    let p=Box::into_raw(Box::new(s));
    // SAFETY: receiver consumes the message-owned String; no reference to UI state crosses threads.
    if unsafe {PostMessageW(hwnd as HWND,message,0,p as isize)}==0 {
        // SAFETY: failed posting did not transfer this uniquely owned Box to the window.
        unsafe{drop(Box::from_raw(p));}
    }
}
fn child(mut cmd:Command,hwnd:usize,log:&Path)->Result<()> {
    cmd.stdin(Stdio::null()).stdout(Stdio::piped()).stderr(Stdio::piped()).creation_flags(0x0800_0000);
    // Open the log before starting a child; a log error must not orphan work.
    let file=std::sync::Arc::new(std::sync::Mutex::new(std::fs::OpenOptions::new().create(true).append(true).open(log)?));
    let mut child=cmd.spawn().context("Starting launcher task")?;
    let stderr=child.stderr.take().map(|err|{let f=file.clone();std::thread::spawn(move||{
        for line in BufReader::new(err).lines().map_while(Result::ok){if let Ok(mut f)=f.lock(){let _=writeln!(f,"{line}");}if preparation_progress::Event::parse(&line).is_some(){post(hwnd,STAGE,line);}else{log_panel::push(&line);}}
    })});
    let mut last=std::time::Instant::now()-std::time::Duration::from_secs(1);
    if let Some(out)=child.stdout.take(){for line in BufReader::new(out).lines().map_while(Result::ok){
        if let Ok(mut f)=file.lock(){let _=writeln!(f,"{line}");}
        if preparation_progress::Event::parse(&line).is_none(){log_panel::push(&line);}
        if preparation_progress::Event::parse(&line).is_some(){post(hwnd,STAGE,line);continue;}
        if last.elapsed()>std::time::Duration::from_millis(500){if let Some(message)=progress_message(&line){post(hwnd,LINE,message);last=std::time::Instant::now();}}
    }}
    if let Some(t)=stderr{let _=t.join();}
    let code=child.wait()?;
    anyhow::ensure!(code.success(),"Task failed ({code}). See {}",log.display());Ok(())
}
fn prepared_settings(mut s:Settings,hwnd:usize)->Result<(Settings,BTreeMap<String,String>,Option<PathBuf>)> {
    let mut portable_environment=BTreeMap::new();let mut portable_cwd=None;
    if let Some(root)=portable_root(){
        s.game=portable_game(s.game);let game=Path::new(s.game.trim());
        anyhow::ensure!(!s.game.trim().is_empty()&&game.is_dir(),"Choose the installed game folder on Main before Preload or Launch");
        anyhow::ensure!(game.join("game_scarlett_master.exe").is_file(),"The selected folder does not contain game_scarlett_master.exe");
        let python=root.join("python-runtime/python.exe");let helper=root.join("tools/portable_launch.py");
        anyhow::ensure!(python.is_file()&&helper.is_file(),"Portable Data is incomplete: bundled Python or preparation helper is missing");
        log_panel::push(&format!("Preparing game folder {}",game.display()));
        post(hwnd,LINE,"Preparing the selected game folder and private launcher session…".into());
        let mut preparation=Command::new(&python).arg("-B").arg(&helper).arg("--root").arg(&root)
            .arg("--game-directory").arg(game).arg("--prepare-only").arg("--json").current_dir(&root)
            .creation_flags(0x08000000).stdin(Stdio::null()).stdout(Stdio::piped()).stderr(Stdio::piped())
            .spawn().with_context(||format!("Could not start bundled portable preparation ({})",python.display()))?;
        let errors=preparation.stderr.take().map(|err|std::thread::spawn(move||{
            let mut tail=std::collections::VecDeque::new();
            for line in BufReader::new(err).lines().map_while(Result::ok){log_panel::push(&line);tail.push_back(line);if tail.len()>12{tail.pop_front();}}
            tail.into_iter().collect::<Vec<_>>().join("\n")
        }));
        let mut output=Vec::new();let pipe=preparation.stdout.take().context("Portable preparation reply pipe missing")?;
        pipe.take((1<<20)+1).read_to_end(&mut output)?;
        if output.len()>1<<20{let _=preparation.kill();let _=preparation.wait();anyhow::bail!("Portable preparation reply exceeded its bound");}
        let code=preparation.wait()?;
        let stderr=errors.and_then(|t|t.join().ok()).unwrap_or_default();
        let detail=|summary:&str|if stderr.trim().is_empty(){summary.to_owned()}else{format!("{summary}:\n{}",stderr.trim())};
        let value=match serde_json::from_slice::<serde_json::Value>(&output){Ok(value)=>value,Err(_)=>anyhow::bail!("{}",detail(&format!("Portable preparation did not return its JSON receipt ({code})")))};
        let prepared=portable_prepared(&value).map_err(|e|anyhow::anyhow!("{}",detail(&format!("{e:#}"))))?;anyhow::ensure!(code.success(),"{}",detail(&format!("Portable preparation failed ({code})")));
        s.profile=prepared.profile;s.backend=1;s.python=python.to_string_lossy().into_owned();s.helper=root.join("tools/pm_larp_backend.py").to_string_lossy().into_owned();
        portable_environment=prepared.environment;portable_cwd=Some(prepared.cwd);
    }
    Ok((s,portable_environment,portable_cwd))
}
fn work(s:Settings,only_preload:bool,hwnd:usize)->Result<()> {
    s.save()?;let home=home()?;std::fs::create_dir_all(&home)?;
    let log=home.join("launcher-output.log");std::fs::write(&log,"")?;
    let (s,portable_environment,portable_cwd)=prepared_settings(s,hwnd)?;
    if s.backend==1 {
        anyhow::ensure!(!s.profile.trim().is_empty() && Path::new(&s.profile).is_file(),"Select a prepared private LARP profile JSON.");
        let adapter=Path::new(s.helper.trim());
        anyhow::ensure!(adapter.is_file()&&adapter.file_name().is_some_and(|name|name=="pm_larp_backend.py"),"Select tools/pm_larp_backend.py as the LARP launch helper.");
        let python=if s.python.trim().is_empty(){"python"}else{s.python.trim()};
        let stamp=std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH)?.as_nanos();
        let mut cmd=Command::new(python);
        cmd.envs(&portable_environment);if let Some(cwd)=portable_cwd{cmd.current_dir(cwd);}
        cmd.arg(adapter).arg("session").arg("--profile").arg(&s.profile).arg("--run-dir").arg(home.join(format!("larp-session-{stamp}")));
        if only_preload{cmd.arg("--preload-only");}else if s.preload{cmd.arg("--preload");}
        let settings=s.larp_settings()?;
        let path=home.join(format!("larp-settings-{stamp}.private.json"));
        std::fs::write(&path,s.options.json(&settings))?;
        cmd.arg("--settings").arg(path);
        // Only typed LARP settings cross this boundary. Never forward legacy
        // environment flags or appearance authorization into this backend.
        return child(cmd,hwnd,&log);
    }
    let runtime=runtime_path()?;
    let overrides=s.overrides();
    if !s.profile.trim().is_empty(){
        anyhow::ensure!(!s.helper.trim().is_empty(),"Addon profile configured: select its launch helper. Standalone launch was not substituted.");
        let bridge=home.join("profile_bridge.py");std::fs::write(&bridge,BRIDGE)?;
        let python=if s.python.trim().is_empty(){"python"}else{s.python.trim()};
        let mut cmd=Command::new(python);cmd.arg(&bridge).arg("--profile").arg(&s.profile).arg("--helper").arg(&s.helper)
            .arg("--runtime").arg(&runtime).arg("--output").arg(home.join("launch-profile.private.json"));
        if !s.game.trim().is_empty(){cmd.arg("--game").arg(&s.game);}
        if s.console>0{cmd.arg("--console").arg(if s.console==1{"series-s"}else{"series-x"});}
        for(k,v)in overrides{cmd.arg("--env").arg(format!("{k}={v}"));}
        cmd.arg("--preload-scope").arg(preload_scope());
        if only_preload{cmd.arg("--preload-only");}else if s.preload{cmd.arg("--preload");}
        child(cmd,hwnd,&log)?;
    }else{
        anyhow::ensure!(!s.game.trim().is_empty() && Path::new(&s.game).is_file(),"Select the game executable, or configure an addon profile.");
        if only_preload || s.preload {
            let mut pre=Command::new(&runtime);pre.arg("preload").arg(Path::new(&s.game).parent().context("Game folder missing")?).arg(format!("--{}",preload_scope())).envs(&overrides)
                .env("PROJECTMANDY_PSO_BLOB_SEED_LIBRARY","1").env("PROJECTMANDY_PSO_KEEP_USED","0");
            child(pre,hwnd,&log)?;if only_preload{return Ok(());}
        }
        let mut cmd=Command::new(&runtime);cmd.arg("play").arg(&s.game).env_remove("PROJECTMANDY_PSO_BLOB_SEED_LIBRARY");
        if s.console==1{cmd.arg("--series-s");}
        if s.console>0{cmd.arg("--set").arg(format!("VICTORY_MENU_CONSOLE={}",if s.console==1{"series-s"}else{"series-x"}));}
        for(k,v)in overrides{cmd.arg("--set").arg(format!("{k}={v}"));}
        child(cmd,hwnd,&log)?;
    }
    Ok(())
}
unsafe fn add(hwnd:HWND,class:&str,label:&str,id:i32,x:i32,y:i32,w:i32,h:i32,style:u32)->HWND{
    // SAFETY: native child owned by this window; all strings outlive synchronous creation.
    unsafe{let style=if class=="STATIC"{style|SS_OWNERDRAW}else{style};let child=CreateWindowExW(0,wide(class).as_ptr(),wide(label).as_ptr(),WS_CHILD|WS_VISIBLE|style,x,y,w,h,hwnd,id as usize as HMENU,GetModuleHandleW(std::ptr::null()),std::ptr::null());
        if let Some(s)=state(hwnd){SendMessageW(child,WM_SETFONT,s.font as usize,1);}if class=="BUTTON"{control_paint::style_control(child,false);}child}
}
unsafe fn combo(hwnd:HWND,id:i32,x:i32,y:i32,width:i32,items:&[&str],selected:usize){
    // SAFETY: UI thread creates its child; combo copies each NUL-terminated item synchronously.
    unsafe{
    let c=add(hwnd,"COMBOBOX","",id,x,y,width,240,WS_TABSTOP|WS_VSCROLL|CBS_DROPDOWNLIST as u32|CBS_OWNERDRAWFIXED as u32|CBS_HASSTRINGS as u32);
    for item in items{SendMessageW(c,CB_ADDSTRING,0,wide(item).as_ptr() as isize);}SendMessageW(c,CB_SETCURSEL,selected,0);control_paint::style_control(c,true);
}}
unsafe fn controls(hwnd:HWND){panels::controls(hwnd);}
fn backend_controls(hwnd:HWND){let baseline=saved_config::load(&text(hwnd,PROFILE));unsafe{if let Some(s)=state(hwnd){s.options.saved_graphics=baseline;}}panels::refresh(hwnd);panels::show_page(hwnd);}
fn browse(hwnd:HWND,id:i32){
    if id==GAME&&portable_root().is_some(){browse_game_folder(hwnd);return;}
    // SAFETY: sized mutable UTF16 buffer and initialized OPENFILENAMEW remain live during modal selection.
    unsafe{
    let mut buffer=vec![0u16;32768];let initial=text(hwnd,id).encode_utf16().collect::<Vec<_>>();
    let n=initial.len().min(buffer.len()-1);buffer[..n].copy_from_slice(&initial[..n]);
    let mut file=OPENFILENAMEW{lStructSize:size_of::<OPENFILENAMEW>() as u32,hwndOwner:hwnd,lpstrFile:buffer.as_mut_ptr(),nMaxFile:buffer.len() as u32,
        Flags:OFN_FILEMUSTEXIST|OFN_NOCHANGEDIR|OFN_HIDEREADONLY,..Default::default()};
    if GetOpenFileNameW(&mut file)!=0{SetWindowTextW(GetDlgItem(hwnd,id),buffer.as_ptr());}
}}
#[repr(C)]
struct FolderBrowseInfo{owner:HWND,root:*const std::ffi::c_void,display:*mut u16,title:*const u16,flags:u32,callback:Option<unsafe extern "system" fn(HWND,u32,LPARAM,LPARAM)->i32>,parameter:LPARAM,image:i32}
#[link(name="shell32")]
unsafe extern "system"{fn SHBrowseForFolderW(info:*mut FolderBrowseInfo)->*mut std::ffi::c_void;fn SHGetPathFromIDListEx(item:*const std::ffi::c_void,path:*mut u16,count:u32,flags:u32)->i32;}
#[link(name="ole32")]
unsafe extern "system"{fn CoInitializeEx(reserved:*mut std::ffi::c_void,mode:u32)->i32;fn CoUninitialize();fn CoTaskMemFree(memory:*mut std::ffi::c_void);}
fn browse_game_folder(hwnd:HWND){unsafe{
    // ShlObj_core.h BROWSEINFOW: filesystem folders, not an EXE filter. PIDL
    // allocation and successful COM initialization are balanced on cancellation.
    let initialized=CoInitializeEx(std::ptr::null_mut(),2);let mut display=[0u16;260];let title=wide("Choose the installed game folder");
    let mut info=FolderBrowseInfo{owner:hwnd,root:std::ptr::null(),display:display.as_mut_ptr(),title:title.as_ptr(),flags:if initialized>=0{0x251}else{1},callback:None,parameter:0,image:0};
    let selected=SHBrowseForFolderW(&mut info);
    if !selected.is_null(){let mut path=vec![0u16;32768];if SHGetPathFromIDListEx(selected,path.as_mut_ptr(),path.len()as u32,0)!=0{SetWindowTextW(GetDlgItem(hwnd,GAME),path.as_ptr());}CoTaskMemFree(selected);}
    if initialized>=0{CoUninitialize();}
}}

#[cfg(feature="launcher-control")]
const CONTROL:u32=WM_APP+40;
#[cfg(feature="launcher-control")]
fn setting_index(value:&serde_json::Value,items:&[&str])->Result<usize>{
    if let Some(index)=value.as_u64(){anyhow::ensure!((index as usize)<items.len(),"Setting index out of range");return Ok(index as usize);}
    let value_text=value.as_str().context("Setting must be a name or index")?;if value_text.eq_ignore_ascii_case("keep saved"){return Ok(0);}let text=value_text.to_lowercase().replace('-'," ");
    items.iter().position(|s|s.to_lowercase()==text || s.split(" (").next().unwrap_or(s).to_lowercase()==text).context("Unknown setting value")
}
#[cfg(feature="launcher-control")]
fn settings_json(s:&Settings)->serde_json::Value{
    let launch=s.larp_settings().ok().and_then(|base|serde_json::from_str::<serde_json::Value>(&s.options.json(&base)).ok()).unwrap_or_default();
    let chosen=|key:&str|s.options.effective(key);let effective:BTreeMap<_,_>=graphics_catalog::SETTINGS.iter().map(|d|(d.key,s.options.effective(d.key))).collect();
    serde_json::json!({"backend":BACKENDS[s.backend],"profile":s.profile,"helper":s.helper,"portable":portable_root().is_some(),"game_selection":if portable_root().is_some(){"folder"}else{"folder_or_executable"},"settings_owner":"ProjectMandy launch choices","game":s.game,"console":CONSOLES[s.console],"graphics":s.options.graphics,"effective_graphics":effective,"performance":s.options.performance,"output":chosen("resolution"),"dlss":chosen("upscaler_mode"),"upscaler":chosen("upscaler"),"framegen":chosen("frame_generation"),"frame_rate":chosen("frame_rate"),"frame_generator":chosen("frame_generator"),"input":INPUTS[s.input],"prompts":choices::PROMPTS[s.prompts],"launch_settings":launch,"character":CHARACTERS[s.character],"preload":s.preload})
}
#[cfg(feature="launcher-control")]
fn choice_index(value:&serde_json::Value,key:&str,labels:&[&str])->Result<usize>{
    if let Some(text)=value.as_str(){if let Some(index)=choices::index(key,text){return Ok(index);}}
    if key=="frame_rate"{if let Some(rate)=value.as_u64(){if let Some(index)=choices::index(key,&rate.to_string()){return Ok(index);}}}
    setting_index(value,labels)
}
#[cfg(feature="launcher-control")]
fn update_settings(hwnd:HWND,value:&serde_json::Value)->Result<()> {
    let object=value.as_object().context("settings must be an object")?;
    let mut s=current(hwnd);
    anyhow::ensure!(!object.contains_key("graphics")||!object.keys().any(|k|["output","resolution","dlss","framegen","frame_rate","frame_generator"].contains(&k.as_str())),"Choose each graphics option once: common alias or graphics object");
    for (key,value) in object {match key.as_str(){
        "backend"=>{let backend=if value.as_str()==Some("larp"){1}else if value.as_str()==Some("legacy"){0}else{setting_index(value,BACKENDS)?};anyhow::ensure!(portable_root().is_none()||backend==1,"The portable app manages its runtime automatically");s.backend=backend;},
        "profile"|"helper"|"python"=>{anyhow::ensure!(portable_root().is_none(),"The portable app prepares its profile and dependencies automatically");let path=value.as_str().context("profile/helper/python must be a path")?;anyhow::ensure!(path.len()<=32760&&!path.contains('\0'),"Invalid path");if key=="profile"{s.profile=path.into();}else if key=="python"{s.python=path.into();}else{s.helper=path.into();}},
        "game"|"game_directory"=>{let game=value.as_str().context("game must be a path")?;anyhow::ensure!(game.len()<=32760&&!game.contains('\0'),"Invalid path");s.game=if portable_root().is_some(){portable_game(game.into())}else{game.into()};},
        "console"=>s.console=choice_index(value,"console",CONSOLES)?,
        "output"|"resolution"=>{s.res=choice_index(value,"resolution",RESOLUTIONS)?;s.options.set_graphic("resolution",if s.res==0{""}else{RESOLUTIONS[s.res]}).map_err(anyhow::Error::msg)?;},
        "dlss"=>{s.dlss=choice_index(value,"dlss",UPSCALERS)?;let i=s.dlss;s.options.set_graphic("upscaler",if i==0{""}else if i==1{"off"}else{"dlss"}).map_err(anyhow::Error::msg)?;s.options.set_graphic("upscaler_mode",["","","native","quality","balanced","performance","ultra quality","ultra performance"][i]).map_err(anyhow::Error::msg)?;},
        "framegen"=>{s.fg=choice_index(value,"framegen",GENERATION)?;s.options.set_graphic("frame_generation",if s.fg==0{""}else{GENERATION[s.fg]}).map_err(anyhow::Error::msg)?;},
        "input"=>s.input=choice_index(value,"input",INPUTS)?,
        "prompts"=>s.prompts=choice_index(value,"prompts",choices::PROMPTS)?,
        "frame_rate"=>{s.frame_rate=choice_index(value,"frame_rate",FRAME_RATES)?;s.options.set_graphic("frame_rate",if s.frame_rate==0{""}else{FRAME_RATES[s.frame_rate]}).map_err(anyhow::Error::msg)?;},
        "frame_generator"=>{s.generator=choice_index(value,"frame_generator",GENERATORS)?;s.options.set_graphic("frame_generator",["","dlss","fsr","mvfg","ditto"][s.generator]).map_err(anyhow::Error::msg)?;},
        "graphics"=>{for(k,v)in value.as_object().context("graphics must be an object")?{s.options.set_graphic(k,v.as_str().context("graphics values must be choice text")?).map_err(anyhow::Error::msg)?;}},
        "performance"=>{for(k,v)in value.as_object().context("performance must be an object")?{let text=if let Some(n)=v.as_u64(){n.to_string()}else{v.as_str().context("performance values must be text or nonnegative whole MB counts")?.into()};s.options.set_performance(k,&text).map_err(anyhow::Error::msg)?;}},
        "character"=>s.character=match value.as_str(){Some("off")=>1,Some("mandy")=>2,Some("vicki")=>3,Some("keep saved"|"unchanged")=>0,_=>setting_index(value,CHARACTERS)?},
        "preload"=>s.preload=value.as_bool().context("preload must be boolean")?,
        _=>anyhow::bail!("Unknown launcher setting: {key}"),
    }}
    // Validate the complete update before changing any controls.
    unsafe {if let Some(state)=state(hwnd){state.updating_controls=true;}if object.keys().any(|k|["graphics","console","output","resolution","dlss","framegen","frame_rate","frame_generator"].contains(&k.as_str())){SendMessageW(GetDlgItem(hwnd,PRESET),CB_SETCURSEL,0,0);}SetWindowTextW(GetDlgItem(hwnd,GAME),wide(&s.game).as_ptr());
        SetWindowTextW(GetDlgItem(hwnd,PROFILE),wide(&s.profile).as_ptr());SetWindowTextW(GetDlgItem(hwnd,HELPER),wide(&s.helper).as_ptr());SetWindowTextW(GetDlgItem(hwnd,PYTHON),wide(&s.python).as_ptr());
        for(id,index)in[(BACKEND,s.backend),(CONSOLE,s.console),(RES,s.res),(DLSS,s.dlss),(FG,s.fg),(CHARACTER,s.character),(INPUT,s.input),(PROMPTS,s.prompts),(FRAME_RATE,s.frame_rate),(GENERATOR,s.generator)]{SendMessageW(GetDlgItem(hwnd,id),CB_SETCURSEL,index,0);}
        SendMessageW(GetDlgItem(hwnd,PRELOAD),BM_SETCHECK,usize::from(s.preload),0);}
    unsafe{if let Some(state)=state(hwnd){state.options=s.options.clone();}}
    backend_controls(hwnd);
    unsafe{if let Some(state)=state(hwnd){state.updating_controls=false;}KillTimer(hwnd,AUTOSAVE_TIMER);}
    s.save()?;unsafe{if let Some(state)=state(hwnd){state.dirty=false;state.last_saved_graphics=state.options.graphics.clone();}}if unsafe{state(hwnd).is_some_and(|s|s.page==1)}{panels::refresh_catalog(hwnd);}status(hwnd,"Saved · applies next launch");Ok(())
}
#[cfg(feature="launcher-control")]
fn dispatch_control(hwnd:HWND,request:&serde_json::Value)->serde_json::Value{
    let action=request.get("action").and_then(|v|v.as_str()).unwrap_or("status");
    let busy=unsafe{state(hwnd).is_some_and(|s|s.busy)};
    let result=(||->Result<serde_json::Value>{
        match action{
            "gtamcp.set"=>{set_mcp(hwnd,request.get("enabled").and_then(|v|v.as_bool()).context("Expected enabled boolean")?)?;Ok(serde_json::json!({"ok":true,"gtamcp":mcp_running()}))},
            "status"|"state"|"settings.get"=>Ok(serde_json::json!({"ok":true,"busy":busy,"gtamcp":mcp_running(),"status":unsafe{state(hwnd).map(|s|s.message.clone()).unwrap_or_default()},"preparation":preparation_snapshot(hwnd),"unsaved":unsafe{state(hwnd).is_some_and(|s|s.dirty)},"settings":settings_json(&current(hwnd))})),
            "settings.set"=>{anyhow::ensure!(!busy,"Launcher task is active");update_settings(hwnd,request.get("settings").or_else(||request.get("overrides")).context("settings object required")?)?;Ok(serde_json::json!({"ok":true,"settings":settings_json(&current(hwnd))}))},
            "preload.start"|"launch.start"=>{anyhow::ensure!(!busy,"Launcher task is active");if let Some(settings)=request.get("settings").or_else(||request.get("overrides")){update_settings(hwnd,settings)?;}
                unsafe{SendMessageW(hwnd,WM_COMMAND,if action=="preload.start"{WARM}else{PLAY}as usize,0);}
                Ok(serde_json::json!({"ok":true,"status":"accepted","busy":true}))},
            "preset.apply"=>{anyhow::ensure!(!busy,"Launcher task is active");let index=match request.get("preset").and_then(serde_json::Value::as_str){Some("recommended")=>1,Some("performance")=>2,Some("balanced")=>3,Some("quality")=>4,_=>anyhow::bail!("Preset must be recommended, performance, balanced or quality")};panels::apply_preset(hwnd,index)?;Ok(serde_json::json!({"ok":true,"unsaved":true,"settings":settings_json(&current(hwnd))}))},
            "ui.inspect"=>{let mut value=inspection::inspect(hwnd);value["preparation"]=preparation_snapshot(hwnd);value["portable"]=portable_root().is_some().into();
                unsafe{let control=GetDlgItem(hwnd,GAME);let mut rect=RECT::default();GetWindowRect(control,&mut rect);MapWindowPoints(std::ptr::null_mut(),hwnd,(&mut rect as *mut RECT).cast(),2);
                    if let Some(fields)=value["fields"].as_array_mut(){fields.push(serde_json::json!({"name":"game_folder","visible":IsWindowVisible(control)!=0,"rect":[rect.left,rect.top,rect.right,rect.bottom],"text":text(hwnd,GAME),"browse_visible":IsWindowVisible(GetDlgItem(hwnd,GAME+200))!=0}));}}
                Ok(value)},
            "ui.page"=>{let page=request.get("page").and_then(serde_json::Value::as_str).context("page name required")?;let index=panels::PAGES.iter().position(|p|p.eq_ignore_ascii_case(page)).context("Unknown launcher page")?;unsafe{if let Some(s)=state(hwnd){s.page=index;}}panels::show_page(hwnd);Ok(inspection::inspect(hwnd))},
            "ui.capture"=>inspection::capture(hwnd),
            "cancel"=>Ok(serde_json::json!({"ok":!busy,"status":if busy{"unsupported"}else{"idle"},"message":if busy{"Safe running-task cancellation is unavailable; the active task was left running."}else{"No active task."}})),
            "logs"=>Ok(serde_json::json!({"ok":true,"path":home()?.join("launcher-output.log"),"report":log_panel::text_report(hwnd)})),
            "close"=>{anyhow::ensure!(!busy,"Launcher task is active");unsafe{PostMessageW(hwnd,WM_CLOSE,0,0);}Ok(serde_json::json!({"ok":true,"status":"accepted"}))},
            _=>anyhow::bail!("Unknown launcher action"),
        }
    })();
    result.unwrap_or_else(|error|serde_json::json!({"ok":false,"status":"rejected","error":error.to_string()}))
}
fn paint_background(hwnd:HWND,dc:HDC){unsafe{
    let mut rect=RECT::default();GetClientRect(hwnd,&mut rect);let back=CreateSolidBrush(0x21151b);FillRect(dc,&rect,back);DeleteObject(back);
    let dpi=window_dpi(hwnd);let layout=window_layout::Layout::new(rect.right*96/dpi,rect.bottom*96/dpi);
    if let Some(s)=state(hwnd){s.art.paint(dc,rect.right,rect.bottom,layout.split*dpi/96,layout.safe_top*dpi/96,22*dpi/96);}
}}
unsafe extern "system" fn update_font(hwnd:HWND,font:LPARAM)->i32{unsafe{SendMessageW(hwnd,WM_SETFONT,font as usize,1);}1}
unsafe extern "system" fn proc(hwnd:HWND,msg:u32,w:WPARAM,l:LPARAM)->LRESULT{
    // SAFETY: Win32 invokes this callback for our window. State is created/destroyed on this UI thread;
    // LINE/FINISHED payloads are unique Boxes posted by our worker and consumed exactly once.
    unsafe{
    match msg{
        WM_CREATE=>{let font=CreateFontW(19*window_dpi(hwnd)/96,0,0,0,400,0,0,0,1,0,0,5,0,wide("Segoe UI").as_ptr());
            let art=artwork::Artwork::load(hwnd);let field_brush=CreateSolidBrush(0x32232b);
            let state=Box::into_raw(Box::new(State{message:"Settings loaded".into(),busy:false,page:0,backend_seen:usize::MAX,font,field_brush,art,options:settings_model::Options::default(),catalog_indices:Vec::new(),catalog_selected:None,catalog_updating:false,hardware:hardware::Hardware::detect(),dirty:false,updating_controls:true,last_saved_graphics:BTreeMap::new(),preparation:preparation_progress::Progress::default(),clock:std::time::Instant::now()}));SetWindowLongPtrW(hwnd,GWLP_USERDATA,state as isize);controls(hwnd);refresh_preparation(hwnd);
            for line in log_panel::diagnostics(hwnd).lines().filter(|l|!l.starts_with("Errors recorded")){log_panel::push(line);}log_panel::refresh(hwnd);0}
        #[cfg(feature="launcher-control")]
        CONTROL=>{let envelope=Box::from_raw(l as *mut crate::control::Envelope);if envelope.request.get("action").and_then(|v|v.as_str()).is_some_and(|a|a.starts_with("saves.")){save_sources::control(hwnd,*envelope);return 0;}let answer=dispatch_control(hwnd,&envelope.request);let _=envelope.reply.send(answer);0}
        WM_DRAWITEM=>{if control_paint::draw(hwnd,l){1}else{DefWindowProcW(hwnd,msg,w,l)}}
        WM_MEASUREITEM=>{if control_paint::measure(hwnd,l){1}else{DefWindowProcW(hwnd,msg,w,l)}}
        WM_NOTIFY=>{if panels::notify(hwnd,l){0}else{DefWindowProcW(hwnd,msg,w,l)}}
        WM_COMMAND=>{let id=(w&0xffff)as i32;
            if (w>>16)as u32==BN_CLICKED as u32&&log_panel::command(hwnd,id){return 0;}
            if panels::command(hwnd,id,(w>>16)as u32){return 0;}
            if id==BACKEND {backend_controls(hwnd);mark_dirty(hwnd);return 0;}
            if (w>>16)as u32==CBN_SELCHANGE&&id==CONSOLE{SendMessageW(GetDlgItem(hwnd,PRESET),CB_SETCURSEL,0,0);}
            if ((w>>16)as u32==CBN_SELCHANGE&&[CONSOLE,CHARACTER,INPUT,PROMPTS].contains(&id))||((w>>16)as u32==BN_CLICKED as u32&&id==PRELOAD)||((w>>16)as u32==EN_CHANGE&&[GAME,PROFILE,HELPER,PYTHON,STREAM_MB,CARD_MB,RAM_MB].contains(&id)){mark_dirty(hwnd);}
            if (GAME+200..=HELPER+200).contains(&id)||id==CHARACTER_PROFILE+200{browse(hwnd,id-200);return 0;}
            if id==SAVE{save_changes(hwnd);return 0;}
            if id==IMPORT_SAVE{save_sources::open(hwnd);return 0;}
            if id==GTAMCP && (w>>16)as u32==BN_CLICKED as u32{
                let enabled=SendMessageW(GetDlgItem(hwnd,GTAMCP),BM_GETCHECK,0,0)==1;
                if let Err(err)=set_mcp(hwnd,enabled){
                    SendMessageW(GetDlgItem(hwnd,GTAMCP),BM_SETCHECK,0,0);
                    status(hwnd,&format!("GTAMCP: {err}"));
                }else{status(hwnd,if enabled{"GTAMCP starting for local agents"}else{"GTAMCP off"});}
                return 0;
            }
            if id==CREATOR_TOOLS{creator_tools::open(hwnd);return 0;}
            if id==PLAY||id==WARM{
                if portable_root().is_some()&&portable_game(text(hwnd,GAME)).trim().is_empty()&&!state(hwnd).is_some_and(|s|s.busy){
                    // A fresh or reset install has no folder yet: ask instead of failing.
                    browse_game_folder(hwnd);
                    if text(hwnd,GAME).trim().is_empty(){status(hwnd,"Choose the installed game folder (the one with game_scarlett_master.exe) to Preload or Launch.");return 0;}
                    mark_dirty(hwnd);
                }
                KillTimer(hwnd,AUTOSAVE_TIMER);if state(hwnd).is_some_and(|s|s.dirty){save_changes(hwnd);if state(hwnd).is_some_and(|s|s.dirty){return 0;}}
                if let Err(e)=panels::validate(hwnd){status(hwnd,&e.to_string());return 0;}
                if save_sources::importing(){status(hwnd,"A save import is still copying. Launch after it finishes.");return 0;}
                if let Some(state)=state(hwnd){if state.busy{return 0;}state.busy=true;state.preparation.begin(state.clock.elapsed().as_millis().min(u128::from(u64::MAX))as u64);}
                for id in [PLAY,WARM,SAVE]{EnableWindow(GetDlgItem(hwnd,id),0);}
                backend_controls(hwnd);
                let s=current(hwnd);let target=hwnd as usize;status(hwnd,if portable_root().is_some(){"Preparing the selected game folder. Compatible caches are reused."}else{"Preparing the selected profile. Existing caches are reused; details stream below."});refresh_preparation(hwnd);
                log_panel::push(if id==WARM{"Preload requested"}else{"Launch requested"});
                std::thread::spawn(move||{let result=work(s,id==WARM,target);let okay=result.is_ok();let message=match result{Ok(())=>"Task completed. Launch log is in the configured cache's launcher folder.".into(),Err(e)=>format!("{e:#}")};
                    if okay{log_panel::push(&message);}else{for line in message.lines(){log_panel::push_error(line);}log_panel::push("Use Copy logs or Export logs… to share this report.");}
                    post(target,FINISHED,serde_json::json!({"ok":okay,"message":message}).to_string());});
            }0}
        STAGE=>{let line=Box::from_raw(l as *mut String);if let Some(event)=preparation_progress::Event::parse(&line){let message=state(hwnd).and_then(|s|{let now=s.clock.elapsed().as_millis().min(u128::from(u64::MAX))as u64;s.preparation.apply(event,now).then(||s.preparation.status())});if let Some(message)=message{status(hwnd,&message);refresh_preparation(hwnd);}}0}
        LINE|FINISHED=>{let line=Box::from_raw(l as *mut String);
            if msg==FINISHED{let value:serde_json::Value=serde_json::from_str(&line).unwrap_or_default();let okay=value["ok"].as_bool().unwrap_or(false);let message=value["message"].as_str().unwrap_or(&line).to_owned();
                let message=if let Some(s)=state(hwnd){s.busy=false;let now=s.clock.elapsed().as_millis().min(u128::from(u64::MAX))as u64;s.preparation.finish(okay,&message,now);if s.preparation.phase==preparation_progress::Phase::Failed{s.preparation.status()}else{message}}else{message};show_status(hwnd,&message);refresh_preparation(hwnd);for id in[PLAY,WARM,SAVE]{EnableWindow(GetDlgItem(hwnd,id),1);}backend_controls(hwnd);
            }else{let message=state(hwnd).and_then(|s|if s.preparation.stage.is_some()&&s.preparation.running(){s.preparation.detail(&line);Some(s.preparation.status())}else{None}).unwrap_or_else(||line.to_string());show_status(hwnd,&message);}0}
        WM_TIMER if w==GTAMCP_TIMER=>{
            if !mcp_running(){let _=set_mcp(hwnd,false);status(hwnd,"GTAMCP stopped. Check the local server log.");}0
        }
        WM_TIMER if w==PREPARATION_TIMER=>{refresh_preparation(hwnd);0}
        WM_TIMER if w==log_panel::TIMER=>{log_panel::refresh(hwnd);0}
        WM_TIMER if w==AUTOSAVE_TIMER=>{if state(hwnd).is_some_and(|s|s.dirty&&!s.busy){save_changes(hwnd);}else{KillTimer(hwnd,AUTOSAVE_TIMER);}0}
        WM_CLOSE=>{if state(hwnd).is_some_and(|s|s.busy){status(hwnd,"A launch/preload task is active. Leave this window open until it finishes.");0}else{DestroyWindow(hwnd);0}}
        WM_SIZE=>{if state(hwnd).is_some(){panels::resize(hwnd);}0}
        WM_GETMINMAXINFO=>{let info=&mut*(l as *mut MINMAXINFO);let dpi=window_dpi(hwnd);let mut r=RECT{left:0,top:0,right:window_layout::MIN_WIDTH*dpi/96,bottom:window_layout::MIN_HEIGHT*dpi/96};AdjustWindowRectExForDpi(&mut r,WS_OVERLAPPEDWINDOW,0,0,dpi as u32);info.ptMinTrackSize=POINT{x:r.right-r.left,y:r.bottom-r.top};0}
        WM_DPICHANGED=>{let r=&*(l as *const RECT);SetWindowPos(hwnd,std::ptr::null_mut(),r.left,r.top,r.right-r.left,r.bottom-r.top,SWP_NOZORDER|SWP_NOACTIVATE);let font=CreateFontW(19*window_dpi(hwnd)/96,0,0,0,400,0,0,0,1,0,0,5,0,wide("Segoe UI").as_ptr());
            if let Some(s)=state(hwnd){let old=s.font;s.font=font;EnumChildWindows(hwnd,Some(update_font),font as isize);DeleteObject(old);}panels::resize(hwnd);0}
        WM_PAINT=>{let mut paint=PAINTSTRUCT::default();let dc=BeginPaint(hwnd,&mut paint);paint_background(hwnd,dc);EndPaint(hwnd,&paint);0}
        WM_PRINTCLIENT=>{paint_background(hwnd,w as HDC);0}
        WM_CTLCOLOREDIT|WM_CTLCOLORLISTBOX=>{let dc=w as HDC;SetBkColor(dc,0x32232b);SetTextColor(dc,0x00eee5ef);
            state(hwnd).map_or(0,|s|s.field_brush as isize)}
        WM_CTLCOLORSTATIC=>{let dc=w as HDC;SetBkMode(dc,OPAQUE as i32);SetBkColor(dc,0x32232b);SetTextColor(dc,0x00e9e0e6);state(hwnd).map_or(0,|s|s.field_brush as isize)}
        WM_ERASEBKGND=>1,
        WM_DESTROY=>{let _=set_mcp(hwnd,false);PostQuitMessage(0);0}
        WM_NCDESTROY=>{let p=GetWindowLongPtrW(hwnd,GWLP_USERDATA)as *mut State;if !p.is_null(){let s=Box::from_raw(p);DeleteObject(s.font);DeleteObject(s.field_brush);SetWindowLongPtrW(hwnd,GWLP_USERDATA,0);}DefWindowProcW(hwnd,msg,w,l)}
        _=>DefWindowProcW(hwnd,msg,w,l)
    }
}}
pub(crate) fn run()->Result<()> {
    // SAFETY: native structures and NUL-terminated names remain live; this thread owns
    // the window/message loop and each API receives handles created by that loop.
    unsafe{
    SetProcessDpiAwarenessContext(-4isize as *mut std::ffi::c_void);
    InitCommonControlsEx(&INITCOMMONCONTROLSEX{dwSize:size_of::<INITCOMMONCONTROLSEX>()as u32,dwICC:ICC_TAB_CLASSES|ICC_LISTVIEW_CLASSES|ICC_PROGRESS_CLASS});
    let instance=GetModuleHandleW(std::ptr::null());let class=wide("ProjectMandyLauncher");
    let wc=WNDCLASSW{style:CS_HREDRAW|CS_VREDRAW,lpfnWndProc:Some(proc),hInstance:instance,hCursor:LoadCursorW(std::ptr::null_mut(),IDC_ARROW),lpszClassName:class.as_ptr(),..Default::default()};
    anyhow::ensure!(RegisterClassW(&wc)!=0,"Registering ProjectMandy launcher failed");
    let dpi=GetDpiForSystem().max(96);let mut rect=RECT{left:0,top:0,right:window_layout::MIN_WIDTH*dpi as i32/96,bottom:window_layout::MIN_HEIGHT*dpi as i32/96};AdjustWindowRectExForDpi(&mut rect,WS_OVERLAPPEDWINDOW,0,0,dpi);
    let hwnd=CreateWindowExW(0,class.as_ptr(),wide("ProjectMandy").as_ptr(),WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,CW_USEDEFAULT,CW_USEDEFAULT,rect.right-rect.left,rect.bottom-rect.top,std::ptr::null_mut(),std::ptr::null_mut(),instance,std::ptr::null());
    anyhow::ensure!(!hwnd.is_null(),"Creating ProjectMandy launcher failed");ShowWindow(hwnd,SW_SHOW);
    #[cfg(feature="launcher-control")]
    crate::control::start(hwnd as usize).map_err(anyhow::Error::msg)?;
    let mut msg=MSG::default();loop{let result=GetMessageW(&mut msg,std::ptr::null_mut(),0,0);if result==0{break;}anyhow::ensure!(result!=-1,"Launcher message loop failed");
        if !save_import::route(&msg)&&!save_sources::route(&msg)&&!creator_tools::route(&msg)&&IsDialogMessageW(hwnd,&msg)==0{TranslateMessage(&msg);DispatchMessageW(&msg);}}
    Ok(())
}}

#[cfg(test)]
mod portable_tests{
    use super::*;
    fn reply()->serde_json::Value{serde_json::json!({"schema":"ProjectMandy.PortablePreparation","version":1,"ok":true,
        "profile":"C:/invented/private/session.json","frontend":"C:/invented/ProjectMandy_Launcher.exe","cwd":"C:/invented/Data/app",
        "environment":{"PROJECTMANDY_BACKEND":"larp","PROJECTMANDY_LAUNCH_PROFILE":"C:/invented/private/session.json"}})}
    #[test]fn packaged_choices_are_visible_before_a_game_profile_exists(){
        let mut cfg=BTreeMap::new();portable_defaults(&mut cfg,&serde_json::json!({"launcher_settings":{"console":"series-x","character":"mandy","graphics":{"resolution":"2560x1440","frame_generation":"2x"},"performance":{"host_ram_floor_mb":768}}}));
        assert_eq!(cfg["graphics.resolution"],"2560x1440");assert_eq!(cfg["performance.host_ram_floor_mb"],"768");assert_eq!(cfg["console"],"2");assert_eq!(cfg["character"],"2");
    }
    #[test]fn saved_user_choices_win_over_packaged_defaults(){
        let mut cfg=BTreeMap::from([("graphics.resolution".into(),"1920x1080".into()),("character".into(),"1".into())]);portable_defaults(&mut cfg,&serde_json::json!({"launcher_settings":{"character":"mandy","graphics":{"resolution":"2560x1440"}}}));
        assert_eq!(cfg["graphics.resolution"],"1920x1080");assert_eq!(cfg["character"],"1");
    }
    #[test]fn prepared_receipt_does_not_require_an_existing_launcher_profile(){
        let prepared=portable_prepared(&reply()).unwrap();assert_eq!(prepared.profile,"C:/invented/private/session.json");
        assert_eq!(prepared.environment.get("PROJECTMANDY_BACKEND").map(String::as_str),Some("larp"));
    }
    #[test]fn preparation_failure_retains_the_actionable_error(){
        let value=serde_json::json!({"schema":"ProjectMandy.PortablePreparation","version":1,"ok":false,"error":"Choose the game folder"});
        assert!(portable_prepared(&value).err().unwrap().to_string().contains("Choose the game folder"));
    }
    #[test]fn invalid_reply_versions_paths_and_environment_are_rejected(){
        let mut value=reply();value["version"]=2.into();assert!(portable_prepared(&value).is_err());
        let mut value=reply();value["profile"]="relative.json".into();assert!(portable_prepared(&value).is_err());
        let mut value=reply();value["environment"]["bad=key"]="value".into();assert!(portable_prepared(&value).is_err());
        let mut value=reply();value["environment"]["bad"]=42.into();assert!(portable_prepared(&value).is_err());
    }
    #[test]fn a_typed_executable_is_normalized_to_its_folder(){
        let stamp=std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).unwrap().as_nanos();
        let directory=std::env::temp_dir().join(format!("projectmandy-folder-test-{stamp}"));std::fs::create_dir(&directory).unwrap();
        let executable=directory.join("game_scarlett_master.exe");std::fs::write(&executable,b"invented path fixture").unwrap();
        assert_eq!(portable_game(executable.to_string_lossy().into_owned()),directory.to_string_lossy());
        std::fs::remove_file(executable).unwrap();std::fs::remove_dir(directory).unwrap();
    }
}
