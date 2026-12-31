#pragma once
#include "wardrobe_model.hpp"
#include <algorithm>
#include <charconv>
#include <map>
#include <set>
#include <string_view>

namespace mandy {
struct HairChoice {
    std::uint32_t key{},state{};
    bool operator==(const HairChoice&)const=default;
};
inline std::string hair_state_name(std::uint32_t state){
    switch(state){
        case 0x44e21c90:return "Original";
        case 0xc9da2588:return "Tied Up";
        case 0xafb120bb:return "Tied Low";
        default:return {};
    }
}
struct HairStyle {
    std::string name;
    WardrobeBodyTag body{};
    std::vector<HairChoice> variants;
    std::size_t selected{};
    HairChoice choice()const{return variants.at(selected);}
    void cycle(int dir){selected=(selected+(dir<0?variants.size()-1:1))%variants.size();}
};
using HairCatalog=std::map<std::string,HairStyle>;
inline HairCatalog parse_hairstyles(std::string_view raw){
    if(!raw.starts_with("ProjectMandy.Hair.2\n")||raw.size()>384*1024)return {};
    raw.remove_prefix(std::string_view("ProjectMandy.Hair.2\n").size());
    HairCatalog out;
    std::set<std::pair<std::uint32_t,std::uint32_t>> seen;
    while(!raw.empty()){
        const auto end=raw.find('\n');
        if(end<21||end>92||raw[1]!=' '||raw[10]!=' '||raw[19]!=' ' ||(raw.front()!='f'&&raw.front()!='m'))return {};
        const auto body=raw.front()=='f'?WardrobeBodyTag::Female:WardrobeBodyTag::Male;
        auto number=[](std::string_view v){
            std::uint32_t n{};
            auto parsed=std::from_chars(v.data(),v.data()+v.size(),n,16);
            return parsed.ec==std::errc{}&&parsed.ptr==v.data()+v.size()?n:0u;
        };
        const auto key=number(raw.substr(2,8)),state=number(raw.substr(11,8));
        const auto name=raw.substr(20,end-20);
        if(name.front()==' '||name.back()==' '||name.find('~')!=name.npos||
           !std::all_of(name.begin(),name.end(),[](unsigned char c){return c>=32&&c<=126;}))return {};
        if(!key||hair_state_name(state).empty()||!seen.emplace(key,state).second||seen.size()>16384)return {};
        auto& style=out["hairstyle."+std::to_string(key)];
        if(style.variants.empty()&&state!=0x44e21c90)return {};
        if(!style.variants.empty()&&(style.body!=body||style.name!=name))return {};
        style.name=name;
        style.body=body;
        style.variants.push_back({key,state});
        raw.remove_prefix(end+1);
    }
    return out;
}
}
