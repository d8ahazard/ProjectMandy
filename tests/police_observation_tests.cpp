// SPDX-License-Identifier: GPL-3.0-or-later
// Invented entities. No host, game, process or external native database.
#include "../src/trainer/police_observation.hpp"
#include "../src/trainer/feature_qualification.hpp"
#include <iostream>
using namespace mandy;
namespace {
unsigned checks{};
void expect(bool ok,const char* why){++checks;if(!ok)throw std::runtime_error(why);}
int population=5;
bool corrupt=false;
int enumerate(std::uint32_t type,Entity* refs,int count){
    expect(type==0&&count==600,"bounded ped scan");
    for(int i=0;i<std::min(population,count);++i)refs[i]={static_cast<std::uint64_t>(i+1),999};
    if(corrupt)refs[count]={};
    return population;
}
struct Fake:NativePort{
    int calls{},player_reads{},driver_reads{};
    bool blocked{},changed{},seat_change{},too_large{};
    std::string missing;
    bool available(std::string_view name)const override{return name!=missing;}
    bool checked_calls_available()const override{return !blocked;}
    Slots call(std::string_view name,std::initializer_list<std::uint64_t> input)override{
        ++calls;
        const std::vector<std::uint64_t> args(input);
        if(name=="PLAYER_PED_ID")return {1,changed&&++player_reads>1?998ull:999ull};
        expect(args.size()>=2&&args[1]==999,"full identity for every actor");
        const auto id=args[0];
        if(name=="GET_ENTITY_MODEL")return {id+42};
        if(name=="IS_PED_A_PLAYER")return {id==5};
        if(name=="NETWORK_GET_ENTITY_IS_NETWORKED")return {id==4};
        if(name=="DOES_ENTITY_EXIST"||name=="IS_ENTITY_A_PED")return {1};
        if(name=="IS_ENTITY_A_VEHICLE")return {id==900};
        if(name=="GET_ENTITY_HEALTH")return {80};
        if(name=="GET_ENTITY_COORDS")return {xy_slot(Vec3{static_cast<float>(id),0,0})};
        if(name=="GET_PLAYER_WANTED_LEVEL")return {2};
        if(name=="IS_ENTITY_A_MISSION_ENTITY")return {id==3};
        if(name=="GET_VEHICLE_PED_IS_USING")return (id==2||id==3)?Slots{900,999}:Slots{};
        if(name=="GET_DRIVER_OF_VEHICLE")return {seat_change&&++driver_reads>1?3ull:2ull,999};
        if(name=="GET_MELEE_TARGET_FOR_PED")return id==2?Slots{1,999}:Slots{};
        if(name=="HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY"){
            expect(args.size()==6&&args[3]==999&&args[2]!=id&&!args[4]&&!args[5],"directional pair selectors");
            return {id==1&&args[2]==2};
        }
        if(name=="IS_PED_SHOOTING")return {id==2};
        if(name=="_0xC6083B9EAAA46238"){
            expect(args.size()==4&&!args[2]&&!args[3],"fixed incident selectors");
            return {id==1?111ull:UINT64_MAX};
        }
        if(name=="_0x6CD3654A4EA32D06")return {too_large?256ull:0ull};
        if(name=="_0xCCDE4ED762A365A5")return {id==1};
        if(name=="_0x85BB783A449A3082"){
            expect(args.size()==5&&args[3]==999&&args[2]!=id&&!args[4],"distinct full target");
            return {id==2&&args[2]==1};
        }
        throw std::runtime_error("unexpected native");
    }
};
void run(){
    PoliceObservation study;
    HostApi host{};host.major=1;host.size=sizeof(host);host.game_build=[](){return 1794606036u;};
    host.is_blocked=[](){return 0;};host.world_get_all=enumerate;
    Fake port;
    FeatureQualification q{};q.native_profile_verified=true;
    std::uint64_t now{};
    std::string cheat;
    auto capture=[&](bool allowed=true){now+=250;return study.capture(port,&host,q,now,allowed,[&](const char* id){return id==cheat;});};
    expect(!capture()&&!port.calls,"require study proof");
    q.police_observation_verified=true;
    expect(!capture(false)&&!port.calls,"private opt in");
    port.blocked=true;expect(!capture()&&!port.calls,"checked calls required");port.blocked=false;
    for(auto id:{"world.nocops","wanted.never","player.policeignore","player.god","world.controls.peds.enabled"}){
        cheat=id;expect(!capture()&&!port.calls,"exclude interference");
    }
    cheat.clear();expect(capture(),"quiet capture");
    const auto& actors=std::get<json::Value::Array>(study.snapshot().get("actors")->data);
    expect(actors.size()==3,"skip network and other player");
    expect(actors[1].get("shooting_signal")->boolean(),"shot sample");
    expect(actors[1].get("incident_raw")->number()==-1,"missing incident stays signed");
    expect(actors[2].get("mission")->boolean(),"mark script entity");
    expect(actors[2].get("vehicle")->get("driver")->text()=="2:999","passenger distinct from driver");
    expect(std::get<json::Value::Array>(actors[1].get("aim_candidates")->data).at(0).text()=="1:999","directed pair");
    expect(actors[1].get("melee_target")->text()=="1:999"&&actors[1].get("damage_to_player")->boolean()&&
        !actors[1].get("damage_from_player")->boolean(),"keep both damage directions separate");
    now-=249;expect(!capture()&&json::dump(study.snapshot())=="null","throttled, no stale reply");
    port.too_large=true;expect(!capture(),"reject width");port.too_large=false;
    port.changed=true;expect(!capture(),"generation changed");port.changed=false;
    port.seat_change=true;expect(!capture(),"driver changed");port.seat_change=false;
    port.missing="IS_PED_SHOOTING";expect(!capture(),"unavailable is not false");port.missing.clear();
    corrupt=true;expect(!capture(),"world buffer guard");corrupt=false;
    population=660;port.calls=0;
    expect(capture()&&study.snapshot().get("partial")->boolean()&&port.calls<=520,"bounded partial scan");
    expect(capture()&&study.snapshot().get("page_start")->number()==32,"rotate cursor");
}
}
int main(){try{run();std::cout<<checks<<" synthetic police observation checks passed\n";return 0;}
catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
