// Original session-only clothing baselines and addon body-part ownership.
#pragma once
#include "composition.hpp"

namespace mandy {
class CompositionSession {
public:
    bool remember(const CompositionSubject& current){
        if(baseline_&&same_subject(*baseline_,current))return true;
        if(added_)return false;
        baseline_=current;return true;
    }
    void scene(const CompositionSubject& current,std::string token){scene_=current;scene_token_=std::move(token);}
    bool has_baseline()const{return baseline_.has_value();}bool has_scene()const{return scene_.has_value();}
    const std::string& scene_token()const{return scene_token_;}
    const std::optional<CompositionSubject>& scene_snapshot()const{return scene_;}
    std::size_t addon_parts()const{return added_?1u:0u;}
    bool clear(const CompositionSubject& current,const CompositionLookup& lookup,
        const std::optional<CompositionPart>& native_body,CompositionPlan& out,std::string& why){
        if(!remember(current)){why="Reset the previous subject's addon-added body part first";return false;}
        if(!plan_composition(current,{},true,lookup,out,why))return false;
        if(native_body){
            const auto actual=std::find_if(current.parts.begin(),current.parts.end(),[&](const auto& part){return part.key==native_body->key;});
            const bool existing_category=std::any_of(current.parts.begin(),current.parts.end(),[&](const auto& part){return part.registered&&part.kind==CompositionKind::BodyDetail&&part.category==native_body->category;});
            if(actual==current.parts.end()){if(!existing_category&&!composition_body_change(out,*native_body,true)){why="Qualified body detail could not join the complete source recipe";return false;}}
            else if(actual->state!=native_body->state){why="Actual body-detail state differs from the qualified recipe";return false;}
        }
        return true;
    }
    bool restore(const CompositionSubject& current,const CompositionLookup& lookup,bool reset,
        std::string_view scene_token,CompositionPlan& out,std::string& why){
        const auto& stored=reset?baseline_:scene_;
        if(!stored||!same_subject(*stored,current)||(!reset&&scene_token!=scene_token_)){why=reset?"No captured outfit belongs to this exact native subject":"Capture a scene outfit for this exact native subject first";return false;}
        if(!plan_composition(current,{},true,lookup,out,why))return false;
        for(const auto& part:stored->parts)if(part.kind==CompositionKind::Clothing){const auto actual=lookup(part.key,part.state);if(!actual||!actual->registered||actual->kind!=CompositionKind::Clothing||actual->category!=part.category||out.rows.size()>=128){why="Captured garment/state is no longer registered for exact restoration";return false;}out.rows.push_back(composition_row(part.source_provenance?part:*actual));}
        // Restore the captured native order when its protected key set still
        // describes this identity. This avoids rebuilding an identical outfit
        // in a different order and colliding with its canonical native hash.
        std::set<std::uint32_t> captured_core,current_core;
        for(const auto& part:stored->parts)if(part.kind!=CompositionKind::Clothing)captured_core.insert(part.key);
        for(const auto& part:current.parts)if(part.kind!=CompositionKind::Clothing){
            if(added_&&part.key==added_->part.key&&!captured_core.contains(part.key))continue;
            current_core.insert(part.key);
        }
        if(captured_core==current_core){
            std::vector<CompositionRow> ordered;std::set<std::uint32_t> emitted;
            for(const auto& part:stored->parts){const auto at=std::find_if(out.rows.begin(),out.rows.end(),[&](const auto& row){return row.key==part.key;});
                if(at!=out.rows.end()&&emitted.insert(at->key).second)ordered.push_back(*at);}
            for(const auto& row:out.rows)if(emitted.insert(row.key).second)ordered.push_back(row);
            out.rows=std::move(ordered);
        }
        if(reset&&added_){
            if(!same_subject(added_->subject,current)){why="Addon body ownership belongs to another subject";return false;}
            const auto actual=std::find_if(current.parts.begin(),current.parts.end(),[&](const auto& part){return part.key==added_->part.key;});
            if(actual!=current.parts.end()&&!composition_body_change(out,added_->part,false)){why="Only the exact addon-added body part can be removed during Reset";return false;}
        }
        return true;
    }
    void completed(const CompositionPlan& plan,const CompositionSubject& actual,bool verified){
        if(!verified||!composition_matches(actual,plan)||!plan.body_change)return;
        if(plan.body_change->add)added_=Added{actual,plan.body_change->part};
        else if(added_&&same_subject(added_->subject,actual)&&added_->part.key==plan.body_change->part.key)added_.reset();
    }
private:
    struct Added{CompositionSubject subject;CompositionPart part;};
    std::optional<CompositionSubject> baseline_,scene_;std::optional<Added> added_;std::string scene_token_;
};
}
