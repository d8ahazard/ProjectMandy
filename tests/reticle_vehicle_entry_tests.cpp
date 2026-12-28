// SPDX-License-Identifier: GPL-3.0-or-later
#include "../src/trainer/reticle_vehicle_entry.hpp"
#include <iostream>
#include <stdexcept>
#include <vector>
using namespace mandy;
namespace {
unsigned checks{};void check(bool value,const char* why){++checks;if(!value)throw std::runtime_error(why);}
struct Port final:NativePort {
    Entity player{1,2},vehicle{3,4},inside{},occupants[3]{};std::uint64_t actor_model{11},vehicle_model{22};
    int passengers{2};unsigned writes{},seat_checks{};bool network{},dead{},read_failed{},swap_on_recheck{},apply_unknown{},apply_returned{true},human{true};
    NativeCallState outcome{NativeCallState::Returned};std::vector<std::uint64_t> submitted;
    bool available(std::string_view)const override{return true;}
    Slots call(std::string_view name,std::initializer_list<std::uint64_t> args)override{
        const std::vector<std::uint64_t>a(args);Slots out{};
        const auto put=[&](Entity e){std::memcpy(out.data(),&e,16);};
        if(name=="PLAYER_PED_ID")put(player);
        else if(name=="DOES_ENTITY_EXIST"||name=="IS_ENTITY_A_VEHICLE")out[0]=1;
        else if(name=="IS_PED_HUMAN")out[0]=human;
        else if(name=="GET_ENTITY_MODEL")out[0]=a[0]==1?actor_model:vehicle_model;
        else if(name=="IS_ENTITY_DEAD")out[0]=dead;
        else if(name=="NETWORK_GET_ENTITY_IS_NETWORKED")out[0]=network;
        else if(name=="GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS")out[0]=static_cast<std::uint64_t>(passengers);
        else if(name=="GET_VEHICLE_PED_IS_USING"){check(a.size()==3,"current-vehicle ABI includes third zero cell");put(inside);}
        else if(name=="IS_VEHICLE_SEAT_FREE"||name=="GET_PED_IN_VEHICLE_SEAT"){
            check(a.size()==3,"seat query uses actual three-cell ABI, not GTA5 fourth flag");
            const auto seat=static_cast<std::int32_t>(a[2]);check(seat>=-1&&seat<2,"seat enumeration remains bounded");
            if(name=="IS_VEHICLE_SEAT_FREE"){++seat_checks;if(swap_on_recheck&&seat_checks==2)player={8,9};out[0]=!occupants[seat+1];}
            else put(occupants[seat+1]);
        }
        return out;
    }
    NativeCallResult checked_call(std::string_view name,std::initializer_list<std::uint64_t> args)override{
        if(name!="SET_PED_INTO_VEHICLE")return read_failed?NativeCallResult{{},NativeCallState::Failed}:NativeCallResult{call(name,args),NativeCallState::Returned};
        ++writes;submitted.assign(args);check(submitted.size()==5,"entry setter uses full player and vehicle GUIDs plus one seat cell");
        const auto seat=static_cast<std::int32_t>(submitted[4]);
        if(((outcome==NativeCallState::Returned&&apply_returned)||apply_unknown)&&!occupants[seat+1]){occupants[seat+1]={submitted[0],submitted[1]};inside=vehicle;}
        return {{},outcome};
    }
};
ReticleVehicleEntryQualification ready(){return {55,true,true,true};}
}
int main(){try{
    {Port p;ReticleVehicleEntry e(p,ready);check(e.begin(p.vehicle,0)&&p.writes==1&&e.result().seat==-1,"empty driver seat receives one explicit request");check(p.submitted[4]==UINT64_MAX,"driver seat preserves signed minus-one ABI");
     check(!e.begin(p.vehicle,1)&&p.writes==1,"pending intent cannot be resubmitted");e.advance(0);e.advance(100);check(e.active()&&!e.result().verified,"two observations cannot manufacture completion");e.advance(200);check(!e.active()&&e.result().verified&&e.result().ok&&p.writes==1,"three agreeing vehicle and seat reads confirm entry without retry");}
    {Port p;p.occupants[0]={7,8};ReticleVehicleEntry e(p,ready);check(e.begin(p.vehicle,0)&&e.result().seat==0&&p.occupants[0].lo==7,"occupied driver is preserved and first free passenger seat selected");}
    {Port p;for(auto& occupant:p.occupants)occupant={7,8};ReticleVehicleEntry e(p,ready);check(!e.begin(p.vehicle,0)&&p.writes==0,"full vehicle refuses without carjacking an occupant");}
    {Port p;p.passengers=0;ReticleVehicleEntry e(p,ready);check(!e.begin(p.vehicle,0)&&p.writes==0,"ambiguous single-seat or absent-component layout is refused");}
    {Port p;p.passengers=100;ReticleVehicleEntry e(p,ready);check(!e.begin(p.vehicle,0)&&p.writes==0,"unbounded seat count refuses");}
    {Port p;p.network=true;ReticleVehicleEntry e(p,ready);check(!e.begin(p.vehicle,0)&&p.writes==0,"networked player or target refuses");}
    {Port p;p.human=false;ReticleVehicleEntry e(p,ready);check(!e.begin(p.vehicle,0)&&p.writes==0&&e.result().message.find("human")!=std::string::npos,"animal model cannot enter unsupported seat animations");}
    {Port p;ReticleVehicleEntry e(p,[]{return ReticleVehicleEntryQualification{55,true,true,false};});check(!e.begin(p.vehicle,0)&&p.writes==0,"offline host qualification is independent of stubbed network getter");}
    {Port p;p.swap_on_recheck=true;ReticleVehicleEntry e(p,ready);check(!e.begin(p.vehicle,0)&&p.writes==0,"actor handoff during seat discovery refuses before mutation");}
    {Port p;p.read_failed=true;ReticleVehicleEntry e(p,ready);check(!e.begin(p.vehicle,0)&&p.writes==0,"failed getter cannot masquerade as an empty seat");}
    {Port p;p.outcome=NativeCallState::NotSubmitted;ReticleVehicleEntry e(p,ready);check(!e.begin(p.vehicle,0)&&!e.active()&&!e.result().submitted&&p.writes==1,"explicit not-submitted outcome releases only the unentered intent");}
    {Port p;p.apply_returned=false;ReticleVehicleEntry e(p,ready);e.begin(p.vehicle,0);e.advance(0);e.advance(100);e.advance(200);e.advance(3000);check(!e.active()&&!e.result().verified&&!e.result().ok&&p.writes==1,"returned setter plus stable mismatch becomes bounded failure, never automatic retry");}
    {Port p;p.outcome=NativeCallState::Failed;ReticleVehicleEntry e(p,ready);check(e.begin(p.vehicle,0)&&e.active(),"uncertain setter remains pending");e.advance(3000);check(e.active()&&!e.result().verified&&!e.begin(p.vehicle,3001)&&p.writes==1,"unknown deadline cannot authorize replay");e.cancel();check(e.active()&&p.writes==1,"cancellation never invents rollback of a submitted entry");}
    {Port p;p.outcome=NativeCallState::Failed;p.apply_unknown=true;ReticleVehicleEntry e(p,ready);e.begin(p.vehicle,0);e.advance(0);e.advance(100);e.advance(200);check(e.result().verified&&p.writes==1,"actual agreeing readback can reconcile an uncertain setter without resending");}
    {Port p;p.outcome=NativeCallState::Failed;ReticleVehicleEntry e(p,ready);e.begin(p.vehicle,0);e.advance(3000);p.inside=p.vehicle;p.occupants[0]=p.player;e.advance(3100);e.advance(3200);e.advance(3300);check(!e.active()&&e.result().verified&&p.writes==1,"late matching readbacks reconcile after the deadline without another setter");}
    {Port p;p.outcome=NativeCallState::Failed;ReticleVehicleEntry e(p,ready);e.begin(p.vehicle,0);e.cancel();e.advance(100,false);check(e.active()&&p.writes==1,"cancelled intent respects temporary input ownership");p.inside=p.vehicle;p.occupants[0]=p.player;e.advance(200);e.advance(300);e.advance(400);check(e.result().verified&&!e.active()&&p.writes==1,"cancelled submitted intent can still reconcile read-only when allowed");}
    {Port p;p.outcome=NativeCallState::Failed;ReticleVehicleEntry e(p,ready);e.begin(p.vehicle,0);p.player={8,9};e.advance(100);check(!e.active()&&!e.result().verified&&p.writes==1,"two agreeing fresh actor reads abandon the old intent without touching the replacement");check(e.begin(p.vehicle,200)&&p.writes==2&&p.submitted[0]==8,"new player can submit a new explicit intent without replaying the old one");}
    {Port p;ReticleVehicleEntry e(p,ready);e.begin(p.vehicle,0);p.read_failed=true;e.advance(3000);check(e.active()&&!e.result().verified&&p.writes==1,"temporary getter failure stays pending beyond deadline");p.read_failed=false;e.advance(3100);e.advance(3200);e.advance(3300);check(e.result().verified&&p.writes==1,"fresh readbacks after a temporary failure can resolve the same intent");}
    {Port p;p.outcome=NativeCallState::Failed;ReticleVehicleEntry e(p,ready);e.begin(p.vehicle,0);++p.actor_model;e.advance(100);check(!e.active()&&!e.result().verified&&p.writes==1,"confirmed player-model change abandons the old intent without retargeting");}
    {Port p;auto q=ready();p.outcome=NativeCallState::Failed;ReticleVehicleEntry e(p,[&]{return q;});e.begin(p.vehicle,0);q.verified=false;e.advance(3000);check(e.active()&&p.writes==1,"temporary qualification loss does not manufacture a terminal outcome");q.verified=true;++q.process_token;e.advance(3100);check(!e.active()&&!e.result().verified&&p.writes==1,"fresh qualified process identity change abandons only the old intent");}
    std::cout<<checks<<" reticle vehicle-entry checks passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
