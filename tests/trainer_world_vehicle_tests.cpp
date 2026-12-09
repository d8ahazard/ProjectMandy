#include "../src/trainer/world_vehicle_controls.hpp"
#include "../src/trainer/location_bookmarks.hpp"
#include <iostream>
#include <limits>
#include <set>
#include <stdexcept>
using namespace mandy;
namespace {
unsigned checks{};void check(bool yes,const char* why){++checks;if(!yes)throw std::runtime_error(why);}
struct Port:NativePort {
    Entity ped{11,22},car{33,44};std::vector<std::pair<std::string,std::vector<std::uint64_t>>> calls;std::set<std::string> missing;unsigned doors{};bool change_after_two{};
    bool available(std::string_view name)const override{return !missing.contains(std::string(name));}
    Slots call(std::string_view name,std::initializer_list<std::uint64_t> arguments)override{
        const std::vector<std::uint64_t> args(arguments);calls.emplace_back(name,args);Slots out{};
        if(name=="PLAYER_PED_ID")std::memcpy(out.data(),&ped,sizeof(ped));
        else if(name=="GET_VEHICLE_PED_IS_USING")std::memcpy(out.data(),&car,sizeof(car));
        else if(name=="GET_ENTITY_MODEL")out[0]=args[0]==ped.lo?100:200;
        else if(name=="DOES_ENTITY_EXIST")out[0]=1;
        else if(name=="SET_VEHICLE_DOOR_OPEN"){++doors;if(change_after_two&&doors==2)car.hi++;}
        return out;
    }
    std::vector<std::vector<std::uint64_t>> writes(const std::string& name)const{std::vector<std::vector<std::uint64_t>> rows;for(const auto& [n,args]:calls)if(n==name)rows.push_back(args);return rows;}
};
struct Observed:NativePort {
    Entity ped{1,2},car{3,4},driver{1,2};Vec3 speed{8,0,-2},forward{0,1,0};float health{300},upright{-1};bool fault{},network{},apply=true,handoff_on_health{};unsigned writes{},reads{};std::string last;std::vector<std::uint64_t> last_args;
    bool available(std::string_view)const override{return true;}
    Slots call(std::string_view name,std::initializer_list<std::uint64_t> values)override{
        ++reads;std::vector<std::uint64_t>a(values);Slots o{};auto entity=[&](Entity e){std::memcpy(o.data(),&e,sizeof(e));};
        if(name=="PLAYER_PED_ID")entity(ped);
        else if(name=="GET_VEHICLE_PED_IS_USING")entity(car);
        else if(name=="GET_DRIVER_OF_VEHICLE")entity(driver);
        else if(name=="GET_ENTITY_MODEL")o[0]=a[0]==ped.lo?10:20;
        else if(name=="DOES_ENTITY_EXIST"||name=="IS_ENTITY_A_VEHICLE"||name=="HAS_COLLISION_LOADED_AROUND_ENTITY")o[0]=1;
        else if(name=="NETWORK_GET_ENTITY_IS_NETWORKED")o[0]=network;
        else if(name=="GET_ENTITY_SPEED_VECTOR")std::memcpy(o.data(),&speed,sizeof(speed));
        else if(name=="GET_ENTITY_FORWARD_VECTOR")std::memcpy(o.data(),&forward,sizeof(forward));
        else if(name=="GET_VEHICLE_ENGINE_HEALTH"){o[0]=fslot(health);if(handoff_on_health)driver={9,10};}
        else if(name=="GET_ENTITY_UPRIGHT_VALUE")o[0]=fslot(upright);
        else if(name.starts_with("SET_")){
            ++writes;last=name;last_args=a;if(fault)throw std::runtime_error("entered setter");
            if(apply){if(name=="SET_ENTITY_VELOCITY")speed={float_value(a[2]),float_value(a[2]>>32),float_value(a[3])};else if(name=="SET_VEHICLE_FIXED")health=1000;else if(name=="SET_VEHICLE_ON_GROUND_PROPERLY")upright=1;}
        }
        return o;
    }
};
void observed(){
    Observed p;WorldVehicleControls c(p);VehicleControlQualification q{};c.configure_vehicle([&]{return q;});
    c.advance_vehicle(0);check(p.reads==0,"idle observed vehicle service has no work");
    check(!c.request("stop",0,0).ok&&p.reads==0,"unqualified observed action does not inspect");q={7,true,true,true,true,true,true};
    p.driver={9,10};check(!c.request("stop",0,0).ok&&p.writes==0,"passenger cannot stop another driver's vehicle");p.driver=p.ped;
    auto result=c.request("stop",0,100);check(result.ok&&result.pending&&p.writes==0,"request captures identity without dispatch");
    check(!c.request("boost",30,101).ok&&c.vehicle_pending(),"second action cannot replace the pending action");
    c.advance_vehicle(100,false);check(p.writes==0,"paused menu cannot dispatch vehicle setters");c.advance_vehicle(200);check(p.writes==1&&p.last_args==std::vector<std::uint64_t>{3,4,0,fslot(-2.f)},"stop uses four cells and preserves vertical fall velocity");
    c.advance_vehicle(300);check(c.vehicle_pending(),"one speed sample cannot certify stop");c.advance_vehicle(400);check(c.vehicle_result().verified&&!c.vehicle_pending()&&p.writes==1,"two agreeing speed reads certify one stop");
    check(c.request("boost",25,500).ok,"bounded boost accepted");c.advance_vehicle(500);check(p.last_args==std::vector<std::uint64_t>{3,4,xy_slot({0,25,0}),fslot(-2.f)},"boost follows actual forward XY and preserves vertical speed");c.advance_vehicle(600);c.advance_vehicle(700);check(c.vehicle_result().verified&&p.writes==2,"boost independently reconciles world velocity");
    check(!c.request("boost",150,800).ok&&p.writes==2,"unsafe legacy 150m/s boost is rejected");
    c.request("repair",0,900);c.advance_vehicle(900);c.advance_vehicle(1000);c.advance_vehicle(1100);check(c.vehicle_result().verified&&p.health==1000&&p.writes==3,"repair claims measured health improvement only");
    c.request("repair",0,1200);c.advance_vehicle(1200);c.advance_vehicle(1300);c.advance_vehicle(1400);c.advance_vehicle(1500);check(c.vehicle_result().ok&&!c.vehicle_result().verified&&!c.vehicle_pending(),"unchanged engine health never masquerades as proven bodywork repair");
    p.speed={0,0,0};c.request("upright",0,1600);c.advance_vehicle(1600);c.advance_vehicle(1700);c.advance_vehicle(1800);check(c.vehicle_result().verified&&p.last=="SET_VEHICLE_ON_GROUND_PROPERLY"&&p.last_args==std::vector<std::uint64_t>{3,4,1,0,0},"upright keeps exact five cells and observes orientation");
    c.request("clean",0,1900);c.advance_vehicle(1900);check(c.vehicle_result().ok&&!c.vehicle_result().verified&&!c.vehicle_pending(),"wash is explicitly unverified without a dirt getter");
    const auto writes=p.writes;c.request("stop",0,2000);p.driver={9,10};c.advance_vehicle(2000);check(!c.vehicle_result().ok&&p.writes==writes,"late driver handoff cancels before setter");p.driver=p.ped;
    c.request("stop",0,2200);p.fault=true;c.advance_vehicle(2200);c.advance_vehicle(2300);check(!c.vehicle_pending()&&c.vehicle_result().submitted&&!c.vehicle_result().verified&&p.writes==writes+1,"post-entry exception is unknown and never repeated");p.fault=false;
    p.apply=false;p.speed={8,0,0};c.request("stop",0,3000);c.advance_vehicle(3000);c.advance_vehicle(5500);check(!c.vehicle_result().ok&&!c.vehicle_pending()&&p.writes==writes+2,"ignored setter times out without a duplicate");
    c.request("stop",0,6000);c.cancel_vehicle();c.advance_vehicle(6100);check(p.writes==writes+2,"cancel before dispatch retains no physics lease");
    q.boost=false;check(!c.request("boost",25,7000).ok&&p.writes==writes+2,"driver qualification alone cannot enable an unqualified forward getter");
    c.request("repair",0,8000);c.advance_vehicle(8000);c.advance_vehicle(8100);c.advance_vehicle(8200);p.handoff_on_health=true;c.advance_vehicle(8300);
    check(!c.vehicle_pending()&&!c.vehicle_result().ok&&!c.vehicle_result().verified,"unchanged health cannot bypass late driver handoff validation");
}
}
int main(){try{
    Port p;WorldVehicleControls controls(p);unsigned profiles{};bool qualified{};controls.configure([&]{++profiles;return qualified;});
    controls.advance(false);check(profiles==0&&p.calls.empty(),"all-off controls have zero native or qualification work");
    check(!controls.vehicle("doors.open").ok&&p.calls.empty(),"unqualified actions cannot inspect or mutate actors");
    qualified=true;p.missing.insert("SET_VEHICLE_DOOR_OPEN");check(!controls.vehicle("doors.open").ok&&p.calls.empty(),"missing native blocks before actor reads");p.missing.clear();
    check(controls.vehicle("doors.open").ok&&p.doors==6,"all six doors requested once");
    for(unsigned i=0;i<6;++i)check(p.writes("SET_VEHICLE_DOOR_OPEN")[i]==std::vector<std::uint64_t>{33,44,i,0,1},"door native keeps Entity16 and exact flags");
    check(controls.vehicle("engine.on").ok&&p.writes("SET_VEHICLE_ENGINE_ON").back()==std::vector<std::uint64_t>{33,44,1,1,0},"engine ABI retains two trailing flags");
    check(controls.vehicle("gravity.off").ok&&p.writes("SET_VEHICLE_GRAVITY").back()==std::vector<std::uint64_t>{33,44,0},"vehicle gravity uses per-vehicle bool, no ineffective global gravity native");
    check(!controls.vehicle("boost",42.5f).ok&&p.writes("SET_VEHICLE_FORWARD_SPEED").empty(),"primary boost cannot bypass its observed driver-bound service");
    check(controls.vehicle("power",100.f).ok&&p.writes("MODIFY_VEHICLE_TOP_SPEED").size()==1,"power uses donor-observed top speed native, not ineffective cheat power");
    check(controls.vehicle("tyres.fix").ok&&p.writes("SET_VEHICLE_TYRE_FIXED").size()==8,"all bounded tyre slots processed");
    const auto old=p.calls.size();check(!controls.vehicle("boost",NAN).ok&&p.calls.size()==old,"nonfinite input makes no actor/native calls");
    p.doors=0;p.change_after_two=true;check(!controls.vehicle("doors.open").ok&&p.doors==2,"vehicle handoff stops remaining door mutations, never retargets");
    p.calls.clear();check(controls.density("traffic",true,.5f).ok,"traffic density can be explicitly enabled");controls.advance(false,.4f);
    check(p.calls.size()==3&&p.writes("SET_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME").back()==std::vector<std::uint64_t>{fslot(.4f)},"traffic applies exact per-frame density without entity scans");
    p.calls.clear();controls.advance(true);check(p.calls.empty(),"busy gameplay owner suppresses density writes");check(controls.density("traffic",false,.4f).ok,"density disable is always available");controls.advance(false);check(p.calls.empty(),"off resumes normal world rules without setter spam");
    check(!controls.density("peds",true,4).ok&&!controls.density("peds",true,NAN).ok,"density bounds cannot become guessed parameters");
    check(!controls.set_weather_choices({{1,"Synthetic weather"},{1,"Duplicate"}}),"private weather duplicate identities rejected");
    check(controls.set_weather_choices({{123,"Synthetic weather"}}),"data-free private weather metadata accepted");
    check(!controls.request_weather(321).ok,"unlisted weather keys refused");
    check(controls.request_weather(123).ok&&p.writes("SET_WEATHER_TYPE").back()==std::vector<std::uint64_t>{123,1,1,0,fslot(0.f),0,1},"weather request preserves donor seven-cell call shape");
    LocationBookmarks bookmarks;check(!bookmarks.at(0),"nine slots start empty; no location data ships");
    json::Value persisted;bookmarks.configure([&](const auto& value){persisted=value;});
    for(std::size_t i=0;i<LocationBookmarks::count;++i)check(bookmarks.remember(i,{static_cast<float>(i),20,30},.25f),"each private slot can record exact user position");
    LocationBookmarks restored;check(restored.load(json::parse(json::dump(persisted)))&&restored.at(8)->position.x==8,"nine private places round trip without entity/process authority");
    const auto before=json::dump(restored.export_value());check(!restored.load(json::parse(R"({"schema":"ProjectMandy.Locations","version":1,"places":[]})"))&&json::dump(restored.export_value())==before,"malformed imports retain prior generation");
    restored.configure([](const auto&){throw std::runtime_error("disk unavailable");});check(!restored.clear(8)&&restored.at(8).has_value(),"storage failure does not silently discard a bookmark");
    check(!restored.remember(9,{1,2,3},0)&&!restored.remember(0,{NAN,2,3},0),"out-of-range slots and corrupt coordinates refused");
    observed();std::cout<<checks<<" world/vehicle/bookmark CPU checks passed\n";return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
