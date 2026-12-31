#include "../src/trainer/trainer_model.hpp"
#include "../src/trainer/startup_catalog_gate.hpp"
#include "../src/trainer/json.hpp"
#include "../src/trainer/script_task.hpp"
#include "../src/trainer/appearance_qualification.hpp"
#include "../src/trainer/outfit_descriptor.hpp"
#include "../src/trainer/outfit_preview.hpp"
#include "../src/trainer/appearance_watch.hpp"
#include "../src/trainer/composition_session.hpp"
#include <iostream>
#include <fstream>
#include <iterator>
#include <set>

namespace {
int checks{};
void check(bool pass,const char* message) { ++checks;if(!pass)throw std::runtime_error(message); }
struct Call {std::string name;std::vector<std::uint64_t> args;};
class Mock final:public mandy::NativePort {
public:
    std::set<std::string> missing;
    std::vector<Call> calls;
    mandy::Entity ped{0x1122334455667788ull,0xfedcba9876543210ull};
    mandy::Vec3 pos{10.5f,-3.f,9.25f};int health{42},cap{6},wanted{2},ammo{12};
    std::uint32_t character{0xd058819fu},outfit{0x80000001u};int alias_mode{};bool accept_outfit{true},model_valid{true},model_loaded{true};
    std::uint64_t model{0x95460bfdb3907738ull};
    mandy::Entity persistent{0x9988776655443322ull,0x123456789abcdef0ull},reference_ped{};
    bool preexisting_reference{true},persistent_valid{true},frozen{},damageable{true},invincible_masks_damage{},defer_thaw{},ignore_health_write{},ignore_damage_write{};
    std::uint32_t weather_prev{0x11111111u},weather_next{0x11111111u};bool weather_loaded{true},weather_frozen{};
    mandy::Entity vehicle{};std::vector<mandy::Entity> others;bool visible{true},hide_back{};int timecycle{-1},timecycle_next{7};
    bool available(std::string_view name)const override{return !missing.contains(std::string(name));}
    mandy::Slots call(std::string_view name,std::initializer_list<std::uint64_t> args)override{
        calls.push_back({std::string(name),args});auto& a=calls.back().args;mandy::Slots s{};
        if(name=="PLAYER_PED_ID")std::memcpy(s.data(),&ped,sizeof(ped));
        if(name=="SET_ENTITY_INVINCIBLE"&&a.at(2)&&invincible_masks_damage)damageable=false;
        if(name=="GET_ENTITY_CAN_BE_DAMAGED")s[0]=damageable;
        if(name=="SET_ENTITY_CAN_BE_DAMAGED"&&!ignore_damage_write)damageable=a.at(2)!=0;
        if(name=="GET_ENTITY_HEALTH")s[0]=static_cast<std::uint64_t>(health);
        if(name=="GET_ENTITY_MAX_HEALTH")s[0]=250;
        if(name=="SET_ENTITY_HEALTH"&&!ignore_health_write)health=static_cast<int>(a.at(2));
        if(name=="GET_MAX_WANTED_LEVEL")s[0]=static_cast<std::uint64_t>(cap);
        if(name=="SET_MAX_WANTED_LEVEL")cap=static_cast<int>(a.at(0));
        if(name=="GET_PLAYER_WANTED_LEVEL")s[0]=static_cast<std::uint64_t>(wanted);
        if(name=="CLEAR_PLAYER_WANTED_LEVEL")wanted=0;
        if(name=="GET_ENTITY_COORDS")std::memcpy(s.data(),&pos,sizeof(pos));
        if(name=="GET_ENTITY_HEADING")s[0]=mandy::fslot(1.25f);
        if(name=="SET_ENTITY_COORDS"){pos.x=mandy::float_value(a.at(2));pos.y=mandy::float_value(a.at(2)>>32);pos.z=mandy::float_value(a.at(3));}
        if(name=="GET_CURRENT_PED_WEAPON"){*reinterpret_cast<std::uint32_t*>(a.at(2))=0xabc01234u;s[0]=1;}
        if(name=="GET_PED_AMMO_TYPE_FROM_WEAPON")s[0]=0x98765432u;
        if(name=="GET_PED_AMMO_BY_TYPE")s[0]=static_cast<std::uint64_t>(ammo);
        if(name=="SET_PED_AMMO_BY_TYPE")ammo=static_cast<int>(a.at(3));
        if(name=="GET_ENTITY_MODEL")s[0]=model;
        if(name=="IS_MODEL_VALID"||name=="IS_MODEL_A_PED")s[0]=model_valid?1:0;
        if(name=="HAS_MODEL_LOADED")s[0]=model_loaded?1:0;
        if(name=="VI_GET_PERSISTENT_CHARACTER"&&preexisting_reference)std::memcpy(s.data(),&persistent,sizeof(persistent));
        if(name=="_CREATE_PERSISTENT_CHARACTER")std::memcpy(s.data(),&persistent,sizeof(persistent));
        if(name=="_IS_PERSISTENT_CHARACTER_VALID")s[0]=persistent_valid?1:0;
        if(name=="VI_GET_PERSCHAR_CHARACTER_HASH")s[0]=0x03a885e6;
        if(name=="_GET_PERSCHAR_PED_INDEX")std::memcpy(s.data(),&reference_ped,sizeof(reference_ped));
        if(name=="DOES_ENTITY_EXIST"||name=="IS_ENTITY_A_PED")s[0]=(a.size()>=2&&a[0]==ped.lo&&a[1]==ped.hi&&ped)||reference_ped?1:0;
        if(name=="DOES_ENTITY_EXIST"&&a.size()>=2){auto is=[&](mandy::Entity e){return e&&a[0]==e.lo&&a[1]==e.hi;};if(is(vehicle)||std::any_of(others.begin(),others.end(),is))s[0]=1;}
        if(name=="GET_VEHICLE_PED_IS_USING")std::memcpy(s.data(),&vehicle,sizeof(vehicle));
        if(name=="IS_ENTITY_VISIBLE")s[0]=visible;
        if(name=="SET_ENTITY_VISIBLE"&&!(a.at(2)&&hide_back))visible=a.at(2)!=0;
        if(name=="VI_RAISE_PLAYER_WANTED_LEVEL")wanted=static_cast<int>(a.at(2));
        if(name=="SET_TRANSITION_TIMECYCLE_MODIFIER")timecycle=timecycle_next++;
        if(name=="CLEAR_TIMECYCLE_MODIFIER")timecycle=-1;
        if(name=="GET_TIMECYCLE_MODIFIER_INDEX")s[0]=static_cast<std::uint64_t>(static_cast<std::int64_t>(timecycle));
        if(name=="_IS_ENTITY_FROZEN")s[0]=frozen;
        if(name=="FREEZE_ENTITY_POSITION"&&(a.at(2)||!defer_thaw))frozen=a.at(2)!=0;
        if(name=="HAS_COLLISION_LOADED_AROUND_ENTITY")s[0]=1;
        if(name=="SET_WEATHER_TYPE"&&weather_loaded)weather_prev=weather_next=static_cast<std::uint32_t>(a.at(0));
        if(name=="GET_PREV_WEATHER_TYPE_HASH_NAME")s[0]=weather_prev;
        if(name=="GET_NEXT_WEATHER_TYPE_HASH_NAME")s[0]=weather_next;
        if(name=="_SET_WEATHER_TYPE_FROZEN")weather_frozen=a.at(0)!=0;
        if(name=="GET_PLAYER_INDEX")s[0]=0;
        if(name=="VI_GET_PLAYER_CHARACTER_HASH")s[0]=static_cast<std::uint64_t>(static_cast<std::int64_t>(static_cast<std::int32_t>(character)));
        if(name=="_GET_PERSCHAR_OUTFIT")s[0]=static_cast<std::uint64_t>(static_cast<std::int64_t>(static_cast<std::int32_t>(outfit)));
        if(name=="_SET_PERSCHAR_OUTFIT"&&accept_outfit){if((a.at(1)==0xefe7506bu&&alias_mode==2)||(a.at(1)!=0xefe7506bu&&alias_mode==0))outfit=static_cast<std::uint32_t>(a.at(1));}
        return s;
    }
    int count(std::string_view name) const {return static_cast<int>(std::count_if(calls.begin(),calls.end(),[&](const Call& c){return c.name==name;}));}
};
void attack_loadout_menu_tests(){
    Mock m;mandy::Trainer t(m,{});unsigned calls{};
    t.configure_model_attacks([&]{++calls;return mandy::ActionResult{true,"queued exact model loadout"};});
    check(t.set_page("tools.live_tests.models")&&t.select("player.model.attacks"),"attack restoration is visible in shared Live Tests menu");
    check(!t.activate("player.model.attacks").ok&&calls==0,"attack installer respects explicit experimental opt-in");
    t.activate("settings.experimental");check(t.activate("player.model.attacks").ok&&calls==1,"shared menu and typed action dispatch the same single loadout intent");
}
void model_tests(){
    Mock m;std::string request;int value{};mandy::Trainer t(m,[&](const std::string& op,int v){request=op;value=v;return mandy::ActionResult{true,"queued"};});
    check(!t.open(),"default closed");check(t.page()=="root","root page");check(t.rows().size()==8,"eight primary categories");
    check(t.rows()[0].id=="character"&&t.rows()[1].id=="wardrobe"&&t.rows()[6].id=="behavior"&&t.rows()[6].label=="Character behavior"&&t.rows()[7].id=="tools","stable focused primary routes");
    check(t.activate("tools").ok&&t.activate("diagnostics").ok,"settings under Tools");t.back();check(t.page()=="tools.advanced","diagnostics returns to Tools / Advanced");t.back();check(t.page()=="tools","Advanced returns to Tools");t.set_page("root");
    t.move(-1);check(t.cursor()==7,"wrap backwards");t.move(1);check(t.cursor()==0,"wrap forwards");
    check(!t.set_page("unknown"),"unknown page refused");check(t.activate("player").ok&&t.page()=="player","page activation");
    check(t.select("player.health"),"select number");t.adjust(1);check(t.number("player.health")==210,"adjust numeric");
    check(!t.set_number("player.health",-5),"negative health refused");check(!t.set_number("player.health",std::nan("")),"nan refused");
    check(!t.set_number("player.health",251),"high health refused");check(!t.set_number("player.god",1),"toggle not numeric");
    check(!t.set_number("wanted.cap",3.5),"fractional integer selection refused");
    check(t.set_number("teleport.z",26.32)&&t.number("teleport.z")==26.32,"coordinates accept fractional position without relaxing integer controls");
    check(t.activate("player.heal").ok&&m.health==250,"health read/write");
    check(t.health_snapshot().available&&t.health_snapshot().current==250&&t.health_snapshot().maximum_available,"health refill publishes structured agreeing observation");
    const auto health_revision=t.health_snapshot().revision;
    check(t.activate("player.read").ok&&t.health_snapshot().revision>health_revision&&t.health_snapshot().actor.lo==m.ped.lo,"on-demand details refresh typed health for the same full actor");
    const auto revision=std::to_string(t.health_snapshot().revision);
    check(t.health_observation_matches(m.ped,std::to_string(m.ped.lo),std::to_string(m.ped.hi),revision),"SDK actor precondition accepts exact observation");
    check(!t.health_observation_matches({m.ped.lo+1,m.ped.hi},std::to_string(m.ped.lo),std::to_string(m.ped.hi),revision),"SDK actor precondition rejects handoff");
    check(!t.health_observation_matches(m.ped,std::to_string(m.ped.lo),std::to_string(m.ped.hi),"0"),"SDK actor precondition rejects stale revision");
    m.health=42;m.ignore_health_write=true;const auto before_health_failure=m.calls.size();
    check(!t.activate("player.heal").ok&&m.health==42,"Failed health readback is not successful-looking");
    unsigned health_writes{};for(std::size_t i=before_health_failure;i<m.calls.size();++i)health_writes+=m.calls[i].name=="SET_ENTITY_HEALTH";
    check(health_writes==1,"Unconfirmed health request is not automatically repeated");m.ignore_health_write=false;
    const auto& call=*std::find_if(m.calls.begin(),m.calls.end(),[](const Call& c){return c.name=="SET_ENTITY_HEALTH";});
    check(call.args.size()==7,"health argument width");check(call.args[0]==m.ped.lo&&call.args[1]==m.ped.hi,"full entity preserved");
    auto before=m.calls.size();m.missing.insert("SET_ENTITY_HEALTH");check(!t.activate("player.heal").ok,"missing gate");check(m.calls.size()==before,"missing gate invokes nothing");m.missing.clear();
    m.ped={};check(!t.activate("player.heal").ok&&!t.health_snapshot().available,"no player refuses refill and clears previous health observation");
    check(!t.activate("player.read").ok&&!t.health_snapshot().available,"missing player cannot reuse old typed health");m.ped={0x1122334455667788ull,0xfedcba9876543210ull};
    check(t.activate("player.god").ok&&t.toggled("player.god"),"god enabled");t.activate("player.god");check(!t.toggled("player.god"),"god disabled");
    before=m.calls.size();t.held_tick();check(m.calls.size()==before,"inactive hold calls nothing");
    check(t.set_number("wanted.cap",3),"wanted setting");check(t.activate("wanted.apply").ok&&m.cap==3,"wanted cap readback");
    check(!t.activate("wanted.never").ok,"no immunity claim without player-specific natives");
    t.update_classic_qualification({true,true,true,true,true,true,true,true,true});
    check(t.activate("wanted.never").ok,"Never wanted activated");check(m.cap==3&&m.wanted==0,"never wanted clears only the player");t.activate("wanted.never");check(m.cap==3,"previous cap restored exactly");
    check(!t.activate("teleport.restore").ok,"experimental gate");check(m.count("SET_ENTITY_COORDS")==0,"blocked teleport makes no mutation");
    t.activate("settings.experimental");check(!t.activate("teleport.restore").ok,"no position refused");t.activate("teleport.save");
    t.set_number("teleport.x",100);t.set_number("teleport.y",200);t.set_number("teleport.z",300);
    check(!t.activate("teleport.apply").ok&&m.count("SET_ENTITY_COORDS")==0,"raw XYZ also requires qualified navigation profile");t.configure_navigation([]{return true;});
    check(t.activate("teleport.apply").ok&&m.count("SET_ENTITY_COORDS")==0,"XYZ starts asynchronously without moving inside UI action");
    t.advance(100);check(m.frozen&&m.count("SET_ENTITY_COORDS")==0,"XYZ waits a later physical freeze acknowledgement");t.advance(200);
    check(m.pos.x==100&&m.pos.y==200&&m.pos.z==300,"vector packed in two cells with exact requested Z");
    for(unsigned i=1;i<=5;++i)t.advance(200+i*500);check(t.travel().verified(),"XYZ needs settled collision readback");
    check(t.activate("teleport.restore").ok&&m.pos.x==100,"saved return starts asynchronously");t.advance(2800);t.advance(2900);
    for(unsigned i=1;i<=5;++i)t.advance(2900+i*500);
    check(t.travel().verified()&&m.pos.x==10.5f&&m.pos.y==-3.f&&m.pos.z==9.25f,"saved position exact restoration through same pipeline");
    check(!t.activate("weapons.setammo").ok&&m.ammo==12&&m.count("SET_PED_AMMO_BY_TYPE")==0,"legacy ammo action cannot bypass qualified absolute transaction policies");
    check(!t.activate("weapons.give").ok,"unqualified weapon grant refused");check(!t.activate("vehicle.spawn").ok,"unqualified spawn refused");
    check(t.activate("save.snapshot").ok&&request=="snapshot","snapshot transport");t.set_number("save.health",170);t.activate("save.edithealth");check(request=="edit_health"&&value==170,"save health transport");
    t.set_number("save.money",12345);t.activate("save.editmoney");check(request=="edit_money"&&value==12345,"save money transport");
    t.activate("save.editammo");check(request=="edit_ammo"&&value==100,"save ammo transport");
    t.activate("save.outfit.costume_party");check(request=="edit_add_outfit:costume_party","saved-outfit preset transport");
    t.activate("save.outfit.colossus");check(request=="edit_add_outfit:colossus","Lucia saved-outfit preset transport");t.activate("save.apply");check(request=="apply_on_reload","reload is distinct explicit operation");
    check(!t.activate("mandy.apply").ok,"missing appearance adapter refused");check(!t.activate("not.a.feature").ok,"unknown feature refused");
    t.set_summary({"Lucia cash: 19667","Checking: 999885769","Family Savings: 1000000"});
    check(t.activate("save.review").ok&&t.page()=="inspection","inspection submenu opens");
    check(t.rows().size()==3&&t.rows()[1].label=="Checking: 999885769","all inspection lines retained");
    t.move(2);check(t.rows()[t.cursor()].label=="Family Savings: 1000000","summary lines scroll");
    t.show(true);t.back();check(t.page()=="saves"&&t.open(),"direct inspection returns to its logical Save tools parent");t.back();check(t.page()=="tools","Save tools returns to Tools");t.back();check(t.page()=="root"&&t.open(),"Back reaches root through logical parents");t.back();check(!t.open(),"back closes root");
}
void character_menu_contract_tests(){
    {
        Mock p;mandy::Trainer t(p,{});std::vector<std::uint32_t> requests;
        t.configure_story_switch([&](std::uint32_t id){requests.push_back(id);return mandy::ActionResult{true,"sent"};});
        t.advance(100);t.show(true);t.activate("character");
        check(t.activate("player.story.switch").ok&&!t.open()&&requests.empty(),"release the menu before dispatch");
        t.dispatch_story_switch(250,true);t.dispatch_story_switch(400,false);
        check(requests.empty()&&t.story_queued(),"defer until input release");
        t.dispatch_story_switch(450,true);t.dispatch_story_switch(480,true);
        check(requests.size()==1&&requests.back()==0x072b3ff4u,"one Jason switch");
        check(!t.activate("player.story.switch").ok&&requests.size()==1,"no second switch in flight");
        t.advance(750);check(t.switching_story(),"no success on submission");
        p.character=0x072b3ff4;t.advance(1000);t.advance(1250);
        check(!t.switching_story()&&t.activate("player.story.switch").ok,"confirmed Jason can request Lucia");
        t.dispatch_story_switch(1650,true);
        check(requests.back()==0xd058819fu,"target Lucia");
        t.advance(17000);check(!t.switching_story()&&requests.size()==2,"timeout without resubmission");
        t.activate("player.story.switch");p.character=0xd058819fu;t.dispatch_story_switch(17500,true);
        check(!t.switching_story()&&requests.size()==2,"no stale request after independent role change");
        t.advance(18000);t.activate("player.story.switch");t.dispatch_story_switch(21200,false);
        check(!t.switching_story()&&requests.size()==2,"stale queued switch expired");
        p.character=0;check(!t.activate("player.story.switch").ok&&requests.size()==2,"no switch for unknown story role");
    }
    Mock port;std::vector<std::string> actions;
    mandy::Trainer menu(port,{},{},[&](const std::string& id){actions.push_back(id);return mandy::ActionResult{id!="replacement.preserve.vicki",id=="replacement.preserve.vicki"?"Preserving Vicki clothes is unqualified":"accepted"};});
    menu.activate("settings.experimental");menu.activate("character");
    const auto has=[&](const char* id){return std::any_of(menu.rows().begin(),menu.rows().end(),[&](const auto& row){return row.id==id;});};
    check(menu.rows().size()==9&&has("player.story.switch")&&menu.rows()[0].id=="character.models"&&menu.rows()[1].id=="character.body"&&has("character.health")&&has("character.movement")&&!has("wanted")&&has("character.cheats")&&has("money")&&has("story")&&has("character_lab"),"Character presents Models first, then Body shape, Health, Movement and Advanced");
    menu.activate("money");
    menu.show(true);
    check(menu.activate("money.custom").ok&&menu.editing_amount(),"Custom money editor opens from Money");
    menu.amount_input("456",true,false);
    check(!menu.editing_amount()&&menu.live_money().selected(1)==456&&!menu.activate("money.add").ok,"Typing selects an amount without bypassing qualification");
    menu.activate("money.custom");menu.amount_input("2.1",true,false);
    check(!menu.editing_amount()&&menu.live_money().selected(1)==456,"Invalid custom amount leaves previous selection");
    menu.activate("money.custom");menu.amount_input("999",false,true);
    check(!menu.editing_amount()&&menu.live_money().selected(1)==456,"Cancel preserves the prior selection");
    menu.activate("money.custom");menu.show(false);menu.amount_input("777",true,false);
    check(!menu.editing_amount()&&menu.live_money().selected(1)==456,"Closing F4 discards unsubmitted text");
    menu.show(true);menu.select("money.amount");menu.adjust(1);
    check(menu.live_money().selected(2)==100000,"Left or Right selects a preset again");
    check(has("money.add")&&has("money.deposit")&&has("money.lock")&&has("saves.advanced")&&menu.page()=="money","Money holds the live rows and links the reload-applied save money editor");
    check(!menu.blocked(*std::find_if(menu.rows().begin(),menu.rows().end(),[](const auto& row){return row.id=="money.add";})).empty(),"live money stays blocked until the host and the receipt qualify it");
    menu.back();
    {const auto story=std::find_if(menu.rows().begin(),menu.rows().end(),[](const auto& row){return row.id=="story";});
     const auto& relationship=menu.rows("story.relationship");
     check(story!=menu.rows().end()&&menu.blocked(*story).empty()&&relationship.size()==4&&relationship.back().id=="story.relationship.lock"&&!menu.blocked(relationship[2]).empty()&&menu.rows("story.training.lucia").size()==8,"Story stats opens; unqualified edits explain why");
     const auto& progress=menu.rows("progress");
     check(std::none_of(progress.begin(),progress.end(),[](const auto& row){return row.id=="progress.stats";})&&std::any_of(progress.begin(),progress.end(),[](const auto& row){return row.id=="story";}),"Progress links the real story stats instead of the placeholder");}
    check(menu.activate("character.models").ok&&has("replacement.models")&&!has("replacement.model")&&has("mandy.autoreapply")&&!has("replacement.restoreoutfit"),"Models groups readable appearance selection and Keep selected look; legacy numeric selector stays hidden");
    check(menu.activate("replacement.models").ok&&has("replacement.choose.mandy")&&has("replacement.choose.vicki")&&has("replacement.choose.lucia")&&menu.page_title()=="Lucia appearance","native replacement picker contains named choices with no renderer-specific numeric names");
    check(menu.activate("replacement.choose.mandy").ok&&actions.back()=="mandy.keepclothes","named Mandy picker preserves existing clothing-backed action semantics");
    menu.activate("replacement.choose.lucia");check(actions.back()=="replacement.choose.lucia","direct Lucia return bypasses the binary replacement selector");
    const auto alias_count=actions.size();check(!menu.activate("replacement.choose.vicki").ok&&actions.size()==alias_count+1&&actions.back()=="replacement.preserve.vicki","named Vicki picker retains exact supported-backend failure without fallback");
    menu.activate("wardrobe");check(!has("replacement.restoreoutfit"),"Retired original outfit action is hidden under Wardrobe");menu.activate("character");
    check(!has("mandy.preview")&&!has("replacement.vicki")&&!has("replacement.off")&&!has("replacement.resolve")&&!has("mandy.persiststatus"),"Duplicate direct model/routing/details actions are hidden from Character");
    check(menu.set_number("replacement.model",0)&&menu.activate("replacement.model").ok&&actions.back()=="mandy.keepclothes","Default Mandy selection requests the source-backed preserving-clothes path");
    const auto count=actions.size();check(menu.set_number("replacement.model",1)&&!menu.activate("replacement.model").ok&&actions.size()==count+1&&actions.back()=="replacement.preserve.vicki","Unqualified Vicki preserves failure without silent Mandy or full-outfit fallback");
    {const auto prior=actions.size();check(!menu.activate("replacement.restoreoutfit").ok&&actions.size()==prior,"Retired original outfit cannot dispatch through a saved command");}
    check(menu.activate("replacement.off").ok&&actions.back()=="replacement.off","Hidden legacy resolver-off transport ID remains accepted");
    check(menu.activate("mandy.preview").ok&&actions.back()=="mandy.preview","Hidden legacy Mandy transport ID is preserved");
    check(port.calls.empty(),"Selecting menu actions alone does not perform native mutations in the model layer");
}
void original_clothes_keep_current_core_tests(){
    using namespace mandy;
    CompositionSubject original;original.ped={1,2};original.persona=3;original.model=4;original.process_token=5;
    original.parts={{10,1,100,0,CompositionKind::Identity,true},{20,2,200,0,CompositionKind::Clothing,true}};
    CompositionSession baseline;check(baseline.remember(original),"Original wardrobe snapshot captured before replacement");
    auto current=original;current.parts={{11,1,100,0,CompositionKind::Identity,true},{21,3,200,0,CompositionKind::Clothing,true}};
    const auto lookup=[&](std::uint32_t key,std::uint32_t state)->std::optional<CompositionPart>{for(const auto* source:{&original,&current})for(const auto& part:source->parts)if(part.key==key&&part.state==state)return part;return {};};
    check(baseline.remember(current),"Repeated same-subject selections do not overwrite original clothes");
    CompositionPlan plan;std::string why;
    check(baseline.restore(current,lookup,true,{},plan,why),"Captured original clothing can be planned against the current replacement core");
    const auto contains=[&](unsigned key){return std::any_of(plan.rows.begin(),plan.rows.end(),[&](const auto& row){return row.key==key;});};
    check(contains(11)&&contains(20)&&!contains(10)&&!contains(21),"Restoration preserves current replacement identity and restores only original clothes");
    auto other=current;other.ped.hi++;check(!baseline.restore(other,lookup,true,{},plan,why),"Original clothes cannot be blindly retargeted to another actor generation");
    CompositionSession absent;check(!absent.restore(current,lookup,true,{},plan,why),"Missing original snapshot fails without generating a fallback outfit");
}
void appearance_tests(){
    Mock m;bool permit=true;
    mandy::Trainer t(m,{},[&](int mode){m.calls.push_back({"HOST_APPEARANCE_MODE",{static_cast<std::uint64_t>(mode)}});if(!permit)return mandy::ActionResult{false,"mode refused"};m.alias_mode=mode;return mandy::ActionResult{true,"mode accepted"};});
    check(!t.activate("mandy.restore").ok,"restore without prior appearance refused");
    check(!t.activate("mandy.preset").ok&&m.count("_SET_PERSCHAR_OUTFIT")==0,"preset experimental gate");
    check(t.activate("mandy.probe").ok,"read-only appearance probe");check(m.count("_SET_PERSCHAR_OUTFIT")==0&&m.count("HOST_APPEARANCE_MODE")==0,"probe does not mutate");
    check(t.last().find("0xD058819F")!=std::string::npos&&t.last().find("0x80000001")!=std::string::npos,"signed native hash normalized to uint32");
    t.activate("settings.experimental");m.character=0x072b3ff4u;check(!t.activate("mandy.preset").ok&&m.count("HOST_APPEARANCE_MODE")==0,"Jason is not modified");m.character=0xd058819fu;
    permit=false;check(!t.activate("mandy.preset").ok&&m.count("_SET_PERSCHAR_OUTFIT")==0,"host consent refusal prevents outfit mutation");permit=true;
    const auto old=m.outfit;check(t.activate("mandy.preset").ok&&m.outfit==0xefe7506bu,"Mandy preset raw hash accepted");
    check(m.alias_mode==2&&t.number("mandy.mode")==2,"alias selected before preset");
    check(t.activate("mandy.preset").ok,"repeat preset allowed without losing original");
    auto before=m.calls.size();check(t.activate("mandy.restore").ok&&m.outfit==old,"original prior outfit restored exactly");
    check(m.calls[before].name=="HOST_APPEARANCE_MODE"&&m.calls[before].args[0]==0,"alias disabled before restore getter/setter");
    check(m.alias_mode==0&&t.number("mandy.mode")==0,"alias remains off after restore");
    check(!t.activate("mandy.restore").ok,"restored backup is consumed");
    m.accept_outfit=false;check(!t.activate("mandy.preset").ok,"setter readback mismatch rejected");
    check(m.alias_mode==0,"failed preset asks alias off");m.accept_outfit=true;
    t.activate("settings.experimental");check(t.activate("mandy.restore").ok,"restoration allowed after disabling experimental actions");
    m.missing.insert("_GET_PERSCHAR_OUTFIT");before=m.calls.size();check(!t.activate("mandy.probe").ok&&m.calls.size()==before,"missing getter prevents probe calls");
}
void model_rebuild_gate_tests(){
    Mock m;unsigned full_outfit_calls{};mandy::Trainer normal(m,{},[](int){return mandy::ActionResult{true,"off"};},[&](const std::string&){++full_outfit_calls;return mandy::ActionResult{true,"separate outfit route"};});
    normal.activate("settings.experimental");check(!normal.model_rebuild_lab(),"model-rebuild research permission defaults OFF even with ordinary experimental features enabled");
    for(const auto* id:{"mandy.skin","mandy.skinrestore","mandy.skinjason"}){const auto before=m.calls.size();const auto reply=normal.activate(id);check(!reply.ok&&reply.message.find("unconsumed")!=std::string::npos&&m.calls.size()==before,"all three unavailable normal model actions invoke zero natives");}
    check(normal.activate("mandy.preview").ok&&full_outfit_calls==1&&m.calls.empty(),"working full Mandy outfit route remains independently usable while model rebuilds are disabled");
    Mock pending;pending.model_loaded=false;mandy::Trainer lab(pending,{},[](int){return mandy::ActionResult{true,"off"};});lab.set_model_rebuild_lab(true);lab.activate("settings.experimental");check(lab.activate("mandy.skinjason").ok,"only explicit lab permission enables synthetic model ABI testing");lab.set_model_rebuild_lab(false);lab.advance(100);
    check(lab.skin_state()=="failed"&&pending.count("SET_PLAYER_MODEL")==0&&pending.count("SET_MODEL_AS_NO_LONGER_NEEDED")==1,"revoking lab permission drains a prior streaming request without issuing any setter");
}
void npc_wardrobe_gate_tests(){
    Mock m;std::vector<std::string> forwarded;bool backend_busy=false;mandy::Trainer t(m,{},{},[&](const std::string& id){forwarded.push_back(id);return mandy::ActionResult{!backend_busy,backend_busy?"Actor session is busy":id};});
    check(!t.npc_wardrobe_lab(),"NPC wardrobe research permission defaults OFF");t.activate("settings.experimental");
    for(const auto* id:{"jason.npc.clear","jason.npc.reset"})check(!t.activate(id).ok,"ordinary experimental consent cannot unlock NPC wardrobe mutations");
    check(forwarded.empty()&&m.calls.empty(),"default-disabled NPC mutations invoke zero callbacks and zero natives");
    t.set_npc_wardrobe_lab(true);t.activate("settings.experimental");
    check(!t.activate("jason.npc.clear").ok&&!t.activate("jason.npc.reset").ok&&forwarded.empty(),"NPC lab permission also requires separate experimental consent for clear/reset");
    check(t.activate("jason.npc.status").ok&&t.activate("jason.npc.exit").ok&&forwarded==std::vector<std::string>{"jason.npc.status","jason.npc.exit"},"read status and exit forward exact IDs with experiments disabled for cleanup");
    t.activate("settings.experimental");check(t.activate("jason.npc.clear").ok&&forwarded.back()=="jason.npc.clear","explicit NPC lab plus consent forwards clear to guarded backend");backend_busy=true;
    check(!t.activate("jason.npc.reset").ok&&forwarded.back()=="jason.npc.reset"&&t.last().find("busy")!=std::string::npos,"backend session refusal remains a refusal without UI-side native work");backend_busy=false;
    t.set_npc_wardrobe_lab(false);t.activate("settings.experimental");check(t.activate("jason.npc.status").ok&&t.activate("jason.npc.exit").ok,"status and exit remain callable after NPC lab permission is revoked");
    check(m.calls.empty()&&!t.model_rebuild_lab(),"NPC UI forwarding never changes player models or grants model-rebuild permission");
    forwarded.clear();check(!t.activate("outfit.wear.colossus").ok&&forwarded.empty(),"costume rows need experimental consent");
    t.activate("settings.experimental");check(t.activate("outfit.wear.colossus").ok&&forwarded==std::vector<std::string>{"outfit.wear.colossus"}&&m.calls.empty(),"costume rows forward the exact preset ID to the live clothing backend");
    check(t.activate("outfit.wear.colossus_light").ok&&forwarded.back()=="outfit.wear.colossus_light","light suit has its own explicit action");
    Mock missing;mandy::Trainer no_backend(missing);no_backend.set_npc_wardrobe_lab(true);no_backend.activate("settings.experimental");check(!no_backend.activate("jason.npc.clear").ok&&missing.calls.empty(),"absent NPC backend is unavailable without guessed native calls");
}
void skin_tests(){
    constexpr auto lucia=0x6b13b6b43f959856ull,mandy=0x95460bfdb3907738ull;
    Mock m;mandy::Trainer t(m,{},[&](int mode){m.alias_mode=mode;return mandy::ActionResult{true,"mode accepted"};});
    t.set_model_rebuild_lab(true);t.advance(1000);check(!t.activate("mandy.skin").ok,"skin diagnostic experimental gate");
    t.activate("settings.experimental");t.set_number("mandy.skinflag",1);m.model_loaded=false;
    check(t.activate("mandy.skin").ok&&t.skin_state()=="loading-lucia","skin rebuild starts with Lua resource request");
    check(m.alias_mode==0,"skin rebuild disables global alias first");
    auto request=std::find_if(m.calls.begin(),m.calls.end(),[](const Call& c){return c.name=="REQUEST_MODEL";});
    check(request!=m.calls.end()&&request->args==std::vector<std::uint64_t>{lucia,0},"model request preserves full64 key");
    check(!t.activate("mandy.skin").ok,"concurrent rebuild refused");
    t.advance(1100);check(m.count("SET_PLAYER_MODEL")==0,"waits for loaded model without blocking");
    m.model_loaded=true;t.advance(1200);check(m.count("SET_PLAYER_MODEL")==1&&t.skin_state()=="waiting-lucia-model-readback","Lua setter queued once");
    auto set=std::find_if(m.calls.begin(),m.calls.end(),[](const Call& c){return c.name=="SET_PLAYER_MODEL";});
    check(set->args==std::vector<std::uint64_t>{0,lucia,1},"three-cell setter and selected boolean exact");
    t.advance(1300);check(m.count("REQUEST_MODEL")==1,"Mandy waits for actual Lua physical readback");
    m.model=lucia;t.advance(1400);check(m.count("REQUEST_MODEL")==2&&t.skin_state()=="loading-mandy","Mandy requested only after Lua confirmed");
    t.advance(1500);check(m.count("SET_PLAYER_MODEL")==2,"Mandy setter queued once");
    t.advance(1600);check(t.skin_state()=="waiting-mandy-model-readback","Mandy completion waits for actual physical readback");
    m.model=mandy;t.advance(1700);check(t.skin_state()=="model-readback-confirmed","two-stage rebuild completes on actual key");
    check(m.count("SET_MODEL_AS_NO_LONGER_NEEDED")==2,"both streaming requests released");
    t.advance(2000);check(t.activate("mandy.skinrestore").ok,"Lua rebuild diagnostic queues");m.character=0x072b3ff4;t.advance(2100);
    check(t.skin_state()=="failed"&&m.count("SET_PLAYER_MODEL")==2,"changing to Jason cancels without another setter");
    Mock m2;m2.model_loaded=false;mandy::Trainer timeout(m2,{},[](int){return mandy::ActionResult{true,"off"};});timeout.set_model_rebuild_lab(true);timeout.activate("settings.experimental");timeout.advance(10);timeout.activate("mandy.skin");timeout.advance(30011);
    check(timeout.skin_state()=="failed"&&m2.count("SET_PLAYER_MODEL")==0,"streaming timeout does not call model setter");
    check(m2.count("SET_MODEL_AS_NO_LONGER_NEEDED")==1,"timeout releases pending resource request");
    Mock m3;mandy::Trainer restore(m3,{},[](int){return mandy::ActionResult{true,"off"};});restore.set_model_rebuild_lab(true);restore.activate("settings.experimental");restore.activate("mandy.skinrestore");restore.advance(100);m3.model=lucia;restore.advance(200);
    check(restore.skin_state()=="model-readback-confirmed"&&m3.count("REQUEST_MODEL")==1,"restore targets Lua only");
    Mock lazy;lazy.model_valid=false;lazy.model_loaded=false;mandy::Trainer request_first(lazy,{},[](int){return mandy::ActionResult{true,"off"};});request_first.set_model_rebuild_lab(true);request_first.activate("settings.experimental");
    check(request_first.activate("mandy.skin").ok&&lazy.count("REQUEST_MODEL")==1,"known unloaded model receives request before registry validation");
    request_first.advance(100);check(lazy.count("SET_PLAYER_MODEL")==0,"unloaded descriptor never reaches setter");
    lazy.model_loaded=true;request_first.advance(200);check(request_first.skin_state()=="failed"&&lazy.count("SET_PLAYER_MODEL")==0,"loaded but invalid descriptor still refused before setter");
}
void jason_skin_tests(){
    constexpr std::uint64_t jason=0xfbf1dae41545b75dull;Mock m;mandy::Trainer t(m,{},[&](int mode){m.alias_mode=mode;return mandy::ActionResult{true,"mode accepted"};});
    t.set_model_rebuild_lab(true);check(!t.activate("mandy.skinjason").ok&&m.count("REQUEST_MODEL")==0,"Jason physical diagnostic requires explicit experimental setting");
    t.activate("settings.experimental");t.set_number("mandy.skinflag",1);m.model_loaded=false;
    check(t.activate("mandy.skinjason").ok&&t.skin_state()=="loading-jason"&&m.alias_mode==0,"Jason diagnostic disables lookup alias and starts its own bounded streaming stage");
    auto request=std::find_if(m.calls.begin(),m.calls.end(),[](const auto& c){return c.name=="REQUEST_MODEL";});check(request!=m.calls.end()&&request->args==std::vector<std::uint64_t>{jason,0},"request retains exact full64 Jason model, without an intermediate Lucia rebuild");
    t.advance(100);check(m.count("SET_PLAYER_MODEL")==0&&!t.activate("mandy.skinjason").ok,"unloaded model and concurrent diagnostic never submit a setter");m.model_loaded=true;t.advance(200);
    const auto setter=std::find_if(m.calls.begin(),m.calls.end(),[](const auto& c){return c.name=="SET_PLAYER_MODEL";});check(setter!=m.calls.end()&&setter->args==std::vector<std::uint64_t>{0,jason,0},"Jason uses existing three-cell ABI and fixed flag0 despite the other diagnostic flag selector");
    t.advance(300);check(t.skin_state()=="waiting-jason-model-readback"&&m.count("SET_PLAYER_MODEL")==1,"accepted setter alone never confirms physical replacement");m.model=jason;t.advance(400);
    check(t.skin_state()=="model-readback-confirmed"&&m.character==0xd058819f&&m.count("SET_MODEL_AS_NO_LONGER_NEEDED")==1,"actual full64 model readback releases exactly one resource request without changing logical persona");
    check(t.activate("mandy.skinstatus").message.find("Story switch NOT performed")!=std::string::npos&&m.count("SET_ENTITY_HEALTH")==0&&m.count("SET_ENTITY_COORDS")==0,"diagnostic reports story/mesh limitations and does not apply unrelated cheats or position edits");
    Mock stalled;stalled.model_loaded=false;mandy::Trainer timeout(stalled,{},[](int){return mandy::ActionResult{true,"off"};});timeout.set_model_rebuild_lab(true);timeout.activate("settings.experimental");timeout.activate("mandy.skinjason");timeout.advance(30000);check(timeout.skin_state()=="failed"&&stalled.count("SET_PLAYER_MODEL")==0&&stalled.count("SET_MODEL_AS_NO_LONGER_NEEDED")==1,"Jason streaming timeout releases its own resource without a setter");
    Mock changed;mandy::Trainer drift(changed,{},[](int){return mandy::ActionResult{true,"off"};});drift.set_model_rebuild_lab(true);drift.activate("settings.experimental");drift.activate("mandy.skinjason");changed.character=0x072b3ff4;drift.advance(100);check(drift.skin_state()=="failed"&&changed.count("SET_PLAYER_MODEL")==0,"an actual logical-character transition cancels this Lucia-bound physical-only diagnostic");
    Mock stopped;mandy::Trainer stop(stopped,{},[](int){return mandy::ActionResult{true,"off"};});stop.set_model_rebuild_lab(true);stop.activate("settings.experimental");stop.activate("mandy.skinjason");stop.activate("settings.experimental");stop.advance(100);check(stop.skin_state()=="failed"&&stopped.count("SET_PLAYER_MODEL")==0&&stopped.count("SET_MODEL_AS_NO_LONGER_NEEDED")==1,"disabling experiments drains the streaming request before any later model mutation");
    Mock opted;mandy::Trainer optin(opted);check(!optin.toggled("mandy.physicalmale")&&!optin.activate("mandy.physicalmale").ok&&opted.calls.empty(),"physical male opt-in defaults OFF and enabling requires experimental consent without native calls");optin.activate("settings.experimental");check(optin.activate("mandy.physicalmale").ok&&optin.toggled("mandy.physicalmale")&&opted.calls.empty(),"explicit physical male toggle changes permission only, never models or anatomy");optin.activate("settings.experimental");check(optin.activate("mandy.physicalmale").ok&&!optin.toggled("mandy.physicalmale")&&opted.calls.empty(),"physical male opt-in can always be turned OFF after disabling experiments");check(!optin.set_number("mandy.physicalmale",1),"numeric setters cannot silently activate the opt-in toggle");
}
void reference_tests(){
    Mock m;mandy::Trainer t(m);t.advance(1000);
    check(!t.activate("mandy.reference").ok,"Mandy reference experimental gate");
    t.activate("settings.experimental");check(t.activate("mandy.reference").ok,"Mandy reference begins");
    check(m.count("_CREATE_PERSISTENT_CHARACTER")==0,"preexisting reference is reused without CREATE");
    t.advance(1100);check(m.count("_FORCE_SPAWN_PERSCHAR")==1,"one force-spawn for reference without ped");
    auto force=std::find_if(m.calls.begin(),m.calls.end(),[](const Call& c){return c.name=="_FORCE_SPAWN_PERSCHAR";});
    check(force->args==std::vector<std::uint64_t>{m.persistent.lo,m.persistent.hi},"force-spawn preserves16-byte reference");
    t.advance(1400);check(m.count("_FORCE_SPAWN_PERSCHAR")==1,"pending poll does not repeat FORCE");
    m.reference_ped={0x123456789abcdef0ull,0xfedcba9876543210ull};t.advance(1700);
    check(t.reference_state()=="ped-readback-confirmed","Mandy physical ped existence confirmed");
    check(m.count("DELETE_PED")==0&&m.count("SET_ENTITY_AS_NO_LONGER_NEEDED")==0,"preexisting Mandy not deleted or released");
    check(t.activate("mandy.reference").ok,"repeat reference inspection allowed");t.advance(2000);
    check(m.count("_FORCE_SPAWN_PERSCHAR")==1,"existing ped prevents another FORCE");
    Mock create;create.preexisting_reference=false;mandy::Trainer acquire(create);acquire.activate("settings.experimental");acquire.advance(10);acquire.activate("mandy.reference");
    check(create.count("_CREATE_PERSISTENT_CHARACTER")==1,"missing reference issues exactlyoneCREATE");
    acquire.advance(100);acquire.advance(400);check(create.count("_CREATE_PERSISTENT_CHARACTER")==1,"pending CREATE is not repeated");
    acquire.advance(30011);check(acquire.reference_state()=="timed-out","reference timeout bounded");
    check(create.count("DELETE_PED")==0&&create.count("SET_ENTITY_AS_NO_LONGER_NEEDED")==0,"acquired reference retained on timeout");
    Mock invalid;invalid.persistent_valid=false;mandy::Trainer bad(invalid);bad.activate("settings.experimental");check(!bad.activate("mandy.reference").ok&&invalid.count("_FORCE_SPAWN_PERSCHAR")==0,"invalid existing reference untouched");
    Mock probe;probe.model_valid=false;probe.model_loaded=false;mandy::Trainer p(probe);check(p.activate("mandy.modelprobe").ok&&p.model_checks().size()==2,"both model diagnostics collected evenwheninvalid");
    check(probe.count("IS_MODEL_VALID")==2&&probe.count("IS_MODEL_A_PED")==2&&probe.count("HAS_MODEL_LOADED")==2,"individual model queries are notshortcircuited");
}
void json_tests(){
    using namespace mandy::json;
    auto v=parse("{\"id\":\"x\",\"action\":\"set\",\"number\":12345,\"ok\":true,\"result\":[null,\"a\\n\",\"\\ud83d\\ude00\"]}");
    check(v.get("id")->text()=="x","request id");check(v.get("number")->number()==12345,"request numeric");check(v.get("ok")->boolean(),"request bool");
    check(dump(parse(dump(v)))==dump(v),"transport JSON roundtrip");
    for(auto input:{"{\"x\":1,\"x\":2}","{\"x\":NaN}","{\"x\":01}","[]garbage","{\"x\":1e999}","{\"x\":\"\\ud800\"}","{\"x\":\"\\udc00\"}","{\"x\":1,}"}){
        bool failed=false;try{parse(input);}catch(const std::exception&){failed=true;}check(failed,"bad JSON refused");
    }
    std::string deep(34,'[');deep+="0";deep+=std::string(34,']');bool failed=false;try{parse(deep);}catch(const std::exception&){failed=true;}check(failed,"depth bounded");
}
struct ScriptFixture {
    static inline int calls{},pins{},unpins{},call_rc{},pin_rc{},unpin_rc{};
    static inline bool blocked{},complete{};
    static std::uint32_t build(){return 1794606036;}
    static int block(){return blocked?1:0;}
    static int call(std::uint32_t program,std::uint32_t offset,const std::uint64_t* args,std::uint32_t argc,std::uint64_t* out,std::uint32_t retc){
        ++calls;if(program!=0x12345678||offset!=0x1234||argc!=2||args[0]!=0x95460bfdb3907738ull||args[1]!=42||retc!=1)return -1;
        *out=call_rc?0:0x123456789abcdef0ull;return call_rc;
    }
    static int outfit_call(std::uint32_t program,std::uint32_t offset,const std::uint64_t* args,std::uint32_t argc,std::uint64_t* out,std::uint32_t retc){
        ++calls;if(program!=mandy::kAppearanceProgram||offset!=mandy::kAppearanceEntry||argc!=3||args[0]!=0x95460bfdb3907738ull||args[1]!=0xefe7506b||args[2]!=0||retc!=1)return -1;
        *out=0x123456789abcdef0ull;return 0;
    }
    static int alternate_outfit_call(std::uint32_t program,std::uint32_t offset,const std::uint64_t* args,std::uint32_t argc,std::uint64_t* out,std::uint32_t retc){
        ++calls;if(program!=mandy::kAppearanceProgram||offset!=mandy::kAppearanceEntry||argc!=3||args[0]!=0x12345678||args[1]!=0x23456789||args[2]!=0||retc!=1)return -1;
        *out=0x123456789abcdef0ull;return 0;
    }
    static int pin(std::uint64_t object,std::uint64_t* out){++pins;if(object!=0x123456789abcdef0ull)return -1;*out=pin_rc?0:0x80000023u;return pin_rc;}
    static int unpin(std::uint64_t id){++unpins;return id==0x80000023u?unpin_rc:-1;}
    static mandy::HostApi api(){mandy::HostApi a{};a.size=sizeof(a);a.major=1;a.minor=7;a.game_build=build;a.is_blocked=block;a.script_function_call=call;a.script_object_pin=pin;a.script_object_unpin=unpin;return a;}
    static void reset(){calls=pins=unpins=call_rc=pin_rc=unpin_rc=0;blocked=complete=false;}
};
void script_task_tests(){
    using namespace mandy;ScriptFixture::reset();auto api=ScriptFixture::api();
    check(host_script_call_available(&api)&&host_strong_pins_available(&api),"append-only script/pin capabilities available");
    api.size=kBaseHostApiSize;check(!host_script_call_available(&api)&&!host_strong_pins_available(&api),"old base ABI does not read appended pointers");api.size=sizeof(api);
    ScriptWrapper spec{1794606036,0x12345678,0x1234,2,true,true};std::array<std::uint64_t,2> args{0x95460bfdb3907738ull,42};
    auto observer=[](std::uint64_t object){if(object!=0x123456789abcdef0ull)throw std::runtime_error("bad object");return TaskObservation{ScriptFixture::complete?TaskObservation::State::Complete:TaskObservation::State::Pending,"synthetic completion"};};
    ScriptTask task(&api);auto unverified=spec;unverified.wrapper_verified=false;check(!task.begin(unverified,args,observer,0)&&ScriptFixture::calls==0,"unverified wrapper makes no call");
    auto noobserver=spec;noobserver.task_observer_verified=false;check(!task.begin(noobserver,args,observer,0)&&ScriptFixture::calls==0,"unverified task observer makes no call");
    auto wrongbuild=spec;wrongbuild.game_build=1;check(!task.begin(wrongbuild,args,observer,0)&&ScriptFixture::calls==0,"wrong build makes no call");
    check(task.begin(spec,args,observer,1000)&&ScriptFixture::calls==1&&ScriptFixture::pins==1,"script wrapper result strongly pinned");
    check(!task.begin(spec,args,observer,1001)&&ScriptFixture::calls==1,"concurrent tasks refused");task.poll(1000);check(task.active()&&ScriptFixture::unpins==0,"pending task remains strongly held");
    ScriptFixture::complete=true;task.poll(1100);check(task.active()&&task.ready()&&ScriptFixture::unpins==0,"completion retains task-owned result lease");
    check(!task.begin(spec,args,observer,1101)&&ScriptFixture::calls==1,"ready lease prevents concurrent replacement");
    check(!task.consume(1101,[](std::uint64_t){return false;})&&task.ready()&&ScriptFixture::unpins==0,"refused consumer retains completed result");
    check(task.consume(1102,[](std::uint64_t object){return object==0x123456789abcdef0ull;})&&!task.active()&&ScriptFixture::unpins==1,"explicit consumption releases one strong pin");task.shutdown();check(ScriptFixture::unpins==1,"cleanup does not double unpin");
    ScriptFixture::complete=false;check(task.begin(spec,args,observer,2000,500),"next task can start after release");task.poll(2500);check(!task.active()&&ScriptFixture::unpins==2,"timeout releases pin");
    check(task.begin(spec,args,observer,3000),"block test begins");ScriptFixture::blocked=true;task.poll(3000);check(!task.active()&&ScriptFixture::unpins==3,"blocked host releases held pin");ScriptFixture::blocked=false;
    ScriptFixture::pin_rc=-2;check(!task.begin(spec,args,observer,4000)&&!task.active(),"pin failure does not expose task to observer");ScriptFixture::pin_rc=0;
    check(task.begin(spec,args,observer,5000),"cleanup retry test begins");ScriptFixture::complete=true;ScriptFixture::unpin_rc=-2;task.poll(5000);task.discard();check(!task.begin(spec,args,observer,5001),"failed unpin prevents accumulating another strong handle");
    ScriptFixture::unpin_rc=0;task.shutdown();check(task.begin(spec,args,observer,6000,500,200),"script-thread cleanup retry releases retained handle");task.poll(6000);check(task.ready(),"completion lease enters ready state");task.poll(6200);check(!task.active(),"unconsumed completed lease has bounded expiry");
    check(task.begin(spec,args,observer,7000),"consumer exception test begins");task.poll(7000);check(!task.consume(7001,[](std::uint64_t)->bool{throw std::runtime_error("failure");})&&task.ready(),"consumer exception retains lease for cleanup");task.shutdown();
}
void appearance_qualification_tests(){
    using namespace mandy;
    const std::string receipt="{\"qualified\":true,\"pid\":1234,\"creation_filetime\":\"134800000000000001\",\"game_build\":1794606036,\"wrapper_sha256\":\""+std::string(kAppearanceWrapperSha)+"\",\"task_type_hash\":\"2E391C0B\"}";
    check(appearance_qualified(receipt,1234,134800000000000001ull,kAppearanceBuild),"process-bound measured wrapper qualification accepted");
    check(!appearance_qualified(receipt,1235,134800000000000001ull,kAppearanceBuild),"qualification refuses another process");
    check(!appearance_qualified(receipt,1234,134800000000000002ull,kAppearanceBuild),"qualification refuses reused PID with another creation time");
    check(!appearance_qualified(receipt,1234,134800000000000001ull,1),"qualification refuses another build");
    auto wrong=receipt;wrong.replace(wrong.find(kAppearanceWrapperSha),kAppearanceWrapperSha.size(),64,'0');
    check(!appearance_qualified(wrong,1234,134800000000000001ull,kAppearanceBuild),"qualification refuses another wrapper fingerprint");
    check(!appearance_qualified("{}",1234,134800000000000001ull,kAppearanceBuild),"incomplete qualification refuses");
    auto typed=receipt;typed.insert(typed.size()-1,",\"task_type_address\":\"196608\"");
    check(appearance_qualified_type(typed,1234,134800000000000001ull,kAppearanceBuild)==0x30000,"qualified live type address parsed without floating point");
    check(!appearance_qualified_type(receipt,1234,134800000000000001ull,kAppearanceBuild),"qualification without live type address refuses enablement");
    check(!appearance_selective_qualified(typed,1234,134800000000000001ull,kAppearanceBuild),"full-outfit qualification does not enable selective wrapper");
    typed.insert(typed.size()-1,",\"kit_qualified\":true,\"kit_wrapper_sha256\":\""+std::string(kSelectiveWrapperSha)+"\"");
    check(!appearance_selective_qualified(typed,1234,134800000000000001ull,kAppearanceBuild),"legacy wrapper-only receipt cannot enable failed merge route");
    typed.insert(typed.size()-1,",\"kit_prepare_qualified\":true,\"kit_apply_qualified\":false");
    check(!appearance_selective_qualified(typed,1234,134800000000000001ull,kAppearanceBuild),"preparation proof does not imply application qualification");
    check(!appearance_selective_candidate(typed,1234,134800000000000001ull,kAppearanceBuild),"candidate requires explicit per-process opt-in");
    typed.insert(typed.size()-1,",\"kit_merge_candidate\":true");
    check(appearance_selective_candidate(typed,1234,134800000000000001ull,kAppearanceBuild)&&!appearance_selective_qualified(typed,1234,134800000000000001ull,kAppearanceBuild),"reviewed candidate is distinct from merge qualification");
    check(!appearance_selective_candidate(typed,1235,134800000000000001ull,kAppearanceBuild),"candidate cannot be reused for another process");
    check(!appearance_wardrobe_candidate(typed,1234,134800000000000001ull,kAppearanceBuild),"identity candidate does not grant clothing permission");
    typed.insert(typed.size()-1,",\"wardrobe_candidate\":true");
    check(appearance_wardrobe_candidate(typed,1234,134800000000000001ull,kAppearanceBuild),"wardrobe candidate is distinct and validates base process plus preparation fingerprint");
    check(!appearance_wardrobe_candidate(typed,1234,134800000000000002ull,kAppearanceBuild),"wardrobe permission cannot survive process identity change");
    const auto apply_flag=typed.find("\"kit_apply_qualified\":false");typed.replace(apply_flag,27,"\"kit_apply_qualified\":true");
    check(appearance_selective_qualified(typed,1234,134800000000000001ull,kAppearanceBuild),"future route requires distinct preparation and application qualification");
}
void outfit_descriptor_tests(){
    using namespace mandy;
    struct RawMock final:NativePort {
        std::uint64_t hash{};std::vector<std::uint64_t> args;
        bool available(std::string_view) const override{return false;}
        Slots call(std::string_view,std::initializer_list<std::uint64_t>) override{return {};}
        bool available_hash(std::uint64_t h) const override{
            return h==engine_hash("_0xFCB8DFE9665755DB")||h==engine_hash("_0x33E80177B03DA5B6")||h==engine_hash("_0x73D9CF64D8561193");
        }
        Slots call_hash(std::uint64_t h,std::span<const std::uint64_t> a) override{hash=h;args.assign(a.begin(),a.end());return {1,0,0,0};}
    } port;
    OutfitDescriptor value{0xfedcba9876543210ull,0x89abcdef};Entity ped{0x0123456789abcdefull,0xfedcba9876543210ull};
    check(outfit_natives_available(port),"outfit capabilities use the host's mapped binding names");
    check(!port.available_hash(0xfcb8dfe9665755dbull)&&!port.available_hash(0x33e80177b03da5b6ull)&&!port.available_hash(0x73d9cf64d8561193ull),"NativeDB IDs are not callable keys in the host engine namespace");
    check(outfit_ready(port,value)&&port.hash==kOutfitReadyNative&&port.args==std::vector<std::uint64_t>{value.low,value.high},"outfit readiness uses two inline cells, no pointer");
    check(outfit_apply(port,ped,value,false)&&port.hash==kOutfitApplyNative&&port.args==std::vector<std::uint64_t>{ped.lo,ped.hi,value.low,value.high,0},"outfit apply uses full ped plus packed value and false mode");
    check(outfit_apply(port,ped,value,true)&&port.args.back()==1&&port.args.size()==5,"queued outfit mode occupies exactly fifth cell");
    outfit_release(port,value);check(port.hash==kOutfitReleaseNative&&port.args==std::vector<std::uint64_t>{value.low,value.high},"outfit release uses two inline cells");
    check(selected_kit_state(port,ped,0xda41b1ae)==1&&port.hash==kSelectedKitStateNative&&port.args==std::vector<std::uint64_t>{ped.lo,ped.hi,0xda41b1ae},"selected kit readback preserves full ped plus one kit cell");
}
struct TaskMemory {
    static constexpr std::uint64_t object=0x123456789abcdef0ull,type=0x20000,base=0x30000;
    std::map<std::uint64_t,std::vector<unsigned char>> fields;
    template<class T> void set(std::uint64_t address,T value){auto& bytes=fields[address];bytes.resize(sizeof(value));std::memcpy(bytes.data(),&value,sizeof(value));}
    TaskMemory(){set(object,type);set(type+0x18,0x2e391c0bu);set(type+0x1c,0xf80u);set(type+0x20,base);set(base+0x18,0x478e07d0u);set(base+0x1c,0x8000002eu);set(type+0x34,0x8000002fu);set(type+0x70,0x04030020u);set(object+0x12,std::uint8_t{3});set(object+0x28,0xd7c0cdffefe7506bull);set(object+0x30,0xff030404u);}
    bool read(std::uint64_t address,void* out,std::size_t size)const{auto field=fields.find(address);if(field==fields.end()||field->second.size()!=size)return false;std::memcpy(out,field->second.data(),size);return true;}
};
struct PreviewPort final:mandy::NativePort {
    Mock named;bool ready{},accepted{true};std::vector<std::uint64_t> raw_calls;
    PreviewPort(){named.reference_ped=named.ped;}
    bool available(std::string_view name)const override{return named.available(name);}
    mandy::Slots call(std::string_view name,std::initializer_list<std::uint64_t> args)override{return named.call(name,args);}
    bool available_hash(std::uint64_t h)const override{return h==mandy::kOutfitReadyNative||h==mandy::kOutfitApplyNative||h==mandy::kOutfitReleaseNative;}
    mandy::Slots call_hash(std::uint64_t h,std::span<const std::uint64_t>)override{raw_calls.push_back(h);return {h==mandy::kOutfitReadyNative?std::uint64_t(ready):h==mandy::kOutfitApplyNative?std::uint64_t(accepted):0,0,0,0};}
    int count(std::uint64_t h)const{return static_cast<int>(std::count(raw_calls.begin(),raw_calls.end(),h));}
};
void replacement_profile_tests(){
    using namespace mandy;
    const auto text=R"({"version":1,"game_build":42,"profiles":{"vicki":{"label":"Vicki","model":"0x12345678","model_name":"0xabcdef01","outfit":"0x23456789"}}})";
    const auto profile=parse_replacement_profile(text,"vicki",42);
    check(profile&&profile->expected_descriptor()==0xabcdef0123456789ull,"private replacement profile keeps full integer identity without JSON precision loss");
    check(!parse_replacement_profile(text,"vicki",43),"wrong executable build refuses private target");
    check(!parse_replacement_profile(text,"unknown",42),"unknown replacement refuses target");
    check(!parse_replacement_profile("{}","vicki",42),"missing profile cannot silently fall back to guessed Vicki");
    check(default_vicki_profile().valid()&&default_vicki_profile().expected_descriptor()==0x13ee48c8c9754acfull,"built-in Vicki retains exact model-name and outfit identity");
    check(resolve_replacement_profile("","vicki",1794606036).has_value(),"Vicki selection requires no custom file for supported build");
    check(!resolve_replacement_profile("","vicki",42)&&!resolve_replacement_profile("{}","vicki",1794606036),"wrong build or malformed explicit override cannot bypass descriptor validation");
    check(default_mandy_profile().valid()&&default_mandy_profile().expected_descriptor()==0xd7c0cdffefe7506bull,"existing Mandy profile and descriptor remain backward compatible");
    ReplacementProfile invalid{"vicki","Vicki",1,1,0};check(!invalid.valid(),"zero outfit refuses target before Task creation");
    invalid.outfit=1;invalid.label="bad\nlabel";check(!invalid.valid(),"control characters cannot enter replacement menu labels");
}
void outfit_preview_tests(){
    using namespace mandy;TaskMemory memory;auto read=[&](std::uint64_t a,void* p,std::size_t n){return memory.read(a,p,n);};
    check(inspect_outfit_task(read,TaskMemory::object,TaskMemory::type).state==MeasuredTaskState::Pending,"measured pending Task read");
    memory.set(TaskMemory::object+0x12,std::uint8_t{5});check(inspect_outfit_task(read,TaskMemory::object,TaskMemory::type).descriptor.low==0xd7c0cdffefe7506bull,"successful Task uses actual twelve-byte result");
    check(inspect_outfit_task(read,TaskMemory::object,TaskMemory::type+8).state==MeasuredTaskState::Invalid,"wrong Task metadata pointer refused");
    memory.set(TaskMemory::object+0x12,std::uint8_t{8});check(inspect_outfit_task(read,TaskMemory::object,TaskMemory::type).state==MeasuredTaskState::Invalid,"unknown Task state refused");
    for(auto status:{std::uint8_t{6},std::uint8_t{7}}){memory.set(TaskMemory::object+0x12,status);check(inspect_outfit_task(read,TaskMemory::object,TaskMemory::type).state==(status==6?MeasuredTaskState::Canceled:MeasuredTaskState::Faulted),"canceled/faulted Task identified without reading result");}
    memory.set(TaskMemory::object+0x12,std::uint8_t{5});ScriptFixture::reset();auto api=ScriptFixture::api();api.script_function_call=ScriptFixture::outfit_call;
    PreviewPort port;OutfitPreview preview(&api,port,read);
    check(!preview.begin(0,0)&&ScriptFixture::calls==0,"unqualified outfit preview makes no script call");
    check(preview.begin(TaskMemory::type,0),"qualified fixed wrapper preparation starts");preview.advance(0);check(!preview.lease_held(),"first successful state observation is deferred");preview.advance(100);check(!preview.lease_held(),"first later descriptor copy not yet published as lease");preview.advance(200);
    check(preview.lease_held()&&ScriptFixture::unpins==0&&port.count(kOutfitApplyNative)==0,"stable result retains strong pin while assets load");
    port.ready=true;preview.advance(300);check(!preview.active()&&!preview.lease_held()&&port.count(kOutfitApplyNative)==1&&port.count(kOutfitReleaseNative)==1&&ScriptFixture::unpins==1,"ready full outfit applies once then disposes once before unpin");preview.cancel(400);check(port.count(kOutfitReleaseNative)==1,"cleanup does not duplicate resource disposal");
    const ReplacementProfile synthetic{"vicki","Vicki",0x12345678,0xabcdef01,0x23456789};
    PreviewPort alternate;alternate.ready=true;auto alternate_api=api;alternate_api.script_function_call=ScriptFixture::alternate_outfit_call;OutfitPreview target_preview(&alternate_api,alternate,read);
    memory.set(TaskMemory::object+0x28,synthetic.expected_descriptor());
    check(target_preview.begin_target(synthetic,TaskMemory::type,500),"generic replacement uses same measured preparation path");
    target_preview.advance(500);target_preview.advance(600);target_preview.advance(700);
    check(!target_preview.active()&&alternate.count(kOutfitApplyNative)==1&&alternate.count(kOutfitReleaseNative)==1,"non-Mandy descriptor validates selected identity and releases once");
    memory.set(TaskMemory::object+0x28,0xd7c0cdffefe7506bull);
    PreviewPort wrong;OutfitPreview refused(&api,wrong,read);memory.set(TaskMemory::object+0x28,0x11111111efe7506bull);check(refused.begin(TaskMemory::type,1000),"fallback descriptor test starts");refused.advance(1000);refused.advance(1100);refused.advance(1200);
    check(!refused.active()&&wrong.count(kOutfitApplyNative)==0&&wrong.count(kOutfitReleaseNative)==1,"unexpected descriptor identity disposed without apply");
    memory.set(TaskMemory::object+0x28,0xd7c0cdffefe7506bull);PreviewPort cancel_port;OutfitPreview canceled(&api,cancel_port,read);canceled.begin(TaskMemory::type,2000);canceled.advance(2000);canceled.advance(2100);canceled.advance(2200);canceled.cancel(2300);
    check(cancel_port.count(kOutfitReleaseNative)==1&&cancel_port.count(kOutfitApplyNative)==0,"ready cancel disposes acquired lease without apply");
    PreviewPort blocked;OutfitPreview retained(&api,blocked,read);retained.begin(TaskMemory::type,3000);retained.advance(3000);retained.advance(3100);retained.advance(3200);const auto unpins=ScriptFixture::unpins;ScriptFixture::blocked=true;retained.advance(3300);
    check(retained.lease_held()&&retained.active()&&ScriptFixture::unpins==unpins&&blocked.count(kOutfitReleaseNative)==0,"blocked cleanup retains lease and pin together");ScriptFixture::blocked=false;retained.advance(3400);
    check(!retained.lease_held()&&blocked.count(kOutfitReleaseNative)==1&&ScriptFixture::unpins==unpins+1,"unblocked cleanup disposes once before releasing pin");
    PreviewPort timeout_port;OutfitPreview timeout(&api,timeout_port,read);timeout.begin(TaskMemory::type,4000);timeout.advance(4000);timeout.advance(4100);timeout.advance(4200);timeout.advance(34200);
    check(!timeout.active()&&timeout_port.count(kOutfitReleaseNative)==1&&timeout_port.count(kOutfitApplyNative)==0,"ready asset timeout disposes once without apply");
    memory.set(TaskMemory::object+0x12,std::uint8_t{3});PreviewPort late_port;OutfitPreview late(&api,late_port,read);late.begin(TaskMemory::type,40000);const auto before_cancel=ScriptFixture::unpins;late.cancel(40001);
    check(late.active()&&late.stage()=="draining-preparation"&&ScriptFixture::unpins==before_cancel,"pending cancel retains possible unobserved completion lease");
    memory.set(TaskMemory::object+0x12,std::uint8_t{5});late.advance(40101);late.advance(40201);late.advance(40301);
    check(!late.active()&&late_port.count(kOutfitApplyNative)==0&&late_port.count(kOutfitReleaseNative)==1&&ScriptFixture::unpins==before_cancel+1,"late successful cancellation drains and disposes exactly once without apply");
    memory.set(TaskMemory::object+0x12,std::uint8_t{3});PreviewPort pending_port;OutfitPreview pending(&api,pending_port,read);pending.begin(TaskMemory::type,50000);const auto before_expiry=ScriptFixture::unpins;pending.advance(80000);
    check(pending.active()&&pending.stage()=="draining-preparation"&&ScriptFixture::unpins==before_expiry,"pending deadline retains pin instead of claiming engine cancellation");
    memory.set(TaskMemory::object+0x12,std::uint8_t{6});pending.advance(80100);
    check(!pending.active()&&pending_port.count(kOutfitReleaseNative)==0&&ScriptFixture::unpins==before_expiry+1,"measured canceled Task drains without inventing descriptor disposal");
}
void runtime_control_tests(){
    using namespace mandy;Mock native;Trainer trainer(native);trainer.activate("settings.experimental");
    check(!trainer.toggled("settings.drive_in_menu")&&trainer.activate("settings.drive_in_menu").ok&&trainer.toggled("settings.drive_in_menu"),"F4 driving is an opt-in");
    trainer.activate("settings.experimental");
    check(!trainer.toggled("settings.drive_in_menu")&&!trainer.activate("settings.drive_in_menu").ok,"Revoking experimental access disarms driving");
    trainer.activate("settings.experimental");
    check(trainer.number("world.weather.hours")==3&&trainer.set_number("world.weather.hours",24)&&!trainer.set_number("world.weather.hours",0)&&!trainer.set_number("world.weather.hours",25),"Weather interval bounded to 1-24 game hours");
    check(!trainer.activate("world.weather.random").ok&&native.count("SET_RANDOM_WEATHER_TYPE")==0,"weather cannot run from native-name presence alone");
    check(!trainer.activate("player.repair").ok&&native.count("CLEAR_PED_BLOOD_DAMAGE")==0,"cosmetic cleanup requires exact process native proof");
    trainer.update_control_qualification(true,true);
    trainer.update_clock_qualification(true);
    check(!trainer.activate("world.weather.timer").ok&&!trainer.toggled("world.weather.timer"),"No private mission data prevents timed weather");
    trainer.update_story_qualification({true,true,true});
    check(!trainer.activate("story.criminal.lucia.lock").ok&&!trainer.toggled("story.criminal.lucia.lock"),"Unverified mission state blocks locks");
    check(trainer.activate("world.weather.random").ok,"qualified weather action available");
    const auto weather=std::find_if(native.calls.begin(),native.calls.end(),[](const auto& call){return call.name=="SET_RANDOM_WEATHER_TYPE";});
    check(weather!=native.calls.end()&&weather->args==std::vector<std::uint64_t>{0,0},"weather uses actual two-boolean wrapper rather than a guessed weather-name ABI");
    check(trainer.activate("world.weather.reset").ok&&native.count("CLEAR_OVERRIDE_WEATHER")==1&&native.count("CLEAR_WEATHER_TYPE_PERSIST")==1,"natural weather clears actual override controls");
    check(!trainer.activate("world.weather.type.am_rain").ok&&native.count("SET_WEATHER_TYPE")==0,"weather types need their own span qualification");
    check(!trainer.activate("world.weather.keep").ok&&native.count("_SET_WEATHER_TYPE_FROZEN")==0,"keeping weather needs the freeze native qualified");
    trainer.update_weather_type_qualification(true,true);
    constexpr auto rain=mandy::weather_joaat("am_rain");
    check(trainer.activate("world.weather.type.am_rain").ok&&native.weather_next==rain,"weather type is forced and read back");
    const auto set=std::find_if(native.calls.begin(),native.calls.end(),[](const auto& call){return call.name=="SET_WEATHER_TYPE";});
    check(set!=native.calls.end()&&set->args==std::vector<std::uint64_t>{rain,1,1,0,mandy::fslot(0.f),2,0},"weather type is set now and persistent with its clouds");
    check(trainer.activate("world.weather.keep").ok&&native.weather_frozen,"keep this weather freezes the cycle");
    check(trainer.activate("world.weather.reset").ok&&!native.weather_frozen&&!trainer.toggled("world.weather.keep")&&native.weather_next==0x11111111u,"resume unfreezes and hands back the story weather the cycle's way");
    native.weather_loaded=false;
    check(!trainer.activate("world.weather.type.am_fog").ok,"a weather type the game did not take is reported as not taken");
    check(trainer.activate("player.repair").ok&&native.count("CLEAR_PED_BLOOD_DAMAGE")==1,"blood cleanup uses current full-width player handle");
    native.invincible_masks_damage=true;
    check(trainer.activate("player.god").ok&&!native.damageable,"invincibility also suppresses physical damage through qualified flag setter");
    check(trainer.activate("player.god").ok&&native.damageable,"disabling restores captured can-be-damaged value");
    native.damageable=false;trainer.activate("player.god");trainer.activate("player.god");
    check(!native.damageable,"preexisting damage protection remains protected when trainer toggles off");
    native.damageable=true;trainer.activate("player.god");native.ignore_damage_write=true;const auto writes=native.count("SET_ENTITY_CAN_BE_DAMAGED");trainer.activate("player.god");
    check(trainer.damage_restore_pending()&&!native.damageable,"damage restoration retains ownership while readback disagrees");trainer.advance(1);
    check(native.count("SET_ENTITY_CAN_BE_DAMAGED")==writes+1,"unconfirmed restoration setter is not repeated");native.damageable=true;trainer.advance(2);check(!trainer.damage_restore_pending(),"late independent restoration readback releases ownership");
    native.ignore_damage_write=false;native.damageable=true;trainer.activate("player.god");const auto old_model=native.model;native.model=old_model+1;const auto old_writes=native.count("SET_ENTITY_CAN_BE_DAMAGED");trainer.activate("player.god");
    check(trainer.damage_restore_pending()&&native.count("SET_ENTITY_CAN_BE_DAMAGED")==old_writes,"reused Entity with a different model cannot receive prior actor restoration");native.model=old_model;trainer.advance(3);check(!trainer.damage_restore_pending(),"restoration waits for original full actor identity");
    native.character=0x072b3ff4;trainer.advance(1);trainer.set_page("character");
    check(!trainer.select("mandy.preview")&&!trainer.select("replacement.vicki")&&trainer.select("character.health"),"non-Lucia Character keeps the grouped health route and hides raw replacements");
    trainer.set_page("character.health");check(trainer.select("player.heal"),"health controls remain available on any logical player");
    check(!trainer.activate("replacement.vicki").ok,"hidden compatibility route still rejects non-Lucia appearance requests");
    trainer.set_page("character.movement");check(trainer.select("player.air_steering"),"actor-specific Character refresh preserves grouped Air steering");
}
void classic_cheat_tests(){
    using namespace mandy;using Args=std::vector<std::uint64_t>;
    Mock native;Trainer trainer(native);trainer.activate("settings.experimental");
    const Entity car{0x5566000000000001ull,0x7788000000000001ull},other_car{0x5566000000000002ull,0x7788000000000002ull};native.vehicle=car;
    auto last=[&](std::string_view name){for(auto it=native.calls.rbegin();it!=native.calls.rend();++it)if(it->name==name)return it->args;return Args{};};
    std::uint64_t now=10000;auto tick=[&](std::uint64_t ms){now+=ms;trainer.advance(now);};
    for(const char* id:{"player.noragdoll","player.invisible","player.policeignore","player.everyoneignore","wanted.lock","vehicle.god","vehicle.infinitefuel","world.freezetime","world.keepclear","world.nocops",
        "vehicle.refuel","vehicle.unlock","world.cleararea","world.wind.apply","world.weather.rain.4","world.weather.snow.2"})check(!trainer.activate(id).ok&&!trainer.toggled(id),"classic cheats need their exact span qualification");
    trainer.set_number("player.runspeed",1.15);trainer.set_number("vehicle.speedmult",3);tick(1000);
    for(const char* name:{"SET_PED_CAN_RAGDOLL","SET_ENTITY_VISIBLE","SET_POLICE_IGNORE_PLAYER","SET_PED_MOVE_RATE_OVERRIDE","CLEAR_PLAYER_WANTED_LEVEL","SET_ENTITY_INVINCIBLE","SET_VEHICLE_CHEAT_POWER_INCREASE","_0x6B5AE56CDDA2D72A","_0x27AF2B2CB362AC7B","SET_VEHICLE_DOORS_LOCKED","SET_TIME_SCALE","CLEAR_AREA","SET_WIND_SPEED","SET_CREATE_RANDOM_COPS","SET_TRANSITION_TIMECYCLE_MODIFIER","SET_WEATHER_TYPE"})
        check(native.count(name)==0,"unqualified classic cheats issue no natives, including live multipliers");
    trainer.set_number("player.runspeed",1);trainer.set_number("vehicle.speedmult",1);
    check(!trainer.set_number("player.runspeed",1.5)&&!trainer.set_number("vehicle.speedmult",6)&&!trainer.set_number("world.wind",13),"classic numbers stay inside their bounded ranges");
    trainer.update_control_qualification(true,true);trainer.update_weather_type_qualification(true,true);trainer.update_classic_qualification({true,true,true,true,true,true,true,true,true});
    check(trainer.set_page("character.cheats")&&trainer.select("player.noragdoll")&&trainer.set_page("vehicle.controls")&&trainer.select("vehicle.god")&&trainer.set_page("world.weather.controls")&&trainer.select("world.weather.snow")&&trainer.set_page("world.controls.population")&&trainer.select("world.keepclear"),"classic cheats appear on their everyday pages");

    // Character
    check(trainer.activate("player.noragdoll").ok&&trainer.toggled("player.noragdoll")&&last("SET_PED_CAN_RAGDOLL")==Args{native.ped.lo,native.ped.hi,0},"no ragdoll turns ragdoll off on the full player handle");
    auto ragdolls=native.count("SET_PED_CAN_RAGDOLL");tick(16);check(native.count("SET_PED_CAN_RAGDOLL")>ragdolls,"no ragdoll is re-applied every tick");
    check(trainer.activate("player.noragdoll").ok&&!trainer.toggled("player.noragdoll")&&last("SET_PED_CAN_RAGDOLL")==Args{native.ped.lo,native.ped.hi,1},"no ragdoll off hands ragdoll back");
    ragdolls=native.count("SET_PED_CAN_RAGDOLL");tick(600);check(native.count("SET_PED_CAN_RAGDOLL")==ragdolls,"no ragdoll stops after off");
    check(trainer.activate("player.invisible").ok&&!native.visible&&last("SET_ENTITY_VISIBLE")==Args{native.ped.lo,native.ped.hi,0},"invisible hides the player");
    native.visible=true;tick(600);check(!native.visible,"invisible is re-applied when a script shows the player");
    native.hide_back=true;check(trainer.activate("player.invisible").ok&&!native.visible&&trainer.classic().show_pending(),"showing again is retried while the game keeps her hidden");
    const auto shows=native.count("SET_ENTITY_VISIBLE");tick(600);check(native.count("SET_ENTITY_VISIBLE")==shows+1,"show retry repeats on the slow cadence");
    native.hide_back=false;tick(600);tick(600);check(native.visible&&!trainer.classic().show_pending(),"show retry ends once the player is visible");
    native.visible=false;trainer.activate("player.invisible");check(trainer.activate("player.invisible").ok&&!native.visible&&!trainer.classic().show_pending(),"a player hidden before the cheat stays hidden");native.visible=true;
    check(trainer.activate("player.policeignore").ok&&last("SET_POLICE_IGNORE_PLAYER")==Args{native.ped.lo,native.ped.hi,1},"police ignore passes the player ped");
    check(trainer.activate("player.everyoneignore").ok&&last("SET_EVERYONE_IGNORE_PLAYER")==Args{native.ped.lo,native.ped.hi,1},"everyone ignores passes the player ped");
    const auto old_ped=native.ped;native.ped={0x0102030405060708ull,0x1112131415161718ull};native.others.push_back(old_ped);tick(600);
    check(last("SET_POLICE_IGNORE_PLAYER")==Args{native.ped.lo,native.ped.hi,1},"a player change moves police ignore to the new ped");
    check(std::any_of(native.calls.begin(),native.calls.end(),[&](const Call& c){return c.name=="SET_POLICE_IGNORE_PLAYER"&&c.args==Args{old_ped.lo,old_ped.hi,0};}),"the previous player gets police ignore handed back");
    native.others.clear();
    check(trainer.activate("player.policeignore").ok&&last("SET_POLICE_IGNORE_PLAYER")==Args{native.ped.lo,native.ped.hi,0},"police ignore off restores");
    check(trainer.activate("player.everyoneignore").ok&&last("SET_EVERYONE_IGNORE_PLAYER")==Args{native.ped.lo,native.ped.hi,0},"everyone ignores off restores");
    trainer.set_number("player.runspeed",1.15);tick(600);tick(16);check(last("SET_PED_MOVE_RATE_OVERRIDE")==Args{native.ped.lo,native.ped.hi,fslot(1.15f)},"run speed uses the move-rate override up to the game's cap");
    trainer.set_number("player.runspeed",1);tick(600);check(last("SET_PED_MOVE_RATE_OVERRIDE")==Args{native.ped.lo,native.ped.hi,fslot(1.f)},"run speed back at 1 restores the normal rate");
    const auto rates=native.count("SET_PED_MOVE_RATE_OVERRIDE");tick(600);check(native.count("SET_PED_MOVE_RATE_OVERRIDE")==rates,"normal run speed is not re-sent");

    // Never wanted must work before the slow refresh and survive handoff.
    native.wanted=3;const auto initial_cap=native.cap;
    check(trainer.activate("wanted.never").ok&&!native.wanted&&native.cap==initial_cap,"protect only the player");
    check(last("_SET_DISABLE_PLAYER_WANTED_LEVEL")==Args{native.ped.lo,native.ped.hi,1}&&
          last("SET_POLICE_IGNORE_PLAYER")==Args{native.ped.lo,native.ped.hi,1},"suppression and ignore enabled together");
    const auto suppressions=native.count("_SET_DISABLE_PLAYER_WANTED_LEVEL");
    const auto player_clears=native.count("CLEAR_PLAYER_WANTED_LEVEL");
    tick(16);tick(16);tick(16);
    check(native.count("_SET_DISABLE_PLAYER_WANTED_LEVEL")==suppressions+3&&native.count("CLEAR_PLAYER_WANTED_LEVEL")==player_clears,
          "assert suppression every tick without repeatedly clearing zero stars");
    native.wanted=1;tick(16);check(!native.wanted,"clear residual player star on next script tick");
    const auto previous=native.ped;native.others.push_back(previous);native.ped={56,88};tick(16);
    check(last("_SET_DISABLE_PLAYER_WANTED_LEVEL")==Args{56,88,1}&&last("SET_POLICE_IGNORE_PLAYER")==Args{56,88,1},"handoff covered immediately");
    check(std::any_of(native.calls.begin(),native.calls.end(),[&](const Call& c){return c.name=="_SET_DISABLE_PLAYER_WANTED_LEVEL"&&c.args==Args{previous.lo,previous.hi,0};}),"previous player released");
    check(trainer.activate("player.policeignore").ok&&trainer.activate("wanted.never").ok&&
        last("SET_POLICE_IGNORE_PLAYER")==Args{56,88,1}&&last("_SET_DISABLE_PLAYER_WANTED_LEVEL")==Args{56,88,0},"manual ignore survives");
    trainer.activate("wanted.never");trainer.activate("player.policeignore");
    check(last("SET_POLICE_IGNORE_PLAYER")==Args{56,88,1},"manual off cannot drop protection");
    trainer.activate("wanted.never");check(last("SET_POLICE_IGNORE_PLAYER")==Args{56,88,0},"last owner releases ignore");
    native.ped=previous;native.others.clear();tick(600);
    // Wanted lock
    native.wanted=2;check(trainer.activate("wanted.lock").ok&&trainer.classic().locked_wanted()==2,"wanted lock captures the current level");
    check(!trainer.activate("wanted.never").ok,"wanted lock and never wanted are exclusive");
    native.wanted=4;tick(1000);check(native.wanted==2&&last("VI_RAISE_PLAYER_WANTED_LEVEL")==Args{native.ped.lo,native.ped.hi,2},"a raised wanted level is cleared and put back to the locked level");
    native.wanted=0;tick(1000);check(native.wanted==2,"a cleared wanted level is raised back");
    check(trainer.activate("wanted.lock").ok&&!trainer.classic().locked_wanted(),"wanted lock off");native.wanted=5;tick(1000);check(native.wanted==5,"the wanted level is free after the lock");

    // Vehicle
    check(trainer.activate("vehicle.god").ok&&last("SET_ENTITY_INVINCIBLE")==Args{car.lo,car.hi,1},"vehicle invincible targets the current vehicle");
    native.vehicle=other_car;native.others.push_back(car);tick(600);
    check(std::any_of(native.calls.begin(),native.calls.end(),[&](const Call& c){return c.name=="SET_ENTITY_INVINCIBLE"&&c.args==Args{car.lo,car.hi,0};})&&last("SET_ENTITY_INVINCIBLE")==Args{other_car.lo,other_car.hi,1},"changing vehicles releases the old car and protects the new one");
    check(trainer.activate("vehicle.god").ok&&last("SET_ENTITY_INVINCIBLE")==Args{other_car.lo,other_car.hi,0},"vehicle invincible off releases the car");
    native.vehicle=car;native.others.clear();
    trainer.set_number("vehicle.speedmult",3);tick(600);
    check(last("SET_VEHICLE_CHEAT_POWER_INCREASE")==Args{car.lo,car.hi,fslot(3.f)}&&last("MODIFY_VEHICLE_TOP_SPEED")==Args{car.lo,car.hi,fslot(200.f)},"speed multiplier sets power and top speed");
    const auto powers=native.count("SET_VEHICLE_CHEAT_POWER_INCREASE");tick(600);check(native.count("SET_VEHICLE_CHEAT_POWER_INCREASE")==powers+1,"speed multiplier persists on its cadence");
    trainer.set_number("vehicle.speedmult",1);tick(600);
    check(last("SET_VEHICLE_CHEAT_POWER_INCREASE")==Args{car.lo,car.hi,fslot(1.f)}&&last("MODIFY_VEHICLE_TOP_SPEED")==Args{car.lo,car.hi,fslot(0.f)},"speed multiplier at 1 restores power and top speed");
    check(trainer.activate("vehicle.refuel").ok&&last("_0x27AF2B2CB362AC7B")==Args{car.lo,car.hi,fslot(1.f)},"refuel fills the tank fraction");
    check(trainer.activate("vehicle.infinitefuel").ok&&last("_0x6B5AE56CDDA2D72A")==Args{car.lo,car.hi,fslot(1.f)},"infinite fuel holds a full minimum level");
    const auto fuel=native.count("_0x6B5AE56CDDA2D72A");tick(600);check(native.count("_0x6B5AE56CDDA2D72A")==fuel,"infinite fuel is not re-sent before its reassert time");
    tick(5000);check(native.count("_0x6B5AE56CDDA2D72A")==fuel+1,"infinite fuel is reasserted");
    check(trainer.activate("vehicle.infinitefuel").ok&&last("_0x6B5AE56CDDA2D72A")==Args{car.lo,car.hi,fslot(0.f)},"infinite fuel off releases the minimum level");
    check(trainer.activate("vehicle.unlock").ok&&last("SET_VEHICLE_DOORS_LOCKED")==Args{car.lo,car.hi,1}&&last("_0xE0EF4FFB6A7C23C7")==Args{car.lo,car.hi,0}&&last("_0xEF7185CF3B34C7C6")==Args{car.lo,car.hi,0},"unlock opens doors and clears both key requirements");
    native.vehicle={};check(!trainer.activate("vehicle.refuel").ok&&!trainer.activate("vehicle.unlock").ok,"vehicle actions need a vehicle");native.vehicle=car;

    // World
    check(trainer.activate("world.freezetime").ok,"freeze time on");tick(16);check(last("SET_TIME_SCALE")==Args{fslot(0.f)},"freeze time sets time scale 0");
    const auto scales=native.count("SET_TIME_SCALE");tick(16);check(native.count("SET_TIME_SCALE")==scales+1,"freeze time is re-applied every tick");
    check(trainer.activate("world.freezetime").ok&&last("SET_TIME_SCALE")==Args{fslot(1.f)},"freeze time off restores normal speed");
    check(trainer.activate("world.nocops").ok&&last("SET_CREATE_RANDOM_COPS")==Args{0},"no random police");
    check(trainer.activate("world.nocops").ok&&last("SET_CREATE_RANDOM_COPS")==Args{1},"random police come back");
    check(trainer.activate("world.cleararea").ok&&last("CLEAR_AREA")==Args{xy_slot(native.pos),fslot(native.pos.z),fslot(300.f),0x0B5C0583},"clear area uses position, 300 m and the reference flags");
    const auto clears=native.count("CLEAR_AREA");check(trainer.activate("world.keepclear").ok&&native.count("CLEAR_AREA")==clears+1,"keep clear clears at once");
    tick(600);check(native.count("CLEAR_AREA")==clears+1,"keep clear waits for its cadence");tick(1000);check(native.count("CLEAR_AREA")==clears+2,"keep clear repeats");
    trainer.activate("world.keepclear");tick(2000);check(native.count("CLEAR_AREA")==clears+2,"keep clear stops");
    trainer.set_number("world.wind",8);check(trainer.activate("world.wind.apply").ok&&last("SET_WIND_SPEED")==Args{fslot(8.f)},"wind strength is held");
    const auto winds=native.count("SET_WIND_SPEED");tick(5000);check(native.count("SET_WIND_SPEED")==winds+1,"wind is reasserted");
    trainer.set_number("world.wind",-1);check(trainer.activate("world.wind.apply").ok&&last("SET_WIND_SPEED")==Args{fslot(-1.f)}&&trainer.classic().wind()<0,"negative wind hands it back");

    // Weather
    constexpr auto heavy=weather_joaat("w_mod_precip_100_rain");
    check(trainer.activate("world.weather.rain.4").ok&&last("SET_TRANSITION_TIMECYCLE_MODIFIER")==Args{heavy,fslot(1.f)}&&trainer.classic().rain()==4,"rain applies its precipitation module");
    native.timecycle=-1;tick(2000);check(last("SET_TRANSITION_TIMECYCLE_MODIFIER")==Args{heavy,fslot(.5f)},"a cleared rain module is re-applied");
    const auto clears_tc=native.count("CLEAR_TIMECYCLE_MODIFIER");check(trainer.activate("world.weather.rain.0").ok&&native.count("CLEAR_TIMECYCLE_MODIFIER")==clears_tc+1&&native.timecycle==-1,"rain handed back clears its own module");
    trainer.activate("world.weather.rain.2");native.timecycle=99;check(trainer.activate("world.weather.rain.0").ok&&native.count("CLEAR_TIMECYCLE_MODIFIER")==clears_tc+1&&native.timecycle==99,"a mission's modifier is left alone");native.timecycle=-1;
    const auto story=native.weather_next;
    check(trainer.activate("world.weather.snow.2").ok&&native.weather_next==weather_joaat("am_drizzle")&&last("SET_TRANSITION_TIMECYCLE_MODIFIER")==Args{weather_joaat("w_mod_misc_hail"),fslot(1.f)},"snow forces a precipitating weather and the hail module");
    check(trainer.activate("world.weather.snow.5").ok&&native.weather_next==weather_joaat("am_heavyrain")&&last("SET_WIND_SPEED")==Args{fslot(12.f)},"blizzard adds strong wind");
    check(trainer.activate("world.weather.snow.0").ok&&native.weather_next==story&&last("SET_WIND_SPEED")==Args{fslot(-1.f)}&&trainer.classic().snow()==0,"snow off returns the earlier weather and wind");
    trainer.activate("world.weather.type.am_fog");trainer.activate("world.weather.snow.3");
    check(trainer.activate("world.weather.rain.3").ok&&native.weather_next==weather_joaat("am_fog")&&trainer.classic().snow()==0,"rain replaces snow and restores the weather chosen before it");
    check(trainer.activate("world.weather.reset").ok&&trainer.classic().rain()==0,"resume weather also hands back rain");

    // Stop everything
    trainer.activate("player.noragdoll");trainer.activate("vehicle.god");trainer.activate("world.freezetime");trainer.activate("world.nocops");trainer.set_number("vehicle.speedmult",2);tick(600);
    trainer.set_number("world.wind",4);trainer.activate("world.wind.apply");trainer.activate("world.weather.rain.5");
    trainer.stop_cheats(now);
    check(last("SET_PED_CAN_RAGDOLL")==Args{native.ped.lo,native.ped.hi,1}&&last("SET_ENTITY_INVINCIBLE")==Args{car.lo,car.hi,0}&&last("SET_TIME_SCALE")==Args{fslot(1.f)}&&last("SET_CREATE_RANDOM_COPS")==Args{1}
        &&last("SET_VEHICLE_CHEAT_POWER_INCREASE")==Args{car.lo,car.hi,fslot(1.f)}&&last("SET_WIND_SPEED")==Args{fslot(-1.f)}&&native.timecycle==-1,"stopping cheats hands every classic cheat back");
    check(!trainer.toggled("player.noragdoll")&&!trainer.toggled("vehicle.god")&&trainer.number("vehicle.speedmult")==1&&trainer.classic().rain()==0,"stopped classic cheats read as off");
    const auto after=native.calls.size();tick(600);tick(600);
    check(std::none_of(native.calls.begin()+static_cast<std::ptrdiff_t>(after),native.calls.end(),[](const Call& c){return c.name=="SET_PED_CAN_RAGDOLL"||c.name=="SET_TIME_SCALE"||c.name=="SET_ENTITY_INVINCIBLE";}),"nothing is re-applied after stop");
    trainer.activate("world.freezetime");tick(16);check(last("SET_TIME_SCALE")==Args{fslot(0.f)},"freeze time on again after stop");trainer.update_classic_qualification({});tick(600);
    check(!trainer.toggled("world.freezetime")&&last("SET_TIME_SCALE")==Args{fslot(1.f)},"a lost qualification turns a classic cheat off and restores it");
}
void character_model_scope_tests(){
    Mock native;mandy::Trainer menu(native);menu.activate("settings.experimental");
    native.character=0x072b3ff4;menu.advance(1);menu.set_page("character.models");
    check(!menu.select("replacement.models")&&!menu.select("mandy.autoreapply")&&menu.select("player.model.restore"),"Jason hides Lucia appearance controls but retains generic model restoration");
    check(!menu.activate("replacement.models").ok&&!menu.activate("replacement.choose.lucia").ok&&!menu.activate("mandy.autoreapply").ok,"hidden Lucia controls cannot be re-enabled through stable action IDs on Jason");
    native.character=0xd058819f;menu.advance(501);menu.set_page("character.models");
    check(menu.select("replacement.models")&&menu.select("mandy.autoreapply"),"returning to logical Lucia restores her appearance routes");
    check(menu.activate("replacement.models").ok&&menu.select("replacement.choose.vicki"),"Lucia can navigate to the nested picker before handoff");
    native.character=0x072b3ff4;native.model=0x123456789abc0010ull;menu.advance(1001);
    check(menu.page()=="character.models"&&!menu.select("replacement.models")&&menu.select("player.model.restore"),"a Jason animal handoff leaves the stale Lucia picker at its valid generic parent");
    native.character=0xd058819f;menu.advance(1501);
    check(menu.select("replacement.models")&&menu.select("mandy.autoreapply"),"physical animal appearance does not override the logical Lucia identity check");
    menu.activate("replacement.models");menu.back();check(menu.page()=="character.models","Back from the restored picker returns to Models");
    native.character=0x072b3ff4;menu.advance(2001);menu.back();check(menu.page()=="character","actor handoff keeps the surrounding navigation stack valid");
}
void rejected_model_safety_tests(){
    using namespace mandy;
    auto document=json::parse(R"({"schema":"ProjectMandy.UserModels","version":1,"models":[{"kind":"ped","key":"0x123456789ABC3001","label":"Invented wolf","category":"Animals / Mammals","spawn_blocked_reason":"Local qualification: required behavior component absent"},{"kind":"ped","name":"invented_healthy_fish","label":"Invented healthy fish","category":"Animals / Fish"}]})");
    const auto models=parse_user_models(document);check(models.size()==2&&!models[0].spawn_blocked_reason.empty(),"optional local rejection reason is retained alongside all model metadata");
    for(const auto& invalid:{json::Value(123),json::Value(std::string(385,'x')),json::Value(std::string("bad\nreason"))}){
        auto bad=document;auto* object=std::get_if<json::Value::Object>(&std::get<json::Value::Array>(std::get<json::Value::Object>(bad.data).at("models").data)[0].data);object->at("spawn_blocked_reason")=invalid;
        bool refused=false;try{parse_user_models(bad);}catch(const std::exception&){refused=true;}check(refused,"rejection reason must be bounded printable text");
    }
    Mock port;Trainer menu(port);menu.activate("settings.experimental");unsigned transformed{},spawned{},adapters{};
    menu.configure_player_models(models,[&](auto){++transformed;return ActionResult{true,"Queued"};},[]{return ActionResult{true,"Restore"};},[]{return ActionResult{true,"Recover"};},[]{return std::string{};},[]{return std::string{};},[]{return false;});
    menu.configure_user_models(models,[&](const auto&,auto){++spawned;return ActionResult{true,"Spawn queued"};});
    menu.configure_user_appearance([&](const auto&)->std::optional<ActionResult>{++adapters;return {};});
    const auto hex=[](std::uint64_t key){char text[19]{};std::snprintf(text,sizeof(text),"0x%016llX",static_cast<unsigned long long>(key));return std::string(text);};
    const auto rejected="player.model."+hex(models[0].key),healthy="player.model."+hex(models[1].key),world="world.spawn.ped."+hex(models[0].key);
    menu.set_page("character.playas.unavailable");check(menu.rows().size()==1&&menu.select(rejected),"rejected model keeps its stable action and readable name under Advanced Unavailable models");
    check(menu.details_selected().ok&&menu.details_lines().back()==models[0].spawn_blocked_reason,"unavailable model details explain the exact local qualification reason");
    check(!menu.activate(rejected).ok&&transformed==0&&spawned==0&&adapters==0&&port.calls.empty(),"UI and direct rejected player action never reach streaming, mutation, or appearance adapters");
    menu.configure_model_favorites({models[0].key});menu.set_page("character.playas.favorites");check(!menu.select(rejected)&&!menu.set_model_favorite(models[0].key,true),"existing and new favorites cannot expose a rejected model");
    menu.set_page("character.playas.search");menu.search_items("wolf");check(!menu.select(rejected)&&menu.rows().size()==1&&menu.rows()[0].kind==Kind::Info,"ordinary named search does not suggest a rejected model");menu.search_items("");
    for(const auto& [page,rows]:menu.menu_pages())if(page.starts_with("character.playas.group."))check(std::none_of(rows.begin(),rows.end(),[&](const auto& row){return row.id==rejected;}),"rejected model never remains in ordinary taxonomy families");
    menu.set_page("world.spawn");check(!menu.select(world)&&menu.select("world.spawn.unavailable"),"World puts rejected spawns behind Unavailable models");
    menu.activate("world.spawn.unavailable");check(menu.select(world)&&!menu.activate(world).ok&&spawned==0&&adapters==0,"World rejected spawn cannot dispatch from its UI or direct stable ID");
    check(!menu.activate(rejected).ok&&!menu.activate(world).ok&&transformed==0&&spawned==0&&adapters==0,"search/favorite navigation never removes direct-action protection");
    menu.set_page("character.playas.search");check(menu.select(healthy)&&menu.activate(healthy).ok&&transformed==1,"healthy model remains browsable and transformable regardless of category name");
    check(menu.activate("world.spawn.ped."+hex(models[1].key)).ok&&spawned==1,"healthy World spawn uses its unchanged callback");
    auto alternate=models;alternate[0].spawn_blocked_reason.clear();menu.configure_user_models(alternate,[&](const auto&,auto){++spawned;return ActionResult{true,"Spawn queued"};});
    check(!menu.activate(world).ok&&spawned==1,"a separate World adapter cannot bypass the player index rejection for the same ped");
    menu.configure_user_models(models,[&](const auto&,auto){++spawned;return ActionResult{true,"Spawn queued"};});
    menu.configure_player_models(alternate,[&](auto){++transformed;return ActionResult{true,"Queued"};},[]{return ActionResult{};},[]{return ActionResult{};},[]{return std::string{};},[]{return std::string{};},[]{return false;});
    check(!menu.activate(rejected).ok&&transformed==1,"a separate player adapter cannot bypass the World index rejection for the same ped");
}
void weapon_audit_model_tests(){
    Mock mock;mandy::Trainer trainer(mock);mandy::FeatureHooks hooks;hooks.qualification=[](){mandy::FeatureQualification q;q.native_profile_verified=q.armor_inventory_verified=true;return q;};trainer.configure_features(std::move(hooks));
    check(!trainer.activate("weapons.replace").ok&&mock.calls.empty(),"explicit replacement defaults unavailable and makes zero native calls");
    trainer.load_feature_catalogue(R"({"version":1,"build":1794606036,"entries":[{"kind":"weapon","key":"0x11111111","label":"Synthetic audit weapon","source":"fixture"}]})");
    trainer.set_appearance_busy(true);check(!trainer.activate("weapons.audit").ok&&mock.count("HAS_PED_GOT_WEAPON")==0,"appearance ownership blocks readonly audit before inventory calls");trainer.set_appearance_busy(false);
    check(!trainer.toggled("settings.experimental")&&trainer.activate("weapons.audit").ok,"readonly inventory audit works with experimental mutations disabled");trainer.advance(100);trainer.advance(200);trainer.advance(300);
    check(trainer.features().weapon_audit_complete()&&mock.count("HAS_PED_GOT_WEAPON")==3,"ordinary model ticks retain readonly audit and require three later native reads");
    check(mock.count("SET_CURRENT_PED_WEAPON")==0&&mock.count("REQUEST_MODEL")==0,"audit UI never grants, equips or streams models");
}
void unfreeze_menu_tests(){
    Mock native;mandy::Trainer trainer(native);check(trainer.set_page("teleport")&&trainer.select("teleport.unfreeze"),"Teleport menu exposes explicit Unfreeze player action");
    native.frozen=true;
    check(!trainer.activate("teleport.unfreeze").ok&&native.count("FREEZE_ENTITY_POSITION")==0,"unfreeze respects experimental consent before any actor mutation");
    trainer.activate("settings.experimental");
    check(!trainer.activate("teleport.unfreeze").ok&&native.count("FREEZE_ENTITY_POSITION")==0,"unqualified recovery profile cannot release a freeze");
    trainer.configure_navigation([](){return true;});
    check(trainer.activate("teleport.unfreeze").ok&&trainer.travel().active()&&!trainer.travel().verified()&&!native.frozen,"menu action starts one explicit release and waits for acknowledgement");
    const auto release=std::find_if(native.calls.begin(),native.calls.end(),[](const auto& call){return call.name=="FREEZE_ENTITY_POSITION";});
    check(release!=native.calls.end()&&release->args==std::vector<std::uint64_t>{native.ped.lo,native.ped.hi,0},"freeze recovery uses the actual Entity16 and a false boolean cell");
    trainer.advance(100);trainer.advance(350);check(!trainer.travel().verified(),"two false samples cannot prematurely confirm recovery");trainer.advance(600);
    check(!trainer.travel().active()&&trainer.travel().verified()&&native.count("FREEZE_ENTITY_POSITION")==1,"three stable false reads spanning500ms confirm recovery without repeating the setter");
    check(native.count("SET_ENTITY_COORDS")==0&&native.count("SET_FOCUS_POS_AND_VEL")==0&&native.count("CLEAR_PED_TASKS")==0&&native.count("SET_PLAYER_CONTROL")==0,"Unfreeze menu does not move the actor alter streaming clear tasks or guess control state");
    trainer.set_appearance_busy(true);check(!trainer.activate("teleport.unfreeze").ok&&native.count("FREEZE_ENTITY_POSITION")==1,"appearance work blocks unrelated freeze recovery");trainer.set_appearance_busy(false);
    native.missing.insert("_IS_ENTITY_FROZEN");check(!trainer.activate("teleport.unfreeze").ok&&native.count("FREEZE_ENTITY_POSITION")==1,"missing freeze getter refuses a second unverified release");
    const auto before=native.calls.size();check(!trainer.activate("weapons.replace").ok&&native.calls.size()==before,"unsupported weapon replacement refuses without removing or granting anything");
}
void casino_quarantine_tests(){
    Mock native;mandy::Trainer trainer(native);
    trainer.activate("settings.experimental");trainer.configure_navigation([](){return true;});
    trainer.configure_casino({},mandy::Vec3{10,20,80});
    int handoffs{};trainer.configure_user_appearance([&](const std::string&)->std::optional<mandy::ActionResult>{++handoffs;return mandy::ActionResult{true,"queued"};});
    const auto before=native.calls.size();
    for(const auto* id:{"teleport.casino.inside","teleport.casino.approach"}){
        const auto answer=trainer.activate(id);
        check(!answer.ok&&answer.message.find("Disabled")!=std::string::npos,"quarantined floor action refuses typed transport activation");
    }
    check(handoffs==0&&native.calls.size()==before&&!trainer.travel().active(),"quarantined action cannot yield appearance ownership, call natives or queue travel");
    for(int mode:{1,2,-1})check(!trainer.start_queued_travel({10,20,80},false,mode).ok,"queued lower-floor requests are quarantined independently of UI");
    check(native.calls.size()==before&&!trainer.travel().active(),"queued floor refusal cannot freeze or relocate player");
    trainer.configure_user_appearance({});
    check(trainer.activate("teleport.casino.capture").ok&&trainer.casino_roof()->x==native.pos.x,"read-only roof marker remains available");
}
void owned_release_menu_tests(){
    Mock native;mandy::Trainer trainer(native);trainer.configure_navigation([]{return true;});trainer.activate("settings.experimental");native.defer_thaw=true;
    check(trainer.activate("teleport.apply").ok,"owned menu recovery fixture starts exact travel");
    trainer.advance(100);trainer.advance(5200);trainer.advance(7700);trainer.advance(10200);trainer.advance(15200);
    check(trainer.travel().freeze_owned()&&trainer.travel().release_retry_ready(),"failed bounded releases expose recovery retry rather than losing owner");
    trainer.activate("settings.experimental");check(!trainer.toggled("settings.experimental"),"experimental actions disabled after owned failure");
    check(trainer.set_page("teleport"),"owned recovery is available on main Teleport page");
    const auto row=std::find_if(trainer.rows().begin(),trainer.rows().end(),[](const auto& row){return row.id=="teleport.unfreeze";});
    check(row!=trainer.rows().end()&&row->label=="Retry player release"&&trainer.blocked(*row).empty(),"owned cleanup has a named retry even with experimental toggle off");
    native.defer_thaw=false;check(trainer.activate("teleport.unfreeze").ok,"owner recovery stays authorized after experimental toggle is turned off");
    trainer.advance(15300);trainer.advance(15550);trainer.advance(15800);
    check(!trainer.travel().active()&&!trainer.travel().freeze_owned()&&!native.frozen&&trainer.travel().recovery_confirmed(),"menu recovery confirms actual release and clears travel ownership");
    check(!trainer.activate("teleport.unfreeze").ok,"cleared ownership does not grant permission to release arbitrary later freezes with experiments off");
}
void telekinesis_menu_contract_tests(){
    using namespace mandy;
    struct GrabPort final:SandboxPort {
        SandboxSubject player{{1,2},3,4,{0,0,0}},object{{5,6},7,4,{0,6,1}};bool held{};unsigned throws{};
        std::string blocked(bool,bool=false)const override{return {};}
        std::optional<SandboxSubject> current()override{return player;}
        std::optional<SandboxSubject> inspect(Entity e)override{return sandbox_same(e,player.entity)?player:object;}
        std::optional<SandboxSubject> target()override{return object;}
        bool acquire_target(const SandboxSubject&)override{held=true;return true;}
        bool target_permitted(const SandboxSubject&)override{return held;}
        void release_manipulation(const SandboxSubject&)override{held=false;}
        std::optional<SandboxView> gameplay_view()override{return SandboxView{{0,0,1},{0,0,0},50};}
        bool owner_tick()override{return true;}
        bool freeze(const SandboxSubject&,bool v)override{object.frozen=v;return true;}
        bool collision(const SandboxSubject&,bool v)override{object.collision_disabled=!v;return true;}
        bool move(const SandboxSubject&,Vec3 p)override{object.position=p;return true;}
        bool velocity(const SandboxSubject&,Vec3)override{++throws;return true;}
        bool gameplay_rendering()override{return true;}
        std::int32_t create_camera()override{return 0;}
        bool camera_exists(std::int32_t)override{return false;}
        bool camera_rendering(std::int32_t)override{return false;}
        std::optional<SandboxView> camera_view(std::int32_t)override{return {};}
        bool camera_place(std::int32_t,const SandboxView&)override{return false;}
        bool camera_render(std::int32_t,bool)override{return false;}
        bool camera_destroy(std::int32_t)override{return false;}
    } port;
    Mock native;Trainer menu(native);SandboxController controller(port);menu.configure_sandbox(&controller);bool armed{};
    menu.configure_sandbox_controls([&]{return armed;},[&](bool value){armed=value;return true;});
    unsigned observations{};menu.configure_sandbox_observer([&]{++observations;return ActionResult{true,"Explicit readback captured"};});
    check(menu.activate("sandbox.observe").ok&&observations==1&&!port.held&&menu.last()=="Explicit readback captured","read-only observer dispatches once without experimental mutation permission and updates the footer");
    unsigned blasts{},slams{};bool jumping{};std::string slam_blocker;
    menu.configure_powers([&](){++blasts;return ActionResult{true,"One test pulse queued"};},[]{return std::string{};},[&]{return jumping;},[&](bool on){jumping=on;return ActionResult{true,on?"Jump enabled":"Jump off"};},[]{return std::string{};});
    check(menu.set_page("character.movement")&&menu.activate("sandbox.telekinesis").ok&&menu.page_title()=="Telekinesis","telekinesis opens in Character movement and powers");
    const auto row=[&](std::string_view id)->const Row*{for(const auto& r:menu.rows())if(r.id==id)return &r;return nullptr;};
    check(menu.rows().size()==16&&row("sandbox.lightning")&&row("sandbox.gestures")&&row("sandbox.blast")&&row("sandbox.slam")&&row("sandbox.slam")->label=="Force slam","one ordinary Force slam action joins the stable Telekinesis hierarchy");
    {check(menu.activate("sandbox.gestures").ok&&menu.page_title()=="Power gestures","power gestures open under Telekinesis");check(menu.toggled("gesture.enabled")&&menu.number("gesture.ms")==450&&row("gesture.test")&&row("gesture.mode"),"power gestures default on with tunable timing");
     check(!menu.activate("gesture.test").ok,"the gesture test reports unavailable without a plugin hook");
     bool slam=false;menu.configure_gesture_test([&](bool s){slam=s;return ActionResult{true,"played"};});check(menu.activate("gesture.test_slam").ok&&slam,"the slam test reaches the plugin hook");
     check(menu.activate("gesture.enabled").ok&&!menu.toggled("gesture.enabled"),"gestures switch off from the menu");menu.activate("gesture.enabled");menu.back();}
    check(row("sandbox.hints")&&row("sandbox.hints")->kind==Kind::Page&&row("sandbox.keyboard"),"control hints and keyboard pages sit under Telekinesis");
    unsigned strikes{};
    check(!menu.activate("sandbox.lightning").ok,"unconfigured lightning never dispatches");
    menu.configure_lightning([&]{++strikes;return ActionResult{true,"Checking lightning aim"};},[]{return std::string{};});
    check(!menu.activate("sandbox.lightning").ok&&!strikes,"lightning requires experimental opt-in");
    check(!menu.activate("sandbox.slam").ok&&slams==0,"unconfigured slam never dispatches");
    menu.configure_force_slam([&]{++slams;return ActionResult{true,"One slam queued"};},[&]{return slam_blocker;});
    check(!menu.activate("sandbox.slam").ok&&slams==0,"slam requires explicit experimental opt-in");
    {Trainer detached(native);detached.configure_force_slam([&]{++slams;return ActionResult{true,"unexpected"};},[]{return std::string{};});detached.activate("settings.experimental");check(!detached.activate("sandbox.slam").ok&&slams==0,"slam requires a configured shared sandbox before invoking its backend");}
    check(row("sandbox.hold")&&row("sandbox.release")&&row("sandbox.pull")&&row("sandbox.throw"),"grab, drop, pull and throw have direct named actions");
    check(row("sandbox.armed")&&!menu.toggled("sandbox.armed")&&menu.toggled("sandbox.shortcuts"),"telekinesis starts disarmed with an explicit shared-device mode switch");
    check(!row("sandbox.shortcuts"),"global binding preference stays under Tools rather than duplicating the ordinary mode switch");
    check(menu.set_number("sandbox.distance",2.5)&&controller.hold_distance()==2.5f,"distance supports half-metres without a separate Apply action");
    check(!menu.set_number("sandbox.distance",1)&&!menu.set_number("sandbox.distance",telekinesis_range_metres+1)&&controller.hold_distance()==2.5f,"invalid distance does not change the live hold distance");
    check(menu.set_number("sandbox.distance",150)&&controller.hold_distance()==150.f,"F4 preserves long-range hold distances instead of snapping them to40metres");
    check(!menu.activate("sandbox.hold").ok&&!port.held,"starting telekinesis still requires experimental permission");
    menu.activate("settings.experimental");menu.advance(100);
    check(menu.activate("sandbox.lightning").ok&&strikes==1&&menu.last()=="Checking lightning aim","one menu action starts a single lightning request");
    slam_blocker="Finish the current slam first";
    check(!menu.activate("sandbox.slam").ok&&slams==0&&menu.last()==slam_blocker,"slam callback blocker refuses without a second intent");
    slam_blocker.clear();menu.set_appearance_busy(true);
    check(!menu.activate("sandbox.slam").ok&&slams==0,"slam respects current player-operation exclusion");menu.set_appearance_busy(false);
    check(menu.activate("sandbox.slam").ok&&slams==1&&menu.last()=="One slam queued","stable slam action invokes its callback once and publishes one result");
    menu.set_appearance_busy(true);check(!menu.activate("sandbox.blast").ok&&!blasts,"clothing in progress still excludes blast");
    menu.set_appearance_busy(true,true);
    check(menu.activate("sandbox.blast").ok&&blasts==1&&menu.last()=="One test pulse queued","force blast submits once after clothing timeout and updates its footer");menu.set_appearance_busy(false);
    check(menu.activate("player.super_jump").ok&&jumping&&menu.toggled("player.super_jump"),"normal-jump boost exposes the authoritative enabled state");
    check(menu.activate("sandbox.hold").ok&&port.held&&armed,"stable automation grab action arms the input mode and starts the controller");
    controller.advance(116);controller.hold_distance(12.25f);
    check(menu.activate("sandbox.slam").ok&&slams==2,"held target can reach the slam callback that owns release-before-action handoff");
    check(menu.activate("sandbox.blast").ok&&blasts==2,"held target can reach the blast callback that owns release-before-action handoff");
    check(menu.number("sandbox.distance")==12.25&&menu.suffix(*row("sandbox.distance"))=="12.25","distance changed by gameplay controls remains visible in F4");
    check(menu.activate("sandbox.pull").ok&&menu.number("sandbox.distance")==2.5,"pull updates the actual controller and displayed value");
    menu.set_appearance_busy(true);
    check(menu.activate("sandbox.release").ok,"drop remains available while the held sandbox owns player-operation exclusion");
    check(!menu.activate("sandbox.slam").ok&&slams==2&&!menu.activate("sandbox.blast").ok&&blasts==2,"already pending cleanup cannot dispatch either follow-up callback again");
    controller.advance(132);controller.advance(250);menu.set_appearance_busy(false);
    check(!controller.active()&&!port.held&&!port.object.frozen&&!port.object.collision_disabled,"menu drop restores the target's physics and releases manipulation");
    check(menu.activate("sandbox.hold").ok&&menu.activate("sandbox.shortcuts").ok&&!menu.toggled("sandbox.shortcuts"),"disabling shortcuts also requests cleanup of a held target");
    controller.advance(300);controller.advance(450);
    check(!controller.active()&&!port.held&&!armed,"shortcut disable cannot strand the held target or leave controller buttons captured");
    check(!menu.activate("sandbox.armed").ok,"disabled bindings cannot be reactivated by a stale mode value");
    menu.activate("sandbox.shortcuts");check(menu.activate("sandbox.armed").ok&&armed,"F4 mode toggle can arm without an Insert key or synthetic keyboard event");
    armed=false;check(!menu.toggled("sandbox.armed"),"controller disarm is reflected by the authoritative F4 mode value");
    menu.activate("sandbox.armed");check(armed&&menu.activate("sandbox.stop").ok&&!armed,"Stop and restore controls also holsters the ability input mode");
    check(menu.set_page("weapons")&&!menu.select("sandbox.telekinesis"),"Weapons does not duplicate the Character power route");
    check(menu.activate("sandbox.telekinesis").ok,"stable telekinesis automation action remains available from any page");
    menu.activate("settings.experimental");check(!jumping,"disabling experimental actions also disables jump monitoring");
    menu.set_page("sandbox");
    check(std::none_of(menu.rows().begin(),menu.rows().end(),[](const auto& r){return r.id=="sandbox.hold"||r.id=="sandbox.throw";}),"movement menu has no duplicate telekinesis action list");
}
void appearance_watch_tests(){
    using namespace mandy;AppearanceWatch watch;const Entity first{0x10001,0x20002},second{0x30003,0x40004};
    check(!watch.enabled()&&!watch.observe(first,0,false),"appearance watcher defaults off");watch.enable(true);
    check(!watch.observe(first,0,false)&&!watch.observe(first,499,false)&&!watch.observe(first,500,false),"watcher samples at most twice per second and requires stable identity");
    check(watch.observe(first,1000,false),"stable Lucia generation requests first opt-in reapply");watch.attempted(1000,true);watch.applied(first,1200);
    check(!watch.observe(first,1500,false)&&!watch.observe(first,2000,false),"successful outfit is not forced periodically on unchanged ped");
    check(!watch.observe(second,2500,false)&&!watch.observe(second,3000,false)&&watch.observe(second,3500,false),"new complete sixteen-byte identity gets its own stable generation");watch.attempted(3500,false);
    check(!watch.observe(second,4000,false)&&watch.observe(second,8500,false),"first failed attempt has five-second backoff");watch.attempted(8500,false);
    check(!watch.observe(second,9000,false)&&watch.observe(second,18500,false),"second failed attempt has ten-second backoff");watch.attempted(18500,false);
    check(!watch.observe(second,38500,false),"three attempts exhaust the per-generation retry budget");
    watch.request_reapply();check(watch.observe(second,39000,false),"explicit scene-reset request starts a new bounded retry generation");watch.attempted(39000,true);watch.applied(second,39200);
    watch.observe({},39500,false);watch.observe({},40000,false);watch.observe({},40500,false);
    check(!watch.observe(second,41000,false)&&!watch.observe(second,41500,false)&&watch.observe(second,42000,false),"one-second player availability gap permits reapply after stable return");
    watch.request_reapply();check(!watch.observe(second,42500,true),"existing task busy guard prevents concurrent reapply");watch.enable(false);check(!watch.observe(first,50000,false),"watcher disable prevents further requests");
    AppearanceWatch identity;identity.enable(true);identity.observe(first,0,false,1);identity.observe(first,1000,false,1);identity.attempted(1000,true);identity.applied(first,1000);
    check(!identity.observe(first,1500,false,-1),"post-apply identity settling grace suppresses premature reset");
    check(!identity.observe(first,6000,false,-1)&&identity.observe(first,6500,false,-1),"same-ped head/body/hair loss needs two consecutive authoritative samples");identity.attempted(6500,false);const auto generation=identity.generation();
    check(!identity.observe(first,7000,false,-1)&&identity.generation()==generation&&identity.attempts()==1,"persistent identity loss is latched without resetting retry budget");
    identity.observe(first,7500,false,1);identity.observe(first,8000,false,1);identity.observe(first,8500,false,-1);
    check(identity.observe(first,9000,false,-1)&&identity.generation()==generation+1,"verified identity recovery permits a later independent reset event");
}
}
void powers_menu_integration_tests(){
    {
        Mock native;mandy::Trainer wanted(native);check(wanted.set_page("wanted"),"wanted controls have one stable menu route");
        const auto find=[&](std::string_view id)->const mandy::Row*{for(const auto& row:wanted.rows())if(row.id==id)return &row;return nullptr;};
        check(find("wanted.current")&&find("wanted.current")->label=="Current wanted level"&&find("wanted.level")&&find("wanted.set")&&find("wanted.cap"),"actual current level, desired level, Apply and maximum cap are distinct controls");
        check(find("wanted.transfer")&&find("wanted.transfer")->label=="Transfer Heat","transfer on standard Wanted page");
        wanted.back();check(wanted.page()=="behavior"&&find("npc")&&find("behavior.fun")&&find("behavior.police"),"shared behavior menu");
        check(wanted.activate("behavior.police").ok&&find("npc.offduty")&&find("player.policeignore")&&find("world.nocops")&&find("wanted.responders")&&find("wanted.patrol"),"police controls together");
        check(!wanted.activate("wanted.responders").ok,"group action needs qualification");
        check(wanted.set_page("behavior.fun")&&find("npc.riot")&&find("npc.mutiny")&&find("npc.manhunt"),"presets together");
        int marks=0;
        unsigned stars=0;bool patrol=false;
        wanted.configure_mark_npc([&](unsigned level,bool filter){stars=level;patrol=filter;++marks;return mandy::ActionResult{true,"NPC requested"};});
        check(find("wanted.mark")&&wanted.activate("wanted.mark").ok&&marks==1&&stars==1&&!patrol,"separate NPC incident can be requested without player heat");
        check(find("wanted.five")&&wanted.activate("wanted.five").ok&&marks==2&&stars==5&&!patrol,"five star ambient NPC");
        check(wanted.activate("wanted.patrol").ok&&marks==3&&stars==5&&patrol,"one patrol model only");
        int batch=0;
        wanted.configure_mark_responders([&](bool nearby){batch+=nearby?10:1;return mandy::ActionResult{true,"Started"};});
        check(wanted.activate("wanted.responders").ok&&batch==1&&marks==3,"group command has a separate handler");
        check(wanted.activate("wanted.nearby").ok&&batch==11,"one nearby report pass");
        wanted.configure_conflict([&](bool suspects,bool rogue){batch+=rogue?10000:suspects?100:1000;return mandy::ActionResult{true,"Fight"};});
        check(wanted.activate("wanted.crossfire").ok&&batch==1011,"responder pairs");
        check(wanted.activate("wanted.resist").ok&&batch==1111,"wanted NPC versus responder");
        check(wanted.activate("wanted.rogue").ok&&batch==11111,"split responders");
        check(wanted.set_page("npc")&&find("npc.stop"),"NPC menu reachable");
        int issued=0;
        wanted.configure_npc_control([&](std::string_view action,unsigned scope,unsigned level,unsigned aggression){
            check(action=="npc.both"&&scope==2&&level==3&&aggression==1,"NPC controls independent");
            ++issued;return mandy::ActionResult{true,"queued"};
        });
        wanted.set_number("npc.scope",2);wanted.set_number("npc.stars",3);wanted.set_number("npc.intensity",1);
        check(wanted.activate("npc.both").ok&&issued==1&&wanted.set_page("wanted"),"issue one combined command");
        wanted.back();wanted.back();check(wanted.page()=="root"&&wanted.rows()[wanted.cursor()].id=="behavior","Back selects Character behavior");
        check(wanted.activate("behavior").ok&&wanted.activate("npc").ok,"root to NPC controls");
        wanted.back();check(wanted.page()=="behavior"&&wanted.rows()[wanted.cursor()].id=="npc","NPC Back preserves selection");
        std::vector<std::string> calls;
        wanted.configure_npc_control([&](std::string_view action,unsigned scope,unsigned level,unsigned aggression){
            check(level==5&&aggression==2,"preset fixes level and aggression");
            calls.push_back(std::string(action)+std::to_string(scope));return mandy::ActionResult{true,"issued"};
        });
        for(auto id:{"npc.riot","npc.manhunt","npc.mutiny","npc.offduty"})check(wanted.activate(id).ok,"preset dispatch");
        check(calls==std::vector<std::string>{"npc.attack1","npc.both1","npc.both2","npc.retire2"}&&wanted.number("npc.stars")==3&&wanted.number("npc.intensity")==1,"presets keep custom selections");
        wanted.set_page("wanted");
        int transfers=0;
        wanted.configure_transfer_heat([&]{++transfers;return mandy::ActionResult{true,"Checking pursuit"};});
        check(wanted.activate("wanted.transfer").ok&&transfers==1,"one menu activation submits once");
        check(!wanted.activate("wanted.set").ok,"unconfigured explicit wanted setter is unavailable rather than a successful no-op");
        unsigned requests{},desired=99;std::optional<unsigned> observed=2;std::string blocked;
        wanted.configure_wanted_level([&](unsigned value){++requests;desired=value;return mandy::ActionResult{true,"Wanted request queued once"};},[&]{return observed;},[&]{return blocked;});
        const auto reads=native.calls.size();check(wanted.suffix(*find("wanted.current"))=="2"&&native.calls.size()==reads,"current level presentation uses cached data without native rendering calls");
        check(wanted.set_number("wanted.level",6)&&!wanted.set_number("wanted.level",7)&&!wanted.set_number("wanted.level",3.5),"wanted selection accepts exact bounded integer levels");
        check(wanted.activate("wanted.set").ok&&requests==1&&desired==6&&native.cap==6,"stable Apply action forwards selected level once without changing maximum cap");
        blocked="One wanted request is awaiting readback";check(!wanted.activate("wanted.set").ok&&requests==1,"one pending wanted operation cannot dispatch again");blocked.clear();
        check(wanted.activate("wanted.clear").ok&&requests==2&&desired==0,"existing Clear action shares the correlated zero-level path when configured");
        observed.reset();check(wanted.suffix(*find("wanted.current"))=="unavailable","missing current observation is explicit rather than fabricated zero");
    }
    Mock port;mandy::Trainer trainer(port);trainer.activate("settings.experimental");
    bool dash{};trainer.configure_air_dash([&]{return dash;},[&](bool on){dash=on;return mandy::ActionResult{true,"Dash setting changed"};},[]{return std::string{};});
    check(trainer.activate("player.air_dash").ok&&dash,"Air dash uses the shared menu action");
    trainer.activate("settings.experimental");check(!dash,"Disabling experimental actions disables air dash");trainer.activate("settings.experimental");
    unsigned hops{};trainer.configure_vehicle_hop([&]{++hops;return mandy::ActionResult{true,"Hop pending"};},[]{return std::string{};});
    check(trainer.activate("vehicle.hop").ok&&hops==1,"Vehicle hop dispatches the shared action once");
    bool pending{};unsigned changes{};std::uint64_t requested{};
    trainer.configure_player_models({{"ped","Invented human model",0x123456789abcdef0ull}},[&](std::uint64_t model){++changes;requested=model;pending=true;return mandy::ActionResult{true,"Model pending"};},[]{return mandy::ActionResult{false,"No original yet"};},[]{return mandy::ActionResult{true,"Observing only"};},[]{return std::string("Model request pending");},[]{return std::string{};},[&]{return pending;});
    check(trainer.set_page("character.playas"),"Playable models have a native standalone-menu page");check(trainer.search_supported()&&trainer.search_page()=="character.playas.search","model browser supports its own search route");check(trainer.set_page("character.playas.search"),"named models are browsed through a searchable child page");
    const auto rows=trainer.rows();const auto it=std::find_if(rows.begin(),rows.end(),[](const auto&r){return r.label=="Invented human model";});check(it!=rows.end(),"A named model is selectable without a hash label");
    check(trainer.activate(it->id).ok&&changes==1&&requested==0x123456789abcdef0ull,"Full model identity reaches one backend transaction");
    check(!trainer.activate(it->id).ok&&changes==1,"Pending model request cannot be duplicated");
    check(trainer.activate("player.model.status").ok&&trainer.activate("player.model.recover").ok,"Pending status and reconciliation remain accessible");
    check(!trainer.activate("player.model.restore").ok,"Restore cannot race the original model request");
    unsigned continued{};trainer.configure_live_tests([]{return mandy::ActionResult{true,"Target queued"};},[&]{++continued;return mandy::ActionResult{true,"Same intent"};});check(trainer.activate("player.model.continue").ok&&continued==1&&changes==1,"explicit continuation remains reachable during a pending model without resubmitting it");
    pending=false;trainer.back();check(trainer.page()=="character.playas","Model search Back returns to model categories");trainer.back();check(trainer.page()=="character.models","Model root Back returns to Models and animals");trainer.back();check(trainer.page()=="character","Models Back returns to Character");
    trainer.configure_player_models({{"ped","Raccoon (installed species)",0x123456789abc0010ull,"Animals / Mammals"},{"ped","Bald Eagle",0x123456789abc0011ull,"Animals / Birds"},{"ped","Catfish",0x123456789abc0012ull,"Animals / Fish"}},[](auto){return mandy::ActionResult{true,"Selected"};},[]{return mandy::ActionResult{true,"Restore"};},[]{return mandy::ActionResult{true,"Observe"};},[]{return std::string{};},[]{return std::string{};},[]{return false;});
    const bool prior_experimental=trainer.toggled("settings.experimental");if(prior_experimental)trainer.activate("settings.experimental");
    unsigned charge_calls{},attack_calls{};
    check(!trainer.activate("player.animal.charge").ok,"unconfigured typed charge refuses rather than reporting unknown or success");
    trainer.configure_animal_charge([&]{++charge_calls;return mandy::ActionResult{false,"charge blocked by current animal contract"};});
    trainer.configure_animal_attack([&]{++attack_calls;return mandy::ActionResult{true,"melee accepted"};},[] {return mandy::ActionResult{true,"cancelled"};});
    check(!trainer.activate("player.animal.charge").ok&&charge_calls==0,"experimental admission blocks charge before callback");
    trainer.activate("settings.experimental");
    check(!trainer.activate("player.animal.charge").ok&&charge_calls==1&&attack_calls==0,"charge invokes only qualified charge callback and preserves refusal");
    trainer.configure_animal_charge([&]{++charge_calls;return mandy::ActionResult{true,"charge queued once"};});
    check(trainer.activate("player.animal.charge").ok&&charge_calls==2&&attack_calls==0,"new typed charge reaches charge semantic action once");
    check(trainer.activate("player.animal.attack").ok&&attack_calls==1&&charge_calls==2,"existing attack ID retains separate melee semantics");
    if(!prior_experimental)trainer.activate("settings.experimental");
    trainer.set_page("character.playas");check(std::none_of(trainer.rows().begin(),trainer.rows().end(),[](const auto&r){return r.id=="player.model.status"||r.id=="player.model.continue"||r.id=="player.model.recover";}),"model diagnostics live under Advanced rather than ordinary root");
    auto animal=std::find_if(trainer.rows().begin(),trainer.rows().end(),[](const auto&r){return r.label=="Animals";});check(animal!=trainer.rows().end(),"prepared category paths form one Animals parent");const auto animalpage=animal->id;trainer.set_page(animalpage);check(trainer.rows().size()==3,"species category children remain separate and data-driven");
    trainer.set_page("character.playas.favorites");check(trainer.rows().size()==4,"resolved label suggestions include Raccoon/Bald Eagle and exclude Catfish");
    unsigned favorites_saved{};trainer.configure_model_favorites({},[&](const auto& keys){++favorites_saved;check(keys.size()==1,"favorite save contains exact original user selection only");});check(trainer.set_model_favorite(0x123456789abc0012ull,true)&&favorites_saved==1,"private favorite callback persists a known full model identity");check(!trainer.set_model_favorite(0x123456789abc0099ull,true)&&favorites_saved==1,"unknown favorite identities cannot be invented");trainer.set_page("character.playas.favorites");check(trainer.rows().size()==3&&trainer.rows()[0].label=="Catfish","explicit favorites override label suggestions without changing model mappings");
    std::vector<mandy::UserModel> family_models={{"ped","Raccoon male",0x123456789abc0010ull,"Animals / Mammals","raccoon","Raccoon","Male"},{"ped","Raccoon female",0x123456789abc0011ull,"Animals / Mammals","raccoon","Raccoon","Female"},{"ped","Named person",0x123456789abc0012ull,"Other models"},{"ped","Unidentified model 0x123456789abc0013",0x123456789abc0013ull,"Unidentified models (experimental)"},{"ped","Mermaid",0x123456789abc0014ull,"Animals / Other species","mermaid","Mermaid",""},{"ped","Tabby",0x123456789abc0015ull,"Animals / Cats","tabby","Tabby",""}};
    trainer.configure_player_models(family_models,[](auto){return mandy::ActionResult{true,"Selected"};},[]{return mandy::ActionResult{true,"Restore"};},[]{return mandy::ActionResult{true,"Observe"};},[]{return std::string{};},[]{return std::string{};},[]{return false;});
    trainer.set_page("character.playas");check(trainer.rows().size()==10&&trainer.rows()[0].id=="player.animal.attack"&&trainer.rows()[1].id=="player.animal.charge"&&trainer.rows()[2].id=="player.animal.cancel"&&trainer.rows()[3].id=="player.animal.intimidation"&&trainer.rows()[4].label=="Favorites"&&trainer.rows()[5].label=="Animals"&&trainer.rows()[6].label=="People"&&trainer.rows()[9].label=="Advanced","model root exposes separate attack, charge and cancel before browsing routes");
    check(trainer.rows()[0].label=="Attack nearby NPC"&&trainer.rows()[1].label=="Charge nearby NPC","attack and charge labels describe their separate actions");
    check(trainer.row_description(trainer.rows()[0]).find("F12")==std::string::npos&&trainer.row_description(trainer.rows()[1]).find("F12")!=std::string::npos,"only charge details advertise the retained F12 binding");
    trainer.set_page("character.playas.animals");check(trainer.rows().size()==2,"unclassified creatures do not appear among ordinary animal categories");const auto mammals=std::find_if(trainer.rows().begin(),trainer.rows().end(),[](const auto&r){return r.label=="Mammals";});check(mammals!=trainer.rows().end(),"supplied mammal category remains browseable");trainer.set_page(mammals->id);check(trainer.rows().size()==1&&trainer.rows()[0].label=="Raccoon"&&trainer.rows()[0].kind==mandy::Kind::Page,"two exact variants collapse into one supplied family row");const auto family_page=trainer.rows()[0].id;trainer.set_page(family_page);check(trainer.rows().size()==2&&trainer.rows()[0].label=="Male"&&trainer.rows()[1].label=="Female","family child exposes exact variant labels and action identities");const auto exact_variant=trainer.rows()[1].id;check(exact_variant=="player.model.0x123456789ABC0011","family grouping preserves full original model action ID");
    trainer.set_page("character.playas.people");check(trainer.rows().size()==1&&trainer.rows()[0].label=="Named person","named Other models are presented as People");trainer.set_page("character.playas.unidentified");check(trainer.rows().size()==1&&trainer.rows()[0].label.starts_with("Unidentified model"),"unresolved identities remain explicitly browseable only behind Advanced");trainer.set_page("character.playas.creatures");check(trainer.rows().size()==1&&trainer.rows()[0].label=="Mermaid","unclassified named creatures remain behind Advanced");
    trainer.set_page("character.playas.search");trainer.search_items("Unidentified");check(trainer.rows().size()==1&&trainer.rows()[0].kind==mandy::Kind::Info,"ordinary search never emits unidentified hash rows");trainer.search_items("Female");check(trainer.rows().size()==1&&trainer.rows()[0].id==exact_variant,"ordinary search matches supplied variant labels");trainer.search_items("");
    check(mandy::suggested_model_favorite(family_models.back()),"cat-category favorites remain suggested when breed labels omit Cat");
    trainer.configure_model_favorites({0x123456789abc0013ull,0x123456789abc0014ull});trainer.set_page("character.playas.favorites");check(std::count_if(trainer.rows().begin(),trainer.rows().end(),[](const auto&r){return r.id.starts_with("player.model.0x");})==2,"explicit saved unknown and unclassified favorites remain visible without ordinary-search exposure");
    std::vector<mandy::UserModel> many;for(unsigned i=0;i<130;++i)many.push_back({"ped","Invented model "+std::to_string(i),0x123456789abc0000ull+i,"Other models"});
    trainer.configure_player_models(many,[](auto){return mandy::ActionResult{true,"Selected"};},[]{return mandy::ActionResult{true,"Restore"};},[]{return mandy::ActionResult{true,"Observe"};},[]{return std::string{};},[]{return std::string{};},[]{return false;});
    trainer.set_page("character.playas");check(trainer.rows().size()<=10,"large named model input does not flatten hundreds of entries into the root");
    trainer.set_page("character.playas.search");trainer.move(100);check(trainer.search_items("model 129").ok&&trainer.rows().size()==1&&trainer.cursor()==0,"model search reconciles a stale large-list cursor to its unique named result");
    check(trainer.activate(trainer.rows()[0].id).ok,"filtered model preserves its stable underlying action identity");
    std::vector<mandy::UserModel> birds;for(unsigned i=0;i<70;++i)birds.push_back({"ped","Invented bird "+std::to_string(i),0x123456789abd0000ull+i,"Animals / Birds"});birds.push_back({"ped","Invented moth",0x123456789abe0000ull,"Animals / Insects"});
    trainer.configure_player_models(birds,[](auto){return mandy::ActionResult{true,"Selected"};},[]{return mandy::ActionResult{true,"Restore"};},[]{return mandy::ActionResult{true,"Observe"};},[]{return std::string{};},[]{return std::string{};},[]{return false;});
    trainer.set_page("character.playas.animals");const auto bird_route=std::find_if(trainer.rows().begin(),trainer.rows().end(),[](const auto&r){return r.label=="Birds";});check(bird_route!=trainer.rows().end(),"Birds category is independently reachable");const auto bird_id=bird_route->id;trainer.set_page(bird_id);check(trainer.rows().size()==70&&std::all_of(trainer.rows().begin(),trainer.rows().end(),[](const auto&r){return r.kind==mandy::Kind::Action;}),"more than64 named birds remain one scrollable list, never misleading alphabetical range pages");trainer.move(69);check(trainer.cursor()==69,"last bird remains selectable through normal scrolling");trainer.back();check(trainer.page()=="character.playas.animals","Birds Back returns to the animal taxonomy");
}

