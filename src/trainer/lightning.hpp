// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "camera_target_probe.hpp"
#include <stdexcept>

namespace mandy {
// A weather request takes a coordinate, never a ped handle. Use a dedicated
// centre ray so solid scenery occludes targets and a miss cannot use an old hit.
class LightningStrike {
public:
    static constexpr std::string_view native_name="_FORCE_LIGHTNING_FLASH_AT_COORDS";
    explicit LightningStrike(NativePort& port):port_(port),ray_(port,false,true,false){}
    bool active()const{return pending_;}
    bool submitted()const{return submitted_;}
    const std::string& message()const{return message_;}
    const CameraProbeSnapshot& snapshot()const{return ray_.last_result();}
    std::string blocked(bool qualified)const{
        if(!qualified||!port_.checked_calls_available()||!port_.available(native_name))
            return "Lightning and the camera ray require verified game functions";
        if(pending_)return "Lightning is already targeting";
        if(ray_.transport_uncertain())return "Camera probe outcome uncertain";
        if(ray_.draining())return "Previous camera probe is finishing";
        return {};
    }
    bool begin(std::uint64_t now,std::uint64_t process,bool qualified){
        const auto reason=blocked(qualified&&process);
        if(!reason.empty()){if(!pending_)message_=reason;return false;}
        submitted_=false;
        try{
            const auto actor=current_actor();
            const auto origin=slot_value<Vec3>(read("GET_FINAL_RENDERED_CAM_COORD",{}));
            // The rendered camera returns radians in rotation order 2.
            const auto rotation=slot_value<Vec3>(read("GET_FINAL_RENDERED_CAM_ROT",{2}));
            const auto pitch=rotation.x,yaw=rotation.z;
            frame_={actor,model(actor),process,origin,{-std::sin(yaw)*std::cos(pitch),
                    std::cos(yaw)*std::cos(pitch),std::sin(pitch)}};
            if(CameraTargetProbe::ray_distance(frame_)<=0)return finish("Camera view unavailable");
            span_=0;ray_.select_surface(frame_,now,spans_[span_]);
            if(!ray_.pending())return finish(ray_.message());
            started_=now;pending_=true;message_="Checking the first surface under the reticle";
            return true;
        }catch(...){return finish("Camera or player unavailable for lightning");}
    }
    // Call every script tick, even while draining a cancelled handle. A stale
    // handle is consumed only by its original process. No background targeting.
    void advance(std::uint64_t now,std::uint64_t process,bool qualified,bool allowed){
        if(!pending_&&!ray_.draining())return;
        if(!qualified||!process||process!=frame_.process){
            if(pending_)finish("Lightning cancelled after a session change");
            return;
        }
        ray_.service();
        if(!pending_)return;
        if(!allowed||now-started_>500){finish("Lightning cancelled or timed out");return;}
        try{
            if(!ray_.pending()){finish(ray_.message());return;}
            // Fix the point at key-down, including during fast flight. Never
            // substitute the next camera view or a nearby unobserved character.
            const auto hit=ray_.select_surface(frame_,now);
            if(!hit){
                if(ray_.pending())return;
                // A world-length probe can see distant scenery while skipping
                // nearby dynamic bodies. Expand only after a definite miss.
                if(ray_.last_result().rejection=="no-hit"&&
                   span_+1<sizeof(spans_)/sizeof(*spans_)&&
                   spans_[span_]<CameraTargetProbe::ray_distance(frame_)){
                    ray_.select_surface(frame_,now,spans_[++span_]);
                    if(ray_.pending())return;
                }
                finish(ray_.message());return;
            }
            const auto player=current_actor();
            if(!same(player,frame_.actor)||model(player)!=frame_.model||same(hit->entity,player)){
                finish("Player changed or obstructed the strike");return;
            }
            pending_=false;
            const auto result=port_.checked_call(native_name,{xy_slot(hit->point),fslot(hit->point.z)});
            submitted_=result.state==NativeCallState::Returned;
            message_=submitted_?"Lightning requested at the reticle hit":"Lightning was not confirmed. No retry";
        }catch(...){finish("Lightning outcome unavailable. No retry");}
    }
private:
    NativePort& port_;
    CameraTargetProbe ray_;
    CameraProbeFrame frame_{};
    static constexpr float spans_[]{128.f,512.f,4096.f,32768.f,CameraTargetProbe::range()};
    unsigned span_{};
    std::uint64_t started_{};
    bool pending_{},submitted_{};
    std::string message_="Ready";
    static bool same(Entity a,Entity b){return a.lo==b.lo&&a.hi==b.hi;}
    bool finish(std::string reason){pending_=false;ray_.cancel();message_=std::move(reason);return false;}
    Slots read(const char* name,std::initializer_list<std::uint64_t> cells){
        const auto result=port_.checked_call(name,cells);
        if(result.state!=NativeCallState::Returned)throw std::runtime_error("Read unavailable");
        return result.values;
    }
    Entity current_actor(){
        const auto actor=slot_value<Entity>(read("PLAYER_PED_ID",{}));
        if(!actor||!(read("DOES_ENTITY_EXIST",{actor.lo,actor.hi})[0]&255))throw std::runtime_error("Player unavailable");
        return actor;
    }
    std::uint64_t model(Entity actor){
        const auto value=read("GET_ENTITY_MODEL",{actor.lo,actor.hi})[0];
        if(!value)throw std::runtime_error("Player model unavailable");
        return value;
    }
};
}
