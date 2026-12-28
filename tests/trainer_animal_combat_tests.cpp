// SPDX-License-Identifier: GPL-3.0-or-later
#include "../src/trainer/animal_combat.hpp"
#include <iostream>
#include <stdexcept>
#include <vector>
using namespace mandy;
unsigned checks{};void check(bool okay,const char* message){++checks;if(!okay)throw std::runtime_error(message);}
struct Port:NativePort {
    Entity actor{1,2},target{3,4};std::uint64_t actor_model{9},target_model{10},hp{100};
    unsigned submits{},task_reads{},input_reads{},writes{},action_reads{};int task_status{7};
    bool action_task{},action_unavailable{},action_handoff{},refuse_melee_read{},corrupt_packet{},refuse_submit{},melee{},network{},target_player{},throw_submit{},throw_task{},throw_health{},press{},melee_press{};float distance{2};
    bool available(std::string_view)const override{return true;}
    Slots call(std::string_view name,std::initializer_list<std::uint64_t> args)override{
        std::vector<std::uint64_t>a(args);Slots out{};
        if(name=="PLAYER_PED_ID")std::memcpy(out.data(),&actor,sizeof(actor));
        else if(name=="DOES_ENTITY_EXIST"||name=="IS_ENTITY_A_PED")out[0]=1;
        else if(name=="GET_ENTITY_MODEL")out[0]=a[0]==target.lo?target_model:actor_model;
        else if(name=="GET_ENTITY_HEALTH"){if(throw_health&&a[0]==target.lo)throw std::runtime_error("health unavailable");out[0]=a[0]==target.lo?hp:100;}
        else if(name=="GET_IS_TASK_ACTIVE"){
            check(a==std::vector<std::uint64_t>{1,2,139},"Read-only task139 query uses captured fullGUID and actual task id");++action_reads;
            if(action_handoff)actor={90,91};out[0]=action_task;
        }
        else if(name=="GET_ENTITY_COORDS"){Vec3 p{a[0]==target.lo?distance:0.f,0,0};std::memcpy(out.data(),&p,sizeof(p));}
        else if(name=="IS_PED_A_PLAYER")out[0]=target_player;
        else if(name=="NETWORK_GET_ENTITY_IS_NETWORKED")out[0]=network;
        else if(name=="TASK_MELEE"){
            check(a.size()==1&&a[0]%16==0,"Native player melee takes one aligned synchronous request pointer");
            const auto* request=reinterpret_cast<const AnimalMeleeRequest*>(a[0]);
            check(request->actor.lo==1&&request->actor.hi==2&&request->target.lo==3&&request->target.hi==4,"Native request preserves both full GUIDs");
            check(std::all_of(request->options.begin(),request->options.end(),[](auto byte){return byte==0;}),"Optional action/options remain explicit engine defaults, no invented flags");
            ++submits;++writes;if(corrupt_packet)reinterpret_cast<unsigned char*>(a[0])[sizeof(AnimalMeleeRequest)]^=1;
            if(throw_submit)throw std::runtime_error("void submission uncertain");out[0]=1;
        }else if(name=="GET_SCRIPT_TASK_STATUS"){
            check(a==std::vector<std::uint64_t>{1,2,0x7a,0},"Only captured actor and original direct melee dispatch0x7A queried");
            ++task_reads;if(throw_task)throw std::runtime_error("status unavailable");out[0]=static_cast<std::uint64_t>(task_status);
        }else if(name=="IS_PED_IN_MELEE_COMBAT")out[0]=melee;
        else if(name=="GET_MELEE_TARGET_FOR_PED"&&melee)std::memcpy(out.data(),&target,sizeof(target));
        else if(name=="GET_MELEE_TARGET_FOR_PED"){}
        else if(name=="IS_CONTROL_JUST_PRESSED"){
            check(a.size()==2&&a[0]==0&&(a[1]==AnimalCombat::attack_action||a[1]==AnimalCombat::melee_action),"Only exact registered Attack or Melee action can be observed");++input_reads;out[0]=a[1]==AnimalCombat::attack_action?press:melee_press;
        }else throw std::runtime_error("Unexpected native; no clear/input synthesis/damage allowed");
        return out;
    }
    NativeCallResult checked_call(std::string_view name,std::initializer_list<std::uint64_t> args)override{
        if(name=="GET_IS_TASK_ACTIVE"&&action_unavailable)return {{},NativeCallState::Unavailable};
        if((name=="TASK_MELEE"&&refuse_submit)||(name=="GET_MELEE_TARGET_FOR_PED"&&refuse_melee_read))return {{},NativeCallState::NotSubmitted};
        return NativePort::checked_call(name,args);
    }
    SandboxSubject subject()const{return {target,target_model,77,{distance,0,0}};}
};
AnimalCombatProfile profile(){return {77,true,true,[](auto key){return key==9;},[](auto key){return key==9;}};}
int main(){try{
    check(direct_animal_melee_candidate(0xe7f7f58dc54686d9ULL)&&!direct_animal_melee_candidate(9),"Only explicit Bengal Tiger candidate is proposed; animal loadouts do not imply universal melee");
    Port p;auto q=profile();AnimalCombat combat(p,[&]{return q;});
    check(!combat.active()&&!combat.status().submitted,"Construction is off and has no side effects");
    q.verified=false;check(!combat.begin(p.subject(),0)&&p.submits==0,"Unqualified profile cannot submit");q=profile();
    q.direct_melee_supported={};check(!combat.begin(p.subject(),0)&&p.submits==0,"Unqualified body cannot inherit direct melee from general animal status");q=profile();
    p.network=true;check(!combat.begin(p.subject(),0)&&p.submits==0,"Network entity cannot submit");p.network=false;
    p.target_player=true;check(!combat.begin(p.subject(),0)&&p.submits==0,"Other player target cannot submit");p.target_player=false;
    p.distance=13;check(!combat.begin(p.subject(),0)&&p.submits==0,"Far target is rejected using squared distance");p.distance=2;
    p.task_status=1;check(!combat.begin(p.subject(),0)&&p.submits==0,"Pre-existing generic combat is never adopted");p.task_status=7;
    check(combat.begin(p.subject(),10)&&p.submits==1,"One qualified combat is submitted");
    check(combat.status().phase==AnimalCombatPhase::Submitted&&combat.status().pending,"Void submission remains pending");
    check(!combat.begin(p.subject(),11)&&p.submits==1,"Repeated request cannot duplicate pending task");
    p.task_status=1;combat.advance(20);check(combat.status().task_observed&&!combat.status().damage_observed,"Task acceptance is not a hit");
    p.hp=80;p.melee=true;combat.advance(80);check(combat.status().damage_observed&&combat.status().melee_observed&&p.writes==1,"Health and melee are separate read-only evidence");
    combat.advance(100000);check(combat.active()&&!combat.status().terminal_confirmed,"Host wall time alone cannot declare cleanup");
    combat.cancel("User cancelled");check(combat.status().cancel_requested&&combat.status().phase==AnimalCombatPhase::CancelRequested&&p.writes==1,"Cancellation sends no clear or other write");
    p.task_status=7;p.melee=false;combat.advance(100100);check(combat.active(),"Single terminal read is not completion");combat.advance(100160);
    check(!combat.active()&&combat.status().terminal_confirmed&&combat.status().phase==AnimalCombatPhase::Finished,"Two terminal readbacks after active task verify absence");
    check(combat.begin(p.subject(),100200)&&p.submits==2,"Verified terminal state permits a new operation");

    Port direct;AnimalCombat player_route(direct,[]{return profile();});
    check(player_route.begin(direct.subject(),0),"Direct player-route request begins");direct.melee=true;player_route.advance(1);
    check(player_route.status().player_route_observed&&player_route.status().task_observed&&!player_route.status().registered_observed,"Actual matching melee137 proves player route without inventing script122 registration");
    direct.hp=70;player_route.advance(60);check(player_route.status().damage_observed,"Player-route damage is actual health observation");direct.melee=false;player_route.advance(120);check(player_route.active(),"One absent player-melee sample cannot finish");player_route.advance(180);
    check(!player_route.active()&&player_route.status().terminal_confirmed&&direct.submits==1,"Two native melee absence samples end the owned observation without task clearing");
    check(player_route.begin(direct.subject(),200)&&direct.submits==2,"A completed player melee permits another explicit attack");
    Port missing_read;AnimalCombat read_lifecycle(missing_read,[]{return profile();});check(read_lifecycle.begin(missing_read.subject(),0),"Readback lifecycle begins");missing_read.melee=true;read_lifecycle.advance(1);missing_read.melee=false;missing_read.refuse_melee_read=true;read_lifecycle.advance(60);read_lifecycle.advance(120);
    check(read_lifecycle.active()&&!read_lifecycle.status().terminal_confirmed,"Refused target reads cannot masquerade as two native melee absence samples");missing_read.refuse_melee_read=false;read_lifecycle.advance(180);read_lifecycle.advance(240);check(!read_lifecycle.active(),"Real recovered absence observations reconcile without another melee request");
    Port corrupted;corrupted.corrupt_packet=true;AnimalCombat canary(corrupted,[]{return profile();});
    check(canary.begin(corrupted.subject(),0)&&canary.status().phase==AnimalCombatPhase::ReadbackUnknown,"Corrupt native request canary retains uncertainty without another call");
    check(!canary.begin(corrupted.subject(),1)&&corrupted.submits==1,"Canary failure never retries");
    Port refused;refused.refuse_submit=true;AnimalCombat rejected(refused,[]{return profile();});
    check(!rejected.begin(refused.subject(),0)&&!rejected.active()&&refused.submits==0,"Confirmed not-submitted native has no retained task ownership");
    Port unknown;auto u=profile();AnimalCombat uncertain(unknown,[&]{return u;});unknown.throw_submit=true;
    check(uncertain.begin(unknown.subject(),0)&&uncertain.status().phase==AnimalCombatPhase::ReadbackUnknown,"Exception after submission retains uncertainty");
    check(!uncertain.begin(unknown.subject(),1)&&unknown.submits==1,"Unknown submission cannot be retried");
    uncertain.advance(10000);check(uncertain.active()&&!uncertain.status().terminal_confirmed,"Never-observed task absence cannot manufacture cleanup");
    unknown.task_status=1;uncertain.advance(10100);unknown.task_status=7;uncertain.advance(10200);uncertain.advance(10300);
    check(!uncertain.active()&&unknown.submits==1,"Uncertain operation can reconcile without resubmission");

    for(int kind=0;kind<3;++kind){
        Port changed;auto c=profile();AnimalCombat handoff(changed,[&]{return c;});check(handoff.begin(changed.subject(),0),"Handoff fixture begins");
        const auto before=changed.task_reads;
        if(kind==0)changed.actor={5,6};else if(kind==1)changed.actor_model=11;else c.process=99;
        handoff.advance(100);check(changed.task_reads==before&&changed.writes==1,"Actor/model/process handoff cannot query or mutate replacement task");
        check(handoff.status().scope_lost&&handoff.status().pending&&handoff.status().phase==AnimalCombatPhase::ReadbackUnknown,"Lost scope is explicit pending uncertainty");
    }
    Port read;auto r=profile();AnimalCombat failure(read,[&]{return r;});failure.begin(read.subject(),0);read.task_status=1;failure.advance(1);
    read.throw_task=true;failure.advance(60);check(failure.status().phase==AnimalCombatPhase::ReadbackUnknown&&read.submits==1,"Read failure never repeats task");
    read.throw_task=false;read.throw_health=true;read.task_status=7;failure.advance(120);failure.advance(180);
    check(!failure.active()&&!failure.status().health_readback_available,"Health observation failure does not fabricate damage or block verified task absence");

    for(int terminal:{8,10}){
        Port ended;AnimalCombat repeat(ended,[]{return profile();});
        ended.task_status=terminal;check(repeat.begin(ended.subject(),0),"Terminal record permits preflight");
        repeat.advance(1);check(repeat.active(),"First terminal record read cannot release pending");
        ended.task_status=7;repeat.advance(60);check(!repeat.active()&&repeat.status().terminal_confirmed&&!repeat.status().damage_observed,"Finished record then absence reconciles without inventing a hit");
    }
    for(int registration:{0,1,2,6}){
        Port registered;AnimalCombat lifecycle(registered,[]{return profile();});
        check(lifecycle.begin(registered.subject(),0),"Lifecycle begins once");registered.task_status=registration;lifecycle.advance(1);
        check(lifecycle.status().registered_observed&&lifecycle.status().task_observed==(registration!=0),"Queued registration is separate from executing/scheduled task evidence");
        registered.task_status=9;lifecycle.advance(60);check(lifecycle.active()&&!lifecycle.status().terminal_confirmed,"Stop requested does not prove completion");
        registered.task_status=8;lifecycle.advance(120);lifecycle.advance(180);check(!lifecycle.active(),"Stopped task reconciles only after terminal reads");
    }
    Port action;AnimalCombat action_view(action,[]{return profile();});
    action_view.advance(0);check(action.action_reads==0,"Idle controller never polls action task139");
    check(action_view.begin(action.subject(),0),"Action executor observation starts only with one submitted combat");action.melee=true;action_view.advance(1);
    check(action_view.status().action_task139_readback_available&&!action_view.status().action_task139_observed&&!action_view.status().damage_observed,"Melee137 without139 does not invent an action or damage");
    action.action_task=true;action_view.advance(51);check(action_view.status().action_task139_active&&action_view.status().action_task139_observed&&!action_view.status().damage_observed,"Action executor activity is independent from actual target health");
    const auto samples=action.action_reads;action_view.advance(52);check(action.action_reads==samples,"Action query respects existing50ms cadence");
    action.action_unavailable=true;action_view.advance(101);check(!action_view.status().action_task139_readback_available&&!action_view.status().action_task139_active&&action_view.status().action_task139_observed,"Unavailable sample clears current state but preserves honest historical observation");
    action.action_unavailable=false;action.action_handoff=true;action_view.advance(151);check(!action_view.status().action_task139_readback_available&&action_view.status().scope_lost&&action_view.status().pending,"Actor handoff during query cannot publish replacement-owned action evidence");
    action_view.advance(201);check(action.action_reads==samples+1,"Lost actor scope cannot read the replacement task on next tick");
    Port input;auto i=profile();AnimalCombat sample(input,[&]{return i;});input.press=true;
    check(!sample.sample_attack(0,false)&&input.input_reads==0,"Suppressed sampling never reads input");
    check(sample.sample_attack(1,true)&&input.input_reads==1,"Eligible current animal can read exact attack edge");
    check(!sample.sample_attack(1,true)&&input.input_reads==1,"Multiple calls in one owner tick read once");
    i.input_verified=false;check(!sample.sample_attack(2,true)&&input.input_reads==1,"Input contract qualification is separate");
    i.input_verified=true;i.model_supported=[](auto){return false;};check(!sample.sample_attack(3,true)&&input.input_reads==1,"Non-animal cannot sample animal attack binding");
    check(input.writes==0,"Input sampling does not synthesize attacks");
    Port native_x;native_x.melee_press=true;AnimalCombat native_melee(native_x,[]{return profile();});
    check(native_melee.sample_attack(1,true)&&native_x.input_reads==2,"Native X melee edge is observed after ordinary Attack is absent");
    check(native_x.writes==0&&native_x.submits==0,"Native melee sampling does not override controls or submit a task");
    check(!native_melee.sample_attack(1,true)&&native_x.input_reads==2,"Dual-action observation still runs once per owning tick");

    std::cout<<checks<<" native animal combat checks passed\n";return 0;
}catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}}