void model_family_parser_tests(){
    const auto old=mandy::parse_user_models(mandy::json::parse(R"({"schema":"ProjectMandy.UserModels","version":1,"models":[{"kind":"ped","label":"Invented animal","key":"0x123456789abcdef0"}]})"));check(old.size()==1&&old[0].family_id.empty(),"old version1 model payload remains compatible");
    const auto fresh=mandy::parse_user_models(mandy::json::parse(R"({"schema":"ProjectMandy.UserModels","version":1,"models":[{"kind":"ped","label":"Invented animal","key":"0x123456789abcdef0","family_id":"invented","family_label":"Invented family","variant_label":"Female"}]})"));check(fresh[0].family_id=="invented"&&fresh[0].family_label=="Invented family"&&fresh[0].variant_label=="Female","optional family fields retain exact supplied relationships");
    for(const auto& bad:{std::string("123"),std::string("\"bad\\nlabel\"")}){bool refused=false;try{mandy::parse_user_models(mandy::json::parse(std::string(R"({"schema":"ProjectMandy.UserModels","version":1,"models":[{"kind":"ped","label":"Invented","key":"0x123456789abcdef0","family_id":)")+bad+"}]}"));}catch(...){refused=true;}check(refused,"family fields reject non-string/control characters");}
}
void model_terminal_footer_tests(){
    Mock native;mandy::Trainer trainer(native,{},[](int){return mandy::ActionResult{true,"off"};});
    bool pending=false;unsigned requests{},reads{};std::string status="Loading model";
    trainer.configure_player_models({{"ped","Invented eagle",0x123456789abcdef0ull}},[&](auto){++requests;pending=true;return mandy::ActionResult{true,"Model preparation queued"};},[]{return mandy::ActionResult{false,"No original"};},[]{return mandy::ActionResult{true,"Observe pending"};},[&]{++reads;return status;},[]{return std::string{};},[&]{return pending;});
    trainer.activate("settings.experimental");trainer.set_page("character.playas.search");const auto id=trainer.rows()[0].id;
    check(trainer.activate(id).ok&&requests==1,"one model request arms terminal display observation");
    check(!trainer.activate(id).ok&&requests==1,"rejected duplicate retains original model intent");
    trainer.advance(1);status="Model preparation timed out before submission; cleanup pending";trainer.advance(101);
    check(trainer.last().find("still pending")!=std::string::npos&&reads==0,"timeout wording cannot clear actual pending cleanup");
    pending=false;status="Model preparation timed out before submission";trainer.advance(201);
    check(trainer.last()=="Invented eagle: Model preparation timed out before submission"&&reads==1,"released timeout replaces stale duplicate refusal with model-specific terminal status");
    trainer.advance(301);check(reads==1,"terminal state is consumed once without per-frame status work");
    check(trainer.activate(id).ok&&requests==2,"released model can be selected again without resetting controller ownership");
    trainer.set_message("Unrelated action completed");pending=false;status="Old model failed";trainer.advance(401);
    check(trainer.last()=="Unrelated action completed"&&reads==1,"old model completion cannot overwrite a newer unrelated result");
    check(trainer.activate(id).ok&&requests==3,"a new request replaces the prior display observer");
    pending=false;status="Exact player model confirmed";trainer.advance(501);
    check(trainer.last()=="Invented eagle: Exact player model confirmed"&&reads==2,"a later model request publishes its own terminal status");
}



