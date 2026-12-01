// Original optional host port for normal native Kind1 clothing transactions.
#pragma once
#include "clothing_leaf_controller.hpp"
namespace mandy {
struct ClothingLeafFunctions {
    std::uint32_t(*capability)(){};
    int(*prepare)(std::uint64_t,std::uint32_t,std::uint32_t,void*){};
    std::uint32_t(*owned)(std::uint64_t,std::uint32_t){};
    std::uint32_t(*definitions)(std::uint64_t,std::uint32_t){};
    int(*merge)(std::uint64_t,std::uint64_t,std::uint32_t){};
    std::uint32_t(*verified)(std::uint64_t,std::uint32_t){};
    std::uint32_t(*attached)(std::uint64_t,std::uint32_t){};
    int(*release)(std::uint64_t,std::uint32_t){};
    int(*abandon)(std::uint64_t,std::uint32_t){};
};
inline ClothingLeafBackend clothing_leaf_backend(ClothingLeafFunctions functions,std::function<bool()> qualified,
    std::function<bool()> start_recovery,std::function<LeafRecoveryState()> recovery){
    const auto ready=[functions,qualified](){return qualified&&qualified()&&functions.capability&&functions.prepare&&functions.owned&&functions.definitions&&functions.merge&&functions.verified&&functions.attached&&functions.release&&functions.abandon&&functions.capability()==1;};
    const auto result=[](int code){return code==0?GarmentSubmission::Accepted:code==6?GarmentSubmission::Uncertain:GarmentSubmission::Refused;};
    return {ready,[functions,ready,result](auto ped,auto key,auto state){if(!ready())return ClothingLeafPreparation{};OutfitDescriptor desc{};const int code=functions.prepare(ped,key,state,&desc);return ClothingLeafPreparation{code==8?GarmentSubmission::Accepted:result(code),code==0?desc:OutfitDescriptor{},code==8};},
        [functions](OutfitDescriptor desc){return functions.owned(desc.low,desc.high)==1;},
        [functions](OutfitDescriptor desc){return functions.definitions(desc.low,desc.high);},
        [functions,result](auto ped,OutfitDescriptor desc){return result(functions.merge(ped,desc.low,desc.high));},
        [functions](OutfitDescriptor desc){return functions.verified(desc.low,desc.high);},
        [functions](OutfitDescriptor desc){return functions.attached(desc.low,desc.high);},
        [functions,result](OutfitDescriptor desc){return result(functions.release(desc.low,desc.high));},
        [functions,result](OutfitDescriptor desc){return result(functions.abandon(desc.low,desc.high));},std::move(start_recovery),std::move(recovery)};
}
}
