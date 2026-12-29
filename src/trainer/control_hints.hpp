// SPDX-License-Identifier: GPL-3.0-or-later
// Original data-driven gameplay hint table. A power row takes its buttons from
// the binding that dispatches that power, so a shown hint is the input that acts.
#pragma once
#include "json.hpp"
#include "native_gameplay_prompts.hpp"
#include "power_bindings.hpp"
#include <algorithm>
#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <vector>
namespace mandy {
enum class HintFlag:unsigned {Equipped,Holding,AimGrabbable,AimSurface,Airborne,DashReady,JumpReady,Animal,AnimalCombat,AnimalCharge,CanFly,Flying};
inline constexpr std::array<std::string_view,12> hint_flag_names{"equipped","holding","aim_grabbable","aim_surface","airborne","dash_ready","jump_ready","animal","animal_combat","animal_charge","can_fly","flying"};
inline constexpr std::uint32_t hint_bit(HintFlag flag){return 1u<<static_cast<unsigned>(flag);}
// Aim and body readings change many times a second; equip, hold and model do not.
inline constexpr std::uint32_t hint_noisy_flags=hint_bit(HintFlag::AimGrabbable)|hint_bit(HintFlag::AimSurface)|hint_bit(HintFlag::Airborne)|hint_bit(HintFlag::DashReady)|hint_bit(HintFlag::JumpReady);
// The runtime resolves only these authored keys, 0x71e00001 onwards, in order.
inline constexpr std::array<std::string_view,18> hint_label_names{"Grab","Drop","Throw","Force blast","Pull closer","Move closer","Move farther","Unequip powers","Teleport","Charge","Attack","Fly","Land","Air dash","Force slam","Super jump","Jump / native action","Lightning strike"};
inline constexpr std::uint32_t hint_label_base=0x71e00001;
inline std::string_view hint_label_name(std::uint32_t key){return key>=hint_label_base&&key-hint_label_base<hint_label_names.size()?hint_label_names[key-hint_label_base]:std::string_view{};}
// Game-owned rows only describe an input the game already acts on, so their
// input may be renamed in the file. Addon rows keep the dispatching chord.
struct HintActionInfo {std::string_view name;std::optional<PowerBindingId> binding;std::string_view input,extra;std::uint32_t label;bool game_owned;};
inline constexpr std::array<HintActionInfo,20> hint_actions{{
 {"grab",PowerBindingId::GrabDrop,{},{},0x71e00001,false},
 {"drop",PowerBindingId::GrabDrop,{},{},0x71e00002,false},
 {"throw",PowerBindingId::ThrowPush,{},{},0x71e00003,false},
 {"blast",PowerBindingId::ThrowPush,{},{},0x71e00004,false},
 {"pull",PowerBindingId::Pull,{},{},0x71e00005,false},
 {"near",PowerBindingId::Near,{},{},0x71e00006,false},
 {"far",PowerBindingId::Far,{},{},0x71e00007,false},
 {"push",PowerBindingId::Push,{},{},0x71e00004,false},
 {"teleport",PowerBindingId::Teleport,{},{},0x71e00009,false},
 {"slam",PowerBindingId::Slam,{},{},0x71e0000f,false},
 {"lightning",PowerBindingId::Lightning,{},{},0x71e00012,false},
 // Space dashes in the air (the LB+RB chord still works but is not shown).
 {"dash",std::nullopt,"INPUT_JUMP",{},0x71e0000e,false},
 {"holster",PowerBindingId::Unequip,{},{},0x71e00008,false},
 {"jump",std::nullopt,"INPUT_JUMP",{},0x71e00010,true},
 {"animal_attack",std::nullopt,"INPUT_ATTACK",{},0x71e0000b,true},
 {"animal_melee",std::nullopt,"INPUT_MELEE_ATTACK",{},0x71e0000b,true},
 {"air_dash",PowerBindingId::Dash,{},{},0x71e0000e,false},
 {"fly",std::nullopt,"INPUT_FRONTEND_ACCEPT","",0x71e0000c,false},
 {"land",std::nullopt,"INPUT_FRONTEND_ACCEPT","",0x71e0000d,false},
 {"animal_charge",std::nullopt,"INPUT_FRONTEND_RB","INPUT_FRONTEND_CANCEL",0x71e0000a,false},
}};
inline std::optional<std::size_t> hint_action_index(std::string_view name){for(std::size_t i=0;i<hint_actions.size();++i)if(hint_actions[i].name==name)return i;return {};}
struct HintRow {std::string id;std::size_t action{};std::uint32_t label{},require{},forbid{};int order{};bool enabled{true};std::string input,extra;};
struct HintOptions {std::size_t max_visible{6};bool contextual{true},one_per_button{};unsigned poll_ms{150},show_after_ms{100},hide_after_ms{250};float teleport_max_metres{2000};std::size_t contextual_limit{NativeGameplayPrompts::contextual_capacity};unsigned min_change_ms{400};};
inline std::size_t hint_visible_limit(const HintOptions& o,bool contextual){return contextual?std::min({o.max_visible,o.contextual_limit,NativeGameplayPrompts::contextual_capacity}):o.max_visible;}
struct HintProfile {HintOptions options;std::vector<HintRow> rows;};
inline constexpr std::size_t hint_row_limit=32;

inline bool hint_input_name(std::string_view name){
 if(name.size()<7||name.size()>64||!name.starts_with("INPUT_"))return false;
 return std::all_of(name.begin(),name.end(),[](char c){return (c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_';});
}
inline std::string_view hint_input(const HintRow& row,bool holding=false){
 const auto& info=hint_actions[row.action];
 // Native sorting breaks ties every frame. Use a distinct primary
 // control for each row. The actual Lightning chord accepts either order.
 if(info.binding==PowerBindingId::Lightning)return power_binding(*info.binding).extra;
 if(holding&&info.name=="air_dash")return "INPUT_FRONTEND_RDOWN";
 if(info.binding)return power_binding(*info.binding).native;
 return info.game_owned&&!row.input.empty()?std::string_view(row.input):info.input;
}
inline std::string_view hint_extra(const HintRow& row,bool holding=false){
 const auto& info=hint_actions[row.action];
 if(info.binding==PowerBindingId::Lightning)return power_binding(*info.binding).native;
 if(holding&&info.name=="air_dash")return {};
 if(info.binding)return power_binding(*info.binding).extra;
 return info.game_owned&&!row.input.empty()?std::string_view(row.extra):info.extra;
}
inline std::array<std::uint32_t,2> hint_controls(const HintRow& row,bool holding=false){
 const auto input=hint_input(row,holding),extra=hint_extra(row,holding);
 return {static_cast<std::uint32_t>(engine_hash(input)),extra.empty()?0u:static_cast<std::uint32_t>(engine_hash(extra))};
}
// Pad names for status text only. The keyboard glyph is the game's own key.
inline std::string hint_button_name(std::string_view input){
 static constexpr std::array<std::pair<std::string_view,std::string_view>,8> pad{{{"INPUT_FRONTEND_Y","Y"},{"INPUT_FRONTEND_X","X"},{"INPUT_FRONTEND_ACCEPT","A"},{"INPUT_FRONTEND_CANCEL","B"},{"INPUT_FRONTEND_LB","LB"},{"INPUT_FRONTEND_RB","RB"},{"INPUT_FRONTEND_LT","LT"},{"INPUT_FRONTEND_RT","RT"}}};
 if(input=="INPUT_FRONTEND_RDOWN")return "A";
 for(const auto& [name,button]:pad)if(name==input)return std::string(button);
 std::string out(input.starts_with("INPUT_")?input.substr(6):input);
 for(auto& c:out)c=c=='_'?' ':static_cast<char>(c>='A'&&c<='Z'?c-'A'+'a':c);
 return out;
}
inline std::string hint_buttons(const HintRow& row,bool holding=false){const auto extra=hint_extra(row,holding);return extra.empty()?hint_button_name(hint_input(row,holding)):hint_button_name(hint_input(row,holding))+" + "+hint_button_name(extra);}

inline bool hint_parse_when(const std::vector<std::string>& when,std::uint32_t& require,std::uint32_t& forbid,std::string& error){
 require=forbid=0;
 for(const auto& raw:when){
  const bool negate=raw.starts_with("!");const std::string_view name=negate?std::string_view(raw).substr(1):std::string_view(raw);
  const auto at=std::find(hint_flag_names.begin(),hint_flag_names.end(),name);
  if(at==hint_flag_names.end()){error="unknown condition \""+raw+"\"";return false;}
  (negate?forbid:require)|=1u<<static_cast<unsigned>(at-hint_flag_names.begin());
 }
 if(require&forbid){error="a condition is both required and excluded";return false;}
 return true;
}
inline std::vector<std::string> hint_when(const HintRow& row){
 std::vector<std::string> out;
 for(std::size_t i=0;i<hint_flag_names.size();++i){if(row.require&(1u<<i))out.emplace_back(hint_flag_names[i]);if(row.forbid&(1u<<i))out.push_back("!"+std::string(hint_flag_names[i]));}
 return out;
}
inline HintProfile previous_hint_profile(){
 HintProfile profile;int order=0;
 const auto add=[&](std::string_view action,std::vector<std::string> when){
  HintRow row;row.id=std::string(action);row.action=*hint_action_index(action);row.label=hint_actions[row.action].label;row.order=order+=10;
  std::string error;hint_parse_when(when,row.require,row.forbid,error);profile.rows.push_back(std::move(row));
 };
 add("drop",{"equipped","holding"});add("throw",{"equipped","holding"});
 add("near",{"equipped","holding"});add("far",{"equipped","holding"});add("pull",{"equipped","holding"});add("push",{"equipped","holding"});
 add("grab",{"equipped","!holding","!airborne","aim_grabbable"});add("teleport",{"equipped","!holding","!airborne","aim_surface"});add("dash",{"equipped","dash_ready"});
 add("jump",{"equipped","jump_ready"});add("lightning",{"equipped","!holding"});add("blast",{"equipped","!holding"});add("slam",{"equipped","!holding"});add("holster",{"equipped"});
 add("animal_attack",{"animal","!equipped"});add("animal_melee",{"animal_combat","!equipped"});add("animal_charge",{"animal_charge","!equipped"});
 return profile;
}
// Keep the four base bindings stable. Only conflicting chords need the contextual list.
inline HintProfile default_hint_profile(){
 auto profile=previous_hint_profile();
 auto& rows=profile.rows;
 std::erase_if(rows,[](const HintRow& row){return row.id=="teleport"||row.id=="jump"||row.id=="holster"||row.id=="dash";});
 int order=0;
 for(auto& row:rows){
  if(row.id=="grab"){row.require=hint_bit(HintFlag::Equipped);row.forbid=hint_bit(HintFlag::Holding);}
  if(row.id=="blast")row.order=10;
  else if(row.id=="slam")row.order=20;
  else if(row.id=="grab")row.order=30;
  else if(row.id=="lightning")row.order=40;
  else row.order=50+(order+=10);
 }
 const auto air=hint_bit(HintFlag::Equipped)|hint_bit(HintFlag::Airborne);
 const auto add=[&](std::string name,std::uint32_t need,std::uint32_t exclude,int rank){
  HintRow r;r.id=name;r.action=*hint_action_index(name);r.label=hint_actions[r.action].label;
  r.order=rank;r.require=air|need;r.forbid=exclude;rows.push_back(r);
 };
 add("air_dash",hint_bit(HintFlag::DashReady),0,220);
 add("fly",hint_bit(HintFlag::CanFly),hint_bit(HintFlag::Flying),230);
 add("land",hint_bit(HintFlag::Flying),0,230);
 std::stable_sort(rows.begin(),rows.end(),[](const auto& a,const auto& b){return a.order<b.order;});
 return profile;
}
inline std::optional<HintProfile> parse_hint_profile(std::string_view text,std::string& error){
 json::Value root;
 try{root=json::parse(text,65536);}catch(const std::exception&){error="the file is not valid JSON";return {};}
 if(!std::holds_alternative<json::Value::Object>(root.data)){error="the file must hold one JSON object";return {};}
 if(root.get("version")&&root.get("version")->number(0)!=1){error="version must be 1";return {};}
 HintProfile profile;
 if(const auto* o=root.get("options")){
  const auto number=[&](const char* key,double low,double high,double fallback)->std::optional<double>{
   const auto* v=o->get(key);if(!v)return fallback;const auto n=v->number(-1);
   if(!std::holds_alternative<double>(v->data)||n<low||n>high){error=std::string("options.")+key+" must be between "+std::to_string(static_cast<int>(low))+" and "+std::to_string(static_cast<int>(high));return {};}
   return n;
  };
  const auto flag=[&](const char* key,bool fallback)->std::optional<bool>{
   const auto* v=o->get(key);if(!v)return fallback;
   if(!std::holds_alternative<bool>(v->data)){error=std::string("options.")+key+" must be true or false";return {};}
   return v->boolean();
  };
  const auto max=number("max_visible",1,12,6),poll=number("poll_ms",50,1000,150),show=number("show_after_ms",0,2000,100),hide=number("hide_after_ms",0,2000,250),range=number("teleport_max_metres",5,20000,2000);
  const auto limit=number("contextual_limit",1,12,static_cast<double>(NativeGameplayPrompts::contextual_capacity)),change=number("min_change_ms",0,3000,400);
  const auto contextual=flag("contextual",true),one=flag("one_per_button",false);
  if(!max||!poll||!show||!hide||!range||!limit||!change||!contextual||!one)return {};
  profile.options={static_cast<std::size_t>(*max),*contextual,*one,static_cast<unsigned>(*poll),static_cast<unsigned>(*show),static_cast<unsigned>(*hide),static_cast<float>(*range),std::min(NativeGameplayPrompts::contextual_capacity,static_cast<std::size_t>(*limit)),static_cast<unsigned>(*change)};
 }
 const auto* hints=root.get("hints");const auto* list=hints?std::get_if<json::Value::Array>(&hints->data):nullptr;
 if(!list){error="\"hints\" must be a list";return {};}
 if(list->size()>hint_row_limit){error="at most 32 hints";return {};}
 for(std::size_t i=0;i<list->size();++i){
  const auto& entry=(*list)[i];const auto where="hint "+std::to_string(i+1)+": ";
  if(!std::holds_alternative<json::Value::Object>(entry.data)){error=where+"must be an object";return {};}
  HintRow row;
  const auto action=entry.get("action")?entry.get("action")->text():std::string{};const auto index=hint_action_index(action);
  if(!index){error=where+"unknown action \""+action+"\"";return {};}
  row.action=*index;row.id=entry.get("id")?entry.get("id")->text():action;
  if(row.id.empty()||row.id.size()>32||!std::all_of(row.id.begin(),row.id.end(),[](char c){return (c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='_';})){error=where+"id must be 1-32 lowercase letters, digits or _";return {};}
  for(const auto& other:profile.rows)if(other.id==row.id){error=where+"id \""+row.id+"\" is used twice";return {};}
  row.label=hint_actions[row.action].label;
  if(const auto* label=entry.get("label")){
   const auto at=std::find(hint_label_names.begin(),hint_label_names.end(),label->text());
   if(at==hint_label_names.end()){error=where+"label must be one of the built-in prompt labels";return {};}
   row.label=hint_label_base+static_cast<std::uint32_t>(at-hint_label_names.begin());
  }
  std::vector<std::string> when;
  if(const auto* w=entry.get("when")){
   const auto* items=std::get_if<json::Value::Array>(&w->data);
   if(!items||items->size()>hint_flag_names.size()*2){error=where+"\"when\" must be a short list of conditions";return {};}
   for(const auto& item:*items){if(!std::holds_alternative<std::string>(item.data)){error=where+"conditions are strings";return {};}when.push_back(item.text());}
  }
  std::string why;if(!hint_parse_when(when,row.require,row.forbid,why)){error=where+why;return {};}
  if(const auto* order=entry.get("order"))row.order=static_cast<int>(std::clamp(order->number(0),-1000.,1000.));else row.order=static_cast<int>(i+1)*10;
  if(const auto* enabled=entry.get("enabled"))row.enabled=enabled->boolean(true);
  if(entry.get("input")||entry.get("with")){
   if(!hint_actions[row.action].game_owned){error=where+"\""+action+"\" uses the button that fires the power; only jump and animal attacks accept \"input\"";return {};}
   row.input=entry.get("input")?entry.get("input")->text():std::string(hint_actions[row.action].input);
   row.extra=entry.get("with")?entry.get("with")->text():std::string{};
   if(!hint_input_name(row.input)||(!row.extra.empty()&&!hint_input_name(row.extra))){error=where+"inputs are INPUT_ names";return {};}
  }
  if((action=="land"||action=="fly"||action=="air_dash")&&row.label!=hint_actions[row.action].label){
   error=where+"flight hints use the label for the actual command";return {};
  }
  profile.rows.push_back(std::move(row));
 }
 return profile;
}
// Profiles generated before the Lightning label have no slot for it.
// Insert ahead of Blast in memory only. An explicit row (even disabled)
// wins, as do custom profiles that omit Blast or have no room.
inline void include_lightning_hint(HintProfile& profile){
 const auto action=*hint_action_index("lightning");
 if(profile.rows.size()>=hint_row_limit||std::any_of(profile.rows.begin(),profile.rows.end(),[&](const auto& r){return r.id=="lightning"||r.action==action;}))return;
 const auto blast=*hint_action_index("blast");
 const auto at=std::find_if(profile.rows.begin(),profile.rows.end(),[&](const auto& r){return r.action==blast;});
 if(at==profile.rows.end())return;
 HintRow row;row.id="lightning";row.action=action;row.label=hint_actions[action].label;row.order=at->order;
 row.require=hint_bit(HintFlag::Equipped);row.forbid=hint_bit(HintFlag::Holding);
 profile.rows.insert(at,std::move(row));
}
// One hint per line so the file stays easy to edit by hand.
inline std::string hint_profile_text(const HintProfile& profile){
 const auto& o=profile.options;
 std::string out="{\n  \"schema\": \"ProjectMandy.ControlHints\",\n  \"version\": 1,\n  \"options\": {\"max_visible\": "+std::to_string(o.max_visible)+", \"contextual\": "+(o.contextual?"true":"false")+", \"one_per_button\": "+(o.one_per_button?"true":"false")
  +", \"contextual_limit\": "+std::to_string(o.contextual_limit)+", \"poll_ms\": "+std::to_string(o.poll_ms)+", \"show_after_ms\": "+std::to_string(o.show_after_ms)+", \"hide_after_ms\": "+std::to_string(o.hide_after_ms)+", \"teleport_max_metres\": "+std::to_string(static_cast<int>(o.teleport_max_metres))+", \"min_change_ms\": "+std::to_string(o.min_change_ms)+"},\n  \"hints\": [\n";
 for(std::size_t i=0;i<profile.rows.size();++i){
  const auto& row=profile.rows[i];std::string when;for(const auto& w:hint_when(row))when+=(when.empty()?"":", ")+json::quote(w);
  out+="    {\"id\": "+json::quote(row.id)+", \"action\": "+json::quote(hint_actions[row.action].name)+", \"label\": "+json::quote(hint_label_name(row.label))+", \"when\": ["+when+"], \"order\": "+std::to_string(row.order)+(row.enabled?"":", \"enabled\": false");
  if(!row.input.empty())out+=", \"input\": "+json::quote(row.input)+(row.extra.empty()?"":", \"with\": "+json::quote(row.extra));
  out+=i+1<profile.rows.size()?"},\n":"}\n";
 }
 return out+"  ]\n}\n";
}

// Only migrate our generated rows. User conditions, ordering, label
// changes, disabled rows and custom bindings always take precedence.
inline void migrate_power_hints(HintProfile& profile){
 auto prior=previous_hint_profile();
 auto old=prior;
 std::erase_if(old.rows,[](const auto& r){return r.id=="lightning";});
 for(std::size_t i=0;i<old.rows.size();++i)old.rows[i].order=10*static_cast<int>(i+1);
 prior.options=old.options=profile.options;
 const auto saved=hint_profile_text(profile);
 if(saved==hint_profile_text(prior)||saved==hint_profile_text(old)){
  auto next=default_hint_profile();next.options=profile.options;profile=std::move(next);
 }else include_lightning_hint(profile);
}
// Each poll sees raw readings; a noisy flag must hold its new value for the
// configured time before the hint set follows it.
class HintFlagFilter {
 std::uint32_t stable_{},pending_{};std::array<std::uint64_t,hint_flag_names.size()> since_{};bool primed_{};
public:
 std::uint32_t update(std::uint32_t raw,std::uint64_t now,unsigned show_after,unsigned hide_after){
  if(!primed_){stable_=raw&~hint_noisy_flags;pending_=0;primed_=true;}
  for(std::size_t i=0;i<since_.size();++i){
   const std::uint32_t bit=1u<<i;const bool want=(raw&bit)!=0,have=(stable_&bit)!=0;
   if(!(hint_noisy_flags&bit)||want==have){stable_=want?stable_|bit:stable_&~bit;pending_&=~bit;continue;}
   if(!(pending_&bit)){pending_|=bit;since_[i]=now;}
   if(now-since_[i]>=(want?show_after:hide_after)){stable_^=bit;pending_&=~bit;}
  }
  return stable_;
 }
 std::uint32_t stable()const{return stable_;}
 void reset(){stable_=pending_=0;since_.fill(0);primed_=false;}
};
struct HintSelection {std::vector<NativeGameplayPromptSpec> specs;std::vector<std::size_t> rows;std::vector<std::string> reasons;};
inline HintSelection select_hints(const HintProfile& profile,std::uint32_t flags,std::uint32_t qualified,std::uint64_t process,const std::vector<std::uint32_t>& refused={}){
 HintSelection out;out.reasons.assign(profile.rows.size(),{});
 std::vector<std::size_t> order(profile.rows.size());for(std::size_t i=0;i<order.size();++i)order[i]=i;
 std::stable_sort(order.begin(),order.end(),[&](std::size_t a,std::size_t b){return profile.rows[a].order<profile.rows[b].order;});
 const bool contextual=profile.options.contextual&&(flags&hint_bit(HintFlag::Equipped));
 const auto extra=[](const HintRow& row){const auto name=hint_actions[row.action].name;return name=="fly"||name=="land"||name=="air_dash";};
 std::stable_partition(order.begin(),order.end(),[&](auto i){return !extra(profile.rows[i]);});
 // In this profile Grab and Drop are independent of every shoulder
 // chord. Keep Y ordinary even on the ground so takeoff never replaces it.
 const bool split=contextual&&std::any_of(profile.rows.begin(),profile.rows.end(),[](const auto& row){
  return row.enabled&&hint_actions[row.action].name=="air_dash";
 });
 std::size_t air_count=0,shared_count=0;
 for(const auto index:order){
  const auto& row=profile.rows[index];auto& why=out.reasons[index];const auto& info=hint_actions[row.action];
  if(!row.enabled){why="off in the hint file";continue;}
  for(std::size_t f=0;f<hint_flag_names.size()&&why.empty();++f){
   if((row.require&(1u<<f))&&!(flags&(1u<<f)))why="needs "+std::string(hint_flag_names[f]);
   else if((row.forbid&(1u<<f))&&(flags&(1u<<f)))why="hidden while "+std::string(hint_flag_names[f]);
  }
  if(!why.empty())continue;
  if(info.binding&&!(qualified&power_binding_bit(*info.binding))){why="power not qualified this session";continue;}
  const bool held=(flags&hint_bit(HintFlag::Holding))!=0;
  const auto controls=hint_controls(row,held);
  if(std::find(refused.begin(),refused.end(),controls[0])!=refused.end()||(controls[1]&&std::find(refused.begin(),refused.end(),controls[1])!=refused.end())){why="the game refused this button";continue;}
  if(profile.options.one_per_button){
   std::string owner;
   for(std::size_t k=0;k<out.rows.size()&&owner.empty();++k){const auto other=hint_controls(profile.rows[out.rows[k]],held);for(const auto c:controls)if(c&&(c==other[0]||c==other[1]))owner=profile.rows[out.rows[k]].id;}
   if(!owner.empty()){why="button already shown by "+owner;continue;}
  }
  const bool flight=extra(row);
  if(flight&&air_count>=2){why="flight controls already shown";continue;}
  if(const auto limit=hint_visible_limit(profile.options,contextual&&!flight);out.specs.size()>=limit){why=contextual&&limit<profile.options.max_visible?"over the contextual limit of "+std::to_string(limit):"over the limit of "+std::to_string(limit)+" hints";continue;}
  if(flight)++air_count;
  const bool grip=split&&(info.name=="grab"||info.name=="drop")&&row.label==info.label;
  const bool dash=split&&info.name=="air_dash"&&row.label==info.label&&shared_count<hint_visible_limit(profile.options,true);
  const bool shared=(contextual&&!flight&&!grip)||dash;
  shared_count+=shared;
  out.specs.push_back({controls[0],{row.label,process,true},{controls[1],0,0},shared,flight,grip});
  out.rows.push_back(index);
 }
 return out;
}
}
