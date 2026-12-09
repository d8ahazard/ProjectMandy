// Original process-bound gate for a privately measured appearance experiment.
#pragma once
#include "json.hpp"
#include <charconv>
#include <cstdint>
#include <string>
#include <string_view>

namespace mandy {
inline constexpr std::uint32_t kAppearanceBuild=1794606036;
inline constexpr std::uint32_t kAppearanceProgram=0x48391b87;
inline constexpr std::uint32_t kAppearanceEntry=0x1395c;
inline constexpr std::string_view kAppearanceWrapperSha="150164cad237c27723b14bcf272282d3985589c14b086a593386ab676783b6b0";
inline constexpr std::string_view kAppearanceTaskHash="2E391C0B";
inline constexpr std::uint32_t kSelectiveEntry=0x13ac0;
inline constexpr std::string_view kSelectiveWrapperSha="a4d4b8a9745401f1569ae5b89f6990e6719c8c2d1092dda6ae93f7ce9fc0186c";
inline bool appearance_qualified(std::string_view input,std::uint32_t pid,std::uint64_t creation,std::uint32_t build) {
    if(!pid||!creation||build!=kAppearanceBuild)return false;
    try {
        auto receipt=json::parse(input);
        auto* okay=receipt.get("qualified");auto* process=receipt.get("pid");auto* timestamp=receipt.get("creation_filetime");
        auto* version=receipt.get("game_build");auto* sha=receipt.get("wrapper_sha256");auto* type=receipt.get("task_type_hash");
        return okay&&okay->boolean()&&process&&process->number(-1)==pid&&timestamp&&timestamp->text()==std::to_string(creation)&&
            version&&version->number(-1)==build&&sha&&sha->text()==kAppearanceWrapperSha&&type&&type->text()==kAppearanceTaskHash;
    }catch(...){return false;}
}
inline std::uint64_t appearance_qualified_type(std::string_view input,std::uint32_t pid,std::uint64_t creation,std::uint32_t build) {
    if(!appearance_qualified(input,pid,creation,build))return 0;
    try {
        auto receipt=json::parse(input);auto* field=receipt.get("task_type_address");if(!field)return 0;
        const auto value=field->text();std::uint64_t address{};
        const auto result=std::from_chars(value.data(),value.data()+value.size(),address);
        return result.ec==std::errc{}&&result.ptr==value.data()+value.size()&&address>=0x10000&&address<0x800000000000ull&&(address&7)==0?address:0;
    }catch(...){return 0;}
}
inline bool appearance_selective_qualified(std::string_view input,std::uint32_t pid,std::uint64_t creation,std::uint32_t build) {
    if(!appearance_qualified_type(input,pid,creation,build))return false;
    try {
        auto receipt=json::parse(input);auto* enabled=receipt.get("kit_qualified");auto* sha=receipt.get("kit_wrapper_sha256");
        auto* prepare=receipt.get("kit_prepare_qualified");auto* apply=receipt.get("kit_apply_qualified");
        return enabled&&enabled->boolean()&&prepare&&prepare->boolean()&&apply&&apply->boolean()&&sha&&sha->text()==kSelectiveWrapperSha;
    }catch(...){return false;}
}
inline bool appearance_selective_candidate(std::string_view input,std::uint32_t pid,std::uint64_t creation,std::uint32_t build) {
    if(!appearance_qualified_type(input,pid,creation,build))return false;
    try {
        auto receipt=json::parse(input);auto* candidate=receipt.get("kit_merge_candidate");auto* prepare=receipt.get("kit_prepare_qualified");auto* sha=receipt.get("kit_wrapper_sha256");
        return candidate&&candidate->boolean()&&prepare&&prepare->boolean()&&sha&&sha->text()==kSelectiveWrapperSha;
    }catch(...){return false;}
}
inline bool appearance_wardrobe_candidate(std::string_view input,std::uint32_t pid,std::uint64_t creation,std::uint32_t build) {
    if(!appearance_qualified_type(input,pid,creation,build))return false;
    try {
        auto receipt=json::parse(input);auto* candidate=receipt.get("wardrobe_candidate");auto* prepare=receipt.get("kit_prepare_qualified");auto* sha=receipt.get("kit_wrapper_sha256");
        return candidate&&candidate->boolean()&&prepare&&prepare->boolean()&&sha&&sha->text()==kSelectiveWrapperSha;
    }catch(...){return false;}
}
}
