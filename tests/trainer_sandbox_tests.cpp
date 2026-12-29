#include "../src/trainer/sandbox_native.hpp"
#include <iostream>
#include <map>
#include <stdexcept>
#include <vector>
using namespace mandy;
namespace {
unsigned checks{};
void check(bool yes,const char* why){++checks;if(!yes)throw std::runtime_error(why);}
struct Port:SandboxPort {
    SandboxSubject actor{{1,2},3,4,{10,20,30},false,false,false}, held{{5,6},7,4,{10,24,31},false,false,false};
    SandboxView view{{10,20,31},{0,0,0},50},shown{};
    bool restore_qualified{},qualified{},owner{},cam{},render{},aim{},ack{true},throw_accepted{true},gone{},other_actor{},leased{},target_ok{true},owner_ready{true};
    unsigned owner_prepares{},target_reads{};
    bool prepare_owner()override{++owner_prepares;return owner_ready;}
    Vec3 thrown_velocity{};
    unsigned releases{};
    unsigned freezes{},collisions{},moves{},creates{},destroys{},renders_off{},throws{};
    std::string blocked(bool,bool=false)const override{return qualified?"":"unqualified";}
    std::string cleanup_blocked(bool camera,bool target=false)const override{return restore_qualified?"":blocked(camera,target);}
    std::optional<SandboxSubject> current()override{auto out=actor;if(other_actor)out.entity={9,10};return out;}
    bool read_gap{};
    std::optional<SandboxSubject> inspect(Entity e)override{if((gone||read_gap)&&sandbox_same(e,held.entity))return {};if(sandbox_same(e,actor.entity))return actor;if(sandbox_same(e,held.entity))return held;return {};}
    bool entity_gone(Entity e)override{return gone&&sandbox_same(e,held.entity);}
    std::optional<SandboxSubject> target()override{++target_reads;return aim?std::optional<SandboxSubject>{held}:std::nullopt;}
    bool acquire_target(const SandboxSubject&)override{if(leased)return false;leased=true;return true;}
    bool target_permitted(const SandboxSubject&)override{return leased&&target_ok;}
    void release_manipulation(const SandboxSubject&)override{leased=false;++releases;}
    std::optional<SandboxView> gameplay_view()override{return view;}
    bool owner_tick()override{return owner;}
    SandboxSubject& at(const SandboxSubject& s){return sandbox_same(s.entity,actor.entity)?actor:held;}
    bool freeze(const SandboxSubject& s,bool value)override{++freezes;if(ack)at(s).frozen=value;return true;}
    bool collision(const SandboxSubject& s,bool value)override{++collisions;if(ack)at(s).collision_disabled=!value;return true;}
    bool move(const SandboxSubject& s,Vec3 value)override{++moves;if(ack)at(s).position=value;return true;}
    bool velocity(const SandboxSubject&,Vec3 value)override{check(!held.frozen&&!held.collision_disabled,"throw waits for captured physical state restoration");++throws;thrown_velocity=value;return throw_accepted;}
    bool gameplay_rendering()override{return !render;}
    std::int32_t create_camera()override{++creates;cam=true;return 10;}
    bool camera_exists(std::int32_t)override{return cam;}
    bool camera_rendering(std::int32_t)override{return render;}
    std::optional<SandboxView> camera_view(std::int32_t)override{return shown;}
    bool camera_place(std::int32_t,const SandboxView& value)override{if(ack)shown=value;return true;}
    bool camera_render(std::int32_t,bool value)override{render=value;if(!value)++renders_off;return true;}
    bool camera_destroy(std::int32_t)override{++destroys;if(ack)cam=false;return true;}
};
struct DynamicPort:Port {
    SandboxThrowPreparation preparation{SandboxThrowPreparation::Ready};SandboxSubmission servo_result{SandboxSubmission::Submitted};
    bool servo_fault{};unsigned contacts{},preparations{},servos{},state_releases{};Vec3 last_servo{};
    void power_contact(const SandboxSubject&)override{++contacts;}
    bool dynamic_hold()const override{return true;}
    SandboxThrowPreparation prepare_dynamic_hold(const SandboxSubject&,std::uint64_t)override{++preparations;return preparation;}
    SandboxSubmission servo_velocity(const SandboxSubject&,Vec3 v)override{++servos;last_servo=v;if(servo_fault)throw std::runtime_error("uncertain servo");return servo_result;}
    void release_state(const SandboxSubject&)override{++state_releases;}
};
void fresh_acquisition_distance(){
 DynamicPort p;p.qualified=p.aim=true;SandboxController c(p);check(c.hold_target(0).ok&&c.hold_distance()==4,"first target initializes actual camera distance");c.advance(16);c.pull_near(17);c.release_target(18);c.advance(19);
 p.held.position={10,170,31};check(c.hold_target(20).ok&&c.hold_distance()==150,"new distant target ignores previous pull distance");c.advance(36);check(p.last_servo.y==0&&p.freezes==0&&p.collisions==0,"distant initial hold does not fling or snap target");c.stop(37);c.advance(38);
 p.held.position={10,20.5f,31};check(c.hold_target(39).ok&&std::abs(c.hold_distance()-.5f)<.001f,"very close new target initializes exactly rather than clamping outward");c.advance(55);check(std::abs(p.last_servo.y)<.001f,"neutral distance input never reclamps a close new acquisition");c.stop(56);c.advance(57);
 p.held.position={10,320,31};check(c.hold_target(58).ok&&c.hold_distance()==300,"new acquisition can use the extended reach without pulling to an old distance");c.stop(59);c.advance(60);
 p.held.position={10,300021,31};check(!c.hold_target(61).ok&&!p.leased,"target beyond supported world envelope cannot acquire a clamped unsafe distance");
}
void dynamic_hold_tests(){
    DynamicPort p;p.qualified=p.aim=true;p.owner_ready=false;SandboxController c(p);
    check(c.hold_target(0).ok&&p.owner_prepares==0&&p.freezes==0&&p.collisions==0&&p.moves==0,"dynamic hold acquires no scoped owner, freeze, collision change or coordinate move");
    c.advance(16);check(c.verified()&&p.servos==1&&p.last_servo.x==0&&p.last_servo.y==0&&p.last_servo.z==0,"new acquisition starts at measured rendered-camera distance without snapping toward an old slot");
    check(p.contacts==1,"successful grab attributes one contact");
    p.held.position={10,27,31};c.advance(32);check(p.servos==2&&p.last_servo.y==-24,"next frame uses actual changed position rather than a position acknowledgement/retry");
    check(p.contacts==1,"held servo stream does not repeat contact damage");
    p.view.rotation.z=90;c.advance(48);check(p.last_servo.x<0,"dynamic hold follows fresh displayed camera direction");
    c.release_target(50);c.advance(51);check(!c.active()&&!p.leased&&p.releases==1&&p.state_releases==0&&p.freezes==0&&p.collisions==0&&p.moves==0,"drop releases only dynamic manipulation lease");
    DynamicPort ready;ready.qualified=ready.aim=true;ready.preparation=SandboxThrowPreparation::Pending;SandboxController preparing(ready);
    preparing.hold_target(0);preparing.advance(16);preparing.advance(32);check(!preparing.verified()&&ready.servos==0,"dynamic NPC preparation must become observed-ready before feedback");
    ready.preparation=SandboxThrowPreparation::Ready;preparing.advance(48);check(preparing.verified()&&ready.servos==1,"prepared dynamic NPC starts feedback without frozen pose stepping");
    ready.preparation=SandboxThrowPreparation::Pending;preparing.advance(64);check(!preparing.verified()&&ready.servos==1,"lost ragdoll readiness pauses feedback for a bounded renewed preparation");
    preparing.advance(2064);preparing.advance(2065);check(!preparing.active()&&!ready.leased&&ready.freezes==0,"renewed body preparation cannot hang or retain physical ownership");
    for(bool menu:{false,true}){DynamicPort f;f.qualified=f.aim=true;SandboxController d(f);d.hold_target(0);d.advance(16);const auto calls=f.servos;d.advance(32,{},menu,!menu);check(!d.active()&&!f.leased&&f.servos==calls&&f.freezes==0&&f.collisions==0,"menu/focus handoff stops feedback and relinquishes lease without state setters");}
    for(auto outcome:{SandboxSubmission::Unknown,SandboxSubmission::NotSubmitted}){DynamicPort f;f.qualified=f.aim=true;f.servo_result=outcome;SandboxController d(f);d.hold_target(0);d.advance(16);d.advance(32);d.advance(48);check(!d.active()&&!f.leased&&f.servos==1,"refused or uncertain servo stops and is never automatically resent");}
    DynamicPort f;f.qualified=f.aim=true;f.servo_fault=true;SandboxController d(f);d.hold_target(0);d.advance(16);d.advance(32);check(!d.active()&&!f.leased&&f.servos==1&&f.freezes==0,"servo exception releases identity lease without introducing a freeze-recovery deadlock");
    DynamicPort activating;activating.qualified=activating.aim=true;activating.held.collision_disabled=true;activating.preparation=SandboxThrowPreparation::Pending;
    SandboxController prop(activating);check(prop.hold_target(0).ok,"qualified adapter can prepare an existing disabled prop");prop.advance(16);check(prop.active()&&!prop.verified()&&activating.servos==0,"pending activation never sends velocity");
    activating.held.collision_disabled=false;activating.preparation=SandboxThrowPreparation::Ready;prop.advance(32);check(prop.verified()&&activating.servos==1,"fresh enabled readback gates the first prop servo");prop.release_target(48);prop.advance(49);check(!prop.active()&&activating.collisions==0,"drop does not guess an inverse activation state");
    DynamicPort unchanged;unchanged.qualified=unchanged.aim=true;unchanged.held.collision_disabled=true;SandboxController rejected(unchanged);rejected.hold_target(0);rejected.advance(16);rejected.advance(32);check(!rejected.active()&&unchanged.servos==0,"adapter Ready with still-disabled readback cannot move a prop");
    DynamicPort thrown;thrown.qualified=thrown.aim=true;SandboxController t(thrown);t.hold_target(0);t.advance(16);t.release_target(20,10);t.advance(21);t.advance(200);check(!t.active()&&thrown.throws==1&&thrown.freezes==0&&thrown.collisions==0,"dynamic throw uses existing once-only impulse after bounded body preparation, without physics restoration writes");
}
struct PreparingThrowPort:Port {
    SandboxThrowPreparation preparation{SandboxThrowPreparation::Pending};unsigned preparations{};
    SandboxThrowPreparation prepare_throw(const SandboxSubject&,std::uint64_t)override{
        ++preparations;check(!held.frozen&&!held.collision_disabled,"NPC physics preparation happens only after original physical state is restored");return preparation;
    }
};
void throw_preparation(){
    for(auto outcome:{SandboxThrowPreparation::Ready,SandboxThrowPreparation::Refused,SandboxThrowPreparation::Unknown}){
        PreparingThrowPort p;p.qualified=p.aim=true;SandboxController c(p);c.hold_target(0);c.advance(16);c.release_target(20,10);c.advance(36);
        check(c.active()&&p.throws==0&&p.preparations==1&&!p.held.frozen&&!p.held.collision_disabled,"pending preparation neither throws nor holds a physical freeze");
        p.preparation=outcome;c.advance(136);c.advance(236);
        check(!c.active()&&!p.leased&&p.throws==(outcome==SandboxThrowPreparation::Ready?1u:0u),"ready throws once; refused or uncertain preparation releases without impulse retry");
    }
    PreparingThrowPort p;p.qualified=p.aim=true;SandboxController c(p);c.hold_target(0);c.advance(16);c.release_target(20,10);c.advance(36);c.advance(1236);
    check(!c.active()&&!p.leased&&p.throws==0&&p.preparations==1,"pending NPC preparation expires without repeated task/impulse or stranded ownership");
}
struct KnownRefusalPort:Port {
    unsigned submission_attempts{};
    SandboxSubmission submit_velocity(const SandboxSubject&,Vec3)override{++submission_attempts;return SandboxSubmission::NotSubmitted;}
};
struct UnknownThrowPort:Port {
    unsigned submission_attempts{};
    SandboxSubmission submit_velocity(const SandboxSubject&,Vec3)override{++submission_attempts;throw std::runtime_error("post-entry throw failure");}
};
struct AsyncTargetPort:Port {
    bool pending{true},hit{true},discarded{},handoff_on_hit{};unsigned queries{},cancels{},drains{};
    std::optional<SandboxSubject> target()override{++queries;if(!pending&&hit&&handoff_on_hit)other_actor=true;return pending||!hit?std::nullopt:std::optional{held};}
    bool target_pending()const override{return pending;}
    void cancel_target()override{++cancels;if(pending)discarded=true;pending=false;}
    void poll_target_cleanup()override{if(discarded){++drains;discarded=false;}}
};
struct FaultPort:Port {
    bool move_fault{},read_fault{},current_fault{},switch_during_target{};
    std::optional<SandboxSubject> current()override{if(current_fault)throw std::runtime_error("current read fault");return Port::current();}
    std::optional<SandboxSubject> inspect(Entity e)override{if(read_fault)throw std::runtime_error("readback fault");return Port::inspect(e);}
    std::optional<SandboxSubject> target()override{auto s=Port::target();if(switch_during_target)other_actor=true;return s;}
    bool move(const SandboxSubject&s,Vec3 p)override{if(!move_fault)return Port::move(s,p);++moves;if(ack)at(s).position=p;throw std::runtime_error("coordinate request outcome unknown");}
};
struct Native:NativePort {mutable unsigned calls{};bool available(std::string_view)const override{return true;}Slots call(std::string_view,std::initializer_list<std::uint64_t>)override{++calls;return {};}};
struct CameraNative:Native {
    Vec3 raw{-.7853981633974483f,0,1.5707963267948966f},written{};float written_fov{};
    Slots call(std::string_view name,std::initializer_list<std::uint64_t> arguments)override{
        const std::vector<std::uint64_t>a(arguments);Slots out{};
        if(name=="DOES_CAM_EXIST")out[0]=1;
        if(name=="GET_FINAL_RENDERED_CAM_ROT"||name=="GET_CAM_ROT")std::memcpy(out.data(),&raw,sizeof(raw));
        if(name=="GET_FINAL_RENDERED_CAM_FOV"||name=="GET_CAM_FOV")out[0]=fslot(67.f);
        if(name=="SET_CAM_ROT"){check(a.size()==5&&a[3]==2&&a[4]==0,"rotation conversion preserves native cells/order");written={float_value(a[1]),float_value(a[1]>>32),float_value(a[2])};}
        if(name=="SET_CAM_FOV")written_fov=float_value(a[1]);
        return out;
    }
};
unsigned enters{},leaves{},entered_program{};bool inside_context{},context_not_ready{};
struct WorldNative:NativePort {
    bool missing_no_offset{};std::vector<std::uint64_t> move_cells;
    Entity player{10,11},object{20,21},occupied{};
    unsigned kind{1},writes{},uid{42},context_uid{42},program{0x10203040u};bool spoof_program{};bool network{},mission{},player_npc{},npc_seated{},frozen{},collision{};
    std::map<std::string,unsigned> reads;
    bool available(std::string_view name)const override{return !missing_no_offset||name!="SET_ENTITY_COORDS_NO_OFFSET";}
    Slots call(std::string_view name,std::initializer_list<std::uint64_t> args)override {
        ++reads[std::string(name)];Slots out{};const auto a=std::vector<std::uint64_t>(args);
        const bool actor=a.size()>=2&&a[0]==player.lo&&a[1]==player.hi;
        if(name=="GET_ID_OF_THIS_THREAD")out[0]=inside_context?context_uid:uid;
        else if(name=="GET_HASH_OF_THIS_SCRIPT_NAME"){if(!inside_context)throw std::runtime_error("unsafe unscoped VM-frame hash getter");out[0]=spoof_program?0x77777777u:entered_program;}
        else if(name=="PLAYER_PED_ID")std::memcpy(out.data(),&player,sizeof(player));
        else if(name=="GET_PLAYER_TARGET_ENTITY"){std::memcpy(reinterpret_cast<void*>(a[1]),&object,sizeof(object));out[0]=1;}
        else if(name=="DOES_ENTITY_EXIST")out[0]=1;
        else if(name=="GET_ENTITY_MODEL")out[0]=actor?100:200;
        else if(name=="GET_ENTITY_COORDS"){const Vec3 v=actor?Vec3{1,2,3}:Vec3{1,5,3};std::memcpy(out.data(),&v,sizeof(v));}
        else if(name=="_IS_ENTITY_FROZEN")out[0]=actor?0:frozen;
        else if(name=="GET_ENTITY_COLLISION_DISABLED")out[0]=actor?0:collision;
        else if(name=="IS_ENTITY_A_PED")out[0]=kind==2;
        else if(name=="IS_ENTITY_A_VEHICLE")out[0]=kind==1;
        else if(name=="IS_ENTITY_AN_OBJECT")out[0]=kind==0;
        else if(name=="IS_PED_A_PLAYER")out[0]=player_npc;
        else if(name=="NETWORK_GET_ENTITY_IS_NETWORKED")out[0]=network;
        else if(name=="IS_ENTITY_A_MISSION_ENTITY")out[0]=mission;
        else if(name=="GET_VEHICLE_PED_IS_USING"){
            if(actor)std::memcpy(out.data(),&occupied,sizeof(occupied));
            else if(npc_seated)std::memcpy(out.data(),&object,sizeof(object));
        }else if(name=="FREEZE_ENTITY_POSITION"){++writes;frozen=a[2]!=0;}
        else if(name=="SET_ENTITY_COLLISION"){check(a.size()==5&&a[3]==1&&a[4]==0,"both collision directions retain existing physics body and exact fifth cell");++writes;collision=a[2]==0;}
        else if(name=="SET_ENTITY_COORDS_NO_OFFSET"){++writes;move_cells=a;}
        else if(name=="DOES_ENTITY_HAVE_PHYSICS")out[0]=1;
        else if(name=="ACTIVATE_PHYSICS"||name=="APPLY_FORCE_TO_ENTITY_CENTER_OF_MASS"||name=="SET_ENTITY_COORDS")++writes;
        return out;
    }
};
int enter_context(std::uint32_t program){if(context_not_ready)return -2;++enters;entered_program=program;if(program!=0x10203040u)return -2;inside_context=true;return 0;}int leave_context(){++leaves;inside_context=false;return 0;}
unsigned owner_requests{};int unblocked(){return 0;} int owner_ok(){++owner_requests;return 0;}
}
int main(){try{fresh_acquisition_distance();dynamic_hold_tests();
    {
        using H=SandboxHotkeys;
        constexpr auto chord=H::PadLB|H::PadB;
        for(auto first:{H::PadB,H::PadLB,0u})for(auto last:{H::PadB,H::PadLB,0u}){
            H r;r.set_armed(true);r.lightning_enabled(true);
            check(r.gamepad(0,first)==first&&r.armed()&&r.take()==H::None,"either first edge is owned without holstering");
            check(r.gamepad(0,chord)==chord&&r.take()==H::Lightning&&r.armed(),"LB+B fires only lightning");
            check(r.lightning_chord_active()&&r.gamepad(0,chord)==chord&&r.take()==H::None&&r.distance_axis()==0,"held strike never repeats or adjusts distance");
            check(r.gamepad(0,last)==last&&r.take()==H::None&&r.armed()&&r.distance_axis()==0,"release either edge without holstering or adjusting distance");
            r.gamepad(0,0);check(!r.lightning_chord_active()&&r.take()==H::None&&r.armed(),"complete release retains powers");
        }
        H r;r.set_armed(true);r.lightning_enabled(true);
        r.gamepad(0,H::PadB);r.gamepad(1,H::PadLB);check(r.take()==H::None,"separate devices cannot create a strike");
        r.gamepad(0,0);check(r.take()==H::Disarm&&!r.armed(),"solo B holsters on release");
        r.gamepad(1,0);r.set_armed(true);r.gamepad(0,H::PadB);r.configure(true,false);r.configure(true,true);r.gamepad(0,0);
        check(r.armed()&&r.take()==H::None,"menu interruption cancels a pending B tap");
        r.gamepad(0,chord|H::PadX);r.gamepad(0,0);check(r.armed()&&r.take()==H::None,"ambiguous buttons do not chain another power");
    }
    check(power_dispatch_delay(true,true,true,false,false)==0,"qualified physical gameplay has no artificial delay");
    for(unsigned missing=0;missing<5;++missing)check(power_dispatch_delay(missing!=0,missing!=1,missing!=2,missing==3,missing==4)==250,"API, focus, input and menu paths preserve release barrier");
    {
        DynamicPort p;p.qualified=p.aim=true;SandboxController c(p,250);
        {SandboxController::HoldDispatchDelay immediate(c,0);check(c.hold_target(100).ok&&!c.start_pending()&&p.leased,"one physical hold can start immediately through shared dispatch");}
        c.advance(100);c.stop(101);c.advance(116);
        check(c.hold_target(200).ok&&c.start_pending(),"next ordinary/F4 hold retains configured250ms after scoped dispatch");c.stop(201);c.advance(216);
        {SandboxController::HoldDispatchDelay immediate(c,0);check(c.set_noclip(true,300).ok&&c.start_pending(),"physical hold scope cannot remove no-clip release barrier");}c.advance(549);check(p.freezes==0,"no-clip still does not mutate before its barrier");c.stop(550);c.advance(566);
        check(c.hold_target(600,0).ok&&!c.start_pending(),"explicit delay is captured for that hold request only");c.stop(601);c.advance(616);
        try{SandboxController::HoldDispatchDelay immediate(c,0);throw std::runtime_error("admission failed");}catch(const std::runtime_error&){}
        check(c.hold_target(700).ok&&c.start_pending(),"failed dispatch scope cannot leak immediate admission into the next request");c.stop(701);c.advance(716);
    }
    {
        const SandboxSubject actor{{1,2},3,4,{1,2,3},false,false,false};
        auto poll=[&](ReticleChainIntent& q,std::uint64_t now,bool active,bool normal,bool verified,bool owned,bool released,std::optional<SandboxSubject> current=std::nullopt){return q.poll(now,current?current:std::optional<SandboxSubject>{actor},true,active,normal,verified,owned,released);};
        ReticleChainIntent q;check(!q.request(actor,0,false)&&!q.pending(),"uncertain/nonordinary travel cannot queue a chain");
        check(q.request(actor,1,true)&&q.request(actor,2,true)&&q.pending(),"repeated normal requests replace one latest intent");
        check(!poll(q,3,true,true,false,true,true)&&q.pending(),"chain never starts during prior normal travel");
        check(!poll(q,4,false,false,true,true,true)&&q.pending(),"chain waits for owned streaming/freeze release");
        check(!poll(q,5,false,false,true,false,false)&&q.pending(),"chain waits for actual physical key/chord release");
        check(poll(q,6,false,false,true,false,true)&&!q.pending()&&!poll(q,7,false,false,true,false,true),"released verified arrival consumes once and only once");
        q.request(actor,10,true);check(!poll(q,11,true,false,false,true,true)&&!q.pending(),"transition to uncertain cleanup cancels instead of chaining");
        q.request(actor,20,true);check(!poll(q,21,false,false,false,false,true)&&!q.pending(),"failed/unverified prior travel discards chain");
        for(unsigned part=0;part<4;++part){q.request(actor,30,true);auto changed=actor;if(part==0)++changed.entity.lo;else if(part==1)++changed.entity.hi;else if(part==2)++changed.model;else ++changed.process;check(!poll(q,31,false,false,true,false,true,changed)&&!q.pending(),"actor/model/process handoff cancels queued aim");}
        q.request(actor,40,true);check(!q.poll(41,actor,false,true,true,false,true,true)&&!q.pending(),"menu/focus/disarm ownership loss cancels chain");
        q.request(actor,50,true);check(!poll(q,20050,false,false,true,false,true)&&!q.pending(),"bounded queued intent cannot execute after deadline");
    }

    static_assert(SandboxHotkeys::ReticleTeleport==7&&SandboxHotkeys::ForceSlam==8,"append commands without changing existing IDs");
    for(const auto first:{SandboxHotkeys::PadRB,SandboxHotkeys::PadX}){
        SandboxHotkeys r;r.set_armed(true);SandboxHotkeys::PadButtons raw{};raw[0]=first;r.pads(raw);raw[0]|=SandboxHotkeys::PadRB|SandboxHotkeys::PadX;auto masks=r.pads(raw);
        check(r.take()==SandboxHotkeys::ForceSlam&&masks[0]==raw[0],"RB+X both orders route one owned slam over this pad's unconsumed throw");
        r.pads(raw);check(r.take()==SandboxHotkeys::None,"held slam cannot repeat");
        raw[0]=SandboxHotkeys::PadX;r.pads(raw);raw[0]|=SandboxHotkeys::PadRB;r.pads(raw);check(r.take()==SandboxHotkeys::None,"both slam buttons must release before accepting another chord");
        raw[0]=SandboxHotkeys::PadRB;r.pads(raw);raw[0]|=SandboxHotkeys::PadX;r.pads(raw);check(r.take()==SandboxHotkeys::None,"latched slam suppresses fallback throw when X is repressed with RB still held");
        raw={};r.pads(raw);raw[0]=SandboxHotkeys::PadRB|SandboxHotkeys::PadX;r.pads(raw);check(r.take()==SandboxHotkeys::ForceSlam,"full release rearms slam");
    }
    for(const bool keyboard:{false,true}){
        SandboxHotkeys r;r.set_armed(true);SandboxHotkeys::PadButtons raw{};
        if(keyboard)r.keyboard(SandboxHotkeys::throw_key,true);else{raw[1]=SandboxHotkeys::PadX;r.pads(raw);}
        raw[0]=SandboxHotkeys::PadRB|SandboxHotkeys::PadX;r.pads(raw);check(r.take()==SandboxHotkeys::Throw,"slam never upgrades a different pad or keyboard's queued throw");
        r.pads(raw);check(r.take()==SandboxHotkeys::ForceSlam,"busy slam latches only after queue acceptance");r.pads(raw);check(r.take()==SandboxHotkeys::None,"accepted busy slam remains edge triggered");
    }
    {
        SandboxHotkeys r;r.set_armed(true);SandboxHotkeys::PadButtons raw{};raw[0]=SandboxHotkeys::PadRB;raw[1]=SandboxHotkeys::PadX;r.pads(raw);check(r.take()==SandboxHotkeys::Throw,"different pads cannot form a slam chord");
        raw={};r.pads(raw);raw[0]=SandboxHotkeys::PadRB|SandboxHotkeys::PadX;r.pads(raw,false);check(r.take(false)==SandboxHotkeys::None,"menu drains queued slam");r.configure(true,true);r.pads(raw);check(r.take()==SandboxHotkeys::None,"held slam through focus quarantine cannot execute");
        raw={};r.pads(raw);raw[0]=SandboxHotkeys::PadRB|SandboxHotkeys::PadX;r.pads(raw);check(r.take()==SandboxHotkeys::ForceSlam,"fresh slam after release leaves quarantine");
        raw={};r.pads(raw);raw[0]=SandboxHotkeys::PadLB|SandboxHotkeys::PadY;r.pads(raw);check(r.take()==SandboxHotkeys::ReticleTeleport,"slam addition preserves teleport chord");
        raw={};r.pads(raw);raw[0]=SandboxHotkeys::PadLB|SandboxHotkeys::PadRB;r.pads(raw);check(r.take()==SandboxHotkeys::Dash,"slam addition preserves dash chord");
    }

    {
        SandboxHotkeys blast;
        check(!blast.keyboard('B',true),"B passes through when unequipped");blast.keyboard('B',false);blast.set_armed(true);
        check(blast.keyboard('B',true)&&blast.take()==SandboxHotkeys::ForcePush,"keyboard B invokes force blast");
        blast.keyboard('B',true);check(blast.take()==SandboxHotkeys::None,"held B cannot retrigger");
        blast.keyboard('B',false);
        check(!blast.keyboard('Q',true)&&blast.keyboard('B',true)&&blast.take()==SandboxHotkeys::ForceSlam,"Q+B only slams and Q stays available to the runtime");
        blast.keyboard('B',true);blast.keyboard('Q',false);check(blast.take()==SandboxHotkeys::None,"held B cannot leak a second power on Q release");
        blast.keyboard('B',false);
        blast.keyboard('Q',true);blast.set_armed(false);blast.set_armed(true);
        check(blast.keyboard('B',true)&&blast.take()==SandboxHotkeys::ForcePush,"old modifier cannot cross an equip boundary");
        blast.keyboard('Q',false);blast.keyboard('B',false);auto bindings=KeyboardBindings::defaults();
        bindings.keys[static_cast<unsigned>(KeyboardAction::Grab)]='B';blast.set_keyboard_bindings(bindings);
        check(blast.keyboard('B',true)&&blast.take()==SandboxHotkeys::HoldRelease,"explicit bindings win over B");
        blast.keyboard('B',false);bindings=KeyboardBindings::defaults();bindings.keys[static_cast<unsigned>(KeyboardAction::Push)]='Z';blast.set_keyboard_bindings(bindings);
        check(!blast.keyboard('B',true)&&blast.take()==SandboxHotkeys::None,"remapped push respects user choice");
        SandboxHotkeys keys;check(!keys.keyboard(0x7a,true)&&keys.take()==SandboxHotkeys::None,"F11 passes through with powers holstered");keys.keyboard(0x7a,false);keys.set_armed(true);
        check(keys.keyboard(0x7a,true)&&keys.take()==SandboxHotkeys::ReticleTeleport,"F11 emits the equipped reticle action");keys.keyboard(0x7a,true);check(keys.take()==SandboxHotkeys::None,"held F11 cannot replay teleport");keys.keyboard(0x7a,false);
        SandboxHotkeys pad;pad.set_armed(true);SandboxHotkeys::PadButtons raw{};raw[0]=SandboxHotkeys::PadLB|SandboxHotkeys::PadY;const auto mask=pad.pads(raw);check(mask[0]==raw[0]&&pad.take()==SandboxHotkeys::ReticleTeleport,"LB plus Y is owned and routed to teleport before pull");pad.pads(raw);check(pad.take()==SandboxHotkeys::None,"held controller teleport chord cannot repeat");
    }
    for(const auto first:{SandboxHotkeys::PadLB,SandboxHotkeys::PadY}){
        SandboxHotkeys router;router.set_armed(true);SandboxHotkeys::PadButtons raw{};
        raw[0]=first;router.pads(raw);raw[0]|=SandboxHotkeys::PadLB|SandboxHotkeys::PadY;router.pads(raw);
        check(router.take()==SandboxHotkeys::ReticleTeleport,"either staggered chord order selects teleport over its own queued pull");
        router.pads(raw);check(router.take()==SandboxHotkeys::None,"staggered held chord cannot duplicate teleport");
        raw={};router.pads(raw);raw[0]=SandboxHotkeys::PadLB|SandboxHotkeys::PadY;router.pads(raw);
        check(router.take()==SandboxHotkeys::ReticleTeleport,"release allows a fresh intentional teleport chord");
    }
    {
        SandboxHotkeys router;router.set_armed(true);SandboxHotkeys::PadButtons raw{};raw[0]=SandboxHotkeys::PadY;router.pads(raw);
        check(router.take()==SandboxHotkeys::HoldRelease,"standalone grab can be consumed before its modifier arrives");
        raw[0]|=SandboxHotkeys::PadLB;router.pads(raw);check(router.take()==SandboxHotkeys::ReticleTeleport,"adding LB after consuming pull still queues one teleport");
        router.pads(raw);check(router.take()==SandboxHotkeys::None,"already-consumed pull cannot cause a repeated chord");
    }
    for(const bool keyboard_throw:{false,true}){
        SandboxHotkeys router;router.set_armed(true);SandboxHotkeys::PadButtons raw{};
        if(keyboard_throw)router.keyboard(SandboxHotkeys::throw_key,true);else{raw[0]=SandboxHotkeys::PadX;router.pads(raw);}
        raw[0]=SandboxHotkeys::PadLB|SandboxHotkeys::PadY;router.pads(raw);
        check(router.take()==SandboxHotkeys::Throw,"completed teleport chord never overwrites an unrelated queued blast or throw");
        router.pads(raw);check(router.take()==SandboxHotkeys::ReticleTeleport,"rejected chord remains unlatched until its queue entry is accepted");
        router.pads(raw);check(router.take()==SandboxHotkeys::None,"accepted deferred chord latches once");
    }
    {
        SandboxHotkeys router;router.set_armed(true);SandboxHotkeys::PadButtons raw{};raw[1]=SandboxHotkeys::PadY;router.pads(raw);
        raw[0]=SandboxHotkeys::PadLB|SandboxHotkeys::PadY;router.pads(raw);check(router.take()==SandboxHotkeys::HoldRelease,"chord cannot replace a different pad's queued grab");
        router.pads(raw);check(router.take()==SandboxHotkeys::ReticleTeleport,"independent pad chord may queue after the previous action is consumed");
        router.clear();raw={};router.pads(raw);router.set_armed(true);router.keyboard('N',true);raw[0]=SandboxHotkeys::PadLB|SandboxHotkeys::PadY;router.pads(raw);check(router.take()==SandboxHotkeys::PullNear,"chord cannot replace an independent keyboard pull alias");
    }
    {
        SandboxHotkeys router;router.set_armed(true);SandboxHotkeys::PadButtons raw{};raw[0]=SandboxHotkeys::PadLB|SandboxHotkeys::PadY;
        router.pads(raw,false);check(router.take(false)==SandboxHotkeys::None,"menu ownership drains an entire pending chord");router.configure(true,true);
        router.pads(raw);check(router.take()==SandboxHotkeys::None,"held chord through menu or focus quarantine cannot replay");
        raw={};router.pads(raw);raw[0]=SandboxHotkeys::PadLB|SandboxHotkeys::PadY;router.pads(raw);check(router.take()==SandboxHotkeys::ReticleTeleport,"release clears chord quarantine for a new press");
    }
    for(const auto mode:{SandboxController::Mode::Noclip,SandboxController::Mode::FreeCamera,SandboxController::Mode::Telekinesis}){
        Port p;p.qualified=p.aim=p.owner=true;SandboxController c(p,250);
        const auto begin=mode==SandboxController::Mode::Noclip?c.set_noclip(true,0):mode==SandboxController::Mode::FreeCamera?c.set_free_camera(true,0):c.hold_target(0);
        check(begin.ok&&c.start_pending(),"configured start queues even with ready owner and synchronous aim");
        c.advance(0);c.advance(249);
        check(p.owner_prepares==0&&p.target_reads==0&&p.freezes==0&&p.collisions==0&&p.creates==0&&!p.leased,"before250ms no owner/target/physical/camera acquisition can bypass the barrier");
        c.advance(250);check(p.freezes==1&&p.collisions==(mode==SandboxController::Mode::FreeCamera?0u:1u),"the first allowed tick after the barrier acquires physical state exactly once");
        c.stop(251);c.advance(266);check(!c.active()&&!p.actor.frozen&&!p.held.frozen&&!p.leased,"deferred starts retain ordinary captured-state cleanup");
        Port cancelled;cancelled.qualified=cancelled.aim=cancelled.owner=true;SandboxController d(cancelled,250);
        if(mode==SandboxController::Mode::Noclip)d.set_noclip(true,0);else if(mode==SandboxController::Mode::FreeCamera)d.set_free_camera(true,0);else d.hold_target(0);
        d.stop(100);d.advance(250);
        check(!d.active()&&cancelled.freezes==0&&cancelled.collisions==0&&cancelled.creates==0&&cancelled.target_reads==0,"cancelling inside the barrier never starts a delayed acquisition");
    }
    {
        Port p;p.qualified=p.aim=true;SandboxController c(p,250);c.hold_target(0);c.advance(100,{},true);c.advance(250);
        check(!c.active()&&p.target_reads==0&&p.freezes==0,"opening a menu during the barrier cancels before even a synchronous target query");
    }
    {
        Port p;p.qualified=p.aim=true;SandboxController c(p);c.hold_target(0);c.advance(16);
        c.stop(32,"Powers disarmed by user");c.advance(48);
        check(!c.active()&&c.stop_reason()=="Powers disarmed by user","external stop reason survives successful cleanup");
        c.hold_target(64);check(c.stop_reason().empty(),"a new intent clears the prior release cause");c.stop(80);c.advance(96);
    }
    for(const bool lost_collision:{false,true}){
        Port p;p.qualified=p.aim=true;SandboxController c(p);check(c.hold_target(0).ok,"physical-loss fixture acquires once");
        c.advance(16);check(c.verified(),"physical-loss fixture first confirms the held state");
        const auto moves=p.moves,freezes=p.freezes,collisions=p.collisions;
        if(lost_collision)p.held.collision_disabled=false;else p.held.frozen=false;
        c.advance(32);check(c.cleanup_pending()&&!c.verified()&&p.moves==moves,"external physical-state loss stops movement instead of silently remaining active");
        check(c.stop_reason().find("physical state changed")!=std::string::npos,"first physical-loss reason is retained separately from cleanup status");
        check(p.freezes==freezes&&p.collisions==collisions,"physical-state loss never reacquires a freeze or collision tag");
        c.advance(48);check(!c.active()&&!p.leased&&!p.held.frozen&&!p.held.collision_disabled,"physical-state loss restores captured state and releases the exact lease");
    }
    {
        Port p;p.qualified=p.aim=true;p.owner_ready=false;SandboxController c(p);
        check(c.hold_target(0).ok&&c.start_pending()&&c.mode()==SandboxController::Mode::Telekinesis,"missing owner queues one bounded start");
        check(p.freezes==0&&p.collisions==0&&!p.leased&&p.target_reads==0,"pending start does not capture target or acquire physical state");
        check(!c.hold_target(4000).ok,"a second start cannot reset original pending deadline");c.advance(4900);c.advance(5000);
        check(!c.active()&&p.freezes==0&&p.target_reads==0,"owner timeout clears pending intent without mutation");
    }
    {
        Port p;p.qualified=p.aim=true;p.owner_ready=false;SandboxController c(p);c.hold_target(0);c.advance(1);p.owner_ready=true;c.advance(2);
        check(!c.start_pending()&&c.active()&&p.leased&&p.target_reads==1&&p.freezes==1,"extra owner callback starts once without polling throttle or recapturing target early");c.advance(3);
        check(p.freezes==1&&p.target_reads==1,"actual start is not resubmitted by later ticks");
    }
    {
        Port p;p.qualified=true;p.owner_ready=false;SandboxController c(p);c.set_noclip(true,0);c.set_noclip(false,1);
        check(!c.active()&&p.freezes==0,"turning pending mode off cancels without cleanup writes");
        c.set_noclip(true,2);c.advance(3,{},false,true);check(!c.active()&&p.freezes==0,"focus loss cancels pending mode without mutation");
        c.set_noclip(true,4);p.actor.model++;c.advance(5);check(!c.active()&&p.freezes==0,"actor handoff cancels pending owner wait");
    }
    {
        WorldNative native;native.uid=0;HostApi api{};api.major=1;api.size=sizeof(api);api.is_blocked=unblocked;api.script_owner_tick=owner_ok;
        SandboxQualification q{1,true,true,true,true,true,true,true,true,true,true,true};NativeSandboxPort adapter(native,&api,[&]{return q;},{},[](std::uint32_t uid)->std::optional<std::uint32_t>{return uid==7?std::optional<std::uint32_t>{0x10203040}:std::nullopt;});
        const auto before=owner_requests;check(!adapter.prepare_owner()&&owner_requests==before+1&&native.reads["GET_HASH_OF_THIS_SCRIPT_NAME"]==0,"UID zero requests owner callback without unsafe script-name getter");
        native.uid=7;check(adapter.prepare_owner()&&native.reads["GET_HASH_OF_THIS_SCRIPT_NAME"]==0,"qualified safe owner-map entry admits pending start");
    }
    {
        CameraNative native;HostApi api{};api.major=1;api.size=sizeof(api);api.is_blocked=unblocked;api.script_owner_tick=owner_ok;
        SandboxQualification q{1,true,true,true,true,true,true,true,false,true};q.rendered_view=q.physics_impulse=true;NativeSandboxPort adapter(native,&api,[&]{return q;});
        const auto gameplay=adapter.gameplay_view();check(gameplay&&std::abs(gameplay->rotation.z-90.f)<.0001f&&std::abs(gameplay->rotation.x+45.f)<.0001f,"actual native radians map to internal yaw/pitch degrees");
        const auto scripted=adapter.camera_view(1);check(scripted&&std::abs(scripted->rotation.z-90.f)<.0001f,"script camera getter uses same radians boundary");
        check(gameplay->fov==67.f&&scripted->fov==67.f,"rotation conversion leaves FOV units untouched");
        const auto forward=sandbox_forward({0,0,gameplay->rotation.z});check(std::abs(forward.x+1.f)<.0001f&&std::abs(forward.y)<.0001f,"ninety-degree yaw points west instead of almost north");
        const auto pitch=sandbox_forward({90,0,0});check(std::abs(pitch.z-1.f)<.0001f&&std::abs(pitch.y)<.0001f,"ninety-degree pitch points upward");
        check(adapter.camera_place(1,{{1,2,3},{45,0,90},67}),"internal-degree camera pose is accepted");
        check(std::abs(native.written.x-.7853981633974483f)<.0001f&&std::abs(native.written.z-1.5707963267948966f)<.0001f&&native.written_fov==67.f,"camera setter receives radians while FOV remains untouched");
    }
    {
        AsyncTargetPort p;p.qualified=true;SandboxController c(p);
        check(c.hold_target(0).ok&&c.target_waiting()&&c.start_pending(),"one grab waits for the original asynchronous aim query");
        check(!c.held_subject()&&p.freezes==0&&p.collisions==0&&!p.leased&&p.queries==1,"pending ray owns no physical entity or target lease");
        c.advance(500);check(p.queries==2&&p.owner_prepares==1,"pending ray polls one intent without reacquiring script owner");
        check(!c.hold_target(1000).ok,"repeated grab cannot restart an outstanding aim deadline");
        p.pending=false;c.advance(1500);check(!c.start_pending()&&p.leased&&p.freezes==1&&p.queries==3,"ready hit is consumed once without a second target query");
        c.advance(1516);c.release_target(1600);c.advance(1616);check(!c.active()&&!p.leased,"async target shares normal release cleanup");
    }
    {
        AsyncTargetPort p;p.qualified=true;SandboxController c(p);c.hold_target(0);const auto queries=p.queries;
        c.advance(16,{},true);check(!c.active()&&p.queries==queries&&p.freezes==0&&p.collisions==0&&p.cancels==1,"menu cancels pending ray before any target poll or acquisition");
        p.pending=false;c.advance(32);check(!c.active()&&p.freezes==0,"late cancelled ray cannot acquire after menu closes");
    }
    {
        AsyncTargetPort p;p.qualified=true;SandboxController c(p);c.hold_target(0);p.pending=false;p.owner_ready=false;c.advance(16);
        c.advance(32,{},true);p.owner_ready=true;c.advance(48);check(!c.active()&&!p.leased&&p.freezes==0,"menu discards cached hit before an owner callback can freeze it");
    }
    {
        FaultPort p;p.qualified=p.aim=true;p.switch_during_target=true;SandboxController c(p);
        check(!c.hold_target(0).ok&&p.freezes==0&&p.collisions==0&&!p.leased,"synchronous target callback handoff is rechecked before physical acquisition");
    }
    {
        FaultPort p;p.qualified=p.aim=true;SandboxController c(p);c.hold_target(0);c.hold_distance(8);p.move_fault=true;p.ack=false;
        c.advance(116);const auto moves=p.moves;c.advance(216);c.advance(316);
        check(moves==1&&p.moves==1&&c.active(),"post-entry coordinate exception retains one pending request without resending");
        c.advance(2200);p.ack=true;c.advance(2300);check(!c.active()&&!p.leased&&!p.held.frozen&&!p.held.collision_disabled&&p.moves==1,"unobserved uncertain move times out into exact captured cleanup");
    }
    {
        FaultPort p;p.qualified=p.aim=true;SandboxController c(p);c.hold_target(0);c.hold_distance(8);p.move_fault=true;c.advance(16);const auto moved=p.moves;
        c.advance(116);check(p.moves==moved&&c.verified(),"independent readback reconciles an uncertain coordinate that did apply");
        c.advance(216,{},true);check(!c.active()&&!p.leased,"menu cleanup remains available after reconciled request");
    }
    {
        FaultPort p;p.qualified=p.aim=true;SandboxController c(p);c.hold_target(0);c.advance(16);p.read_fault=true;c.advance(32);
        check(c.cleanup_pending()&&c.active(),"active readback fault enters owned cleanup without dropping the lease");
        c.advance(6000,{},true);check(c.cleanup_pending(),"repeated menu/read faults cannot reset cleanup deadline or erase recovery");
        p.read_fault=false;c.advance(6100);check(!c.active()&&!p.leased&&!p.held.frozen&&!p.held.collision_disabled,"restored qualification finishes the original cleanup exactly");
    }
    {
        FaultPort p;p.qualified=p.aim=true;SandboxController c(p);c.hold_target(0);c.advance(16);p.current_fault=true;
        check(!c.release_target(32,20).ok&&c.cleanup_pending()&&p.throws==0,"throw preflight exception aborts velocity and begins cleanup");
        p.current_fault=false;c.advance(48);check(!c.active()&&!p.leased&&p.throws==0,"failed throw never becomes a delayed throw");
    }
    {
        Port p;p.qualified=true;p.owner=true;SandboxController c(p);c.set_free_camera(true,0);c.advance(16);c.advance(32);
        c.advance(48,{},true);check(!c.active()&&!p.cam&&!p.actor.frozen&&p.destroys==1,"menu exits the owned free camera and restores the player");
        SandboxInput held;held.forward=1;c.advance(64,held);check(!c.active()&&p.moves==0&&p.creates==1,"held movement input after close cannot restart a stopped mode");
    }
    {
        AsyncTargetPort p;p.qualified=true;SandboxController c(p);c.hold_target(0);p.pending=false;p.owner_ready=false;c.advance(100);
        check(c.target_waiting()&&p.queries==2&&p.freezes==0&&!p.leased,"completed ray waits for valid owner without acquiring or freezing its hit");
        c.advance(500);check(p.queries==2&&p.freezes==0,"cached completed hit is not queried or reissued while owner is missing");
        p.owner_ready=true;c.advance(1500);
        check(!c.start_pending()&&p.queries==2&&p.freezes==1&&p.leased&&c.held_subject()&&sandbox_same(c.held_subject()->entity,p.held.entity),"next valid owner acquires the same cached entity exactly once");
        c.advance(1516);c.release_target(1600);c.advance(1616);
    }
    {
        AsyncTargetPort p;p.qualified=true;SandboxController c(p);c.hold_target(0);p.pending=false;p.owner_ready=false;c.advance(1500);c.advance(2000);
        check(!c.active()&&p.queries==2&&p.freezes==0&&!p.leased&&p.cancels==1,"cached-hit owner wait retains the original ray deadline instead of resetting it");
    }
    {
        AsyncTargetPort p;p.qualified=true;SandboxController c(p);c.hold_target(0);p.pending=false;p.owner_ready=false;c.advance(100);++p.held.model;p.owner_ready=true;c.advance(200);
        check(!c.active()&&p.freezes==0&&!p.leased&&p.queries==2,"cached hit identity is revalidated before acquisition on the owner callback");
    }
    {
        AsyncTargetPort p;p.qualified=true;SandboxController c(p);c.hold_target(0);c.advance(1999);c.advance(2000);
        check(!c.active()&&p.cancels==1&&p.freezes==0&&p.queries==2,"aim timeout keeps its original two-second budget and cancels without acquisition");
        c.advance(2100);check(p.drains==1&&p.queries==2,"cancelled ray can drain while controller is off without starting another query");
    }
    {
        AsyncTargetPort p;p.qualified=true;SandboxController c(p);c.hold_target(0);p.pending=false;p.hit=false;c.advance(1);c.advance(2);
        check(!c.active()&&p.queries==2&&p.cancels==1&&p.freezes==0,"completed miss terminates instead of launching another ray");
    }
    {
        AsyncTargetPort p;p.qualified=true;SandboxController c(p);c.hold_target(0);p.other_actor=true;c.advance(1);
        check(!c.active()&&p.cancels==1&&p.freezes==0&&p.queries==1,"actor handoff cancels the original ray before polling or acquisition");
        p.other_actor=false;p.pending=true;c.hold_target(2);c.advance(3,{},false,true);
        check(!c.active()&&p.cancels==2&&p.freezes==0,"focus loss cancels pending aim without physical mutation");
    }
    {
        AsyncTargetPort p;p.qualified=true;SandboxController c(p);c.hold_target(0);p.pending=false;p.handoff_on_hit=true;c.advance(1);
        check(!c.active()&&p.freezes==0&&!p.leased&&p.cancels==1,"actor change inside target-completion callback is rechecked before capture");
    }
    {
        Port p;p.qualified=p.aim=true;SandboxController c(p);
        check(c.hold_distance()==8.f&&!c.nearer(0).ok&&!c.pull_near(0).ok,"distance controls require a prepared held target");
        c.hold_target(1);c.advance(17);const auto actor_before=p.actor.position;
        check(c.held_subject()&&sandbox_same(c.held_subject()->entity,p.held.entity),"held subject exposes captured identity without another read");
        SandboxInput controls;controls.distance=1;controls.forward=1;controls.right=1;controls.up=1;c.advance(117,controls);
        check(std::abs(c.hold_distance()-5.2f)<.001f&&std::abs(p.held.position.y-25.2f)<.001f&&p.held.position.x==10&&p.held.position.z==31,"distance axis moves only held target along the camera ray and ignores player movement axes");
        check(sandbox_distance(actor_before,p.actor.position)==0,"telekinesis controller does not reposition the player");
        const auto menu_moves=p.moves;const auto menu_distance=c.hold_distance();c.advance(217,controls,true);
        check(p.moves==menu_moves&&c.hold_distance()==menu_distance&&!c.active()&&!p.held.frozen&&!p.held.collision_disabled,"menu restores the held target without another move");
        check(c.hold_target(218).ok,"explicit grab can start again after menu cleanup");c.advance(234);
        c.hold_distance(-100);check(c.hold_distance()==2&&c.farther(220).ok&&c.hold_distance()==4,"hold distance clamps low and farther changes by two metres");
        c.hold_distance(telekinesis_range_metres+1);check(c.hold_distance()==telekinesis_range_metres&&c.nearer(221).ok&&c.hold_distance()==telekinesis_range_metres-2,"hold distance clamps high and nearer changes by two metres");
        check(c.pull_near(222).ok&&c.hold_distance()==2.5f&&c.active(),"pull near changes the current hold without releasing it");c.advance(317);
        check(std::abs(p.held.position.y-22.5f)<.001f,"pull-near target is reached through the same bounded pose path");
        c.release_target(400);c.advance(416);check(!c.active()&&!c.held_subject()&&!p.held.frozen&&!p.held.collision_disabled&&p.throws==0,"drop restores captured state and releases stored subject without velocity");
    }
    {
        Port p;p.qualified=p.aim=true;SandboxController c(p);c.hold_target(0);c.advance(16);p.ack=false;
        SandboxInput controls;controls.distance=1;c.advance(116,controls);const auto moves=p.moves;const auto dist=c.hold_distance();c.advance(216,controls);c.farther(220);c.advance(316,controls);
        check(p.moves==moves&&c.hold_distance()==dist+2,"pending pose is never resent when distance intent changes");
        check(!c.release_target(320,20).ok&&p.throws==0,"unconfirmed target pose cannot authorize a throw");p.ack=true;c.advance(2200);c.advance(2300);
    }
    {
        Port p;p.qualified=p.aim=true;SandboxController c(p);c.hold_target(0);c.advance(16);p.view.rotation.z=90;
        check(c.release_target(20,10).ok,"throw captures the aiming camera at action time");p.view.rotation.z=180;c.advance(36);
        check(!c.active()&&p.throws==1&&std::abs(p.thrown_velocity.x+10)<.001f&&std::abs(p.thrown_velocity.y)<.001f,"one throw uses fresh action-time direction rather than grab-time or later cleanup view");c.advance(100);
        check(p.throws==1,"completed throw cannot be resent by later ticks");
    }
    {
        Port p;p.qualified=p.aim=true;SandboxController c(p);c.hold_target(0);c.advance(16);p.view.fov=0;
        check(!c.release_target(20,10).ok&&c.active()&&p.throws==0,"invalid current aiming camera leaves the held target intact without velocity");p.view.fov=50;c.release_target(30);c.advance(46);
        check(!c.active()&&p.throws==0,"drop remains available after a refused aiming view");
    }
    {
        Port p;p.qualified=p.aim=true;SandboxController c(p);c.hold_target(0);c.advance(16);const auto freezes=p.freezes,collisions=p.collisions;
        ++p.held.model;c.advance(32);c.advance(48);c.advance(200);
        check(!c.active()&&!c.cleanup_pending()&&!p.leased&&p.freezes==freezes&&p.collisions==collisions,"a reused target handle is released without restoring state onto another subject");
    }
    {
        Port p;p.qualified=p.aim=true;SandboxController c(p);c.hold_target(0);c.advance(16);const auto freezes=p.freezes,collisions=p.collisions;
        p.gone=true;c.advance(32);c.advance(200);c.advance(400);
        check(!c.active()&&!c.cleanup_pending()&&!p.leased&&p.freezes==freezes&&p.collisions==collisions,"a despawned held target ends the grab instead of waiting for manual recovery");
    }
    {
        Port p;p.qualified=p.aim=true;p.restore_qualified=true;SandboxController c(p);c.hold_target(0);c.advance(16);p.read_gap=true;c.advance(32);c.advance(6000);
        check(c.cleanup_pending()&&c.active(),"a held target that merely cannot be read still retains its cleanup ownership");
    }
    {
        Port p;p.qualified=p.aim=true;p.throw_accepted=false;SandboxController c(p);c.hold_target(0);c.advance(16);c.release_target(20,10);c.advance(36);
        check(!c.active()&&!c.cleanup_pending()&&!p.leased&&p.throws==1&&c.throw_submission()==SandboxSubmission::Unknown,"unknown velocity remains recorded while restored physical ownership is released");c.recover(100);c.advance(116);c.advance(216);
        check(p.throws==1&&!c.active()&&c.throw_submission()==SandboxSubmission::Unknown,"later recovery/ticks cannot resubmit an unknown velocity or erase its outcome");
    }
    {
        KnownRefusalPort p;p.qualified=p.aim=true;SandboxController c(p);c.hold_target(0);c.advance(16);c.release_target(20,10);c.advance(36);
        check(!c.active()&&!c.cleanup_pending()&&!p.leased&&!p.held.frozen&&!p.held.collision_disabled&&p.submission_attempts==1&&p.throws==0&&c.throw_submission()==SandboxSubmission::NotSubmitted,"known pre-dispatch rejection releases already-restored physical ownership and reports no submission");
        c.advance(100);c.stop(120);c.recover(130);check(p.submission_attempts==1,"known rejected velocity is not retried by stop or recovery");
    }
    {
        UnknownThrowPort p;p.qualified=p.aim=true;SandboxController c(p);c.hold_target(0);c.advance(16);c.release_target(20,10);c.advance(36);
        check(!c.active()&&!p.leased&&p.submission_attempts==1&&c.throw_submission()==SandboxSubmission::Unknown,"post-entry throw exception records unknown after independent state restoration");
        c.advance(136);check(p.submission_attempts==1&&c.throw_submission()==SandboxSubmission::Unknown,"unknown throw is not replayed after cleanup");
    }
    {
        Port p;p.qualified=p.aim=true;SandboxController c(p);c.hold_target(0);c.advance(16);p.qualified=false;p.restore_qualified=true;c.stop(20);c.advance(36);
        check(!c.active()&&!c.cleanup_pending()&&!p.leased&&!p.held.frozen&&!p.held.collision_disabled,"lost acquisition qualification does not block separately qualified captured-state cleanup");
    }
    {
        Port p;p.qualified=p.aim=true;SandboxController c(p);c.hold_target(0);c.advance(16);c.release_target(20,10);c.advance(36,{},false,true);
        check(!c.active()&&p.throws==0&&!p.held.frozen&&!p.held.collision_disabled,"focus loss cancels queued throw and restores the target");
        c.hold_target(100);c.advance(116);c.release_target(120,10);p.other_actor=true;c.advance(136);
        check(!c.active()&&p.throws==0&&!p.held.frozen&&!p.held.collision_disabled,"player handoff cancels queued velocity while restoring the original target");
    }
    Port p;SandboxController c(p);
    check(!c.set_noclip(true,0).ok&&p.freezes==0,"no mutation before qualification");
    p.qualified=true;check(c.set_noclip(true,100).ok&&p.actor.frozen&&p.actor.collision_disabled,"capture then prepare physical state");
    c.advance(116);check(c.verified(),"physical readback required before ready");
    SandboxInput in;in.forward=1;c.advance(216,in);check(p.moves==1&&p.actor.position.y>20,"camera-relative forward movement");
    c.advance(316,in,true);check(p.moves==1&&!c.active()&&!p.actor.frozen&&!p.actor.collision_disabled,"open menu restores noclip state without another move");
    check(c.stop(400).ok,"off begins cleanup");c.advance(416);check(!c.active()&&!p.actor.frozen&&!p.actor.collision_disabled,"restore captured collision/freeze");
    const auto before=p.freezes;c.advance(1000);check(p.freezes==before,"all-off controller does no work");
    p.actor.frozen=true;p.actor.collision_disabled=true;c.set_noclip(true,1100);c.advance(1116);c.stop(1200);c.advance(1216);check(p.actor.frozen&&p.actor.collision_disabled,"nondefault preexisting state is preserved");
    p.actor.frozen=p.actor.collision_disabled=false;c.set_noclip(true,1300);c.advance(1316);p.other_actor=true;c.advance(1416);c.advance(1516);check(!c.active()&&!p.actor.frozen,"handoff restores old entity and never changes replacement");p.other_actor=false;
    c.set_noclip(true,1600);c.advance(1616);p.qualified=false;c.advance(1700);c.advance(8000);check(c.cleanup_pending()&&c.active(),"lost qualification retains cleanup ownership");p.qualified=true;c.recover(8100);c.advance(8116);check(!c.active(),"qualification restoration permits safe cleanup");
    c.set_free_camera(true,9000);c.advance(9016);check(p.creates==0,"camera creation waits for an owner-script tick");p.owner=true;c.advance(9116);check(p.creates==1&&p.cam&&p.render,"one owned camera created and rendered");c.advance(9216);check(c.verified(),"camera ready requires independent rendering readback");
    c.stop(9300);c.advance(9316);check(!c.active()&&!p.cam&&!p.actor.frozen&&p.destroys==1&&p.renders_off==1,"camera exit destroys only own camera and restores freeze");
    c.set_free_camera(true,10000);c.advance(10016);c.advance(10116);p.render=false;c.advance(10216);c.advance(10316);check(!c.active()&&p.renders_off==1,"camera takeover does not turn off another renderer");
    check(!c.hold_target(11000).ok,"missing owned target refuses hold");p.aim=true;check(c.hold_target(11100).ok,"owned target can be held");c.advance(11116);c.release_target(11200,20);c.advance(11216);check(!c.active()&&!p.held.frozen&&!p.held.collision_disabled&&p.throws==1,"throw is submitted once after state restore");
    check(!c.release_target(11300,20).ok&&p.throws==1,"no duplicate throw from stale request");
    c.set_noclip(true,12000);c.advance(12016);p.ack=false;c.advance(12116,in);const auto moves=p.moves;c.advance(12216,in);check(p.moves==moves,"uncertain move is never resent");c.advance(15000,in);c.advance(15100);c.advance(21000);check(c.cleanup_pending(),"unacknowledged cleanup remains explicit");const auto writes=p.freezes;c.stop(22000);c.recover(22000);c.advance(22100);check(p.freezes==writes,"timeout and explicit recovery do not repeat accepted setters");
    SandboxKeyboard keyboard;keyboard.keyboard('W',true);keyboard.keyboard('D',true);keyboard.keyboard('E',true);keyboard.keyboard(0x10,true);auto keys=keyboard.input();check(keys.forward==1&&keys.right==1&&keys.up==1&&keys.fast,"bounded keyboard movement mapping");keyboard.clear();check(keyboard.input().forward==0,"keyboard cleanup releases held movement");
    Native native;HostApi api{};api.size=184;api.major=1;api.is_blocked=unblocked;SandboxQualification q;NativeSandboxPort adapter(native,&api,[&]{return q;},{},[](std::uint32_t)->std::optional<std::uint32_t>{return {};});check(!adapter.blocked(false).empty()&&!adapter.current()&&native.calls==0,"native exports do not establish qualification");q={1,true,true,true,true,true,true,true,false,true,true};q.rendered_view=q.physics_impulse=true;check(!adapter.blocked(true).empty(),"old core cannot impersonate owner-tick API");api.size=sizeof(api);api.script_owner_tick=owner_ok;api.script_context_enter=enter_context;api.script_context_leave=leave_context;check(adapter.blocked(true).empty()&&adapter.owner_tick(),"qualified new core admits actual owner-tick callback");
    Port lease;lease.qualified=lease.aim=true;SandboxController local(lease);
    lease.held.frozen=true;lease.held.collision_disabled=true;
    check(local.hold_target(100).ok&&lease.leased,"temporary manipulation lease acquired independently of spawning");
    local.advance(116);local.release_target(200);local.advance(216);
    check(!lease.leased&&lease.releases==1&&lease.held.frozen&&lease.held.collision_disabled,"release preserves nondefault target state and drops only manipulation lease");
    lease.held.frozen=lease.held.collision_disabled=false;local.hold_target(300);local.advance(316);
    lease.target_ok=false;local.advance(416);local.advance(516);
    check(!local.active()&&!lease.leased&&!lease.held.frozen&&!lease.held.collision_disabled,"new target rejection restores captured state before releasing lease");
    lease.target_ok=true;local.hold_target(600);local.advance(616);lease.other_actor=true;local.advance(716);local.advance(816);
    check(!local.active()&&!lease.leased,"actor handoff restores borrowed target and releases manipulation lease");
    lease.other_actor=false;local.hold_target(850);local.advance(866);++lease.actor.model;local.advance(966);local.advance(1066);
    check(!local.active()&&!lease.leased,"same entity player model replacement ends temporary manipulation safely");
    lease.other_actor=false;lease.view.fov=0;check(!local.hold_target(900).ok&&!lease.leased,"invalid view cannot acquire an orphan manipulation lease");
    WorldNative world;SandboxQualification wq{1,true,true,true,false,true,true,false,true,true,true,true};wq.physics_targets=true;wq.rendered_view=wq.physics_impulse=true;
    NativeSandboxPort worldport(world,&api,[&]{return wq;},{},[&](std::uint32_t uid)->std::optional<std::uint32_t>{return uid==world.uid&&world.program?std::optional<std::uint32_t>{world.program}:std::nullopt;});
    const auto current_subject=worldport.current();check(current_subject.has_value(),"current actor can be inspected before motion qualification");
    wq.exact_motion=false;const auto no_motion_writes=world.writes;
    check(!worldport.blocked(false).empty()&&!worldport.move(*current_subject,{8,9,10})&&world.writes==no_motion_writes,"native presence without exact-motion body receipt cannot submit movement");
    wq.exact_motion=true;
    const Vec3 destination{8.25f,-9.5f,10.125f};
    check(worldport.move(*current_subject,destination),"qualified continuous motion submits one no-offset call");
    check(world.move_cells.size()==8&&world.move_cells[0]==world.player.lo&&world.move_cells[1]==world.player.hi&&world.move_cells[2]==xy_slot(destination)&&world.move_cells[3]==fslot(destination.z),"exact eight-cell contract preserves entity generation and requested XYZ without a radius subtraction");
    check(world.move_cells[4]==1&&world.move_cells[5]==0&&world.move_cells[6]==0&&world.move_cells[7]==fslot(-1.f)&&world.reads["SET_ENTITY_COORDS"]==0,"continuous move keeps tasks and trailing float while avoiding the height-adding nine-cell native");
    world.missing_no_offset=true;const auto missing_writes=world.writes;
    check(!worldport.move(*current_subject,destination)&&world.writes==missing_writes,"missing no-offset native never falls back to the offset setter");world.missing_no_offset=false;
    const auto nonfinite_writes=world.writes;auto invalid_destination=destination;invalid_destination.z=std::numeric_limits<float>::infinity();
    check(!worldport.move(*current_subject,invalid_destination)&&world.writes==nonfinite_writes,"invalid destination cannot reach the coordinate setter");
    auto world_target=worldport.target();check(world_target.has_value()&&world.writes==nonfinite_writes,"ambient local vehicle selected read-only without spawn ownership");
    check(worldport.acquire_target(*world_target)&&worldport.target_permitted(*world_target),"exact local vehicle receives temporary manipulation lease");
    check(!worldport.acquire_target(*world_target),"one manipulation lease cannot be overwritten");
    check(worldport.velocity(*world_target,{0,10,0}),"throw can use exact borrowed target without spawn ownership");
    worldport.release_manipulation(*world_target);check(!worldport.velocity(*world_target,{0,10,0}),"released lease cannot authorize later throws");
    world.kind=2;auto npc=worldport.target();check(npc.has_value(),"ordinary local NPC is a valid target");
    world.player_npc=true;check(!worldport.target(),"other player-controlled NPC refused");world.player_npc=false;
    world.npc_seated=true;check(!worldport.target(),"seated NPC refused to protect vehicle tasks");world.npc_seated=false;
    world.network=true;check(!worldport.target(),"network entity cannot receive local manipulation authority");world.network=false;
    world.mission=true;check(worldport.target().has_value(),"local scripted entity can be manipulated without taking over lifetime ownership");world.mission=false;
    world.kind=1;world.occupied=world.object;check(!worldport.target(),"player-occupied target vehicle refused");world.occupied={};
    auto leased=worldport.target();worldport.acquire_target(*leased);world.network=true;
    const auto oldwrites=world.writes;
    check(!worldport.target_permitted(*leased)&&worldport.freeze(*leased,false)&&world.writes==oldwrites,"network handoff blocks new manipulation; cleanup without an acquired freeze owner is a successful no-op");
    world.network=false;worldport.release_manipulation(*leased);wq.world_targets=false;
    check(!worldport.target(),"old targeting receipt alone cannot enable ambient world targets");
    wq.world_targets=true;auto freeze_subject=worldport.inspect(world.object);
    check(worldport.freeze(*freeze_subject,true)&&world.frozen,"qualified context acquires owned freeze tag");
    const auto at_uid_change=world.writes;++world.context_uid;
    check(!worldport.freeze(*freeze_subject,false)&&world.writes==at_uid_change,"different script UID cannot release another freeze owner");
    --world.context_uid;world.program=0x90909090u;
    check(worldport.freeze(*freeze_subject,false)&&!world.frozen,"matching UID releases its own freeze tag");
    check(entered_program==0x10203040u,"release re-enters captured live program even when the current caller program changed");
    const auto at_release=world.writes;check(worldport.freeze(*freeze_subject,false)&&world.writes==at_release,"accepted owner release is never duplicated");
    check(enters==leaves,"every native owner context closes before yielding");worldport.release_state(*freeze_subject);
    world.program=0x10203040u;
    check(worldport.freeze(*freeze_subject,true)&&worldport.collision(*freeze_subject,false)&&world.collision,"collision disable uses the captured freeze owner context");
    world.uid=0;
    wq.owner_tick=true;context_not_ready=true;const auto request_before=owner_requests,write_before=world.writes;
    check(!worldport.collision(*freeze_subject,true)&&owner_requests==request_before+1&&world.writes==write_before,"unavailable collision cleanup context requests owner callback without submitting setter");
    context_not_ready=false;
    check(worldport.collision(*freeze_subject,true)&&!world.collision,"UID-zero callback reenters original owner to release collision tag");
    const auto restored=world.writes;check(worldport.collision(*freeze_subject,true)&&world.writes==restored,"accepted collision release is not duplicated");
    context_not_ready=true;const auto freeze_request_before=owner_requests,freeze_write_before=world.writes;
    check(!worldport.freeze(*freeze_subject,false)&&owner_requests==freeze_request_before+1&&world.writes==freeze_write_before,"unavailable freeze cleanup context requests owner callback without submitting setter");
    context_not_ready=false;
    check(worldport.freeze(*freeze_subject,false)&&!world.frozen,"owner identity survives collision restoration until freeze is restored too");
    const auto done_writes=world.writes,done_requests=owner_requests;context_not_ready=true;
    check(worldport.freeze(*freeze_subject,false)&&world.writes==done_writes&&owner_requests==done_requests,"already submitted freeze release is never repeated or requeued when context is absent");context_not_ready=false;
    worldport.release_state(*freeze_subject);world.uid=42;
    world.program=0;const auto before_missing_program=enters;
    check(!worldport.freeze(*freeze_subject,true)&&enters==before_missing_program,"missing live caller program refuses acquisition before entering context");
    world.program=0x10203040u;world.spoof_program=true;const auto before_wrong_program=world.writes;
    check(!worldport.freeze(*freeze_subject,true)&&world.writes==before_wrong_program,"entered context with a different actual program cannot acquire freeze");
    check(!inside_context&&enters==leaves,"program mismatch still leaves its bounded context");world.spoof_program=false;
    auto pre_frozen=*freeze_subject;pre_frozen.frozen=true;
    check(!worldport.preparation_blocked(pre_frozen).empty()&&!worldport.freeze(pre_frozen,true),"aggregate pre-frozen subject cannot acquire an additional owner tag");
    {
        SandboxHotkeys r;
        for(auto key:std::array<std::uint32_t,10>{'I','J','K','L',0x26,0x28,0x25,0x27,0x75,0x2d})check(!r.keyboard(key,true)&&r.take()==0&&!r.armed(),"camera/arrows/F6/Insert are never ability actions");
        for(auto key:std::array<std::uint32_t,5>{'O',SandboxHotkeys::throw_key,'N',0x21,0x22}){check(!r.keyboard(key,true)&&r.take()==0,"ability keys pass through while mode is off");r.keyboard(key,false);}
        r.configure(false,true);check(!r.set_armed(true)&&!r.keyboard(SandboxHotkeys::mode_key,true)&&!r.armed(),"disabled controls cannot arm from UI or keyboard");r.keyboard(SandboxHotkeys::mode_key,false);r.configure(true,true);
        check(r.keyboard(SandboxHotkeys::mode_key,true)&&r.armed()&&r.take()==SandboxHotkeys::ArmToggle,"F2 edge arms the shared ability mode");r.keyboard(SandboxHotkeys::mode_key,true);check(r.take()==0&&r.armed(),"mode key autorepeat cannot toggle twice");r.keyboard(SandboxHotkeys::mode_key,false);
        check(r.keyboard('O',true)&&r.take()==SandboxHotkeys::HoldRelease,"armed O queues one grab/drop");r.keyboard('O',true);check(r.take()==0,"grab key repeat cannot duplicate an action");r.keyboard('O',false);
        check(r.keyboard(SandboxHotkeys::throw_key,true)&&r.take()==SandboxHotkeys::Throw,"armed U queues throw");r.keyboard(SandboxHotkeys::throw_key,false);
        check(!r.keyboard('T',true)&&r.take()==0,"Phone T is never also a throw binding");r.keyboard('T',false);
        check(r.keyboard(SandboxHotkeys::throw_key,true)&&r.take()==SandboxHotkeys::Throw,"new throw press queues exactly one action");
        r.set_armed(false);check(r.keyboard(SandboxHotkeys::throw_key,true)&&r.take()==0,"disarming retains throw ownership without repeating");
        check(r.keyboard(SandboxHotkeys::throw_key,false),"owned throw key release is drained after disarming");r.set_armed(true);
        check(r.keyboard('N',true)&&r.take()==SandboxHotkeys::PullNear,"armed N queues pull-near");r.keyboard('N',false);
        check(r.keyboard('Y',true)&&r.take()==SandboxHotkeys::Dash,"Y routes one dash only while powers are equipped");r.keyboard('Y',true);check(r.take()==0,"Held dash cannot repeat");r.keyboard('Y',false);
        check(r.keyboard(0xba,true)&&r.take()==SandboxHotkeys::ForceSlam,"semicolon routes one slam");r.keyboard(0xba,false);
        check(r.keyboard(0xde,true)&&r.take()==SandboxHotkeys::ForcePush,"quote routes one push");r.keyboard(0xde,false);
        check(!r.keyboard('R',true)&&r.take()==0,"R stays with the game while powers are equipped");r.keyboard('R',false);
        r.keyboard(0x21,true);check(r.distance_axis()==1,"armed PageUp moves a hold farther");r.keyboard(0x22,true);check(r.distance_axis()==0,"opposing distance keys cancel");r.keyboard(0x21,false);check(r.distance_axis()==-1,"armed PageDown moves a hold closer");r.keyboard(0x22,false);
        r.keyboard('O',true);r.keyboard(SandboxHotkeys::throw_key,true);check(r.take()==SandboxHotkeys::HoldRelease&&r.take()==0,"one queued action cannot be overwritten by a second");r.keyboard('O',false);r.keyboard(SandboxHotkeys::throw_key,false);
        r.keyboard(SandboxHotkeys::mode_key,true);check(!r.armed()&&r.take()==SandboxHotkeys::ArmToggle,"F2 again disarms without another grab");r.keyboard(SandboxHotkeys::mode_key,false);
        check(!r.keyboard('R',true)&&r.take()==0,"Reload passes through when powers are holstered");r.keyboard('R',false);
    }
    {
        SandboxHotkeys r;r.set_armed(true);SandboxHotkeys::PadButtons raw{};
        raw[0]=SandboxHotkeys::PadLB|SandboxHotkeys::PadRB;const auto mask=r.pads(raw);
        check(r.take()==SandboxHotkeys::Dash&&mask[0]==raw[0],"Both bumpers route one dash and own the chord");
        r.pads(raw);check(r.take()==0&&r.distance_axis()==0,"Held dash chord neither repeats nor changes distance");
        raw={};r.pads(raw);raw[0]=SandboxHotkeys::PadLB;r.pads(raw);check(r.take()==0&&r.distance_axis()==-1,"Single bumper keeps distance control");
    }
    {
        SandboxHotkeys r;r.set_armed(true);r.keyboard(SandboxHotkeys::throw_key,true);SandboxHotkeys::PadButtons raw{};raw[0]=SandboxHotkeys::PadLB|SandboxHotkeys::PadRB;
        const auto mask=r.pads(raw);check(r.take()==SandboxHotkeys::Throw&&mask[0]==raw[0],"dash chord cannot replace an already queued unrelated throw");
        r.pads(raw);check(r.take()==SandboxHotkeys::Dash,"still-held dash chord is accepted once the unrelated queue entry is consumed");
        r.pads(raw);check(r.take()==SandboxHotkeys::None&&r.distance_axis()==0,"accepted dash latches once without repeated commands or distance movement");
    }
    {
        SandboxHotkeys r;r.set_armed(true);check(r.armed()&&r.take()==0,"menu setter arms without synthesizing a hotkey command");
        r.configure(true,false);check(r.armed()&&!r.keyboard('O',true,true)&&r.take()==0,"menu suspension preserves armed state and callback compatibility cannot re-enable routing");
        r.configure(true,true);r.keyboard('O',true);check(r.take()==0,"key held across menu close cannot auto-grab");r.keyboard('O',false);r.keyboard('O',true);check(r.take()==SandboxHotkeys::HoldRelease,"real release rearms the suspended action");
        r.clear();check(!r.armed()&&r.take()==0,"focus clear disarms and drains pending work");r.set_armed(true);r.keyboard('O',true);check(r.take()==0,"explicit rearm still quarantines an already held action");r.keyboard('O',false);
        r.configure(false,true);check(!r.armed(),"disabling controls disarms the shared mode");r.configure(true,false);check(r.set_armed(true)&&r.armed()&&r.take()==0,"explicit F4 mode editing may arm during input suspension without issuing a gameplay action");
    }
    {
        SandboxHotkeys r;SandboxHotkeys::PadButtons raw{};raw[0]=SandboxHotkeys::PadLS;raw[1]=SandboxHotkeys::PadRS;
        auto mask=r.pads(raw);check(!r.armed()&&mask==SandboxHotkeys::PadButtons{},"thumb presses from two different pads never form a global chord");
        raw[0]=SandboxHotkeys::PadLS|SandboxHotkeys::PadRS;mask=r.pads(raw);check(r.armed()&&r.take()==SandboxHotkeys::ArmToggle&&mask[0]==(SandboxHotkeys::PadLS|SandboxHotkeys::PadRS),"same-pad thumb chord toggles and is consumed before the title");
        r.pads(raw);check(r.take()==0&&r.armed(),"held thumb chord is edge-triggered");raw[0]=SandboxHotkeys::PadLS;r.pads(raw);raw[0]|=SandboxHotkeys::PadRS;r.pads(raw);check(r.take()==0&&r.armed(),"both thumbs must release before the chord can toggle again");
        raw={};r.pads(raw);raw[2]=SandboxHotkeys::PadLS|SandboxHotkeys::PadRS;r.pads(raw);check(!r.armed()&&r.take()==SandboxHotkeys::ArmToggle,"any of four pads can toggle after its own releases");
    }
    {
        SandboxHotkeys r;r.set_armed(true);SandboxHotkeys::PadButtons raw{};constexpr std::uint32_t normal=0x40|0x80|0x100|0x200|0x80000000u;
        raw[0]=normal|SandboxHotkeys::PadY;auto mask=r.pads(raw);check(mask[0]==SandboxHotkeys::PadY&&(raw[0]&~mask[0])==normal&&r.take()==SandboxHotkeys::HoldRelease,"armed A is consumed while D-pad and unknown bits remain unchanged");
        r.pads(raw);check(r.take()==0,"held controller A cannot repeat grab");raw[0]=0;r.pads(raw);raw[1]=SandboxHotkeys::PadX;r.pads(raw);check(r.take()==SandboxHotkeys::Throw,"armed X requests throw");raw[1]=0;r.pads(raw);raw[2]=SandboxHotkeys::PadRB|SandboxHotkeys::PadY;r.pads(raw);check(r.take()==SandboxHotkeys::PullNear,"armed Y requests pull-near");raw[2]=0;r.pads(raw);
        raw[3]=SandboxHotkeys::PadRB;mask=r.pads(raw);check(mask[3]==SandboxHotkeys::PadRB&&r.distance_axis()==1,"armed right bumper is a consumed farther-distance axis");raw[3]=SandboxHotkeys::PadLB;r.pads(raw);check(r.distance_axis()==-1,"armed left bumper brings target closer");raw[3]=0;r.pads(raw);
        raw[0]=SandboxHotkeys::PadB;mask=r.pads(raw);check(!r.armed()&&r.take()==SandboxHotkeys::Disarm&&mask[0]==SandboxHotkeys::PadB&&r.distance_axis()==0,"armed B disarms and is consumed rather than leaking its stock action");mask=r.pads(raw);check(mask[0]==SandboxHotkeys::PadB&&r.take()==0,"disarm button remains owned until its physical release");raw={};r.pads(raw);raw[0]=SandboxHotkeys::PadY;mask=r.pads(raw);check(mask[0]==0&&r.take()==0,"ordinary face-button controls return when disarmed");
    }
    {
        SandboxHotkeys r;r.set_armed(true);SandboxHotkeys::PadButtons raw{};r.configure(true,false);raw[0]=SandboxHotkeys::PadY|SandboxHotkeys::PadRB;
        check(r.pads(raw)==SandboxHotkeys::PadButtons{}&&r.armed()&&r.distance_axis()==0,"F4/F10 owns menu buttons while the ability is suspended");r.configure(true,true);auto mask=r.pads(raw);
        check(mask[0]==raw[0]&&r.take()==0&&r.distance_axis()==0,"menu-held face/bumper inputs are consumed but cannot act after closing");raw={};r.pads(raw);raw[0]=SandboxHotkeys::PadY;r.pads(raw);check(r.take()==SandboxHotkeys::HoldRelease,"new controller press after real release can grab");
        r.keyboard(SandboxHotkeys::mode_key,true);check(!r.armed()&&r.take()==SandboxHotkeys::ArmToggle,"keyboard and controller share one armed state");
        check(r.gamepad(4,0xffffffffu)==0,"out-of-range pad slot cannot affect state");
    }
    {
        SandboxHotkeys r;SandboxHotkeys::PadButtons raw{};raw[0]=raw[1]=SandboxHotkeys::PadLS|SandboxHotkeys::PadRS;r.pads(raw);
        check(r.armed()&&r.take()==SandboxHotkeys::ArmToggle,"simultaneous complete chords produce one mode transition, not cancelling toggles");
        raw={};r.pads(raw);raw[0]=SandboxHotkeys::PadY;raw[1]=SandboxHotkeys::PadB;auto mask=r.pads(raw);
        check(!r.armed()&&r.take()==SandboxHotkeys::Disarm&&mask[0]==SandboxHotkeys::PadY&&mask[1]==SandboxHotkeys::PadB,"disarm safely cancels another queued pad action without leaking either button");
    }
    {
        SandboxHotkeys r;r.set_armed(true);check(!r.keyboard(0x1b,true)&&!r.armed()&&r.take()==SandboxHotkeys::Disarm,"ordinary Escape disarms but passes through to native pause");
        r.keyboard(0x1b,false);r.set_armed(true);r.configure(true,false);
        check(!r.keyboard(0x1b,true)&&r.armed()&&r.take()==0,"Escape inside an owned F4/F10 menu suspends without disarming");
    }
    {
        SandboxHotkeys r;r.set_armed(true);SandboxHotkeys::PadButtons raw{};raw[0]=1|SandboxHotkeys::PadY;
        check(r.pads(raw)==SandboxHotkeys::PadButtons{}&&!r.armed()&&r.take()==SandboxHotkeys::Disarm,"native Menu opening disarms and passes all menu buttons without grabbing");
        raw={};r.pads(raw);r.set_armed(true);raw[2]=2;
        check(r.pads(raw)==SandboxHotkeys::PadButtons{}&&r.armed()&&r.take()==0,"native View passes through without holstering powers before the game decides camera or map");
        raw[2]|=SandboxHotkeys::PadY;const auto view_grab=r.pads(raw);
        check(view_grab[2]==SandboxHotkeys::PadY&&r.armed()&&r.take()==SandboxHotkeys::HoldRelease,"holding View for cinematic camera retains psychic controls and never consumes View");
        r.configure(true,false);raw[2]=2|SandboxHotkeys::PadX;
        check(r.pads(raw)==SandboxHotkeys::PadButtons{}&&r.armed()&&r.take(false)==0,"an actual owned map still blocks psychic input and leaves menu controls available");
        raw={};r.pads(raw);r.configure(true,true);raw[2]=3;
        check(r.pads(raw)==SandboxHotkeys::PadButtons{}&&!r.armed()&&r.take()==SandboxHotkeys::Disarm,"Menu plus View still disarms through native pause, without leaking psychic actions");
        raw={};r.pads(raw);r.set_armed(true);r.configure(true,false);raw[1]=1|SandboxHotkeys::PadX;
        check(r.pads(raw)==SandboxHotkeys::PadButtons{}&&r.armed()&&r.take()==0,"owned menu callback preserves armed state and leaves its normal buttons available");
    }
    SandboxKeyboard menu_keys;menu_keys.keyboard(0x26,true);menu_keys.keyboard(0x21,true);
    check(menu_keys.input(true).distance==0,"bare arrows and pages never map to internal telekinesis distance");menu_keys.clear();menu_keys.keyboard('W',true);menu_keys.clear();menu_keys.keyboard('W',true);
    check(menu_keys.input(false).forward==0,"W autorepeat through menu handoff cannot move internal free camera");menu_keys.keyboard('W',false);menu_keys.keyboard('W',true);
    check(menu_keys.input(false).forward==1,"real W release and press rearms internal camera movement");
    throw_preparation();
    std::cout<<checks<<" sandbox checks passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
