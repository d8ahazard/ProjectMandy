//! One effective graphics map for common controls and the complete inspector.
use std::collections::BTreeMap;
use super::{choices,graphics_catalog};
#[derive(Clone,Default)]pub(super) struct Options{
    pub graphics:BTreeMap<String,String>,
    pub performance:BTreeMap<String,String>,
    pub saved_graphics:BTreeMap<String,String>,
}
impl Options{
    pub fn effective(&self,key:&str)->&str{self.graphics.get(key).or_else(||self.saved_graphics.get(key)).map(String::as_str).unwrap_or("default")}
    pub fn load(cfg:&BTreeMap<String,String>)->Self{
        let mut out=Self::default();
        for(k,v)in cfg{
            if let Some(key)=k.strip_prefix("graphics."){let _=out.set_graphic(key,v);}
            if let Some(key)=k.strip_prefix("performance."){let _=out.set_performance(key,v);}
        }out
    }
    pub fn set_graphic(&mut self,key:&str,value:&str)->Result<(),String>{
        let def=graphics_catalog::SETTINGS.iter().find(|d|d.key==key).ok_or_else(||format!("Unknown graphics setting: {key}"))?;
        if value.is_empty(){self.graphics.remove(key);return Ok(());}
        if value!="default"&&!def.choices.contains(&value){return Err(format!("Unsupported {} value",def.label));}
        self.graphics.insert(key.into(),value.into());Ok(())
    }
    pub fn set_performance(&mut self,key:&str,value:&str)->Result<(),String>{
        if value.trim().is_empty(){self.performance.remove(key);return Ok(());}
        let value=value.trim();
        match key{
            "stream_budget_mb"|"card_budget_mb"=>{let n=value.parse::<u64>().map_err(|_|"Memory limit must be a whole MB count")?;if !(1..=1<<20).contains(&n){return Err("Memory limit must be 1 to 1048576 MB".into());}},
            "host_ram_floor_mb"=>{let n=value.parse::<u64>().map_err(|_|"RAM reserve must be a whole MB count")?;if n>1<<26{return Err("RAM reserve is outside the runtime limit".into());}},
            "cores" if ["fast","title","free"].contains(&value)=>{},
            "texture_at_cache" if ["off","on"].contains(&value)=>{},
            _=>return Err(format!("Unsupported performance option: {key}")),
        }
        self.performance.insert(key.into(),value.into());Ok(())
    }
    pub fn json(&self,base:&BTreeMap<String,String>)->String{
        let mut parts=Vec::new();
        let raw=choices::json(base);let raw=raw.trim().trim_start_matches('{').trim_end_matches('}');
        if !raw.is_empty(){parts.push(raw.to_owned());}
        parts.push(format!("\"graphics\":{}",choices::json(&self.graphics).trim()));
        let values=self.performance.iter().map(|(k,v)|{
            let pair=if matches!(k.as_str(),"stream_budget_mb"|"card_budget_mb"|"host_ram_floor_mb"){
                // Every insertion went through set_performance; still fail
                // closed rather than emit JSON fragments from a stored value.
                format!("\"{k}\":{}",v.parse::<u64>().unwrap_or(0))
            }else{choices::json(&BTreeMap::from([(k.clone(),v.clone())])).trim().trim_start_matches('{').trim_end_matches('}').to_owned()};pair
        }).collect::<Vec<_>>().join(",");
        parts.push(format!("\"performance\":{{{values}}}"));format!("{{{}}}\n",parts.join(","))
    }
}
pub(super) fn definition(key:&str)->Option<&'static graphics_catalog::CatalogSetting>{graphics_catalog::SETTINGS.iter().find(|d|d.key==key)}
pub(super) fn filtered(search:&str,group:&str,experimental:bool)->Vec<usize>{
    let search=search.to_lowercase();
    graphics_catalog::SETTINGS.iter().enumerate().filter(|(_,d)|
        (experimental||!d.experimental)&&(group=="All groups"||d.group==group)&&
        (search.is_empty()||format!("{} {} {}",d.label,d.key,d.about).to_lowercase().contains(&search))
    ).map(|(i,_)|i).collect()
}
#[cfg(test)]mod tests{
    use super::*;
    #[test]fn saved_effective_values_do_not_become_overrides(){let mut o=Options::default();o.saved_graphics.insert("upscaler".into(),"fsr".into());assert_eq!(o.effective("upscaler"),"fsr");assert!(!o.json(&BTreeMap::new()).contains("fsr"));o.set_graphic("upscaler","default").unwrap();assert_eq!(o.effective("upscaler"),"default");o.set_graphic("upscaler","").unwrap();assert_eq!(o.effective("upscaler"),"fsr");}
    #[test]fn inspector_fsr_survives_a_common_quality_change(){let mut o=Options::default();o.set_graphic("upscaler","fsr").unwrap();o.set_graphic("upscaler_mode","quality").unwrap();let text=o.json(&BTreeMap::new());assert!(text.contains("\"upscaler\":\"fsr\""));assert!(!text.contains("\"dlss\""));}
    #[test]fn keep_saved_and_explicit_default_are_different(){let mut o=Options::default();o.set_graphic("resolution","default").unwrap();assert_eq!(o.graphics["resolution"],"default");o.set_graphic("resolution","").unwrap();assert!(!o.graphics.contains_key("resolution"));}
    #[test]fn no_unlisted_graphic_or_performance_value_crosses_model(){let mut o=Options::default();assert!(o.set_graphic("made_up","on").is_err());assert!(o.set_graphic("resolution","999x999").is_err());assert!(o.set_performance("stream_budget_mb","0").is_err());assert!(o.set_performance("cores","all").is_err());}
    #[test]fn performance_numbers_are_typed_json(){let mut o=Options::default();o.set_performance("stream_budget_mb","8192").unwrap();o.set_performance("host_ram_floor_mb","0").unwrap();assert!(o.json(&BTreeMap::new()).contains("\"stream_budget_mb\":8192"));assert!(o.json(&BTreeMap::new()).contains("\"host_ram_floor_mb\":0"));}
    #[test]
    fn search_and_unqualified_filter_cover_actual_catalog(){
        let catalog=graphics_catalog::SETTINGS;
        let all=filtered("","All groups",true);
        let normal=filtered("","All groups",false);
        assert_eq!(all,(0..catalog.len()).collect::<Vec<_>>());
        assert!(!normal.is_empty() && normal.len()<all.len());
        for (i,row) in catalog.iter().enumerate(){
            assert_eq!(normal.contains(&i),!row.experimental,"{}",row.key);
        }
        assert!(filtered("resolution","All groups",false).iter().any(|&i|catalog[i].key=="resolution"));
    }
}
