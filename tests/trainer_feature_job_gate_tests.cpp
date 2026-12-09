#include "../src/trainer/feature_job_gate.hpp"
#include <cassert>
int main(){
    using mandy::new_feature_job;
    assert(new_feature_job("weapons.give",true,true,false,true,false));
    assert(new_feature_job("weapons.select.example",true,true,false,true,false));
    assert(new_feature_job("vehicle.select.example",true,true,false,true,false));
    for(auto id:{"vehicle.fix","vehicle.clean","vehicle.controls.stop","vehicle.controls.boost","vehicle.controls.upright"})assert(new_feature_job(id,true,true,false,true,false));
    assert(!new_feature_job("weapons.give",false,true,false,true,false));
    assert(!new_feature_job("weapons.give",true,false,false,true,false));
    assert(!new_feature_job("weapons.give",true,true,true,true,false));
    assert(!new_feature_job("weapons.give",true,true,false,false,false));
    assert(!new_feature_job("weapons.give",true,true,false,true,true));
    for(auto id:{"weapons","status","weapons.ammo","weapons.cancel","weapons.auditbind"})
        assert(!new_feature_job(id,true,true,false,true,false));
}
