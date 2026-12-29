#include "../src/trainer/gameplay_controls_hud.hpp"
#include "../src/trainer/native_gameplay_prompts.hpp"
#include "../src/trainer/native_control_hints.hpp"
#include "../src/trainer/native_prompt_readback.hpp"
#include "../src/trainer/keyboard_bindings.hpp"
#include <cstring>
#include <source_location>
#include "../src/trainer/native_prompt_context.hpp"
#include <iostream>
#include <algorithm>
#include <map>
#include <stdexcept>
using namespace mandy;
struct PromptFixture final:NativePort {
 unsigned begun{},deleted{},calls{};bool accept=true,delete_completes=true,binding_accept=true;std::map<unsigned,bool> handles;
 std::map<unsigned,std::uint64_t> text;
 std::map<unsigned,std::uint64_t> identities;
 std::map<unsigned,std::uint64_t> categories;
 std::map<unsigned,std::vector<std::uint32_t>> control_actions;std::uint32_t reject_action{};
 bool attribute_available=true;std::map<unsigned,std::array<std::uint64_t,2>> attributes;std::vector<std::pair<std::string,std::uint32_t>> events;
 bool available(std::string_view name)const override{return name!="_UI_PROMPT_SET_ATTRIBUTE"||attribute_available;}
 Slots call(std::string_view name,std::initializer_list<std::uint64_t> raw)override{
  ++calls;const std::vector<std::uint64_t> args(raw);events.emplace_back(name,args.empty()?0:static_cast<std::uint32_t>(args[0]));
  if(name=="_UI_PROMPT_REGISTER_BEGIN"){const auto h=++begun;handles[h]=accept;return {h};}
  if(name=="_UI_PROMPT_IS_VALID")return {handles[static_cast<unsigned>(args[0])]?1ull:0ull};
  if(name=="_UI_PROMPT_SET_ATTRIBUTE")attributes[static_cast<unsigned>(args[0])]={args[1],args[2]};
  if(name=="_UI_PROMPT_SET_TYPE")categories[static_cast<unsigned>(args[0])]=args[1];
  if(name=="_UI_PROMPT_SET_CONTROL_ACTION"){
   auto& actions=control_actions[static_cast<unsigned>(args[0])];
   if(!binding_accept||args[1]==reject_action||actions.size()>=4)return {4};
   const auto slot=actions.size();actions.push_back(static_cast<std::uint32_t>(args[1]));return {slot};
  }
  if(name=="_UI_PROMPT_DELETE"){++deleted;if(delete_completes)handles[static_cast<unsigned>(args[0])]=false;}
  if(name=="fixture.text"||name=="fixture.text.changed")text[static_cast<unsigned>(args[0])]=args[1];
  if(name=="fixture.identity")identities[static_cast<unsigned>(args[0])]=args[1];
  return {};
 }
};
int main(){try{
 unsigned n{};auto check=[&](bool b,std::source_location at=std::source_location::current()){++n;if(!b)throw std::runtime_error("HUD/prompt contract "+std::to_string(n)+" at line "+std::to_string(at.line()));};
 {
  unsigned enters{},leaves{};bool accepted=true,throws=false;std::optional<ScriptResourceOwnerObservation> observed=ScriptResourceOwnerObservation{7,9,0x20000,0x30000};
  NativePromptContextHooks hooks{[&](std::uint32_t p){++enters;return accepted&&p==9;},[&]{++leaves;},[&]()->std::optional<ScriptResourceOwnerObservation>{if(throws)throw std::runtime_error("fixture");return observed;}};
  {NativePromptContextScope scope(hooks,9);check(bool(scope)&&leaves==0&&scope.owner()->uid==7);}check(enters==1&&leaves==1);
  accepted=false;{NativePromptContextScope scope(hooks,9);check(!scope);}check(leaves==1);accepted=true;
  auto expected=observed;observed.reset();{NativePromptContextScope scope(hooks,9);check(!scope);}check(leaves==2);
  observed=expected;observed->resource_owner=0;{NativePromptContextScope scope(hooks,9);check(!scope);}check(leaves==3);
  observed=expected;observed->uid=8;{NativePromptContextScope scope(hooks,9,expected);check(!scope);}check(leaves==4);
  observed=expected;throws=true;{NativePromptContextScope scope(hooks,9);check(!scope);}check(leaves==5);throws=false;
  {NativePromptContextScope scope(hooks,9,expected);check(bool(scope));}check(leaves==6);
 }
 {
  constexpr auto dot=reticle_dot(.002f,.0036f);
  check(dot.x+dot.width*.5f==.5f&&dot.y+dot.height*.5f==.5f);
 }
 GameplayControlsHud s;
 check(gameplay_controls_hud(s).front().find("F2")!=std::string::npos);
 auto hints=gameplay_control_hints(s);check(hints.count==2);check(hints.controls()[0].key=="F2");
 s.equipped=true;hints=gameplay_control_hints(s);check(hints.count==4);check(hints.controls()[2].key=="F11");
 check(hints.controls()[0].key=="O"&&hints.controls()[0].label=="Grab");
 check(hints.controls()[1].key=="U"&&hints.controls()[1].label=="Force blast");
 s.held=true;hints=gameplay_control_hints(s);check(hints.count==5);
 check(hints.controls()[0].label=="Drop");check(hints.controls()[1].label=="Throw");
 check(hints.controls()[2].key=="N");check(hints.controls()[3].key=="PgUp / PgDn");check(hints.controls()[4].key=="F2");
 for(std::size_t i=0;i<hints.count;++i){const auto p=gameplay_control_placement(hints.controls()[i],i,hints.count);check(p.x>.5f&&p.x+p.key_width<.97f&&p.y>.75f&&p.y<.95f);}
 s.gamepad=true;hints=gameplay_control_hints(s);check(hints.gamepad);check(hints.controls()[0].key=="A");
 check(hints.controls()[1].key=="X");check(hints.controls()[2].key=="Y");check(hints.controls()[3].key=="LB / RB");check(hints.controls()[4].key=="B");
 s.pending=true;check(gameplay_control_hints(s).status=="Preparing target...");
 s.animal=true;s.animal_attack_verified=true;check(gameplay_control_hints(s).count==5);
 GameplayControlsHud animal;animal.animal_attack_ready=true;auto animal_hints=gameplay_control_hints(animal);check(animal_hints.controls()[0].key=="F12"&&animal_hints.controls()[0].label=="Animal charge");animal.gamepad=true;check(gameplay_control_hints(animal).controls()[0].key=="RB + B");
 check(powers_reticle_color(PowersReticleState::Neutral).a<1);check(powers_reticle_color(PowersReticleState::Valid).g==1);
 check(powers_reticle_color(PowersReticleState::Held).b==1);check(powers_reticle_color(PowersReticleState::Pending).r==1);
 PromptFixture fixture;NativeGameplayPrompts prompts(fixture);
 const NativeGameplayPromptOwner owner{1,2,3,4};
 NativeGameplayPromptContract contract{true,true,true,true,false,"fixture.text","fixture.identity"};
 // Invented IDs are not recovered game labels.
 constexpr std::uint32_t grab=0xf123abcd,blast=0xe56789ab;
 const std::vector<NativeGameplayPromptSpec> wanted{{11,{grab,1,true}},{12,{blast,1,true}}};
 check(!prompts.synchronize(owner,contract,wanted,true,true));check(fixture.calls==0);
 contract.placement=true;contract.contextual_coexistence_verified=true;
 check(prompts.synchronize(owner,contract,wanted,true,true));check(prompts.visible());check(fixture.begun==2);
 check(fixture.categories[1]==12&&fixture.categories[2]==12);
 check(fixture.text[1]==grab);check(fixture.text[2]==blast);
 check(fixture.identities[1]!=fixture.identities[2]);check(fixture.identities[1]==0x504d4e5000000001ULL);
 const auto calls=fixture.calls;check(prompts.synchronize(owner,contract,wanted,true,true));check(fixture.calls==calls);
 check(!prompts.synchronize(owner,contract,wanted,true,false));check(fixture.calls==calls);check(prompts.cleanup_pending());
 check(!prompts.synchronize(owner,contract,wanted,false,true));check(fixture.deleted==2);check(!prompts.cleanup_pending());
 check(prompts.synchronize(owner,contract,wanted,true,true));check(fixture.begun==4);
 fixture.delete_completes=false;check(!prompts.clear(true));const auto deleted=fixture.deleted;
 check(!prompts.clear(true));check(fixture.deleted==deleted);
 check(!prompts.synchronize({1,7,8,9},contract,wanted,true,true));check(fixture.begun==4);
 check(fixture.text[3]==grab);
 for(auto& item:fixture.handles)item.second=false;
 check(prompts.clear(true));check(!prompts.cleanup_pending());
 fixture.accept=false;check(!prompts.synchronize(owner,contract,wanted,true,true));const auto begun=fixture.begun;
 check(!prompts.synchronize(owner,contract,wanted,true,true));check(fixture.begun==begun);
 check(prompts.clear(true));
 check(!prompts.synchronize(owner,contract,{{0,{grab,1,true}}},true,true));check(fixture.begun==begun);
 for(const auto label:{NativeGameplayPromptLabel{},NativeGameplayPromptLabel{grab,1,false},NativeGameplayPromptLabel{grab,2,true}}){
  check(!prompts.synchronize(owner,contract,{{11,label}},true,true));check(fixture.begun==begun);
 }
 PromptFixture unclean;
 {NativeGameplayPrompts leaving(unclean);check(leaving.synchronize(owner,contract,wanted,true,true));check(!leaving.clear(false));}
 check(unclean.text[1]==grab); // teardown cannot leave an addon string pointer
 PromptFixture changed_contract;NativeGameplayPrompts refresh(changed_contract);
 check(refresh.synchronize(owner,contract,wanted,true,true));
 auto replacement_contract=contract;replacement_contract.text_setter="fixture.text.changed";
 check(refresh.synchronize(owner,replacement_contract,wanted,true,true));check(changed_contract.deleted==2&&changed_contract.begun==4);
 check(refresh.clear(true));
 PromptFixture rejected_binding;rejected_binding.binding_accept=false;NativeGameplayPrompts unavailable(rejected_binding);
 check(!unavailable.synchronize(owner,contract,wanted,true,true));check(!unavailable.visible());
 check(unavailable.clear(true));check(rejected_binding.deleted==1);
 auto invalid_type=contract;invalid_type.gameplay_type=32;PromptFixture bad_type;NativeGameplayPrompts invalid_prompt(bad_type);check(!invalid_prompt.synchronize(owner,invalid_type,wanted,true,true)&&bad_type.begun==0);
 using F=HintFlag;const auto profile=previous_hint_profile();
 const auto hash=[](std::string_view name){return static_cast<std::uint32_t>(engine_hash(name));};
 const auto bits=[](std::initializer_list<HintFlag> flags){std::uint32_t out{};for(const auto f:flags)out|=hint_bit(f);return out;};
 {
  const auto base=default_hint_profile();
  auto old=profile;migrate_power_hints(old);check(hint_profile_text(base)==hint_profile_text(old));
  auto own=profile;own.rows.front().enabled=false;migrate_power_hints(own);check(!own.rows.front().enabled);
  const auto choose=[&](std::initializer_list<F> flags){return select_hints(base,bits(flags),~0u,1).specs;};
  const auto floor=choose({F::Equipped});
  check(floor.size()==4&&floor[0].label.key==0x71e00004&&floor[1].label.key==0x71e0000f&&
        floor[2].label.key==0x71e00001&&floor[3].label.key==0x71e00012);
  const auto air=choose({F::Equipped,F::Airborne,F::CanFly,F::DashReady});
  const auto hover=choose({F::Equipped,F::Airborne,F::CanFly,F::DashReady,F::Flying});
  check(air.size()==6&&std::equal(floor.begin(),floor.end(),air.begin()));
  check(air[4].action==hash("INPUT_FRONTEND_LB")&&air[4].additional_actions[0]==hash("INPUT_FRONTEND_RB"));
  check(air[5].action==hash("INPUT_FRONTEND_ACCEPT")&&air[5].label.key==0x71e0000c&&hover[5].label.key==0x71e0000d);
  check(air[4].contextual_coexist&&!air[5].contextual_coexist);
  check(!floor[2].contextual_coexist&&floor[2].independent_grip);
  check(air[2].action==hash("INPUT_FRONTEND_Y")&&air[5].additional_actions[0]==0);
  auto forged=air;forged[2].action=hash("INPUT_FRONTEND_X");
  PromptFixture invalid_grip;NativeGameplayPrompts denied(invalid_grip);
  check(!denied.synchronize(owner,contract,forged,true,true)&&invalid_grip.begun==0);
  check(choose({F::Equipped,F::AimGrabbable,F::AimSurface,F::JumpReady})==floor);
  for(unsigned m=0;m<(1u<<hint_flag_names.size());++m){
   const auto all=select_hints(base,m,~0u,1).specs;
   for(std::size_t j=0;j<all.size();++j)
    check(std::none_of(all.begin(),all.begin()+j,[&](const auto& other){return other.action==all[j].action;}));
   check(all.size()<=6&&std::count_if(all.begin(),all.end(),[](const auto& a){return a.contextual_coexist;})<=4);
  }
  PromptFixture native;NativeGameplayPrompts rows(native);
  check(rows.synchronize(owner,contract,floor,true,true));
  const auto initial=rows.registrations();
  for(int tick=0;tick<50;++tick)check(rows.synchronize(owner,contract,tick%2?air:hover,true,true));
  check(native.begun==6&&native.deleted==0);
  check(rows.synchronize(owner,contract,floor,true,true)&&native.deleted==2);
  for(unsigned j=0;j<4;++j)check(rows.registrations()[j].handle==initial[j].handle);
  check(rows.clear(true)&&native.deleted==6);
  const auto held=choose({F::Equipped,F::Holding,F::Airborne,F::Flying,F::DashReady});
  check(held.size()==6&&held.front().label.key==0x71e00002);
  check(held[4].action==hash("INPUT_FRONTEND_RDOWN")&&held[4].additional_actions[0]==0);
  check(held.front().independent_grip&&held[4].contextual_coexist);
  check(rows.synchronize(owner,contract,held,true,true)&&rows.owned_count()==6);
  check(rows.clear(true));
  const auto five=choose({F::Equipped,F::Airborne,F::Flying});
  check(five.size()==5&&rows.synchronize(owner,contract,five,true,true));
  const auto land=rows.registrations().back().handle;
  native.reject_action=hash("INPUT_FRONTEND_RB");
  check(rows.synchronize(owner,contract,hover,true,true)&&rows.owned_count()==5);
  check(rows.registrations().back().handle==land&&native.handles[land]);
  const auto rejected_calls=native.calls;
  check(rows.synchronize(owner,contract,hover,true,true)&&native.calls==rejected_calls);
  check(rows.clear(true)&&std::none_of(native.handles.begin(),native.handles.end(),[](auto p){return p.second;}));
  std::string error;const auto parsed=parse_hint_profile(hint_profile_text(base),error);
  check(parsed&&hint_profile_text(*parsed)==hint_profile_text(base));
 }
 // Retain coverage for installations where only earlier powers qualify.
 const auto pick=[&](std::initializer_list<HintFlag> flags,std::uint32_t qualified=~power_binding_bit(PowerBindingId::Lightning)){return select_hints(profile,bits(flags),qualified,1).specs;};
 const auto row_of=[&](std::string_view id){for(std::size_t i=0;i<profile.rows.size();++i)if(profile.rows[i].id==id)return i;throw std::runtime_error("no hint row "+std::string(id));};
 {
  const auto row=row_of("lightning");
  check(hint_buttons(profile.rows[row])=="B + LB"&&hint_label_name(profile.rows[row].label)=="Lightning strike");
  for(const auto flags:{bits({F::Equipped}),bits({F::Equipped,F::AimSurface,F::AimGrabbable,F::JumpReady}),bits({F::Equipped,F::Airborne,F::DashReady})}){
   const auto active=select_hints(profile,flags,0xffffffffu,1);
   check(active.specs.size()==4&&std::count_if(active.specs.begin(),active.specs.end(),[&](const auto& spec){
    return spec.label.key==0x71e00012&&spec.action==hash("INPUT_FRONTEND_CANCEL")&&spec.additional_actions[0]==hash("INPUT_FRONTEND_LB");
   })==1);
  }
  auto legacy=profile;legacy.rows.erase(legacy.rows.begin()+row);
  include_lightning_hint(legacy);check(legacy.rows.size()==profile.rows.size()&&legacy.rows[row].id=="lightning");
  legacy.rows[row].enabled=false;include_lightning_hint(legacy);
  check(legacy.rows.size()==profile.rows.size()&&!legacy.rows[row].enabled);
 }
 // Grab and teleport appear only when the aim has something to act on.
 const auto powers=pick({F::Equipped,F::AimGrabbable,F::AimSurface});check(powers.size()==4);
 check(powers[0].action==hash("INPUT_FRONTEND_Y")&&powers[0].label.key==0x71e00001);
 check(powers[1].label.key==0x71e00009&&powers[1].action==hash("INPUT_FRONTEND_LB")&&powers[1].additional_actions[0]==hash("INPUT_FRONTEND_Y"));
 check(powers[2].action==hash("INPUT_FRONTEND_X")&&powers[2].label.key==0x71e00004);
 check(powers[3].label.key==0x71e0000f&&powers[3].action==hash("INPUT_FRONTEND_RB")&&powers[3].additional_actions[0]==hash("INPUT_FRONTEND_X"));
 const auto idle=pick({F::Equipped});check(idle.size()==3&&idle[0].label.key==0x71e00004&&idle[1].label.key==0x71e0000f&&idle[2].label.key==0x71e00008);
 const auto idle_why=select_hints(profile,bits({F::Equipped}),0xffffffffu,1).reasons;
 check(idle_why[row_of("grab")]=="needs aim_grabbable"&&idle_why[row_of("teleport")]=="needs aim_surface");
 const auto holding=pick({F::Equipped,F::Holding});check(holding.size()==4&&holding[0].label.key==0x71e00002&&holding[1].label.key==0x71e00003);
 check(holding[2].action==hash("INPUT_FRONTEND_LB")&&holding[3].action==hash("INPUT_FRONTEND_RB"));
 const auto attacking=pick({F::AnimalCombat});check(attacking.size()==1&&attacking[0].action==hash("INPUT_MELEE_ATTACK"));
 const auto selected_animal=pick({F::Animal,F::AnimalCombat,F::AnimalCharge});check(selected_animal.size()==3);
 check(selected_animal[0].action==hash("INPUT_ATTACK")&&selected_animal[0].label.key==0x71e0000b);
 check(selected_animal[1].action==hash("INPUT_MELEE_ATTACK")&&selected_animal[2].label.key==0x71e0000a);
 check(pick({F::Equipped,F::Animal,F::AnimalCombat,F::AnimalCharge}).size()==3);
 // No reachable context may ask the engine for more than four contextual prompts.
 for(std::uint32_t mask=0;mask<(1u<<hint_flag_names.size());++mask){const auto set=select_hints(profile,mask,0xffffffffu,1).specs;check(set.empty()||!set.front().contextual_coexist||set.size()<=NativeGameplayPrompts::contextual_capacity);}
 auto wide=profile;wide.options.max_visible=12;check(select_hints(wide,bits({F::Equipped,F::Holding}),0xffffffffu,1).specs.size()==4);
 wide.options.contextual=false;check(select_hints(wide,bits({F::Equipped,F::Holding}),0xffffffffu,1).specs.size()==7);
 wide.options.one_per_button=true;const auto unique=select_hints(wide,bits({F::Equipped,F::Holding}),0xffffffffu,1);check(unique.specs.size()==5&&unique.reasons[row_of("pull")]=="button already shown by drop"&&unique.reasons[row_of("push")]=="button already shown by throw");
 const auto jump=pick({F::Equipped,F::JumpReady});check(jump.size()==4&&jump[0].action==hash("INPUT_JUMP")&&jump[0].label.key==0x71e00010&&jump[1].label.key==0x71e00004);
 const auto aimed_jump=pick({F::Equipped,F::JumpReady,F::AimGrabbable,F::AimSurface});check(aimed_jump.size()==4&&aimed_jump[2].label.key==0x71e00010);
 const auto refused=select_hints(profile,bits({F::Equipped,F::JumpReady}),~power_binding_bit(PowerBindingId::Lightning),1,{hash("INPUT_JUMP")});check(refused.specs.size()==3&&refused.reasons[row_of("jump")]=="the game refused this button");
 // The hint file round-trips and refuses rows that would show a button the power does not use.
 std::string error;const auto parsed=parse_hint_profile(hint_profile_text(profile),error);check(parsed&&error.empty()&&parsed->rows.size()==profile.rows.size());
 for(std::size_t i=0;i<profile.rows.size();++i)check(parsed->rows[i].id==profile.rows[i].id&&parsed->rows[i].require==profile.rows[i].require&&parsed->rows[i].forbid==profile.rows[i].forbid&&parsed->rows[i].label==profile.rows[i].label&&parsed->rows[i].order==profile.rows[i].order);
 check(parsed->options.max_visible==6&&parsed->options.contextual_limit==4&&parsed->options.contextual&&parsed->options.poll_ms==150);
 auto raised=profile;raised.options.contextual_limit=6;const auto six=select_hints(raised,bits({F::Equipped,F::Holding}),0xffffffffu,1);check(six.specs.size()==4&&six.specs.back().contextual_coexist);
 const auto limited=select_hints(profile,bits({F::Equipped,F::Holding}),0xffffffffu,1);check(limited.reasons[row_of("pull")]=="over the contextual limit of 4");
 check(!parse_hint_profile(R"({"hints":[{"action":"grab","input":"INPUT_JUMP"}]})",error)&&error.find("fires the power")!=std::string::npos);
 check(!parse_hint_profile(R"({"hints":[{"action":"unbound"}]})",error)&&error.find("unknown action")!=std::string::npos);
 check(!parse_hint_profile(R"({"hints":[{"action":"grab","when":["aiming"]}]})",error)&&error.find("unknown condition")!=std::string::npos);
 check(!parse_hint_profile(R"({"hints":[{"action":"grab"},{"action":"grab"}]})",error)&&error.find("used twice")!=std::string::npos);
 check(!parse_hint_profile(R"({"hints":[{"action":"grab","label":"Grab it"}]})",error));
 check(!parse_hint_profile(R"({"options":{"max_visible":0},"hints":[]})",error)&&error.find("max_visible")!=std::string::npos);
 check(!parse_hint_profile("{",error));
 const auto renamed=parse_hint_profile(R"({"hints":[{"action":"jump","input":"INPUT_FRONTEND_ACCEPT","when":["equipped"]}]})",error);
 check(renamed&&hint_input(renamed->rows[0])=="INPUT_FRONTEND_ACCEPT"&&hint_buttons(renamed->rows[0])=="A");
 check(hint_buttons(profile.rows[row_of("teleport")])=="LB + Y");
 // Aim readings must settle before the set follows them; equip and hold apply at once.
 HintFlagFilter filter;const auto aim=bits({F::Equipped,F::AimGrabbable});
 check(filter.update(aim,1000,100,250)==bits({F::Equipped})&&filter.update(aim,1099,100,250)==bits({F::Equipped})&&filter.update(aim,1100,100,250)==aim);
 check(filter.update(bits({F::Equipped}),1200,100,250)==aim&&filter.update(bits({F::Equipped}),1449,100,250)==aim&&filter.update(bits({F::Equipped}),1450,100,250)==bits({F::Equipped}));
 check(filter.update(bits({F::Equipped,F::Holding}),1451,100,250)==bits({F::Equipped,F::Holding}));
 check(filter.update(bits({F::Equipped,F::AimGrabbable}),1500,100,250)==bits({F::Equipped})&&filter.update(bits({F::Equipped}),1550,100,250)==bits({F::Equipped}));
 auto bindings=KeyboardBindings::defaults();std::string why;check(bindings.get(KeyboardAction::Dash)==static_cast<std::uint32_t>('Y')&&bindings.get(KeyboardAction::Grab)==static_cast<std::uint32_t>('O'));
 check(!bindings.rebind("sandbox.key.dash",'F',why)&&why.find("stays with the game")!=std::string::npos);
 check(bindings.rebind("sandbox.key.dash",'O',why)==false);
 for(auto vk:{0x73,0x77,0x79,0xdb,0xdd,0xbf})check(!bindings.rebind("sandbox.key.dash",vk,why));
 check(bindings.rebind("sandbox.key.dash",0xbc,why)&&bindings.get(KeyboardAction::Dash)==0xbc&&bindings.caption("sandbox.key.dash")==",");
 const auto animal_actions=pick({F::AnimalCombat,F::AnimalCharge});check(animal_actions.size()==2);
 check(animal_actions[0].action==hash("INPUT_MELEE_ATTACK")&&animal_actions[0].label.key==0x71e0000b);
 check(animal_actions[1].action==hash("INPUT_FRONTEND_RB")&&animal_actions[1].additional_actions[0]==hash("INPUT_FRONTEND_CANCEL")&&animal_actions[1].label.key==0x71e0000a&&animal_actions[1].label.process==1);
 const auto charge_only=pick({F::AnimalCharge});check(charge_only.size()==1&&charge_only[0].action==hash("INPUT_FRONTEND_RB")&&charge_only[0].additional_actions[0]==hash("INPUT_FRONTEND_CANCEL"));
 const auto dash=pick({F::Equipped,F::Airborne,F::DashReady});check(dash.size()==4&&dash[0].label.key==0x71e0000e&&dash[0].action==hash("INPUT_JUMP"));
 check(pick({F::Equipped,F::Airborne,F::DashReady,F::AimGrabbable,F::AimSurface}).front().label.key==0x71e0000e);
 check(dash[1].label.key==0x71e00004&&dash[2].label.key==0x71e0000f&&dash[3].label.key==0x71e00008);
 // Grab and release edit the live handles. Same-button rows are retitled, not registered again.
 PromptFixture edit;NativeGameplayPrompts edited(edit);
 check(edited.synchronize(owner,contract,powers,true,true)&&edit.begun==4);
 const auto idle_rows=edited.registrations();const auto edit_begun=edit.begun,edit_deleted=edit.deleted;
 check(edited.synchronize(owner,contract,holding,true,true));
 check(edit.begun==edit_begun+2&&edit.deleted==edit_deleted+2&&edited.owned_count()==4);
 const auto held_rows=edited.registrations();
 check(held_rows[0].handle==idle_rows[0].handle&&edit.text[held_rows[0].handle]==holding[0].label.key);
 check(held_rows[1].handle==idle_rows[2].handle&&edit.text[held_rows[1].handle]==holding[1].label.key);
 const auto held_calls=edit.calls;check(edited.synchronize(owner,contract,holding,true,true)&&edit.calls==held_calls&&edit.begun==edit_begun+2);
 check(edited.synchronize(owner,contract,powers,true,true)&&edit.begun==edit_begun+4&&edit.deleted==edit_deleted+4);
 const auto restored=edited.registrations();
 check(restored[0].handle==idle_rows[0].handle&&restored[2].handle==idle_rows[2].handle);
 check(edit.text[restored[0].handle]==powers[0].label.key&&edit.text[restored[2].handle]==powers[2].label.key);
 const auto before_dash=edit.begun,before_dash_deleted=edit.deleted;check(edited.synchronize(owner,contract,dash,true,true)&&edit.begun==before_dash+2&&edit.deleted==before_dash_deleted+2);
 const auto dashed=edited.registrations();
 check(dashed[1].handle==restored[2].handle&&dashed[2].handle==restored[3].handle);
 PromptFixture delayed;NativeGameplayPrompts delayed_prompts(delayed);
 check(delayed_prompts.synchronize(owner,contract,holding,true,true)&&delayed.begun==4);
 delayed.delete_completes=false;const auto delayed_begun=delayed.begun;
 check(delayed_prompts.synchronize(owner,contract,powers,true,true)&&delayed.begun==delayed_begun+2&&delayed_prompts.visible());
 check(delayed_prompts.synchronize(owner,contract,powers,true,true)&&delayed.begun==delayed_begun+2);
 for(auto& item:delayed.handles)item.second=false;
 check(delayed_prompts.synchronize(owner,contract,powers,true,true)&&delayed.begun==delayed_begun+2&&delayed_prompts.owned_count()==4);
 // Ordinary prompts may use all twelve slots; contextual sets stop at the engine's four.
 auto ordinary=holding;for(auto& row:ordinary)row.contextual_coexist=false;
 PromptFixture complete_fixture;NativeGameplayPrompts complete_prompts(complete_fixture);check(complete_prompts.synchronize(owner,contract,ordinary,true,true));check(complete_prompts.requested_count()==4&&complete_prompts.owned_count()==4&&complete_fixture.begun==4);
 const auto unchanged=complete_fixture.calls;check(complete_prompts.synchronize(owner,contract,ordinary,true,true)&&complete_fixture.calls==unchanged);check(complete_prompts.clear(true)&&complete_fixture.deleted==4&&complete_prompts.owned_count()==0);
 auto capacity_set=ordinary;while(capacity_set.size()<12)capacity_set.push_back({static_cast<std::uint32_t>(1000+capacity_set.size()),{0x71e0000b,1,true},{},false});check(complete_prompts.synchronize(owner,contract,capacity_set,true,true)&&complete_prompts.owned_count()==12);check(complete_prompts.clear(true)&&complete_fixture.deleted==16);
 auto too_many=capacity_set;too_many.push_back(ordinary.front());check(!complete_prompts.synchronize(owner,contract,too_many,true,true)&&complete_fixture.begun==16);
 auto five=holding;five.push_back({hash("INPUT_FRONTEND_CANCEL"),{0x71e00008,1,true},{},true});check(five.size()==5&&!complete_prompts.synchronize(owner,contract,five,true,true)&&complete_fixture.begun==16);
 complete_prompts.set_contextual_limit(6);check(!complete_prompts.synchronize(owner,contract,five,true,true)&&complete_prompts.owned_count()==0);check(complete_prompts.clear(true));
 const auto unavailable_hints=pick({F::Equipped,F::Holding},power_binding_bit(PowerBindingId::Unequip));check(unavailable_hints.size()==1&&unavailable_hints[0].label.key==0x71e00008);
 const auto background_animal=native_animal_availability(true,true,false);check(background_animal.hud&&!background_animal.physical_input);
 const auto foreground_animal=native_animal_availability(true,true,true);check(foreground_animal.hud&&foreground_animal.physical_input);
 const auto menu_animal=native_animal_availability(true,false,true);check(!menu_animal.hud&&!menu_animal.physical_input);
 const auto absent_animal=native_animal_availability(false,true,true);check(!absent_animal.hud&&!absent_animal.physical_input);
 const auto background_hints=select_hints(profile,(background_animal.hud?bits({F::AnimalCombat,F::AnimalCharge}):0u),0xffffffffu,1).specs;check(background_hints.size()==2&&!background_animal.physical_input);
 check(pick({}).empty());
 // The exact contextual policy is uniform for powers, ordinary for animals.
 check(std::all_of(powers.begin(),powers.end(),[](const auto& v){return v.contextual_coexist;}));
 check(std::none_of(animal_actions.begin(),animal_actions.end(),[](const auto& v){return v.contextual_coexist;}));
 PromptFixture contextual;NativeGameplayPrompts contextual_set(contextual);
 auto without_contextual=contract;without_contextual.contextual_coexistence_verified=false;
 check(!contextual_set.synchronize(owner,without_contextual,powers,true,true)&&contextual.begun==0);
 contextual.attribute_available=false;check(!contextual_set.synchronize(owner,contract,powers,true,true)&&contextual.begun==0);contextual.attribute_available=true;
 auto mixed=powers;mixed.back().contextual_coexist=false;check(!contextual_set.synchronize(owner,contract,mixed,true,true)&&contextual.begun==0);
 check(contextual_set.synchronize(owner,contract,powers,true,true)&&contextual.attributes.size()==4);
 for(const auto& row:contextual_set.registrations()){
  check(row.requested.contextual_coexist&&row.contextual_attribute_submitted&&row.registration_complete);
  check(contextual.attributes[row.handle]==std::array<std::uint64_t,2>{37,1});
  const auto attribute=std::find(contextual.events.begin(),contextual.events.end(),std::pair<std::string,std::uint32_t>{"_UI_PROMPT_SET_ATTRIBUTE",row.handle});
  const auto ended=std::find(contextual.events.begin(),contextual.events.end(),std::pair<std::string,std::uint32_t>{"_UI_PROMPT_REGISTER_END",row.handle});
  check(attribute!=contextual.events.end()&&attribute<ended);
 }
 contextual.delete_completes=false;check(!contextual_set.synchronize({1,8,9,10},contract,animal_actions,true,true)&&contextual.begun==4);
 for(auto& [handle,valid]:contextual.handles){(void)handle;valid=false;}
 check(contextual_set.synchronize({1,8,9,10},contract,animal_actions,true,true)&&contextual.begun==6);
 for(const auto& row:contextual_set.registrations())check(!row.requested.contextual_coexist&&!row.contextual_attribute_submitted&&contextual.attributes.count(row.handle)==0);
 contextual.delete_completes=true;check(contextual_set.clear(true)&&contextual_set.registrations().empty());
 // Diagnostics preserve each requested record, including shared controls.
 // A successful registration is deliberately not a visibility observation.
 PromptFixture diagnostic;NativeGameplayPrompts inspected(diagnostic);
 const std::vector<NativeGameplayPromptSpec> shared{{11,{grab,1,true}},{12,{blast,1,true},{11,0,0}}};
 check(inspected.synchronize(owner,contract,shared,true,true));
 const auto native_calls=diagnostic.calls;auto snapshot=inspected.registrations();
 check(snapshot.size()==2&&snapshot[0].handle!=snapshot[1].handle);
 check(snapshot[0].registration_complete&&snapshot[1].registration_complete&&snapshot[1].state=="registered");
 check(snapshot[0].control_slots==std::array<int,4>{0,-1,-1,-1});
 check(snapshot[1].control_slots==std::array<int,4>{0,1,-1,-1});
 check(snapshot[1].requested.additional_actions[0]==11&&diagnostic.control_actions[snapshot[1].handle]==std::vector<std::uint32_t>{12,11});
 snapshot[1].requested.action=999;check(inspected.registrations()[1].requested.action==12&&diagnostic.calls==native_calls);
 diagnostic.delete_completes=false;check(!inspected.clear(true));snapshot=inspected.registrations();
 check(snapshot[0].owned&&snapshot[0].delete_submitted&&snapshot[0].registration_complete);
 for(auto& [handle,valid]:diagnostic.handles){(void)handle;valid=false;}
 check(inspected.clear(true)&&inspected.registrations().empty());
 PromptFixture partial;partial.reject_action=12;NativeGameplayPrompts partial_registration(partial);
 const std::vector<NativeGameplayPromptSpec> three{{11,{grab,1,true}},{12,{blast,1,true}},{13,{grab,1,true}}};
 check(!partial_registration.synchronize(owner,contract,three,true,true));const auto failures=partial_registration.registrations();
 check(failures.size()==3&&failures[0].registration_complete&&failures[0].state=="registered");
 check(!failures[1].registration_complete&&failures[1].state=="control_rejected"&&failures[1].control_slots[0]==4);
 check(failures[2].handle==0&&!failures[2].owned&&failures[2].state=="not_attempted");
 check(partial_registration.clear(true)&&partial_registration.registrations().empty());
 // Engine readback reads only our handles and reports a recycled record as unknown.
 {
  std::map<std::uint64_t,unsigned char> memory;const std::uint64_t base=0x140000000,pool=0x200000000,records=0x210000000,flags=0x220000000,object=0x230000000;
  const auto put=[&](std::uint64_t at,const void* data,std::size_t size){for(std::size_t i=0;i<size;++i)memory[at+i]=static_cast<const unsigned char*>(data)[i];};
  const auto put32=[&](std::uint64_t at,std::uint32_t v){put(at,&v,4);};const auto put64=[&](std::uint64_t at,std::uint64_t v){put(at,&v,8);};
  const std::vector<unsigned char> zeros(4096);put(base,zeros.data(),zeros.size());put(base,"MZ",2);put32(base+0x3c,0x80);put(base+0x80,"PE\0\0",4);put32(base+0x88,NativePromptReadback::build_key);put32(base+0xd0,0x1000000);
  put64(base+NativePromptReadback::pool_root,pool);put(pool,zeros.data(),0x38);put64(pool,records);put32(pool+8,0x40);put64(pool+0x28,flags);put32(pool+0x30,0x80000000u);
  const std::uint32_t handle=0x507;put32(flags+5*4,0x87000000u);put64(records+5*0x40+0x18,object);put64(object,base+0x1000);
  std::vector<unsigned char> block(0x130);std::memcpy(block.data(),"Grab",4);block[15]=0x84;put(object+NativePromptReadback::record_block,block.data(),block.size());
  NativePromptReadback readback([&](std::uint64_t at,void* out,std::size_t size){for(std::size_t i=0;i<size;++i){const auto it=memory.find(at+i);if(it==memory.end())return false;static_cast<unsigned char*>(out)[i]=it->second;}return true;},base);
  auto rows=readback.sample({handle},1000);check(rows.size()==1&&rows[0].read&&rows[0].reason==0&&rows[0].text=="Grab"&&rows[0].reason_changes==0);
  put32(object+NativePromptReadback::record_block+0x88,3);rows=readback.sample({handle},1100);check(rows[0].read&&rows[0].reason==3&&rows[0].reason_changes==1&&rows[0].record_changes==1);
  rows=readback.sample({handle},3200);check(rows[0].reason_changes==0);
  put32(flags+5*4,0x88000000u);rows=readback.sample({handle},3300);check(!rows[0].read&&rows[0].error=="handle recycled or freed");
  put32(base+0x88,1);NativePromptReadback other_build([&](std::uint64_t at,void* out,std::size_t size){for(std::size_t i=0;i<size;++i){const auto it=memory.find(at+i);if(it==memory.end())return false;static_cast<unsigned char*>(out)[i]=it->second;}return true;},base);
  check(!other_build.ready()&&!other_build.sample({handle},1)[0].read);
 }

 std::cout<<n<<" HUD and native-prompt CPU checks passed\n";
}catch(const std::exception& error){std::cerr<<error.what()<<"\n";return 1;}
}
