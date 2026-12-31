//! Native presentation of the shared option model; no game input or native calls.
use super::*;
pub(super) const BASIC:&[(i32,&str)]=&[(RES,"resolution"),(AI_TECH,"upscaler"),(DLSS,"upscaler_mode"),(FG,"frame_generation"),(GENERATOR,"frame_generator"),(FRAME_RATE,"frame_rate")];
const GROUPS:&[&str]=&["All groups","Display","Upscaling","Lighting & reflections","Shadows","Geometry & vegetation","Textures","Post-processing","HUD & camera","System"];
pub(super) const PAGES:&[&str]=&["Main","Graphics","Performance","Controls","Advanced"];
fn set_text(hwnd:HWND,id:i32,value:&str){unsafe{SetWindowTextW(GetDlgItem(hwnd,id),wide(value).as_ptr());}}
fn picks(hwnd:HWND,id:i32,items:&[&str],selected:usize){unsafe{let c=GetDlgItem(hwnd,id);SendMessageW(c,CB_RESETCONTENT,0,0);for s in items{SendMessageW(c,CB_ADDSTRING,0,wide(s).as_ptr()as isize);}SendMessageW(c,CB_SETCURSEL,selected,0);}}
fn check(hwnd:HWND,id:i32)->bool{unsafe{SendMessageW(GetDlgItem(hwnd,id),BM_GETCHECK,0,0)==1}}
fn help(hwnd:HWND,message:&str){set_text(hwnd,DETAILS,&message.replace("\r\n","\n").replace('\n',"\r\n"));}
fn option_help(hwnd:HWND,key:&str){if let Some(d)=settings_model::definition(key){help(hwnd,&format!("{}\n\n{}\n\nApplies on the next launch.\nIn-game change: {}\n\n{}",d.label,d.about,d.when,if d.experimental{"Experimental setting — visual effect may vary."}else{"Available runtime setting."}));}}
pub(super) fn controls(hwnd:HWND){unsafe{
    let s=Settings::load();if let Some(st)=state(hwnd){st.options=s.options.clone();st.last_saved_graphics=s.options.graphics.clone();}
    let tabs=add(hwnd,"SysTabControl32","",TABS,0,0,100,42,WS_TABSTOP|TCS_OWNERDRAWFIXED|TCS_FIXEDWIDTH);tab_strip::install(tabs);
    for(i,label)in PAGES.iter().enumerate(){let mut name=wide(label);let item=TCITEMW{mask:TCIF_TEXT,pszText:name.as_mut_ptr(),..Default::default()};SendMessageW(tabs,TCM_INSERTITEMW,i,(&item as *const TCITEMW)as isize);}
    add(hwnd,"STATIC","Graphics & performance preset",PRESET+1000,0,0,100,23,0);combo(hwnd,PRESET,0,0,100,presets::LABELS,0);
    let hardware=state(hwnd).map(|s|s.hardware.summary()).unwrap_or_default();add(hwnd,"STATIC",&hardware,HARDWARE_CARD,0,0,300,104,0);
    add(hwnd,"BUTTON","Auto-configure this PC",AUTO_CONFIG,0,0,300,36,WS_TABSTOP);
    for(label,id,items,selected)in[("Profile",CONSOLE,CONSOLES,s.console),("Output resolution",RES,RESOLUTIONS,s.res),("AI upscaler",AI_TECH,&["Keep saved"][..],0),("Upscaler mode",DLSS,UPSCALERS,s.dlss),("Frame generation",FG,GENERATION,s.fg),("Frame generator",GENERATOR,GENERATORS,s.generator),("Game frame-rate cap",FRAME_RATE,FRAME_RATES,s.frame_rate),("Input mode",INPUT,INPUTS,s.input),("Button prompts",PROMPTS,choices::PROMPTS,s.prompts),("CPU placement",CORES,CORE_CHOICES,0),("Texture lookup cache",TEXTURE_CACHE,CACHE_CHOICES,0),("Category",GROUP,GROUPS,0),("Selected setting value",CATALOG_VALUE,&["Keep saved"][..],0),("Runtime",BACKEND,BACKENDS,s.backend),("Character (legacy)",CHARACTER,CHARACTERS,s.character)]{
        add(hwnd,"STATIC",if id==CHARACTER{"Lucia appearance"}else{label},id+1000,0,0,100,23,0);combo(hwnd,id,0,0,100,items,selected);
    }
    for(label,id,value)in[(if portable_root().is_some(){"Game folder"}else{"Game folder / executable (optional override)"},GAME,s.game),("Source profile",PROFILE,s.profile),("Launch helper",HELPER,s.helper),("Python executable (optional)",PYTHON,s.python),("Stream memory limit (MB)",STREAM_MB,String::new()),("VRAM limit (MB)",CARD_MB,String::new()),("Free RAM reserve, MB",RAM_MB,String::new()),("Search settings",SEARCH,String::new())]{
        add(hwnd,"STATIC",label,id+1000,0,0,100,23,0);add(hwnd,"EDIT",&value,id,0,0,100,27,WS_BORDER|WS_TABSTOP|ES_AUTOHSCROLL as u32|if [STREAM_MB,CARD_MB,RAM_MB].contains(&id){ES_NUMBER as u32}else{0});
        if [GAME,PROFILE,HELPER].contains(&id){add(hwnd,"BUTTON","Browse",id+200,0,0,74,27,WS_TABSTOP);}
    }
    add(hwnd,"BUTTON","Keep selected model",CHARACTER_REDIRECT,0,0,200,28,WS_TABSTOP|BS_AUTOCHECKBOX as u32);SendMessageW(GetDlgItem(hwnd,CHARACTER_REDIRECT),BM_SETCHECK,usize::from(s.character_redirect),0);
    let list=add(hwnd,"SysListView32","",CATALOG,0,0,100,120,WS_TABSTOP|WS_BORDER|LVS_REPORT|LVS_SINGLESEL|LVS_SHOWSELALWAYS|LVS_OWNERDRAWFIXED);
    SendMessageW(list,LVM_SETEXTENDEDLISTVIEWSTYLE,0,(LVS_EX_FULLROWSELECT|LVS_EX_DOUBLEBUFFER)as isize);
    for(message,color)in[(LVM_SETBKCOLOR,0x32232b),(LVM_SETTEXTBKCOLOR,0x32232b),(LVM_SETTEXTCOLOR,0xeee5ef)]{SendMessageW(list,message,0,color);}
    for(i,label)in ["Setting","Value","Status"].iter().enumerate(){let mut name=wide(label);let column=LVCOLUMNW{mask:LVCF_TEXT|LVCF_WIDTH,cx:160,pszText:name.as_mut_ptr(),..Default::default()};SendMessageW(list,LVM_INSERTCOLUMNW,i,(&column as *const LVCOLUMNW)as isize);}
    control_paint::header_insets(list);
    add(hwnd,"BUTTON","Show experimental settings (*)",UNTESTED,0,0,300,28,WS_TABSTOP|BS_AUTOCHECKBOX as u32);SendMessageW(GetDlgItem(hwnd,UNTESTED),BM_SETCHECK,1,0);
    add(hwnd,"BUTTON","Prepare pipelines before play (same game window)",PRELOAD,0,0,400,28,WS_TABSTOP|BS_AUTOCHECKBOX as u32);SendMessageW(GetDlgItem(hwnd,PRELOAD),BM_SETCHECK,usize::from(s.preload),0);
    add(hwnd,"STATIC","Changes save automatically and apply on the next launch.",156,0,0,400,35,0);
    for(id,label)in[(SAVE,"Save"),(WARM,"Preload"),(PLAY,"Launch")]{add(hwnd,"BUTTON",label,id,0,0,120,36,WS_TABSTOP|if id==PLAY{BS_DEFPUSHBUTTON as u32}else{0});}
    add(hwnd,"BUTTON","Import saves / SaveGarage...",IMPORT_SAVE,0,0,300,34,WS_TABSTOP);
    add(hwnd,"BUTTON","GTAMCP  |  Allow local agents to control the game",GTAMCP,0,0,400,30,WS_TABSTOP|BS_AUTOCHECKBOX as u32);
    add(hwnd,"BUTTON","Creator tools...",CREATOR_TOOLS,0,0,300,36,WS_TABSTOP);
    add(hwnd,"STATIC","Settings loaded",STATUS,0,0,300,55,0);
    let progress=add(hwnd,"msctls_progress32","Preparation progress",PREPARATION_BAR,0,0,300,12,PBS_SMOOTH);
    SetWindowTheme(progress,wide("").as_ptr(),wide("").as_ptr());
    add(hwnd,"STATIC","No preparation running",PREPARATION_FOOTER,0,0,300,18,0);
    add(hwnd,"EDIT","Select a setting to see its effect here.",DETAILS,0,0,300,250,ES_MULTILINE as u32|ES_READONLY as u32|WS_VSCROLL|WS_TABSTOP);
    log_panel::controls(hwnd);
    refresh(hwnd);refresh_catalog(hwnd);show_page(hwnd);resize(hwnd);if let Some(s)=state(hwnd){s.updating_controls=false;}
}}
fn value_label(key:&str,value:&str,options:&settings_model::Options,h:&hardware::Hardware)->String{
    if value=="default"{return saved_config::default_label(key,h);}
    if key=="upscaler_mode"&&value=="native"{return if options.effective("upscaler")=="dlss"||(options.effective("upscaler")=="default"&&h.rtx()){"DLAA (native)"}else{"Native"}.into();}
    saved_config::display(key,value)
}
pub(super) fn refresh(hwnd:HWND){
    let (options,hardware,was_updating)=unsafe{state(hwnd).map(|s|{let previous=s.updating_controls;s.updating_controls=true;(s.options.clone(),s.hardware.clone(),previous)}).unwrap_or_default()};let larp=selection(hwnd,BACKEND)==1;
    if larp{for(id,key)in BASIC{if let Some(d)=settings_model::definition(key){let mut labels=vec![value_label(key,"default",&options,&hardware)];labels.extend(d.choices.iter().map(|v|value_label(key,v,&options,&hardware)));let labels:Vec<_>=labels.iter().map(String::as_str).collect();let value=options.effective(key);let selected=d.choices.iter().position(|x|*x==value).map(|i|i+1).unwrap_or(0);picks(hwnd,*id,&labels,selected);}}}
    else if unsafe{state(hwnd).is_some_and(|s|s.backend_seen!=0)}{let saved=Settings::load();for(id,items,selected)in[(RES,RESOLUTIONS,saved.res),(DLSS,UPSCALERS,saved.dlss),(FG,GENERATION,saved.fg),(GENERATOR,GENERATORS,saved.generator),(FRAME_RATE,FRAME_RATES,saved.frame_rate)]{picks(hwnd,id,items,if selected<items.len(){selected}else{0});}}
    for(id,key)in[(STREAM_MB,"stream_budget_mb"),(CARD_MB,"card_budget_mb"),(RAM_MB,"host_ram_floor_mb")]{set_text(hwnd,id,options.performance.get(key).map(String::as_str).unwrap_or(""));unsafe{SendMessageW(GetDlgItem(hwnd,id),EM_SETCUEBANNER,0,wide("Automatic").as_ptr()as isize);}}
    let core=options.performance.get("cores").map(String::as_str).unwrap_or("");let cache=options.performance.get("texture_at_cache").map(String::as_str).unwrap_or("");
    picks(hwnd,CORES,CORE_CHOICES,["","fast","title","free"].iter().position(|s|*s==core).unwrap_or(0));picks(hwnd,TEXTURE_CACHE,CACHE_CHOICES,["","off","on"].iter().position(|s|*s==cache).unwrap_or(0));
    unsafe{if let Some(s)=state(hwnd){s.backend_seen=usize::from(larp);s.updating_controls=was_updating;}}
}
pub(super) fn refresh_catalog(hwnd:HWND){
    let indices=settings_model::filtered(&text(hwnd,SEARCH),&text(hwnd,GROUP),check(hwnd,UNTESTED));
    let old=unsafe{state(hwnd).and_then(|s|s.catalog_selected)};
    let selected=old.and_then(|wanted|indices.iter().position(|i|*i==wanted)).unwrap_or(0);
    unsafe{
        let (options,hardware,last_saved)=state(hwnd).map(|s|(s.options.clone(),s.hardware.clone(),s.last_saved_graphics.clone())).unwrap_or_default();
        if let Some(s)=state(hwnd){s.catalog_updating=true;}
        let list=GetDlgItem(hwnd,CATALOG);SendMessageW(list,WM_SETREDRAW,0,0);SendMessageW(list,LVM_DELETEALLITEMS,0,0);
        for(row,index)in indices.iter().enumerate(){let d=&graphics_catalog::SETTINGS[*index];let name=if d.experimental{format!("{}  *",d.label)}else{d.label.into()};let mut name=wide(&name);let item=LVITEMW{mask:LVIF_TEXT,iItem:row as i32,pszText:name.as_mut_ptr(),..Default::default()};SendMessageW(list,LVM_INSERTITEMW,0,(&item as *const LVITEMW)as isize);
            let shown=value_label(d.key,options.effective(d.key),&options,&hardware);let status=if options.graphics.get(d.key)!=last_saved.get(d.key){"Unsaved"}else if options.graphics.contains_key(d.key){"Saved"}else if options.saved_graphics.get(d.key).is_some_and(|v|v!="default"){"Game config"}else{"Default"};
            for(column,value)in [(1,shown.as_str()),(2,status)]{let mut value=wide(value);let item=LVITEMW{iSubItem:column,pszText:value.as_mut_ptr(),..Default::default()};SendMessageW(list,LVM_SETITEMTEXTW,row,(&item as *const LVITEMW)as isize);}
        }
        if !indices.is_empty(){let item=LVITEMW{stateMask:LVIS_SELECTED|LVIS_FOCUSED,state:LVIS_SELECTED|LVIS_FOCUSED,..Default::default()};SendMessageW(list,LVM_SETITEMSTATE,selected,(&item as *const LVITEMW)as isize);SendMessageW(list,LVM_ENSUREVISIBLE,selected,0);}
        if let Some(s)=state(hwnd){s.catalog_selected=indices.get(selected).copied();s.catalog_indices=indices;s.catalog_updating=false;}
        SendMessageW(list,WM_SETREDRAW,1,0);InvalidateRect(list,std::ptr::null(),1);
    }
    refresh_value(hwnd);
}
fn refresh_value(hwnd:HWND){
    let Some((at,options,hardware))=(unsafe{state(hwnd).and_then(|s|s.catalog_selected.map(|i|(i,s.options.clone(),s.hardware.clone())))})else{picks(hwnd,CATALOG_VALUE,&["No matching settings"],0);return;};
    let d=&graphics_catalog::SETTINGS[at];let mut items=vec![value_label(d.key,"default",&options,&hardware)];items.extend(d.choices.iter().map(|v|value_label(d.key,v,&options,&hardware)));let labels:Vec<_>=items.iter().map(String::as_str).collect();
    let at=d.choices.iter().position(|x|*x==options.effective(d.key)).map(|i|i+1).unwrap_or(0);picks(hwnd,CATALOG_VALUE,&labels,at);option_help(hwnd,d.key);
}
pub(super) fn apply_preset(hwnd:HWND,index:usize)->Result<()>{
    if index==0{return Ok(());}let (mut options,h)=unsafe{state(hwnd).map(|s|(s.options.clone(),s.hardware.clone())).unwrap_or_default()};let console=presets::apply(index,&h,&mut options).map_err(anyhow::Error::msg)?;
    unsafe{if let Some(s)=state(hwnd){s.options=options;}SendMessageW(GetDlgItem(hwnd,CONSOLE),CB_SETCURSEL,console,0);SendMessageW(GetDlgItem(hwnd,PRESET),CB_SETCURSEL,index,0);}
    refresh(hwnd);refresh_catalog(hwnd);help(hwnd,"Recommended setup applied\n\nGraphics follow the selected hardware profile. Performance uses fast cores, runtime-managed memory budgets, a 768 MB free-RAM reserve, and the stable texture lookup path.\n\nAll settings remain editable. Character and controls are retained. Optional features are validated at launch.");mark_dirty(hwnd);Ok(())
}
pub(super) fn validate(hwnd:HWND)->Result<()>{
    if selection(hwnd,BACKEND)!=1{return Ok(());}
    let mut options=unsafe{state(hwnd).map(|s|s.options.clone()).unwrap_or_default()};
    for(id,key)in[(STREAM_MB,"stream_budget_mb"),(CARD_MB,"card_budget_mb"),(RAM_MB,"host_ram_floor_mb")]{options.set_performance(key,&text(hwnd,id)).map_err(anyhow::Error::msg)?;}
    options.set_performance("cores",["","fast","title","free"].get(selection(hwnd,CORES)).copied().unwrap_or("")).map_err(anyhow::Error::msg)?;
    options.set_performance("texture_at_cache",["","off","on"].get(selection(hwnd,TEXTURE_CACHE)).copied().unwrap_or("")).map_err(anyhow::Error::msg)?;
    unsafe{if let Some(s)=state(hwnd){s.options=options;}}Ok(())
}
pub(super) fn command(hwnd:HWND,id:i32,notification:u32)->bool{
    if id==AUTO_CONFIG{if let Err(e)=apply_preset(hwnd,1){status(hwnd,&format!("Setup not applied: {e}"));}return true;}
    if id==PRESET&&notification==CBN_SELCHANGE{if let Err(e)=apply_preset(hwnd,selection(hwnd,PRESET)){status(hwnd,&format!("Preset not applied: {e}"));}return true;}
    if id==SEARCH&&notification==EN_CHANGE{refresh_catalog(hwnd);return true;}
    if id==UNTESTED||(id==GROUP&&notification==CBN_SELCHANGE){refresh_catalog(hwnd);show_page(hwnd);return true;}
    if selection(hwnd,BACKEND)==1&&notification==CBN_SELCHANGE{
        let key=if id==CATALOG_VALUE{unsafe{state(hwnd).and_then(|s|s.catalog_selected.map(|i|graphics_catalog::SETTINGS[i].key))}}else{BASIC.iter().find(|(i,_)|*i==id).map(|(_,k)|*k)};
        if let Some(key)=key{if let Some(d)=settings_model::definition(key){let pick=selection(hwnd,id);let value=if pick==0{"default"}else{d.choices.get(pick-1).copied().unwrap_or("")};unsafe{if let Some(s)=state(hwnd){let _=s.options.set_graphic(key,value);}}unsafe{SendMessageW(GetDlgItem(hwnd,PRESET),CB_SETCURSEL,0,0);}refresh(hwnd);refresh_catalog(hwnd);option_help(hwnd,key);mark_dirty(hwnd);return true;}}
    }
    if [STREAM_MB,CARD_MB,RAM_MB,CORES,TEXTURE_CACHE].contains(&id){if notification==CBN_SELCHANGE{mark_dirty(hwnd);}help(hwnd,"Performance choices apply on the next launch.\n\nStream and VRAM budgets are lower-only caps; blank keeps the saved limit. CPU placement changes scheduling. Texture lookup caching is experimental and off by default.\n\nThe RAM reserve protects free physical memory; zero disables that gate.");}
    false
}
pub(super) fn notify(hwnd:HWND,l:LPARAM)->bool{unsafe{
    let header=&*(l as *const NMHDR);
    if header.idFrom==TABS as usize&&header.code==TCN_SELCHANGE{let page=SendMessageW(header.hwndFrom,TCM_GETCURSEL,0,0);if page>=0&&(page as usize)<PAGES.len(){if let Some(s)=state(hwnd){s.page=page as usize;}show_page(hwnd);}return true;}
    if header.idFrom==CATALOG as usize&&header.code==LVN_ITEMCHANGED{
        if state(hwnd).is_some_and(|s|s.catalog_updating){return true;}
        let item=&*(l as *const NMLISTVIEW);if item.iItem>=0&&item.uChanged&LVIF_STATE!=0&&item.uNewState&LVIS_SELECTED!=0&&item.uOldState&LVIS_SELECTED==0{if let Some(s)=state(hwnd){s.catalog_selected=s.catalog_indices.get(item.iItem as usize).copied();}refresh_value(hwnd);}return true;
    }false
}}
pub(super) fn show_page(hwnd:HWND){
    let page=unsafe{state(hwnd).map_or(0,|s|s.page)};let legacy=selection(hwnd,BACKEND)==0;let portable=portable_root().is_some();
    let groups:[&[i32];5]=[
        &[PRESET,CONSOLE,RES,DLSS,FG,AI_TECH,CHARACTER,IMPORT_SAVE],
        &[SEARCH,GROUP,CATALOG,CATALOG_VALUE,UNTESTED],
        &[STREAM_MB,CARD_MB,RAM_MB,CORES,TEXTURE_CACHE],
        &[INPUT,PROMPTS],
        &[BACKEND,GAME,PROFILE,HELPER,PYTHON,CREATOR_TOOLS,GTAMCP],
    ];
    unsafe{
        for(i,ids)in groups.iter().enumerate(){for id in *ids{let visible=if *id==GTAMCP{portable&&page==4}else if portable&&*id==GAME{page==0}else if portable&&[BACKEND,PROFILE,HELPER,PYTHON].contains(id){false}else{i==page&&(*id!=AI_TECH||!legacy)};ShowWindow(GetDlgItem(hwnd,*id),if visible{SW_SHOW}else{SW_HIDE});ShowWindow(GetDlgItem(hwnd,*id+1000),if visible{SW_SHOW}else{SW_HIDE});}}
        for id in[HARDWARE_CARD,AUTO_CONFIG]{ShowWindow(GetDlgItem(hwnd,id),if page==0||page==2{SW_SHOW}else{SW_HIDE});}EnableWindow(GetDlgItem(hwnd,AUTO_CONFIG),i32::from(!legacy&&state(hwnd).is_some_and(|s|!s.busy&&!s.hardware.gpu.is_empty())));
        for id in[GAME+200,PROFILE+200,HELPER+200]{let visible=if portable{id==GAME+200&&page==0}else{page==4};ShowWindow(GetDlgItem(hwnd,id),if visible{SW_SHOW}else{SW_HIDE});}
        for id in[GENERATOR,FRAME_RATE,GENERATOR+1000,FRAME_RATE+1000,CHARACTER_REDIRECT]{ShowWindow(GetDlgItem(hwnd,id),SW_HIDE);}
        SendMessageW(GetDlgItem(hwnd,TABS),TCM_SETCURSEL,page,0);
        let idle=state(hwnd).is_none_or(|s|!s.busy);
        for id in[CREATOR_TOOLS,IMPORT_SAVE,PRESET,GAME,PROFILE,HELPER,PYTHON,BACKEND,CONSOLE,RES,DLSS,FG,GENERATOR,FRAME_RATE,AI_TECH,INPUT,PROMPTS,STREAM_MB,CARD_MB,RAM_MB,CORES,TEXTURE_CACHE,SEARCH,GROUP,CATALOG,CATALOG_VALUE,UNTESTED,CHARACTER,CHARACTER_REDIRECT,PRELOAD,GAME+200,PROFILE+200,HELPER+200]{EnableWindow(GetDlgItem(hwnd,id),i32::from(idle));}
        if legacy{for id in[IMPORT_SAVE,PRESET,SEARCH,GROUP,CATALOG,CATALOG_VALUE,UNTESTED,STREAM_MB,CARD_MB,RAM_MB,CORES,TEXTURE_CACHE]{EnableWindow(GetDlgItem(hwnd,id),0);}}
        InvalidateRect(GetDlgItem(hwnd,TABS),std::ptr::null(),1);
    }
    match page{
        0=>help(hwnd,if portable{"1. Choose your installed game folder.\n2. Pick your graphics and character settings, or use Auto-configure this PC.\n3. Click Preload or Launch.\n\nPreparation keeps the same game window open. Compatible caches are reused; the game is not restarted after preparation. No profile, Python or helper setup is needed.\n\nSettings save automatically. Vicki remains experimental."}else{"Start with Auto-configure this PC beside your hardware. It applies graphics and performance settings together.\n\nUse the preset selector for other starting points, then edit any setting. Changes save automatically for your next launch.\n\nPreload and launch remain below every page. Vicki remains experimental."}),
        1=>{refresh_catalog(hwnd);},
        2=>help(hwnd,"Performance\n\nMemory budgets are lower-only caps. Blank keeps the saved/runtime choice. CPU placement changes scheduling.\n\nTexture lookup caching is experimental and off by default. Free RAM reserve protects physical memory; zero disables that gate."),
        3=>help(hwnd,"Input mode controls keyboard, mouse and controller handling. Button prompts choose the displayed symbols.\n\nF3: performance\nF4: trainer\nF10: runtime settings"),
        _=>help(hwnd,if portable{"Portable application\n\nKeep ProjectMandy_Launcher.exe beside its Data folder. Choose the game folder on Main; the app manages private session files and caches automatically.\n\nCreator tools runs a bundled, game-free SDK sample and opens local guides. It does not install packages or change the game.\n\nYour installation and generated catalogs are kept outside the distributed application payload."}else{"Advanced setup\n\nThe prepared source profile supplies runtime, cache and save locations. Profile on Main selects Series X or Series S.\n\nOrdinary launches do not require editing these paths.\n\nCreator tools runs a bundled, game-free SDK sample and opens local guides. It does not install packages or change the game."}),
    }
    resize(hwnd);
}
pub(super) fn resize(hwnd:HWND){unsafe{
    let mut client=RECT::default();GetClientRect(hwnd,&mut client);let dpi=super::window_dpi(hwnd);let l=window_layout::Layout::new(client.right*96/dpi,client.bottom*96/dpi);
    let place=|id:i32,r:window_layout::Rect|{MoveWindow(GetDlgItem(hwnd,id),r.x*dpi/96,r.y*dpi/96,r.w*dpi/96,r.h*dpi/96,1);};
    place(TABS,l.tabs());let width=(l.left_width-12)*dpi/96/5;SendMessageW(GetDlgItem(hwnd,TABS),TCM_SETITEMSIZE,0,((38*dpi/96)<<16|width)as isize);
    let portable=portable_root().is_some();
    for(id,right,y)in[(CONSOLE,false,170),(RES,true,170),(AI_TECH,false,244),(DLSS,true,244),(FG,false,318),(CHARACTER,true,318),(GENERATOR,false,318),(FRAME_RATE,true,318),(INPUT,false,96),(PROMPTS,true,96),(STREAM_MB,false,96),(CARD_MB,true,96),(CORES,false,170),(RAM_MB,true,170),(TEXTURE_CACHE,false,244),(SEARCH,false,96),(GROUP,true,96)]{
        let y=y+if portable&&[CONSOLE,RES,AI_TECH,DLSS,FG,CHARACTER].contains(&id){74}else{0};
        let r=l.field(right,y);place(id+1000,window_layout::Rect{h:23,..r});place(id,window_layout::Rect{y:y+26,h:if [STREAM_MB,CARD_MB,RAM_MB,SEARCH].contains(&id){27}else{240},..r});
    }
    let preset_y=if portable{170}else{96};let preset=l.full(preset_y,23);place(PRESET+1000,preset);place(PRESET,window_layout::Rect{y:preset_y+26,h:240,..preset});let info=l.info;place(HARDWARE_CARD,window_layout::Rect{x:info.x+16,y:info.y-140,w:info.w-32,h:96});place(AUTO_CONFIG,window_layout::Rect{x:info.x+16,y:info.y-36,w:info.w-32,h:36});
    place(CATALOG,l.graphics_list());let usable=(l.left_width-24)*dpi/96;let list=GetDlgItem(hwnd,CATALOG);for(i,width)in[(0,usable*48/100),(1,usable*26/100),(2,usable*26/100)]{SendMessageW(list,LVM_SETCOLUMNWIDTH,i,width as isize);}
    for(id,y)in[(CATALOG_VALUE,l.footer-84),(BACKEND,96),(GAME,170),(PROFILE,244),(HELPER,318),(PYTHON,392)]{
        let y=if portable&&id==GAME{96}else{y};
        let r=l.full(y,23);place(id+1000,r);let field=window_layout::Rect{y:y+26,h:if [GAME,PROFILE,HELPER,PYTHON].contains(&id){27}else{280},..r};
        if [GAME,PROFILE,HELPER].contains(&id){place(id,window_layout::Rect{w:r.w-86,..field});place(id+200,window_layout::Rect{x:r.x+r.w-74,w:74,h:27,..field});}else{place(id,field);}
    }
    let inset=|r:window_layout::Rect|window_layout::Rect{x:r.x+control_paint::TEXT_PAD,w:r.w-2*control_paint::TEXT_PAD,..r};
    place(UNTESTED,inset(l.full(l.footer-120,28)));place(CHARACTER_REDIRECT,inset(l.full(392,28)));
    place(IMPORT_SAVE,l.full(l.footer-42,34));
    place(GTAMCP,inset(l.full(150,32)));
    place(CREATOR_TOOLS,l.full(if portable{96}else{466},36));
    place(PRELOAD,inset(l.full(l.footer,28)));place(156,l.full(l.footer+36,45));
    for(i,id)in[SAVE,WARM,PLAY].iter().enumerate(){place(*id,l.button(i as i32));}
    let info=l.info;let p=preparation_progress::panel(info.x,info.y,info.w,info.h);
    let logs=window_layout::log_pane(p.details.x,p.details.y,p.details.w,p.details.h);
    for(id,r)in[(STATUS,p.status),(PREPARATION_BAR,p.bar),(PREPARATION_FOOTER,p.footer)]{place(id,window_layout::Rect{x:r.x,y:r.y,w:r.w,h:r.h});}
    for(id,r)in[(DETAILS,logs.details),(log_panel::LABEL,logs.label),(log_panel::VIEW,logs.view),(log_panel::COPY,logs.buttons[0]),(log_panel::EXPORT,logs.buttons[1]),(log_panel::FOLDER,logs.buttons[2])]{place(id,r);}
    control_paint::edit_insets(hwnd);
    InvalidateRect(hwnd,std::ptr::null(),1);
}}
