// SPDX-License-Identifier: GPL-3.0-or-later
#include "../src/trainer/lightning.hpp"
#include "../src/trainer/sandbox_motion.hpp"
#include <iostream>
#include <sstream>
#include <vector>
using namespace mandy;
namespace {
int count{};
void check(bool ok){++count;if(!ok)throw std::runtime_error("Lightning check "+std::to_string(count)+" failed");}
struct Sim:NativePort {
    Entity player{12,22},target{41,31};
    Vec3 point{2,19,3};
    unsigned hits{1},status{2},calls{},starts{},polls{};
    bool available_ok{true},fail{},changed{};
    bool available(std::string_view)const override{return available_ok;}
    std::vector<std::uint64_t> submitted;
    Slots call(std::string_view n,std::initializer_list<std::uint64_t> cells)override{
        std::vector<std::uint64_t> a(cells);
        if(n=="PLAYER_PED_ID")return {player.lo,player.hi};
        if(n=="DOES_ENTITY_EXIST")return {1};
        if(n=="GET_ENTITY_MODEL")return {changed?2ull:1ull};
        if(n=="GET_FINAL_RENDERED_CAM_COORD")return {xy_slot({2,4,3}),fslot(3)};
        if(n=="GET_FINAL_RENDERED_CAM_ROT")return {};
        if(n=="START_SHAPE_TEST_LOS_PROBE"){
            ++starts;
            if(a.size()!=8||a[4]!=CameraTargetProbe::collision_mask()||a[5]!=player.lo||a[6]!=player.hi||a[7])return {};
            return {77};
        }
        if(n=="GET_SHAPE_TEST_RESULT"){
            ++polls;
            *reinterpret_cast<unsigned*>(a.at(1))=hits;
            std::memcpy(reinterpret_cast<void*>(a.at(2)),&point,sizeof(point));
            reinterpret_cast<float*>(a.at(3))[2]=1;
            *reinterpret_cast<Entity*>(a.at(4))=target;
            return {status};
        }
        if(n==LightningStrike::native_name){
            ++calls;submitted=a;
            if(fail)throw std::runtime_error("unknown");
            return {};
        }
        throw std::runtime_error("unexpected native");
    }
};
void test(){
    Sim p;LightningStrike strike(p);
    check(!strike.begin(0,11,false)&&!strike.begin(0,0,true)&&!p.starts);
    p.available_ok=false;check(!strike.begin(0,11,true));p.available_ok=true;
    for(auto target:{Entity{},Entity{3,4},Entity{37,81},Entity{24,5},Entity{577,42}}){
        p.target=target;const auto before=p.calls;
        check(strike.begin(1,11,true)&&strike.active());
        check(!strike.begin(2,11,true));p.status=1;strike.advance(3,11,true,true);
        check(strike.active()&&p.calls==before);
        p.status=2;strike.advance(17,11,true,true);strike.advance(19,11,true,true);
        check(strike.submitted()&&p.calls==before+1&&p.submitted==std::vector<std::uint64_t>{xy_slot(p.point),fslot(p.point.z)});
        check(strike.snapshot().entity.lo==target.lo);
    }
    for(int test=0;test<10;++test){
        Sim game;LightningStrike zap(game);check(zap.begin(0,42,true));
        if(test==0)game.target=game.player;
        if(test==1)game.hits=0;
        if(test==2)game.point.x+=10;
        if(test==3)game.status=0;
        if(test==4)game.player.hi++;
        if(test==5)game.changed=true;
        zap.advance(test==6?501:5,test==7?43:42,test!=8,test!=9);
        if(test==1){
            check(zap.active());for(int tick=1;tick<=4;++tick)zap.advance(5+tick*20,42,true,true);
            check(game.starts==5);
        }
        check(!zap.active()&&!zap.submitted()&&!game.calls);
        zap.advance(550,42,true,true);check(!game.calls);
    }
    {Sim missed;LightningStrike fallback(missed);missed.hits=0;
     check(fallback.begin(0,1,true));fallback.advance(20,1,true,true);
     missed.hits=1;missed.point.y=160;fallback.advance(40,1,true,true);
     check(missed.starts==2&&missed.calls==1&&fallback.submitted());}
    {Sim far;LightningStrike bolt(far);far.hits=0;
     check(bolt.begin(0,1,true));check(bolt.snapshot().query_distance_metres==128);
     bolt.advance(30,1,true,true);check(bolt.snapshot().query_distance_metres==512);
     bolt.advance(60,1,true,true);far.hits=1;far.point.y=2004;
     bolt.advance(90,1,true,true);check(far.starts==3&&far.calls==1&&bolt.snapshot().hit_distance_metres==2000);}
    p.fail=true;check(strike.begin(5,11,true));strike.advance(10,11,true,true);strike.advance(12,11,true,true);
    check(!strike.submitted()&&!strike.active()&&p.calls==6);
    SandboxHotkeys keys;
    check(!keys.keyboard(0xdc,true)&&!keys.keyboard(0xdc,false));
    check(keys.set_armed(true));check(keys.keyboard(0xdc,true)&&keys.take()==SandboxHotkeys::Lightning);
    check(keys.keyboard(0xdc,true)&&keys.take()==SandboxHotkeys::None);
    check(keys.keyboard(0xdc,false));
    auto bindings=KeyboardBindings::defaults();std::string why;
    check(!bindings.rebind("sandbox.key.lightning",'U',why));
    check(bindings.rebind("sandbox.key.lightning",0xbe,why));
    // An existing profile gets first claim on the new default key.
    std::istringstream legacy("dash=\\\n");
    auto loaded=KeyboardBindings::defaults();
    check(loaded.load_stream(legacy)&&loaded.get(KeyboardAction::Dash)==0xdc);
    check(loaded.get(KeyboardAction::Lightning)!=0xdc&&loaded.get(KeyboardAction::Lightning)!=0);
    keys.set_keyboard_bindings(bindings);
    check(!keys.keyboard(0xdc,true)&&keys.keyboard(0xbe,true)&&keys.take()==SandboxHotkeys::Lightning);
}
}
int main(){
    try{test();std::cout<<count<<" synthetic lightning checks passed\n";return 0;}
    catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}
}
