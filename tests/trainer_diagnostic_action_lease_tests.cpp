#include "../src/trainer/diagnostic_action_lease.hpp"
#include <iostream>
#include <stdexcept>
int main(){
    using L=mandy::DiagnosticActionLease;L lease;unsigned checks{};
    auto check=[&](bool ok){++checks;if(!ok)throw std::runtime_error("diagnostic lease assertion");};
    lease.grant("sandbox.hold",true,100);check(!lease.allows(L::Hold,100));
    check(!lease.direct_hold_dispatch("activate","sandbox.hold"));
    lease.enable(true);check(lease.direct_hold_dispatch("activate","sandbox.hold"));check(!lease.direct_hold_dispatch("status","sandbox.hold"));check(!lease.direct_hold_dispatch("activate","sandbox.noclip"));check(!lease.direct_hold_dispatch("activate","sandbox.armed"));lease.grant("sandbox.hold",false,100);check(!lease.allows(L::Hold,100));
    lease.grant("sandbox.hold",true,100);check(lease.allows(L::Hold,100));check(!lease.allows(L::Blast,100));
    check(!lease.allows(L::Hold,99));check(lease.remaining(14999)==101);check(!lease.allows(L::Hold,15100));
    lease.grant("sandbox.noclip",true,20000);check(!lease.allows(L::Hold,20000));
    lease.grant("sandbox.blast",true,20000);check(lease.allows(L::Blast,20000));check(!lease.allows(L::Hold,20000));
    lease.grant("sandbox.slam",true,20500);check(lease.allows(L::Blast,20500));check(!lease.allows(L::Hold|L::Model|L::Reticle,20500));
    lease.grant("vehicle.fix",true,21000);check(lease.allows(L::Vehicle,21000));check(!lease.allows(L::Blast,21000));
    lease.grant("player.model.status",true,22000);check(!lease.allows(L::Model,22000));
    lease.grant("player.model.0x1234",true,23000);check(lease.allows(L::Model,23000));check(!lease.allows(L::Vehicle,23000));
    lease.clear();check(!lease.remaining(23000));lease.grant("vehicle.hop",true,24000);check(lease.allows(L::Vehicle,24000));
    lease.grant("player.animal.attack",true,25000);check(lease.allows(L::AnimalCombat,25000));check(!lease.allows(L::Model|L::Vehicle|L::Hold|L::Blast,25000));check(!lease.allows(L::AnimalCombat,40000));
    lease.grant("teleport.reticle",true,40001);check(lease.allows(L::Reticle,40001));check(!lease.allows(L::AnimalCombat,40001));
    for(auto key:{"tests.animal.native_attack","tests.animal.native_melee","tests.animal.native_fire","tests.animal.native_hold_on","tests.animal.attack_spawned"}){lease.grant(key,true,40002);check(lease.allows(L::AnimalCombat,40002));check(!lease.allows(L::Hold|L::Blast|L::Vehicle|L::Model|L::Reticle,40002));}
    lease.grant("player.animal.charge",true,40001);check(lease.allows(L::AnimalCombat,40001));check(!lease.allows(L::Model|L::Vehicle|L::Hold|L::Blast,40001));
    lease.enable(false);lease.grant("player.animal.attack",true,41000);check(!lease.allows(L::AnimalCombat,41000));check(!lease.remaining(41000));std::cout<<checks<<" diagnostic lease checks passed\n";
}
