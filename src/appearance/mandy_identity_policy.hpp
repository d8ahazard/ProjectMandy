// Original narrow permission for Mandy appearance; identifiers are ABI interop only.
#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <span>
#include <string>

namespace pm::appearance::mandy_identity {
struct CorePart {std::uint32_t key,category;};
inline constexpr std::uint32_t base_state=0x44e21c90;
// The visually qualified Mandy full preset, excluding all seven clothing parts.
// Every key/category pair must be revalidated in the current title registry.
inline constexpr std::array<CorePart,32> core{{
    {0xda41b1ae,0x378ad10c},
    {0x9342c964,0xea24b45e},
    {0xadb206b7,0xf87ba513},
    {0x9a20772d,0x96edae5c},
    {0x806b7d17,0x3817131d},
    {0x2d338191,0x44925bfd},
    {0xbdee046e,0xb3024c9f},
    {0xa28df068,0x7fea21f5},
    {0x14e0819e,0x2b7f9bc8},
    {0xe50b1137,0x6dd0c267},
    {0xe2cf81e3,0xb9cb66e9},
    {0x78dbdd55,0x5cd3731a},
    {0x1959e557,0x767601ee},
    {0xa58d2940,0xe52a2d00},
    {0xe98904df,0x1bf7abf8},
    {0x75d96b01,0x0fb7213c},
    {0xca9a0cef,0x90dcc65a},
    {0xba26c63b,0x3d021a99},
    {0xe180d739,0x127bfc6a},
    {0x03ff7512,0xe740422f},
    {0x53f9a174,0x7bea1930},
    {0x4f8b73eb,0x864b03ae},
    {0xec487e52,0xb7f3eca1},
    {0x7733f39e,0x7c50ad43},
    {0x8ee41e40,0x83a664e7},
    {0x0a2d00a2,0xbc5d1108},
    {0x72c83830,0xbb5a1e47},
    {0xf2399373,0xc9469a2b},
    {0x4ede6da6,0x83973cba},
    {0x5821a41a,0x8cbffd53},
    {0xb88e9961,0x9f7ce58f},
    {0x5d788b10,0x83bc550a},
}};
inline bool core_category(std::uint32_t category) noexcept {
    return std::any_of(core.begin(),core.end(),[&](const auto& part){return part.category==category;});
}
template<class Row> bool row_valid(const Row& row) noexcept {
    return row.key&&row.state&&row.selected_state&&row.category;
}
template<class Row> bool target_row(const Row& row) noexcept {
    const bool context_ok=[&](){if constexpr(requires {row.extra;}){
        std::uint32_t context=0x8241e9c0,extra=1;
        for(unsigned i=0;i<core.size();++i)if(core[i].key==row.key){
            if(i<4){context=0x918bb8a2;extra=0;}else if(i<6){context=0xafec3f81;extra=0;}
            else if(i<9){context=0xde172cc1;extra=0;}else if(i<21){context=0xd915aece;extra=0;}
        }
        return row.context==context&&row.extra==extra;
    }else return row.context==0;}();
    return row_valid(row)&&row.state==base_state&&context_ok&&
        std::any_of(core.begin(),core.end(),[&](const auto& part){return row.key==part.key&&row.category==part.category;});
}
template<class Row> bool actual_lucia_subject(std::uint64_t model,std::uint32_t persona,std::span<const Row> before) noexcept {
    if(persona!=0xd058819f||(model!=0x6b13b6b43f959856ull&&model!=0x95460bfdb3907738ull))return false;
    auto has=[&](std::uint32_t key){return std::any_of(before.begin(),before.end(),[&](const auto& row){return row.key==key&&row.selected_state==base_state;});};
    return (has(0x144e6ee3)&&has(0x492eee75)&&has(0x07d27af3))||
           (has(0xda41b1ae)&&has(0x806b7d17)&&has(0x2d338191));
}
// registered(row) proves exact current key/state/category/context.
// may_replace(row) refuses positive clothing and body-detail classifications.
// This permission changes only the fixed32 core categories. Every other row,
// including unknown rows, clothing and preexisting anatomy, survives exactly.
template<class Row,class Registered,class MayReplace>
bool validate(std::uint64_t model,std::uint32_t persona,std::span<const Row> before,
              std::span<const Row> desired,Registered registered,MayReplace may_replace,
              std::string& why){
    why.clear();
    if(before.empty()||before.size()>128||desired.empty()||desired.size()>128||!actual_lucia_subject(model,persona,before)){why="Mandy appearance requires the actual Lucia subject and female body markers";return false;}
    auto check=[&](std::span<const Row> rows){for(std::size_t i=0;i<rows.size();++i){const auto& row=rows[i];if(!row_valid(row)||!registered(row))return false;
        if constexpr(requires{row.extra;}){for(std::size_t j=0;j<i;++j)if(rows[j].key==row.key)return false;}
        else if(i&&row.key<=rows[i-1].key)return false;}return true;};
    if(!check(before)||!check(desired)){why="Appearance rows are stale, duplicated, unordered or not registered";return false;}
    std::size_t target_count=0;
    for(const auto& row:desired){
        if(core_category(row.category)){if(!target_row(row)){why="Only exact Mandy base appearance rows may replace core categories";return false;}++target_count;}
        else if(std::find(before.begin(),before.end(),row)==before.end()){why="Mandy appearance may not introduce or modify a garment, unknown or body-detail row";return false;}
    }
    if(target_count!=core.size()){why="All32 genuine Mandy appearance parts must coexist";return false;}
    for(const auto& part:core){if(std::count_if(desired.begin(),desired.end(),[&](const auto& row){return row.key==part.key&&row.category==part.category;})!=1){why="Mandy core appearance is incomplete";return false;}}
    for(const auto& row:before){
        if(core_category(row.category)){if(!may_replace(row)){why="A core-category collision would remove protected clothing or body detail";return false;}}
        else if(std::find(desired.begin(),desired.end(),row)==desired.end()){why="Current clothes, unknown parts and anatomy must remain byte-exact";return false;}
    }
    return true;
}
}
