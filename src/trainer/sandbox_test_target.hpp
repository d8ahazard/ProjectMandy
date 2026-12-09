// Original bounded geometry recipe for an explicitly requested owned test ped.
// Planning only: no native calls, terrain/LOS guarantee or mutation authority.
#pragma once
#include "sandbox_motion.hpp"
#include <array>

namespace mandy {
struct SpawnPose {Vec3 position{};float heading{},ray_distance{};};
inline std::optional<SpawnPose> sandbox_test_target_position(Vec3 player,const SandboxView& view){
    if(!sandbox_position(player)||!sandbox_position(view.position)||!sandbox_finite(view.rotation)||
        !std::isfinite(view.fov)||view.fov<1||view.fov>179||std::abs(view.rotation.x)>45||std::abs(view.rotation.z)>3600||
        sandbox_distance(player,view.position)>100)return {};
    const auto direction=sandbox_forward(view.rotation);
    if(!sandbox_finite(direction)||std::hypot(direction.x,direction.y)<.5f)return {};
    for(const float distance:std::array{6.f,5.f,7.f,8.f}){
        const auto ray_height=view.position.z+direction.z*distance-player.z;
        // Entity coordinates describe the actor origin, not a terrain/feet
        // height. Keep a body-relative envelope on either side of that origin;
        // neither this envelope nor the supplied Z proves model bounds/ground.
        if(std::abs(ray_height)>1.5f)continue;
        const Vec3 at{view.position.x+direction.x*distance,view.position.y+direction.y*distance,player.z};
        const auto horizontal=std::hypot(at.x-player.x,at.y-player.y);
        if(!sandbox_position(at)||horizontal<2.5f||horizontal>12.f)continue;
        // The qualified ped creation heading is raw radians, not GTA V degrees.
        const auto heading=std::atan2(at.x-player.x,player.y-at.y);
        if(!std::isfinite(heading))continue;
        return SpawnPose{at,heading,distance};
    }
    return {};
}
}
