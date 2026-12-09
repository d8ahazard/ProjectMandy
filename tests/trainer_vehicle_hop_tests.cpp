#include "../src/trainer/vehicle_hop.hpp"
#include <iostream>
#include <map>
#include <stdexcept>
using namespace mandy;
namespace {
unsigned checks{};void check(bool value,const char* why){++checks;if(!value)throw std::runtime_error(why);}
VehicleHopState base(){VehicleHopState s;s.actor={1,2};s.driver=s.actor;s.vehicle={3,4};s.actor_model=5;s.vehicle_model=6;s.process=7;s.velocity={8,9,0};s.collision_loaded=true;return s;}
struct Port:VehicleHopPort {
    VehicleHopState state=base();unsigned reads{},writes{};bool fault{},refuse{},enabled=true;VehicleHopSubmission submission=VehicleHopSubmission::Submitted;
    std::string blocked()const override{return enabled?"":"not qualified";}
    std::optional<VehicleHopState> current()override{++reads;if(fault)throw std::runtime_error("read");return state;}
    VehicleHopSubmission boost(const VehicleHopState&,float speed)override{++writes;if(refuse)throw std::runtime_error("submit");if(submission==VehicleHopSubmission::Submitted)state.velocity.z=speed;return submission;}
};
void pure(){
    Port p;VehicleHopController c(p);c.advance(1);check(p.reads==0&&p.writes==0,"idle controller has zero native work");
    p.enabled=false;check(!c.request(100).ok&&p.reads==0,"unqualified hop cannot inspect or mutate");p.enabled=true;
    check(c.request(100).ok&&c.active()&&p.writes==0,"intent begins bounded ground confirmation without writes");
    check(!c.request(101).ok&&c.active(),"repeated intent joins no new operation and retains pending state");
    c.advance(100);check(p.writes==0,"one grounded sample cannot launch vehicle");c.advance(120);check(p.writes==0,"sampling is paced");
    c.advance(150);check(p.writes==1&&c.result().submitted&&c.active(),"two grounded observations allow one dispatch");
    c.advance(200);check(c.result().ok&&c.result().verified&&!c.active()&&p.writes==1,"rising readback completes one-shot operation");
    c.advance(1000);check(p.writes==1,"terminal operation never automatically repeats");
    check(!c.request(250).ok,"cooldown blocks repeated pool or native work");
    p.state.airborne=true;check(!c.request(1200).ok&&p.writes==1,"airborne vehicle cannot bunny-hop repeatedly");p.state=base();
    check(c.request(1300).ok,"fresh grounded request after cooldown allowed");c.advance(1300);p.state.driver={100,200};c.advance(1350);
    check(!c.active()&&!c.result().ok&&p.writes==1,"passenger or driver handoff stops before mutation");p.state=base();
    c.request(2000);c.advance(2000);++p.state.actor_model;c.advance(2050);check(!c.active()&&p.writes==1,"same reference with changed model cannot reuse intent");p.state=base();
    c.request(3000);c.advance(3000,false);check(!c.active()&&p.writes==1,"menu or focus ownership cancels unsubmitted impulse");
    c.request(4000);c.advance(6000);check(!c.active()&&p.writes==1,"preparation deadline cannot restart");
    p.submission=VehicleHopSubmission::Unknown;c.request(7000);c.advance(7000);c.advance(7050);c.advance(7100);
    check(!c.active()&&c.result().submission==VehicleHopSubmission::Unknown&&p.writes==2,"unknown submission stops without replay");
    p.submission=VehicleHopSubmission::NotSubmitted;c.request(9000);c.advance(9000);c.advance(9050);check(!c.active()&&c.result().phase=="not-submitted"&&p.writes==3,"pre-dispatch refusal is terminal");
    p.state=base();p.refuse=true;c.request(11000);c.advance(11000);c.advance(11050);check(!c.active()&&c.result().submission==VehicleHopSubmission::Unknown&&p.writes==4,"port exception after submit boundary is not retried");p.refuse=false;
    p.state.frozen=true;check(!c.request(13000).ok,"pre-frozen vehicle is refused");p.state=base();p.state.attached=true;check(!c.request(13000).ok,"attached vehicle is refused");p.state=base();p.state.networked=true;check(!c.request(13000).ok,"network vehicle is refused");p.state=base();p.state.collision_disabled=true;check(!c.request(13000).ok,"disabled collision is refused");p.state=base();p.state.collision_loaded=false;check(!c.request(13000).ok,"unloaded collision is refused");p.state=base();
    check(!c.request(14000,NAN).ok&&!c.request(14000,100).ok,"impulse bounds reject invalid settings");
    c.request(15000);c.cancel();check(!c.active()&&p.writes==4,"cancel owns no persistent physics state");
}
struct Native:NativePort {
    Entity actor{1,2},car{3,4},driver{1,2};std::uint64_t process=7;Vec3 velocity{9,8,0},written{};unsigned reads{},writes{};bool fault{},setter_fault{},air{},network{},frozen{},change_driver_late{};
    bool available(std::string_view)const override{return true;}
    Slots call(std::string_view name,std::initializer_list<std::uint64_t> args)override{
        ++reads;std::vector<std::uint64_t>a(args);Slots o{};auto entity=[&](Entity e){std::memcpy(o.data(),&e,sizeof(e));};
        if(name=="PLAYER_PED_ID")entity(actor);
        else if(name=="GET_VEHICLE_PED_IS_USING"){check(a.size()==3&&a[2]==0,"current-vehicle exact three cells");entity(car);}
        else if(name=="GET_DRIVER_OF_VEHICLE"){check(a.size()==2,"driver getter takes Entity16 and returns full Entity16");entity(driver);}
        else if(name=="GET_ENTITY_MODEL")o[0]=a[0]==actor.lo?5:6;
        else if(name=="DOES_ENTITY_EXIST"||name=="IS_ENTITY_A_VEHICLE"||name=="HAS_COLLISION_LOADED_AROUND_ENTITY")o[0]=1;
        else if(name=="_IS_ENTITY_FROZEN")o[0]=frozen;
        else if(name=="IS_ENTITY_IN_AIR")o[0]=air;
        else if(name=="NETWORK_GET_ENTITY_IS_NETWORKED")o[0]=network;
        else if(name=="GET_ENTITY_SPEED_VECTOR"){if(fault)throw std::runtime_error("getter");check(a.size()==3&&a[2]==0,"velocity is read in world axes");std::memcpy(o.data(),&velocity,sizeof(velocity));if(change_driver_late)driver={88,99};}
        else if(name=="SET_ENTITY_VELOCITY"){++writes;check(a.size()==4&&a[0]==car.lo&&a[1]==car.hi,"only current vehicle receives exact four-cell velocity");written={float_value(a[2]),float_value(a[2]>>32),float_value(a[3])};if(setter_fault)throw std::runtime_error("unknown");}
        else if(name!="IS_ENTITY_DEAD"&&name!="GET_ENTITY_COLLISION_DISABLED"&&name!="IS_ENTITY_ATTACHED")throw std::runtime_error("unexpected native");
        return o;
    }
};
void native(){
    Native n;VehicleHopQualification q{};NativeVehicleHopPort p(n,[&]{return q;});check(!p.current()&&n.reads==0,"missing qualification means zero native calls");q={7,true,true};auto s=p.current();check(s&&vehicle_hop_grounded(*s),"native snapshot confirms current player is driver");
    n.velocity={10,11,0};check(p.boost(*s,8)==VehicleHopSubmission::Submitted&&n.written.x==10&&n.written.y==11&&n.written.z==8,"vehicle boost preserves fresh XY and changes boundedZ only");
    const auto writes=n.writes;q.process_token=8;check(p.boost(*s,8)==VehicleHopSubmission::NotSubmitted&&n.writes==writes,"process handoff cannot reuse target");q.process_token=7;
    n.driver={11,12};check(p.boost(*s,8)==VehicleHopSubmission::NotSubmitted&&n.writes==writes,"passenger cannot move another driver's vehicle");n.driver=n.actor;
    n.change_driver_late=true;check(p.boost(*s,8)==VehicleHopSubmission::NotSubmitted&&n.writes==writes,"late driver change during observation blocks mutation");n.change_driver_late=false;n.driver=n.actor;
    n.fault=true;check(p.boost(*s,8)==VehicleHopSubmission::NotSubmitted&&n.writes==writes,"getter fault is known not submitted");n.fault=false;
    n.setter_fault=true;check(p.boost(*s,8)==VehicleHopSubmission::Unknown&&n.writes==writes+1,"setter entry exception is uncertain once only");
    q.host_ready=false;const auto reads=n.reads;check(!p.current()&&n.reads==reads,"blocked host cannot inspect entities");
}
}
int main(){try{pure();native();std::cout<<checks<<" vehicle hop checks passed\n";return 0;}catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}}
