#include "../src/trainer/menu_input.hpp"
#include <iostream>
#include <stdexcept>
#include <set>
#include <vector>
namespace {int checks{};void check(bool pass,const char* message){++checks;if(!pass)throw std::runtime_error(message);}}
int main(){try{
    struct Capture:mandy::NativePort {
        bool direct{true},fallback{true};unsigned direct_calls{},fallback_calls{};std::set<std::pair<std::uint64_t,std::uint64_t>> captured;
        bool available(std::string_view name)const override{return name=="DISABLE_CONTROL_ACTION"?direct:name=="UI_DISABLE_MENU_CONTROLS"?fallback:false;}
        mandy::Slots call(std::string_view name,std::initializer_list<std::uint64_t> args)override{
            if(name=="UI_DISABLE_MENU_CONTROLS"){++fallback_calls;check(args.size()==0,"fallback retains zero-argument ABI");}
            else {const std::vector<std::uint64_t> values(args);check(name=="DISABLE_CONTROL_ACTION"&&values.size()==3&&values[0]<=2&&values[2]==1,"capture keeps group/hash/related ABI");++direct_calls;check(captured.emplace(values[0],values[1]).second,"control/group capture is not duplicated");}
            return {};
        }
    };
    Capture capture;mandy::capture_menu_controls(capture);check(capture.direct_calls==126&&capture.fallback_calls==0,"42 distinct registered/compatibility actions use three groups without redundant alias calls");
    for(std::uint64_t group=0;group<3;++group){check(capture.captured.contains({group,0x4d8fb4c1}),"all distinct groups retain measured movement control");check(capture.captured.contains({group,static_cast<std::uint32_t>(mandy::engine_hash("INPUT_FRONTEND_PAUSE"))}),"pause capture retained");}
    for(std::uint64_t group=0;group<3;++group)for(const auto action:{0xac4bd4f1u,0xe30cd707u,0xe6360a8eu,0x9959a6f0u,0x7f8d09b8u,0x620a6c5eu,0xb73bca77u,0xd0842edfu,0xf78d7337u})check(capture.captured.contains({group,action}),"runtime-registered wheel/reload/pickup/camera/context/weapon-cycle action retained in every group");
    for(std::uint64_t group=0;group<3;++group)for(const auto action:{0xa987235fu,0xd2047988u,0x08f8bc6du,0xa1eb1353u,0xc0651d40u,0x8ed92e16u,0xa6b769e9u,0x27a5ebc0u})check(capture.captured.contains({group,action}),"actual combined/directional/script camera-axis hashes captured in all groups with measured related=true ABI");
    Capture fallback;fallback.direct=false;mandy::capture_menu_controls(fallback);check(fallback.fallback_calls==1&&fallback.direct_calls==0,"alias remains available when direct binding is missing");
    Capture absent;absent.direct=absent.fallback=false;mandy::capture_menu_controls(absent);check(absent.fallback_calls==0&&absent.direct_calls==0,"missing bindings never become invented bulk-control calls");
    mandy::MenuInput input;
    input.keyboard(0x0d,true);check(input.take()==0,"closed menu ignores Enter");
    input.show(true,100);input.keyboard(0x0d,true);check(input.take()==0,"opening does not replay a held game key");
    input.keyboard(0x0d,false);input.keyboard(0x0d,true);check(input.take()==mandy::MenuSelect,"fresh Enter selects");
    input.keyboard(0x0d,true);check(input.take()==0,"repeat cannot select twice");
    input.keyboard(0x26,true);input.keyboard(0x68,true);check(input.take()==mandy::MenuUp,"aliases produce one frame action");
    input.keyboard(0x26,false);input.show(false,200);check(input.blocks_game(400),"second captured alias keeps gameplay captured");
    input.keyboard(0x68,false);input.keyboard(0x0d,false);check(!input.blocks_game(400),"all releases restore gameplay");
    input.show(true,500);input.show(false,501);check(input.blocks_game(550),"closing drains the menu release frame");
    check(!input.blocks_game(652),"release delay expires");
    input.keyboard(0x73,true);check(input.take()==mandy::MenuToggle,"F4 works closed");
    input.keyboard(0x73,true);check(input.take()==0,"F4 repeat suppressed");
    input.reset();check(!input.blocks_game(900)&&input.take()==0,"focus reset releases input");
    input.show(true,1000);input.keyboard(0x28,true,1000);check(input.take(1000)==mandy::MenuDown,"fresh navigation acts once");
    check(input.take(1299)==0,"navigation waits for repeat delay");
    check(input.take(1300)==mandy::MenuDown,"held navigation repeats after delay");
    check(input.take(1369)==0&&input.take(1370)==mandy::MenuDown,"navigation repeat is paced");
    input.keyboard(0x0d,true,1400);check(input.take(1400)==mandy::MenuSelect,"fresh select received");
    check((input.take(2000)&mandy::MenuSelect)==0,"held Enter never repeats an action");
    std::cout<<checks<<" menu input checks passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
