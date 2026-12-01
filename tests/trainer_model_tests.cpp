#include "../src/trainer/trainer_model.hpp"
#include "../src/trainer/json.hpp"
#include "../src/trainer/script_task.hpp"
#include "../src/trainer/appearance_qualification.hpp"
#include "../src/trainer/outfit_descriptor.hpp"
#include "../src/trainer/outfit_preview.hpp"
#include "../src/trainer/appearance_watch.hpp"
#include <iostream>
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
    bool preexisting_reference{true},persistent_valid{true},frozen{};
    bool available(std::string_view name)const override{return !missing.contains(std::string(name));}
    mandy::Slots call(std::string_view name,std::initializer_list<std::uint64_t> args)override{
        calls.push_back({std::string(name),args});auto& a=calls.back().args;mandy::Slots s{};
        if(name=="PLAYER_PED_ID")std::memcpy(s.data(),&ped,sizeof(ped));
        if(name=="GET_ENTITY_HEALTH")s[0]=static_cast<std::uint64_t>(health);
        if(name=="GET_ENTITY_MAX_HEALTH")s[0]=250;
        if(name=="SET_ENTITY_HEALTH")health=static_cast<int>(a.at(2));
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
        if(name=="_IS_ENTITY_FROZEN")s[0]=frozen;
        if(name=="FREEZE_ENTITY_POSITION")frozen=a.at(2)!=0;
        if(name=="HAS_COLLISION_LOADED_AROUND_ENTITY")s[0]=1;
        if(name=="GET_PLAYER_INDEX")s[0]=0;
        if(name=="VI_GET_PLAYER_CHARACTER_HASH")s[0]=static_cast<std::uint64_t>(static_cast<std::int64_t>(static_cast<std::int32_t>(character)));
        if(name=="_GET_PERSCHAR_OUTFIT")s[0]=static_cast<std::uint64_t>(static_cast<std::int64_t>(static_cast<std::int32_t>(outfit)));
        if(name=="_SET_PERSCHAR_OUTFIT"&&accept_outfit){if((a.at(1)==0xefe7506bu&&alias_mode==2)||(a.at(1)!=0xefe7506bu&&alias_mode==0))outfit=static_cast<std::uint32_t>(a.at(1));}
        return s;
    }
    int count(std::string_view name) const {return static_cast<int>(std::count_if(calls.begin(),calls.end(),[&](const Call& c){return c.name==name;}));}
};
void model_tests(){
    Mock m;std::string request;int value{};mandy::Trainer t(m,[&](const std::string& op,int v){request=op;value=v;return mandy::ActionResult{true,"queued"};});
    check(!t.open(),"default closed");check(t.page()=="root","root page");check(t.rows().size()==8,"eight focused primary categories");
    check(t.rows()[0].id=="character"&&t.rows()[1].id=="wardrobe"&&t.rows()[7].id=="tools","stable focused primary routes");
    check(t.activate("tools").ok&&t.activate("diagnostics").ok,"settings under Tools");t.back();check(t.page()=="tools","settings returns to Tools");t.set_page("root");
    t.move(-1);check(t.cursor()==7,"wrap backwards");t.move(1);check(t.cursor()==0,"wrap forwards");
    check(!t.set_page("unknown"),"unknown page refused");check(t.activate("player").ok&&t.page()=="player","page activation");
    check(t.select("player.health"),"select number");t.adjust(1);check(t.number("player.health")==210,"adjust numeric");
    check(!t.set_number("player.health",-5),"negative health refused");check(!t.set_number("player.health",std::nan("")),"nan refused");
    check(!t.set_number("player.health",251),"high health refused");check(!t.set_number("player.god",1),"toggle not numeric");
    check(!t.set_number("wanted.cap",3.5),"fractional integer selection refused");
    check(t.set_number("teleport.z",26.32)&&t.number("teleport.z")==26.32,"coordinates accept fractional position without relaxing integer controls");
    check(t.activate("player.heal").ok&&m.health==250,"health read/write");
    const auto& call=*std::find_if(m.calls.begin(),m.calls.end(),[](const Call& c){return c.name=="SET_ENTITY_HEALTH";});
    check(call.args.size()==7,"health argument width");check(call.args[0]==m.ped.lo&&call.args[1]==m.ped.hi,"full entity preserved");
    auto before=m.calls.size();m.missing.insert("SET_ENTITY_HEALTH");check(!t.activate("player.heal").ok,"missing gate");check(m.calls.size()==before,"missing gate invokes nothing");m.missing.clear();
    m.ped={};check(!t.activate("player.heal").ok,"no player refused");m.ped={0x1122334455667788ull,0xfedcba9876543210ull};
    check(t.activate("player.god").ok&&t.toggled("player.god"),"god enabled");t.activate("player.god");check(!t.toggled("player.god"),"god disabled");
    before=m.calls.size();t.held_tick();check(m.calls.size()==before,"inactive hold calls nothing");
    check(t.set_number("wanted.cap",3),"wanted setting");check(t.activate("wanted.apply").ok&&m.cap==3,"wanted cap readback");
    t.activate("wanted.never");check(m.cap==0&&m.wanted==0,"never wanted applies");t.activate("wanted.never");check(m.cap==3,"previous cap restored exactly");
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
    check(t.activate("weapons.setammo").ok&&m.ammo==100,"ammo uses current type");
    check(!t.activate("weapons.give").ok,"unqualified weapon grant refused");check(!t.activate("vehicle.spawn").ok,"unqualified spawn refused");
    check(t.activate("save.snapshot").ok&&request=="snapshot","snapshot transport");t.set_number("save.health",170);t.activate("save.edithealth");check(request=="edit_health"&&value==170,"save health transport");
    t.set_number("save.money",12345);t.activate("save.editmoney");check(request=="edit_money"&&value==12345,"save money transport");
    t.activate("save.editammo");check(request=="edit_ammo"&&value==100,"save ammo transport");t.activate("save.apply");check(request=="apply_on_reload","reload is distinct explicit operation");
    check(!t.activate("mandy.apply").ok,"missing appearance adapter refused");check(!t.activate("not.a.feature").ok,"unknown feature refused");
    t.set_summary({"Lucia cash: 19667","Checking: 999885769","Family Savings: 1000000"});
    check(t.activate("save.review").ok&&t.page()=="inspection","inspection submenu opens");
    check(t.rows().size()==3&&t.rows()[1].label=="Checking: 999885769","all inspection lines retained");
    t.move(2);check(t.rows()[t.cursor()].label=="Family Savings: 1000000","summary lines scroll");
    t.show(true);t.back();check(t.page()=="root"&&t.open(),"back leaves page");t.back();check(!t.open(),"back closes root");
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
int main(){try{model_tests();weapon_audit_model_tests();appearance_tests();model_rebuild_gate_tests();npc_wardrobe_gate_tests();skin_tests();jason_skin_tests();reference_tests();json_tests();script_task_tests();appearance_qualification_tests();outfit_descriptor_tests();outfit_preview_tests();unfreeze_menu_tests();appearance_watch_tests();std::cout<<checks<<" Project Mandy trainer checks passed\n";return 0;}catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<'\n';return 1;}}
