// Original scoped canonical-Jason wardrobe sessions. Their real player/NPC
// resolver supplies identity; no creation, adoption or story-state mutation.
#pragma once
#include "native_subject_profile.hpp"
#include "wardrobe_flow.hpp"
#include "../appearance/jason_body_resolution.hpp"
#include "original_wardrobe.hpp"
namespace mandy {
inline bool measured_jason_resolution(const CompositionSubject& before,const CompositionSubject& after,std::uint32_t key){
    if(!same_subject(before,after))return false;
    using namespace pm::appearance::jason_resolution;std::array<State,128> a{},b{};
    if(before.parts.size()>128||after.parts.size()>128)return false;
    const auto fill=[](const auto& parts,auto& states){for(std::size_t i=0;i<parts.size();++i){const auto& p=parts[i];states[i]={p.key,p.requested_state,p.state,p.category,p.context,p.source_extra,p.registered,p.source_provenance&&p.source_basis==CompositionSource::ActualActor};}};
    fill(before.parts,a);fill(after.parts,b);
    const Subject first{before.ped.lo,before.ped.hi,before.model,before.persona,before.selector,{a.data(),before.parts.size()}},last{after.ped.lo,after.ped.hi,after.model,after.persona,after.selector,{b.data(),after.parts.size()}};
    return equivalent(first,last,key);
}
inline std::optional<CompositionPart> selected_native_body(const CompositionSubject& actual,std::uint32_t key,std::uint32_t category,const CompositionLookup& fallback){
    for(const auto& part:actual.parts)if(part.key==key){
        if(!part.registered||!part.state||part.category!=category||part.kind!=CompositionKind::BodyDetail)return {};
        return part; // Preserve an actual registered pre-existing variant.
    }
    // Male requested339 was measured resolving to selected6E. Do not prepare
    // an absent male part until that request-to-selection path is qualified.
    if(key!=kBodyDetailKey||category!=kBodyDetailCategory)return {};
    return fallback?fallback(key,kBodyDetailState):std::nullopt;
}
inline bool actual_jason_markers(const CompositionSubject& actual){
    if(!actual.ped||!actual.process_token||actual.persona!=0x072b3ff4||actual.model!=0xfbf1dae41545b75dull||actual.parts.empty()||actual.parts.size()>128)return false;
    std::set<std::uint32_t> keys;for(const auto& part:actual.parts)if(!part.registered||!part.key||!part.state||!part.category||!keys.insert(part.key).second)return false;
    const auto has=[&](std::uint32_t key,std::uint32_t category){return std::any_of(actual.parts.begin(),actual.parts.end(),[&](const auto& part){return part.key==key&&part.state==0x44e21c90&&part.category==category&&part.kind!=CompositionKind::Clothing;});};
    return has(0x1ffa54dc,0x378ad10c)&&has(0xb9bab173,0x3817131d)&&has(0x25789079,0x44925bfd);
}
enum class JasonWardrobeScope { NpcDiagnostic,ActualPlayer };
class NpcWardrobeSession {
public:
    using Capture=std::function<std::optional<CompositionSubject>()>;
    NpcWardrobeSession(Capture capture,CompositionLookup lookup,WardrobeFlowBackend backend,std::function<bool()> held,JasonWardrobeScope scope=JasonWardrobeScope::NpcDiagnostic,OriginalWardrobeHooks original={})
        :capture_(std::move(capture)),lookup_(std::move(lookup)),held_(std::move(held)),scope_(scope),original_(std::move(original)),flow_(bind(std::move(backend))){}
    bool clear(std::uint64_t now){
        if(flow_.active()||held())return refuse("Wardrobe operation or retained ownership is pending");
        if(session_&&scope_==JasonWardrobeScope::NpcDiagnostic)return refuse("Reset the captured Jason outfit before another Clear");
        const auto actual=capture_?capture_():std::nullopt;if(!actual||!actual_jason_markers(*actual))return refuse("A genuine qualified existing Jason actor and all male markers are required");
        if(session_&&initial_&&!same_subject(*actual,*initial_))return refuse("Captured Jason belongs to another actor; original baseline retained");
        if(std::any_of(actual->parts.begin(),actual->parts.end(),[](const auto& p){return !p.source_provenance||p.source_basis!=CompositionSource::ActualActor||!p.requested_state;}))return refuse("NPC diagnostic requires genuine actual-owner Source24 receipts before any clothing change");
        const auto body=selected_native_body(*actual,kJasonBodyDetailKey,kJasonBodyDetailCategory,{});
        const auto registered=body&&lookup_?lookup_(body->key,body->state):std::nullopt;
        if(!body||!registered||!registered->registered||registered->kind!=CompositionKind::BodyDetail||registered->key!=body->key||registered->state!=body->state||registered->category!=body->category)return refuse("NPC diagnostic requires an actual pre-existing registered native body state; missing-body preparation is unqualified");
        if(!capture_original(*actual))return false;
        session_=true;const bool accepted=flow_.clear(now);message_=flow_.message();return accepted;
    }
    bool remember(){
        if(scope_!=JasonWardrobeScope::ActualPlayer)return refuse("Explicit NPC diagnostics capture only through Clear");
        if(session_)return capture().has_value();
        if(active()||held())return refuse("Finish pending wardrobe ownership before capturing an outfit");
        const auto actual=capture_?capture_():std::nullopt;
        if(!actual||!actual_jason_markers(*actual)||std::any_of(actual->parts.begin(),actual->parts.end(),[](const auto& p){return !p.source_provenance||p.source_basis!=CompositionSource::ActualActor||!p.requested_state;})||!selected_native_body(*actual,kJasonBodyDetailKey,kJasonBodyDetailCategory,{}))return refuse("Actual Jason source-backed outfit is unavailable");
        if(!capture_original(*actual))return false;
        session_=true;const bool accepted=flow_.remember();message_=flow_.message();if(!accepted){session_=false;initial_.reset();}return accepted;
    }
    bool reset(std::uint64_t now,const std::function<bool()>& retry_recovery={}){
        if(!session_)return refuse("No captured Jason outfit exists");
        if(flow_.active())return refuse("Wait for wardrobe operation cleanup before Reset");
        if(held()){
            if(retry_recovery&&retry_recovery()){message_="Exact NPC recovery queued; retry Reset after acknowledged cleanup";return true;}
            return refuse("NPC cleanup/recovery remains pending; no new clothing mutation");
        }
        const bool accepted=flow_.reset(now);message_=flow_.message();return accepted;
    }
    bool exit(){
        if(!session_){message_="No NPC wardrobe session is active";return true;}
        if(flow_.active()||held()||flow_.addon_parts())return refuse("Reset the NPC outfit and finish all ownership cleanup before exit");
        const auto actual=capture();if(!actual||!same_parts(actual->parts,initial_->parts))return refuse("Exact original NPC appearance is not restored; exit refused");
        if(original_.verified&&(!original_.verified()||!original_.discard||!original_.discard(true)))return refuse("Original outfit authority/cleanup is not verified; diagnostic target retained");
        session_=false;initial_.reset();message_="NPC original appearance restored; diagnostic target released";return true;
    }
    void advance(std::uint64_t now){if(session_&&flow_.active()){flow_.advance(now);message_=flow_.message();}}
    void cancel(){flow_.cancel();message_=flow_.message();}
    bool session()const{return session_;}bool active()const{return flow_.active();}bool held()const{return held_&&held_();}
    bool blocks_other_actions()const{return scope_==JasonWardrobeScope::NpcDiagnostic?session_:session_&&(active()||held());}
    bool verified()const{return session_&&flow_.verified();}const std::string& message()const{return message_;}const std::string& stage()const{return flow_.stage();}
    std::size_t addon_parts()const{return flow_.addon_parts();}
    std::optional<CompositionSubject> capture(){
        const auto actual=capture_?capture_():std::nullopt;
        if(!session_||!initial_||!actual||!same_subject(*actual,*initial_)||!actual_jason_markers(*actual))return {};
        const auto old_body=selected_native_body(*initial_,kJasonBodyDetailKey,kJasonBodyDetailCategory,{});
        const auto body=selected_native_body(*actual,kJasonBodyDetailKey,kJasonBodyDetailCategory,{});
        if(!old_body||!body||(body->state!=old_body->state&&!measured_jason_resolution(*initial_,*actual,kJasonBodyDetailKey)))return {};
        last_=*actual;
        return actual;
    }
    std::optional<GarmentTargetSnapshot> target(){const auto actual=capture();if(!actual)return {};return GarmentTargetSnapshot{actual->ped,actual->model,actual->process_token,actual->persona,actual->selector};}
    GarmentSubjectProfile body_profile(){
        const auto actual=capture();if(!actual)return {};
        auto profile=jason_subject_profile(true);profile.protected_parts.clear();profile.allowed_changes={{kJasonBodyDetailKey,kJasonBodyDetailState}};
        for(const auto& part:actual->parts)if(part.kind!=CompositionKind::Clothing&&part.key!=kJasonBodyDetailKey)profile.protected_parts.push_back({part.key,part.state});
        return profile;
    }
private:
    Capture capture_;CompositionLookup lookup_;std::function<bool()> held_;JasonWardrobeScope scope_;OriginalWardrobeHooks original_;WardrobeFlow flow_;
    std::optional<CompositionSubject> initial_,last_;bool session_{},restoring_original_{};std::string message_{"No captured Jason wardrobe session"};
    bool refuse(const char* text){message_=text;return false;}
    bool capture_original(const CompositionSubject& actual){
        if((original_.capture||original_.restore||original_.verified)&&(!original_.capture||!original_.restore||!original_.poll||!original_.cancel||!original_.held||!original_.verified||!original_.discard||!original_.valid||!original_.snapshot))return refuse("Complete original outfit ownership interface is unavailable; no clothing changed");
        if(original_.capture){
            if(!original_.capture(actual)){
                if(original_.valid&&!original_.valid()){if(original_.discard)original_.discard(false);session_=false;initial_.reset();last_.reset();}
                if(original_.message){message_=original_.message();return false;}
                return refuse("Original outfit capture refused; no clothing changed; retry when the actual subject is stable");
            }
            const auto authoritative=original_.snapshot?original_.snapshot():std::nullopt;
            if(!authoritative||!same_subject(actual,*authoritative)||!same_parts(actual.parts,authoritative->parts)){session_=false;initial_.reset();return refuse("Original source snapshot could not be bound to the actual subject; no clothing changed");}
            initial_=*authoritative;
        }else initial_=actual;
        return true;
    }
    WardrobeFlowBackend bind(WardrobeFlowBackend backend){
        backend.capture=[this]{return flow_snapshot();};
        if(original_.restore){
            backend.force_restore_operation=true;
            backend.begin=[this,begin=std::move(backend.begin)](const WardrobeFlowSubject& subject,WardrobeFlowPhase phase,const std::vector<WardrobeFlowChange>& changes){
                restoring_original_=phase==WardrobeFlowPhase::RestoreClothing;
                return restoring_original_?original_.restore():begin(subject,phase,changes);
            };
            backend.poll=[this,poll=std::move(backend.poll)](){return restoring_original_?original_.poll():poll();};
            backend.cancel=[this,cancel=std::move(backend.cancel)](){if(restoring_original_)original_.cancel();else cancel();};
        }
        backend.resolution_equivalent=[this](WardrobeFlowPart actual,WardrobeFlowPart expected){
            if(!initial_||!last_||actual.key!=expected.key||actual.category!=expected.category)return false;
            const auto original=std::find_if(initial_->parts.begin(),initial_->parts.end(),[&](const auto& p){return p.key==expected.key&&p.state==expected.state&&p.category==expected.category;});
            const auto current=std::find_if(last_->parts.begin(),last_->parts.end(),[&](const auto& p){return p.key==actual.key&&p.state==actual.state&&p.category==actual.category;});
            return original!=initial_->parts.end()&&current!=last_->parts.end()&&measured_jason_resolution(*initial_,*last_,actual.key);
        };
        backend.exact_restore=[this]{return initial_&&last_&&same_subject(*initial_,*last_)&&same_parts(initial_->parts,last_->parts)&&(!original_.verified||original_.verified());};return backend;
    }
    WardrobeFlowSnapshot flow_snapshot(){
        WardrobeFlowSnapshot result;result.reason="Genuine NPC target or exact native metadata changed";
        const auto actual=capture();if(!actual)return result;
        const auto required=selected_native_body(*actual,kJasonBodyDetailKey,kJasonBodyDetailCategory,{});
        if(!required||!required->registered||required->kind!=CompositionKind::BodyDetail||required->key!=kJasonBodyDetailKey||required->category!=kJasonBodyDetailCategory||!required->state)return result;
        result.subject={actual->ped,actual->model,actual->persona,NativeBodyType::Male,"existing-jason-npc-"+std::to_string(actual->process_token)};result.selector=actual->selector;
        result.required_parts={{required->key,required->state,required->category}};result.complete_clothing_coverage=true;
        for(const auto& part:actual->parts){
            if(part.key==kJasonBodyDetailKey)result.native_parts.push_back({part.key,part.state,part.category});
            else if(part.kind==CompositionKind::Clothing)result.clothing.push_back({part.key,part.state,part.category});
            else{result.identity.push_back({part.key,part.state,part.category});if(part.kind==CompositionKind::Unknown)result.complete_clothing_coverage=false;}
        }
        result.supported=true;result.reason.clear();return result;
    }
};
}
