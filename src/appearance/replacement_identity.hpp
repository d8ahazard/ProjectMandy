// Original held-provider replacement policy; no character rows are embedded.
#pragma once
#include <algorithm>
#include <cstdint>
#include <set>
#include <span>
#include <string>
#include <vector>
#include <utility>
namespace pm::appearance::replacement_identity {
inline constexpr std::uint64_t donor_model(std::uint64_t provider){
    switch(provider){
        case 0xd7c0cdffefe7506bull:return 0x95460bfdb3907738ull;
        case 0x13ee48c8c9754acfull:return 0x63073d1ee4a0783aull;
        case 0xe472b6872f6863ddull:return 0x6b13b6b43f959856ull;
        default:return 0;
    }
}
inline bool supported(std::uint64_t model,std::uint64_t provider){
    return model && donor_model(provider)==model;
}
inline bool player_model(std::uint64_t model){return model==0x6b13b6b43f959856ull||model==0x95460bfdb3907738ull||model==0x63073d1ee4a0783aull;}
// Some clothing merges leave opaque bytes after the two constructor flags.
// A replacement may retain them only verbatim from the measured actor. Never
// use a caller-supplied tail to define an addition or an identity row.
template<class Row,class Kind>
bool retained_clothing(const Row& row,std::span<const Row> actual,Kind kind){
    return (row.extra&0xffff0000u)!=0&&(row.extra&0xffu)<=1&&((row.extra>>8)&0xffu)<=1&&
        kind(row.category)==2&&std::count(actual.begin(),actual.end(),row)==1;
}
template<class Row,class Kind> bool core_matches(std::span<const Row> actual,std::span<const Row> provider,Kind kind){
    unsigned wanted=0;bool head=false,hair=false;
    for(const auto& row:provider)if(kind(row.category)!=2&&kind(row.category)!=3){
        ++wanted;head|=row.category==0x378ad10c;hair|=row.category==0x864b03ae;
        if(std::count(actual.begin(),actual.end(),row)!=1)return false;
    }
    for(const auto& row:actual)if(kind(row.category)!=2&&kind(row.category)!=3&&std::count(provider.begin(),provider.end(),row)!=1){
        // An unknown category absent from the donor is preserved, never
        // silently reclassified as disposable old character identity.
        if(kind(row.category)!=0||std::any_of(provider.begin(),provider.end(),[&](const auto& donor){return donor.category==row.category;}))return false;
    }
    return wanted>=3&&head&&hair;
}
// A replacement can introduce decorations in otherwise unclassified slots.
// Track only the exact rows added by that provider. Unrelated actor rows,
// garments and body details never gain removal authority here.
template<class Row> struct IntroducedDetails {
    std::vector<Row> core,added;
    template<class Kind> bool matches(std::span<const Row> actual,Kind kind)const{
        if(added.empty())return false;
        for(const auto& row:core)if(std::count(actual.begin(),actual.end(),row)!=1)return false;
        return core_matches(actual,std::span<const Row>{core},kind);
    }
    template<class Kind> void remember(std::span<const Row> before,std::span<const Row> source,Kind kind){
        const bool continuing=matches(before,kind);
        std::vector<Row> next;
        for(const auto& row:source)if(kind(row.category)==0&&
           (std::count(before.begin(),before.end(),row)==0||(continuing&&std::count(added.begin(),added.end(),row)==1)))
            next.push_back(row);
        core.clear();
        for(const auto& row:source)if(kind(row.category)!=2&&kind(row.category)!=3)core.push_back(row);
        added=std::move(next);
    }
};
template<class Row,class Kind,class Registered>
bool plan(std::uint64_t model,std::uint32_t persona,std::span<const Row> before,
          std::span<const Row> provider,Kind kind,Registered registered,
          std::vector<Row>& out,std::string& why,const IntroducedDetails<Row>* prior=nullptr){
    out.clear();why.clear();
    if(persona!=0xd058819f||!player_model(model)||before.empty()||before.size()>128||provider.empty()||provider.size()>128){why="Replacement requires the current logical Lucia and a bounded genuine provider";return false;}
    const auto valid=[&](std::span<const Row> rows){std::set<std::uint32_t> keys;for(const auto& row:rows)
        if(!row.key||!row.state||!row.selected_state||!row.category||!keys.insert(row.key).second||!registered(row))return false;return true;};
    if(!valid(before)||!valid(provider)){why="Replacement source definitions are stale or duplicated";return false;}
    bool head=false,hair=false;std::set<std::uint32_t> keys,categories;
    for(const auto& row:provider)if(kind(row.category)!=2&&kind(row.category)!=3){
        out.push_back(row);keys.insert(row.key);categories.insert(row.category);head|=row.category==0x378ad10c;hair|=row.category==0x864b03ae;
    }
    if(out.size()<3||!head||!hair){why="Provider has no complete head, body and hair source selection";out.clear();return false;}
    const bool matched=prior&&prior->matches(before,kind);
    for(const auto& row:before)if(kind(row.category)==2||kind(row.category)==3||(kind(row.category)==0&&!categories.contains(row.category))){
        if(matched&&kind(row.category)==0&&std::count(prior->added.begin(),prior->added.end(),row)==1)continue;
        if(!keys.insert(row.key).second){why="Replacement identity collides with retained clothes or anatomy";out.clear();return false;}out.push_back(row);
    }
    if(out.size()>128){why="Replacement plus retained clothes exceeds the native component bound";out.clear();return false;}
    return true;
}
}
