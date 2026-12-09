//! Flat painting for the real native tab control; native keyboard and selection
//! behavior remain with comctl32. Never paint its default white page frame.
use super::*;
type Callback=Option<unsafe extern "system" fn(HWND,u32,WPARAM,LPARAM,usize,usize)->LRESULT>;
#[link(name="comctl32")]
unsafe extern "system"{
    fn SetWindowSubclass(hwnd:HWND,callback:Callback,id:usize,data:usize)->i32;
    fn RemoveWindowSubclass(hwnd:HWND,callback:Callback,id:usize)->i32;
    fn DefSubclassProc(hwnd:HWND,message:u32,w:WPARAM,l:LPARAM)->LRESULT;
}
pub(super) fn install(tabs:HWND){unsafe{SetWindowSubclass(tabs,Some(proc),1,0);}}
fn paint(tabs:HWND,dc:HDC){unsafe{
    let mut client=RECT::default();GetClientRect(tabs,&mut client);let brush=CreateSolidBrush(0x21151b);FillRect(dc,&client,brush);DeleteObject(brush);
    let selected=SendMessageW(tabs,TCM_GETCURSEL,0,0);let parent=GetParent(tabs);
    let saved=SaveDC(dc);if let Some(s)=state(parent){SelectObject(dc,s.font);}SetBkMode(dc,TRANSPARENT as i32);
    for(i,label)in panels::PAGES.iter().enumerate(){let mut rect=RECT::default();SendMessageW(tabs,TCM_GETITEMRECT,i,(&mut rect as *mut RECT)as isize);let active=i as isize==selected;
        let brush=CreateSolidBrush(if active{0x503345}else{0x32232b});FillRect(dc,&rect,brush);DeleteObject(brush);SetTextColor(dc,if active{0x00ffffa0}else{0x00e9e0e6});
        let mut text_rect=rect;DrawTextW(dc,wide(label).as_ptr(),-1,&mut text_rect,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
        if active{let underline=CreateSolidBrush(0x00ffffa0);let rect=RECT{top:rect.bottom-3*window_dpi(parent)/96,..rect};FillRect(dc,&rect,underline);DeleteObject(underline);}
    }RestoreDC(dc,saved);
}}
unsafe extern "system" fn proc(hwnd:HWND,message:u32,w:WPARAM,l:LPARAM,_id:usize,_data:usize)->LRESULT{unsafe{
    match message{
        WM_PAINT=>{let mut p=PAINTSTRUCT::default();let dc=BeginPaint(hwnd,&mut p);paint(hwnd,dc);EndPaint(hwnd,&p);0},
        WM_PRINTCLIENT=>{paint(hwnd,w as HDC);0},
        WM_ERASEBKGND=>1,
        WM_NCDESTROY=>{RemoveWindowSubclass(hwnd,Some(proc),1);DefSubclassProc(hwnd,message,w,l)},
        _=>DefSubclassProc(hwnd,message,w,l),
    }
}}
