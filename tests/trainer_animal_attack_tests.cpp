#include "../src/trainer/animal_attack.hpp"
#include <iostream>
#include <stdexcept>
#include <vector>
#include <map>
using namespace mandy;
unsigned checks{};void check(bool ok,const char* why){++checks;if(!ok)throw std::runtime_error(why);}
struct Port:NativePort {
    Entity actor{1,2},victim{3,4};unsigned attacks{},clears{},fear_requests{},pulse_frames{};int task{7},clear_status{7};bool melee{},network{},target_player{},fault{},control_down{},allow_direct{};unsigned charges{},task_clears{};std::uint64_t hp{100};float distance{2.f};
    std::uint32_t expected_control{static_cast<std::uint32_t>(engine_hash("INPUT_ATTACK"))};
    unsigned native_calls{};std::vector<std::uint32_t> pulse_actions;
    bool available(std::string_view)const override{return true;}
    Slots call(std::string_view name,std::initializer_list<std::uint64_t> values)override{
        ++native_calls;Slots out{};std::vector<std::uint64_t>a(values);
        if(name=="PLAYER_PED_ID")std::memcpy(out.data(),&actor,sizeof(actor));
        else if(name=="DOES_ENTITY_EXIST"||name=="IS_ENTITY_A_PED")out[0]=1;
        else if(name=="GET_ENTITY_MODEL")out[0]=a[0]==1?9:10;
        else if(name=="GET_ENTITY_HEALTH")out[0]=a[0]==1?100:hp;
        else if(name=="IS_PED_A_PLAYER")out[0]=target_player;
        else if(name=="NETWORK_GET_ENTITY_IS_NETWORKED")out[0]=network;
        else if(name=="GET_ENTITY_COORDS"){Vec3 v{a[0]==1?0.f:distance,0,0};std::memcpy(out.data(),&v,sizeof(v));}
        else if(name=="GET_SCRIPT_TASK_STATUS"){check(a.size()==4&&a[2]==0x16&&a[3]==0,"query installed animal-charge task id, not GTA V task hash");out[0]=static_cast<std::uint64_t>(task);}
        else if(name=="TASK_COMBAT_ANIMAL_CHARGE_PED"){check(allow_direct,"ordinary input path cannot submit an AI charge");check(a==std::vector<std::uint64_t>{1,2,3,4,0,0},"direct charge uses exact actor/target GUIDs and zero tail");++charges;task=1;if(fault)throw std::runtime_error("unknown charge");}
        else if(name=="CLEAR_PED_TASKS"){check(allow_direct,"ordinary input path cannot clear gameplay tasks");check(a==std::vector<std::uint64_t>{1,2,0,0},"direct cancellation uses the captured actor");++task_clears;task=clear_status;}
        else if(name=="SET_CONTROL_VALUE_NEXT_FRAME"){check(a.size()==3&&a[0]==0&&a[1]==expected_control,"bounded original player attack action/group");pulse_actions.push_back(static_cast<std::uint32_t>(a[1]));const bool down=float_value(a[2])>0;if(down){++pulse_frames;if(!control_down)++attacks;control_down=true;if(fault)throw std::runtime_error("unknown");}else{control_down=false;++clears;}out[0]=1;}
        else if(name=="IS_PED_IN_MELEE_COMBAT")out[0]=melee;
        else if(name=="SET_ALL_NEUTRAL_RANDOM_PEDS_FLEE_THIS_FRAME"){check(a==std::vector<std::uint64_t>{1,2},"intimidation uses the current animal GUID");++fear_requests;}
        else if(name=="APPLY_DAMAGE_TO_PED")throw std::runtime_error("Animal attack must not fabricate damage");
        return out;
    }
};
struct CombatRayPort:Port {
    std::map<std::uint32_t,float> ray_z;std::uint32_t next_ray{41};bool center_scenery{},visible{true};
    Slots call(std::string_view name,std::initializer_list<std::uint64_t> values)override{
        std::vector<std::uint64_t>a(values);
        if(name=="START_SHAPE_TEST_LOS_PROBE"){Slots out{};ray_z[next_ray]=float_value(a[1]);out[0]=next_ray++;return out;}
        if(name=="GET_SHAPE_TEST_RESULT"){
            *reinterpret_cast<std::uint32_t*>(a[1])=1;
            const auto z=ray_z.at(static_cast<std::uint32_t>(a[0]));const float point[4]{2,0,z,0},normal[4]{0,0,1,0};
            std::memcpy(reinterpret_cast<void*>(a[2]),point,sizeof(point));
            std::memcpy(reinterpret_cast<void*>(a[3]),normal,sizeof(normal));
            const auto hit=center_scenery&&z==0.f?Entity{99,100}:victim;std::memcpy(reinterpret_cast<void*>(a[4]),&hit,sizeof(hit));
            Slots out{};out[0]=2;return out;
        }
        if(name=="_IS_ENTITY_FROZEN"||name=="GET_ENTITY_COLLISION_DISABLED"||name=="IS_ENTITY_STATIC")throw std::runtime_error("combat must not require telekinesis physics eligibility");
        if(name=="IS_ENTITY_A_PED"&&a[0]==99)return {};
        if(name=="IS_PED_FLEEING"||name=="IS_PED_RESPONDING_TO_THREAT"){Slots out{};out[0]=1;return out;}
        if(name=="HAS_ENTITY_CLEAR_LOS_TO_ENTITY"){check(a==std::vector<std::uint64_t>{1,2,3,4,0,0},"entity LOS uses two GUIDs and two false flags");Slots out{};out[0]=visible;return out;}
        return Port::call(name,values);
    }
};
int main(){try{
    CombatRayPort ray;AnimalAttackTarget target(ray);CameraProbeFrame frame{{1,2},9,77,{0,0,0},{1,0,0}};
    check(!target.select(frame,0),"combat camera ray starts asynchronously");target.service();
    const auto hit=target.select(frame,50);check(hit&&hit->entity.lo==3&&hit->model==10&&hit->process==77,"combat acquires NPC without any manipulation/freeze checks");target.cancel();
    CombatRayPort cone;cone.center_scenery=true;unsigned samples{};
    AnimalAttackTarget assisted(cone,[&](){++samples;return AnimalWorldSample{true,false,{{1,2},{3,4}}};});
    const auto nearby=assisted.select(frame,0);check(nearby&&nearby->entity.lo==3&&samples==1&&assisted.visibility_checks()==1,"nearby assist uses entity visibility without a guessed body-height ray");
    check(assisted.reactions().complete&&assisted.reactions().nearby==1&&assisted.reactions().fleeing==1&&assisted.reactions().responding==1,"reaction counters use actual predicates and exclude the active animal");
    assisted.cancel();check(assisted.reactions().nearby==1,"cleanup preserves the last read-only evidence snapshot");
    CombatRayPort blocked;blocked.center_scenery=true;blocked.visible=false;AnimalAttackTarget occluded(blocked,[]{return AnimalWorldSample{true,false,{{3,4}}};});check(!occluded.select(frame,0)&&occluded.visibility_checks()==1,"blocked entity LOS cannot become an assisted attack target");
    CombatRayPort close;CameraProbeFrame away=frame;away.direction={-1,0,0};AnimalAttackTarget beside(close,[]{return AnimalWorldSample{true,false,{{3,4}}};});check(beside.select(away,0).has_value(),"visible NPC within six metres remains reachable beside the camera");
    CombatRayPort passive;AnimalAttackTarget observer(passive,[]{return AnimalWorldSample{true,false,{{3,4}}};});check(observer.observe(frame)&&passive.ray_z.empty()&&passive.attacks==0,"passive reactions never submit rays or combat tasks");
    AnimalAttackInput input;check(!input.edge(true,false)&&!input.edge(true,true),"held key through menu drains until release");input.edge(false,true);check(input.edge(true,true)&&!input.edge(true,true),"one intent per physical press");
    AnimalAttackChord chord;const auto rb=SandboxHotkeys::PadRB,b=SandboxHotkeys::PadB;
    auto c=chord.update(1u<<17,true);check(!c.pressed&&!c.mask,"ordinary RT is never watched or consumed by the alternate binding");
    c=chord.update(rb,true);check(!c.pressed&&!c.mask,"RB alone remains a game input");
    c=chord.update(rb|b,true);check(c.pressed&&c.mask==(rb|b),"RB+B submits one dedicated attack and owns only the chord");
    c=chord.update(rb|b,true);check(!c.pressed&&c.mask==(rb|b),"held chord cannot repeat attacks");
    c=chord.update(rb,true);check(!c.pressed&&c.mask==rb,"partially released chord drains the remaining shoulder");
    c=chord.update(rb|b,true);check(!c.pressed,"both buttons must release before another attack");
    chord.update(0,true);c=chord.update(rb|b,false);check(!c.pressed&&!c.mask,"menu press does not start an animal action");
    c=chord.update(rb|b,true);check(!c.pressed,"held chord through menu cannot replay on close");
    chord.update(0,true);c=chord.update(rb|b,true);check(c.pressed,"fresh chord press is repeatable");
    c=chord.update(b,false);check(!c.pressed&&c.mask==b,"owned chord drains through menu/focus changes");chord.update(0,false);
    AnimalAttackProfile q{77,true,[](auto model){return model==9;}};
    Port fear;AnimalIntimidation intimidation(fear,[&]{return q;});intimidation.advance(1,true);check(fear.fear_requests==0,"intimidation defaults off");check(intimidation.enable(true),"qualified intimidation can be enabled");intimidation.advance(2,true);intimidation.advance(2,true);check(fear.fear_requests==1,"one transient fear request per owner callback time");intimidation.advance(3,false);check(fear.fear_requests==1&&!intimidation.requested(),"menu or focus suppression prevents fear writes");q.model_supported=[](auto){return false;};intimidation.advance(4,true);check(fear.fear_requests==1,"human or unmapped model cannot emit animal intimidation");q.model_supported=[](auto model){return model==9;};intimidation.enable(false);intimidation.advance(5,true);check(fear.fear_requests==1,"disable stops new fear requests");q.verified=false;check(!intimidation.enable(true),"unqualified intimidation refuses enable");q.verified=true;
    Port p;AnimalAttack a(p,[&]{return q;},[&]()->std::optional<SandboxSubject>{return SandboxSubject{p.victim,10,77,{2,0,0}};});
    const auto attack_key=static_cast<std::uint32_t>(engine_hash("INPUT_ATTACK"));
    const auto melee_key=static_cast<std::uint32_t>(engine_hash("INPUT_MELEE_ATTACK"));
    Port bad_control;AnimalAttack rejected_control(bad_control,[&]{return q;},[](){return std::optional<SandboxSubject>{};});
    for(const auto invalid:{0u,1u,static_cast<std::uint32_t>(engine_hash("INPUT_JUMP"))}){
        check(!rejected_control.begin(0,false,false,invalid)&&bad_control.native_calls==0&&!rejected_control.active(),"unknown control refuses before native reads or mutation");
    }
    check(static_cast<std::uint32_t>(engine_hash("INPUT_MELEE_FIRE"))==0x80c76958u&&static_cast<std::uint32_t>(engine_hash("INPUT_MELEE_ATTACK_HOLD_ON"))==0xc70bfbb8u,"Existing source names exactly match the two captured task137 references");
    for(const auto control:{0x80c76958u,0xc70bfbb8u}){
        Port exact;exact.expected_control=control;AnimalAttack probe(exact,[&]{return q;},[](){return std::optional<SandboxSubject>{};});
        check(probe.begin(0,false,false,control),"Exact registered private probe accepted without an AI task or guessed action definition");probe.advance(0,true);
        check(exact.attacks==1&&exact.pulse_frames>=1&&exact.charges==0&&!probe.status().damage_observed,"One normal control pulse is not a physical attack claim");
        probe.advance(200,false);check(!exact.control_down&&exact.clears==1,"Private probe releases its owned input on cancellation");
    }
    Port melee_input;melee_input.expected_control=melee_key;
    AnimalAttack diagnostic_melee(melee_input,[&]{return q;},[](){return std::optional<SandboxSubject>{};});
    check(diagnostic_melee.begin(0,false,false,melee_key)&&diagnostic_melee.status().input_action==melee_key,"melee diagnostic captures its exact native input action");
    check(!diagnostic_melee.begin(1,false,false,attack_key)&&diagnostic_melee.status().input_action==melee_key,"active operation cannot replace its captured release action");
    diagnostic_melee.advance(219,true);check(melee_input.attacks==1&&melee_input.clears==0,"native melee pulse remains bounded through219ms without duplicate press");
    diagnostic_melee.advance(220,true);check(melee_input.attacks==1&&melee_input.clears==1&&!melee_input.control_down,"native melee pulse releases at220ms");
    diagnostic_melee.advance(221,true);diagnostic_melee.cancel("fixture cleanup");
    check(melee_input.clears==1&&std::all_of(melee_input.pulse_actions.begin(),melee_input.pulse_actions.end(),[&](auto key){return key==melee_key;}),"every held frame and sole release use the same melee action");
    melee_input.expected_control=attack_key;check(diagnostic_melee.begin(500),"legacy default attack remains repeatable after melee cleanup");
    check(diagnostic_melee.status().input_action==attack_key,"new operation captures default attack independently");diagnostic_melee.cancel("fixture cleanup");
    Port melee_handoff;melee_handoff.expected_control=melee_key;
    AnimalAttack diagnostic_handoff(melee_handoff,[&]{return q;},[](){return std::optional<SandboxSubject>{};});
    check(diagnostic_handoff.begin(0,false,false,melee_key),"melee pulse begins on captured actor");
    melee_handoff.actor={5,6};diagnostic_handoff.advance(50,true);
    check(!diagnostic_handoff.active()&&melee_handoff.clears==0&&melee_handoff.attacks==1,"actor handoff stops overrides without releasing into replacement actor");
    check(a.begin(0),"qualified animal begins target acquisition");a.advance(0,true);check(p.attacks==1&&a.active()&&!a.status().damage_observed,"one attack dispatch is not physical hit evidence");
    a.advance(50,true);check(p.attacks==1&&a.active(),"observation cannot resubmit charge");p.hp=85;p.melee=true;a.advance(100,true);
    check(a.status().damage_observed&&a.status().melee_observed&&!a.active()&&p.clears==1&&p.task==7,"real observed target health and melee precede bounded control cleanup");
    Port natural;AnimalAttack watched(natural,[&]{return q;},[&]()->std::optional<SandboxSubject>{return SandboxSubject{natural.victim,10,77,{2,0,0}};});check(watched.begin(0,true),"physical attack starts read-only observation");watched.advance(0,true);natural.hp=80;watched.advance(50,true);check(watched.status().damage_observed&&natural.pulse_frames==0&&natural.clears==0,"physical attack is passed through without a second input or AI task");
    Port transition;AnimalAttack full_window(transition,[&]{return q;},[&]()->std::optional<SandboxSubject>{return SandboxSubject{transition.victim,10,77,{2,0,0}};});full_window.begin(0);full_window.advance(0,true);full_window.advance(300,true);check(full_window.active()&&transition.clears==1,"AI script task absence cannot truncate player attack observation; pulse is already released");transition.hp=70;full_window.advance(1000,true);check(full_window.status().damage_observed&&transition.clears==1,"late native melee damage is observed without another release");
    check(a.begin(500),"attack is repeatable after completion/cooldown");a.advance(500,true);a.advance(550,false);check(p.attacks==2&&p.clears==2,"menu/focus cancellation stops matching attack only");
    for(int mode=0;mode<3;++mode){Port invalid;invalid.network=mode==0;invalid.target_player=mode==1;invalid.distance=mode==2?30.f:2.f;AnimalAttack denied(invalid,[&]{return q;},[&]()->std::optional<SandboxSubject>{return SandboxSubject{invalid.victim,10,77,{2,0,0}};});denied.begin(0);denied.advance(0,true);check(invalid.attacks==1&&denied.active()&&!denied.status().target,"unusable NPC evidence does not block normal player input or bind an invalid target");denied.cancel("test cleanup");}
    Port ten;ten.distance=10.f;AnimalAttack ranged(ten,[&]{return q;},[&]()->std::optional<SandboxSubject>{return SandboxSubject{ten.victim,10,77,{10,0,0}};});check(ranged.begin(0),"10-metre attack starts");ranged.advance(0,true);check(ten.attacks==1,"12 metres is compared with squared distance as144, not12");ranged.cancel("test cleanup");
    Port timeout;AnimalAttack bounded(timeout,[&]{return q;},[&]()->std::optional<SandboxSubject>{return SandboxSubject{timeout.victim,10,77,{2,0,0}};});bounded.begin(0);bounded.advance(0,true);bounded.advance(4100,true);check(!bounded.active()&&timeout.attacks==1&&timeout.clears==1&&!bounded.status().damage_observed,"no-hit attack expires without fabricated damage or retry");
    Port changed;AnimalAttack handoff(changed,[&]{return q;},[&]()->std::optional<SandboxSubject>{return SandboxSubject{changed.victim,10,77,{2,0,0}};});handoff.begin(0);handoff.advance(0,true);changed.actor={5,6};handoff.advance(50,true);check(changed.clears==0&&!handoff.active(),"actor handoff cannot clear replacement player tasks");
    Port miss;AnimalAttack none(miss,[&]{return q;},[]{return std::optional<SandboxSubject>{};});none.begin(0);none.advance(2050,true);check(miss.attacks==1&&none.active()&&miss.clears==1,"missing NPC cannot block native attack; bounded pulse releases while observation continues");none.advance(4100,true);check(!none.active()&&!none.status().damage_observed,"missing target produces no invented damage evidence");
    Port uncertain;uncertain.fault=true;AnimalAttack unknown(uncertain,[&]{return q;},[&]()->std::optional<SandboxSubject>{return SandboxSubject{uncertain.victim,10,77,{2,0,0}};});unknown.begin(0);unknown.advance(0,true);unknown.advance(500,true);check(uncertain.attacks==1&&!unknown.active(),"uncertain invocation is never automatically repeated");
    Port direct;direct.allow_direct=true;AnimalAttack native_attack(direct,[&]{return q;},[&]()->std::optional<SandboxSubject>{return SandboxSubject{direct.victim,10,77,{2,0,0}};});
    check(native_attack.begin(0,false,true),"alternate binding starts a qualified direct animal task");check(direct.charges==1&&direct.pulse_frames==0,"direct binding never simulates primary attack input");native_attack.advance(0,true);check(native_attack.status().task_observed&&!native_attack.status().unknown,"task registration is observed independently from damage");
    direct.task=7;native_attack.advance(100,true);check(native_attack.active(),"task transition does not truncate the damage observation window");direct.hp=60;native_attack.advance(200,true);check(native_attack.status().damage_observed&&!native_attack.active()&&direct.charges==1&&direct.task_clears==0,"late damage is observed without resubmission or clearing an already-ended task");
    check(native_attack.begin(500,false,true),"direct request is repeatable after completion");native_attack.advance(500,false);check(direct.task_clears==1&&direct.task==7,"focus/menu cancellation releases a matching trainer charge");
    for(int terminal:{8,10}){
        Port ended;ended.allow_direct=true;ended.task=terminal;
        AnimalAttack repeat(ended,[&]{return q;},[&]()->std::optional<SandboxSubject>{return SandboxSubject{ended.victim,10,77,{2,0,0}};});
        check(repeat.begin(0,false,true)&&ended.charges==1,"terminal8/10 permits a new direct charge");repeat.advance(0,true);
        ended.task=terminal;repeat.cancel("natural terminal fixture");
        check(!repeat.active()&&!repeat.status().unknown&&ended.task_clears==0&&!repeat.status().damage_observed,"terminal8/10 reconciles natural completion without clear or invented damage");
        check(repeat.begin(500,false,true)&&ended.charges==2,"natural terminal8/10 permits repeated charge");
        ended.clear_status=terminal;repeat.advance(500,false);
        check(!repeat.active()&&!repeat.status().unknown&&ended.task_clears==1&&ended.task==terminal,"cancellation terminal8/10 cannot remain unknown");
        check(repeat.begin(1000,false,true)&&ended.charges==3,"cancellation terminal8/10 permits repeated charge");
        repeat.cancel("fixture cleanup");
    }
    Port no_target;no_target.allow_direct=true;AnimalAttack no_charge(no_target,[&]{return q;},[]{return std::optional<SandboxSubject>{};});no_charge.begin(0,false,true);no_charge.advance(2100,true);check(!no_charge.active()&&!no_target.charges&&!no_target.pulse_frames,"missing direct target causes no task or synthetic input");
    Port uncertain_task;uncertain_task.allow_direct=true;uncertain_task.fault=true;AnimalAttack once(uncertain_task,[&]{return q;},[&]()->std::optional<SandboxSubject>{return SandboxSubject{uncertain_task.victim,10,77,{2,0,0}};});once.begin(0,false,true);once.advance(100,true);check(uncertain_task.charges==1&&!once.active(),"unknown direct dispatch cannot automatically repeat");
    q.verified=false;check(!a.begin(2000),"missing process qualification refuses attack");
    std::cout<<checks<<" animal attack checks passed\n";return 0;
}catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}}
