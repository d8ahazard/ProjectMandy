//! Read the prepared profile's existing settings, not game assets or save payloads.
use super::*;
pub(super) fn load(profile:&str)->BTreeMap<String,String>{
    #[cfg(feature="launcher-control")]{
        let read=||->Option<BTreeMap<String,String>>{
            let profile=Path::new(profile);if std::fs::metadata(profile).ok()?.len()>4*1024*1024{return None;}
            let value:serde_json::Value=serde_json::from_slice(&std::fs::read(profile).ok()?).ok()?;let data=Path::new(value.get("data")?.as_str()?);
            let mut paths=std::fs::read_dir(data).ok()?.take(128).filter_map(|e|e.ok()).map(|e|e.path().join("settings.ini")).filter(|p|p.is_file()).collect::<Vec<_>>();paths.sort();let file=paths.first()?;let meta=std::fs::symlink_metadata(file).ok()?;if meta.file_type().is_symlink()||meta.len()>1024*1024{return None;}
            Some(parse(&std::fs::read_to_string(file).ok()?))
        };return read().unwrap_or_default();
    }
    #[cfg(not(feature="launcher-control"))]{let _=profile;BTreeMap::new()}
}
fn parse(contents:&str)->BTreeMap<String,String>{contents.lines().filter_map(|line|{
    let line=line.trim();if line.starts_with([';','#','[']){return None;}let(key,value)=line.split_once('=')?;let key=key.trim();let value=value.split([';','#']).next()?.trim();let d=settings_model::definition(key)?;
    (value=="default"||d.choices.contains(&value)).then(||(key.into(),value.into()))
}).collect()}
pub(super) fn default_label(key:&str,h:&hardware::Hardware)->String{
    let Some(d)=settings_model::definition(key)else{return "Automatic".into();};
    match d.layer_default{
        Some("DLSS where the card has it, else FSR")=>format!("{} (automatic)",if h.rtx(){"DLSS"}else{"FSR"}),
        Some(value)=>format!("{} (default)",display(key,value)),
        None=>"Game default".into(),
    }
}
pub(super) fn display(key:&str,value:&str)->String{match value{
    "dlss"=>"NVIDIA DLSS".into(),"fsr"=>"AMD FSR".into(),"dittosr"=>"DittoSR".into(),"mvfg"=>"MVFG".into(),"native" if key=="upscaler_mode"=>"Native / DLAA".into(),
    "off" if key=="upscaler"=>"Game scaler".into(),"off"=>"Off".into(),"on"=>"On".into(),"auto"=>"Automatic".into(),
    value=>{let mut c=value.chars();match c.next(){None=>String::new(),Some(first)=>first.to_uppercase().collect::<String>()+c.as_str()}}
}}
#[cfg(test)]mod tests{use super::*;
    #[test]fn saved_values_are_validated_and_comments_preserved(){let s=parse("[picture]\nresolution = 1920x1080 ; mine\nupscaler = fsr\nfirst_person = default\nresolution_fake = yes\nmirror_quality = madeup");assert_eq!(s["resolution"],"1920x1080");assert_eq!(s["first_person"],"default");assert!(!s.contains_key("mirror_quality"));assert_eq!(s.len(),3);}
}
