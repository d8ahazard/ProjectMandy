// SPDX-License-Identifier: GPL-3.0-or-later
// Original adapter for ScriptHook VI's GPL-licensed native program wrappers.
// The caller supplies fresh process-bound qualification, never catalog authority.
#pragma once
#include "spawn_controller.hpp"
#include "../trainer/measured_task.hpp"

namespace mandy {
struct SpawnHostQualification {
    bool process_verified{},wrapper_verified{},cleanup_verified{};
    std::uint64_t process_token{},entity_task_type{};
    std::uint64_t ped_task_type{},object_task_type{};
};
class HostSpawnAdapter {
public:
    HostSpawnAdapter(const HostApi* api,NativePort& native,MemoryReader read,
        std::function<SpawnHostQualification()> qualification):api_(api),native_(native),read_(std::move(read)),qualification_(std::move(qualification)){}
    SpawnHooks hooks(){return {
        [this](SpawnKind kind){return blocker(kind);},[this](){return owner();},
        [this](std::uint64_t model){if(blocked()||!native_.call("IS_MODEL_VALID",{model})[0])return false;native_.call("REQUEST_MODEL",{model,0});return true;},
        [this](std::uint64_t model){return !blocked()&&native_.call("HAS_MODEL_LOADED",{model})[0]!=0;},
        [this](std::uint64_t model){if(blocked())return false;native_.call("SET_MODEL_AS_NO_LONGER_NEEDED",{model});return true;},
        [this](){return !blocked()&&host_owner_tick_available(api_)&&api_->script_owner_tick()==0;},
        [this](const SpawnRequest& request,std::uint64_t& task){return submit(request,task);},
        [this](std::uint64_t task,std::uint64_t& pin){return !blocked()&&host_strong_pins_available(api_)&&api_->script_object_pin(task,&pin)==0;},
        [this](std::uint64_t task){return observe(task);},
        [this](Entity entity,std::uint64_t model){return exists(entity)&&native_.call("GET_ENTITY_MODEL",{entity.lo,entity.hi})[0]==model;},
        [this](Entity entity){return exists(entity);},[this](Entity entity){return destroy(entity);},
        [this](std::uint64_t pin){return api_&&host_strong_pins_available(api_)&&api_->script_object_unpin(pin)==0;}
    };}
    std::string blocker(SpawnKind kind)const{
        const auto q=qualification();
        if(blocked()||!q.process_verified||!q.process_token)return "Fresh process/native qualification is required";
        if(!q.wrapper_verified||!q.cleanup_verified||!task_type(q,kind))return "Creation wrapper, matching entity Task and owned cleanup are not qualified";
        if(!host_script_call_available(api_)||!host_native_task_available(api_)||!host_owner_tick_available(api_))return "A separately qualified ScriptHook ABI1.10 core is required for safe spawning";
        if(!api_->game_build||api_->game_build()!=1794606036||!read_)return "This creation wrapper requires its qualified game build and read-only observer";
        for(auto name:{"PLAYER_PED_ID","DOES_ENTITY_EXIST","GET_ENTITY_MODEL","IS_MODEL_VALID","REQUEST_MODEL","HAS_MODEL_LOADED","SET_MODEL_AS_NO_LONGER_NEEDED","SET_ENTITY_AS_MISSION_ENTITY"})
            if(!native_.available(name))return std::string("Required binding is unavailable: ")+name;
        if(!native_.available(kind==SpawnKind::Ped?"DELETE_PED":"DELETE_OBJECT"))return "The matching owned-entity cleanup binding is unavailable";
        return {};
    }
private:
    const HostApi* api_;NativePort& native_;MemoryReader read_;std::function<SpawnHostQualification()> qualification_;SpawnKind submitted_kind_{};
    SpawnHostQualification qualification()const{return qualification_?qualification_():SpawnHostQualification{};}
    static std::uint64_t task_type(const SpawnHostQualification& q,SpawnKind kind){return kind==SpawnKind::Ped?q.ped_task_type:q.object_task_type;}
    bool blocked()const{return !api_||!api_->is_blocked||api_->is_blocked()!=0;}
    bool exists(Entity entity){return !blocked()&&entity&&native_.call("DOES_ENTITY_EXIST",{entity.lo,entity.hi})[0]!=0;}
    std::optional<SpawnOwner> owner(){
        const auto q=qualification();if(blocked()||!q.process_verified||!q.process_token)return {};
        const auto player=slot_value<Entity>(native_.call("PLAYER_PED_ID",{}));
        if(!exists(player))return {};
        const auto model=native_.call("GET_ENTITY_MODEL",{player.lo,player.hi})[0];
        if(!model)return {};
        return SpawnOwner{player,model,q.process_token};
    }
    SpawnSubmission submit(const SpawnRequest& request,std::uint64_t& task){
        task=0;if(!blocker(request.kind).empty())return SpawnSubmission::Refused;
        std::array<std::uint64_t,13> args{};args[0]=request.model;args[1]=xy_slot(request.position);args[2]=fslot(request.position.z);
        const bool ped=request.kind==SpawnKind::Ped;
        if(ped){args[3]=fslot(request.heading);args[6]=1;args[10]=1;}
        // Original script wrappers and argument shape documented/tested by the
        // pinned donor. Do not use a raw native call without its Task context.
        const int rc=api_->script_function_call(0x48391b87,ped?0x18247:0x1be38,args.data(),ped?13:10,&task,1);
        submitted_kind_=request.kind;
        if(task)return rc==0?SpawnSubmission::Submitted:SpawnSubmission::Uncertain;
        return rc==-2?SpawnSubmission::NotSubmitted:rc==0?SpawnSubmission::Uncertain:SpawnSubmission::Refused;
    }
    SpawnTaskResult observe(std::uint64_t task){
        const auto q=qualification();std::uint64_t type{},base{};std::uint32_t name{},handle{},closed{},layout{},base_name{},base_handle{};
        auto read=[&](std::uint64_t at,void* out,std::size_t bytes){return read_&&at>=0x10000&&at<=UINT64_MAX-bytes&&read_(at,out,bytes);};
        if(blocked()||!q.process_verified||!q.wrapper_verified||!host_native_task_available(api_)||
            !read(task,&type,8)||type!=task_type(q,submitted_kind_)||!read(type+0x18,&name,4)||name!=(submitted_kind_==SpawnKind::Ped?0x11c49c1cu:0xb03d98fdu)||
            !read(type+0x1c,&handle,4)||handle!=(submitted_kind_==SpawnKind::Ped?0x517u:0x5a3u)||!read(type+0x34,&closed,4)||closed!=0x8000002f||
            !read(type+0x70,&layout,4)||layout!=0x00030020||!read(type+0x20,&base,8)||
            !read(base+0x18,&base_name,4)||base_name!=0x478e07d0||!read(base+0x1c,&base_handle,4)||base_handle!=0x8000002e)
            return {SpawnTaskState::Unavailable,{}};
        std::int32_t done{};if(api_->script_task_is_completed(task,&done)!=0)return {SpawnTaskState::Unavailable,{}};
        if(!done)return {};
        std::uint8_t status{};if(!read(task+0x12,&status,1))return {SpawnTaskState::Unavailable,{}};
        if(status==6||status==7)return {SpawnTaskState::Failed,{}};
        Entity entity{};std::uint64_t after_type{};std::uint8_t after_status{};
        if(status!=5||!read(task+0x28,&entity,sizeof(entity))||!read(task,&after_type,8)||after_type!=type||
            !read(task+0x12,&after_status,1)||after_status!=status)return {SpawnTaskState::Unavailable,{}};
        return {SpawnTaskState::Success,entity};
    }
    bool destroy(Entity entity){
        const auto q=qualification();if(blocked()||!q.cleanup_verified||!exists(entity))return false;
        native_.call("SET_ENTITY_AS_MISSION_ENTITY",{entity.lo,entity.hi,1,1});
        native_.call(submitted_kind_==SpawnKind::Ped?"DELETE_PED":"DELETE_OBJECT",{reinterpret_cast<std::uint64_t>(&entity)});
        return true; // Caller submits once, then requires three absent reads.
    }
};
}
