// Original host-owned read-only wardrobe snapshot authority. No engine calls.
#pragma once
#include "source_provenance.hpp"
#include "jason_body_resolution.hpp"
namespace pm::appearance::session_baseline {
struct Identity {
    std::uint64_t ped{},model{},session{};std::uint32_t handle{},persona{},selector{};
    bool operator==(const Identity&)const=default;
};
struct Snapshot {Identity identity{};std::array<ProvenanceRow,128> rows{};std::uint32_t count{};std::uint64_t token{};};
inline bool valid_rows(std::span<const ProvenanceRow> rows){
    if(rows.empty()||rows.size()>128)return false;
    for(std::size_t i=0;i<rows.size();++i){const auto& p=rows[i];if(!p.key||!p.state||!p.selected_state||!p.category)return false;
        for(std::size_t j=0;j<i;++j)if(rows[j].key==p.key)return false;
    }return true;
}
// Registration, mapped profile and real actor ownership are independently
// verified by the host before capture. The store never accepts caller UI rows.
class Store {
public:
    int capture(Identity identity,std::span<const ProvenanceRow> rows,std::uint64_t& token){
        token=0;if(identity.ped<0x10000||!identity.model||!identity.session||!identity.persona||
            (identity.handle&0x3e0000)!=0x60000||!valid_rows(rows))return 3;
        for(auto& slot:slots_)if(slot.token&&slot.identity.ped==identity.ped){
            if(slot.identity!=identity)return 4;token=slot.token;return 0;
        }
        for(auto& slot:slots_)if(!slot.token){
            if(serial_==UINT64_MAX)return 5;
            slot={};slot.identity=identity;slot.count=static_cast<std::uint32_t>(rows.size());
            std::copy(rows.begin(),rows.end(),slot.rows.begin());slot.token=++serial_;token=slot.token;return 0;
        }return 5;
    }
    const Snapshot* find(std::uint64_t token,std::uint64_t ped,std::uint64_t session)const{
        for(const auto& slot:slots_)if(token&&slot.token==token&&slot.identity.ped==ped&&slot.identity.session==session)return &slot;
        return nullptr;
    }
    int recapture(std::uint64_t previous,Identity identity,std::span<const ProvenanceRow> rows,std::uint64_t& token,bool native_reference){
        token=0;const auto* old=find(previous,identity.ped,identity.session);
        if(!old)return 3;if(native_reference)return 5;
        if(old->identity!=identity||!valid_rows(rows))return 4;
        if(serial_==UINT64_MAX)return 5;
        Snapshot next{};next.identity=identity;next.count=static_cast<std::uint32_t>(rows.size());
        std::copy(rows.begin(),rows.end(),next.rows.begin());next.token=++serial_;
        for(auto& slot:slots_)if(slot.token==previous){slot=next;token=next.token;return 0;}return 3;
    }
    // Discarding read-only data is not restoration. An active/uncertain native
    // restoration reference prevents discarding its authority until cleanup.
    int discard(std::uint64_t token,std::uint64_t ped,std::uint64_t session,bool native_reference){
        if(!find(token,ped,session))return 3;if(native_reference)return 5;
        for(auto& slot:slots_)if(slot.token==token){slot={};return 0;}return 3;
    }
    void clear(){slots_={};serial_=0;}
private:std::array<Snapshot,2> slots_{};std::uint64_t serial_{};
};
template<class Classify>bool allowed_current(const Snapshot& original,Identity actual,
    std::span<const ProvenanceRow> current,Classify classify){
    if(actual!=original.identity||!valid_rows(current)||!original.count||original.count>128)return false;
    const std::span<const ProvenanceRow> before{original.rows.data(),original.count};
    std::array<jason_resolution::State,128> a{},b{};
    for(std::size_t i=0;i<before.size();++i){const auto p=before[i];a[i]={p.key,p.state,p.selected_state,p.category,p.context,p.extra,true,true};}
    for(std::size_t i=0;i<current.size();++i){const auto p=current[i];b[i]={p.key,p.state,p.selected_state,p.category,p.context,p.extra,true,true};}
    const jason_resolution::Subject old{actual.ped,actual.handle,actual.model,actual.persona,actual.selector,{a.data(),before.size()}},
        now{actual.ped,actual.handle,actual.model,actual.persona,actual.selector,{b.data(),current.size()}};
    auto check=[&](auto from,auto to){for(const auto& p:from){if(classify(p.category)==2)continue;
        const ProvenanceRow* other=nullptr;for(const auto& q:to)if(q.key==p.key)other=&q;
        if(!other||p.category!=other->category||p.state!=other->state)return false;
        if(p.selected_state!=other->selected_state&&!jason_resolution::equivalent(old,now,p.key))return false;
    }return true;};
    return check(before,current)&&check(current,before);
}
}
