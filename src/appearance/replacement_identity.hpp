// Original held-provider replacement policy; no character rows are embedded.
#pragma once
#include <algorithm>
#include <cstdint>
#include <set>
#include <span>
#include <string>
#include <vector>
namespace pm::appearance::replacement_identity {
inline bool supported(std::uint64_t model,std::uint64_t provider){
    return (model==0x95460bfdb3907738ull&&provider==0xd7c0cdffefe7506bull)||
           (model==0x63073d1ee4a0783aull&&provider==0x13ee48c8c9754acfull);
}
inline bool player_model(std::uint64_t model){return model==0x6b13b6b43f959856ull||model==0x95460bfdb3907738ull||model==0x63073d1ee4a0783aull;}
template<class Row,class Kind,class Registered>
bool plan(std::uint64_t model,std::uint32_t persona,std::span<const Row> before,
          std::span<const Row> provider,Kind kind,Registered registered,
          std::vector<Row>& out,std::string& why){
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
    for(const auto& row:before)if(kind(row.category)==2||kind(row.category)==3||(kind(row.category)==0&&!categories.contains(row.category))){
        if(!keys.insert(row.key).second){why="Replacement identity collides with retained clothes or anatomy";out.clear();return false;}out.push_back(row);
    }
    if(out.size()>128){why="Replacement plus retained clothes exceeds the native component bound";out.clear();return false;}
    return true;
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
}
