#include "../src/trainer/navigation.hpp"
#include "../src/trainer/benchmark_scene.hpp"
#include <iostream>
#include <map>
#include <set>
#include <stdexcept>
#include <vector>
namespace {
int checks{};void check(bool pass,const char* message){++checks;if(!pass)throw std::runtime_error(message);}
class Port final:public mandy::NativePort {
public:
    mandy::Entity ped{0x1122334455667788ull,0x9988776655443322ull};
    mandy::Vec3 position{10,20,30},waypoint{1000,2000,0};
    bool move_applies=true,marked=true,ground_ready=false,frozen=false,resident=false,defer_freeze=false,defer_thaw=false,exists=true;
    std::uint64_t model=123;int freeze_releases{};
    std::uint32_t owner_uid=42,owner_program=0x11223344u;
    float normal_z=1,heading=1.25f,fov=60.f;mandy::Vec3 camera{1,2,3},rotation{4,5,6};bool heading_applies=true;std::map<std::string,int> calls;std::vector<std::uint64_t> move;std::set<std::string> missing;
    std::function<void(std::string_view)> before_call;
    std::function<float(mandy::Vec3)> ground_height;std::vector<mandy::Vec3> probes;
    bool checked_supported=true;mandy::NativeCallState move_state{mandy::NativeCallState::Returned};
    bool checked_calls_available()const override{return checked_supported;}
    mandy::NativeCallResult checked_call(std::string_view name,std::initializer_list<std::uint64_t> args)override{
        if(name=="SET_ENTITY_COORDS"&&move_state==mandy::NativeCallState::NotSubmitted)return {{},move_state};
        auto result=mandy::NativePort::checked_call(name,args);
        if(name=="SET_ENTITY_COORDS"&&result.state==mandy::NativeCallState::Returned)result.state=move_state;
        return result;
    }
    bool available(std::string_view name)const override{return !missing.contains(std::string(name));}
    mandy::Slots call(std::string_view name,std::initializer_list<std::uint64_t> arguments)override{
        ++calls[std::string(name)];if(before_call)before_call(name);std::vector<std::uint64_t> args(arguments);mandy::Slots result{};
        if(name=="PLAYER_PED_ID")std::memcpy(result.data(),&ped,sizeof(ped));
        if(name=="DOES_ENTITY_EXIST")result[0]=exists;
        if(name=="GET_ENTITY_MODEL")result[0]=model;
        if(name=="GET_ID_OF_THIS_THREAD")result[0]=owner_uid;
        if(name=="GET_HASH_OF_THIS_SCRIPT_NAME")result[0]=owner_program;
        if(name=="IS_WAYPOINT_ACTIVE")result[0]=marked;
        if(name=="_GET_WAYPOINT_COORDS")std::memcpy(result.data(),&waypoint,sizeof(waypoint));
        if(name=="GET_ENTITY_COORDS")std::memcpy(result.data(),&position,sizeof(position));
        if(name=="GET_ENTITY_HEADING")result[0]=mandy::fslot(heading);
        if(name=="SET_ENTITY_HEADING"){check(args.size()==3&&args[0]==ped.lo&&args[1]==ped.hi,"heading setter preserves exact entity16 plus float cell");if(heading_applies)heading=mandy::float_value(args[2]);}
        if(name=="GET_GAMEPLAY_CAM_COORD")std::memcpy(result.data(),&camera,sizeof(camera));
        if(name=="GET_GAMEPLAY_CAM_ROT"||name=="GET_FINAL_RENDERED_CAM_ROT"){check(args.size()==1&&args[0]==0,"camera readback uses explicit rotation-order selector only");std::memcpy(result.data(),&rotation,sizeof(rotation));}
        if(name=="GET_GAMEPLAY_CAM_FOV"||name=="GET_FINAL_RENDERED_CAM_FOV")result[0]=mandy::fslot(fov);
        if(name=="GET_GAMEPLAY_CAM_RELATIVE_HEADING"||name=="GET_GAMEPLAY_CAM_RELATIVE_PITCH")result[0]=mandy::fslot(.5f);
        if(name=="_IS_ENTITY_FROZEN")result[0]=frozen;
        if(name=="FREEZE_ENTITY_POSITION"){check(args.size()==3,"freeze uses entity16 plus bool");if(!args.at(2))++freeze_releases;if(args.at(2)?!defer_freeze:!defer_thaw)frozen=args.at(2)!=0;}
        if(name=="HAS_COLLISION_LOADED_AROUND_ENTITY")result[0]=resident;
        if(name=="GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD"&&ground_ready){
            const mandy::Vec3 probe{mandy::float_value(args.at(0)),mandy::float_value(args.at(0)>>32),mandy::float_value(args.at(1))};probes.push_back(probe);
            const float height=ground_height?ground_height(probe):50;
            if(std::isfinite(height)){*reinterpret_cast<float*>(args.at(2))=height;reinterpret_cast<float*>(args.at(3))[2]=normal_z;result[0]=1;}
        }
        if(name=="SET_ENTITY_COORDS"){check(args.size()==9&&args[4]==0&&args[5]==0&&args[6]==0&&args[7]==0&&mandy::float_value(args[8])==-1.f,"one-shot relocation and rollback use original task cleanup with exact remaining flags");move=args;if(move_applies)position={mandy::float_value(args.at(2)),mandy::float_value(args.at(2)>>32),mandy::float_value(args.at(3))};}
        return result;
    }
};
void prepare(mandy::WaypointTravel& travel,Port& p,std::uint64_t now){p.ground_ready=true;check(travel.start(now),"new travel starts");travel.advance(now+100);travel.advance(now+200);}
void land(mandy::WaypointTravel& travel,Port& p,std::uint64_t now){p.resident=true;for(unsigned i=1;i<=5;++i)travel.advance(now+i*500);}
struct HostStatusFixture {
    inline static int state=0,blocked=0,exists=1,invoked=0;inline static bool null_result=false;inline static std::uint64_t slots[4]{};
    static mandy::HostApi api(){
        mandy::HostApi value{};value.size=sizeof(value);value.major=1;
        value.native_exists=[](std::uint64_t){return exists;};value.is_blocked=[](){return blocked;};
        value.native_init=[](std::uint64_t){++invoked;};value.native_push64=[](std::uint64_t){};
        value.native_call=[]()->std::uint64_t*{return null_result?nullptr:slots;};
        value.native_call_status=[](){return state;};return value;
    }
};
}
int main(){try{
    {
        auto api=HostStatusFixture::api();mandy::HostPort host(&api);
        api.size=256;check(!host.checked_calls_available()&&host.checked_call("fixture",{}).state==mandy::NativeCallState::Unavailable&&HostStatusFixture::invoked==0,"legacy zero-slot ABI is not advertised as checked mutation support");
        api.size=sizeof(api);check(host.checked_calls_available(),"append-only host status callback is detected by size");
        for(const int state:{0,1,2,3}){HostStatusFixture::state=state;const auto result=host.checked_call("fixture",{});check(static_cast<int>(result.state)==state,"checked native status is read immediately without mistaking zero return slots for success");}
        HostStatusFixture::state=-1;check(host.checked_call("fixture",{}).state==mandy::NativeCallState::Failed,"unavailable status after an attempt is uncertain");
        HostStatusFixture::state=0;HostStatusFixture::null_result=true;check(host.checked_call("fixture",{}).state==mandy::NativeCallState::Failed,"null return pointer cannot prove completed void invocation");HostStatusFixture::null_result=false;
        HostStatusFixture::blocked=1;const auto invoked=HostStatusFixture::invoked;
        check(host.checked_call("fixture",{}).state==mandy::NativeCallState::NotSubmitted&&HostStatusFixture::invoked==invoked,"blocked host refuses before invocation");HostStatusFixture::blocked=0;
        HostStatusFixture::exists=0;check(host.checked_call("fixture",{}).state==mandy::NativeCallState::NotSubmitted&&HostStatusFixture::invoked==invoked,"unavailable native refuses before invocation");HostStatusFixture::exists=1;
    }
    {
        Port legacy;legacy.checked_supported=false;mandy::WaypointTravel travel(legacy);travel.configure([]{return true;});
        check(!travel.startAt({100,200,50},0)&&legacy.calls["FREEZE_ENTITY_POSITION"]==0&&legacy.calls["SET_FOCUS_POS_AND_VEL"]==0,"unchecked legacy host cannot begin teleport preparation or freeze");
    }
    for(const auto state:{mandy::NativeCallState::Failed,mandy::NativeCallState::Deferred}){
        Port fault;fault.move_state=state;mandy::WaypointTravel travel(fault);travel.configure([]{return true;});
        check(travel.startAt({100,200,50},0),"checked relocation can begin");travel.advance(100);travel.advance(200);
        check(travel.active()&&travel.move_submitted()&&!travel.moved()&&!travel.verified()&&travel.freeze_owned()&&travel.focus_owned(),"failed or deferred mutation retains uncertainty and owned freeze despite coincident destination position");
        check(std::string(travel.phase())=="relocation-uncertain"&&travel.message().find("Destination position observed")==std::string::npos,"failed native never advances to successful collision/arrival phase");
        const auto reads=fault.calls["GET_ENTITY_COORDS"];travel.advance(20000);travel.cancel();travel.advance(21000);
        check(fault.calls["SET_ENTITY_COORDS"]==1&&fault.calls["GET_ENTITY_COORDS"]==reads&&fault.freeze_releases==0&&travel.active(),"uncertain operation is neither resent, readback-promoted nor automatically unfrozen");
        check(travel.owned_cleanup_recoverable()&&travel.unfreeze(22000),"explicit owned recovery remains available without repeating relocation");
        travel.advance(22250);travel.advance(22500);travel.advance(22750);
        check(!travel.active()&&!travel.verified()&&!travel.freeze_owned()&&fault.calls["SET_ENTITY_COORDS"]==1,"explicit freeze recovery never converts failed travel into successful arrival");
    }
    {
        Port deferred;deferred.move_state=mandy::NativeCallState::Deferred;deferred.move_applies=false;std::uint64_t fresh=200;
        mandy::WaypointTravel travel(deferred);travel.configure([]{return true;});travel.configure_bounded_deferred_moves([]{return true;},[&]{return fresh;});
        check(travel.startAt({100,200,50},0),"qualified bounded deferred travel starts");travel.advance(100);travel.advance(200);
        const auto calls=deferred.calls;fresh=3699;
        check(!travel.unfreeze(3699)&&deferred.calls==calls&&deferred.freeze_releases==0,"explicit unfreeze cannot race a qualified queued move before its fresh-clock expiry");travel.advance(3699);
        check(deferred.calls==calls&&travel.freeze_owned()&&!travel.moved(),"no native reads, setters or cleanup before the reviewed deferred expiry plus margin");
        deferred.position={100,200,50};fresh=3700;travel.advance(3700);
        check(travel.moved()&&std::string(travel.phase())=="collision"&&deferred.calls["SET_ENTITY_COORDS"]==1&&deferred.freeze_releases==0,"original delayed destination readback resumes normal collision checks without replay");
        land(travel,deferred,3700);check(!travel.active()&&travel.verified()&&!deferred.frozen&&deferred.calls["SET_ENTITY_COORDS"]==1,"bounded deferred success completes collision, thaw and settled arrival with one move");
        travel.advance(100000);check(deferred.calls["SET_ENTITY_COORDS"]==1,"completed deferred move cannot be resubmitted later");
    }
    {
        Port missed;missed.move_state=mandy::NativeCallState::Deferred;missed.move_applies=false;std::uint64_t fresh=200;
        mandy::WaypointTravel travel(missed);travel.configure([]{return true;});travel.configure_bounded_deferred_moves([]{return true;},[&]{return fresh;});
        travel.startAt({100,200,50},0);travel.advance(100);travel.advance(200);fresh=3700;travel.advance(3700);
        check(!travel.active()&&!travel.verified()&&!missed.frozen&&missed.freeze_releases==1&&missed.calls["SET_ENTITY_COORDS"]==1,"expired deferred miss finishes false through owned cleanup without another relocation");
    }
    for(const auto state:{mandy::NativeCallState::Deferred,mandy::NativeCallState::Failed}){
        Port unknown;unknown.move_state=state;std::uint64_t fresh=200;bool bounded=state==mandy::NativeCallState::Failed;
        mandy::WaypointTravel travel(unknown);travel.configure([]{return true;});travel.configure_bounded_deferred_moves([&]{return bounded;},[&]{return fresh;});
        travel.startAt({100,200,50},0);travel.advance(100);travel.advance(200);const auto calls=unknown.calls;fresh=20000;travel.advance(20000);
        check(travel.active()&&!travel.moved()&&!travel.verified()&&unknown.freeze_releases==0&&unknown.calls==calls,"unqualified Deferred and actual Failed never use bounded completion or cleanup automatically");
    }
    for(const bool different_model:{false,true}){
        Port changed;changed.move_state=mandy::NativeCallState::Deferred;std::uint64_t fresh=200;
        mandy::WaypointTravel travel(changed);travel.configure([]{return true;});travel.configure_bounded_deferred_moves([]{return true;},[&]{return fresh;});
        travel.startAt({100,200,50},0);travel.advance(100);travel.advance(200);if(different_model)++changed.model;else ++changed.ped.hi;
        fresh=3700;travel.advance(3700);travel.advance(3800);
        check(travel.active()&&!travel.verified()&&travel.freeze_owned()&&changed.freeze_releases==0&&changed.calls["SET_ENTITY_COORDS"]==1,"changed actor or model retains original cleanup without releasing a different player");
    }
    {
        Port delayed;delayed.move_state=mandy::NativeCallState::Deferred;std::uint64_t fresh=200;
        delayed.before_call=[&](std::string_view name){if(name=="SET_ENTITY_COORDS")fresh=10000;};
        mandy::WaypointTravel travel(delayed);travel.configure([]{return true;});travel.configure_bounded_deferred_moves([]{return true;},[&]{return fresh;});
        travel.startAt({100,200,50},0);travel.advance(100);travel.advance(200);const auto calls=delayed.calls;travel.advance(3700);
        check(delayed.calls==calls&&!travel.moved(),"fresh post-invocation clock prevents stale gameplay now from starting an early expiry");
        fresh=13499;travel.advance(13499);check(delayed.calls==calls,"full margin is measured after the fresh post-call time");
        fresh=13500;travel.advance(13500);check(travel.moved()&&delayed.calls["SET_ENTITY_COORDS"]==1,"fresh post-call expiry permits only destination observation");
    }
    {
        Port qualified;qualified.move_state=mandy::NativeCallState::Deferred;std::uint64_t fresh=200;bool bounded=true;
        mandy::WaypointTravel travel(qualified);travel.configure([]{return true;});travel.configure_bounded_deferred_moves([&]{return bounded;},[&]{return fresh;});
        travel.startAt({100,200,50},0);travel.advance(100);travel.advance(200);bounded=false;const auto calls=qualified.calls;fresh=3700;travel.advance(3700);
        check(qualified.calls==calls&&!travel.moved(),"bounded host contract must remain qualified after the elapsed window");
        bounded=true;fresh=3800;travel.advance(3800);check(travel.moved()&&qualified.calls["SET_ENTITY_COORDS"]==1,"requalified original bounded contract allows readback without resubmission");
    }
    {
        Port fault;fault.move_state=mandy::NativeCallState::Deferred;std::uint64_t fresh=200;
        mandy::WaypointTravel travel(fault);travel.configure([]{return true;});travel.configure_bounded_deferred_moves([]{return true;},[&]{return fresh;});
        travel.startAt({100,200,50},0);travel.advance(100);travel.advance(200);
        fault.before_call=[](std::string_view name){if(name=="GET_ENTITY_COORDS")throw std::runtime_error("readback fault");};fresh=3700;travel.advance(3700);
        fault.before_call={};fresh=10000;travel.advance(10000);
        check(travel.active()&&!travel.verified()&&!travel.moved()&&fault.freeze_releases==0&&fault.calls["SET_ENTITY_COORDS"]==1,"failed deferred readback retains explicit recovery rather than promoting return slots");
    }
    {
        Port refused;refused.move_state=mandy::NativeCallState::NotSubmitted;mandy::WaypointTravel travel(refused);travel.configure([]{return true;});
        travel.startAt({100,200,50},0);travel.advance(100);travel.advance(200);
        check(!travel.active()&&!travel.move_submitted()&&!travel.verified()&&!refused.frozen&&refused.calls["SET_ENTITY_COORDS"]==0,"definite pre-invocation refusal performs only owned freeze cleanup");
    }
    {
        Port owner;mandy::WaypointTravel operation(owner);operation.configure([]{return true;});int enters{},leaves{};
        operation.configure_owner_context([&](std::uint32_t program){++enters;check(program==0x11223344u,"cleanup reenters captured program even after callback changes");owner.owner_program=program;return true;},[&]{++leaves;},[]{return true;},[](std::uint32_t uid)->std::optional<std::uint32_t>{return uid?std::optional<std::uint32_t>{0x11223344u}:std::nullopt;});
        prepare(operation,owner,0);check(owner.frozen&&operation.freeze_owner_uid()==42,"freeze captures the exact owning script UID");
        check(operation.freeze_owner_program()==0x11223344u,"freeze stores actual program independently of Native tag namespace");
        owner.owner_uid=77;owner.owner_program=0x77778888u;owner.resident=true;land(operation,owner,200);
        check(owner.freeze_releases==0&&owner.frozen&&operation.freeze_owned(),"different script owner cannot send ineffective false or abandon ownership");
        owner.owner_uid=42;for(unsigned i=1;i<15&&operation.active();++i)operation.advance(4000+i*500);
        check(!owner.frozen&&!operation.active(),"matching original owner releases its freeze and completes later");
        check(enters==leaves,"each owner context leaves before yielding");
    }
    {
        Port owner;mandy::WaypointTravel operation(owner);operation.configure([]{return true;});owner.owner_program=1;
        operation.configure_owner_context([&](std::uint32_t){owner.owner_program=2;return true;},[]{},[]{return true;},[](std::uint32_t)->std::optional<std::uint32_t>{return 1;});prepare(operation,owner,0);
        check(!owner.frozen&&owner.calls["FREEZE_ENTITY_POSITION"]==0&&!operation.moved(),"wrong context program never acquires a freeze");
    }
    {
        Port owner;owner.owner_uid=0;mandy::WaypointTravel operation(owner);operation.configure([]{return true;});unsigned requested{};
        operation.configure_owner_context([&](std::uint32_t program){owner.owner_uid=7;owner.owner_program=program;return true;},[]{},[]{return true;},
            [](std::uint32_t uid)->std::optional<std::uint32_t>{return uid?std::optional<std::uint32_t>{0x11223344u}:std::nullopt;},[&]{++requested;});
        check(operation.startAt({100,200,50},100),"owner-zero intent accepted as bounded preparation");operation.advance(100);operation.advance(101);
        check(operation.active()&&std::string(operation.phase())=="preparing"&&requested==2,"owner-zero requests eligible ticks without ending intent");
        check(owner.calls["FREEZE_ENTITY_POSITION"]==0&&owner.calls["SET_ENTITY_COORDS"]==0&&owner.calls["SET_FOCUS_POS_AND_VEL"]==0,"no freeze relocation or streaming focus before a valid owner callback");
        owner.owner_uid=7;operation.advance(101);operation.advance(102);
        check(owner.frozen&&operation.freeze_owned()&&operation.freeze_owner_uid()==7,"same-timestamp eligible owner callback is not skipped");
        owner.owner_uid=0;operation.advance(202);check(operation.moved(),"captured owner program survives subsequent zero-owner regular callback");
        operation.cancel();check(!operation.active()&&!owner.frozen,"cancel restores captured owner freeze after queued preparation");
    }
    {
        Port owner;owner.owner_uid=0;mandy::WaypointTravel operation(owner);operation.configure([]{return true;});
        operation.configure_owner_context([](std::uint32_t){return true;},[]{},[]{return true;},[](std::uint32_t)->std::optional<std::uint32_t>{return {};},[]{});
        operation.startAt({100,200,50},100);operation.advance(14999);operation.advance(15100);
        check(!operation.active()&&!operation.moved()&&!operation.freeze_owned(),"owner wait retains original fifteen-second deadline");
        check(owner.calls["FREEZE_ENTITY_POSITION"]==0&&owner.calls["SET_ENTITY_COORDS"]==0,"timed-out owner preparation submits no gameplay mutation");
        operation.startAt({100,200,50},20000);operation.advance(20001);operation.cancel();
        check(!operation.active()&&!owner.frozen,"cancel pending owner intent is immediate and safe");
    }
    {
        Port owner;mandy::WaypointTravel operation(owner);operation.configure([]{return true;});bool context=true,inside{};unsigned requested{};
        operation.configure_owner_context([&](std::uint32_t program){if(!context)return false;inside=true;owner.owner_program=program;return true;},[&]{inside=false;},[]{return true;},
            [](std::uint32_t uid)->std::optional<std::uint32_t>{return uid?std::optional<std::uint32_t>{0x11223344u}:std::nullopt;},[&]{check(!inside,"owner tick requested after leaving borrowed context");++requested;});
        prepare(operation,owner,0);check(owner.frozen&&operation.freeze_owned(),"release eligibility regression acquires one owned freeze");
        context=false;operation.cancel();check(operation.active()&&owner.freeze_releases==0&&requested==1,"lost release context requests eligible callback without false setter");
        context=true;owner.owner_uid=99;operation.advance(300);
        check(owner.freeze_releases==0&&requested==2,"wrong release UID schedules another owner callback without ineffective release");
        owner.owner_uid=42;operation.advance(400);
        check(owner.freeze_releases==1&&!operation.active()&&!owner.frozen,"eligible callback sends one false and confirms captured cleanup");
    }
    {
        Port owner;owner.owner_uid=0;mandy::WaypointTravel operation(owner);operation.configure([]{return true;});
        operation.configure_owner_context([](std::uint32_t){return false;},[]{},[]{return true;},[](std::uint32_t)->std::optional<std::uint32_t>{return {};},[]{});
        check(operation.startBelowRoof({10,20,80},0,true),"quarantined lower-floor intent can prepare without touching focus");
        check(owner.calls["SET_FOCUS_POS_AND_VEL"]==0&&!operation.focus_owned(),"lower-floor setup cannot bypass pending owner preparation");operation.cancel();
    }
    {
        Port q;q.move_applies=false;mandy::WaypointTravel t(q);t.configure([]{return true;});
        check(t.startAt({100,200,30},0),"suppressed relocation fixture starts");t.advance(100);t.advance(200);
        check(t.move_submitted()&&!t.moved()&&t.active(),"void coordinate submission is distinct from immediate position evidence");
        t.advance(700);check(!t.active()&&!t.verified()&&!t.freeze_owned()&&!t.focus_owned()&&q.calls["SET_ENTITY_COORDS"]==1,"missing immediate and delayed position fails cleanly without another teleport");
    }
    Port p;mandy::WaypointTravel travel(p);
    {
        Port fast;fast.resident=true;mandy::WaypointTravel quick(fast);quick.configure([]{return true;});
        check(quick.startAt({100,200,50},0)&&quick.normal_chainable(),"ordinary travel permits one externally queued later intent");quick.advance(1);quick.advance(2);
        quick.advance(3);quick.advance(3);check(fast.frozen&&fast.freeze_releases==0,"same-clock duplicate collision sampling cannot release the owned freeze");
        quick.advance(4);check(!fast.frozen&&fast.freeze_releases==1&&quick.active(),"two independent collision reads release the freeze without a fixed half-second hold");
        quick.advance(5);quick.advance(5);quick.advance(6);check(quick.active()&&!quick.verified(),"settling retains three independent readbacks, not repeated reads at one clock value");quick.advance(7);
        check(quick.verified()&&!quick.active()&&!quick.focus_owned()&&!quick.freeze_owned()&&!quick.normal_chainable(),"confirmed arrival and resource release can finish on consecutive callbacks");
        check(quick.startAt({200,300,50},8),"a cleanly completed arrival immediately accepts the next travel");quick.cancel();
        Port uncertain;uncertain.move_state=mandy::NativeCallState::Deferred;mandy::WaypointTravel held(uncertain);held.configure([]{return true;});held.startAt({100,200,50},0);held.advance(1);held.advance(2);
        check(!held.normal_chainable()&&held.active()&&held.freeze_owned(),"uncertain relocation cannot authorize chaining or immediate cleanup");
    }
    check(!travel.start(0),"unqualified collision natives never mutate player");travel.configure([]{return true;});
    p.marked=false;check(!travel.start(100)&&p.calls["SET_FOCUS_POS_AND_VEL"]==0,"no marker causes no focus/movement");
    p.marked=true;p.missing.insert("FREEZE_ENTITY_POSITION");check(!travel.start(100),"freeze cleanup capability required");p.missing.clear();
    check(travel.start(100)&&travel.active(),"marked waypoint starts nonblocking");check(!travel.start(101),"no overlapping travel");
    travel.advance(200);check(p.move.empty(),"no movement without measured ground");
    p.ground_ready=true;p.normal_z=.05f;travel.advance(300);check(p.move.empty()&&!p.frozen,"steep ground refused before freeze");
    p.normal_z=1;travel.advance(400);check(p.frozen&&p.move.empty(),"freeze acknowledged only in later poll");travel.advance(500);
    check(p.move.size()==9&&p.move[0]==p.ped.lo&&p.move[1]==p.ped.hi,"full entity and nine move cells preserved");
    check(p.position.x==1000&&p.position.y==2000&&p.position.z==51,"map XY and measured ground height used");
    travel.advance(1000);check(p.frozen&&travel.active()&&!travel.verified(),"missing collision holds player without arrival claim");
    p.resident=true;travel.advance(1500);check(p.frozen,"one collision-ready sample insufficient");travel.advance(2000);
    check(!p.frozen&&travel.active(),"two ready samples release addon freeze before settling");
    travel.advance(2500);travel.advance(3000);travel.advance(3500);check(!travel.active()&&travel.verified(),"three later grounded reads confirm arrival");
    check(p.calls["CLEAR_FOCUS"]==1,"successful travel releases focus once");travel.cancel();check(p.calls["CLEAR_FOCUS"]==1,"no double release");
    p.ground_ready=false;check(travel.start(4000),"subsequent travel allowed");travel.advance(19000);
    check(!travel.active()&&!travel.verified()&&p.calls["SET_ENTITY_COORDS"]==1,"ground timeout never moves player");
    check(travel.start(20000),"restart after timeout");p.ped.hi++;travel.advance(20100);
    check(!travel.active()&&p.calls["SET_ENTITY_COORDS"]==1,"changed player stops without movement");
    p.waypoint.x=std::numeric_limits<float>::quiet_NaN();check(!travel.start(21000),"invalid map coordinate refused");
    p.waypoint.x=0;check(travel.start(22000),"zero coordinate valid with active marker");travel.cancel();check(!travel.active()&&!p.frozen,"early cancel leaves player unfrozen");
    prepare(travel,p,23000);p.resident=true;travel.advance(23700);travel.advance(24200);p.position.z-=4;travel.advance(24700);
    check(!travel.active()&&!travel.verified()&&p.calls["SET_ENTITY_COORDS"]==2,"falling four metres cannot pass old ten-metre tolerance");
    p.frozen=true;const auto freezes=p.calls["FREEZE_ENTITY_POSITION"],focuses=p.calls["SET_FOCUS_POS_AND_VEL"],moves=p.calls["SET_ENTITY_COORDS"];
    check(!travel.start(25000)&&!travel.active(),"pre-existing game freeze refuses ordinary waypoint travel");
    check(!travel.startAt({400,500,600},25100),"pre-existing game freeze also refuses exact XYZ travel");
    check(p.frozen&&p.calls["FREEZE_ENTITY_POSITION"]==freezes&&p.calls["SET_FOCUS_POS_AND_VEL"]==focuses&&p.calls["SET_ENTITY_COORDS"]==moves,"prior game freeze refusal has no focus, freeze or movement side effects");
    p.frozen=false;p.position={10,20,30};p.resident=false;prepare(travel,p,30000);travel.cancel();
    check(!travel.active()&&!p.frozen&&p.position.x==10&&p.position.y==20&&p.position.z==30,"cancel returns still-frozen target to origin before thaw");
    prepare(travel,p,32000);travel.advance(47200);
    check(!travel.active()&&!p.frozen&&p.position.x==10&&p.position.z==30,"collision timeout returns to origin before thaw");
    p.defer_freeze=true;const auto moved=p.calls["SET_ENTITY_COORDS"];prepare(travel,p,50000);travel.advance(51000);
    check(travel.active()&&p.calls["SET_ENTITY_COORDS"]==moved,"deferred physical freeze never permits premature teleport");
    travel.cancel();p.defer_freeze=false;check(!p.frozen&&!travel.active(),"deferred freeze cancellation cleans up request");
    bool qualified=true;travel.configure([&]{return qualified;});prepare(travel,p,52000);qualified=false;
    const auto before=p.calls;travel.advance(52500);travel.cancel();check(travel.active()&&p.calls==before,"lost profile permits no further native mutation or guessed cleanup");
    qualified=true;travel.advance(52600);check(!travel.active()&&!p.frozen,"qualified cleanup drains pending cancellation");
    const auto ground_queries=p.calls["GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD"],raw_moves=p.calls["SET_ENTITY_COORDS"];
    p.position={10,20,30};p.defer_freeze=true;p.resident=true;
    check(travel.startAt({400,500,123.25f},54000),"exact XYZ can start without map marker or measured ground");
    check(p.calls["SET_ENTITY_COORDS"]==raw_moves,"startAt never synchronously relocates");travel.advance(54100);travel.advance(54200);
    check(p.calls["SET_ENTITY_COORDS"]==raw_moves&&!p.frozen,"exact XYZ also awaits freeze acknowledgement");p.frozen=true;travel.advance(54300);
    check(p.position.z==123.25f&&p.calls["GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD"]==ground_queries,"raw target preserves supplied Z and never probes/replaces ground");
    p.defer_freeze=false;land(travel,p,54300);check(travel.verified()&&!p.frozen,"exact XYZ uses same collision and three later settled reads");
    check(travel.message()=="Arrived at target; collision and settled position confirmed","exact XYZ arrival does not claim a map waypoint");
    const auto before_cancel=p.calls["SET_ENTITY_COORDS"];check(travel.startAt({7,8,9},58000),"raw cancel fixture starts");travel.cancel();
    check(!travel.active()&&p.calls["SET_ENTITY_COORDS"]==before_cancel,"cancel before raw freeze moves nothing");
    p.defer_freeze=true;check(travel.startAt({7,8,9},59000),"raw subject-change fixture starts");travel.advance(59100);p.ped.hi++;travel.advance(59200);
    check(travel.active()&&travel.freeze_owned()&&p.calls["SET_ENTITY_COORDS"]==before_cancel,"raw subject change retains old cleanup without moving or releasing another player");
    p.ped.hi--;travel.advance(59300);check(!travel.active()&&!p.frozen,"returning exact owner drains its pending freeze cancellation");
    check(travel.startAt({7,8,9},60000),"raw freeze-timeout fixture starts");travel.advance(60100);travel.advance(65200);
    check(!travel.active()&&!travel.verified()&&p.calls["SET_ENTITY_COORDS"]==before_cancel,"raw freeze failure never relocates player");
    check(!travel.startAt({std::numeric_limits<float>::quiet_NaN(),0,0},66000),"nonfinite XYZ is rejected before focus or freeze");
    {
        Port q;mandy::WaypointTravel t(q);t.configure([]{return true;});q.ground_ready=true;
        check(t.start(0),"game-freeze-race fixture begins unfrozen");q.frozen=true;t.advance(100);
        check(!t.active()&&!t.verified()&&q.frozen&&q.calls["SET_ENTITY_COORDS"]==0&&q.calls["FREEZE_ENTITY_POSITION"]==0,"game freeze arriving during ground preparation is not mistaken for addon acknowledgement");
    }
    {
        Port q;mandy::WaypointTravel t(q);t.configure([]{return true;});q.resident=true;q.defer_thaw=true;
        prepare(t,q,0);land(t,q,200);
        check(t.active()&&!t.verified()&&q.frozen&&q.freeze_releases==1,"deferred thaw cannot claim arrival or repeatedly issue release");
        t.advance(7000);check(t.active()&&!t.verified()&&q.freeze_releases==2,"release deadline retains ownership and sends one paced retry for unacknowledged release");
        q.frozen=false;t.advance(7500);check(!t.active()&&!t.verified()&&q.freeze_releases==2,"late release acknowledgement drains cleanup without false arrival or another release");
    }
    {
        Port q;mandy::WaypointTravel t(q);t.configure([]{return true;});q.resident=true;q.defer_thaw=true;
        prepare(t,q,0);land(t,q,200);q.frozen=false;t.advance(3200);
        check(t.active()&&!t.verified(),"acknowledged release still requires later settled-position observations");
        t.advance(3700);t.advance(4200);t.advance(4700);
        check(t.verified()&&!t.active()&&q.freeze_releases==1,"arrival waits for physical thaw then three settled samples");
    }
    {
        Port q;mandy::WaypointTravel t(q);t.configure([]{return true;});q.defer_thaw=true;
        prepare(t,q,0);t.cancel();check(t.active()&&!t.verified()&&q.frozen&&q.freeze_releases==1,"cancel retains cleanup ownership when thaw is deferred");
        t.cancel();t.advance(1000);check(q.freeze_releases==1&&q.calls["CLEAR_FOCUS"]==0,"repeated cancel neither duplicates thaw nor prematurely releases focus");
        q.frozen=false;t.advance(1500);check(!t.active()&&!t.verified()&&q.calls["CLEAR_FOCUS"]==1,"cancel cleanup completes once after acknowledged thaw");
    }
    {
        Port q;mandy::WaypointTravel t(q);t.configure([]{return true;});q.resident=true;prepare(t,q,0);
        t.advance(700);t.advance(1200);check(!q.frozen&&q.freeze_releases==1,"owned thaw acknowledged in refreeze fixture");
        q.frozen=true;t.advance(1700);check(!t.active()&&!t.verified()&&q.frozen&&q.freeze_releases==1,"later game-owned freeze rejects arrival without another unfreeze");
    }
    {
        Port q;mandy::WaypointTravel t(q);q.frozen=true;q.defer_thaw=true;
        check(!t.unfreeze(0)&&q.freeze_releases==0,"explicit recovery requires qualified profile before release");t.configure([]{return true;});
        q.missing.insert("_IS_ENTITY_FROZEN");check(!t.unfreeze(0)&&q.freeze_releases==0,"explicit recovery refuses missing acknowledgement getter");q.missing.clear();
        check(t.unfreeze(0)&&t.active()&&q.freeze_releases==1,"explicit recovery sends exactly one user-authorized release");
        check(!t.unfreeze(1),"explicit recovery cannot overlap another recovery");t.advance(100);q.frozen=false;t.advance(350);t.advance(600);
        check(!t.verified()&&t.active(),"two false samples do not confirm explicit recovery");t.advance(850);
        check(t.verified()&&!t.active()&&q.freeze_releases==1,"three false samples spanning500ms confirm explicit physical release");
        check(q.calls["SET_ENTITY_COORDS"]==0&&q.calls["SET_FOCUS_POS_AND_VEL"]==0&&q.calls["CLEAR_FOCUS"]==0&&q.calls["REQUEST_COLLISION_AT_COORD"]==0&&q.calls["GET_ENTITY_COORDS"]==0,"explicit recovery never changes coordinates or streaming focus");
        check(q.calls["CLEAR_PED_TASKS"]==0&&q.calls["CLEAR_PED_TASKS_IMMEDIATELY"]==0&&q.calls["SET_PLAYER_CONTROL"]==0,"explicit recovery never clears tasks or guesses player control");
    }
    {
        Port q;mandy::WaypointTravel t(q);t.configure([]{return true;});q.defer_thaw=true;q.frozen=true;
        check(t.unfreeze(0),"recovery refreeze fixture starts");q.frozen=false;t.advance(100);t.advance(350);q.frozen=true;t.advance(600);
        q.frozen=false;t.advance(850);t.advance(1100);check(!t.verified(),"refreeze resets the entire500ms acknowledgement window");t.advance(1350);
        check(t.verified()&&q.freeze_releases==1,"recovery can confirm later stable release without another setter");
    }
    {
        Port q;mandy::WaypointTravel t(q);t.configure([]{return true;});q.defer_thaw=true;q.frozen=true;
        check(t.unfreeze(0),"recovery target-drift fixture starts");q.ped.hi++;t.advance(100);
        check(!t.active()&&!t.verified()&&q.freeze_releases==1,"recovery never retargets a changed player");
        check(t.unfreeze(1000),"recovery model-drift fixture starts");q.model++;t.advance(1100);
        check(!t.active()&&!t.verified()&&q.freeze_releases==2,"recovery refuses a changed target model without repeated release");
        check(t.unfreeze(2000),"recovery timeout fixture starts");t.advance(7100);
        check(!t.active()&&!t.verified()&&q.freeze_releases==3,"explicit recovery timeout reports unconfirmed and sends no repeated release");
    }
    {
        Port q;mandy::BenchmarkScene scene(q);mandy::WaypointTravel t(q);t.configure([]{return true;});
        check(!scene.capture(0)&&q.calls.empty(),"benchmark proof gate makes no native call");
        bool benchmark_qualified=true;scene.configure([&]{return benchmark_qualified;});
        check(scene.capture(10)&&scene.capture_sequence()==1,"typed pose/camera snapshot captured with monotonic revision");
        check(q.calls["SET_ENTITY_HEADING"]==0&&q.calls["SET_CAM_ROT"]==0,"capture is read-only and does not guess camera setters");
        check(scene.check(20),"unchanged raw camera/pose readbacks agree");
        q.rotation.x+=1;check(!scene.check(30)&&scene.pose_verified()&&!scene.view_matches(),"different camera is reported independently of pose");
        q.ped.hi++;check(!scene.begin_return(t,40)&&!t.active()&&q.calls["SET_ENTITY_COORDS"]==0,"changed generation cannot start benchmark return");q.ped.hi--;
        q.position={100,200,300};q.heading=.25f;q.resident=true;
        check(scene.begin_return(t,100)&&scene.active()&&scene.return_sequence()==1,"return starts ordinary collision/settling/thaw protocol");
        check(!scene.check(101)&&scene.active()&&!scene.pose_verified(),"manual check cannot prematurely certify a pending return");
        for(unsigned now=200;now<=4300;now+=100){t.advance(now);scene.advance(t,now);if(t.active())check(q.calls["SET_ENTITY_HEADING"]==0,"heading waits until travel cleanup completes");}
        check(!scene.active()&&scene.pose_verified()&&!q.frozen&&q.calls["SET_ENTITY_HEADING"]==1,"one heading write follows confirmed thaw and three readbacks");
        check(!scene.check(4400)&&!scene.view_matches()&&q.calls["SET_CAM_ROT"]==0,"return never claims to restore gameplay camera");
        q.rotation=scene.snapshot().view.rotation;check(scene.check(4500),"manual matched framing can be independently checked");
        q.fov=std::numeric_limits<float>::quiet_NaN();check(!scene.capture(4600)&&scene.capture_sequence()==1,"nonfinite capture preserves prior immutable snapshot revision");
        benchmark_qualified=false;scene.check(4700);check(!scene.pose_verified(),"expired proof cannot retain a fresh pose-confirmation claim");
    }
    {
        Port q;mandy::BenchmarkScene scene(q);mandy::WaypointTravel t(q);t.configure([]{return true;});scene.configure([]{return true;});
        check(scene.capture(0),"heading timeout snapshot captured");q.heading=.25f;q.heading_applies=false;q.position={100,200,300};q.resident=true;
        check(scene.begin_return(t,100),"heading timeout return starts");
        for(unsigned now=200;now<=6000;now+=100){t.advance(now);scene.advance(t,now);}
        check(!scene.active()&&!scene.pose_verified()&&q.calls["SET_ENTITY_HEADING"]==1,"unacknowledged heading times out without duplicate mutation or false completion");
    }
    {
        Port q;mandy::BenchmarkScene scene(q);mandy::WaypointTravel t(q);t.configure([]{return true;});scene.configure([]{return true;});
        check(scene.capture(0)&&scene.begin_return(t,100),"cancel fixture begins");t.advance(200);scene.cancel(t);
        for(unsigned now=300;now<=1000;now+=100){t.advance(now);scene.advance(t,now);}
        check(!scene.active()&&!scene.pose_verified()&&!t.active()&&!q.frozen&&q.calls["SET_ENTITY_HEADING"]==0,"cancel preserves travel cleanup and sends no later heading mutation");
    }
    {
        Port original;mandy::BenchmarkScene a(original);a.configure([]{return true;});mandy::json::Value file;
        a.configure_storage([&](const mandy::json::Value& value){file=value;},[&]{return file;});
        check(a.capture(100)&&a.reference_saved(),"capture atomically exports through configured storage boundary");
        const auto text=mandy::json::dump(file);check(text.find("player_low")==std::string::npos&&text.find("player_high")==std::string::npos&&text.find("captured_ms")==std::string::npos,"portable reference omits all actor handles and process ticks");
        Port fresh;fresh.ped.hi++;mandy::BenchmarkScene b(fresh);b.configure([]{return true;});
        b.configure_storage([](const mandy::json::Value&){},[&]{return mandy::json::parse(text,8192);});
        check(b.load_saved()&&fresh.calls.empty()&&!b.snapshot().player&&b.reference_imported(),"startup import is process-neutral and invokes no native");
        check(b.reference_saved()&&b.check(200),"fresh same-model actor can compare a portable pose without stale handle reuse");
        fresh.model++;mandy::WaypointTravel t(fresh);t.configure([]{return true;});
        check(!b.begin_return(t,300)&&!t.active()&&fresh.calls["SET_ENTITY_COORDS"]==0,"imported reference refuses another current model");fresh.model--;
        fresh.position={100,200,300};fresh.heading=.25f;fresh.resident=true;
        check(b.begin_return(t,400),"imported reference binds fresh live actor at explicit return");
        for(unsigned now=500;now<=4500;now+=100){t.advance(now);b.advance(t,now);}
        check(!b.active()&&b.pose_verified()&&fresh.calls["SET_ENTITY_HEADING"]==1,"cross-run return uses only current session entity and one confirmed heading");
        const auto revision=b.capture_sequence();
        auto invalid=file;std::get<mandy::json::Value::Object>(invalid.data)["player_low"]="123";
        check(!b.import_reference(invalid)&&b.capture_sequence()==revision,"unknown handle-bearing schema fields refused without replacing reference");
        invalid=file;std::get<mandy::json::Value::Object>(invalid.data)["model"]="18446744073709551616";
        check(!b.import_reference(invalid),"overflowing model64 string refused");
        invalid=file;std::get<mandy::json::Value::Object>(invalid.data)["version"]=true;
        check(!b.import_reference(invalid),"boolean cannot masquerade as schema number");
        invalid=file;auto& position=std::get<mandy::json::Value::Object>(std::get<mandy::json::Value::Object>(invalid.data).at("position").data);position["x"]=100001;
        check(!b.import_reference(invalid),"out-of-travel-bounds imported position refused");
        invalid=file;std::get<mandy::json::Value::Object>(invalid.data)["fov_raw"]=std::numeric_limits<double>::quiet_NaN();
        check(!b.import_reference(invalid),"nonfinite imported camera field refused");
        const auto old_position=a.snapshot().position;const auto old_revision=a.capture_sequence();original.position.x++;
        a.configure_storage([](const mandy::json::Value&){throw std::runtime_error("disk refused");},[&]{return file;});
        check(!a.capture(5000)&&a.capture_sequence()==old_revision&&a.snapshot().position.x==old_position.x,"failed export leaves prior disk and memory reference intact");
    }
    {
        Port q;mandy::BenchmarkScene scene(q);scene.configure([]{return true;});check(scene.capture(0),"return actor-race reference captured");
        mandy::WaypointTravel t(q);t.configure([]{return true;});q.calls.clear();
        q.before_call=[&](std::string_view name){if(name=="PLAYER_PED_ID"&&q.calls["PLAYER_PED_ID"]==3)q.ped.hi++;};
        check(!scene.begin_return(t,100)&&!scene.active()&&!t.active()&&q.calls["SET_ENTITY_COORDS"]==0&&q.calls["SET_ENTITY_HEADING"]==0,"actor change between sample and travel binding cancels before relocation");
    }
    const auto stall_owned_cleanup=[](mandy::WaypointTravel& t,Port& q){
        t.configure([]{return true;});q.defer_thaw=true;
        check(t.startAt({1000,2000,30},0,false),"owned-cleanup exact travel fixture starts");t.advance(100);t.advance(5200);
        check(t.active()&&t.owned_cleanup_recoverable()&&std::string(t.phase())=="cleanup"&&q.frozen,"freeze timeout retains owned active cleanup");
        check(!t.moved()&&q.calls["SET_ENTITY_COORDS"]==0&&q.freeze_releases==1&&t.freeze_owned()&&t.focus_owned(),"no relocation occurred; first automatic release remains unacknowledged");
        check(!t.unfreeze(6000)&&q.freeze_releases==1,"an in-flight cleanup request cannot be resent through explicit recovery");
        t.advance(7700);t.advance(10200);t.advance(15200);
        check(q.freeze_releases==3&&t.recovery_timed_out()&&t.release_retry_ready(),"automatic release stops after three paced attempts and exposes manual retry");
    };
    {
        Port q;mandy::WaypointTravel t(q);t.configure([]{return true;});q.resident=true;q.defer_thaw=true;
        q.before_call=[&](std::string_view name){if(name=="FREEZE_ENTITY_POSITION"&&q.calls["FREEZE_ENTITY_POSITION"]==3)q.defer_thaw=false;};
        prepare(t,q,0);
        for(unsigned now=700;now<8000&&t.active();now+=500)t.advance(now);
        check(!t.active()&&t.verified()&&!q.frozen&&q.freeze_releases==2,"a dropped first release recovers through one paced retry and normal settled arrival");
        check(t.release_attempts()==2&&!t.freeze_owned()&&!t.focus_owned(),"retry success clears all travel ownership without an extra move");
    }
    {
        Port q;mandy::WaypointTravel t(q);stall_owned_cleanup(t,q);
        for(unsigned now=16000;now<=60000;now+=100)t.advance(now);
        check(q.freeze_releases==3&&t.release_attempts()==3&&t.release_retry_ready()&&t.active(),"exhausted automatic retries never issue a per-frame or unbounded setter loop");
        q.frozen=false;
        check(t.unfreeze(60100)&&q.freeze_releases==3,"late false acknowledgement enters explicit observation without resending a completed release");
        t.advance(60200);t.advance(60450);t.advance(60700);
        check(!t.active()&&t.recovery_confirmed()&&!t.freeze_owned()&&q.calls["CLEAR_FOCUS"]==1,"late acknowledgement drains cleanup through stable reads and focus clears once");
    }
    {
        Port q;mandy::WaypointTravel t(q);t.configure([]{return true;});q.resident=true;q.defer_thaw=true;prepare(t,q,0);land(t,q,200);
        const auto owned=t.subject();q.ped.hi++;t.advance(3700);t.advance(7000);
        check(q.freeze_releases==1&&t.active()&&t.freeze_owned()&&t.subject().hi==owned.hi,"automatic retry cannot release a replacement player or discard the old freeze owner");
        q.ped.hi--;q.defer_thaw=false;t.advance(7100);
        check(q.freeze_releases==2&&!t.active()&&!t.verified()&&!q.frozen,"returning exact owner permits cleanup retry without treating interrupted travel as arrived");
    }
    {
        Port q;mandy::WaypointTravel t(q);stall_owned_cleanup(t,q);check(t.unfreeze(16000),"final acknowledgement race fixture starts");q.frozen=false;
        t.advance(16100);t.advance(16350);
        q.before_call=[&](std::string_view name){if(name=="_IS_ENTITY_FROZEN")q.ped.hi++;};t.advance(16600);
        check(t.active()&&!t.recovery_confirmed()&&t.freeze_owned()&&t.focus_owned(),"a player change inside the final false read cannot falsely discharge old freeze ownership");
    }
    {
        Port q;mandy::WaypointTravel t(q);stall_owned_cleanup(t,q);
        const auto reason=t.pending_reason();
        check(t.unfreeze(16000)&&q.freeze_releases==4,"explicit unfreeze can retry exactly once for same owned cleanup subject");
        check(!t.unfreeze(16001)&&q.freeze_releases==4,"repeated active owned recovery refuses another mutation");
        check(t.freeze_owned()&&t.focus_owned()&&!t.verified(),"explicit request alone never clears ownership or confirms arrival");
        t.advance(16100);q.frozen=false;t.advance(16400);t.advance(16650);
        check(t.active()&&!t.recovery_confirmed()&&t.focus_owned(),"two unfrozen samples do not release focus/ownership");
        t.advance(16900);
        check(!t.active()&&t.recovery_confirmed()&&!t.verified()&&!t.freeze_owned()&&!t.focus_owned(),"three samples spanning500ms confirm physical release without verifying failed teleport");
        check(t.pending_reason()==reason&&q.freeze_releases==4&&q.calls["CLEAR_FOCUS"]==1&&q.calls["SET_ENTITY_COORDS"]==0,"old failure reason retained; no extra move/release; focus clears only after acknowledgement");
        q.defer_thaw=false;q.resident=true;check(t.startAt({30,40,50},17000),"a recovered release permits another ordinary teleport");
        t.advance(17100);t.advance(17200);land(t,q,17200);check(t.verified()&&!q.frozen,"subsequent teleport completes normally after ownership cleanup");
    }
    {
        Port q;mandy::WaypointTravel t(q);stall_owned_cleanup(t,q);const auto owned=t.subject();q.ped.hi++;
        check(!t.unfreeze(16000)&&q.freeze_releases==3&&t.subject().hi==owned.hi&&t.freeze_owned(),"cleanup recovery refuses changed current player without retargeting old ownership");
    }
    {
        Port q;mandy::WaypointTravel t(q);stall_owned_cleanup(t,q);q.exists=false;
        check(!t.unfreeze(16000)&&q.freeze_releases==3&&t.freeze_owned()&&t.focus_owned(),"lost owned subject blocks explicit release and retains cleanup state");
    }
    {
        Port q;mandy::WaypointTravel t(q);stall_owned_cleanup(t,q);q.model++;
        check(!t.unfreeze(16000)&&q.freeze_releases==3&&t.freeze_owned(),"changed owned model refuses explicit retry");
    }
    {
        Port q;mandy::WaypointTravel t(q);stall_owned_cleanup(t,q);const auto before_recovery=q.calls["PLAYER_PED_ID"];
        q.before_call=[&](std::string_view name){if(name=="PLAYER_PED_ID"&&q.calls["PLAYER_PED_ID"]==before_recovery+2)q.ped.hi++;};
        check(!t.unfreeze(16000)&&q.freeze_releases==3&&t.freeze_owned(),"player race before explicit release is caught by second identity read");
    }
    {
        Port q;mandy::WaypointTravel t(q);stall_owned_cleanup(t,q);check(t.unfreeze(16000),"owned recovery timeout fixture starts");
        t.advance(21100);t.advance(23100);t.cancel();t.advance(24100);
        check(t.active()&&t.recovery_timed_out()&&t.freeze_owned()&&t.focus_owned()&&q.freeze_releases==4,"timeout/cancel retain a valid frozen owner without repeated automatic release");
        check(t.unfreeze(24200)&&q.freeze_releases==5,"active timed-out recovery permits one new explicit release instead of permanent latch");
        check(!t.unfreeze(24201)&&q.freeze_releases==5,"new explicit attempt cannot be resent while its acknowledgement is pending");
        q.frozen=false;t.advance(24500);t.advance(24750);t.advance(25000);
        check(!t.active()&&t.recovery_confirmed()&&!t.verified()&&q.freeze_releases==5,"physical acknowledgement safely drains retained ownership after explicit retry");
    }
    {
        Port q;mandy::WaypointTravel t(q);stall_owned_cleanup(t,q);check(t.unfreeze(16000),"recovery current-player drift fixture starts");q.ped.hi++;q.frozen=false;
        t.advance(16100);t.advance(16400);t.advance(16700);
        check(t.active()&&!t.recovery_confirmed()&&t.freeze_owned()&&t.focus_owned()&&q.freeze_releases==4,"unfrozen different player cannot acknowledge old owned cleanup");
    }
    {
        Port lower;lower.position={10,20,80};lower.ground_ready=true;lower.resident=true;
        lower.ground_height=[](mandy::Vec3){return 80.f;};mandy::WaypointTravel search(lower);search.configure([]{return true;});
        check(search.startBelowRoof(lower.position,0,true),"below-roof search starts without movement");
        for(unsigned i=1;i<40&&search.active();++i)search.advance(i*200);
        check(!search.active()&&!search.verified()&&lower.calls["SET_ENTITY_COORDS"]==0,"roof hits cannot masquerade as an interior floor");
        check(!lower.frozen&&lower.calls["CLEAR_FOCUS"]==1,"failed floor search releases only its own focus");
        check(!lower.probes.empty()&&lower.probes.front().z==78,"interior query originates below saved roof instead of two kilometres up");
        lower.ground_height=[](mandy::Vec3){return 12.f;};
        check(search.startBelowRoof({10,20,80},10000,true),"inside floor candidate search restarts");
        search.advance(10200);check(lower.calls["SET_ENTITY_COORDS"]==0,"one lower-floor sample never relocates");
        search.advance(10400);search.advance(10600);land(search,lower,10600);
        check(search.verified()&&!lower.frozen&&lower.position.z==13,"two floor samples use existing collision, thaw and settling lifecycle");
        const auto queries=lower.calls["GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD"];
        check(search.startAt({7,8,100},20000,false),"normal exact travel remains available after experimental floor travel");
        search.advance(20100);search.advance(20200);land(search,lower,20200);
        check(search.verified()&&lower.position.z==100&&lower.calls["GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD"]==queries,"lower search mode never leaks into exact XYZ travel");
    }
    {
        Port street;street.position={10,20,80};street.ground_ready=true;street.resident=true;
        street.ground_height=[](mandy::Vec3 p){return std::hypot(p.x-10,p.y-20)<25?80.f:8.f;};
        mandy::WaypointTravel search(street);search.configure([]{return true;});
        check(search.startBelowRoof(street.position,0,false),"nearby ground search starts");
        for(unsigned i=1;i<200&&search.active();++i)search.advance(i*200);
        check(search.verified()&&std::hypot(street.position.x-10,street.position.y-20)>25&&street.position.z==9,"perimeter search rejects the building roof and finds lower ground farther out");
        check(street.probes.front().z==2000,"outdoor search still tests the highest surface at each perimeter point");
    }
    {
        Port cancelled;cancelled.position={10,20,80};mandy::WaypointTravel search(cancelled);search.configure([]{return true;});
        check(search.startBelowRoof(cancelled.position,0,true),"cancellable floor probe starts");search.cancel();
        check(!search.active()&&!cancelled.frozen&&cancelled.calls["SET_ENTITY_COORDS"]==0&&cancelled.calls["CLEAR_FOCUS"]==1,"cancelled search never freezes or relocates the player");
    }
    std::cout<<checks<<" navigation checks passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
