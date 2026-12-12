// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "script_task_status.hpp"
#include "sandbox_motion.hpp"
#include "camera_target_probe.hpp"
#include <functional>
#include <vector>
#include <algorithm>
namespace mandy {
struct AnimalWorldSample {bool available{},truncated{};std::vector<Entity> entities;};
struct AnimalReactionSample {bool available{},complete{},truncated{};unsigned examined{},nearby{},fleeing{},responding{};};
// Combat owns a separate camera query. A seated/attached/otherwise ungrabbable
// person is still a potential combat target; telekinesis eligibility is irrelevant.
class AnimalAttackTarget {
public:
    using World=std::function<AnimalWorldSample()>;using Exclude=std::function<bool(Entity)>;
    explicit AnimalAttackTarget(NativePort& native,World world={},Exclude exclude={}):native_(native),probe_(native),world_(std::move(world)),exclude_(std::move(exclude)){}
    void service(){probe_.service();}
    void cancel(){probe_.cancel();started_=false;refs_.clear();choices_.clear();cursor_=choice_=0;visibility_checks_=0;}
    const AnimalReactionSample& reactions()const{return reactions_;}
    std::size_t candidates()const{return choices_.size();}
    unsigned visibility_checks()const{return visibility_checks_;}
    bool observe(const CameraProbeFrame& frame){scan(frame);return reactions_.complete;}
    std::optional<SandboxSubject> select(const CameraProbeFrame& frame,std::uint64_t now){
        const auto entity=probe_.select(frame,now);
        const auto actor=position(frame.actor);if(!actor)return {};
        if(entity)if(const auto subject=inspect(*entity,frame,*actor);subject&&sandbox_distance(*actor,subject->position)<=12.f*12.f)return subject;
        scan(frame);if(!reactions_.complete)return {};
        for(unsigned budget=0;choice_<choices_.size()&&budget<4;++budget){
            const auto candidate=inspect(choices_[choice_++].second.entity,frame,*actor);if(!candidate||sandbox_distance(*actor,candidate->position)>144.f)continue;
            ++visibility_checks_;
            // The installed wrapper takes two complete GUIDs and two booleans,
            // not the GTA V collision-mask argument. Keep its ordinary0/0 path.
            if(native_.call("HAS_ENTITY_CLEAR_LOS_TO_ENTITY",{frame.actor.lo,frame.actor.hi,candidate->entity.lo,candidate->entity.hi,0,0})[0]&255)return candidate;
        }
        return {};
    }
private:
    NativePort& native_;CameraTargetProbe probe_;World world_;Exclude exclude_;
    std::vector<Entity> refs_;std::vector<std::pair<float,SandboxSubject>> choices_;std::size_t cursor_{},choice_{};bool started_{};
    CameraProbeFrame scope_{};AnimalReactionSample reactions_;unsigned visibility_checks_{};
    std::optional<Vec3> position(Entity e){const auto p=slot_value<Vec3>(native_.call("GET_ENTITY_COORDS",{e.lo,e.hi,1}));return sandbox_position(p)?std::optional<Vec3>{p}:std::nullopt;}
    std::optional<SandboxSubject> inspect(Entity e,const CameraProbeFrame& frame,Vec3 actor){
        if(!e||sandbox_same(e,frame.actor)||(exclude_&&exclude_(e))||!(native_.call("DOES_ENTITY_EXIST",{e.lo,e.hi})[0]&255))return {};
        const auto point=position(e);if(!point||sandbox_distance(actor,*point)>20.f*20.f)return {};
        if(!(native_.call("IS_ENTITY_A_PED",{e.lo,e.hi})[0]&255)||native_.call("IS_PED_A_PLAYER",{e.lo,e.hi})[0]||native_.call("NETWORK_GET_ENTITY_IS_NETWORKED",{e.lo,e.hi})[0])return {};
        const auto health=native_.call("GET_ENTITY_HEALTH",{e.lo,e.hi})[0];if(!health||health>100000)return {};
        const auto model=native_.call("GET_ENTITY_MODEL",{e.lo,e.hi})[0];if(!model)return {};
        return SandboxSubject{e,model,frame.process,*point};
    }
    void scan(const CameraProbeFrame& frame){
        if(!started_){
            started_=true;scope_=frame;reactions_={};const auto sample=world_?world_():AnimalWorldSample{};
            reactions_.available=sample.available;reactions_.truncated=sample.truncated;refs_=sample.entities;
            if(refs_.size()>600){refs_.resize(600);reactions_.truncated=true;}
            if(!sample.available){reactions_.complete=true;return;}
        }
        if(scope_.process!=frame.process||scope_.model!=frame.model||!sandbox_same(scope_.actor,frame.actor)){cancel();reactions_.available=false;reactions_.complete=true;return;}
        if(reactions_.complete)return;
        const auto actor=position(frame.actor);if(!actor)return;
        for(unsigned budget=0;cursor_<refs_.size()&&budget<64;++budget,++cursor_){
            ++reactions_.examined;const auto subject=inspect(refs_[cursor_],frame,*actor);if(!subject)continue;
            ++reactions_.nearby;
            if(native_.call("IS_PED_FLEEING",{subject->entity.lo,subject->entity.hi})[0]&255)++reactions_.fleeing;
            if(native_.call("IS_PED_RESPONDING_TO_THREAT",{subject->entity.lo,subject->entity.hi})[0]&255)++reactions_.responding;
            const Vec3 delta{subject->position.x-frame.origin.x,subject->position.y-frame.origin.y,subject->position.z+.8f-frame.origin.z};
            const auto length=std::sqrt(delta.x*delta.x+delta.y*delta.y+delta.z*delta.z);if(length<.1f)continue;
            const auto dot=(delta.x*frame.direction.x+delta.y*frame.direction.y+delta.z*frame.direction.z)/length;
            const auto distance=std::sqrt(sandbox_distance(*actor,subject->position));
            if(distance<=12.f&&(distance<=6.f||dot>=.7f))choices_.emplace_back(dot-distance*.002f,*subject);
        }
        if(cursor_>=refs_.size()){
            reactions_.complete=true;std::sort(choices_.begin(),choices_.end(),[](const auto&a,const auto&b){return a.first>b.first;});
        }
    }
};
struct AnimalAttackProfile {std::uint64_t process{};bool verified{};std::function<bool(std::uint64_t)> model_supported;};
class AnimalIntimidation {
public:
    AnimalIntimidation(NativePort& native,std::function<AnimalAttackProfile()> profile):native_(native),profile_(std::move(profile)){}
    bool enabled()const{return enabled_;}bool requested()const{return requested_;}
    const std::string& message()const{return message_;}
    bool enable(bool value){
        if(value){const auto q=profile_();if(!q.verified||!q.process||!native_.available("SET_ALL_NEUTRAL_RANDOM_PEDS_FLEE_THIS_FRAME")){message_="Animal intimidation contracts are unavailable for this process";return false;}}
        enabled_=value;requested_=false;message_=value?"Animal intimidation enabled; nearby neutral NPC reactions remain game-controlled":"New intimidation requests stopped; existing NPC reactions finish naturally";return true;
    }
    void advance(std::uint64_t now,bool allowed){
        requested_=false;if(!enabled_||!allowed||now==last_)return;last_=now;
        const auto q=profile_();if(!q.verified||!q.process)return;
        const auto actor=slot_value<Entity>(native_.call("PLAYER_PED_ID",{}));
        if(!actor||!(native_.call("DOES_ENTITY_EXIST",{actor.lo,actor.hi})[0]&255))return;
        const auto model=native_.call("GET_ENTITY_MODEL",{actor.lo,actor.hi})[0];if(!q.model_supported||!q.model_supported(model))return;
        const auto health=native_.call("GET_ENTITY_HEALTH",{actor.lo,actor.hi})[0];if(!health||health>100000)return;
        // This original control is a per-frame request. No relationship groups,
        // story identity, persistent hostility, NPC tasks or wanted level change.
        native_.call("SET_ALL_NEUTRAL_RANDOM_PEDS_FLEE_THIS_FRAME",{actor.lo,actor.hi});requested_=true;
    }
private:NativePort& native_;std::function<AnimalAttackProfile()> profile_;bool enabled_{},requested_{};std::uint64_t last_{};std::string message_{"Animal intimidation is off"};
};
struct AnimalAttackStatus {
    bool active{},targeting{},submitted{},unknown{},melee_observed{},damage_observed{},cancel_submitted{},task_observed{},direct_task{};
    Entity actor{},target{};std::uint64_t model{},target_model{},health_before{},health_after{};
    std::uint32_t input_action{};
    int task_status{7};std::string message{"Animal attack ready when an animal is active"};
};
// Edge-triggered intent; held inputs and reopening a menu never replay attacks.
class AnimalAttackInput {
public:
    bool edge(bool down,bool allowed){const bool pressed=down&&!held_;held_=down;return allowed&&pressed;}
private:bool held_{};
};
// Dedicated alternate binding. Ordinary RT/LMB and RB/B alone are untouched.
class AnimalAttackChord {
public:
    static constexpr std::uint32_t buttons=SandboxHotkeys::PadRB|SandboxHotkeys::PadB;
    struct Result {bool pressed{};std::uint32_t mask{};};
    Result update(std::uint32_t raw,bool allowed){
        const bool edge=edge_.edge((raw&buttons)==buttons,allowed);
        const bool pressed=edge&&!owned_;
        if(pressed)owned_=true;
        const auto mask=owned_?(raw&buttons):0;
        if(!(raw&buttons))owned_=false;
        return {pressed,mask};
    }
private:AnimalAttackInput edge_;bool owned_{};
};
class AnimalAttack {
public:
    using Target=std::function<std::optional<SandboxSubject>()>;
    AnimalAttack(NativePort& native,std::function<AnimalAttackProfile()> profile,Target target):native_(native),profile_(std::move(profile)),target_(std::move(target)){}
    const AnimalAttackStatus& status()const{return status_;}
    bool active()const{return status_.active;}
    bool eligible(){
        const auto q=profile_?profile_():AnimalAttackProfile{};
        if(!q.verified||!q.process)return false;
        for(auto n:{"PLAYER_PED_ID","DOES_ENTITY_EXIST","GET_ENTITY_MODEL","GET_ENTITY_COORDS","GET_ENTITY_HEALTH","IS_ENTITY_A_PED","IS_PED_A_PLAYER","NETWORK_GET_ENTITY_IS_NETWORKED","IS_PED_IN_MELEE_COMBAT","IS_PED_FLEEING","IS_PED_RESPONDING_TO_THREAT","HAS_ENTITY_CLEAR_LOS_TO_ENTITY","SET_CONTROL_VALUE_NEXT_FRAME"})if(!native_.available(n))return false;
        const auto actor=player();return exists(actor)&&health(actor)>0&&q.model_supported&&q.model_supported(model(actor));
    }
    bool begin(std::uint64_t now,bool observe_only=false,bool direct_task=false,
               std::uint32_t control_action=static_cast<std::uint32_t>(engine_hash("INPUT_ATTACK"))){
        if(status_.active){status_.message="Current animal attack observation is still finishing";return false;}
        if(control_action!=static_cast<std::uint32_t>(engine_hash("INPUT_ATTACK"))&&
           control_action!=static_cast<std::uint32_t>(engine_hash("INPUT_MELEE_ATTACK"))&&
           control_action!=static_cast<std::uint32_t>(engine_hash("INPUT_MELEE_FIRE"))&&
           control_action!=static_cast<std::uint32_t>(engine_hash("INPUT_MELEE_ATTACK_HOLD_ON"))){
            status_.message="Animal diagnostic accepts only the four exact registered attack/melee controls";return false;
        }
        if(now<cooldown_){status_.message="Animal attack cooling down";return false;}
        if(!eligible()){status_.message="Animal attack requires a qualified current animal and player input contract";return false;}
        status_={};status_.actor=player();status_.model=model(status_.actor);process_=profile_().process;
        control_action_=control_action;status_.input_action=observe_only||direct_task?0:control_action;
        status_.direct_task=direct_task;
        if(direct_task){
            for(auto name:{"TASK_COMBAT_ANIMAL_CHARGE_PED","GET_SCRIPT_TASK_STATUS","CLEAR_PED_TASKS"})if(!native_.available(name)){status_.message="Direct animal attack contracts are unavailable";return false;}
            if(!script_task_terminal(task())){status_.message="An existing animal charge is still registered; finish or cancel it before another request";return false;}
        }
        observe_only_=observe_only;released_=false;pulse_end_=0;
        status_.active=status_.targeting=true;deadline_=now+(direct_task?2000:4000);next_=0;cooldown_=now+400;
        // A player can attack empty space or props. A missing assisted NPC must
        // never withhold the game input; targeting is read-only evidence only.
        try{if(const auto hit=target_?target_():std::nullopt;hit&&hit->process==process_&&valid_target(hit->entity,hit->model))capture_target(*hit);
            if(direct_task){if(status_.target)submit_task(now);}
            else if(!observe_only_){status_.submitted=status_.unknown=true;pulse_end_=now+220;pulse(1.f);}
        }catch(...){cancel("Animal attack input outcome uncertain; not repeated");return true;}
        status_.message=direct_task?(status_.submitted?"Direct animal attack submitted once; watching actual target health":"Finding a visible nearby NPC for the direct animal attack"):observe_only_?"Watching the game's own attack; no AI task or extra input submitted":"One bounded native attack pulse; optional target observation cannot block it";return true;
    }
    void advance(std::uint64_t now,bool allowed){
        if(!status_.active)return;
        try{
            if(!allowed||!same_actor()||!eligible()||profile_().process!=process_){cancel("Animal attack stopped after menu, focus, actor or qualification change");return;}
            // The game owns animal animation/combat. Never replace physical RT
            // with an AI task or clear the player's tasks to implement a click.
            if(pulse_end_&&!released_){
                if(now<pulse_end_)pulse(1.f);
                else release();
            }
            if(now<next_)return;next_=now+50;
            if(status_.targeting){
                const auto hit=target_?target_():std::nullopt;
                if(hit&&hit->process==process_&&valid_target(hit->entity,hit->model)){capture_target(*hit);if(status_.direct_task)submit_task(now);}
            }
            if(status_.direct_task&&status_.submitted){status_.task_status=task();if(script_task_running_or_scheduled(status_.task_status)){status_.task_observed=true;status_.unknown=false;}else if(script_task_finished_record(status_.task_status))status_.unknown=false;}
            status_.melee_observed=status_.melee_observed||(native_.call("IS_PED_IN_MELEE_COMBAT",{status_.actor.lo,status_.actor.hi})[0]&255)!=0;
            if(status_.target&&exists(status_.target)&&model(status_.target)==status_.target_model){
                status_.health_after=health(status_.target);
                // An initializing spawned NPC may gain its final maximum.
                // Keep the observed baseline rather than miss later damage.
                status_.health_before=std::max(status_.health_before,status_.health_after);
                status_.damage_observed=status_.health_after<status_.health_before;
            }
            if(status_.damage_observed||now>=deadline_){
                cancel(status_.damage_observed?"Target health fell during the animal attack":status_.melee_observed?"Animal melee observed; no target damage confirmed":status_.direct_task&&!status_.submitted?"No visible nearby NPC acquired; direct attack was not submitted":"Animal attack ended; no target damage confirmed");
            }
        }catch(...){cancel("Animal attack outcome uncertain; input was not repeated");}
    }
    void cancel(std::string message){
        if(status_.submitted&&!released_)try{
            const auto q=profile_?profile_():AnimalAttackProfile{};
            if(q.verified&&q.process==process_&&same_actor()){
                if(status_.direct_task){released_=true;const auto current=task();if(current>=0&&current<=2){status_.task_observed=true;status_.cancel_submitted=true;native_.call("CLEAR_PED_TASKS",{status_.actor.lo,status_.actor.hi,0,0});}status_.task_status=task();if(script_task_finished_record(status_.task_status)||(script_task_terminal(status_.task_status)&&status_.task_observed))status_.unknown=false;else if(status_.cancel_submitted){status_.unknown=true;message+="; native task release is not yet confirmed";}}
                else release();
            }
            else{released_=true;message+="; frame overrides stopped after actor/qualification change";}
        }catch(...){released_=true;message+="; frame overrides stopped after release could not be confirmed";}
        status_.active=status_.targeting=false;status_.message=std::move(message);
    }
private:
    NativePort& native_;std::function<AnimalAttackProfile()> profile_;Target target_;AnimalAttackStatus status_;
    std::uint64_t process_{},deadline_{},next_{},cooldown_{},pulse_end_{};bool observe_only_{},released_{};
    std::uint32_t control_action_{static_cast<std::uint32_t>(engine_hash("INPUT_ATTACK"))};
    void capture_target(const SandboxSubject& hit){status_.target=hit.entity;status_.target_model=hit.model;status_.targeting=false;status_.health_before=status_.health_after=health(hit.entity);}
    int task(){return static_cast<int>(native_.call("GET_SCRIPT_TASK_STATUS",{status_.actor.lo,status_.actor.hi,0x16,0})[0]);}
    void submit_task(std::uint64_t now){
        if(status_.submitted)return;
        if(!same_actor()||!script_task_terminal(task())){cancel("Player or registered animal task changed before dispatch");return;}
        status_.submitted=status_.unknown=true;deadline_=now+4000;
        native_.call("TASK_COMBAT_ANIMAL_CHARGE_PED",{status_.actor.lo,status_.actor.hi,status_.target.lo,status_.target.hi,0,0});
    }
    void pulse(float value){const auto okay=native_.call("SET_CONTROL_VALUE_NEXT_FRAME",{0,control_action_,fslot(value)})[0];if(okay&&value>0.f)status_.unknown=false;}
    void release(){released_=true;status_.cancel_submitted=true;pulse(0.f);}
    static bool same(Entity a,Entity b){return a&&b&&sandbox_same(a,b);}
    Entity player(){return slot_value<Entity>(native_.call("PLAYER_PED_ID",{}));}
    bool exists(Entity e){return e&&(native_.call("DOES_ENTITY_EXIST",{e.lo,e.hi})[0]&255);}
    std::uint64_t model(Entity e){return native_.call("GET_ENTITY_MODEL",{e.lo,e.hi})[0];}
    std::uint64_t health(Entity e){const auto h=native_.call("GET_ENTITY_HEALTH",{e.lo,e.hi})[0];return h<=100000?h:0;}
    bool same_actor(){return same(status_.actor,player())&&exists(status_.actor)&&model(status_.actor)==status_.model;}
    bool valid_target(Entity e,std::uint64_t expected){
        if(!exists(e)||same(e,status_.actor)||model(e)!=expected||!health(e)||!(native_.call("IS_ENTITY_A_PED",{e.lo,e.hi})[0]&255)||native_.call("IS_PED_A_PLAYER",{e.lo,e.hi})[0]||native_.call("NETWORK_GET_ENTITY_IS_NETWORKED",{e.lo,e.hi})[0])return false;
        const auto a=slot_value<Vec3>(native_.call("GET_ENTITY_COORDS",{status_.actor.lo,status_.actor.hi,1})),b=slot_value<Vec3>(native_.call("GET_ENTITY_COORDS",{e.lo,e.hi,1}));
        return sandbox_position(a)&&sandbox_position(b)&&sandbox_distance(a,b)<=144.f;
    }
};
}
