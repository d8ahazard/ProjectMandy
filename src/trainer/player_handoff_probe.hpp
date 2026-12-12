// SPDX-License-Identifier: GPL-3.0-or-later
// Original, read-only journal of the qualified player handoff's slot33 relation.
// Observations are diagnostics, never readiness gates or mutation authority.
#pragma once
#include "host_abi.hpp"
#include "measured_task.hpp"
#include <array>
#include <functional>
#include <limits>
#include <sstream>
#include <string>

namespace mandy {
struct PlayerHandoffProbeContext {
    std::uint64_t process_token{},title_base{};
    friend bool operator==(const PlayerHandoffProbeContext&,const PlayerHandoffProbeContext&)=default;
};
struct PlayerHandoffActorProbe {
    Entity guid{};
    std::uint64_t actor{},index_table{},world{},component_pool{},component_stride{},component{},component_head{};
    std::uint32_t uid{},row_stride{};
    std::uint16_t slot{0xffff};
    bool uid_observed{},slot_observed{},component_observed{},stable{};
    std::uint64_t kind_world{},kind_pool{},kind_stride{},kind{};
    std::uint16_t kind_slot{0xffff};std::uint8_t kind_flags{};
    bool kind_slot_observed{},kind_observed{};
    std::string state{"unobserved"};
};
struct PlayerHandoffProbeFrame {
    PlayerHandoffProbeContext context{};
    std::array<PlayerHandoffActorProbe,2> actors{};
    bool context_stable{};
    std::uint64_t player_global{};std::uint32_t player_global_uid{};
    bool player_global_observed{},player_global_uid_observed{},player_global_stable{};
    std::string player_global_state{"unobserved"};
    std::string state{"unavailable"};
};
inline bool handoff_probe_range(std::uint64_t address,std::uint64_t size){
    constexpr std::uint64_t end=0x0000800000000000ULL;
    return address>=0x10000&&size&&address<end&&size<=end-address;
}
template<class T> bool handoff_probe_read(const MemoryReader& read,std::uint64_t address,T& value){
    if(!read||!handoff_probe_range(address,sizeof(T)))return false;
    return read(address,&value,sizeof(T));
}
inline PlayerHandoffActorProbe probe_player_handoff_actor(
    const HostApi* api,const MemoryReader& read,PlayerHandoffProbeContext context,Entity guid){
    PlayerHandoffActorProbe out;out.guid=guid;
    try {
        if(!api||api->major!=1||api->size<offsetof(HostApi,entity_ptr)+sizeof(api->entity_ptr)||!api->entity_ptr||!read){out.state="probe-api-unavailable";return out;}
        if(!guid||!context.process_token||!handoff_probe_range(context.title_base,0xabbeef0)){out.state="probe-context-unavailable";return out;}
        auto resolve=[&](){return reinterpret_cast<std::uintptr_t>(api->entity_ptr(&guid));};
        out.actor=resolve();
        if(!out.actor){out.stable=resolve()==0;out.state=out.stable?"guid-unresolved":"guid-resolution-changed";return out;}
        if(!handoff_probe_range(out.actor,0xa0)){out.state="actor-pointer-out-of-bounds";return out;}
        if(!handoff_probe_read(read,out.actor+0x9c,out.uid)){out.state="uid-read-failed";return out;}
        out.uid_observed=true;
        // This is the exact getter's UID eligibility predicate. No inference
        // about human/animal kind or model compatibility follows from it.
        if((out.uid&0x3e0000)!=0x60000){out.state="uid-type-not-slot33";return out;}
        const auto row_stride_at=context.title_base+0xabbeecc;
        const auto index_table_at=context.title_base+0xabbeed8;
        const auto world_at=context.title_base+0xabbeee8;
        if(!handoff_probe_read(read,row_stride_at,out.row_stride)||!handoff_probe_read(read,index_table_at,out.index_table)){
            out.state="index-globals-read-failed";return out;
        }
        if(out.row_stride<=0x33||out.row_stride>4096||!handoff_probe_range(out.index_table,2)){out.state="index-layout-out-of-bounds";return out;}
        const std::uint64_t index=(static_cast<std::uint64_t>(out.uid&0x1ffff)*out.row_stride+0x33)*2;
        if(index>std::numeric_limits<std::uint64_t>::max()-out.index_table||!handoff_probe_read(read,out.index_table+index,out.slot)){
            out.state="slot-read-failed";return out;
        }
        out.slot_observed=true;
        if(out.slot!=0xffff){
            if(!handoff_probe_read(read,world_at,out.world)||!handoff_probe_range(out.world,0x340)
                ||!handoff_probe_read(read,out.world+0x330,out.component_pool)
                ||!handoff_probe_read(read,out.world+0x338,out.component_stride)){
                out.state="component-layout-read-failed";return out;
            }
            // Original 4DA6578 multiplies by a QWORD pool stride, not u32.
            if(!out.component_stride||out.component_stride>(1ULL<<20)||!handoff_probe_range(out.component_pool,8)){
                out.state="component-layout-out-of-bounds";return out;
            }
            const auto offset=out.component_stride*out.slot;
            if(offset>std::numeric_limits<std::uint64_t>::max()-out.component_pool){out.state="component-address-overflow";return out;}
            out.component=out.component_pool+offset;
            if(!handoff_probe_read(read,out.component,out.component_head)){out.state="component-read-failed";return out;}
            out.component_observed=true;
        }
        std::uint32_t uid_after{},stride_after{};std::uint64_t table_after{};std::uint16_t slot_after{};
        if(!handoff_probe_read(read,out.actor+0x9c,uid_after)||!handoff_probe_read(read,row_stride_at,stride_after)
            ||!handoff_probe_read(read,index_table_at,table_after)||!handoff_probe_read(read,out.index_table+index,slot_after)){
            out.state="identity-reread-failed";return out;
        }
        if(resolve()!=out.actor||uid_after!=out.uid||stride_after!=out.row_stride||table_after!=out.index_table||slot_after!=out.slot){
            out.state="identity-or-slot-changed";return out;
        }
        if(out.component_observed){
            std::uint64_t world_after{},pool_after{},component_stride_after{},head_after{};
            if(!handoff_probe_read(read,world_at,world_after)||!handoff_probe_read(read,out.world+0x330,pool_after)
                ||!handoff_probe_read(read,out.world+0x338,component_stride_after)||!handoff_probe_read(read,out.component,head_after)){
                out.state="component-reread-failed";return out;
            }
            if(world_after!=out.world||pool_after!=out.component_pool||component_stride_after!=out.component_stride||head_after!=out.component_head){
                out.state="component-layout-changed";return out;
            }
        }
        // Exact kind getter4E59150: hexadecimal column0x12 and QWORD
        // pool/stride at world+0x120/+0x128. Raw flags are observations only.
        const auto kind_index=(static_cast<std::uint64_t>(out.uid&0x1ffff)*out.row_stride+0x12)*2;
        if(!handoff_probe_read(read,out.index_table+kind_index,out.kind_slot)){
            out.state="kind-slot-read-failed";return out;
        }
        out.kind_slot_observed=true;
        if(out.kind_slot!=0xffff){
            if(!handoff_probe_read(read,world_at,out.kind_world)||!handoff_probe_range(out.kind_world,0x130)
                ||!handoff_probe_read(read,out.kind_world+0x120,out.kind_pool)
                ||!handoff_probe_read(read,out.kind_world+0x128,out.kind_stride)){
                out.state="kind-layout-read-failed";return out;
            }
            if(!out.kind_stride||out.kind_stride>(1ULL<<20)||!handoff_probe_range(out.kind_pool,1)){
                out.state="kind-layout-out-of-bounds";return out;
            }
            const auto offset=out.kind_stride*out.kind_slot;
            if(offset>std::numeric_limits<std::uint64_t>::max()-out.kind_pool){out.state="kind-address-overflow";return out;}
            out.kind=out.kind_pool+offset;
            if(!handoff_probe_range(out.kind,0x2c)||!handoff_probe_read(read,out.kind+0x2b,out.kind_flags)){
                out.state="kind-flags-read-failed";return out;
            }
            out.kind_observed=true;
        }
        std::uint16_t kind_slot_after{},control_slot_after{};
        if(!handoff_probe_read(read,out.actor+0x9c,uid_after)||!handoff_probe_read(read,row_stride_at,stride_after)
            ||!handoff_probe_read(read,index_table_at,table_after)||!handoff_probe_read(read,out.index_table+kind_index,kind_slot_after)
            ||!handoff_probe_read(read,out.index_table+index,control_slot_after)){
            out.state="kind-identity-reread-failed";return out;
        }
        if(resolve()!=out.actor||uid_after!=out.uid||stride_after!=out.row_stride||table_after!=out.index_table||kind_slot_after!=out.kind_slot||control_slot_after!=out.slot){
            out.state="kind-identity-or-slot-changed";return out;
        }
        if(out.kind_observed){
            std::uint64_t world_after{},pool_after{},stride64_after{};std::uint8_t flags_after{};
            if(!handoff_probe_read(read,world_at,world_after)||!handoff_probe_read(read,out.kind_world+0x120,pool_after)
                ||!handoff_probe_read(read,out.kind_world+0x128,stride64_after)||!handoff_probe_read(read,out.kind+0x2b,flags_after)){
                out.state="kind-reread-failed";return out;
            }
            if(world_after!=out.kind_world||pool_after!=out.kind_pool||stride64_after!=out.kind_stride||flags_after!=out.kind_flags){
                out.state="kind-layout-or-flags-changed";return out;
            }
        }
        out.stable=true;out.state=out.component_observed?"component-observed":"slot33-absent";
    } catch(...) {out.stable=false;out.state="probe-exception";}
    return out;
}
inline PlayerHandoffProbeFrame probe_player_handoff(
    const HostApi* api,const MemoryReader& read,PlayerHandoffProbeContext expected,Entity old_actor,Entity new_actor,
    const std::function<PlayerHandoffProbeContext()>& current){
    PlayerHandoffProbeFrame out;out.context=expected;out.actors[0].guid=old_actor;out.actors[1].guid=new_actor;
    try {
        if(!current||!expected.process_token||!expected.title_base||current()!=expected){out.state="context-unavailable-or-changed";return out;}
        // Capture the game's authoritative current-player pointer independently
        // of GUID resolution. Null is observed absence, not an unreadable UID.
        const auto player_at=expected.title_base+0xab56e38;
        if(handoff_probe_range(expected.title_base,0xab56e40)&&handoff_probe_read(read,player_at,out.player_global)){
            out.player_global_observed=true;
            if(!out.player_global)out.player_global_state="absent";
            else if(handoff_probe_range(out.player_global,0xa0)&&handoff_probe_read(read,out.player_global+0x9c,out.player_global_uid)){
                out.player_global_uid_observed=true;out.player_global_state="observed";
            }else out.player_global_state="uid-read-failed";
        }else out.player_global_state="pointer-read-failed";
        out.actors[0]=probe_player_handoff_actor(api,read,expected,old_actor);
        out.actors[1]=probe_player_handoff_actor(api,read,expected,new_actor);
        std::uint64_t player_after{};std::uint32_t player_uid_after{};
        if(out.player_global_observed&&handoff_probe_read(read,player_at,player_after)){
            if(player_after!=out.player_global)out.player_global_state="pointer-changed";
            else if(!player_after)out.player_global_stable=true;
            else if(out.player_global_uid_observed&&handoff_probe_read(read,player_after+0x9c,player_uid_after)){
                std::uint64_t player_final{};
                if(!handoff_probe_read(read,player_at,player_final))out.player_global_state="pointer-final-read-failed";
                else if(player_final!=out.player_global)out.player_global_state="pointer-changed";
                else {
                    out.player_global_stable=player_uid_after==out.player_global_uid;
                    if(!out.player_global_stable)out.player_global_state="uid-changed";
                }
            }else out.player_global_state="uid-reread-failed";
        }else if(out.player_global_observed)out.player_global_state="pointer-reread-failed";
        out.context_stable=current()==expected;
        out.state=out.context_stable?(out.actors[0].stable&&out.actors[1].stable&&out.player_global_stable?"captured":"partial")
            :"context-changed-during-capture";
    }catch(...){out.state="context-probe-exception";}
    return out;
}
inline std::string player_handoff_probe_trace(const char* phase,const PlayerHandoffProbeFrame& frame){
    // phase and all state strings are internal constants; no user text enters
    // the journal. Addresses are private per-process observations, not profiles.
    std::ostringstream text;
    text<<"Player handoff journal {\"schema\":\"ProjectMandy.PlayerHandoffJournal\",\"version\":1,\"phase\":\""<<phase
        <<"\",\"process_token\":"<<frame.context.process_token<<",\"title_base\":"<<frame.context.title_base
        <<",\"player_global\":"<<frame.player_global<<",\"player_global_uid\":"<<frame.player_global_uid
        <<",\"player_global_observed\":"<<(frame.player_global_observed?"true":"false")
        <<",\"player_global_uid_observed\":"<<(frame.player_global_uid_observed?"true":"false")
        <<",\"player_global_stable\":"<<(frame.player_global_stable?"true":"false")
        <<",\"player_global_state\":\""<<frame.player_global_state<<"\""
        <<",\"context_stable\":"<<(frame.context_stable?"true":"false")<<",\"state\":\""<<frame.state<<"\",\"actors\":[";
    for(std::size_t i=0;i<frame.actors.size();++i){const auto& row=frame.actors[i];if(i)text<<',';
        text<<"{\"role\":\""<<(i?"new":"old")<<"\",\"guid_low\":"<<row.guid.lo<<",\"guid_high\":"<<row.guid.hi
            <<",\"actor\":"<<row.actor<<",\"uid\":"<<row.uid<<",\"row_stride\":"<<row.row_stride<<",\"index_table\":"<<row.index_table
            <<",\"slot33\":"<<row.slot<<",\"world\":"<<row.world<<",\"component_pool\":"<<row.component_pool
            <<",\"component_stride\":"<<row.component_stride<<",\"component\":"<<row.component<<",\"component_head\":"<<row.component_head
            <<",\"kind_slot12\":"<<row.kind_slot<<",\"kind_world\":"<<row.kind_world<<",\"kind_pool\":"<<row.kind_pool
            <<",\"kind_stride\":"<<row.kind_stride<<",\"kind\":"<<row.kind<<",\"kind_flags\":"<<static_cast<unsigned>(row.kind_flags)
            <<",\"kind_slot_observed\":"<<(row.kind_slot_observed?"true":"false")<<",\"kind_observed\":"<<(row.kind_observed?"true":"false")
            <<",\"uid_observed\":"<<(row.uid_observed?"true":"false")<<",\"slot_observed\":"<<(row.slot_observed?"true":"false")
            <<",\"component_observed\":"<<(row.component_observed?"true":"false")<<",\"stable\":"<<(row.stable?"true":"false")
            <<",\"state\":\""<<row.state<<"\"}";
    }
    text<<"]}";return text.str();
}
}
