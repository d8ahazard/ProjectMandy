// Original actual-player capture policy. Canonical Jason is enriched only with
// genuine current-owner receipts; every other subject keeps its exact capture.
#pragma once
#include "npc_wardrobe.hpp"
namespace mandy {
inline bool qualified_jason_player_source(const CompositionSubject& actual){
    if(!actual_jason_markers(actual))return false;
    using namespace pm::appearance::jason_resolution;std::array<State,128> states{};
    for(std::size_t i=0;i<actual.parts.size();++i){const auto& p=actual.parts[i];
        if(!p.source_provenance||p.source_basis!=CompositionSource::ActualActor||!p.requested_state)return false;
        states[i]={p.key,p.requested_state,p.state,p.category,p.context,p.source_extra,p.registered,true};}
    const Subject subject{actual.ped.lo,actual.ped.hi,actual.model,actual.persona,actual.selector,{states.data(),actual.parts.size()}};
    const auto* body=unique(subject,kJasonBodyDetailKey);const auto* hair=unique(subject,0x76978833);
    if(!markers(subject)||!body||!hair||!receipt(*body)||!receipt(*hair)||body->category!=kJasonBodyDetailCategory||body->requested!=kJasonBodyDetailState||
       (body->selected!=kJasonBodyDetailState&&body->selected!=0x6e40ccf6)||hair->category!=0x8c8f5410||hair->requested!=0x44e21c90||(hair->selected!=0x44e21c90&&hair->selected!=0x6e40ccf6))return false;
    for(const auto& p:actual.parts)if((p.key==kJasonBodyDetailKey&&p.kind!=CompositionKind::BodyDetail)||(p.key==0x76978833&&p.kind==CompositionKind::Clothing))return false;
    return true;
}
using PlayerAppearanceCapture=std::function<std::optional<CompositionSubject>()>;
inline std::optional<CompositionSubject> capture_player_wardrobe(const PlayerAppearanceCapture& selected,const PlayerAppearanceCapture& source,const PlayerAppearanceCapture& owned={}){
    if(!selected)return {};auto actual=selected();
    if(!actual&&owned){actual=owned();if(!actual||actual->persona!=0xd058819f||actual->model==0xfbf1dae41545b75dull||actual->parts.empty()||actual->parts.size()>128)return {};
        for(const auto& part:actual->parts)if(!part.owned_definition_observed||!part.source_provenance||part.source_basis!=CompositionSource::ActualActor||!part.requested_state)return {};}
    if(!actual)return {};
    if(actual->persona!=0x072b3ff4&&actual->model!=0xfbf1dae41545b75dull)return actual;
    if(actual->persona!=0x072b3ff4||actual->model!=0xfbf1dae41545b75dull||!source)return {};
    const auto receipt=source();if(!receipt||!same_subject(*actual,*receipt)||!same_parts(actual->parts,receipt->parts)||!qualified_jason_player_source(*receipt))return {};
    return receipt;
}
}
