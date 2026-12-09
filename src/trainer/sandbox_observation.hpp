// Original on-demand readback. Stored observations never authorize mutation.
#pragma once
#include "sandbox_native.hpp"
#include "json.hpp"

namespace mandy {
class SandboxObservationPort {
public:
    virtual ~SandboxObservationPort()=default;
    virtual std::optional<SandboxSubject> player()=0;
    virtual std::optional<SandboxSubject> inspect(Entity)=0;
    virtual std::optional<SandboxView> view()=0;
    virtual std::optional<Vec3> velocity(const SandboxSubject&)=0;
    virtual std::optional<bool> is_ped(const SandboxSubject&){return {};}
    virtual std::optional<bool> ragdoll(const SandboxSubject&){return {};}
    virtual std::optional<std::int32_t> health_raw(const SandboxSubject&){return {};}
};
class NativeSandboxObservationPort final:public SandboxObservationPort {
public:
    using Ready=std::function<bool()>;
    NativeSandboxObservationPort(NativeSandboxPort& sandbox,NativePort& native,Ready ready,Ready velocity_ready,Ready physical_ready={}):sandbox_(sandbox),native_(native),ready_(std::move(ready)),velocity_ready_(std::move(velocity_ready)),physical_ready_(std::move(physical_ready)){}
    std::optional<SandboxSubject> player()override{
        if(!ready()||!native_.available("PLAYER_PED_ID"))return {};
        return sandbox_.inspect(slot_value<Entity>(native_.call("PLAYER_PED_ID",{})));
    }
    std::optional<SandboxSubject> inspect(Entity e)override{return ready()?sandbox_.inspect(e):std::nullopt;}
    std::optional<SandboxView> view()override{return ready()?sandbox_.gameplay_view():std::nullopt;}
    std::optional<Vec3> velocity(const SandboxSubject& s)override{
        if(!ready()||!velocity_ready_||!velocity_ready_()||!native_.available("GET_ENTITY_SPEED_VECTOR"))return {};
        const auto before=inspect(s.entity);if(!before||!same(*before,s))return {};
        const auto value=slot_value<Vec3>(native_.call("GET_ENTITY_SPEED_VECTOR",{s.entity.lo,s.entity.hi,0}));
        const auto after=inspect(s.entity);if(!after||!same(*after,s)||!sandbox_finite(value))return {};
        return value;
    }
    std::optional<bool> is_ped(const SandboxSubject& s)override{
        if(!physical_ready()||!native_.available("IS_ENTITY_A_PED"))return {};
        const auto before=inspect(s.entity);if(!before||!same(*before,s))return {};
        const bool value=(native_.call("IS_ENTITY_A_PED",{s.entity.lo,s.entity.hi})[0]&255)!=0;
        const auto after=inspect(s.entity);return after&&same(*after,s)?std::optional{value}:std::nullopt;
    }
    std::optional<bool> ragdoll(const SandboxSubject& s)override{
        if(!physical_ready()||!native_.available("IS_PED_RAGDOLL")||!native_.available("IS_ENTITY_A_PED"))return {};
        const auto before=inspect(s.entity);if(!before||!same(*before,s))return {};
        if(!(native_.call("IS_ENTITY_A_PED",{s.entity.lo,s.entity.hi})[0]&255))return {};
        const bool value=(native_.call("IS_PED_RAGDOLL",{s.entity.lo,s.entity.hi})[0]&255)!=0;
        const auto after=inspect(s.entity);return after&&same(*after,s)?std::optional{value}:std::nullopt;
    }
    std::optional<std::int32_t> health_raw(const SandboxSubject& s)override{
        if(!physical_ready()||!native_.available("GET_ENTITY_HEALTH"))return {};
        const auto before=inspect(s.entity);if(!before||!same(*before,s))return {};
        // The measured wrapper sign-extends EAX into its return cell. Preserve
        // that raw integer; do not infer a percentage, vitality pool or death.
        const auto value=slot_value<std::int32_t>(native_.call("GET_ENTITY_HEALTH",{s.entity.lo,s.entity.hi}));
        const auto after=inspect(s.entity);return after&&same(*after,s)?std::optional{value}:std::nullopt;
    }
private:
    NativeSandboxPort& sandbox_;NativePort& native_;Ready ready_,velocity_ready_,physical_ready_;
    bool ready()const{return ready_&&ready_();}
    bool physical_ready()const{return ready()&&physical_ready_&&physical_ready_();}
    static bool same(const SandboxSubject&a,const SandboxSubject&b){return sandbox_same(a.entity,b.entity)&&a.model==b.model&&a.process==b.process;}
};
struct SandboxObservedSubject {SandboxSubject pose;std::optional<Vec3> velocity;std::optional<bool> is_ped,ragdoll;std::optional<std::int32_t> health_raw;};
struct SandboxObservation {
    std::uint64_t sequence{},sampled_ms{};bool stable{},target_is_held{};
    std::optional<SandboxObservedSubject> player,target;std::optional<SandboxView> view;
    std::string message{"No explicit physics observation requested"};
};
class SandboxObserver {
public:
    explicit SandboxObserver(SandboxObservationPort& port):port_(port){}
    const SandboxObservation& snapshot()const{return snapshot_;}
    bool capture(std::uint64_t now,std::optional<SandboxSubject> held={}){
        const auto sequence=snapshot_.sequence+1;snapshot_={};snapshot_.sequence=sequence;snapshot_.sampled_ms=now;
        try{
            const auto actor=port_.player();if(!actor||!valid(*actor)){snapshot_.message="Current player readback is unavailable";return false;}
            if(last_target_&&last_target_->process!=actor->process)last_target_.reset();
            if(held&&held->process==actor->process&&valid(*held))last_target_=held;
            snapshot_.target_is_held=held.has_value();snapshot_.player=sample(*actor);
            if(last_target_)snapshot_.target=sample(*last_target_);
            const auto view=port_.view();if(view&&sandbox_position(view->position)&&sandbox_finite(view->rotation)&&std::isfinite(view->fov)&&view->fov>=1&&view->fov<=179)snapshot_.view=view;
            const auto after=port_.player();
            if(!after||!same(*actor,*after)||!snapshot_.player){snapshot_.player.reset();snapshot_.target.reset();snapshot_.view.reset();snapshot_.message="Player identity changed during observation; mixed snapshot rejected";return false;}
            snapshot_.stable=true;
            const bool complete=snapshot_.view&&snapshot_.player->velocity&&(!last_target_||(snapshot_.target&&snapshot_.target->velocity));
            snapshot_.message=complete?"Fresh physics readback captured; observation does not authorize mutation":"Partial physics readback captured; unavailable fields are explicit";
            return true;
        }catch(...){snapshot_.player.reset();snapshot_.target.reset();snapshot_.view.reset();snapshot_.stable=false;snapshot_.message="Physics observation failed; no gameplay mutation was submitted";return false;}
    }
    // An exact submitted blast target is observation history, never a held lease.
    bool capture_observed(std::uint64_t now,const SandboxSubject& subject){
        if(!valid(subject))return false;
        last_target_=subject;return capture(now);
    }
    json::Value json_snapshot()const{
        const auto vec=[](Vec3 v){return json::Value{json::Value::Object{{"x",v.x},{"y",v.y},{"z",v.z}}};};
        const auto subject=[&](const std::optional<SandboxObservedSubject>& s)->json::Value{
            if(!s)return json::Value{};
            return json::Value::Object{{"entity_lo",std::to_string(s->pose.entity.lo)},{"entity_hi",std::to_string(s->pose.entity.hi)},{"model",std::to_string(s->pose.model)},{"process",std::to_string(s->pose.process)},
                {"position",vec(s->pose.position)},{"frozen",s->pose.frozen},{"collision_disabled",s->pose.collision_disabled},{"vehicle",s->pose.vehicle},
                {"world_velocity",s->velocity?vec(*s->velocity):json::Value{}},{"velocity_available",s->velocity.has_value()},
                {"is_ped",s->is_ped?json::Value{*s->is_ped}:json::Value{}},{"ragdoll",s->ragdoll?json::Value{*s->ragdoll}:json::Value{}},
                {"health_raw",s->health_raw?json::Value{static_cast<int>(*s->health_raw)}:json::Value{}},
                {"health_raw_units","GET_ENTITY_HEALTH signed 32-bit result; scale/death not interpreted"}};
        };
        const auto& s=snapshot_;
        return json::Value::Object{{"sequence",std::to_string(s.sequence)},{"sampled_ms",std::to_string(s.sampled_ms)},{"stable",s.stable},{"target_is_held",s.target_is_held},
            {"player",subject(s.player)},{"target",subject(s.target)},
            {"final_rendered_view",s.view?json::Value{json::Value::Object{{"position",vec(s.view->position)},{"rotation_degrees",vec(s.view->rotation)},{"fov",s.view->fov}}}:json::Value{}},
            {"message",s.message},{"on_demand",true},{"mutation_authorized",false}};
    }
private:
    SandboxObservationPort& port_;SandboxObservation snapshot_;std::optional<SandboxSubject> last_target_;
    static bool same(const SandboxSubject&a,const SandboxSubject&b){return sandbox_same(a.entity,b.entity)&&a.model==b.model&&a.process==b.process;}
    static bool valid(const SandboxSubject&s){return s.entity&&s.model&&s.process&&sandbox_position(s.position);}
    std::optional<SandboxObservedSubject> sample(const SandboxSubject& expected){
        const auto before=port_.inspect(expected.entity);if(!before||!same(*before,expected)||!valid(*before))return {};
        const auto velocity=port_.velocity(*before);const auto is_ped=port_.is_ped(*before);
        const auto ragdoll=is_ped&&*is_ped?port_.ragdoll(*before):std::nullopt;
        const auto health=port_.health_raw(*before);const auto after=port_.inspect(expected.entity);
        if(!after||!same(*after,expected)||!valid(*after))return {};
        return SandboxObservedSubject{*after,velocity&&sandbox_finite(*velocity)?velocity:std::nullopt,is_ped,ragdoll,health};
    }
};
}
