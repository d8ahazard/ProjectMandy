//! Friendly labels and typed launch choices. Index zero preserves the profile.
use std::collections::BTreeMap;
pub(super) const BACKENDS:&[&str]=&["ProjectMandy legacy", "LARP"];
pub(super) const CONSOLES:&[&str]=&["Series X (default)", "Series S (lower memory)", "Series X (higher detail)"];
// Preserve existing saved indices; append new choices.
pub(super) const RESOLUTIONS:&[&str]=&["Game default","1920x1080","2560x1440","3840x2160","1280x720","1664x936","3440x1440","5120x1440"];
pub(super) const UPSCALERS:&[&str]=&["Automatic","Off (game scaler)","DLAA (native anti-aliasing)","Quality","Balanced","Performance","Ultra quality","Ultra performance"];
pub(super) const GENERATION:&[&str]=&["Automatic","Off","2x","3x","4x","5x","6x"];
pub(super) const CHARACTERS:&[&str]=&["Unchanged","Lucia (original)","Mandy","Vicki (experimental)"];
pub(super) const INPUTS:&[&str]=&["Automatic","Auto","Mouse & keyboard","Controller"];
pub(super) const PROMPTS:&[&str]=&["Automatic","Auto","Keyboard keys","Xbox buttons","PlayStation buttons"];
pub(super) const FRAME_RATES:&[&str]=&["Game default","30","40","60"];
pub(super) const GENERATORS:&[&str]=&["Automatic","NVIDIA DLSS","AMD FSR","MVFG","DittoSR"];
pub(super) const KEYS:&[&str]=&["console","resolution","dlss","framegen","input","prompts","frame_rate","frame_generator"];
const VALUES:&[&[&str]]=&[
    &["","series-s","series-x"],
    &["","1920x1080","2560x1440","3840x2160","1280x720","1664x936","3440x1440","5120x1440"],
    &["","off","dlaa","quality","balanced","performance","ultra_quality","ultra_performance"],
    &["","off","2x","3x","4x","5x","6x"],
    &["","auto","mnk","pad"],
    &["","auto","keys","xbox","playstation"],
    &["","30","40","60"],
    &["","dlss","fsr","mvfg","ditto"],
];
pub(super) fn typed(picks:[usize;8])->Result<BTreeMap<&'static str,&'static str>,String>{
    let mut out=BTreeMap::new();
    for ((key,values),pick) in KEYS.iter().zip(VALUES).zip(picks){
        let value=values.get(pick).ok_or_else(||format!("Invalid {key} choice"))?;
        if !value.is_empty(){out.insert(*key,*value);}
    }
    Ok(out)
}
pub(super) fn index(key:&str,text:&str)->Option<usize>{
    let row=KEYS.iter().position(|name|*name==key)?;
    VALUES[row].iter().position(|value|*value==text)
}
/// The shared UI also builds in the legacy frontend, without a JSON dependency.
pub(super) fn json(values:&BTreeMap<String,String>)->String{
    fn quote(s:&str)->String{
        let mut out=String::from("\"");
        for c in s.chars(){match c{
            '"'=>out.push_str("\\\""),'\\'=>out.push_str("\\\\"),
            c if c<' '=>out.push_str(&format!("\\u{:04x}",u32::from(c))),
            c=>out.push(c),
        }}
        out.push('"');out
    }
    format!("{{{}}}\n",values.iter().map(|(k,v)|format!("{}:{}",quote(k),quote(v))).collect::<Vec<_>>().join(","))
}
#[cfg(test)] mod tests{
    use super::*;
    #[test]fn profile_defaults_emit_no_overrides(){assert!(typed([0;8]).unwrap().is_empty());}
    #[test]fn actual_runtime_values_are_not_legacy_flags(){
        let v=typed([2,1,2,2,2,2,3,1]).unwrap();
        assert_eq!(v["console"],"series-x");assert_eq!(v["resolution"],"1920x1080");
        assert_eq!(v["dlss"],"dlaa");assert_eq!(v["framegen"],"2x");assert_eq!(v["input"],"mnk");
        assert_eq!(v["prompts"],"keys");assert_eq!(v["frame_rate"],"60");assert_eq!(v["frame_generator"],"dlss");
    }
    #[test]fn high_multipliers_and_bad_indices_are_explicit(){assert_eq!(typed([0,0,0,6,0,0,0,0]).unwrap()["framegen"],"6x");assert!(typed([3,0,0,0,0,0,0,0]).is_err());}
    #[test]fn labels_and_values_stay_aligned(){
        for (labels,values) in [CONSOLES,RESOLUTIONS,UPSCALERS,GENERATION,INPUTS,PROMPTS,FRAME_RATES,GENERATORS].iter().zip(VALUES){assert_eq!(labels.len(),values.len());}
        assert_eq!(index("input","mnk"),Some(2));assert_eq!(index("dlss","dlaa"),Some(2));
    }
    #[test]fn path_json_cannot_inject_another_setting(){
        let v=BTreeMap::from([("game".into(),"E:\\a\"b\n\\game.exe".into())]);
        assert_eq!(json(&v),"{\"game\":\"E:\\\\a\\\"b\\u000a\\\\game.exe\"}\n");
    }
}
