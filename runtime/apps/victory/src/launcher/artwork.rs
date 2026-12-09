//! Optional generated artwork, loaded outside the text-only source tree.
use std::path::{Path, PathBuf};
use windows_sys::Win32::{Foundation::HWND, Graphics::{Gdi::HDC, GdiPlus::*}, UI::WindowsAndMessaging::*};
#[path="artwork_layout.rs"]mod layout;
fn wide(s:&std::ffi::OsStr)->Vec<u16>{use std::os::windows::ffi::OsStrExt;s.encode_wide().chain([0]).collect()}
pub(super) fn directory()->Option<PathBuf>{
    std::env::var_os("PROJECTMANDY_LAUNCHER_ASSET_DIR").map(PathBuf::from)
        .or_else(||std::env::current_exe().ok()?.parent().map(|p|p.join("launcher-assets")))
}
pub(super) struct Artwork {token:usize,image:*mut GpImage,width:u32,height:u32,big:HICON,small:HICON}
impl Artwork {
    pub(super) fn load(hwnd:HWND)->Self{
        let mut a=Self{token:0,image:std::ptr::null_mut(),width:0,height:0,big:std::ptr::null_mut(),small:std::ptr::null_mut()};
        let Some(dir)=directory()else{return a};let icon=dir.join("launcher-icon.ico");
        // SAFETY: UTF16 filenames stay live during synchronous loads; handles are
        // uniquely owned until the window's NCDESTROY, never LR_SHARED handles.
        unsafe{
            if icon.is_file(){let path=wide(icon.as_os_str());
                a.big=LoadImageW(std::ptr::null_mut(),path.as_ptr(),IMAGE_ICON,64,64,LR_LOADFROMFILE)as HICON;
                a.small=LoadImageW(std::ptr::null_mut(),path.as_ptr(),IMAGE_ICON,32,32,LR_LOADFROMFILE)as HICON;
                if !a.big.is_null(){SendMessageW(hwnd,WM_SETICON,ICON_BIG as usize,a.big as isize);}
                if !a.small.is_null(){SendMessageW(hwnd,WM_SETICON,ICON_SMALL as usize,a.small as isize);}
            }
            let image=background(&dir);
            if image.is_file(){let input=GdiplusStartupInput{GdiplusVersion:1,..Default::default()};
                let mut token=0;
                if GdiplusStartup(&mut token,&input,std::ptr::null_mut())==0{
                    a.token=token;
                    let path=wide(image.as_os_str());
                    if GdipLoadImageFromFile(path.as_ptr(),&mut a.image)==0 && !a.image.is_null(){
                        GdipGetImageWidth(a.image,&mut a.width);GdipGetImageHeight(a.image,&mut a.height);
                    }
                }
            }
        }
        a
    }
    pub(super) fn paint(&self,dc:HDC,width:i32,height:i32,split:i32,info_top:i32,inset:i32){
        if self.image.is_null()||self.width==0||self.height==0{return;}
        let Some((x,y,w,h))=layout::anchored_background(width,height,self.width,self.height,0)else{return;};
        let mut graphics=std::ptr::null_mut();
        // SAFETY: paint owns a live HDC; image/token are retained by UI-thread
        // state. Native graphics/brush objects are released before returning.
        unsafe{
            if GdipCreateFromHDC(dc,&mut graphics)!=0||graphics.is_null(){return;}
            GdipDrawImageRectI(graphics,self.image,x,y,w,h);
            let mut brush=std::ptr::null_mut();
            if GdipCreateSolidFill(0xb0181320,&mut brush)==0&&!brush.is_null(){
                GdipFillRectangleI(graphics,brush.cast(),inset/2,info_top/3,split-inset,height-info_top/3-inset);
                GdipFillRectangleI(graphics,brush.cast(),split+inset/2,info_top,width-split-inset, height-info_top-inset);
                GdipDeleteBrush(brush.cast());
            }
            GdipDeleteGraphics(graphics);
        }
    }
}
fn background(dir:&Path)->PathBuf{
    // An optional filename chooses another reviewed external variant. It is a
    // filename within this pack, never data copied into the repository.
    let name=std::env::var_os("PROJECTMANDY_LAUNCHER_BACKGROUND")
        .filter(|n|{let mut c=Path::new(n).components();matches!(c.next(),Some(std::path::Component::Normal(_)))&&c.next().is_none()})
        .unwrap_or_else(||"launcher-background.png".into());
    dir.join(name)
}
impl Drop for Artwork{fn drop(&mut self){
    // SAFETY: called after this window's final paint/NCDESTROY on its owning
    // thread; image is disposed before its GDI+ token is shut down.
    unsafe{
        if !self.image.is_null(){GdipDisposeImage(self.image);}
        if self.token!=0{GdiplusShutdown(self.token);}
        if !self.big.is_null(){DestroyIcon(self.big);}
        if !self.small.is_null(){DestroyIcon(self.small);}
    }
}}
