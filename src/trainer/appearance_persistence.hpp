// Original desired-selection controller. Observed story outfits never become intent.
#pragma once
#include "composition.hpp"
#include "../appearance/mandy_identity_policy.hpp"
#include "../appearance/replacement_identity.hpp"
namespace mandy {
struct AppearanceIntentFunctions {
    std::uint32_t(*capability)(){};
    int(*capture)(std::uint64_t,std::uint64_t,std::uint64_t,std::uint64_t*){};
    int(*original)(std::uint64_t,std::uint64_t,void*,std::uint32_t,std::uint32_t*){};
    int(*prepare)(std::uint64_t,std::uint64_t,std::uint64_t,void*){};
    std::uint32_t(*matches)(std::uint64_t,std::uint64_t,std::uint64_t,std::uint32_t){};
    int(*discard)(std::uint64_t,std::uint64_t){};
};
class AppearancePersistence {
public:
    using Capture=std::function<std::optional<CompositionSubject>()>;
    AppearancePersistence(CompositionBackend engine,AppearanceIntentFunctions functions,
        std::function<std::uint64_t(Entity)> pointer,std::uint64_t session,Capture observed)
        :engine_(std::move(engine)),functions_(functions),pointer_(std::move(pointer)),session_(session),observed_(std::move(observed)){}
    // Called for explicit user appearance requests before normal busy checks.
    // A rejected request can suspend automatic restoration but cannot overwrite
    // desired data. Only a separately confirmed successful request may commit.
    std::uint64_t user_requested(){++epoch_;request_pending_=true;suspended_=true;verified_=false;if(controller_&&controller_owned())controller_->cancel();if(provider_waiting_||provider_stopping_)stop_provider("Explicit request cancelled source preparation",last_now_);
        stage_=held()?"draining-for-user":"waiting-for-user-result";message_="User selection takes priority; automatic restoration is suspended";return epoch_;}
    void user_result(std::uint64_t epoch,bool accepted,std::uint64_t now){
        if(epoch!=epoch_)return;request_pending_=false;
        if(accepted){accepted_epoch_=epoch;return;}
        suspended_=false;retry_after_=now+5000;stage_=held()?"draining":"request-refused";
        message_="Request was refused, not queued or applied; recorded selection is unchanged and will resume after cleanup/backoff";
    }
    void user_failed(std::uint64_t epoch,std::uint64_t now){if(epoch!=accepted_epoch_)return;accepted_epoch_=committed_epoch_;suspended_=false;retry_after_=now+5000;message_="Explicit operation failed; desired data unchanged; awaiting clean idle before resuming";}
    bool selected(const CompositionSubject& actual,std::uint64_t epoch,bool enable,std::uint64_t now,
                  const CompositionSubject* confirmed_hair=nullptr){
        if(confirmed_hair&&(!same_subject(actual,*confirmed_hair)||!same_parts(actual.parts,confirmed_hair->parts)))return false;
        if((request_pending_?epoch!=epoch_:epoch!=accepted_epoch_)||held()||!capable()||!actual.ped||!actual.process_token||!matches_selected_core(actual,confirmed_hair!=nullptr)){message_="Chosen appearance could not be bound; previous intent retained and automatic restoration suspended";return false;}
        const auto pointer=pointer_(actual.ped);std::uint64_t next=0;
        if(!pointer||functions_.capture(pointer,session_,revision_,&next)||!next){message_="Fresh desired-selection authority refused; previous intent retained without replay";return false;}
        std::array<CompositionRow,128> rows{};std::uint32_t count=0;
        if(functions_.original(session_,next,rows.data(),128,&count)||count!=actual.parts.size()){revision_=next;message_="Desired authority captured but metadata unavailable; automatic restoration suspended";return false;}
        const auto still=engine_.identity?engine_.identity():engine_.capture();
        if(!still||!same_subject(actual,*still)||pointer_(actual.ped)!=pointer){revision_=next;message_="Actual PLAYER_PED_ID changed during desired capture; automatic replay suspended";return false;}
        CompositionSubject desired=actual;desired.parts.clear();
        for(std::uint32_t i=0;i<count;++i){const auto& row=rows[i];const auto at=std::find_if(actual.parts.begin(),actual.parts.end(),[&](const auto& p){return p.key==row.key&&p.state==row.selected_state&&p.category==row.category;});
            if(at==actual.parts.end()){revision_=next;message_="Desired source differs from successful selection; automatic restoration suspended";return false;}
            auto part=*at;part.requested_state=row.state;part.context=row.context;part.source_extra=row.extra;part.source_provenance=true;part.source_basis=CompositionSource::ActualActor;desired.parts.push_back(part);}
        if(confirmed_hair&&replacement_model_){
            // Only a verified Enter, re-read on the same actor and successfully
            // captured by the host, can change the hair expected on later polls.
            const auto hair=[](const auto& part){return part.category==0x864b03ae;};
            auto original=std::find_if(replacement_source_.begin(),replacement_source_.end(),hair);
            auto worn=std::find_if(desired.parts.begin(),desired.parts.end(),hair);
            if(original!=replacement_source_.end()&&worn!=desired.parts.end())*original=*worn;
        }
        desired_=std::move(desired);revision_=next;accepted_epoch_=committed_epoch_=epoch;request_pending_=false;enabled_=enable||enabled_;suspended_=false;verified_=true;attempts_=0;next_poll_=now+500;candidate_=0;candidate_since_=0;stable_match_since_=now;window_since_=now;
        controller_.reset();stage_=enabled_?"watching":"off";message_="Explicit chosen replacement core and clothes recorded; streamed outfits cannot update this intent";return true;
    }
    void timeout(std::uint64_t now){
        // Only an owned Mandy restore can retry. Manual cancellation, other
        // replacements and user selections keep their original suspension.
        const bool mandy=!replacement_model_||replacement_model_==0x95460bfdb3907738ull;
        const bool retry=held()&&mandy&&enabled_&&!suspended_&&
            !request_pending_&&attempt_epoch_==epoch_;
        suspended_=!retry;
        verified_=false;candidate_=0;candidate_since_=0;stable_match_since_=0;
        if(retry)retry_after_=(std::max)(retry_after_,now+std::uint64_t{5000});
        if(controller_&&controller_owned())controller_->cancel();
        if(provider_waiting_||provider_stopping_)stop_provider("Restoration timed out",now);
        stage_=held()?"draining":retry?"backoff":enabled_?"suspended":"off";
        message_=retry?"Automatic restoration timed out. Retrying after cleanup and cooldown":"Automatic restoration cancelled while suspended";
    }
    void disable(){enabled_=false;suspended_=true;verified_=false;if(controller_&&controller_owned())controller_->cancel();if(provider_waiting_||provider_stopping_)stop_provider("Persistence disabled during source preparation",last_now_);stage_=held()?"draining":"off";message_="Appearance persistence disabled; outstanding native ownership still drains normally";}
    bool recover(std::uint64_t now){return controller_&&!controller_->active()&&controller_->recovery_pending()&&controller_->recover(now);}
    void yield_to_travel(std::uint64_t now){if(controller_&&controller_owned())controller_->cancel();if(provider_waiting_||provider_stopping_)stop_provider("Travel cancelled source preparation",now);retry_after_=now+5000;message_="Travel waits for existing appearance ownership to drain; no relocation may start yet";}
    using FaceRepair=std::function<bool(const CompositionSubject&)>;
    using Seated=std::function<bool(Entity)>;
    void advance(std::uint64_t now,bool other_busy,const FaceRepair& repair={},const Seated& seated={}){
        paused_=other_busy;last_now_=now;
        if(provider_waiting_||provider_stopping_){if(now<next_poll_)return;next_poll_=now+active_poll_ms;advance_provider(now,other_busy);return;}
        if(controller_&&controller_owned()){
            if(now<next_poll_)return;next_poll_=now+active_poll_ms;
            controller_->advance(now);stage_=controller_->stage();message_=controller_->message();
            if(controller_->active()&&controller_->stage()=="cleanup-unresolved")message_+="; an invalid or replaced actor is never retargeted; held recovery requires qualification/acknowledgement";
            if(!held()){verified_=controller_->states_verified()&&attempt_epoch_==epoch_&&!suspended_;stage_=verified_?"watching":controller_->recovery_pending()?"recovery-pending":"backoff";
                retry_after_=now+(5000ull<<(std::min)(attempts_?attempts_-1:0u,3u));candidate_=0;candidate_since_=0;stable_match_since_=verified_?now:0;if(verified_)message_="Chosen model/core and clothing restored; native resources released; visual coverage remains separate";}
            return;
        }
        if(!enabled_||suspended_||now<next_poll_)return;next_poll_=now+500;
        if(other_busy){verified_=false;candidate_=0;candidate_since_=0;stage_="waiting-for-idle";return;}
        const auto current=observed_?observed_():std::nullopt;observed_at_=now;
        if(!current){verified_=false;candidate_=0;stage_="observation-unavailable";message_="Current selected-player readback is unavailable; this is not evidence of a persona/model switch";return;}
        if(current->parts.empty()||current->parts.size()>128){verified_=false;candidate_=0;stage_="observation-unavailable";message_="Actual player selected-component set is empty or unqualified; desired model/persona are not inferred to have changed";return;}
        if(!same_role(*current)){verified_=false;candidate_=0;stage_="unsupported-context";message_="Current player persona/model is outside the captured role; cutscene clones and story switches are not redirected";return;}
        verified_=same_parts(current->parts,desired_.parts);
        if(verified_){candidate_=0;candidate_since_=0;if(!stable_match_since_)stable_match_since_=now;
            if(now>=stable_match_since_&&now-stable_match_since_>=5000){attempts_=0;window_since_=now;}stage_="watching";return;}
        stable_match_since_=0;
        const auto digest=revision_of(*current);
        if(!digest){candidate_=0;stage_="unqualified";return;}
        const auto loss=repair?mandy_loss(*current):Loss::Other;
        if(loss==Loss::Footwear&&seated&&seated(current->ped)){
            candidate_=candidate_since_=0;stage_="bed-footwear";
            message_="Face retained. Keeping the selected shoes recorded until leaving the bed";return;
        }
        if(candidate_!=digest){candidate_=digest;candidate_since_=now;stage_="debouncing";return;}
        if(now<candidate_since_||now-candidate_since_<1000||now<retry_after_)return;
        if(attempts_>=3){if(now>=window_since_&&now-window_since_>=60000){attempts_=0;window_since_=now;}else{stage_="attempt-limit";message_="Repeated scene writer: three attempts in this retry window; backing off without giving up the desired selection";return;}}
        if(!capable()){stage_="unqualified";message_="Fresh mutation profile unavailable; desired intent retained without applying";return;}
        if(loss==Loss::Face){
            // The same bounded watchdog applies to the shared replacement job.
            // It owns its own providers. Do not begin a second restore here.
            if(!attempts_)window_since_=now;
            ++attempts_;candidate_=candidate_since_=0;retry_after_=now+5000;
            const bool started=repair(*current);
            stage_=started?"repairing-face":"backoff";
            message_=started?"Restoring Mandy with the clothes still worn":"Mandy repair unavailable. Original selection retained";
            return;
        }
        // An actual owned-definition observation may outlive catalogue rows.
        // Start the off-actor source lease before requiring their registration.
        CompositionSubject before=*current;
        if(!std::all_of(before.parts.begin(),before.parts.end(),[](const auto& part){return part.owned_definition_observed;})){
            const auto strict=engine_.capture?engine_.capture():std::nullopt;
            if(!strict||!same_subject(before,*strict)||!same_parts(before.parts,strict->parts)){candidate_=0;stage_="debouncing";return;}before=*strict;
        }
        pending_plan_={};pending_plan_.before=std::move(before);pending_plan_.appearance_intent=true;pending_plan_.host_recovery=true;pending_plan_.mandy_identity=!replacement_model_;pending_plan_.replacement_model=replacement_model_;pending_plan_.replacement_provider={replacement_provider_,0xff030404};
        for(const auto& part:desired_.parts)pending_plan_.rows.push_back(composition_row(part));
        if(!engine_.assets){stage_="unqualified";message_="Selected character source provider unavailable; no restore acquired";return;}
        if(!attempts_)window_since_=now;attempt_epoch_=epoch_;++attempts_;provider_waiting_=true;
        CompositionAssetState state=CompositionAssetState::Uncertain;try{state=engine_.assets->begin(pending_plan_,now);}catch(...){}
        next_poll_=now+active_poll_ms;stage_="preparing-intent-provider";message_="Preparing genuine selected-character metadata before strict restoration checks";
        if(state==CompositionAssetState::Refused||state==CompositionAssetState::Uncertain)stop_provider("Selected-character source acquisition refused or uncertain; no recipe submitted",now);
        else if(state==CompositionAssetState::Ready)provider_ready(now);
    }
    bool enabled()const{return enabled_;}bool suspended()const{return suspended_;}bool verified()const{return verified_;}
    bool held()const{return provider_waiting_||provider_stopping_||controller_owned();}
    bool provider_pending()const{return provider_waiting_||provider_stopping_;}
    bool provider_resources_held()const{return engine_.assets&&engine_.assets->held();}
    bool due(std::uint64_t now)const{return now>=next_poll_&&(held()||(enabled_&&!suspended_));}
    std::uint64_t epoch()const{return epoch_;}std::uint64_t revision()const{return revision_;}unsigned attempts()const{return attempts_;}
    std::uint64_t observed_at()const{return observed_at_;}
    const std::string& stage()const{return stage_;}const std::string& message()const{return message_;}
    const CompositionSubject& desired()const{return desired_;}
    void replacement_profile(std::uint64_t model,std::uint64_t provider,std::vector<CompositionPart> source){
        replacement_model_=model;replacement_provider_=provider;replacement_source_=std::move(source);
    }
    bool selected_role(const CompositionSubject& subject)const{return same_role(subject);}
    // A clothing-only edit may use the live story outfit even when it has
    // replaced the selected costume. Never treat it as a verified replacement.
    bool wardrobe_identity(const CompositionSubject& live)const{
        if(!live.ped||!live.process_token||live.persona!=0xd058819f||live.parts.empty()||live.parts.size()>128||
           !pm::appearance::replacement_identity::player_model(live.model))return false;
        if(replacement_model_&&matches_selected_core(live))return true;
        if(live.model!=0x6b13b6b43f959856ull&&live.model!=0x95460bfdb3907738ull)return false;
        const auto marker=[&](std::uint32_t key){
            return std::count_if(live.parts.begin(),live.parts.end(),[&](const auto& p){
                return (p.registered||p.owned_definition_observed)&&p.key==key&&p.state==0x44e21c90&&p.kind!=CompositionKind::Clothing;
            })==1;
        };
        return (marker(0xda41b1ae)&&marker(0x806b7d17)&&marker(0x2d338191))||
               (marker(0x144e6ee3)&&marker(0x492eee75)&&marker(0x07d27af3));
    }
    bool matches_selected_core(const CompositionSubject& subject,bool salon=false)const{
        if(!replacement_model_)return core(subject);if(subject.persona!=0xd058819f||!pm::appearance::replacement_identity::player_model(subject.model))return false;
        std::vector<CompositionRow> actual,source;std::map<std::uint32_t,CompositionKind> kinds;
        for(const auto& part:subject.parts){if(!part.registered&&!part.owned_definition_observed)return false;actual.push_back(composition_row(part));kinds[part.category]=part.kind;}
        for(const auto& part:replacement_source_){source.push_back(composition_row(part));kinds[part.category]=part.kind;}
        namespace identity=pm::appearance::replacement_identity;
        if(!identity::supported(replacement_model_,replacement_provider_))return false;
        const auto kind=[&](auto cat){return static_cast<unsigned>(kinds.at(cat));};
        const std::span<const CompositionRow> live(actual),donor(source);
        return salon?identity::styled_core_matches(live,donor,kind):identity::core_matches(live,donor,kind);
    }
    static bool core(const CompositionSubject& subject){for(const auto& core:pm::appearance::mandy_identity::core){unsigned count=0;for(const auto& part:subject.parts)
        if((part.registered||part.owned_definition_observed)&&part.key==core.key&&part.state&&part.category==core.category)++count;if(count!=1)return false;}return true;}
private:
    // Service an owned source/recipe promptly within the clothing watchdog.
    // Passive player observations retain their 500 ms interval.
    static constexpr std::uint64_t active_poll_ms=100;
    CompositionBackend engine_;AppearanceIntentFunctions functions_;std::function<std::uint64_t(Entity)> pointer_;std::uint64_t session_{};Capture observed_;
    std::uint64_t replacement_model_{},replacement_provider_{};std::vector<CompositionPart> replacement_source_;
    CompositionSubject desired_;std::unique_ptr<CompositionController> controller_;
    CompositionPlan pending_plan_;CompositionSubject prepared_before_;
    bool provider_waiting_{},provider_stopping_{};std::string provider_stop_message_;std::uint64_t last_now_{};
    std::uint64_t epoch_{},revision_{},attempt_epoch_{},accepted_epoch_{},committed_epoch_{},next_poll_{},candidate_{},candidate_since_{},retry_after_{},stable_match_since_{},window_since_{};unsigned attempts_{};std::uint64_t observed_at_{};
    bool enabled_{},suspended_{},verified_{},paused_{},request_pending_{};std::string stage_{"off"},message_{"Select a replacement to preserve the explicitly selected appearance and clothes"};
    bool capable()const{return session_&&pointer_&&engine_.qualified&&engine_.qualified()&&functions_.capability&&functions_.capability()==1&&functions_.capture&&functions_.original&&functions_.prepare&&functions_.matches&&functions_.discard;}
    bool same_role(const CompositionSubject& actual)const{return actual.ped&&actual.process_token==desired_.process_token&&actual.persona==desired_.persona&&(actual.model==desired_.model||(replacement_model_&&pm::appearance::replacement_identity::player_model(actual.model)))&&actual.parts.size()<=128&&!actual.parts.empty();}
    enum class Loss { Other, Face, Footwear };
    Loss mandy_loss(const CompositionSubject& live)const{
        if((replacement_model_&&replacement_model_!=0x95460bfdb3907738ull)||
           !same_subject(desired_,live)||live.parts.size()>=desired_.parts.size())return Loss::Other;
        // revision_of already excluded duplicates and unqualified observations.
        // Only allow exact omissions. Extras, changed states and different
        // garments still require the normal exact-selection reconciliation.
        bool head=false,detail=false,shoes=false;
        std::size_t matched=0;
        for(const auto& part:desired_.parts){
            const auto at=std::find_if(live.parts.begin(),live.parts.end(),
                [&](const auto& p){return p.key==part.key;});
            if(at!=live.parts.end()){
                if(at->state!=part.state||at->category!=part.category)return Loss::Other;
                ++matched;
            }else if(part.key==0xda41b1ae)head=true;
            else if(part.key==0x9342c964||part.key==0x4ede6da6)detail=true;
            else if(part.category==0xd7c6badd)shoes=true;
            else return Loss::Other;
        }
        if(matched!=live.parts.size())return Loss::Other;
        if(head)return Loss::Face;
        return shoes&&!detail?Loss::Footwear:Loss::Other;
    }
    static std::uint64_t revision_of(const CompositionSubject& actual){
        std::uint64_t hash=1469598103934665603ull;auto add=[&](std::uint64_t v){hash^=v;hash*=1099511628211ull;};
        add(actual.ped.lo);add(actual.ped.hi);add(actual.selector);std::map<std::uint32_t,std::pair<std::uint32_t,std::uint32_t>> parts;
        for(const auto& p:actual.parts)if((!p.registered&&!p.owned_definition_observed)||!p.key||!p.state||!parts.emplace(p.key,std::pair{p.state,p.category}).second)return 0;
        for(const auto& [key,value]:parts){add(key);add(value.first);add(value.second);}return hash;
    }
    bool controller_owned()const{return controller_&&(controller_->active()||controller_->lease_held()||controller_->recovery_pending());}
    static bool same_source_observation(const CompositionSubject& a,const CompositionSubject& b){
        if(!same_subject(a,b)||!same_parts(a.parts,b.parts))return false;
        std::map<std::uint32_t,CompositionRow> x,y;
        for(const auto& part:a.parts){if(!(part.source_provenance||part.owned_definition_observed))return false;x.emplace(part.key,composition_row(part));}
        for(const auto& part:b.parts){if(!(part.source_provenance||part.owned_definition_observed))return false;y.emplace(part.key,composition_row(part));}
        return x==y;
    }
    void stop_provider(std::string why,std::uint64_t now){
        provider_waiting_=false;provider_stopping_=true;provider_stop_message_=std::move(why);verified_=false;stage_="draining-intent-provider";message_=provider_stop_message_;
        drain_provider(now);
    }
    void drain_provider(std::uint64_t now){
        bool clean=!engine_.assets;try{if(engine_.assets)clean=engine_.assets->release(now)&&!engine_.assets->held();}catch(...){}
        if(!clean){stage_="draining-intent-provider";message_=provider_stop_message_+"; provider ownership retained until safe drain";return;}
        provider_stopping_=provider_waiting_=false;pending_plan_={};retry_after_=now+5000;candidate_=0;stage_=enabled_&&!suspended_?"backoff":enabled_?"waiting-for-user-result":"off";message_=provider_stop_message_+"; provider released without actor mutation";
    }
    void advance_provider(std::uint64_t now,bool busy){
        if(provider_stopping_){drain_provider(now);return;}
        if(attempt_epoch_!=epoch_||suspended_||!enabled_||busy){stop_provider("New user/travel priority cancelled source preparation",now);return;}
        const auto identity=engine_.identity?engine_.identity():std::nullopt;
        if(!identity||!same_subject(*identity,pending_plan_.before)){stop_provider("Actual player generation changed during source preparation",now);return;}
        CompositionAssetState state=CompositionAssetState::Uncertain;try{state=engine_.assets->poll(now);}catch(...){}
        if(state==CompositionAssetState::Pending)return;
        if(state!=CompositionAssetState::Ready){stop_provider("Selected-character source preparation failed; desired intent retained",now);return;}
        provider_ready(now);
    }
    void provider_ready(std::uint64_t now){
        if(attempt_epoch_!=epoch_||suspended_||paused_||!capable()){stop_provider("Source ready but restoration priority/profile changed",now);return;}
        const auto strict=engine_.capture?engine_.capture():std::nullopt;
        if(!strict||!same_source_observation(pending_plan_.before,*strict)||!std::all_of(strict->parts.begin(),strict->parts.end(),[](const auto& part){return part.registered;})){
            stop_provider("Actual player/source changed or metadata still unregistered after provider preparation",now);return;}
        pending_plan_.before=*strict;prepared_before_=*strict;provider_waiting_=false;
        controller_=std::make_unique<CompositionController>(backend(),[this](const CompositionPlan& p){
            if(!p.appearance_intent||attempt_epoch_!=epoch_||suspended_||!same_role(p.before)||p.rows.size()!=desired_.parts.size())return false;
            for(std::size_t i=0;i<p.rows.size();++i)if(p.rows[i]!=composition_row(desired_.parts[i]))return false;return true;});
        const bool accepted=controller_->begin(pending_plan_,now);stage_=controller_->stage();message_=controller_->message();
        if(!accepted&&!controller_->active()&&!controller_->recovery_pending()){
            controller_.reset();stop_provider("Strict intent recipe preparation refused",now);
        }
    }
    CompositionBackend backend(){auto out=engine_;
        // Read-only checks use actual owned definitions after catalogue release;
        // every mutation still performs a fresh strict registered capture.
        out.capture=[this](){return observed_?observed_():std::nullopt;};
        out.qualified=[this](){return capable();};
        out.prepare=[this](const CompositionPlan& plan){if(paused_||attempt_epoch_!=epoch_||suspended_||!plan.appearance_intent)return CompositionPrepared{};
            const auto actual=engine_.capture?engine_.capture():std::nullopt;if(!actual||!same_source_observation(*actual,plan.before)||!std::all_of(actual->parts.begin(),actual->parts.end(),[](const auto& part){return part.registered;}))return CompositionPrepared{};prepared_before_=*actual;OutfitDescriptor desc{};
            const auto code=functions_.prepare(pointer_(plan.before.ped),session_,revision_,&desc);return CompositionPrepared{code==0?GarmentSubmission::Accepted:code==6?GarmentSubmission::Uncertain:GarmentSubmission::Refused,code==0?desc:OutfitDescriptor{}};};
        out.replace=[this](Entity target,OutfitDescriptor desc){
            // Exact rollback has separate host-owned authority and must drain
            // even after the user pauses/replaces the desired-selection job.
            if(functions_.matches(session_,revision_,desc.low,desc.high)!=1)return engine_.replace(target,desc);
            if(paused_||suspended_||attempt_epoch_!=epoch_)return GarmentSubmission::Refused;
            const auto actual=engine_.capture?engine_.capture():std::nullopt;
            if(!actual||!same_source_observation(*actual,prepared_before_)||!std::all_of(actual->parts.begin(),actual->parts.end(),[](const auto& part){return part.registered;}))return GarmentSubmission::Refused;
            return engine_.replace(target,desc);};
        out.owned=[this](OutfitDescriptor desc,const CompositionPlan& plan){return plan.appearance_intent?functions_.matches(session_,revision_,desc.low,desc.high)==1:engine_.owned&&engine_.owned(desc,plan);};return out;}
};
}
