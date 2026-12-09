// Original transient source lease for an immutable explicit wardrobe request.
#pragma once
#include "composition.hpp"
namespace mandy {
class WardrobeSourcePreflight {
public:
    using Capture=std::function<std::optional<CompositionSubject>()>;
    WardrobeSourcePreflight(std::shared_ptr<CompositionAssets> assets,Capture observed,Capture strict,Capture identity)
        :assets_(std::move(assets)),observed_(std::move(observed)),strict_(std::move(strict)),identity_(std::move(identity)){}
    bool begin(CompositionSubject before,std::uint64_t epoch,std::uint64_t now,std::vector<CompositionChoice> choices={},bool host_recovery=false,std::uint64_t replacement_model=0,std::uint64_t replacement_provider=0){
        if(active()||held()||!assets_||!observed_||!strict_||!identity_||!epoch||!before.ped||(before.parts.empty()&&!host_recovery))return false;
        before_=std::move(before);choices_=std::move(choices);epoch_=epoch;cancelled_=success_=job_finished_=false;verified_=false;stable_=0;next_=now+500;
        CompositionPlan plan;plan.before=before_;plan.mandy_identity=!replacement_model;plan.replacement_model=replacement_model;plan.replacement_provider={replacement_provider,0xff030404};
        stage_="preparing-user-provider";message_="Preparing selected-character metadata for the captured clothing choice";
        auto result=CompositionAssetState::Uncertain;try{result=assets_->begin(plan,now);}catch(...){}
        if(result==CompositionAssetState::Ready)validate_ready(now);
        else if(result!=CompositionAssetState::Pending)stop("Explicit source preparation refused or uncertain",now);
        return active();
    }
    void advance(std::uint64_t now,std::uint64_t epoch){
        if(!active()||now<next_)return;next_=now+500;
        if(epoch!=epoch_){cancel(now);return;}
        if(stage_=="user-provider-job")return; // Original backend owns gameplay cleanup.
        if(stage_=="draining-user-provider"){drain(now);return;}
        if(stage_=="checking-user-provider-release"){
            const auto actual=observed_();if(!actual||!same_subject(*actual,after_)||!same_parts(actual->parts,after_.parts)){stable_=0;if(now>=deadline_)finish(false,"Actor/selection changed after provider release");return;}
            if(++stable_>=2)finish(true,"Explicit clothing selection confirmed; source/recipe resources released");return;
        }
        const auto identity=identity_();if(cancelled_||!identity||!same_subject(*identity,before_)){stop("Explicit clothing target changed or request was cancelled",now);return;}
        if(stage_=="user-provider-ready")return;
        auto result=CompositionAssetState::Uncertain;try{result=assets_->poll(now);}catch(...){}
        if(result==CompositionAssetState::Ready)validate_ready(now);
        else if(result!=CompositionAssetState::Pending)stop("Explicit source preparation failed",now);
    }
    bool ready()const{return stage_=="user-provider-ready";}
    void dispatched(bool accepted,std::uint64_t now){if(!ready())return;if(accepted){stage_="user-provider-job";message_="Qualified clothing backend is running with selected-character metadata held";}else stop("Original strict clothing backend refused the captured request",now);}
    void job_finished(bool success,std::uint64_t now){
        if(stage_!="user-provider-job")return;job_finished_=true;success_=success&&!cancelled_;
        const auto actual=observed_();if(!actual||!same_subject(*actual,before_))success_=false;else after_=*actual;
        stage_="draining-user-provider";message_="Clothing backend is clean; draining source provider last";drain(now);
    }
    void cancel(std::uint64_t now){cancelled_=true;verified_=false;if(stage_=="user-provider-job")return;stop("A newer user request cancelled this captured clothing request",now);}
    bool active()const{return stage_!="idle"&&stage_!="complete"&&stage_!="failed";}
    bool held()const{return assets_&&assets_->held();}
    bool dispatched()const{return stage_=="user-provider-job";}
    bool verified()const{return verified_;}
    const std::string& stage()const{return stage_;}const std::string& message()const{return message_;}
    const CompositionSubject& before()const{return before_;}
    const std::vector<CompositionChoice>& choices()const{return choices_;}
private:
    std::shared_ptr<CompositionAssets> assets_;Capture observed_,strict_,identity_;CompositionSubject before_,after_;std::vector<CompositionChoice> choices_;
    std::uint64_t epoch_{},next_{},deadline_{};unsigned stable_{};bool cancelled_{},success_{},job_finished_{},verified_{};
    std::string stage_{"idle"},message_;
    static bool same_sources(const CompositionSubject& a,const CompositionSubject& b){
        if(!same_subject(a,b)||!same_parts(a.parts,b.parts))return false;std::map<std::uint32_t,CompositionRow>x,y;
        for(const auto& part:a.parts){if(!part.source_provenance&&!part.owned_definition_observed)return false;x.emplace(part.key,composition_row(part));}
        for(const auto& part:b.parts){if(!part.source_provenance&&!part.owned_definition_observed)return false;y.emplace(part.key,composition_row(part));}return x==y;
    }
    void validate_ready(std::uint64_t now){
        const auto actual=strict_();if(cancelled_||!actual||!same_sources(before_,*actual)||!std::all_of(actual->parts.begin(),actual->parts.end(),[](const auto& part){return part.registered;})){stop("Player/source changed or metadata unregistered after provider preparation",now);return;}
        stage_="user-provider-ready";message_="Captured clothing request has a fresh unchanged registered target";
    }
    void stop(std::string why,std::uint64_t now){success_=false;message_=std::move(why);stage_="draining-user-provider";drain(now);}
    void drain(std::uint64_t now){
        bool clean=false;try{clean=assets_->release(now)&&!assets_->held();}catch(...){}
        if(!clean)return;
        if(success_&&job_finished_&&!cancelled_){stage_="checking-user-provider-release";deadline_=now+5000;stable_=0;return;}
        finish(false,message_+"; source provider released without further mutation");
    }
    void finish(bool success,std::string message){verified_=success;success_=success;stage_=success?"complete":"failed";message_=std::move(message);}
};
}
