#include "../src/trainer/sandbox_test_target.hpp"
#include <iostream>
#include <limits>
#include <stdexcept>
using namespace mandy;
namespace {unsigned checks{};void check(bool value,const char* why){++checks;if(!value)throw std::runtime_error(why);}}
int main(){try{
    const Vec3 player{10,20,5};SandboxView view{{10,18,6.5f},{0,0,0},67};
    auto pose=sandbox_test_target_position(player,view);check(pose&&pose->ray_distance==6&&pose->position.x==10&&pose->position.y==24&&pose->position.z==5,"normal rendered view puts target6m along ray at the observed player origin Z");
    check(std::abs(std::abs(pose->heading)-3.141592653589793f)<.001f,"owned ped faces the player using raw radians");
    view.rotation.z=90;pose=sandbox_test_target_position(player,view);check(pose&&std::abs(pose->position.x-4)<.001f&&pose->position.z==5,"camera yaw uses existing degree-basis helper rather than player body heading");
    view={{10,25,6.5f},{0,0,180},67};pose=sandbox_test_target_position(player,view);check(pose&&pose->ray_distance==8&&std::hypot(pose->position.x-player.x,pose->position.y-player.y)>=3,"frontal idle camera cannot place test ped in the player's body");
    view.rotation.x=-45;check(!sandbox_test_target_position(player,view),"ray far below the body-relative envelope refuses placement without calling it underground");
    view.rotation.x=45;check(!sandbox_test_target_position(player,view),"ray far above the body-relative envelope refuses placement");
    view.rotation.x=90;check(!sandbox_test_target_position(player,view),"near-vertical pitch is rejected before planning");
    view.rotation.x=0;view.position.x=50;check(!sandbox_test_target_position(player,view),"distant cinematic camera cannot create a far-away test actor");
    view.position={10,18,6.5f};view.rotation.z=0;view.fov=0;check(!sandbox_test_target_position(player,view),"invalid view field is rejected");view.fov=67;
    view.rotation.z=std::numeric_limits<float>::quiet_NaN();check(!sandbox_test_target_position(player,view),"non-finite rotation cannot submit a spawn pose");view.rotation.z=0;
    check(!sandbox_test_target_position({100001,20,5},view),"world bounds are enforced");
    view.rotation.x=-10;pose=sandbox_test_target_position(player,view);check(pose&&pose->position.z==player.z&&pose->ray_distance>=5&&pose->ray_distance<=8,"modest downward view retains observed origin Z and bounded ray distance");
    const Vec3 live_player{2060.136474609375f,1580.1484375f,7.231099605560303f};
    const SandboxView live_view{{2061.77099609375f,1578.619384765625f,7.912566184997559f},{-7.841781139373779f,8.987128126136668e-7f,36.61667251586914f},49.55027770996094f};
    pose=sandbox_test_target_position(live_player,live_view);
    check(pose&&pose->ray_distance==6&&pose->position.z==live_player.z,"actual ordinary live view is accepted when the ray passes slightly below the actor origin");
    check(std::hypot(pose->position.x-live_player.x,pose->position.y-live_player.y)>=2.5f,"actual live fixture retains the independent player separation bound");
    std::cout<<checks<<" sandbox test-target geometry checks passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
