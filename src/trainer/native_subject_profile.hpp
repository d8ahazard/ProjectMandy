// Original exact-profile interoperability; qualification is supplied by the runtime backend.
#pragma once
#include "garment_controller.hpp"
#include "body_detail.hpp"
#include "composition.hpp"
#include <set>
namespace mandy {
// This experimental lane qualifies the physical actor, without inventing a
// logical character switch. A toggle cycle is required after a bound subject
// changes; every successful capture still protects its complete current core.
class PhysicalJasonBodyLane {
public:
    std::optional<GarmentSubjectProfile> capture(bool enabled,bool qualified,const CompositionSubject* actual){
        if(!enabled){before_.reset();invalidated_=false;return {};}
        if(invalidated_||!qualified||!actual)return {};
        auto profile=qualify(*actual);if(!profile){if(before_)invalidated_=true;return {};}
        if(before_){
            if(!same_subject(*before_,*actual)){invalidated_=true;return {};}
            for(const auto& old:before_->parts)if(old.kind!=CompositionKind::Clothing&&old.key!=kJasonBodyDetailKey&&
                std::none_of(actual->parts.begin(),actual->parts.end(),[&](const auto& part){return part.key==old.key&&part.state==old.state&&part.category==old.category&&part.kind!=CompositionKind::Clothing;})){
                invalidated_=true;return {};
            }
        }else before_=*actual;
        return profile;
    }
private:
    std::optional<CompositionSubject> before_;bool invalidated_{};
    static std::optional<GarmentSubjectProfile> qualify(const CompositionSubject& actual){
        if(!actual.ped||!actual.process_token||actual.model!=0xfbf1dae41545b75dull||
           (actual.persona!=0xd058819f&&actual.persona!=0x072b3ff4)||actual.parts.empty()||actual.parts.size()>128)return {};
        GarmentSubjectProfile profile;profile.qualified=true;profile.persona=actual.persona;profile.model=actual.model;
        profile.provider_model=actual.model;profile.provider_selector=0x2f6863dd;profile.provider_model_name=0xae2449ef;
        profile.allowed_changes={{kJasonBodyDetailKey,kJasonBodyDetailState}};
        std::set<std::uint32_t> keys;
        for(const auto& part:actual.parts){
            if(!part.registered||!part.key||!part.state||!part.category||!keys.insert(part.key).second)return {};
            if(part.key==kJasonBodyDetailKey){if(part.category!=kJasonBodyDetailCategory||part.kind!=CompositionKind::BodyDetail)return {};continue;}
            if(part.kind!=CompositionKind::Clothing)profile.protected_parts.push_back({part.key,part.state});
        }
        const auto marker=[&](std::uint32_t key,std::uint32_t category){return std::any_of(actual.parts.begin(),actual.parts.end(),[&](const auto& part){return part.key==key&&part.state==0x44e21c90&&part.category==category&&part.kind!=CompositionKind::Clothing;});};
        if(!marker(0x1ffa54dc,0x378ad10c)||!marker(0xb9bab173,0x3817131d)||!marker(0x25789079,0x44925bfd))return {};
        return profile;
    }
};
inline GarmentSubjectProfile female_body_detail_profile(std::uint64_t actual_model,bool qualified){
    GarmentSubjectProfile profile;profile.qualified=qualified&&body_detail_target_allowed(0xd058819f,actual_model);profile.persona=0xd058819f;profile.model=actual_model;
    // C4 belongs to Lucia's default catalogue, not the Mandy full-outfit provider.
    profile.provider_model=0x6b13b6b43f959856ull;profile.provider_selector=0x2f6863dd;profile.provider_model_name=0xe472b687;
    for(auto key:SelectivePreview::kIdentityKits)profile.protected_parts.push_back({key,SelectivePreview::kState});
    profile.allowed_changes={{kBodyDetailKey,kBodyDetailState}};return profile;
}
inline GarmentSubjectProfile jason_subject_profile(bool qualified){
    GarmentSubjectProfile profile;profile.qualified=qualified;profile.persona=0x072b3ff4;profile.model=0xfbf1dae41545b75dull;
    profile.provider_model=profile.model;profile.provider_selector=0x2f6863dd;profile.provider_model_name=0xae2449ef;
    profile.protected_parts={{0x1ffa54dc,0x44e21c90},{0xb9bab173,0x44e21c90},{0x25789079,0x44e21c90}};
    profile.allowed_changes={{0x7d49e472,0x339ebdba},{0x5f119040,0x1e2f0834},{0x683e9b0a,0x44e21c90},{0xafec22c6,0x44e21c90},{0xf454bfe1,0x6d3254dc}};
    return profile;
}
}