mandy::json::Value::Array review_menu_tree(mandy::Trainer& trainer){
    std::vector<std::string> queue{"root"};std::set<std::string> seen;mandy::json::Value::Array output;
    for(std::size_t at=0;at<queue.size();++at){const auto page=queue[at];if(!seen.insert(page).second)continue;
        check(trainer.set_page(page),"every reachable menu page opens");check(!trainer.rows().empty(),("no reachable menu is empty: "+page).c_str());
        std::set<std::string> ids;mandy::json::Value::Array rows;const auto current=trainer.rows();
        for(const auto& row:current){check(!row.id.empty()&&!row.label.empty(),"every row has an ID and label");check(ids.insert(row.id).second,("no duplicate row IDs in one page: "+page+" / "+row.id).c_str());check(trainer.select(row.id),"every reachable row is selectable");
            rows.push_back(mandy::json::Value::Object{{"id",row.id},{"label",row.label},{"description",trainer.row_description(row)},{"kind",static_cast<int>(row.kind)}});
            if(row.kind==mandy::Kind::Page){const auto cursor=trainer.cursor();check(trainer.activate(row.id).ok&&trainer.page()==row.id,"every submenu opens its declared destination");trainer.back();check(trainer.page()==page&&trainer.cursor()==cursor,"every submenu Back restores parent and selection");queue.push_back(row.id);}
        }
        output.push_back(mandy::json::Value::Object{{"page",page},{"title",trainer.page_title(page)},{"rows",rows}});
    }
    return output;
}
void whole_menu_presentation_tests(){
    check(mandy::suggested_model_favorite({"ped","Wolf",0x123456789ABC1001ull,"Animals / Mammals"}),"wolf labels receive an initial favorite suggestion without an embedded model key");
    check(mandy::suggested_model_favorite({"ped","Skunk Ape",0x123456789ABC1002ull,"Animals / Special creatures"}),"Bigfoot folklore labels can be suggested using local metadata only");
    Mock port;mandy::Trainer menu(port);const auto pages=review_menu_tree(menu);check(pages.size()>40,"all eight primary menu trees are walked");check(port.calls.empty(),"browsing every menu invokes no gameplay natives");
    menu.set_page("character");check(menu.rows().front().id=="character.models","animal and model controls come first");menu.activate("character.models");check(menu.rows().front().id=="character.playas","animal browser is the first model control");
    menu.set_page("tools");check(!menu.select("tools.live_tests")&&!menu.select("diagnostics")&&!menu.select("progress"),"research and diagnostics stay under Tools Advanced");
    std::set<std::string> preserved;for(const auto& [page,rows]:menu.menu_pages()){(void)page;for(const auto& row:rows)preserved.insert(row.id);}
    for(const auto* id:{"teleport.read","vehicle.item","vehicle.spawn","weapons.giveall","mandy.skin","save.apply"})check(preserved.contains(id),"legacy action ID remains available after regrouping");
    menu.set_page("weapons.manual");check(!menu.activate("weapons.giveall").ok&&port.calls.empty(),"bulk action cannot queue inventory drops");
    menu.set_page("weapons.controls");check(menu.select("weapons.unlimitedammo")&&menu.select("weapons.clip"),"both ammunition cheats survive presentation regrouping");
    menu.load_feature_catalogue(R"({"version":1,"build":1794606036,"entries":[{"kind":"weapon","key":"0x11111111","label":"zebra","category":"Rifles","source":"fixture"},{"kind":"weapon","key":"0x22222222","label":"Alpha","category":"Rifles","source":"fixture"}]})");
    menu.set_page("weapons.catalog.0");check(menu.rows().size()==2&&menu.rows()[0].label=="Alpha"&&menu.rows()[1].label=="zebra","indexed equipment is alphabetized case-insensitively");menu.set_page("weapons.controls");check(menu.select("weapons.unlimitedammo"),"catalog refresh preserves grouped cheats");
}

