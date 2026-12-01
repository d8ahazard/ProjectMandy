#include "../src/trainer/actor_target.hpp"
#include <algorithm>
#include <functional>
#include <iostream>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>
using namespace mandy;
namespace {
int checks{};
void check(bool ok,const char* text){++checks;if(!ok)throw std::runtime_error(text);}
struct Fixture final:NativePort {
    static inline Fixture* current{};
    HostApi api{};Entity reference{0x120003,0x11223344},entity{0x860000,0x55667788};
    std::uint64_t model=0xfbf1dae41545b75dull,pointer=0x12345000;
    std::uint32_t persona=0x072b3ff4,selector{};
    bool valid=true,exists=true,ped=true,blocked=false;
    unsigned rounds{},pointer_reads{};std::set<std::string> missing;
    std::vector<std::string> calls;std::function<void(Fixture&)> second_round;
    Fixture(){current=this;api.size=sizeof(api);api.major=1;api.is_blocked=[](){return current->blocked?1:0;};
        api.entity_ptr=[](const Entity* e)->void*{auto& f=*current;++f.pointer_reads;
            check(e&&e->lo==f.entity.lo&&e->hi==f.entity.hi,"host receives the actual resolved Entity16");
            return reinterpret_cast<void*>(static_cast<std::uintptr_t>(f.pointer));};}
    bool available(std::string_view name)const override{return !missing.contains(std::string(name));}
    Slots call(std::string_view name,std::initializer_list<std::uint64_t> values)override{
        calls.emplace_back(name);const std::vector<std::uint64_t> a(values);Slots out{};
        if(name=="VI_GET_PERSISTENT_CHARACTER"){
            check(a==std::vector<std::uint64_t>{0x072b3ff4},"persistent lookup uses exact Jason logical hash");
            if(++rounds==2&&second_round)second_round(*this);
            std::memcpy(out.data(),&reference,sizeof(reference));return out;
        }
        if(name=="_GET_PERSCHAR_OUTFIT"){
            check(a==std::vector<std::uint64_t>{0x072b3ff4},"outfit getter takes one logical persona cell");
            out[0]=selector;return out;
        }
        if(name=="_IS_PERSISTENT_CHARACTER_VALID"||name=="VI_GET_PERSCHAR_CHARACTER_HASH"||name=="_GET_PERSCHAR_PED_INDEX"){
            check(a==std::vector<std::uint64_t>{reference.lo,reference.hi},"persistent getters retain both reference cells");
            if(name=="_IS_PERSISTENT_CHARACTER_VALID")out[0]=valid;
            else if(name=="VI_GET_PERSCHAR_CHARACTER_HASH")out[0]=persona;
            else std::memcpy(out.data(),&entity,sizeof(entity));return out;
        }
        check(a==std::vector<std::uint64_t>{entity.lo,entity.hi},"entity getters retain both Entity16 cells");
        if(name=="DOES_ENTITY_EXIST")out[0]=exists;
        else if(name=="IS_ENTITY_A_PED")out[0]=ped;
        else if(name=="GET_ENTITY_MODEL")out[0]=model;
        else throw std::runtime_error("Unexpected native: "+std::string(name));return out;
    }
    void read_only()const{
        const std::set<std::string> allowed{"VI_GET_PERSISTENT_CHARACTER","_IS_PERSISTENT_CHARACTER_VALID",
            "VI_GET_PERSCHAR_CHARACTER_HASH","_GET_PERSCHAR_PED_INDEX","DOES_ENTITY_EXIST","IS_ENTITY_A_PED",
            "GET_ENTITY_MODEL","_GET_PERSCHAR_OUTFIT"};
        check(std::all_of(calls.begin(),calls.end(),[&](const auto& s){return allowed.contains(s);}),
              "no player getter, creation, force-spawn or mutator native is called");
        check(calls.size()<=16,"resolver has a fixed sixteen-call bound");
    }
};
void success(){Fixture f;std::string why;auto result=resolve_existing_jason(&f.api,f,123,&why);
    check(result.has_value()&&why.empty(),"existing genuine Jason resolves");
    check(result->persona==f.persona&&result->model==f.model&&result->selector==0&&result->ped==f.pointer&&
          result->process_token==123,"actual identity and valid unset selector are retained");
    check(result->reference.hi==f.reference.hi&&result->entity.hi==f.entity.hi&&f.rounds==2&&f.pointer_reads==2,
          "two complete native/pointer resolutions retain reference generations");f.read_only();
    auto changed=*result;changed.process_token=124;check(!same_actor_target(*result,changed),"different process token is a different subject");}
void drift(){
    const std::vector<std::function<void(Fixture&)>> changes={[](auto& f){f.reference.hi^=1;},[](auto& f){f.entity.hi^=1;},
        [](auto& f){f.model^=1;},[](auto& f){f.persona=0xd058819f;},[](auto& f){f.selector=1;},[](auto& f){f.pointer+=16;}};
    for(auto change:changes){Fixture f;f.second_round=change;std::string why;
        check(!resolve_existing_jason(&f.api,f,123,&why)&&!why.empty(),"reference/entity/model/persona/selector/pointer drift refuses");f.read_only();}}
void unavailable(){
    for(const auto name:{"VI_GET_PERSISTENT_CHARACTER","_IS_PERSISTENT_CHARACTER_VALID","VI_GET_PERSCHAR_CHARACTER_HASH",
            "_GET_PERSCHAR_PED_INDEX","DOES_ENTITY_EXIST","IS_ENTITY_A_PED","GET_ENTITY_MODEL","_GET_PERSCHAR_OUTFIT"}){
        Fixture f;f.missing.insert(name);check(!resolve_existing_jason(&f.api,f,123)&&f.calls.empty(),"all bindings preflight before any native call");f.read_only();}
    {Fixture f;f.api.entity_ptr=nullptr;check(!resolve_existing_jason(&f.api,f,123)&&f.calls.empty(),"missing host pointer resolver refuses");}
    {Fixture f;f.api.size=offsetof(HostApi,entity_ptr);check(!resolve_existing_jason(&f.api,f,123)&&f.calls.empty(),"truncated host ABI refuses");}
    {Fixture f;check(!resolve_existing_jason(&f.api,f,0)&&f.calls.empty(),"missing current process token refuses");}
    {Fixture f;f.blocked=true;check(!resolve_existing_jason(&f.api,f,123)&&f.calls.empty(),"blocked host refuses");}
}
void invalid(){
    const std::vector<std::function<void(Fixture&)>> changes={[](auto& f){f.reference={};},[](auto& f){f.valid=false;},
        [](auto& f){f.entity={};},[](auto& f){f.exists=false;},[](auto& f){f.ped=false;},[](auto& f){f.pointer=0;},
        [](auto& f){f.model=0x6b13b6b43f959856ull;},[](auto& f){f.persona=0xd058819f;}};
    for(auto change:changes){Fixture f;change(f);check(!resolve_existing_jason(&f.api,f,123),"missing/invalid/non-ped/wrong identity refuses");f.read_only();}
}
}
int main(){try{success();drift();unavailable();invalid();std::cout<<checks<<" actor target checks passed\n";return 0;}
    catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
