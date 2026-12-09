// Original process-local authority for an explicitly chosen appearance.
#pragma once
#include "session_baseline.hpp"
#include "mandy_identity_policy.hpp"
#include "replacement_identity.hpp"
namespace pm::appearance::intent {
using Identity=session_baseline::Identity;
using Snapshot=session_baseline::Snapshot;
inline bool complete_mandy(std::span<const ProvenanceRow> rows){
    if(!session_baseline::valid_rows(rows))return false;
    for(const auto& part:mandy_identity::core){unsigned found=0;for(const auto& row:rows)
        if(row.key==part.key&&row.category==part.category&&row.state&&row.selected_state)++found;
        if(found!=1)return false;}
    return true;
}
inline bool eligible(const Identity& identity){return identity.ped>=0x10000&&identity.session&&identity.persona==0xd058819f&&
    (identity.handle&0x3e0000)==0x60000&&replacement_identity::player_model(identity.model);}
// Host role proof is not PLAYER_PED_ID proof. The trusted frontend separately
// double-reads the active player before capture/prepare/submit. Same-role checks
// permit new generations; no old actor pointer is redirected into a call.
inline bool same_role(const Identity& wanted,const Identity& actual){return eligible(actual)&&wanted.session==actual.session&&wanted.persona==actual.persona&&replacement_identity::player_model(wanted.model);}
class Store {
public:
    int capture(const Identity& actual,std::span<const ProvenanceRow> rows,std::uint64_t expected,bool native_reference,std::uint64_t& revision,bool qualified_replacement=false){
        revision=0;if(native_reference)return 5;
        if(expected!=snapshot_.token)return 4;
        if(!eligible(actual)||!session_baseline::valid_rows(rows)||(!complete_mandy(rows)&&!qualified_replacement))return 3;
        if(snapshot_.token&&snapshot_.identity.session!=actual.session)return 4;
        if(serial_==UINT64_MAX)return 5;
        Snapshot next{};next.identity=actual;next.count=static_cast<std::uint32_t>(rows.size());
        std::copy(rows.begin(),rows.end(),next.rows.begin());next.token=++serial_;
        snapshot_=next;revision=next.token;return 0;
    }
    const Snapshot* find(std::uint64_t session,std::uint64_t revision)const{return revision&&snapshot_.token==revision&&snapshot_.identity.session==session?&snapshot_:nullptr;}
    bool discard(std::uint64_t session,std::uint64_t revision,bool native_reference){if(native_reference||!find(session,revision))return false;snapshot_={};return true;}
    void clear(){snapshot_={};}
private:Snapshot snapshot_{};std::uint64_t serial_{};
};
}
