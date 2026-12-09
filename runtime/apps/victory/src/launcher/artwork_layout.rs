//! Keep the complete reviewed image, including its wordmark, inside the window.
pub(super) fn contain(width:i32,height:i32,image_width:u32,image_height:u32)->Option<(i32,i32,i32,i32)>{
    if width<=0||height<=0||image_width==0||image_height==0{return None;}
    let scale=(f64::from(width)/f64::from(image_width)).min(f64::from(height)/f64::from(image_height));
    let w=((f64::from(image_width)*scale).floor()as i32).max(1).min(width);
    let h=((f64::from(image_height)*scale).floor()as i32).max(1).min(height);
    Some(((width-w)/2,(height-h)/2,w,h))
}
pub(super) fn anchored_background(width:i32,height:i32,image_width:u32,image_height:u32,inset:i32)->Option<(i32,i32,i32,i32)>{
    if width<=inset*2||height<=0||image_width==0||image_height==0{return None;}
    let scale=(f64::from(width-inset)/f64::from(image_width)).max(f64::from(height)/f64::from(image_height));
    // The reviewed pack places its wordmark in the rightmost quarter. For a
    // very tall window, stop growing before that safe zone exceeds the width.
    let scale=scale.min(f64::from(width-inset*2)/(f64::from(image_width)*0.25));
    let w=(f64::from(image_width)*scale).ceil()as i32;let h=(f64::from(image_height)*scale).ceil()as i32;
    Some((width-inset-w,0,w,h))
}
#[cfg(test)]mod tests{
    use super::*;
    #[test]fn wide_art_keeps_its_right_wordmark(){let(x,y,w,h)=contain(1100,850,1672,940).unwrap();assert_eq!((x,w),(0,1100));assert!(y>=0&&y+h<=850);assert!(h<850);}
    #[test]fn portrait_and_invalid_sizes_are_bounded(){let(x,y,w,h)=contain(1100,850,720,1280).unwrap();assert!(x>=0&&y>=0&&x+w<=1100&&y+h<=850);assert!(contain(0,850,720,1280).is_none());}
    #[test]fn upper_right_wordmark_is_never_center_cropped(){for(w,h)in[(1084,741),(1600,900),(1084,4000)]{let(x,y,aw,_)=anchored_background(w,h,1672,940,0).unwrap();assert_eq!(x+aw,w);assert_eq!(y,0);assert!(f64::from(x)+f64::from(aw)*0.75>=0.);}}
}
