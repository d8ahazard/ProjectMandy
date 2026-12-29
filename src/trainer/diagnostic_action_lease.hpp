// Original opt-in semantic test lease. Never enables OS keyboard/controller input.
#pragma once
#include <cstdint>
#include <string_view>
namespace mandy {
class DiagnosticActionLease {
public:
    enum Scope : unsigned { Hold=1, Blast=2, Vehicle=4, Model=8, AnimalCombat=16, Reticle=32 };
    void enable(bool enabled){enabled_=enabled;scope_=0;}
    bool enabled()const{return enabled_;}
    bool direct_hold_dispatch(std::string_view verb,std::string_view action)const{
        return enabled_&&verb=="activate"&&action=="sandbox.hold";
    }
    void grant(std::string_view action,bool accepted,std::uint64_t now){
        if(!enabled_||!accepted)return;
        const unsigned scope=action=="sandbox.hold"?Hold:(action=="sandbox.blast"||action=="sandbox.slam")?Blast:(action=="player.animal.attack"||action=="player.animal.charge"||action=="tests.animal.native_attack"||action=="tests.animal.native_melee"||action=="tests.animal.native_fire"||action=="tests.animal.native_hold_on"||action=="tests.animal.attack_spawned")?AnimalCombat:(action=="teleport.reticle"||action=="tests.camera.aim"||action=="sandbox.lightning")?Reticle:
            action=="vehicle.fix"||action=="vehicle.clean"||action=="vehicle.hop"||action=="vehicle.controls.stop"||action=="vehicle.controls.boost"||action=="vehicle.controls.upright"?Vehicle:
            action.starts_with("player.model.0x")||action=="player.model.restore"||action=="player.model.continue"?Model:0;
        if(scope){scope_=scope;started_=now;}
    }
    bool allows(unsigned scope,std::uint64_t now)const{return enabled_&&(scope_&scope)&&now>=started_&&now-started_<15000;}
    std::uint64_t remaining(std::uint64_t now)const{return allows(Hold|Blast|Vehicle|Model|AnimalCombat|Reticle,now)?15000-(now-started_):0;}
    void clear(){scope_=0;}
private:
    bool enabled_{};unsigned scope_{};std::uint64_t started_{};
};
}
