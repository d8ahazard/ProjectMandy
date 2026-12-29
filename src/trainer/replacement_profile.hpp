// Original configurable appearance target. Recovered catalog data stays local.
#pragma once
#include "json.hpp"
#include <charconv>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace mandy {
struct ReplacementProfile {
    std::string id,label;
    std::uint64_t model{};
    std::uint32_t model_name{},outfit{};
    bool valid() const {
        if(id=="lucia")return label=="Lucia"&&model==0x6b13b6b43f959856ull&&expected_descriptor()==0xe472b6872f6863ddull;
        if((id!="mandy"&&id!="vicki")||label.empty()||label.size()>48||!model||!model_name||!outfit)return false;
        for(const auto c:label)if(static_cast<unsigned char>(c)<32)return false;
        return true;
    }
    std::uint64_t expected_descriptor() const {return (static_cast<std::uint64_t>(model_name)<<32)|outfit;}
};
// Manual return only. Never configured as a startup replacement.
inline ReplacementProfile default_lucia_profile(){return {"lucia","Lucia",0x6b13b6b43f959856ull,0xe472b687u,0x2f6863ddu};}
inline ReplacementProfile default_mandy_profile(){return {"mandy","Mandy",0x95460bfdb3907738ull,0xd7c0cdffu,0xefe7506bu};}
// Small build-specific interoperability identifiers, not a recovered catalog.
inline ReplacementProfile default_vicki_profile(){return {"vicki","Vicki",0x63073d1ee4a0783aull,0x13ee48c8u,0xc9754acfu};}
inline std::optional<ReplacementProfile> parse_replacement_profile(std::string_view text,std::string_view id,std::uint32_t build){
    if(id!="mandy"&&id!="vicki")return {};
    try {
        const auto root=json::parse(text);const auto* version=root.get("version");const auto* stamp=root.get("game_build");const auto* profiles=root.get("profiles");
        if(!version||version->number()!=1||!stamp||stamp->number()!=build||!profiles)return {};
        const auto* p=profiles->get(std::string(id));if(!p)return {};
        auto integer=[&](const char* name,std::uint64_t maximum)->std::uint64_t {
            const auto* v=p->get(name);if(!v)return 0;const auto s=v->text();std::uint64_t n{};const auto start=s.starts_with("0x")?2u:0u;
            const auto r=std::from_chars(s.data()+start,s.data()+s.size(),n,start?16:10);
            return r.ec==std::errc{}&&r.ptr==s.data()+s.size()&&n<=maximum?n:0;
        };
        const auto* label=p->get("label");ReplacementProfile result{std::string(id),label?label->text():std::string{},integer("model",UINT64_MAX),static_cast<std::uint32_t>(integer("model_name",UINT32_MAX)),static_cast<std::uint32_t>(integer("outfit",UINT32_MAX))};
        return result.valid()?std::optional<ReplacementProfile>(std::move(result)):std::nullopt;
    }catch(...){return {};}
}
inline std::optional<ReplacementProfile> resolve_replacement_profile(std::string_view text,std::string_view id,std::uint32_t build){
    if(!text.empty())return parse_replacement_profile(text,id,build);
    if(build!=1794606036)return {};
    if(id=="vicki")return default_vicki_profile();
    if(id=="mandy")return default_mandy_profile();
    return {};
}

}
