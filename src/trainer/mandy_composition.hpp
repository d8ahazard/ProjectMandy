// Original explicit Mandy appearance planning, separate from wardrobe permission.
#pragma once
#include "composition.hpp"
#include "../appearance/mandy_identity_policy.hpp"

namespace mandy {
struct MandyAppearancePlan {
    CompositionSubject before;
    std::vector<CompositionRow> rows;
};
inline bool valid_mandy_appearance(const MandyAppearancePlan& plan,const CompositionLookup& lookup,std::string& why){
    namespace policy=pm::appearance::mandy_identity;
    if(!lookup||!plan.before.ped||!plan.before.process_token){why="A current-process player and registered metadata are required";return false;}
    std::vector<CompositionRow> before;before.reserve(plan.before.parts.size());
    for(const auto& part:plan.before.parts)before.push_back(composition_row(part));
    const auto registered=[&](const CompositionRow& row){const auto part=lookup(row.key,row.selected_state);return part&&part->registered&&part->key==row.key&&part->state==row.selected_state&&part->category==row.category;};
    const auto replaceable=[&](const CompositionRow& row){const auto part=lookup(row.key,row.selected_state);return part&&part->kind!=CompositionKind::Clothing&&part->kind!=CompositionKind::BodyDetail;};
    return policy::validate(plan.before.model,plan.before.persona,std::span<const CompositionRow>(before),std::span<const CompositionRow>(plan.rows),registered,replaceable,why);
}
inline bool plan_mandy_preserving_clothes(const CompositionSubject& current,const CompositionLookup& lookup,MandyAppearancePlan& out,std::string& why){
    namespace policy=pm::appearance::mandy_identity;
    out={};why.clear();
    if(!lookup||!current.ped||!current.process_token||current.parts.empty()||current.parts.size()>128){why="Capture the actual current player appearance first";return false;}
    std::vector<CompositionPart> retained;std::set<std::uint32_t> keys;
    out.before=current;
    for(const auto& part:current.parts){const auto actual=lookup(part.key,part.state);
        if(!actual||!actual->registered||actual->key!=part.key||actual->state!=part.state||actual->category!=part.category||!keys.insert(part.key).second){why="Current native appearance metadata is incomplete or duplicated";out={};return false;}
        if(policy::core_category(part.category)){
            if(actual->kind==CompositionKind::Clothing||actual->kind==CompositionKind::BodyDetail){why="A core-category collision would remove protected clothing or anatomy";out={};return false;}
        }else retained.push_back(part);
    }
    // The measured Mandy source order starts with the head/body branches.
    // All contexts/final words come from the held genuine provider, not metadata.
    for(const auto& core:policy::core){const auto target=lookup(core.key,policy::base_state);
        if(!target||!target->registered||target->category!=core.category||!target->source_provenance||
            target->kind==CompositionKind::Clothing||target->kind==CompositionKind::BodyDetail||!policy::target_row(composition_row(*target))){
            why="Mandy core key "+std::to_string(core.key)+" refused: "+(!target?"registered lookup unavailable":!target->registered?"not registered":target->category!=core.category?"category mismatch":!target->source_provenance?"exact provider source unavailable":target->kind==CompositionKind::Clothing||target->kind==CompositionKind::BodyDetail?"protected category collision":"source row differs from qualified Mandy row");out={};return false;}
        out.rows.push_back(composition_row(*target));
    }
    for(const auto& part:retained)out.rows.push_back(composition_row(part));
    if(out.rows.size()>128){why="Mandy plus retained current clothes exceed the qualified recipe bound";out={};return false;}
    if(!valid_mandy_appearance(out,lookup,why)){out={};return false;}return true;
}
inline CompositionPlan mandy_composition_recipe(const MandyAppearancePlan& appearance){
    CompositionPlan out;out.before=appearance.before;out.rows=appearance.rows;out.mandy_identity=true;
    for(const auto& part:out.before.parts)if(part.kind!=CompositionKind::Clothing&&!pm::appearance::mandy_identity::core_category(part.category))out.protected_parts.push_back(part);
    return out;
}
inline bool valid_mandy_composition_plan(const CompositionPlan& plan,const CompositionLookup& lookup){
    if(!plan.mandy_identity||plan.body_change)return false;std::string why;return valid_mandy_appearance({plan.before,plan.rows},lookup,why);
}
inline bool mandy_appearance_matches(const CompositionSubject& actual,const MandyAppearancePlan& plan){
    CompositionPlan recipe;recipe.before=plan.before;recipe.rows=plan.rows;return composition_matches(actual,recipe);
}
}