// Optional private input audit: exercise the actual menu model without selecting
// any gameplay action. No installation-derived fixture enters the repository.
void review_private_model_catalogue(const char* input,const char* output){
    std::ifstream file(input,std::ios::binary);check(bool(file),"private model review input opens");const std::string text{std::istreambuf_iterator<char>(file),{}};check(text.size()<=1048576,"private model review input bounded");const auto models=mandy::parse_user_models(mandy::json::parse(text,1048576));Mock native;mandy::Trainer trainer(native);
    trainer.configure_player_models(models,[](auto)->mandy::ActionResult{throw std::runtime_error("private audit must never transform a player");},[]{return mandy::ActionResult{};},[]{return mandy::ActionResult{};},[]{return std::string{};},[]{return std::string{};},[]{return false;});
    std::map<std::string,std::string> expected;for(const auto& m:models)if(m.category.starts_with("Animals /")&&m.spawn_blocked_reason.empty())expected.emplace("player.model."+([](std::uint64_t key){char out[19]{};std::snprintf(out,sizeof(out),"0x%016llX",static_cast<unsigned long long>(key));return std::string(out);})(m.key),m.category.substr(10));
    struct Page{std::string id,path;};std::vector<Page> queue{{"character.playas.animals",""}};std::set<std::string> visited,seen;mandy::json::Value::Array pages,items;
    for(std::size_t at=0;at<queue.size();++at){const auto page=queue[at];check(visited.insert(page.id).second,"animal page visited exactly once");check(trainer.set_page(page.id),"animal review page opens");const auto rows=trainer.rows();pages.push_back(mandy::json::Value::Object{{"id",page.id},{"path",page.path},{"rows",static_cast<int>(rows.size())}});
        for(const auto& row:rows){check(trainer.select(row.id),"every reviewed animal row is selectable");if(row.kind==mandy::Kind::Page){const auto cursor=trainer.cursor();check(trainer.activate(row.id).ok&&trainer.page()==row.id,"every animal submenu navigates to its own page");trainer.back();check(trainer.page()==page.id&&trainer.cursor()==cursor,"Back restores the correct parent and selection");queue.push_back({row.id,page.path.empty()?row.label:page.path+" / "+row.label});}
            else if(row.kind==mandy::Kind::Action&&row.id.starts_with("player.model.")){const auto found=expected.find(row.id);check(found!=expected.end(),"animal tree contains no human or unidentified model");check(page.path==found->second||page.path.starts_with(found->second+" / "),"animal action remains under its exact prepared taxonomy");check(seen.insert(row.id).second,"animal model appears exactly once in taxonomy tree");items.push_back(mandy::json::Value::Object{{"id",row.id},{"label",row.label},{"path",page.path}});}
        }
    }
    check(seen.size()==expected.size(),"every prepared animal model is reachable through actual menu navigation");std::ofstream out(output);check(bool(out),"private review output opens");out<<mandy::json::dump(mandy::json::Value::Object{{"animal_models",static_cast<int>(seen.size())},{"pages",pages},{"items",items},{"no_gameplay_actions",true},{"all_menus",review_menu_tree(trainer)}});check(bool(out),"private review output written");
}

