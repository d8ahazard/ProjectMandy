// Original async catalogue lease for complete native source recipes.
#pragma once
#include "composition.hpp"
#include "../appearance/replacement_identity.hpp"
#include "appearance_qualification.hpp"

namespace mandy {
class CompositionCatalogueAssets final:public CompositionAssets {
public:
    using QualifiedType=std::function<std::uint64_t()>;
    CompositionCatalogueAssets(const HostApi* api,NativePort& port,MemoryReader read,QualifiedType type)
        :api_(api),port_(port),read_(std::move(read)),type_(std::move(type)),task_(api){}
    CompositionAssetState begin(const CompositionPlan& plan,std::uint64_t now)override{
        if(held())return ready_&&(plan.mandy_identity||plan.appearance_intent||plan.replacement_model)&&expected_==(plan.replacement_model?plan.replacement_provider.low:0xd7c0cdffefe7506bull)&&same_subject(plan.before,before_)&&same_parts(plan.before.parts,before_.parts)?CompositionAssetState::Ready:CompositionAssetState::Refused;
        before_=plan.before;
        ready_=success_seen_=release_uncertain_=false;descriptor_=candidate_={};stable_=0;message_="Selecting a measured native source provider";last_status_=0;
        const bool all_actor_owned=!plan.replacement_model&&!plan.mandy_identity&&!plan.appearance_intent&&!plan.rows.empty()&&std::all_of(plan.rows.begin(),plan.rows.end(),[&](const auto& row){
            return std::any_of(plan.before.parts.begin(),plan.before.parts.end(),[&](const auto& part){return part.source_provenance&&part.source_basis==CompositionSource::ActualActor&&composition_row(part)==row;});
        });
        if(all_actor_owned){message_="Every requested row is already owned by the actual actor; no replacement catalogue is requested";return CompositionAssetState::Ready;}
        if(plan.host_recovery&&!plan.appearance_intent){message_="Exact host-owned before recipe will qualify its own native streaming readiness; no guessed default outfit is requested";return CompositionAssetState::Ready;}
        std::uint64_t model=0;std::uint32_t selector=0,name=0;
        const bool female_body=plan.body_change&&plan.body_change->add&&plan.body_change->part.key==0xc4a50ff5&&plan.body_change->part.state==0x44e21c90;
        const bool male_body=plan.body_change&&plan.body_change->add&&plan.body_change->part.key==0x7d49e472&&plan.body_change->part.state==0x339ebdba;
        auto marker=[&](std::uint32_t key){return std::any_of(plan.before.parts.begin(),plan.before.parts.end(),[&](const auto& part){return part.key==key&&part.state==0x44e21c90;});};
        if(plan.replacement_model){
            if(!pm::appearance::replacement_identity::supported(plan.replacement_model,plan.replacement_provider.low))return CompositionAssetState::Refused;
            model=plan.replacement_model;selector=static_cast<std::uint32_t>(plan.replacement_provider.low);name=static_cast<std::uint32_t>(plan.replacement_provider.low>>32);
        }
        else if(plan.mandy_identity||plan.appearance_intent){model=0x95460bfdb3907738ull;selector=0xefe7506b;name=0xd7c0cdff;}
        else if(plan.before.persona==0xd058819f&&(plan.before.model==0x6b13b6b43f959856ull||plan.before.model==0x95460bfdb3907738ull)){
            if(female_body||(marker(0x144e6ee3)&&marker(0x492eee75)&&marker(0x07d27af3))){model=0x6b13b6b43f959856ull;selector=0x2f6863dd;name=0xe472b687;}
            else if(marker(0xda41b1ae)&&marker(0x806b7d17)&&marker(0x2d338191)){model=0x95460bfdb3907738ull;selector=0xefe7506b;name=0xd7c0cdff;}
        }else if(plan.before.persona==0x072b3ff4&&plan.before.model==0xfbf1dae41545b75dull){model=0xfbf1dae41545b75dull;selector=0x2f6863dd;name=0xae2449ef;}
        // Arbitrary physical models retain the existing normal row path. Never
        // invent a default catalogue for a model that has no measured profile.
        if(!model){if(female_body||male_body)return CompositionAssetState::Refused;return CompositionAssetState::Ready;}
        qualified_type_=type_?type_():0;
        if(!api_||!api_->is_blocked||api_->is_blocked()||!qualified_type_||!read_||!outfit_natives_available(port_))return CompositionAssetState::Refused;
        expected_=(static_cast<std::uint64_t>(name)<<32)|selector;
        const ScriptWrapper wrapper{kAppearanceBuild,kAppearanceProgram,kAppearanceEntry,3,true,true};const std::array<std::uint64_t,3> args{model,selector,0};
        if(!task_.begin(wrapper,args,[this](std::uint64_t object){return observe(object);},now,30000,120000))return CompositionAssetState::Refused;
        deadline_=now+60000;message_="Native source Task started and pinned";return CompositionAssetState::Pending;
    }
    CompositionAssetState poll(std::uint64_t now)override{
        if(release_uncertain_)return CompositionAssetState::Uncertain;
        if(ready_)return CompositionAssetState::Ready;
        if(!api_||api_->is_blocked())return CompositionAssetState::Pending;
        task_.poll(now,true);
        if(!task_.active()){message_="Native source Task ended: "+task_.message();return CompositionAssetState::Refused;}
        if(task_.expired()||now>=deadline_){message_="Native source Task/readiness deadline; last status="+std::to_string(last_status_)+"; "+task_.message();return CompositionAssetState::Refused;}
        if(!task_.ready())return CompositionAssetState::Pending;
        if(descriptor_.low!=expected_||(descriptor_.high&0x040f)!=0x0404){message_="Native source returned an unexpected descriptor";return CompositionAssetState::Refused;}
        if(!outfit_ready(port_,descriptor_)){message_="Stable source descriptor acquired; native readiness still false";return CompositionAssetState::Pending;}
        ready_=true;message_="Genuine native source provider is ready and held";return CompositionAssetState::Ready;
    }
    bool release(std::uint64_t now)override{
        if(release_uncertain_||!api_||api_->is_blocked())return false;
        if(task_.active()&&!task_.ready())task_.poll(now,true);
        if(task_.active()&&!task_.ready())return false;
        if(lease_){
            try{outfit_release(port_,descriptor_);}catch(...){release_uncertain_=true;return false;}
            lease_=false;
        }
        task_.shutdown();ready_=false;const bool released=task_.object()==0;
        if(released){descriptor_=candidate_={};last_status_=0;message_="Native source provider released; no source authority is held";}return released;
    }
    bool held()const override{return lease_||release_uncertain_||task_.object()!=0;}
    // Only the already held incoming provider survives the verified
    // clothing-only transition. Never rebind it to a different player.
    bool after_costume_restore(const CompositionSubject& prior,const CompositionSubject& current,
                               const CompositionSubject& original){
        if(!held()||!ready_||!lease_||!same_subject(before_,prior)||!same_parts(before_.parts,prior.parts)||
           !same_subject(prior,current)||!same_subject(original,current)||!same_parts(original.parts,current.parts))return false;
        before_=current;return true;
    }
    OutfitDescriptor descriptor()const{return descriptor_;}
    OutfitDescriptor source_descriptor()const override{return ready_&&lease_?descriptor_:OutfitDescriptor{};}
    std::uint64_t task_object()const{return task_.object();}
    const std::string& message()const{return message_;}
    unsigned last_status()const{return last_status_;}
private:
    const HostApi* api_;NativePort& port_;MemoryReader read_;QualifiedType type_;ScriptTask task_;
    CompositionSubject before_;OutfitDescriptor descriptor_{},candidate_{};std::uint64_t expected_{},qualified_type_{},deadline_{};unsigned stable_{};bool ready_{},success_seen_{},lease_{},release_uncertain_{};std::string message_;unsigned last_status_{};
    TaskObservation observe(std::uint64_t object){
        std::uint8_t status=0;if(read_(object+0x12,&status,1))last_status_=status;
        const auto result=inspect_outfit_task(read_,object,qualified_type_);
        if(result.state==MeasuredTaskState::Pending)return {};
        if(result.state==MeasuredTaskState::Invalid)return {TaskObservation::State::Refused,"Catalogue Task metadata refused; pin retained"};
        if(result.state!=MeasuredTaskState::Success)return {TaskObservation::State::Failed,"Catalogue Task canceled/faulted"};
        if(!success_seen_){success_seen_=true;return {};}
        if(!static_cast<std::uint32_t>(result.descriptor.low)){stable_=0;return {};}
        if(result.descriptor.low==candidate_.low&&result.descriptor.high==candidate_.high)++stable_;else{candidate_=result.descriptor;stable_=1;}
        if(stable_<2)return {};
        descriptor_=result.descriptor;lease_=true;return {TaskObservation::State::Complete,"Stable catalogue descriptor retained without applying outfit"};
    }
};
}
