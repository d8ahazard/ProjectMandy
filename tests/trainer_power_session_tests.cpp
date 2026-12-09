#include "../src/trainer/power_session.hpp"
#include <iostream>
#include <stdexcept>
using namespace mandy;
int main(){
    unsigned count{};auto check=[&](bool okay,const char* why){++count;if(!okay)throw std::runtime_error(why);};
    try{
        PowerSession guard;PowerIdentity first{{1,2},3,4,true};
        check(!guard.interrupted(first),"First live actor starts a session");
        check(!guard.interrupted(first),"Stable actor keeps session");
        auto changed=first;changed.entity.hi=9;check(guard.interrupted(changed),"Full entity identity handoff disarms");
        check(!guard.interrupted(changed),"A separate later activation can bind new actor");
        changed.model=10;check(guard.interrupted(changed),"In-place model handoff disarms");
        check(!guard.interrupted(changed),"New activation uses new model");
        changed.process=11;check(guard.interrupted(changed),"Process identity handoff disarms");
        changed.alive=false;check(guard.interrupted(changed),"Death cannot arm powers");
        check(guard.interrupted(std::nullopt),"Unavailable player cannot arm powers");
        check(!guard.interrupted(first),"Valid actor can start again");guard.clear();
        check(!guard.interrupted(PowerIdentity{{20,21},22,23,true}),"Idle reset retains no stale actor authority");
        std::cout<<count<<" power session checks passed\n";return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
