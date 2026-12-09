//! Inspect and capture only this launcher's client area through its private API.
//! No desktop capture, foreign windows, input injection or caller-chosen paths.
use super::*;
#[link(name="user32")]
unsafe extern "system"{fn PrintWindow(hwnd:HWND,dc:HDC,flags:u32)->i32;}

pub(super) fn inspect(hwnd:HWND)->serde_json::Value {unsafe{
    let mut client=RECT::default();GetClientRect(hwnd,&mut client);
    let fields=[(AUTO_CONFIG,"auto_configure"),(PRESET,"preset"),(HARDWARE_CARD,"hardware"),(CONSOLE,"profile"),(RES,"resolution"),(AI_TECH,"upscaler"),(DLSS,"upscaler_mode"),(FG,"frame_generation"),(CHARACTER,"character"),(CATALOG,"graphics_table"),(CATALOG_VALUE,"graphics_value"),(STREAM_MB,"stream_budget"),(CARD_MB,"vram_budget"),(CORES,"cpu"),(RAM_MB,"ram_reserve"),(TEXTURE_CACHE,"texture_cache"),(INPUT,"input"),(PROMPTS,"prompts"),(PROFILE,"source_profile"),(PRELOAD,"preload"),(PLAY,"launch"),(STATUS,"status"),(DETAILS,"details")];
    let fields:Vec<_>=fields.into_iter().map(|(id,name)|{
        let control=GetDlgItem(hwnd,id);let mut rect=RECT::default();GetWindowRect(control,&mut rect);MapWindowPoints(std::ptr::null_mut(),hwnd,(&mut rect as *mut RECT).cast(),2);
        serde_json::json!({"name":name,"visible":IsWindowVisible(control)!=0,"rect":[rect.left,rect.top,rect.right,rect.bottom],"text":text(hwnd,id)})
    }).collect();
    let mut details_format=RECT::default();SendMessageW(GetDlgItem(hwnd,DETAILS),EM_GETRECT,0,(&mut details_format as *mut RECT)as isize);
    let edit_margins=SendMessageW(GetDlgItem(hwnd,SEARCH),EM_GETMARGINS,0,0);
    let (page,unsaved,hardware)=state(hwnd).map(|s|(s.page,s.dirty,s.hardware.clone())).unwrap_or_default();let tabs=GetDlgItem(hwnd,TABS);let mut class=[0u16;64];GetClassNameW(tabs,class.as_mut_ptr(),64);
    serde_json::json!({"ok":true,"page":panels::PAGES[page],"tabs":panels::PAGES,"tab_class":String::from_utf16_lossy(&class).trim_end_matches('\0'),"tab_count":SendMessageW(tabs,TCM_GETITEMCOUNT,0,0),"graphics_rows":SendMessageW(GetDlgItem(hwnd,CATALOG),LVM_GETITEMCOUNT,0,0),"unsaved":unsaved,"hardware":{"gpu":hardware.gpu,"vendor":hardware.vendor,"vram_mb":hardware.vram_mb,"ram_mb":hardware.ram_mb,"cpu_threads":hardware.threads,"source":"DXGI high-performance hardware adapter order; runtime validates D3D12 support"},"content_padding_logical":control_paint::TEXT_PAD,"details_format_rect":[details_format.left,details_format.top,details_format.right,details_format.bottom],"edit_margins":[edit_margins&0xffff,(edit_margins>>16)&0xffff],"client":[client.right,client.bottom],"dpi":window_dpi(hwnd),"fields":fields})
}}

pub(super) fn capture(hwnd:HWND)->Result<serde_json::Value>{unsafe{
    let mut rect=RECT::default();GetClientRect(hwnd,&mut rect);
    anyhow::ensure!((1..=8192).contains(&rect.right)&&(1..=8192).contains(&rect.bottom),"Invalid launcher capture dimensions");
    let screen=GetDC(hwnd);anyhow::ensure!(!screen.is_null(),"Launcher DC unavailable");
    let dc=CreateCompatibleDC(screen);let bitmap=CreateCompatibleBitmap(screen,rect.right,rect.bottom);ReleaseDC(hwnd,screen);
    if dc.is_null()||bitmap.is_null(){if !dc.is_null(){DeleteDC(dc);}if !bitmap.is_null(){DeleteObject(bitmap);}anyhow::bail!("Launcher capture allocation failed");}
    let old=SelectObject(dc,bitmap);
    // PW_CLIENTONLY preserves the client origin for owned child controls.
    let printed=PrintWindow(hwnd,dc,1);
    SelectObject(dc,old);
    let mut info=BITMAPINFO{bmiHeader:BITMAPINFOHEADER{biSize:size_of::<BITMAPINFOHEADER>()as u32,biWidth:rect.right,biHeight:-rect.bottom,biPlanes:1,biBitCount:32,biCompression:BI_RGB,..Default::default()},..Default::default()};
    let mut pixels=vec![0u8;rect.right as usize*rect.bottom as usize*4];
    let lines=GetDIBits(dc,bitmap,0,rect.bottom as u32,pixels.as_mut_ptr().cast(),&mut info,DIB_RGB_COLORS);DeleteObject(bitmap);DeleteDC(dc);
    anyhow::ensure!(printed!=0,"Launcher refused client capture");
    anyhow::ensure!(lines==rect.bottom,"Incomplete launcher capture");
    let directory=home()?.join("launcher-captures");std::fs::create_dir_all(&directory)?;
    let stamp=std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH)?.as_nanos();let path=directory.join(format!("launcher-{stamp}.bmp"));
    let mut bytes=Vec::with_capacity(54+pixels.len());bytes.extend_from_slice(b"BM");bytes.extend_from_slice(&(54u32+pixels.len()as u32).to_le_bytes());bytes.extend_from_slice(&[0;4]);bytes.extend_from_slice(&54u32.to_le_bytes());
    bytes.extend_from_slice(&40u32.to_le_bytes());bytes.extend_from_slice(&rect.right.to_le_bytes());bytes.extend_from_slice(&(-rect.bottom).to_le_bytes());bytes.extend_from_slice(&1u16.to_le_bytes());bytes.extend_from_slice(&32u16.to_le_bytes());bytes.extend_from_slice(&[0;24]);bytes.extend_from_slice(&pixels);
    std::fs::write(&path,bytes)?;Ok(serde_json::json!({"ok":true,"path":path,"width":rect.right,"height":rect.bottom,"scope":"owned launcher client only"}))
}}
