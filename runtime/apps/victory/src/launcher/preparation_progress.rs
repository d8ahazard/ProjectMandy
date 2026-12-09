//! Pure stage protocol and layout; no target, window or file access.
use serde_json::{json,Value};

#[derive(Clone,Copy,Debug,PartialEq,Eq)]pub(super) enum Stage{Files,Pipelines,Catalogs,Launch}
impl Stage{
    fn parse(value:&str)->Option<Self>{match value{"files"=>Some(Self::Files),"pipelines"=>Some(Self::Pipelines),"catalogs"=>Some(Self::Catalogs),"launch"=>Some(Self::Launch),_=>None}}
    fn key(self)->&'static str{match self{Self::Files=>"files",Self::Pipelines=>"pipelines",Self::Catalogs=>"catalogs",Self::Launch=>"launch"}}
    fn heading(self)->&'static str{match self{Self::Files=>"Installed files",Self::Pipelines=>"Shaders & pipelines",Self::Catalogs=>"Clothing, weapons & vehicles",Self::Launch=>"Launching ProjectMandy"}}
    fn rank(self)->u8{match self{Self::Files=>0,Self::Pipelines=>1,Self::Catalogs=>2,Self::Launch=>3}}
}
#[derive(Clone,Copy,Debug,PartialEq,Eq)]pub(super) enum Phase{Idle,Running,Ready,Failed}
impl Phase{fn key(self)->&'static str{match self{Self::Idle=>"idle",Self::Running=>"running",Self::Ready=>"ready",Self::Failed=>"failed"}}}
#[derive(Clone,Debug)]pub(super) struct Event{stage:Stage,phase:Phase,completed:Option<u64>,total:Option<u64>,counts_valid:bool,message:String}
impl Event{
    pub(super) fn parse(line:&str)->Option<Self>{
        let payload=line.strip_prefix("LARP_STAGE ")?;if payload.len()>8192{return None;}
        let value:Value=serde_json::from_str(payload).ok()?;
        let stage=Stage::parse(value.get("stage")?.as_str()?)?;
        let phase=match value.get("state")?.as_str()?{"running"=>Phase::Running,"ready"=>Phase::Ready,"failed"=>Phase::Failed,_=>return None};
        let count=|key:&str|->Option<Option<u64>>{match value.get(key){None|Some(Value::Null)=>Some(None),Some(v)=>v.as_u64().map(Some)}};
        let parsed_completed=count("completed");let parsed_total=count("total");
        let counts_valid=parsed_completed.is_some()&&parsed_total.is_some()&&!parsed_completed.flatten().zip(parsed_total.flatten()).is_some_and(|(done,total)|done>total);
        let(completed,total)=if counts_valid{(parsed_completed.flatten(),parsed_total.flatten())}else{(None,None)};
        let message=value.get("message")?.as_str()?.chars().take(1536).map(|c|if c.is_control(){' '}else{c}).collect();
        Some(Self{stage,phase,completed,total,counts_valid,message})
    }
}

#[derive(Clone,Debug)]pub(super) struct Progress{pub stage:Option<Stage>,pub phase:Phase,completed:Option<u64>,total:Option<u64>,counts_valid:bool,message:String,started_ms:u64,elapsed_ms:u64}
impl Default for Progress{fn default()->Self{Self{stage:None,phase:Phase::Idle,completed:None,total:None,counts_valid:true,message:String::new(),started_ms:0,elapsed_ms:0}}}
impl Progress{
    pub(super) fn begin(&mut self,now:u64){*self=Self{phase:Phase::Running,started_ms:now,message:"Preparing the selected profile".into(),..Self::default()};}
    pub(super) fn apply(&mut self,event:Event,now:u64)->bool{
        if self.phase==Phase::Failed&&event.phase!=Phase::Failed{return false;}
        if event.phase!=Phase::Failed&&self.stage.is_some_and(|stage|stage.rank()>event.stage.rank()){return false;}
        if self.stage==Some(event.stage)&&self.phase!=Phase::Running&&event.phase==Phase::Running{return false;}
        if self.stage!=Some(event.stage){self.started_ms=now;self.completed=None;self.total=None;}
        self.stage=Some(event.stage);self.phase=event.phase;self.completed=event.completed;self.total=event.total;self.counts_valid=event.counts_valid;self.message=event.message;
        self.elapsed_ms=now.saturating_sub(self.started_ms);true
    }
    pub(super) fn finish(&mut self,ok:bool,message:&str,now:u64){
        if self.phase==Phase::Running||self.phase==Phase::Idle{self.elapsed_ms=now.saturating_sub(self.started_ms);}
        if self.phase!=Phase::Failed||!ok{self.phase=if ok{Phase::Ready}else{Phase::Failed};self.message=message.into();}
    }
    pub(super) fn detail(&mut self,message:&str){if self.running(){self.message=message.into();}}
    pub(super) fn running(&self)->bool{self.phase==Phase::Running}
    pub(super) fn heading(&self)->&'static str{self.stage.map(Stage::heading).unwrap_or(if self.phase==Phase::Idle{"Preparation"}else{"Preparing ProjectMandy"})}
    pub(super) fn status(&self)->String{format!("{}\r\n{}",self.heading(),self.message)}
    pub(super) fn elapsed(&self,now:u64)->u64{if self.running(){now.saturating_sub(self.started_ms)}else{self.elapsed_ms}}
    pub(super) fn ratio(&self)->Option<u32>{self.completed.zip(self.total).filter(|&(_,total)|total>0).map(|(done,total)|((u128::from(done)*1000)/u128::from(total)).min(1000)as u32)}
    pub(super) fn footer(&self,now:u64)->String{
        if self.phase==Phase::Idle{return "No preparation running".into();}
        let seconds=self.elapsed(now)/1000;let elapsed=format!("{}:{:02}",seconds/60,seconds%60);
        let state=match self.phase{Phase::Running=>"Running",Phase::Ready=>"Complete",Phase::Failed=>"Failed",Phase::Idle=>"Idle"};
        match self.completed.zip(self.total).filter(|&(_,total)|total>0){Some((done,total))=>format!("{done} / {total} · {state} · {elapsed}"),None=>match self.completed{Some(done)=>format!("{done} processed · {state} · {elapsed}"),None=>format!("{state} · {elapsed} elapsed")}}
    }
    pub(super) fn snapshot(&self,now:u64)->Value{json!({"stage":self.stage.map(Stage::key),"state":self.phase.key(),"heading":self.heading(),"message":self.message,
        "completed":self.completed,"total":self.total,"counts_valid":self.counts_valid,"elapsed_ms":self.elapsed(now),"position_per_thousand":self.ratio(),"indeterminate":self.running()&&self.ratio().is_none(),"footer":self.footer(now)})}
}

#[derive(Clone,Copy,Debug)]pub(super) struct Rect{pub x:i32,pub y:i32,pub w:i32,pub h:i32}
pub(super) struct Panel{pub status:Rect,pub bar:Rect,pub footer:Rect,pub details:Rect}
pub(super) fn panel(x:i32,y:i32,w:i32,h:i32)->Panel{
    let r=|dy,height|Rect{x:x+16,y:y+dy,w:(w-32).max(1),h:height};
    Panel{status:r(16,62),bar:r(80,12),footer:r(94,20),details:r(116,(h-132).max(1))}
}

#[cfg(test)]mod tests{
    use super::*;
    fn event(stage:&str,state:&str,done:Value,total:Value)->Event{Event::parse(&format!("LARP_STAGE {}",json!({"stage":stage,"state":state,"completed":done,"total":total,"message":"Original synthetic progress"}))).unwrap()}
    #[test]fn stage_boundaries_do_not_inherit_fake_counts(){let mut p=Progress::default();p.begin(10);p.apply(event("pipelines","running",json!(25),json!(100)),20);assert_eq!(p.ratio(),Some(250));p.apply(event("pipelines","ready",json!(100),json!(100)),30);p.apply(event("catalogs","running",Value::Null,Value::Null),40);assert_eq!(p.ratio(),None);assert_eq!(p.elapsed(1040),1000);assert!(p.snapshot(1040)["indeterminate"].as_bool().unwrap());}
    #[test]fn invalid_counts_do_not_drop_stage_boundaries_or_invent_percentages(){for value in [json!({"stage":"catalogs","state":"running","completed":-1,"message":"test"}),json!({"stage":"catalogs","state":"failed","completed":11,"total":10,"message":"test\nDetails"})]{let event=Event::parse(&format!("LARP_STAGE {value}")).unwrap();assert!(!event.counts_valid);assert!(event.completed.is_none()&&event.total.is_none());assert!(!event.message.contains('\n'));}assert!(Event::parse("LARP_STAGE {\"stage\":\"world\",\"state\":\"running\",\"message\":\"test\"}").is_none());let mut p=Progress::default();p.apply(event("catalogs","running",json!(0),json!(0)),0);assert_eq!(p.ratio(),None);}
    #[test]fn delayed_old_stage_does_not_replace_current_stage(){let mut p=Progress::default();p.apply(event("catalogs","running",Value::Null,Value::Null),20);assert!(!p.apply(event("pipelines","ready",json!(10),json!(10)),30));assert_eq!(p.stage,Some(Stage::Catalogs));}
    #[test]fn installation_inspection_precedes_pipelines_and_catalogs(){let mut p=Progress::default();p.begin(0);for(stage,now)in[("files",10),("pipelines",20),("catalogs",30),("launch",40)]{assert!(p.apply(event(stage,"running",Value::Null,Value::Null),now));assert_eq!(p.snapshot(now)["stage"],stage);assert!(p.apply(event(stage,"ready",Value::Null,Value::Null),now+1));}assert!(!p.apply(event("files","running",json!(1),json!(2)),50));assert_eq!(p.stage,Some(Stage::Launch));}
    #[test]fn delayed_failure_is_never_hidden_by_a_later_stage(){let mut p=Progress::default();p.apply(event("catalogs","running",Value::Null,Value::Null),20);assert!(p.apply(event("pipelines","failed",Value::Null,Value::Null),30));assert_eq!(p.phase,Phase::Failed);assert!(!p.apply(event("launch","running",Value::Null,Value::Null),40));}
    #[test]fn failure_stops_animation_and_success_cannot_hide_it(){let mut p=Progress::default();p.apply(event("catalogs","failed",Value::Null,Value::Null),100);p.finish(true,"Task finished",200);assert_eq!(p.phase,Phase::Failed);assert!(!p.running());assert_eq!(p.snapshot(300)["indeterminate"],false);}
    #[test]fn huge_counts_do_not_overflow(){let mut p=Progress::default();p.apply(event("pipelines","running",json!(u64::MAX/2),json!(u64::MAX)),0);assert_eq!(p.ratio(),Some(499));}
    #[test]fn completed_preparation_time_does_not_include_later_gameplay(){let mut p=Progress::default();p.apply(event("launch","running",Value::Null,Value::Null),20);p.apply(event("launch","ready",Value::Null,Value::Null),1020);p.finish(true,"Game exited",600000);assert_eq!(p.elapsed(600000),1000);}
    #[test]fn information_fields_do_not_overlap_at_supported_sizes(){for(w,h)in[(1084,741),(1280,800),(1600,1000),(1920,1200)]{let l=super::super::window_layout::Layout::new(w,h);let p=panel(l.info.x,l.info.y,l.info.w,l.info.h);for scale in[1.,1.25,1.5,2.]{assert!(p.status.y+p.status.h<=p.bar.y);assert!(p.bar.y+p.bar.h<=p.footer.y);assert!(p.footer.y+p.footer.h<=p.details.y);assert!((f64::from(p.details.y+p.details.h)*scale)<=(f64::from(h)*scale));assert!(p.details.h>100);assert!(p.bar.x>=l.info.x&&p.bar.x+p.bar.w<=w);}}}
}
