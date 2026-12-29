// Original host-backed bounded sample; entity-owned script references are borrowed.
#pragma once
#include "force_blast.hpp"
#include "sandbox_native.hpp"
#include "power_contact.hpp"
namespace mandy {
class NativeForceBlastPort final:public ForceBlastPort {
public:
    NativeForceBlastPort(NativeSandboxPort& sandbox,const HostApi* api,NativePort* native=nullptr):sandbox_(sandbox),api_(api),native_(native){}
    void contact(PowerContact* contact){contact_=contact;}
    std::string blocked()const override {if(!api_||api_->major!=1||api_->size<kBaseHostApiSize||!api_->world_get_all)return "Bounded world enumeration is unavailable";return sandbox_.blast_blocked();}
    std::optional<SandboxSubject> current()override{return sandbox_.current();}
    std::optional<SandboxView> view()override{return sandbox_.gameplay_view();}
    std::optional<SandboxSubject> priority_target()override{
        if(!blocked().empty())return {};
        const auto target=sandbox_.power_target();
        return target&&sandbox_.blast_permitted(*target)?target:std::nullopt;
    }
    bool priority_pending()const override{return sandbox_.power_pending();}
    void cancel_priority()override{sandbox_.cancel_power_target();}
    ForceBlastSample sample(unsigned kind,unsigned capacity)override {
        ForceBlastSample result;if(!blocked().empty()||kind>2||!capacity||capacity>force_blast_sample_capacities[kind]){result.reason="World sample contract refused";return result;}
        std::array<Entity,513> refs{};refs[capacity]={0x11773355aabbccddull,0x44221188ccbbffaaull};
        const int total=api_->world_get_all(kind,refs.data(),static_cast<int>(capacity));
        if(total<0||refs[capacity].lo!=0x11773355aabbccddull||refs[capacity].hi!=0x44221188ccbbffaaull){result.reason="World sample unavailable or exceeded its requested capacity";return result;}
        result.available=true;result.population=static_cast<std::size_t>(total);const auto count=std::min<std::size_t>(result.population,capacity);result.entities.assign(refs.begin(),refs.begin()+count);result.truncated=result.population>count;return result;
    }
    ForceBlastPosition coarse_position(Entity e)override {
        if(!native_)return {}; // Older callers retain their full-inspection path.
        if(!e||!blocked().empty()||!native_->available("DOES_ENTITY_EXIST")||!native_->available("GET_ENTITY_COORDS"))return {true,{}};
        if(!(native_->call("DOES_ENTITY_EXIST",{e.lo,e.hi})[0]&255))return {true,{}};
        const auto position=slot_value<Vec3>(native_->call("GET_ENTITY_COORDS",{e.lo,e.hi,1}));
        const float reach=native_->available("GET_ENTITY_MODEL")?extent(native_->call("GET_ENTITY_MODEL",{e.lo,e.hi})[0]):0.f;
        return {true,sandbox_position(position)?std::optional<Vec3>{position}:std::nullopt,reach};
    }
    std::optional<SandboxSubject> inspect(Entity e)override{return sandbox_.inspect(e);}
    float extent(std::uint64_t model)override {
        if(!native_||!model||!native_->available("GET_MODEL_DIMENSIONS"))return 0;
        if(const auto known=extents_.find(model);known!=extents_.end())return known->second;
        // The result writes aligned 16-byte vectors; each has its own canaries.
        struct alignas(16) Vector {float v[4]{};std::uint64_t guard[2]{0x718293a4b5c6d7e8ull,0x1928374655aabbccull};};
        Vector low,high;float value=0;
        try{
            native_->call("GET_MODEL_DIMENSIONS",{model,reinterpret_cast<std::uintptr_t>(low.v),reinterpret_cast<std::uintptr_t>(high.v)});
            const auto intact=[](const Vector& x){return x.guard[0]==0x718293a4b5c6d7e8ull&&x.guard[1]==0x1928374655aabbccull;};
            if(intact(low)&&intact(high)){
                const float dx=(high.v[0]-low.v[0])*.5f,dy=(high.v[1]-low.v[1])*.5f,dz=(high.v[2]-low.v[2])*.5f,radius=std::sqrt(dx*dx+dy*dy+dz*dz);
                if(std::isfinite(radius)&&radius>0)value=std::min(radius,40.f);
            }
        }catch(...){value=0;}
        if(extents_.size()>=4096)extents_.clear();
        extents_.emplace(model,value);return value;
    }
    bool permitted(const SandboxSubject& s)override{return sandbox_.blast_permitted(s);}
    std::string reason()const override{return sandbox_.target_reason();}
    PhysicsPreparationResult prepare(const SandboxSubject& s,std::uint64_t now,std::uint64_t correlation)override{return sandbox_.prepare_blast(s,now,correlation);}
    SandboxSubmission submit(const SandboxSubject& s,Vec3 v)override{const auto result=sandbox_.submit_blast_velocity(s,v);if(result==SandboxSubmission::Submitted&&contact_)contact_->submit(s.entity,s.model,s.process);return result;}
    SandboxSubmission submit_slam(const SandboxSubject& s,Vec3 v)override{const auto result=sandbox_.submit_slam_velocity(s,v);if(result==SandboxSubmission::Submitted&&contact_)contact_->submit(s.entity,s.model,s.process);return result;}
private:PowerContact* contact_{};NativeSandboxPort& sandbox_;const HostApi* api_;NativePort* native_;std::unordered_map<std::uint64_t,float> extents_;
};
}
