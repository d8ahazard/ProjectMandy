// Original bounded equivalence for measured existing-Jason clothing resolution.
// Callers supply fresh, registered states with actual owner-bound Source24
// receipts. This never changes a state or authorizes a body-part mutation.
#pragma once
#include <cstdint>
#include <span>
namespace pm::appearance::jason_resolution {
struct State {
    std::uint32_t key{},requested{},selected{},category{},context{},extra{};
    bool registered{},source_owned{};
};
struct Subject {
    std::uint64_t target{},generation{},model{};std::uint32_t persona{},selector{};
    std::span<const State> states;
};
inline const State* unique(const Subject& subject,std::uint32_t key){
    const State* found=nullptr;for(const auto& state:subject.states)if(state.key==key){if(found)return nullptr;found=&state;}return found;
}
inline bool receipt(const State& state){return state.registered&&state.source_owned&&state.requested&&state.selected&&state.context&&state.extra<=1;}
inline bool markers(const Subject& subject){
    constexpr std::uint32_t keys[]{0x1ffa54dc,0xb9bab173,0x25789079},categories[]{0x378ad10c,0x3817131d,0x44925bfd};
    for(unsigned i=0;i<3;++i){const auto* state=unique(subject,keys[i]);if(!state||!receipt(*state)||state->selected!=0x44e21c90||state->category!=categories[i])return false;}return true;
}
inline bool equivalent(const Subject& before,const Subject& after,std::uint32_t key){
    if(!before.target||before.target!=after.target||before.generation!=after.generation||before.model!=0xfbf1dae41545b75dull||after.model!=before.model||
       before.persona!=0x072b3ff4||after.persona!=before.persona||before.selector!=after.selector||before.states.empty()||after.states.empty()||before.states.size()>128||after.states.size()>128||!markers(before)||!markers(after))return false;
    std::uint32_t requested=0,category=0;
    if(key==0x7d49e472){requested=0x339ebdba;category=0x2a7a13a4;}
    if(key==0x76978833){requested=0x44e21c90;category=0x8c8f5410;}
    const auto* a=unique(before,key);const auto* b=unique(after,key);
    if(!requested||!a||!b||!receipt(*a)||!receipt(*b)||a->category!=category||b->category!=category||a->requested!=requested||b->requested!=requested)return false;
    return (a->selected==0x6e40ccf6&&b->selected==requested)||(b->selected==0x6e40ccf6&&a->selected==requested);
}
}
