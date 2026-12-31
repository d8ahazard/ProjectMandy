#include "../src/trainer/menu_input.hpp"
#include "../src/trainer/menu_layout.hpp"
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
    struct Seat final:mandy::NativePort{
        bool passenger{},lost{},has_control{true};unsigned reads{};
        bool available(std::string_view name)const override{return name!="DISABLE_CONTROL_ACTION"||has_control;}
        mandy::Slots call(std::string_view name,std::initializer_list<std::uint64_t> args)override{
            ++reads;
            if(name=="PLAYER_PED_ID")return {7,9};
            if(name=="GET_VEHICLE_PED_IS_USING")return lost?mandy::Slots{}:mandy::Slots{10,11};
            if(name=="GET_PED_IN_VEHICLE_SEAT"&&args.size()==3&&args.begin()[2]==UINT64_MAX)return {7,passenger?8u:9u};
            throw std::runtime_error("unexpected read");
        }
    } seat;
    check(!mandy::confirmed_menu_driver(seat,false)&&!seat.reads,"no driver reads before qualification");
    check(mandy::confirmed_menu_driver(seat,true),"player confirmed in exact driver seat");
    seat.passenger=true;check(!mandy::confirmed_menu_driver(seat,true),"owner high word change fails closed");
    seat.lost=true;check(!mandy::confirmed_menu_driver(seat,true),"vehicle exit fails closed");
    seat.has_control=false;seat.lost=seat.passenger=false;
    check(!mandy::confirmed_menu_driver(seat,true),"missing selective control native fails closed");
    Capture driving;mandy::capture_menu_controls(driving,true);
    check(driving.direct_calls==117,"driving omits just three controls from each group");
    for(std::uint64_t group=0;group<3;++group)for(auto name:{"INPUT_VEH_ACCELERATE","INPUT_VEH_BRAKE","INPUT_VEH_MOVE_LR"})
        check(!driving.captured.contains({group,static_cast<std::uint32_t>(mandy::engine_hash(name))}),"driver axis remains available");
    mandy::MenuTextInput amount;amount.begin_amount(true);
    amount.keyboard(13,true);check(!amount.take().submitted,"opening Enter cannot also accept a payment");
    amount.keyboard(13,false);
    for(auto key:{0x61,0x6e,0x32})amount.keyboard(key,true);
    check(amount.take().text=="1?2","keypad digits work and decimals cannot silently become a different amount");
    amount.keyboard(0x1b,true);check(amount.take().cancelled,"escape cancels amount entry");amount.end();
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
    input.show(true,660);input.keyboard(0x0d,true,661);input.take(661);input.show(false,662);
    input.reconcile_closed(820,[](unsigned k){return k==0x0d;});
    check(input.blocks_game(820),"do not pass a physically held select through");
    input.reconcile_closed(821,[](unsigned){return false;});
    check(!input.blocks_game(821),"recover a lost release after menu close");
    input.keyboard(0x73,true);check(input.take()==mandy::MenuToggle,"F4 works closed");
    input.keyboard(0x73,true);check(input.take()==0,"F4 repeat suppressed");
    input.reset();check(!input.blocks_game(900)&&input.take()==0,"focus reset releases input");
    input.show(true,1000);input.keyboard(0x28,true,1000);check(input.take(1000)==mandy::MenuDown,"fresh navigation acts once");
    check(input.take(1299)==0,"navigation waits for repeat delay");
    check(input.take(1300)==mandy::MenuDown,"held navigation repeats after delay");
    check(input.take(1369)==0&&input.take(1370)==mandy::MenuDown,"navigation repeat is paced");
    input.keyboard(0x0d,true,1400);check(input.take(1400)==mandy::MenuSelect,"fresh select received");
    check((input.take(2000)&mandy::MenuSelect)==0,"held Enter never repeats an action");
    input.reset();input.keyboard(0x59,true,2001);check(input.take(2001)==0,"closed menu does not capture gameplay Y");
    input.keyboard(0x59,false,2002);input.show(true,2003);input.keyboard(0x59,true,2004);
    check(input.take(2004)==mandy::MenuDetails&&input.blocks_game(2004),"fresh Y opens item details and remains captured");
    check(input.take(2400)==0,"held Y never repeats details navigation");
    input.reset();input.show(true,2100);input.keyboard(0x10,true,2100);input.keyboard(0x27,true,2100);
    check(input.take(2100)==mandy::MenuMoveRight,"Shift+Right moves pane without adjusting a selected value");
    input.keyboard(0x27,false,2150);input.keyboard(0x24,true,2150);
    check(input.take(2150)==mandy::MenuLayoutReset,"Shift+Home resets layout without accepting a menu action");
    input.keyboard(0x10,false,2160);input.keyboard(0x24,false,2161);input.show(false,2170);
    check(!input.blocks_game(2400),"releasing modifier before Home cannot leave input captured");
    check(mandy::MenuLayout::dock(true)+mandy::MenuLayout::wardrobe_width<.32f&&
          mandy::MenuLayout::dock(false)>.68f,"wardrobe docks leave the character clear");
    mandy::MenuLayout layout;layout.move(1000,1000);
    check(layout.x+layout.width<1.f&&layout.y+layout.max_height<1.f,"pane stays completely on screen");
    const auto saved=mandy::json::dump(layout.save());mandy::MenuLayout restored;
    check(restored.load(mandy::json::parse(saved))&&restored.x==layout.x&&restored.y==layout.y,"layout survives exact local JSON round trip");
    const auto before=restored.x;check(!restored.load(mandy::json::parse(R"({"schema":1,"x":"bad","y":0.2})"))&&restored.x==before,"malformed layout does not modify previous position");
    layout.reset();check(layout.x==.175f&&layout.y==.01f,"layout reset restores the chosen default placement");
    std::cout<<checks<<" menu input checks passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
