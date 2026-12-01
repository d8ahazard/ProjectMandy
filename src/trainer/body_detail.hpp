// Interoperability identifiers for the measured existing female anatomical component.
#pragma once
#include <cstdint>
namespace mandy {
inline constexpr std::uint32_t kBodyDetailKey=0xc4a50ff5,kBodyDetailState=0x44e21c90,kBodyDetailCategory=0x560bfb65;
inline constexpr std::uint32_t kJasonBodyDetailKey=0x7d49e472,kJasonBodyDetailState=0x339ebdba,kJasonBodyDetailCategory=0x2a7a13a4;
enum class BodySubjectKind { Unsupported,Female,Male };
constexpr BodySubjectKind body_subject_kind(std::uint32_t persona,std::uint64_t model){return persona==0xd058819f&&(model==0x6b13b6b43f959856ull||model==0x95460bfdb3907738ull)?BodySubjectKind::Female:persona==0x072b3ff4&&model==0xfbf1dae41545b75dull?BodySubjectKind::Male:BodySubjectKind::Unsupported;}
constexpr std::uint32_t body_detail_policy(std::uint32_t key,std::uint32_t state){return key==kBodyDetailKey&&state==kBodyDetailState?kBodyDetailCategory:0;}
constexpr bool body_detail_target_allowed(std::uint32_t persona,std::uint64_t model){return persona==0xd058819f&&(model==0x6b13b6b43f959856ull||model==0x95460bfdb3907738ull);}
}
