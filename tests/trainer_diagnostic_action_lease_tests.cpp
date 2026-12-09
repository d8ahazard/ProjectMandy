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
    lease.grant("vehicle.fix",true,21000);check(lease.allows(L::Vehicle,21000));check(!lease.allows(L::Blast,21000));
    lease.grant("player.model.status",true,22000);check(!lease.allows(L::Model,22000));
    lease.grant("player.model.0x1234",true,23000);check(lease.allows(L::Model,23000));check(!lease.allows(L::Vehicle,23000));
    lease.clear();check(!lease.remaining(23000));lease.grant("vehicle.hop",true,24000);check(lease.allows(L::Vehicle,24000));
    lease.enable(false);check(!lease.remaining(24000));std::cout<<checks<<" diagnostic lease checks passed\n";
}
