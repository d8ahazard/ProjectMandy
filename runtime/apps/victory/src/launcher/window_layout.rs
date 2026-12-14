//! Logical 96-DPI geometry used by the actual native controls and resize tests.
#[derive(Clone,Copy,Debug)]pub(super) struct Rect{pub x:i32,pub y:i32,pub w:i32,pub h:i32}
pub(super) const MIN_WIDTH:i32=1084;
pub(super) const MIN_HEIGHT:i32=741;
pub(super) struct Layout{pub width:i32,pub height:i32,pub split:i32,pub left_width:i32,pub column:i32,pub right_x:i32,pub right_width:i32,pub safe_top:i32,pub info:Rect,pub footer:i32}
impl Layout{
    pub fn new(width:i32,height:i32)->Self{
        let width=width.max(MIN_WIDTH);let height=height.max(MIN_HEIGHT);
        let split=(width*3/5).clamp(640,960);let left_width=split-64;
        let right_x=split+16;let right_width=width-right_x-24;
        // Leave the upper-right image/wordmark clear. Extra vertical space
        // belongs to the help pane; no controls are moved over the wordmark.
        let safe_top=(height/3).clamp(240,330);
        Self{width,height,split,left_width,column:(left_width-26)/2,right_x,right_width,safe_top,info:Rect{x:right_x,y:safe_top,w:right_width,h:height-safe_top-24},footer:height-167}
    }
    pub fn field(&self,right:bool,y:i32)->Rect{Rect{x:32+if right{self.column+26}else{0},y,w:self.column,h:27}}
    pub fn full(&self,y:i32,h:i32)->Rect{Rect{x:32,y,w:self.left_width,h}}
    pub fn button(&self,index:i32)->Rect{let w=(self.left_width-24)/3;Rect{x:32+index*(w+12),y:self.height-64,w,h:36}}
    pub fn tabs(&self)->Rect{Rect{x:32,y:22,w:self.left_width,h:42}}
    pub fn graphics_list(&self)->Rect{self.full(170,self.footer-302)}

}
pub(super) struct LogPane{pub details:Rect,pub label:Rect,pub buttons:[Rect;3],pub view:Rect}
/// Splits the right-hand help area: help text on top, then the log heading,
/// copy/export/folder actions and the scrolling log, which gets the rest.
pub(super) fn log_pane(x:i32,y:i32,w:i32,h:i32)->LogPane{
    let details=Rect{x,y,w,h:(h*28/100).max(84)};
    let label_y=details.y+details.h+8;let buttons_y=label_y+26;let gap=8;let bw=((w-2*gap)/3).max(1);
    let buttons=[0,1,2].map(|i|Rect{x:x+i*(bw+gap),y:buttons_y,w:bw,h:30});
    let view_y=buttons_y+38;
    LogPane{details,label:Rect{x,y:label_y,w,h:23},buttons,view:Rect{x,y:view_y,w,h:(y+h-view_y).max(60)}}
}
#[cfg(test)]mod tests{
    use super::*;
    #[test]fn resize_and_dpi_keep_action_rects_inside_and_apart(){for(w,h)in[(1084,741),(1280,800),(1600,1000),(1920,1200)]{let l=Layout::new(w,h);for scale in [1.,1.25,1.5,2.]{for i in 0..3{let r=l.button(i);assert!(r.x>=0&&r.y>=0&&r.x+r.w<=w&&r.y+r.h<=h);assert!((f64::from(r.x+r.w)*scale)<=(f64::from(w)*scale));}assert!(l.info.x>=l.split&&l.info.y>=240&&l.info.y+l.info.h<=h);}}}
    #[test]fn minimum_and_columns_reserve_an_information_pane(){let l=Layout::new(100,100);assert_eq!((l.width,l.height),(MIN_WIDTH,MIN_HEIGHT));let a=l.field(false,120);let b=l.field(true,120);assert!(a.x+a.w<b.x&&b.x+b.w<l.info.x);}
    #[test]fn log_pane_fits_inside_the_information_area(){for(w,h)in[(MIN_WIDTH,MIN_HEIGHT),(1920,1200)]{let l=Layout::new(w,h);let i=l.info;let d=Rect{x:i.x+16,y:i.y+116,w:i.w-32,h:i.h-132};let p=log_pane(d.x,d.y,d.w,d.h);
        assert!(p.details.y+p.details.h<p.label.y&&p.label.y+p.label.h<=p.buttons[0].y&&p.buttons[0].y+p.buttons[0].h<p.view.y);
        assert!(p.view.y+p.view.h<=d.y+d.h&&p.view.h>=120,"log view too small at {w}x{h}: {}",p.view.h);
        assert!(p.buttons[2].x+p.buttons[2].w<=d.x+d.w&&p.buttons[0].x+p.buttons[0].w<p.buttons[1].x);}}
    #[test]fn five_native_tabs_and_settings_table_fit_minimum(){let l=Layout::new(MIN_WIDTH,MIN_HEIGHT);let tabs=l.tabs();assert!(tabs.w/5>=110);assert!(tabs.x+tabs.w<l.info.x);let list=l.graphics_list();assert!(list.h>=120);assert!(list.y+list.h<l.footer-70);}
}