void public_presentation_tests(){
    Mock native;mandy::Trainer trainer(native,{},{});trainer.hide_developer_controls();
    check(trainer.set_page("tools"),"Public Tools opens");
    for(const auto& row:trainer.rows())check(row.id!="tools.advanced"&&!row.id.starts_with("tools.live_tests")&&row.id!="diagnostics","Public Tools hides development routes");
    check(trainer.set_page("root")&&trainer.rows().size()==8,"Public trainer retains eight ordinary sections");
    check(trainer.set_page("weapons.advanced"),"Advanced recovery remains callable");
    for(const auto& row:trainer.rows())check(row.id!="weapons.validation"&&row.id!="weapons.manual","Public weapons omit audit/manual research controls");
    check(native.calls.empty(),"Hiding developer UI invokes no gameplay actions");
}

void model_metadata_refresh_tests(){
    Mock native;mandy::Trainer trainer(native);int applications{},spawns{};
    const std::uint64_t key=0x1111222233334444ull;
    const std::string id="player.model.0x1111222233334444";
    std::vector<mandy::UserModel> initial{{"ped","Original synthetic bird",key,"Animals / Birds"}};
    trainer.configure_player_models(initial,[&](auto choice){++applications;return mandy::ActionResult{choice==key,"original apply callback"};},[]{return mandy::ActionResult{true,"restore"};},[]{return mandy::ActionResult{true,"recover"};},[]{return std::string("idle");},[]{return std::string{};},[]{return false;});
    trainer.configure_user_models(initial,[&](const auto&,auto){++spawns;return mandy::ActionResult{true,"original spawn callback"};});
    trainer.configure_model_favorites({key});trainer.set_page("character.playas.search");check(trainer.select(id),"Select stable model identity before metadata arrives");
    auto updated=initial;updated[0].label="Corrected synthetic bird";updated.push_back({"ped","Another synthetic bird",0x2222333344445555ull,"Animals / Birds"});
    trainer.refresh_player_model_metadata(updated);trainer.refresh_user_model_metadata(updated);
    check(trainer.model_favorites()==std::vector<std::uint64_t>{key},"Metadata refresh retains user favorites");
    check(trainer.rows()[trainer.cursor()].id==id,"Metadata refresh preserves stable selected model identity");
    check(trainer.rows()[trainer.cursor()].label=="Corrected synthetic bird","Metadata refresh updates labels without recreating controllers");
    trainer.activate("settings.experimental");check(trainer.activate(id).ok&&applications==1,"Metadata refresh preserves original player transform callback");
    check(trainer.activate("world.spawn.ped.0x1111222233334444").ok&&spawns==1,"Metadata refresh preserves original spawn callback");
}

