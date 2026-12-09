// Original host-backed bounded sample; entity-owned script references are borrowed.
#pragma once
#include "force_blast.hpp"
#include "sandbox_native.hpp"
namespace mandy {
class NativeForceBlastPort final:public ForceBlastPort {
public:
    NativeForceBlastPort(NativeSandboxPort& sandbox,const HostApi* api,NativePort* native=nullptr):sandbox_(sandbox),api_(api),native_(native){}
    std::string blocked()const override {if(!api_||api_->major!=1||api_->size<kBaseHostApiSize||!api_->world_get_all)return "Bounded world enumeration is unavailable";return sandbox_.blast_blocked();}
    std::optional<SandboxSubject> current()override{return sandbox_.current();}
    std::optional<SandboxView> view()override{return sandbox_.gameplay_view();}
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
        return {true,sandbox_position(position)?std::optional<Vec3>{position}:std::nullopt};
    }
    std::optional<SandboxSubject> inspect(Entity e)override{return sandbox_.inspect(e);}
    bool permitted(const SandboxSubject& s)override{return sandbox_.blast_permitted(s);}
    std::string reason()const override{return sandbox_.target_reason();}
    PhysicsPreparationResult prepare(const SandboxSubject& s,std::uint64_t now,std::uint64_t correlation)override{return sandbox_.prepare_blast(s,now,correlation);}
    SandboxSubmission submit(const SandboxSubject& s,Vec3 v)override{return sandbox_.submit_blast_velocity(s,v);}
private:NativeSandboxPort& sandbox_;const HostApi* api_;NativePort* native_;
};
}
