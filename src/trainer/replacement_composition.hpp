// Original shared profile-driven identity composition from held source rows.
#pragma once
#include "composition.hpp"
#include "replacement_profile.hpp"
#include "../appearance/replacement_identity.hpp"
namespace mandy {
using ReplacementDetails=pm::appearance::replacement_identity::IntroducedDetails<CompositionRow>;
inline void remember_details(ReplacementDetails& details,const CompositionSubject& before,std::span<const CompositionPart> source){
    std::vector<CompositionRow> current,provider;std::map<std::uint32_t,CompositionKind> categories;
    for(const auto& part:before.parts){current.push_back(composition_row(part));categories[part.category]=part.kind;}
    for(const auto& part:source){provider.push_back(composition_row(part));categories[part.category]=part.kind;}
    details.remember(current,provider,[&](auto category){return static_cast<unsigned>(categories.at(category));});
}
inline bool plan_replacement_preserving_clothes(const CompositionSubject& before,
    const ReplacementProfile& profile,std::span<const CompositionPart> source,
    CompositionPlan& out,std::string& why,const ReplacementDetails* prior=nullptr){
    out={};if(!before.ped||!before.process_token||!profile.valid()||
        !pm::appearance::replacement_identity::supported(profile.model,profile.expected_descriptor())){why="Qualified supported replacement profile is required";return false;}
    std::vector<CompositionRow> current,provider;std::map<std::uint32_t,CompositionKind> categories;
    for(const auto& part:before.parts){if(!part.registered||!part.source_provenance){why="Current source-backed player outfit is unavailable";return false;}
        current.push_back(composition_row(part));categories[part.category]=part.kind;}
    for(const auto& part:source){if(!part.registered||!part.source_provenance||part.source_basis!=CompositionSource::ExactProvider){why="Exact held replacement source is unavailable";return false;}
        if(const auto at=categories.find(part.category);at!=categories.end()&&at->second!=part.kind){why="Replacement category classifications disagree";return false;}
        categories[part.category]=part.kind;provider.push_back(composition_row(part));}
    const auto kind=[&](std::uint32_t category){return static_cast<unsigned>(categories.at(category));};
    const auto registered=[&](const CompositionRow& row){return std::find(current.begin(),current.end(),row)!=current.end()||std::find(provider.begin(),provider.end(),row)!=provider.end();};
    if(!pm::appearance::replacement_identity::plan(before.model,before.persona,
        std::span<const CompositionRow>(current),std::span<const CompositionRow>(provider),kind,registered,out.rows,why,prior))return false;
    out.before=before;out.replacement_model=profile.model;out.replacement_provider={profile.expected_descriptor(),0xff030404};
    for(const auto& part:before.parts)if(part.kind==CompositionKind::BodyDetail)out.protected_parts.push_back(part);
    return true;
}
// Rebuild the expected recipe from this exact held provider. Never default
// an unfamiliar model to Mandy, even if the visible rows happen to match.
inline bool valid_replacement_recipe(const CompositionPlan& plan,std::span<const CompositionPart> source,const ReplacementDetails* prior=nullptr){
    for(const auto& profile:{default_mandy_profile(),default_vicki_profile(),default_lucia_profile()}){
        if(profile.model!=plan.replacement_model)continue;
        CompositionPlan expected;std::string why;
        return plan.replacement_provider.low==profile.expected_descriptor()&&plan.replacement_provider.high==0xff030404&&
            plan_replacement_preserving_clothes(plan.before,profile,source,expected,why,prior)&&expected.rows==plan.rows;
    }
    return false;
}
}