void startup_catalog_gate_tests(){
    using mandy::StartupCatalogGate;
    const std::string nonce(32,'a');
    const auto ack=[&](const char* state,int pid=123){return mandy::json::dump(mandy::json::Value::Object{{"schema","ProjectMandy.MetadataPreparation"},{"version",1},{"pid",pid},{"nonce",nonce},{"state",state}});};
    check(mandy::startup_catalog_gate("",123,nonce)==StartupCatalogGate::Pending,"Missing handoff keeps catalog display pending");
    check(mandy::startup_catalog_gate(ack("continue"),123,nonce)==StartupCatalogGate::Ready,"Only matching final continue enables catalog display");
    check(mandy::startup_catalog_gate(ack("exported"),123,nonce)==StartupCatalogGate::Failed,"Snapshot acknowledgement does not enable trainer before mapping");
    check(mandy::startup_catalog_gate(ack("failed"),123,nonce)==StartupCatalogGate::Failed,"Failed preparation does not authorize catalog display");
    check(mandy::startup_catalog_gate(ack("continue",124),123,nonce)==StartupCatalogGate::Failed,"Another process cannot enable trainer");
    check(mandy::startup_catalog_gate(ack("continue"),123,std::string(32,'b'))==StartupCatalogGate::Failed,"Another launch nonce cannot enable trainer");
    check(mandy::startup_catalog_gate("{}",123,nonce)==StartupCatalogGate::Failed,"Malformed handoff fails closed");
    check(mandy::startup_catalog_gate(std::string(4097,'x'),123,nonce)==StartupCatalogGate::Failed,"Startup handoff extent is bounded");
    check(mandy::startup_catalog_gate("",123,"invalid")==StartupCatalogGate::Failed,"Invalid local rendezvous configuration fails closed");
    check(mandy::startup_catalog_gate(ack("released"),123,nonce,"released")==StartupCatalogGate::Ready,"Only matching backend release permits gameplay input");
    check(mandy::startup_catalog_gate(ack("continue"),123,nonce,"released")==StartupCatalogGate::Failed,"Install authorization is not gameplay release");
    check(mandy::startup_catalog_gate(ack("installed"),123,nonce,"released")==StartupCatalogGate::Failed,"Native installation acknowledgement is not backend release");
    check(mandy::startup_catalog_gate(ack("released",124),123,nonce,"released")==StartupCatalogGate::Failed,"Another process cannot release queued input");
    mandy::StartupCatalogInputGate input;input.prepare(true);
    check(input.blocked()&&input.keyboard(0x73,true),"Pending catalogs consume and queue F4");
    check(input.keyboard(0x71,true)&&input.keyboard('O',true),"Power equip and gameplay shortcuts cannot queue mutations during loading");
    check(input.release()&&!input.blocked(),"One queued F4 is released after preparation");
    check(input.keyboard(0x73,true)&&input.keyboard(0x71,true)&&input.keyboard('O',true),"Held loading keys cannot replay after input release");
    check(input.keyboard(0x73,false)&&input.keyboard(0x71,false)&&input.keyboard('O',false),"Loading key releases drain without triggering actions");
    check(!input.keyboard(0x73,true)&&!input.keyboard(0x71,true),"Fresh presses work after their physical release");
    check(!input.release(),"Repeated release cannot reopen the trainer");
    input.prepare(true);std::array<std::uint32_t,4> held{{1,2,0,0}},neutral{};
    check(input.pads(held),"Preparation consumes held controller shortcuts");input.release();
    check(input.pads(held)&&input.pads(neutral)&&!input.pads(held),"Controller shortcuts require a neutral input boundary after loading");
}

