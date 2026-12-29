// Presentation only. A centre contact is neither an approved landing nor an impulse.
#pragma once
#include "camera_target_probe.hpp"
namespace mandy {
enum class ReticleSurface:unsigned {Unknown,Miss,Contact,Floor};
class ReticleCueCache {
    CameraProbeFrame source_{};
    Vec3 point_{};
    ReticleSurface kind_{};
    std::uint64_t expires_{};
public:
    void clear(){kind_=ReticleSurface::Unknown;expires_=0;}
    ReticleSurface update(const CameraProbeFrame& view,const CameraProbeSnapshot* result,std::uint64_t now){
        if(result&&result->ray_index==0){
            clear();
            if(!result->observed||!result->guarded||result->status!=2||result->hit>1)return kind_;
            source_=view;point_=result->point;expires_=now+200;
            if(!result->hit)kind_=ReticleSurface::Miss;
            else{
                const auto n=result->normal;
                const auto norm=n.x*n.x+n.y*n.y+n.z*n.z;
                if(!std::isfinite(norm)||std::abs(norm-1.f)>.05f||
                   (view.actor.lo==result->entity.lo&&view.actor.hi==result->entity.hi))return kind_;
                kind_=!result->entity&&n.z>=.6f?ReticleSurface::Floor:ReticleSurface::Contact;
            }
        }
        if(now>=expires_||source_.process!=view.process||source_.model!=view.model||
           source_.actor.lo!=view.actor.lo||source_.actor.hi!=view.actor.hi)clear();
        const auto d=view.direction;
        if(kind_==ReticleSurface::Miss){
            const auto old=source_.direction;
            if(old.x*d.x+old.y*d.y+old.z*d.z<.99996f)clear();
        }else if(kind_!=ReticleSurface::Unknown){
            // Flight can translate the camera by metres between frames.
            // Only keep the old centre contact if it still projects at the dot.
            const Vec3 v{point_.x-view.origin.x,point_.y-view.origin.y,point_.z-view.origin.z};
            const float along=v.x*d.x+v.y*d.y+v.z*d.z;
            const float error=std::hypot(v.x-d.x*along,v.y-d.y*along,v.z-d.z*along);
            if(!std::isfinite(error)||along<=0||error>.05f+.005f*along)clear();
        }
        return kind_;
    }
};
struct ReticleCues {
    std::uint32_t brackets{},dot{};
    bool floor{},grab{};
};
inline ReticleCues reticle_cues(unsigned state,ReticleSurface surface,bool held,bool busy,bool strike,bool travel,bool grab){
    if(held)return {0xb793ffff,0xffffffff,false,false};
    if(busy)return {0xffca49ff,0xffca49ff,false,false};
    const bool contact=surface==ReticleSurface::Contact||surface==ReticleSurface::Floor;
    const bool target=grab&&state==2;
    const bool checking=state==1&&surface==ReticleSurface::Unknown;
    return {target?0x73e6a0ff:checking?0xf1ce79ee:0xe6eef0dd,
        strike&&contact?0x62eaffff:0xffffffff,travel&&surface==ReticleSurface::Floor,target};
}
}
