// Original typed calls for the measured packed outfit value ABI in build 1794606036.
#pragma once
#include "host_abi.hpp"

namespace mandy {
struct OutfitDescriptor {
    std::uint64_t low{};
    std::uint32_t high{};
};
// The external host binds NativeDB names in its VI-tagged engine namespace.
// NativeDB's original 64-bit IDs are metadata, not keys accepted by that API.
inline constexpr std::uint64_t kOutfitReadyNative=engine_hash("_0xFCB8DFE9665755DB");
inline constexpr std::uint64_t kOutfitApplyNative=engine_hash("_0x33E80177B03DA5B6");
inline constexpr std::uint64_t kOutfitReleaseNative=engine_hash("_0x73D9CF64D8561193");
inline constexpr std::uint64_t kSelectedKitStateNative=engine_hash("_0x8822848B713C385E");
inline std::uint32_t selected_kit_state(NativePort& port,Entity ped,std::uint32_t kit) {
    const std::array<std::uint64_t,3> args{ped.lo,ped.hi,kit};
    return static_cast<std::uint32_t>(port.call_hash(kSelectedKitStateNative,args)[0]);
}
inline bool outfit_natives_available(const NativePort& port) {
    return port.available_hash(kOutfitReadyNative)&&port.available_hash(kOutfitApplyNative)&&port.available_hash(kOutfitReleaseNative);
}
inline bool outfit_ready(NativePort& port,OutfitDescriptor value) {
    const std::array<std::uint64_t,2> args{value.low,value.high};
    return (port.call_hash(kOutfitReadyNative,args)[0]&0xffu)!=0;
}
inline bool outfit_apply(NativePort& port,Entity ped,OutfitDescriptor value,bool queued) {
    const std::array<std::uint64_t,5> args{ped.lo,ped.hi,value.low,value.high,queued?1ull:0ull};
    return (port.call_hash(kOutfitApplyNative,args)[0]&0xffu)!=0;
}
inline void outfit_release(NativePort& port,OutfitDescriptor value) {
    const std::array<std::uint64_t,2> args{value.low,value.high};
    port.call_hash(kOutfitReleaseNative,args);
}
}