void hairstyle_menu_tests(){
    Mock native;mandy::Trainer trainer(native);trainer.show(true);
    auto catalog=mandy::parse_hairstyles("ProjectMandy.Hair.2\nf 00000001 44e21c90 Sample Cut\nf 00000001 c9da2588 Sample Cut\nm 00000004 44e21c90 Example\n");
    check(catalog.size()==2&&catalog.at("hairstyle.1").name=="Sample Cut","one named row per hairstyle");
    check(mandy::hair_state_name(0xc9da2588)=="Tied Up"&&mandy::hair_state_name(0xafb120bb)=="Tied Low","variant labels");
    check(mandy::parse_hairstyles("ProjectMandy.Hair.2\nf 00000001 44e21c90 Test\nf 00000001 612d31ea Test\n").empty(),"hidden hair is not a style");
    check(mandy::parse_hairstyles("ProjectMandy.Hair.2\nf 00000001 44e21c90 Test\nm 00000001 c9da2588 Test\n").empty(),"reject contradictory body assignments");
    mandy::HairChoice kept{};
    trainer.configure_studio([](auto){return mandy::ActionResult{true,"ok"};});
    trainer.configure_hair(std::move(catalog),[&](auto hair){kept=hair;return mandy::ActionResult{true,"kept"};});
    trainer.set_wardrobe_binding_scope(true,mandy::WardrobeBodyTag::Female,1);
    if(!trainer.toggled("settings.experimental"))trainer.activate("settings.experimental");
    check(trainer.set_page("wardrobe")&&trainer.activate("wardrobe.hair").ok,"hairstyles page is reachable");
    check(trainer.select("hairstyle.1")&&!trainer.select("hairstyle.4"),"filter hair by active character");
    check(trainer.highlighted_hair()==mandy::HairChoice{1,0x44e21c90},"highlight previews first hair variant");
    check(trainer.hair_for({1,0x44e21c90},mandy::WardrobeBodyTag::Female)&&!trainer.hair_for({1,0x44e21c90},mandy::WardrobeBodyTag::Male)&&!trainer.hair_for({1,99},mandy::WardrobeBodyTag::Female),"reject stale hair selection");
    check(trainer.adjust(-1).ok&&trainer.highlighted_hair()==mandy::HairChoice{1,0xc9da2588},"left wraps through hair variants");
    check(trainer.activate("hairstyle.1").ok&&kept==mandy::HairChoice{1,0xc9da2588},"confirm exact highlighted hair");
    trainer.show(false);check(!trainer.highlighted_hair(),"close drops hair focus");
    trainer.show(true);trainer.set_wardrobe_binding_scope(true,mandy::WardrobeBodyTag::Male,2);
    check(trainer.set_page("wardrobe.hair")&&trainer.select("hairstyle.4")&&!trainer.select("hairstyle.1"),"actor change refreshes hair");
}
int main(int argc,char** argv){try{hairstyle_menu_tests();model_metadata_refresh_tests();startup_catalog_gate_tests();public_presentation_tests();whole_menu_presentation_tests();model_family_parser_tests();model_terminal_footer_tests();attack_loadout_menu_tests();powers_menu_integration_tests();model_tests();character_menu_contract_tests();original_clothes_keep_current_core_tests();runtime_control_tests();classic_cheat_tests();character_model_scope_tests();rejected_model_safety_tests();weapon_audit_model_tests();appearance_tests();model_rebuild_gate_tests();npc_wardrobe_gate_tests();skin_tests();jason_skin_tests();reference_tests();json_tests();script_task_tests();appearance_qualification_tests();outfit_descriptor_tests();replacement_profile_tests();outfit_preview_tests();unfreeze_menu_tests();casino_quarantine_tests();appearance_watch_tests();owned_release_menu_tests();telekinesis_menu_contract_tests();if(argc==3)review_private_model_catalogue(argv[1],argv[2]);std::cout<<checks<<" Project Mandy trainer checks passed\n";return 0;}catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<'\n';return 1;}}
