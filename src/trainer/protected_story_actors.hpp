// SPDX-License-Identifier: GPL-3.0-or-later
// Read-only protection by persistent identity, never by chosen appearance.
#pragma once
#include "sandbox_motion.hpp"
#include <functional>
#include <stdexcept>
#include <vector>

namespace mandy {
inline constexpr bool story_protected_persona(std::uint32_t persona) {
    return persona==0xd058819fu||persona==0x072b3ff4u;
}
struct StoryProtectionProfile {
    std::uint64_t process{};bool qualified{};
    Entity retained_actor{};std::uint64_t retained_process{};
};
class StoryPowerProtection {
public:
    StoryPowerProtection(NativePort& port,std::function<StoryProtectionProfile()> profile)
        :port_(port),profile_(std::move(profile)){}
    // Called from acquisition AND dispatch. A body/vehicle swap during a pulse
    // cannot rely on a previously accepted target. This never changes health,
    // ownership, invulnerability, tasks or the persistent-character registry.
    std::string block_reason(const SandboxSubject& target) {
        last_failure_.clear();
        try {
            const auto q=profile_?profile_():StoryProtectionProfile{};
            if(!q.qualified||!q.process||target.process!=q.process||!port_.checked_calls_available())
                return "Story-character protection is unavailable; no force applied";
            if(process_!=q.process){process_=q.process;known_actors_.clear();}
            bool protected_target=false;
            for(const auto persona:{0xd058819fu,0x072b3ff4u}) {
                const auto first=read(persona),last=read(persona);
                if(!(first==last))return "Story-character identity changed; no force applied";
                remember(last.actor);
                protected_target=protected_target||same(target.entity,last.actor)||same(target.entity,last.vehicle);
            }
            // A transformed player may retain the original story body. It is
            // protected by its full generation-bound handle, not the animal's
            // model or a pointer carried forward from a previous process.
            if(q.retained_actor&&q.retained_process==q.process) {
                remember(q.retained_actor);
                protected_target=protected_target||same(target.entity,q.retained_actor);
                if(returned("DOES_ENTITY_EXIST",{q.retained_actor.lo,q.retained_actor.hi})[0]&255) {
                    const auto vehicle=slot_value<Entity>(returned("GET_VEHICLE_PED_IS_USING",{q.retained_actor.lo,q.retained_actor.hi,0}));
                    const auto again=slot_value<Entity>(returned("GET_VEHICLE_PED_IS_USING",{q.retained_actor.lo,q.retained_actor.hi,0}));
                    if(vehicle.lo!=again.lo||vehicle.hi!=again.hi)return "Original-player vehicle changed; no force applied";
                    protected_target=protected_target||same(target.entity,vehicle);
                }
            }
            const auto after=profile_?profile_():StoryProtectionProfile{};
            if(!after.qualified||after.process!=q.process||after.retained_process!=q.retained_process||
               after.retained_actor.lo!=q.retained_actor.lo||after.retained_actor.hi!=q.retained_actor.hi)
                return "Story-character protection changed; no force applied";
            for(const auto actor:known_actors_)protected_target=protected_target||same(target.entity,actor);
            return protected_target?"Jason, Lucia and their occupied vehicles are protected from powers":std::string{};
        }catch(const std::exception& error){last_failure_=error.what();return "Story-character readback failed; no force applied";}
        catch(...){last_failure_="Unknown story-character observation failure";return "Story-character readback failed; no force applied";}
    }
    const std::string& last_failure()const{return last_failure_;}
private:
    struct Snapshot {
        Entity reference{},actor{},vehicle{};std::uint64_t model{};
        bool operator==(const Snapshot& b)const {
            return reference.lo==b.reference.lo&&reference.hi==b.reference.hi&&actor.lo==b.actor.lo&&actor.hi==b.actor.hi&&
                vehicle.lo==b.vehicle.lo&&vehicle.hi==b.vehicle.hi&&model==b.model;
        }
    };
    NativePort& port_;std::function<StoryProtectionProfile()> profile_;
    std::uint64_t process_{};std::vector<Entity> known_actors_;
    std::string last_failure_;
    void remember(Entity actor){
        if(!actor||std::any_of(known_actors_.begin(),known_actors_.end(),[&](Entity e){return same(e,actor);}))return;
        if(known_actors_.size()>=64)throw std::runtime_error("Story identity protection capacity exceeded");
        known_actors_.push_back(actor);
    }
    static bool same(Entity a,Entity b){return a&&b&&a.lo==b.lo&&a.hi==b.hi;}
    Slots returned(std::string_view name,std::initializer_list<std::uint64_t> args) {
        const auto r=port_.checked_call(name,args);
        if(r.state!=NativeCallState::Returned)throw std::runtime_error("Story read did not return: "+std::string(name)+" (status "+std::to_string(static_cast<int>(r.state))+")");
        return r.values;
    }
    Snapshot read(std::uint32_t persona) {
        Snapshot s;s.reference=slot_value<Entity>(returned("VI_GET_PERSISTENT_CHARACTER",{persona}));
        if(!s.reference)return s;
        const auto ref=s.reference;
        if(!(returned("_IS_PERSISTENT_CHARACTER_VALID",{ref.lo,ref.hi})[0]&255))return s;
        // This native returns a 32-bit int. The upper half of its ABI cell is
        // not part of that result (including sign extension for Lucia's hash).
        const auto observed_persona=static_cast<std::uint32_t>(returned("VI_GET_PERSCHAR_CHARACTER_HASH",{ref.lo,ref.hi})[0]);
        if(observed_persona!=persona)throw std::runtime_error("Story persona mismatch");
        s.actor=slot_value<Entity>(returned("_GET_PERSCHAR_PED_INDEX",{ref.lo,ref.hi}));
        if(!s.actor)return s;
        // An unloaded/retired persistent body is a known absence, not a
        // transport failure. Keep its exact GUID protected, but do not call
        // actor/vehicle getters on it or disable powers for unrelated targets.
        if(!(returned("DOES_ENTITY_EXIST",{s.actor.lo,s.actor.hi})[0]&255))return s;
        if(!(returned("IS_ENTITY_A_PED",{s.actor.lo,s.actor.hi})[0]&255))throw std::runtime_error("Story actor is not a ped");
        s.model=returned("GET_ENTITY_MODEL",{s.actor.lo,s.actor.hi})[0];
        if(!s.model)throw std::runtime_error("Story model unavailable");
        s.vehicle=slot_value<Entity>(returned("GET_VEHICLE_PED_IS_USING",{s.actor.lo,s.actor.hi,0}));
        return s;
    }
};
}
