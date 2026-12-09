#include "../src/trainer/trainer_model.hpp"
#include <iostream>
#include <stdexcept>
using namespace mandy;
namespace {
unsigned checks{};void check(bool v,const char* why){++checks;if(!v)throw std::runtime_error(why);}
struct Port:NativePort {
    Entity ped{1,2},car{3,4},driver{1,2};Vec3 velocity{5,0,-2};float health{300};unsigned writes{},repairs{},washes{};bool unknown{};
    bool available(std::string_view)const override{return true;}
    Slots call(std::string_view n,std::initializer_list<std::uint64_t> args)override{
        Slots o{};const std::vector<std::uint64_t>a(args);
        if(n=="PLAYER_PED_ID")std::memcpy(o.data(),&ped,16);
        else if(n=="GET_VEHICLE_PED_IS_USING")std::memcpy(o.data(),&car,16);
        else if(n=="GET_DRIVER_OF_VEHICLE")std::memcpy(o.data(),&driver,16);
        else if(n=="GET_ENTITY_MODEL")o[0]=a[0]==ped.lo?10:20;
        else if(n=="DOES_ENTITY_EXIST"||n=="IS_ENTITY_A_VEHICLE"||n=="HAS_COLLISION_LOADED_AROUND_ENTITY")o[0]=1;
        else if(n=="GET_ENTITY_SPEED_VECTOR")std::memcpy(o.data(),&velocity,sizeof(velocity));
        else if(n=="GET_VEHICLE_ENGINE_HEALTH")o[0]=fslot(health);
        else if(n=="SET_VEHICLE_FIXED"){++writes;++repairs;if(unknown)throw std::runtime_error("entered setter");health=1000;}
        else if(n=="SET_VEHICLE_DIRT_LEVEL"){++writes;++washes;}
        else if(n=="SET_ENTITY_VELOCITY"){++writes;velocity={float_value(a[2]),float_value(a[2]>>32),float_value(a[3])};}
        return o;
    }
};
}
int main(){try{
    Port p;Trainer t(p);t.configure_vehicle_controls([]{return VehicleControlQualification{50,true,true,true,true,true,true};});t.activate("settings.experimental");t.show(true);
    check(t.activate("vehicle.fix").ok&&t.vehicle_control_pending()&&!t.open()&&p.writes==0,"legacy repair action queues and closes F4 without a paused setter");
    t.advance_vehicle_controls(249,true);check(p.writes==0,"close/defer barrier precedes physical dispatch");t.advance_vehicle_controls(250,false);check(p.writes==0&&t.vehicle_control_pending(),"foreground/menu input ownership prevents dispatch");
    t.advance_vehicle_controls(300,true);check(p.repairs==1&&t.vehicle_control_pending(),"one request dispatches after menu/input release");t.advance_vehicle_controls(400,true);t.advance_vehicle_controls(500,true);
    check(!t.vehicle_control_pending()&&t.vehicle_control_result().verified&&p.repairs==1,"repair readback completes the correlated service once");
    check(t.activate("vehicle.controls.stop").ok&&p.writes==1,"stop uses queued service rather than direct legacy velocity");t.advance_vehicle_controls(550,true);t.advance_vehicle_controls(650,true);t.advance_vehicle_controls(750,true);
    check(!t.vehicle_control_pending()&&t.vehicle_control_result().verified&&p.velocity.x==0&&p.velocity.y==0&&p.velocity.z==-2,"horizontal stop preserves fresh vertical motion and confirms completion");
    t.show(true);check(t.activate("vehicle.clean").ok&&!t.open(),"legacy wash action shares queued service");t.advance_vehicle_controls(800,true);check(p.washes==1&&!t.vehicle_control_pending()&&!t.vehicle_control_result().verified,"wash reports accepted-only without inventing dirt readback");
    p.unknown=true;check(t.activate("vehicle.fix").ok,"explicit repair starts new intent");t.advance_vehicle_controls(1000,true);t.advance_vehicle_controls(1100,true);check(p.repairs==2&&!t.vehicle_control_pending()&&t.vehicle_control_result().submitted&&!t.vehicle_control_result().verified,"entered repair exception is terminal unconfirmed and never repeated");
    unsigned guards{};t.configure_motion_guard([&](const std::string& id){++guards;return id=="teleport.apply"?std::string("Other motion owner"):std::string{};});const auto writes=p.writes;
    check(!t.activate("teleport.apply").ok&&p.writes==writes&&guards==1,"shared motion guard refuses a competing operation before gameplay mutation");
    std::cout<<checks<<" vehicle service model checks passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
