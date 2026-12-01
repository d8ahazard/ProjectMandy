// Original measured native adapter for the optional clothing-leaf bridge.
#pragma once
#include "clothing_leaf.hpp"
namespace pm::appearance::leaf {
struct RecoveryHooks {
    std::function<std::uint64_t(const Subject&)> reserve;
    std::function<int(std::uint64_t,Finish)> finish;
};
// reserve must block ordinary composition while held, and finish(Recovery)
// must promote its exact captured before24 snapshot to host-owned restoration.
Backend native_backend(void* image,std::uint64_t image_bytes,bool consent,RecoveryHooks) noexcept;
}
