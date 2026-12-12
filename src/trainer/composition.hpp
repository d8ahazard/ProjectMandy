// Original whole-selection wardrobe planning. No game data or asset payloads.
#pragma once
#include "garment_controller.hpp"
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <utility>

namespace mandy {
enum class CompositionKind { Unknown,Identity,Clothing,BodyDetail };
enum class CompositionSource {Metadata,ActualActor,ExactProvider,NativeBody,CategoryTemplate};
struct CompositionPart {
    std::uint32_t key{},state{},category{},context{};
    CompositionKind kind{CompositionKind::Unknown};
    bool registered{};
    std::uint32_t requested_state{},source_extra{};bool source_provenance{};
    CompositionSource source_basis{CompositionSource::Metadata};
    bool owned_definition_observed{}; // Observation only; never substitutes for registration.
};
struct CompositionSubject {
    Entity ped{};std::uint32_t persona{},selector{};std::uint64_t model{},process_token{};
    std::vector<CompositionPart> parts;
};
// Version2 preserves all six native source DWORDs and their actual order.
struct CompositionRow {
    std::uint32_t key{},state{},selected_state{},category{},context{},extra{};
    bool operator==(const CompositionRow&)const=default;
};
static_assert(sizeof(CompositionRow)==24);
inline CompositionRow composition_row(const CompositionPart& part){return {part.key,part.requested_state?part.requested_state:part.state,part.state,part.category,part.context,part.source_extra};}
struct CompositionPlan {
    CompositionSubject before;
    std::vector<CompositionRow> rows;
    std::vector<CompositionPart> protected_parts;
    struct BodyChange {CompositionPart part;bool add{};};
    std::optional<BodyChange> body_change;
    bool mandy_identity{};
    bool host_recovery{};
    bool appearance_intent{}; // Host-owned explicit selection, never caller-row authority.
    std::uint64_t replacement_model{};
    OutfitDescriptor replacement_provider{};
};
inline bool known_body_part(const CompositionPart& part){return part.registered&&part.kind==CompositionKind::BodyDetail&&
    ((part.key==0xc4a50ff5&&part.state==0x44e21c90&&part.category==0x560bfb65&&part.context==0x3a30a5f3)||
     (part.key==0x7d49e472&&part.state==0x339ebdba&&part.category==0x2a7a13a4&&part.context==0xb2a72a35));}
inline bool composition_body_change(CompositionPlan& plan,const CompositionPart& part,bool add){
    if(plan.body_change||!known_body_part(part))return false;
    const auto at=std::find_if(plan.rows.begin(),plan.rows.end(),[&](const auto& row){return row.key==part.key;});
    if(add){if(at!=plan.rows.end()||plan.rows.size()>=128)return false;plan.rows.push_back(composition_row(part));}
    else{if(at==plan.rows.end()||at->selected_state!=part.state||at->category!=part.category||at->context!=part.context)return false;plan.rows.erase(at);std::erase_if(plan.protected_parts,[&](const auto& current){return current.key==part.key;});}
    plan.body_change=CompositionPlan::BodyChange{part,add};return true;
}
struct CompositionChoice {std::uint32_t category{},key{},state{};bool enabled{true};};
using CompositionLookup=std::function<std::optional<CompositionPart>(std::uint32_t,std::uint32_t)>;
inline bool same_subject(const CompositionSubject& a,const CompositionSubject& b){
    return a.ped&&b.ped&&a.ped.lo==b.ped.lo&&a.ped.hi==b.ped.hi&&a.persona==b.persona&&a.model==b.model&&a.selector==b.selector&&a.process_token==b.process_token;
}
inline bool same_parts(const std::vector<CompositionPart>& a,const std::vector<CompositionPart>& b){
    if(a.size()!=b.size())return false;
    std::map<std::uint32_t,std::pair<std::uint32_t,std::uint32_t>> x,y;
    for(const auto& p:a)if(!x.emplace(p.key,std::pair{p.state,p.category}).second)return false;
    for(const auto& p:b)if(!y.emplace(p.key,std::pair{p.state,p.category}).second)return false;
    return x==y;
}
inline bool plan_composition(const CompositionSubject& current,std::span<const CompositionChoice> choices,
    bool clear_clothing,const CompositionLookup& lookup,CompositionPlan& out,std::string& why){
    out={};why.clear();
    if(!current.ped||!current.persona||!current.model||!current.process_token||current.parts.empty()||current.parts.size()>128||choices.size()>64||!lookup){why="A stable current-process native subject and registered selection are required";return false;}
    std::vector<CompositionPart> selected;std::set<std::uint32_t> keys;
    out.before=current;out.before.parts.clear();
    for(const auto& part:current.parts){const auto registered=lookup(part.key,part.state);
        if(!part.key||!part.state||!registered||!registered->registered||registered->key!=part.key||registered->state!=part.state||registered->category!=part.category||!keys.insert(part.key).second){why="Current component metadata is missing, duplicated or stale";out={};return false;}
        // Source context/order/flags belong to the actual captured recipe.
        const auto actual=part.source_provenance?part:*registered;selected.push_back(actual);out.before.parts.push_back(actual);if(actual.kind!=CompositionKind::Clothing)out.protected_parts.push_back(actual);
    }
    if(out.protected_parts.empty()){why="No positively retained native identity selection is available";out={};return false;}
    if(clear_clothing)std::erase_if(selected,[](const auto& part){return part.kind==CompositionKind::Clothing;});
    std::set<std::uint32_t> categories;
    const bool native_sources=std::any_of(current.parts.begin(),current.parts.end(),[](const auto& part){return part.source_provenance;});
    for(const auto& choice:choices){
        if(!choice.category||!categories.insert(choice.category).second){why="Choose at most one item per clothing category";out={};return false;}
        std::optional<CompositionPart> replacement;
        if(choice.enabled){replacement=lookup(choice.key,choice.state);
            if(!replacement||!replacement->registered||replacement->key!=choice.key||replacement->state!=choice.state||replacement->category!=choice.category||replacement->kind!=CompositionKind::Clothing){why="The requested state is not a positively classified registered garment";out={};return false;}
            // A captured scene row is stronger provenance than a catalogue row.
            for(const auto& old:current.parts)if(old.key==choice.key&&old.state==choice.state)replacement=old;
            if(native_sources&&!replacement->source_provenance&&replacement->source_basis!=CompositionSource::CategoryTemplate){why="This garment has no same-category native recipe template or prepared source; catalogue metadata alone cannot construct it";out={};return false;}
        }
        const auto pos=std::find_if(selected.begin(),selected.end(),[&](const auto& part){return part.kind==CompositionKind::Clothing&&part.category==choice.category;});
        const auto index=static_cast<std::size_t>(pos-selected.begin());
        std::erase_if(selected,[&](const auto& part){return part.kind==CompositionKind::Clothing&&part.category==choice.category;});
        if(replacement){if(std::any_of(selected.begin(),selected.end(),[&](const auto& part){return part.key==replacement->key;})){why="A garment choice collides with retained native identity";out={};return false;}
            selected.insert(selected.begin()+(std::min)(index,selected.size()),*replacement);}
    }
    if(selected.empty()||selected.size()>128){why="The complete source recipe exceeds the qualified component bound";out={};return false;}
    for(const auto& part:selected)out.rows.push_back(composition_row(part));return true;
}
inline bool composition_matches(const CompositionSubject& actual,const CompositionPlan& plan){
    if(!same_subject(actual,plan.before)||actual.parts.size()!=plan.rows.size())return false;
    std::map<std::uint32_t,std::pair<std::uint32_t,std::uint32_t>> selected;
    for(const auto& part:actual.parts)if(!selected.emplace(part.key,std::pair{part.state,part.category}).second)return false;
    for(const auto& row:plan.rows){const auto at=selected.find(row.key);if(at==selected.end()||at->second!=std::pair{row.selected_state,row.category})return false;}
    return true;
}
inline bool valid_composition_plan(const CompositionPlan& plan){
    if(plan.mandy_identity||plan.host_recovery)return false;
    if(!plan.before.ped||!plan.before.persona||!plan.before.model||!plan.before.process_token||plan.before.parts.empty()||plan.before.parts.size()>128||plan.rows.empty()||plan.rows.size()>128||plan.protected_parts.empty())return false;
    std::map<std::uint32_t,CompositionRow> rows;std::set<std::uint32_t> protected_keys,before_keys;
    for(const auto& row:plan.rows)if(!row.key||!row.state||!row.selected_state||!rows.emplace(row.key,row).second)return false;
    for(const auto& part:plan.protected_parts){
        if(!part.registered||part.kind==CompositionKind::Clothing||!protected_keys.insert(part.key).second)return false;
        const auto at=rows.find(part.key);if(at==rows.end()||at->second!=composition_row(part))return false;
    }
    for(const auto& part:plan.before.parts){
        if(!part.key||!part.state||!before_keys.insert(part.key).second)return false;
        if(part.kind!=CompositionKind::Clothing){
            if(plan.body_change&&!plan.body_change->add&&part.key==plan.body_change->part.key){if(!known_body_part(part)||rows.contains(part.key))return false;continue;}
            if(!protected_keys.contains(part.key))return false;
            const auto at=rows.find(part.key);if(at==rows.end()||at->second!=composition_row(part))return false;
        }
    }
    for(const auto key:protected_keys)if(!before_keys.contains(key))return false;
    if(plan.body_change){const auto& change=*plan.body_change;if(!known_body_part(change.part))return false;const bool was=before_keys.contains(change.part.key),now=rows.contains(change.part.key);if(change.add?(was||!now):(!was||now))return false;}
    return true;
}
struct CompositionPrepared {GarmentSubmission result{GarmentSubmission::Refused};OutfitDescriptor descriptor{};};
enum class CompositionAssetState {Pending,Ready,Refused,Uncertain};
class CompositionAssets {
public:
    virtual ~CompositionAssets()=default;
    virtual CompositionAssetState begin(const CompositionPlan&,std::uint64_t)=0;
    virtual CompositionAssetState poll(std::uint64_t)=0;
    virtual bool release(std::uint64_t)=0;
    virtual bool held()const=0;
    virtual OutfitDescriptor source_descriptor()const{return {};}
};

struct CompositionBackend {
    std::function<bool()> qualified;
    std::function<std::optional<CompositionSubject>()> capture;
    std::function<CompositionPrepared(const CompositionPlan&)> prepare;
    std::function<bool(OutfitDescriptor,const CompositionPlan&)> owned;
    std::function<bool(OutfitDescriptor)> ready;
    std::function<bool(OutfitDescriptor,const CompositionPlan&)> definitions;
    std::function<GarmentSubmission(Entity,OutfitDescriptor)> replace;
    std::function<GarmentSubmission(OutfitDescriptor)> release;
    std::function<bool(Entity,OutfitDescriptor)> attached;
    std::function<GarmentSubmission(OutfitDescriptor)> abandon_attached;
    std::function<CompositionPrepared(const CompositionPlan&)> restore_before;
    std::shared_ptr<CompositionAssets> assets;
    // Optional cheap subject binding while streaming. Actual source rows are
    // still recaptured immediately before preparation/enqueue and after apply.
    std::function<std::optional<CompositionSubject>()> identity;
    // Physical readback only after our submitted recipe caller lease has been
    // released. Actor-owned definitions may remain observable when their
    // global catalogue leaves are no longer resident. This grants no prepare,
    // construction, registration, replacement or recovery authority.
    std::function<std::optional<CompositionSubject>()> observe_after_release;
};
// A complete recipe replaces the selection once, in one owner. Per-item merge
// success is never used as evidence of simultaneous identity/garment survival.
class CompositionController {
public:
    using PlanValidator=std::function<bool(const CompositionPlan&)>;
    explicit CompositionController(CompositionBackend backend,PlanValidator validator=valid_composition_plan):backend_(std::move(backend)),validator_(std::move(validator)){}
    bool begin(CompositionPlan plan,std::uint64_t now){
        if(active_||held_||uncertain_||rollback_pending_)return false;
        if(!backend_.qualified||!backend_.qualified()||!backend_.capture||!backend_.prepare||!backend_.owned||!backend_.ready||!backend_.definitions||!backend_.replace||!backend_.release)return fail("Whole-recipe backend is not qualified");
        if(!validator_||!validator_(plan))return fail("Complete appearance recipe or protected identity is invalid");
        const auto current=backend_.capture();if(!current||!same_subject(*current,plan.before)||!same_parts(current->parts,plan.before.parts))return fail("Current native appearance changed after planning");
        reset_observation_poll();plan_=std::move(plan);original_before_=plan_.before;stable_=ack_stable_=0;submitted_=finished_=recovering_=cancel_requested_=acknowledged_=false;active_=true;failure_.clear();stage_="preparing";
        last_now_=next_poll_=now;asset_wait_=asset_stopping_=asset_recovery_=false;
        if(backend_.assets){
            CompositionAssetState state=CompositionAssetState::Uncertain;try{state=backend_.assets->begin(plan_,now);}catch(...){}
            if(state==CompositionAssetState::Uncertain){uncertain_=true;return unresolved("Provider acquisition is uncertain; ownership retained");}
            if(state==CompositionAssetState::Refused){stop("Required source provider could not be qualified");return false;}
            if(state==CompositionAssetState::Pending){asset_wait_=true;stage_="preparing-source-provider";message_="Preparing the native source catalogue without applying it";return true;}
        }
        return acquire_recipe(now);
    }
    void advance(std::uint64_t now){
        if(!active_||uncertain_||now<next_poll_)return;
        const PollProgress prior{stage_,stable_,ack_stable_,held_,submitted_,recovering_,observation_generation_};
        struct PollEnd {CompositionController& self;std::uint64_t now;PollProgress prior;~PollEnd(){self.finish_observation_poll(now,prior);}} poll{*this,now,prior};
        next_poll_=now+100;last_now_=now;
        try{
            if(asset_stopping_){if(!backend_.assets||backend_.assets->release(now)){asset_stopping_=false;active_=false;stage_="stopped";message_=stop_message_+"; provider released after recipe cleanup";}return;}
            if(!backend_.qualified()){stage_="qualification-pending";message_="Runtime callback/profile is unavailable; owned recipe retained without mutation";return;}
            if(asset_wait_){
                const auto bound=backend_.identity?backend_.identity():backend_.capture();
                if(!bound||!same_subject(*bound,plan_.before)||(!backend_.identity&&!same_parts(bound->parts,plan_.before.parts))){stop("Subject changed while preparing source provider");return;}
                const auto state=backend_.assets->poll(now);
                if(state==CompositionAssetState::Pending)return;
                if(state==CompositionAssetState::Uncertain){uncertain_=true;unresolved("Source-provider ownership is uncertain; recipe not acquired");return;}
                if(state==CompositionAssetState::Refused){stop("Source-provider preparation/readiness failed");return;}
                asset_wait_=false;if(asset_recovery_){asset_recovery_=false;acquire_restore(plan_,now);}else acquire_recipe(now);return;
            }
            if(!submitted_){
                const auto bound=backend_.identity?backend_.identity():backend_.capture();
                if(!bound||!same_subject(*bound,plan_.before)||(!backend_.identity&&!same_parts(bound->parts,plan_.before.parts))){stop("Subject or appearance changed before whole-recipe application");return;}
                if(now>=deadline_){stop("Whole-recipe readiness timed out before application");return;}
                if(!backend_.ready(descriptor_))return;
                const auto actual=backend_.capture();
                if(!actual||!same_subject(*actual,plan_.before)||!same_parts(actual->parts,plan_.before.parts)){stop("Actual source appearance changed before whole-recipe application");return;}
                if(!backend_.definitions(descriptor_,plan_)){stop("Prepared recipe does not contain every requested component");return;}
                GarmentSubmission result=GarmentSubmission::Uncertain;try{result=backend_.replace(plan_.before.ped,descriptor_);}catch(...){}
                if(result==GarmentSubmission::Refused){stop("Whole-recipe replacement refused before enqueue");return;}
                submitted_=true;deadline_=now+5000;stable_=0;stage_="checking-selection";message_="Replacement submitted once; checking all retained identity and clothing together";return;
            }
            const auto actual=submitted_&&!held_&&backend_.observe_after_release?
                backend_.observe_after_release():backend_.capture();
            note_observation(actual);
            if(cancel_requested_||!actual||!composition_matches(*actual,plan_)){
                stable_=0;if(cancel_requested_||now>=deadline_)failed_submission(actual,now);return;
            }
            if(++stable_<2)return;
            if(held_){
                if(!release())return;
                stage_="checking-after-release";stable_=0;deadline_=now+5000;return;
            }
            if(backend_.assets&&backend_.assets->held()){
                if(!backend_.assets->release(now)){stage_="releasing-source-provider";message_="Recipe caller lease released; draining source provider last";return;}
                stable_=0;deadline_=now+5000;stage_="checking-after-provider-release";return;
            }
            active_=false;
            if(recovering_){finished_=false;recovering_=rollback_pending_=false;stage_="rolled-back";message_=failure_+"; exact prior appearance restored and leases released";}
            else{finished_=true;stage_="states-confirmed";message_="All requested components coexist after recipe release; visual fit remains unverified";}
        }catch(...){unresolved("Composition transport failed; no repeated mutation or uncertain release");}
    }
    void cancel(){if(!active_)return;retained_poll_ms_=100;next_poll_=0;if(submitted_){cancel_requested_=true;unresolved("Stop requested; waiting for independent actor ownership before exact rollback");return;}stop("Composition canceled before application");}
    bool recover(std::uint64_t now){if(active_||held_||uncertain_||!rollback_pending_)return false;return start_recovery(now);}
    bool recover_external(const CompositionSubject& before,std::uint64_t now){
        if(active_||held_||uncertain_||rollback_pending_||!before.ped||before.parts.empty()||before.parts.size()>128)return false;
        original_before_=before;rollback_pending_=true;finished_=false;failure_="Native clothing did not preserve the requested selection";return start_recovery(now);
    }
    bool active()const{return active_;}bool lease_held()const{return held_||uncertain_||(backend_.assets&&backend_.assets->held());}bool states_verified()const{return finished_;}
    bool recovery_pending()const{return rollback_pending_;}bool actor_acknowledged()const{return acknowledged_;}
    bool rollback_verified()const{return stage_=="rolled-back";}
    std::uint64_t observation_interval_ms()const{return retained_poll_ms_;}
    std::size_t confirmed_components()const{return finished_||rollback_verified()?plan_.rows.size():0;}
    const std::string& stage()const{return stage_;}const std::string& message()const{return message_;}
private:
    struct PollProgress {std::string stage;unsigned stable{},ack{};bool held{},submitted{},recovering{};std::uint64_t observation{};};
    std::uint64_t retained_poll_ms_{100},observation_generation_{};std::optional<CompositionSubject> last_observation_;
    void reset_observation_poll(){retained_poll_ms_=100;observation_generation_=0;last_observation_.reset();}
    void note_observation(const std::optional<CompositionSubject>& current){
        if(bool(current)==bool(last_observation_)&&(!current||(same_subject(*current,*last_observation_)&&same_parts(current->parts,last_observation_->parts))))return;
        ++observation_generation_;last_observation_=current;
    }
    void finish_observation_poll(std::uint64_t now,const PollProgress& prior){
        const bool retained=active_&&!uncertain_&&submitted_&&now>=deadline_&&stage_=="cleanup-unresolved";
        const bool progress=prior.stage!=stage_||prior.stable!=stable_||prior.ack!=ack_stable_||prior.held!=held_||prior.submitted!=submitted_||prior.recovering!=recovering_||prior.observation!=observation_generation_;
        retained_poll_ms_=retained&&!progress?(std::min)(std::uint64_t{1000},retained_poll_ms_*2):100;
        if(retained)next_poll_=now>UINT64_MAX-retained_poll_ms_?UINT64_MAX:now+retained_poll_ms_;
    }
    CompositionBackend backend_;PlanValidator validator_;CompositionPlan plan_;CompositionSubject original_before_;OutfitDescriptor descriptor_{};std::uint64_t deadline_{},next_poll_{};unsigned stable_{},ack_stable_{};
    bool active_{},held_{},uncertain_{},submitted_{},finished_{},recovering_{},rollback_pending_{},cancel_requested_{},acknowledged_{};
    bool asset_wait_{},asset_stopping_{},asset_recovery_{};std::uint64_t last_now_{};std::string stop_message_,stage_{"idle"},message_,failure_;
    bool acquire_recipe(std::uint64_t now){
        const auto actual=backend_.capture();
        if(!actual||!same_subject(*actual,plan_.before)||!same_parts(actual->parts,plan_.before.parts)){stop("Actual source appearance changed before recipe acquisition");return false;}
        CompositionPrepared result;try{result=backend_.prepare(plan_);}catch(...){result.result=GarmentSubmission::Uncertain;}
        if(result.result==GarmentSubmission::Uncertain){uncertain_=true;return unresolved("Recipe acquisition is uncertain; no retry or blind release");}
        if(result.result!=GarmentSubmission::Accepted){stop("Recipe preparation refused before lease acquisition");return false;}
        descriptor_=result.descriptor;held_=true;
        bool owned=false;try{owned=backend_.owned(descriptor_,plan_);}catch(...){}
        if(!owned||!static_cast<std::uint32_t>(descriptor_.low)||(descriptor_.low>>32)||descriptor_.high!=0xff0f0002){uncertain_=true;return unresolved("Acquired recipe descriptor did not match its tracked source rows");}
        stage_="waiting-assets";deadline_=now+30000;message_="Whole recipe held with its source provider; awaiting resolved components";return true;
    }
    bool fail(std::string why){stage_="refused";message_=std::move(why);return false;}
    bool unresolved(std::string why){stage_="cleanup-unresolved";message_=std::move(why);return false;}
    bool release(){
        if(!held_||uncertain_)return !held_;
        GarmentSubmission result=GarmentSubmission::Uncertain;try{result=backend_.release(descriptor_);}catch(...){}
        if(result!=GarmentSubmission::Accepted){uncertain_=result==GarmentSubmission::Uncertain;return unresolved(uncertain_?"Recipe release was uncertain; it will not be repeated":"Recipe release refused before mutation; ownership retained");}
        held_=false;if(recovering_&&submitted_)rollback_pending_=false;return true;
    }
    void stop(std::string why){if(uncertain_){unresolved("Uncertain acquisition/submission ownership retained; no blind provider release");return;}if(!release())return;asset_wait_=false;finished_=false;stop_message_=why;
        if(backend_.assets&&backend_.assets->held()&&!backend_.assets->release(last_now_)){asset_stopping_=active_=true;stage_="draining-source-provider";message_=std::move(why)+"; provider Task/lease retained until measured cleanup";return;}
        active_=false;stage_=recovering_?"rollback-pending":"stopped";message_=std::move(why);if(recovering_)rollback_pending_=true;}
    void failed_submission(const std::optional<CompositionSubject>& actual,std::uint64_t now){
        if(!held_){stop("Appearance changed after successful lease cleanup; no automatic story overwrite");if(!active_)stage_="post-release-mismatch";return;}
        if(!actual||!same_subject(*actual,original_before_)||!backend_.attached||!backend_.abandon_attached||!backend_.restore_before){ack_stable_=0;unresolved("Queued result differs; independent actor ownership is not yet confirmed");return;}
        bool attached=false;try{attached=backend_.attached(plan_.before.ped,descriptor_);}catch(...){}
        if(!attached){ack_stable_=0;unresolved("Waiting for actual actor/resource attachment; no timeout release");return;}
        if(++ack_stable_<2)return;
        GarmentSubmission result=GarmentSubmission::Uncertain;try{result=backend_.abandon_attached(descriptor_);}catch(...){}
        if(result!=GarmentSubmission::Accepted){uncertain_=result==GarmentSubmission::Uncertain;unresolved("Actor acknowledged, but failed-transaction cleanup is not confirmed");return;}
        held_=false;acknowledged_=true;rollback_pending_=true;finished_=false;
        if(failure_.empty())failure_=cancel_requested_?"Wardrobe operation stopped":"Requested components were filtered or did not coexist";
        if(recovering_){stop(failure_+"; rollback did not fully match; Reset can retry the exact host-owned baseline");if(!active_)stage_="rollback-pending";return;}
        start_recovery(now);
    }
    bool start_recovery(std::uint64_t now){
        if(!backend_.restore_before||!backend_.capture||!backend_.qualified||!backend_.qualified()){active_=false;stage_="rollback-pending";message_="Exact prior appearance recovery is pending a qualified callback";return false;}
        const auto current=backend_.capture();if(!current||!same_subject(*current,original_before_)){active_=false;stage_="rollback-pending";message_="Recovery belongs to the original actual player/model; no other subject was changed";return false;}
        CompositionPlan restore;restore.before=*current;restore.host_recovery=true;
        for(const auto& part:original_before_.parts){restore.rows.push_back(composition_row(part));if(part.kind!=CompositionKind::Clothing)restore.protected_parts.push_back(part);}
        last_now_=now;
        if(backend_.assets&&!backend_.assets->held()){
            CompositionAssetState state=CompositionAssetState::Uncertain;try{state=backend_.assets->begin(restore,now);}catch(...){}
            if(state==CompositionAssetState::Uncertain){active_=uncertain_=true;return unresolved("Recovery source-provider acquisition uncertain");}
            if(state==CompositionAssetState::Refused){stop("Exact recovery source-provider qualification refused");if(!active_)stage_="rollback-pending";return false;}
            if(state==CompositionAssetState::Pending){plan_=std::move(restore);active_=recovering_=asset_wait_=asset_recovery_=true;submitted_=false;stage_="preparing-recovery-provider";message_="Preparing exact recovery source provider without applying its outfit";return true;}
        }
        return acquire_restore(std::move(restore),now);
    }
    bool acquire_restore(CompositionPlan restore,std::uint64_t now){
        CompositionPrepared result;try{result=backend_.restore_before(restore);}catch(...){result.result=GarmentSubmission::Uncertain;}
        if(result.result==GarmentSubmission::Uncertain){active_=uncertain_=true;return unresolved("Exact baseline recovery acquisition is uncertain; no retry");}
        if(result.result!=GarmentSubmission::Accepted){stop(failure_+"; Reset can retry the exact prior host-owned recipe");if(!active_)stage_="rollback-pending";return false;}
        reset_observation_poll();plan_=std::move(restore);descriptor_=result.descriptor;held_=active_=true;recovering_=true;submitted_=cancel_requested_=false;stable_=ack_stable_=0;
        bool owned=false;try{owned=backend_.owned(descriptor_,plan_);}catch(...){}
        if(!owned||!static_cast<std::uint32_t>(descriptor_.low)||(descriptor_.low>>32)||descriptor_.high!=0xff0f0002){uncertain_=true;return unresolved("Recovery descriptor did not match the exact host-owned baseline");}
        deadline_=now+30000;stage_="waiting-recovery-assets";message_=failure_+"; preparing exact prior appearance without guessing missing identity";return true;
    }
};
}
