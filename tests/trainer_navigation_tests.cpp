#include "../src/trainer/navigation.hpp"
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
    bool marked=true,ground_ready=false,frozen=false,resident=false,defer_freeze=false,defer_thaw=false,exists=true;
    std::uint64_t model=123;int freeze_releases{};
    float normal_z=1;std::map<std::string,int> calls;std::vector<std::uint64_t> move;std::set<std::string> missing;
    bool available(std::string_view name)const override{return !missing.contains(std::string(name));}
    mandy::Slots call(std::string_view name,std::initializer_list<std::uint64_t> arguments)override{
        ++calls[std::string(name)];std::vector<std::uint64_t> args(arguments);mandy::Slots result{};
        if(name=="PLAYER_PED_ID")std::memcpy(result.data(),&ped,sizeof(ped));
        if(name=="DOES_ENTITY_EXIST")result[0]=exists;
        if(name=="GET_ENTITY_MODEL")result[0]=model;
        if(name=="IS_WAYPOINT_ACTIVE")result[0]=marked;
        if(name=="_GET_WAYPOINT_COORDS")std::memcpy(result.data(),&waypoint,sizeof(waypoint));
        if(name=="GET_ENTITY_COORDS")std::memcpy(result.data(),&position,sizeof(position));
        if(name=="_IS_ENTITY_FROZEN")result[0]=frozen;
        if(name=="FREEZE_ENTITY_POSITION"){check(args.size()==3,"freeze uses entity16 plus bool");if(!args.at(2))++freeze_releases;if(args.at(2)?!defer_freeze:!defer_thaw)frozen=args.at(2)!=0;}
        if(name=="HAS_COLLISION_LOADED_AROUND_ENTITY")result[0]=resident;
        if(name=="GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD"&&ground_ready){
            *reinterpret_cast<float*>(args.at(2))=50;reinterpret_cast<float*>(args.at(3))[2]=normal_z;result[0]=1;
        }
        if(name=="SET_ENTITY_COORDS"){move=args;position={mandy::float_value(args.at(2)),mandy::float_value(args.at(2)>>32),mandy::float_value(args.at(3))};}
        return result;
    }
};
void prepare(mandy::WaypointTravel& travel,Port& p,std::uint64_t now){p.ground_ready=true;check(travel.start(now),"new travel starts");travel.advance(now+100);travel.advance(now+200);}
void land(mandy::WaypointTravel& travel,Port& p,std::uint64_t now){p.resident=true;for(unsigned i=1;i<=5;++i)travel.advance(now+i*500);}
}
int main(){try{
    Port p;mandy::WaypointTravel travel(p);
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
    check(!travel.active()&&p.calls["SET_ENTITY_COORDS"]==before_cancel,"raw subject change before freeze acknowledgement moves nothing");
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
        t.advance(7000);check(t.active()&&!t.verified()&&q.freeze_releases==1,"release deadline retains owned cleanup until physical acknowledgement");
        q.frozen=false;t.advance(7500);check(!t.active()&&!t.verified()&&q.freeze_releases==1,"late release acknowledgement drains cleanup without false arrival");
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
    std::cout<<checks<<" navigation checks passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
