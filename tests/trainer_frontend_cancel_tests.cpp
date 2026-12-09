#include "../src/trainer/frontend_cancel.hpp"
#include <iostream>
#include <stdexcept>
#include <vector>
namespace {
int checks=0;void check(bool okay,const char* text){++checks;if(!okay)throw std::runtime_error(text);}
struct Port final:mandy::NativePort {
    struct Call{std::string name;std::vector<std::uint64_t> args;};std::vector<Call> calls;bool exists=true;unsigned fail_at=0;
    bool available(std::string_view name)const override{return exists&&name==mandy::FrontendCancelPulse::native_name;}
    mandy::Slots call(std::string_view name,std::initializer_list<std::uint64_t> args)override{calls.push_back({std::string(name),std::vector<std::uint64_t>(args)});if(fail_at&&calls.size()==fail_at)throw std::runtime_error("synthetic transport fault");return {1,0,0,0};}
};
void test(){
    Port port;mandy::FrontendCancelPulse pulse(port);
    check(!pulse.begin(10,50,false,true,false)&&port.calls.empty(),"diagnostic authorization required");
    check(!pulse.begin(10,50,true,false,false)&&port.calls.empty(),"measured input binding qualification required");
    check(!pulse.begin(10,50,true,true,true)&&port.calls.empty(),"addon menu cannot consume diagnostic cancel");
    check(!pulse.begin(10,0,true,true,false)&&!pulse.begin(10,3001,true,true,false),"duration is strictly1..3000ms");
    check(pulse.begin(100,100,true,true,false),"bounded diagnostic starts without calling native");
    check(!pulse.begin(100,100,true,true,false),"active pulse cannot be extended or repeated");
    pulse.advance(100,true,false);check(port.calls.size()==3&&pulse.frames()==1&&pulse.groups_accepted()==7,"one frame emits only three fixed groups");
    for(unsigned i=0;i<3;++i)check(port.calls[i].name=="SET_CONTROL_VALUE_NEXT_FRAME"&&port.calls[i].args==std::vector<std::uint64_t>{i,mandy::FrontendCancelPulse::action,mandy::fslot(1.f)},"exact ABI uses action hash and float bits");
    pulse.advance(199,true,false);check(port.calls.size()==6&&pulse.active(),"finite hold writes each callback before deadline");
    pulse.advance(200,true,false);check(port.calls.size()==9&&!pulse.active()&&pulse.release_attempted(),"deadline emits one explicit release");
    for(unsigned i=0;i<3;++i)check(port.calls[6+i].args==std::vector<std::uint64_t>{i,mandy::FrontendCancelPulse::action,mandy::fslot(0.f)},"release only zeros the same frontend cancel groups");
    pulse.advance(201,true,false);pulse.cancel(true);check(port.calls.size()==9,"released pulse never repeats a native call");
    check(pulse.begin(300,3000,true,true,false),"maximum3second pulse permitted");pulse.advance(301,true,true);check(!pulse.active()&&pulse.release_attempted(),"opening addon stops and releases diagnostic");
    check(pulse.begin(400,100,true,true,false),"new explicit pulse can start after completed release");auto count=port.calls.size();pulse.advance(401,false,false);check(!pulse.active()&&port.calls.size()==count,"qualification loss never invokes stale binding");
    port.exists=false;check(!pulse.begin(500,100,true,true,false),"missing native refuses before scheduling");port.exists=true;
    check(pulse.begin(600,100,true,true,false),"explicit pulse arms");pulse.cancel(true);check(!pulse.active()&&pulse.release_attempted(),"shutdown can release while script binding is still qualified");
    check(pulse.begin(700,100,true,true,false),"clock regression test arms");pulse.advance(699,true,false);check(!pulse.active(),"clock regression aborts rather than extending deadline");
    check(!pulse.begin(UINT64_MAX-1,3,true,true,false),"overflow cannot extend finite pulse");
    check(pulse.begin(800,100,true,true,false),"fault test arms");port.fail_at=static_cast<unsigned>(port.calls.size()+2);pulse.advance(800,true,false);check(!pulse.active()&&pulse.release_attempted(),"partial emission fault releases all fixed groups once");
}
}
int main(){try{test();std::cout<<checks<<" bounded frontend cancel checks passed\n";return 0;}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
