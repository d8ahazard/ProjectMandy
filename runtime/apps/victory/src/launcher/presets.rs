//! Conservative starting profiles, not measured performance guarantees.
use super::{hardware::Hardware,settings_model::Options};
pub(super) const LABELS:&[&str]=&["Custom / current settings","Recommended for this PC","Performance · 1080p","Balanced · 1440p","Quality · 1440p DLAA / native"];
pub(super) fn apply(index:usize,h:&Hardware,options:&mut Options)->Result<usize,String>{
    if index==0{return Ok(0);}if index>=LABELS.len(){return Err("Unknown preset".into());}if h.gpu.is_empty(){return Err("GPU detection unavailable; select individual settings instead".into());}
    let low=h.vram_mb<12*1024||h.ram_mb<24*1024;
    let mode=if index==1{if low{2}else{3}}else{index};
    let resolution=if mode==2{"1920x1080"}else{"2560x1440"};
    let upscaler=if h.rtx(){"dlss"}else{"fsr"};
    for(key,value)in[("resolution",resolution),("upscaler",upscaler),("upscaler_mode",if mode==4{"native"}else if mode==2{"balanced"}else{"quality"}),("frame_generation",if h.dlss_fg_candidate(){"2x"}else{"off"}),("frame_generator",if h.dlss_fg_candidate(){"dlss"}else{"fsr"}),("frame_rate","60")]{options.set_graphic(key,value)?;}
    // Use the production runtime's established scheduling/reserve policy and
    // automatic memory budgets rather than inventing VRAM caps from capacity.
    for(key,value)in[("cores","fast"),("host_ram_floor_mb","768"),("texture_at_cache","off"),("stream_budget_mb",""),("card_budget_mb","")]{options.set_performance(key,value)?;}
    Ok(if low{1}else{2})
}
#[cfg(test)]mod tests{
    use super::*;
    fn gpu(name:&str,vendor:u32,vram_mb:u64,ram_mb:u64)->Hardware{Hardware{gpu:name.into(),vendor,vram_mb,ram_mb,threads:16}}
    #[test]fn blackwell_recommendation_preserves_other_settings(){let mut o=Options::default();o.set_graphic("mirror_quality","high").unwrap();o.set_performance("card_budget_mb","2048").unwrap();let c=apply(1,&gpu("NVIDIA RTX PRO 5000 Blackwell",0x10de,48*1024,32*1024),&mut o).unwrap();assert_eq!(c,2);assert_eq!(o.graphics["frame_generation"],"2x");assert_eq!(o.graphics["mirror_quality"],"high");assert_eq!(o.performance["cores"],"fast");assert_eq!(o.performance["host_ram_floor_mb"],"768");assert!(!o.performance.contains_key("card_budget_mb"));}
    #[test]fn older_rtx_uses_dlss_but_does_not_assume_dlss_fg(){let mut o=Options::default();apply(1,&gpu("RTX 3080",0x10de,10*1024,32*1024),&mut o).unwrap();assert_eq!(o.graphics["upscaler"],"dlss");assert_eq!(o.graphics["frame_generation"],"off");assert_eq!(o.graphics["resolution"],"1920x1080");}
    #[test]fn non_rtx_cards_never_receive_dlss(){for h in[gpu("Radeon",0x1002,16*1024,32*1024),gpu("GTX 1080",0x10de,8*1024,16*1024)]{let mut o=Options::default();apply(1,&h,&mut o).unwrap();assert_eq!(o.graphics["upscaler"],"fsr");assert_eq!(o.graphics["frame_generation"],"off");}}
    #[test]fn missing_adapter_does_not_modify_settings(){let mut o=Options::default();assert!(apply(1,&Hardware::default(),&mut o).is_err());assert!(o.graphics.is_empty());}
}
