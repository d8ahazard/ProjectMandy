//! Shared DPI-scaled content insets; captions and stored choice values stay intact.
use super::*;
use windows_sys::Win32::UI::Input::KeyboardAndMouse::{GetFocus,IsWindowEnabled,TrackMouseEvent,TRACKMOUSEEVENT,TME_LEAVE};
pub(super) const TEXT_PAD:i32=8;
pub(super) fn draw(hwnd:HWND,l:LPARAM)->bool{unsafe{
    let item=&*(l as *const DRAWITEMSTRUCT);
    if ![ODT_STATIC,ODT_COMBOBOX,ODT_LISTVIEW].contains(&item.CtlType){return false;}
    let dc=item.hDC;let saved=SaveDC(dc);let pad=TEXT_PAD*window_dpi(hwnd)/96;
    if let Some(s)=state(hwnd){SelectObject(dc,s.font);}SetBkMode(dc,TRANSPARENT as i32);
    let selected=item.itemState&ODS_SELECTED!=0;let color=if selected{0x503345}else{0x32232b};let brush=CreateSolidBrush(color);FillRect(dc,&item.rcItem,brush);DeleteObject(brush);
    SetTextColor(dc,if item.itemState&ODS_DISABLED!=0{0x009e919e}else if selected{0x00ffffa0}else{0x00eee5ef});
    let mut rect=item.rcItem;rect.left+=pad;rect.right-=pad;
    match item.CtlType{
        ODT_STATIC=>{let value=text(hwnd,item.CtlID as i32);let flags=if [STATUS,HARDWARE_CARD,156].contains(&(item.CtlID as i32)){rect.top+=pad;rect.bottom-=pad;DT_LEFT|DT_WORDBREAK|DT_END_ELLIPSIS}else{DT_LEFT|DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS};DrawTextW(dc,wide(&value).as_ptr(),-1,&mut rect,flags);},
        ODT_COMBOBOX=>{if item.itemID!=u32::MAX{let len=SendMessageW(item.hwndItem,CB_GETLBTEXTLEN,item.itemID as usize,0);if (0..32768).contains(&len){let mut value=vec![0u16;len as usize+1];SendMessageW(item.hwndItem,CB_GETLBTEXT,item.itemID as usize,value.as_mut_ptr()as isize);DrawTextW(dc,value.as_ptr(),len as i32,&mut rect,DT_LEFT|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS);}}},
        ODT_LISTVIEW=>{let mut x=item.rcItem.left;for column in 0..3{let width=SendMessageW(item.hwndItem,LVM_GETCOLUMNWIDTH,column,0)as i32;let mut value=[0u16;2048];let mut row=LVITEMW{iSubItem:column as i32,pszText:value.as_mut_ptr(),cchTextMax:value.len()as i32,..Default::default()};let len=SendMessageW(item.hwndItem,LVM_GETITEMTEXTW,item.itemID as usize,(&mut row as *mut LVITEMW)as isize);let mut cell=RECT{left:x+pad,right:x+width-pad,..item.rcItem};DrawTextW(dc,value.as_ptr(),len as i32,&mut cell,DT_LEFT|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS);x+=width;}},
        _=>{},
    }RestoreDC(dc,saved);true
}}
pub(super) fn measure(hwnd:HWND,l:LPARAM)->bool{unsafe{
    let item=&mut*(l as *mut MEASUREITEMSTRUCT);if ![ODT_COMBOBOX,ODT_LISTVIEW].contains(&item.CtlType){return false;}
    item.itemHeight=(25*window_dpi(hwnd)/96)as u32;true
}}
pub(super) fn edit_insets(hwnd:HWND){unsafe{
    let pad=TEXT_PAD*window_dpi(hwnd)/96;
    for id in[GAME,PROFILE,HELPER,PYTHON,STREAM_MB,CARD_MB,RAM_MB,SEARCH,super::log_panel::VIEW]{SendMessageW(GetDlgItem(hwnd,id),EM_SETMARGINS,(EC_LEFTMARGIN|EC_RIGHTMARGIN)as usize,(pad|pad<<16)as isize);}
    let edit=GetDlgItem(hwnd,DETAILS);let mut rect=RECT::default();GetClientRect(edit,&mut rect);let info_pad=12*window_dpi(hwnd)/96;rect.left+=info_pad;rect.right-=info_pad;rect.top+=info_pad;rect.bottom-=info_pad;SendMessageW(edit,EM_SETRECT,0,(&rect as *const RECT)as isize);
}}
type Callback=Option<unsafe extern "system" fn(HWND,u32,WPARAM,LPARAM,usize,usize)->LRESULT>;
#[link(name="comctl32")]
unsafe extern "system"{
    fn SetWindowSubclass(hwnd:HWND,callback:Callback,id:usize,data:usize)->i32;
    fn RemoveWindowSubclass(hwnd:HWND,callback:Callback,id:usize)->i32;
    fn DefSubclassProc(hwnd:HWND,message:u32,w:WPARAM,l:LPARAM)->LRESULT;
}
pub(super) fn header_insets(list:HWND){unsafe{let header=SendMessageW(list,LVM_GETHEADER,0,0)as HWND;SetWindowSubclass(header,Some(header_proc),2,0);}}
pub(super) fn style_control(control:HWND,combo:bool){unsafe{SetWindowSubclass(control,Some(widget_proc),if combo{3}else{4},0);}}
fn paint_widget(control:HWND,dc:HDC,combo:bool,hot:bool){unsafe{
    let parent=GetParent(control);let scale=window_dpi(parent);let pad=TEXT_PAD*scale/96;let mut r=RECT::default();GetClientRect(control,&mut r);let saved=SaveDC(dc);
    if let Some(s)=state(parent){SelectObject(dc,s.font);}SetBkMode(dc,TRANSPARENT as i32);
    let enabled=IsWindowEnabled(control)!=0;let focused=GetFocus()==control;let primary=[PLAY,AUTO_CONFIG].contains(&GetDlgCtrlID(control));
    let checkbox=!combo&&(GetWindowLongW(control,GWL_STYLE)&0xf)==BS_AUTOCHECKBOX;
    let base=CreateSolidBrush(0x21151b);FillRect(dc,&r,base);DeleteObject(base);
    let background=if primary{0x00e8db9a}else if !combo&&!checkbox{0x503345}else{0x32232b};let color=if !enabled{0x009e919e}else if primary{0x00251a21}else{0x00eee5ef};
    let fill=CreateSolidBrush(if checkbox{0x32232b}else{background});let outline=CreatePen(PS_SOLID,if hot||focused{2*scale/96}else{1},if hot||focused{0x00ffffa0}else{0x00634a65});let old_brush=SelectObject(dc,fill);let old_pen=SelectObject(dc,outline);
    RoundRect(dc,0,0,r.right,r.bottom,8*scale/96,8*scale/96);SetTextColor(dc,color);
    if combo{
        let arrow=32*scale/96;let index=SendMessageW(control,CB_GETCURSEL,0,0);if index>=0{let len=SendMessageW(control,CB_GETLBTEXTLEN,index as usize,0);if (0..32768).contains(&len){let mut value=vec![0u16;len as usize+1];SendMessageW(control,CB_GETLBTEXT,index as usize,value.as_mut_ptr()as isize);let mut text=RECT{left:pad,right:r.right-arrow,..r};DrawTextW(dc,value.as_ptr(),len as i32,&mut text,DT_LEFT|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS);}}
        let x=r.right-arrow/2;let y=r.bottom/2;let a=4*scale/96;let pen=CreatePen(PS_SOLID,2*scale/96,if enabled{0x00ffffa0}else{color});SelectObject(dc,pen);MoveToEx(dc,x-a,y-a/2,std::ptr::null_mut());LineTo(dc,x,y+a/2);LineTo(dc,x+a,y-a/2);SelectObject(dc,outline);DeleteObject(pen);
    }else if checkbox{
        let size=16*scale/96;let top=(r.bottom-size)/2;let checked=SendMessageW(control,BM_GETCHECK,0,0)==1;let box_fill=CreateSolidBrush(if checked{0x00e8db9a}else{0x003d2936});SelectObject(dc,box_fill);RoundRect(dc,pad,top,pad+size,top+size,4*scale/96,4*scale/96);SelectObject(dc,fill);DeleteObject(box_fill);
        if checked{let pen=CreatePen(PS_SOLID,2*scale/96,0x00251a21);SelectObject(dc,pen);MoveToEx(dc,pad+size/4,top+size/2,std::ptr::null_mut());LineTo(dc,pad+size*9/20,top+size*3/4);LineTo(dc,pad+size*4/5,top+size/4);SelectObject(dc,outline);DeleteObject(pen);}
        let mut text=RECT{left:pad+size+pad,right:r.right-pad,..r};DrawTextW(dc,wide(&text_value(control)).as_ptr(),-1,&mut text,DT_LEFT|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS);
    }else{r.left+=pad;r.right-=pad;DrawTextW(dc,wide(&text_value(control)).as_ptr(),-1,&mut r,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS);}
    SelectObject(dc,old_brush);SelectObject(dc,old_pen);DeleteObject(fill);DeleteObject(outline);RestoreDC(dc,saved);
}}
fn text_value(control:HWND)->String{unsafe{let n=GetWindowTextLengthW(control).max(0);let mut value=vec![0u16;n as usize+1];let n=GetWindowTextW(control,value.as_mut_ptr(),value.len()as i32);String::from_utf16_lossy(&value[..n as usize])}}
unsafe extern "system" fn widget_proc(hwnd:HWND,message:u32,w:WPARAM,l:LPARAM,id:usize,data:usize)->LRESULT{unsafe{
    match message{
        WM_PAINT=>{let mut p=PAINTSTRUCT::default();let dc=BeginPaint(hwnd,&mut p);paint_widget(hwnd,dc,id==3,data!=0);EndPaint(hwnd,&p);0},
        WM_PRINTCLIENT=>{paint_widget(hwnd,w as HDC,id==3,data!=0);0},
        WM_ERASEBKGND|WM_NCPAINT=>1,
        WM_MOUSEMOVE=>{if data==0{SetWindowSubclass(hwnd,Some(widget_proc),id,1);let mut tracking=TRACKMOUSEEVENT{cbSize:size_of::<TRACKMOUSEEVENT>()as u32,dwFlags:TME_LEAVE,hwndTrack:hwnd,dwHoverTime:0};TrackMouseEvent(&mut tracking);InvalidateRect(hwnd,std::ptr::null(),0);}DefSubclassProc(hwnd,message,w,l)},
        WM_MOUSELEAVE=>{SetWindowSubclass(hwnd,Some(widget_proc),id,0);InvalidateRect(hwnd,std::ptr::null(),0);DefSubclassProc(hwnd,message,w,l)},
        WM_SETFOCUS|WM_KILLFOCUS|WM_ENABLE|WM_SETTEXT|CB_SETCURSEL|BM_SETCHECK|WM_LBUTTONUP|WM_KEYUP=>{let result=DefSubclassProc(hwnd,message,w,l);InvalidateRect(hwnd,std::ptr::null(),0);result},
        WM_NCDESTROY=>{RemoveWindowSubclass(hwnd,Some(widget_proc),id);DefSubclassProc(hwnd,message,w,l)},
        _=>DefSubclassProc(hwnd,message,w,l),
    }
}}
fn paint_header(header:HWND,dc:HDC){unsafe{
    let parent=GetParent(GetParent(header));let saved=SaveDC(dc);let mut client=RECT::default();GetClientRect(header,&mut client);let brush=CreateSolidBrush(0x503345);FillRect(dc,&client,brush);DeleteObject(brush);
    if let Some(s)=state(parent){SelectObject(dc,s.font);}SetBkMode(dc,TRANSPARENT as i32);SetTextColor(dc,0x00eee5ef);let pad=TEXT_PAD*window_dpi(parent)/96;
    let count=SendMessageW(header,HDM_GETITEMCOUNT,0,0);for column in 0..count{let mut rect=RECT::default();SendMessageW(header,HDM_GETITEMRECT,column as usize,(&mut rect as *mut RECT)as isize);let mut value=[0u16;128];let mut item=HDITEMW{mask:HDI_TEXT,pszText:value.as_mut_ptr(),cchTextMax:value.len()as i32,..Default::default()};SendMessageW(header,HDM_GETITEMW,column as usize,(&mut item as *mut HDITEMW)as isize);rect.left+=pad;rect.right-=pad;DrawTextW(dc,value.as_ptr(),-1,&mut rect,DT_LEFT|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS);}
    RestoreDC(dc,saved);
}}
unsafe extern "system" fn header_proc(hwnd:HWND,message:u32,w:WPARAM,l:LPARAM,_id:usize,_data:usize)->LRESULT{unsafe{
    match message{
        WM_PAINT=>{let mut p=PAINTSTRUCT::default();let dc=BeginPaint(hwnd,&mut p);paint_header(hwnd,dc);EndPaint(hwnd,&p);0},
        WM_PRINTCLIENT=>{paint_header(hwnd,w as HDC);0},
        WM_ERASEBKGND=>1,
        WM_NCDESTROY=>{RemoveWindowSubclass(hwnd,Some(header_proc),2);DefSubclassProc(hwnd,message,w,l)},
        _=>DefSubclassProc(hwnd,message,w,l),
    }
}}
