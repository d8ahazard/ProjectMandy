// Original measured native adapter for the optional clothing-leaf bridge.
#pragma once
#include "clothing_leaf.hpp"
#include "composition_bridge.hpp"
namespace pm::appearance::leaf {
// Baseline only: the new garment still uses the strict registered metadata path.
inline bool owned_baseline_metadata(std::span<const Part> selected,std::span<const composition::OwnedPartObservation> owned,std::span<Part> output){
    if(selected.empty()||selected.size()>128||selected.size()!=owned.size()||output.size()!=selected.size())return false;
    for(std::size_t i=0;i<selected.size();++i){const auto& query=selected[i];const composition::OwnedPartObservation* match=nullptr;
        if(!query.key||!query.state||!query.category)return false;for(std::size_t j=0;j<i;++j)if(selected[j].key==query.key)return false;
        for(const auto& value:owned){const auto& row=value.source;if(!row.key||!row.state||!row.selected_state||!row.category||value.kind>3||value.catalogue_status>1)return false;
            if(row.key==query.key){if(match)return false;match=&value;}}
        if(!match||match->source.selected_state!=query.state||match->source.category!=query.category)return false;
        output[i]={query.key,query.state,query.category,match->kind};
    }return true;
}
struct RecoveryHooks {
    std::function<std::uint64_t(const Subject&)> reserve;
    std::function<int(std::uint64_t,Finish)> finish;
};
// reserve must block ordinary composition while held, and finish(Recovery)
// must promote its exact captured before24 snapshot to host-owned restoration.
Backend native_backend(void* image,std::uint64_t image_bytes,bool consent,RecoveryHooks) noexcept;
}
