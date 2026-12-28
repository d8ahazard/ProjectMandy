#include "../src/trainer/power_contact.hpp"
#include <iostream>
#include <stdexcept>
#include <vector>
using namespace mandy;
unsigned checks{};void check(bool v,const char*m){++checks;if(!v)throw std::runtime_error(m);}
struct Port:NativePort {
    Entity actor{1,2};bool ped{true},player{},network{},fault{},swap{};unsigned writes{};std::uint64_t health{100};
    bool available(std::string_view)const override{return true;}
    Slots call(std::string_view name,std::initializer_list<std::uint64_t> values)override{
        std::vector<std::uint64_t>a(values);Slots out{};
        if(name=="PLAYER_PED_ID")std::memcpy(out.data(),&actor,sizeof(actor));
        else if(name=="DOES_ENTITY_EXIST")out[0]=1;
        else if(name=="GET_ENTITY_MODEL")out[0]=9;
        else if(name=="IS_ENTITY_A_PED")out[0]=ped;
        else if(name=="IS_PED_A_PLAYER")out[0]=player;
        else if(name=="NETWORK_GET_ENTITY_IS_NETWORKED")out[0]=network;
        else if(name=="GET_ENTITY_HEALTH"){out[0]=health;if(swap)++actor.hi;}
        else if(name=="APPLY_DAMAGE_TO_PED"){
            check(a==std::vector<std::uint64_t>{3,4,1,0xffffffffu,1,2,0,0xffffffffu},"victim, one damage point, default component, current attacker and default cause use eight cells");
            ++writes;if(fault)throw std::runtime_error("unknown");--health;
        }
        return out;
    }
};
int main(){try{
    PowerContactProfile q{8,true};Port p;PowerContact contact(p,[&]{return q;});contact.submit({3,4},9,8);check(p.writes==1&&p.health==99,"one attributed contact confirms health change");
    for(int i=0;i<6;++i){Port blocked;blocked.ped=i!=0;blocked.player=i==1;blocked.network=i==2;blocked.swap=i==5;PowerContact c(blocked,[&]{return q;});c.submit({3,4},i==3?10:9,i==4?7:8);check(!blocked.writes,"non-ped, player, network, changed model/process or actor cannot be damaged");}
    Port fault;fault.fault=true;PowerContact uncertain(fault,[&]{return q;});uncertain.submit({3,4},9,8);check(fault.writes==1&&uncertain.message().find("not repeated")!=std::string::npos,"unknown contact does not retry");
    q.verified=false;Port denied;PowerContact unavailable(denied,[&]{return q;});unavailable.submit({3,4},9,8);check(!denied.writes,"unqualified damage stays unavailable");
    std::cout<<checks<<" power-contact checks passed\n";return 0;
}catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}}
