// Original typed bridge between the addon controller and the optional host C ABI.
#pragma once
#include "composition.hpp"
#include "phase_timing.hpp"
#include "qualification_cache.hpp"
#include "../appearance/composition_bridge.hpp"

namespace mandy {
struct CompositionFunctions {
    std::uint32_t(*capability)();
    int(*lookup)(std::uint32_t,std::uint32_t,void*);
    int(*capture)(std::uint64_t,void*,std::uint32_t,std::uint32_t*);
    int(*prepare)(std::uint64_t,const void*,std::uint32_t,const void*,std::uint32_t,void*);
    std::uint32_t(*matches)(std::uint64_t,std::uint32_t,const void*,std::uint32_t);
    std::uint32_t(*definitions)(std::uint64_t,std::uint32_t);
    int(*replace)(std::uint64_t,std::uint64_t,std::uint32_t);
    int(*release)(std::uint64_t,std::uint32_t);
    int(*prepare_body)(std::uint64_t,const void*,std::uint32_t,const void*,std::uint32_t,void*){};
    std::uint32_t(*attached)(std::uint64_t,std::uint64_t,std::uint32_t){};
    int(*abandon_attached)(std::uint64_t,std::uint32_t){};
    int(*prepare_restore)(std::uint64_t,void*){};
    std::uint32_t(*mandy_capability)(){};
    int(*prepare_mandy)(std::uint64_t,const void*,std::uint32_t,const void*,std::uint32_t,void*){};
    std::uint32_t(*source_bytes)(){};
    int(*source_lookup)(std::uint64_t,std::uint32_t,std::uint32_t,std::uint32_t,void*){};
    std::uint32_t(*template_capability)(){};
    int(*template_resolve)(std::uint64_t,std::uint64_t,std::uint32_t,std::uint32_t,std::uint32_t,void*){};
    int(*lookup_batch)(const void*,std::uint32_t,void*){};
    int(*selected_capture)(std::uint64_t,void*,std::uint32_t,std::uint32_t*){};
    int(*targeted_capture)(std::uint64_t,void*,std::uint32_t,std::uint32_t*){};
    int(*source_diagnostic)(std::uint64_t,std::uint32_t,std::uint32_t,std::uint32_t,void*){};
    int(*owned_observe)(std::uint64_t,void*,std::uint32_t,std::uint32_t*){};
    std::uint64_t(*profile_epoch)(){};
    int(*observe_metadata_batch)(const void*,std::uint32_t,void*){};
    int(*replacement_rows)(std::uint64_t,std::uint32_t,void*,std::uint32_t,std::uint32_t*){};
    int(*prepare_replacement)(std::uint64_t,std::uint64_t,std::uint32_t,const void*,std::uint32_t,const void*,std::uint32_t,void*){};
    std::uint32_t(*recovery_matches)(std::uint64_t,std::uint32_t,std::uint64_t){};
};
class CompositionPort {
public:
    struct QualificationTiming {PhaseTiming source_bytes,capability,native_bindings,host_capture;};
    struct LookupDiagnostic {std::uint32_t key{},state{};int metadata_code{-1},provider_code{-1};OutfitDescriptor provider{};int detail_code{-1};pm::appearance::composition::SourceDiagnostic detail{};};
    const LookupDiagnostic& lookup_diagnostic()const{return lookup_diagnostic_;}
    LookupDiagnostic diagnose_last_provider_lookup()const{
        auto result=lookup_diagnostic_;
        if(result.provider.low&&functions_.source_diagnostic)result.detail_code=functions_.source_diagnostic(result.provider.low,result.provider.high,result.key,result.state,&result.detail);
        return result;
    }
    using TargetResolver=std::function<std::optional<CompositionSubject>()>;
    CompositionPort(const HostApi* host,NativePort& natives,CompositionFunctions functions,std::uint64_t process_creation_token,std::shared_ptr<CompositionAssets> assets={},TargetResolver target={})
        :host_(host),native_(natives),functions_(functions),process_token_(process_creation_token),assets_(std::move(assets)),target_(std::move(target)){}
    bool qualified()const{
        const bool result=qualified_fresh();
        if(!result){passive_basic_.invalidate();passive_mandy_.invalidate();}
        return result;
    }
    // Display/readiness evidence is not mutation authority. Read-only captures
    // still obtain fresh data through guarded host calls; mutation callbacks
    // below continue to call qualified(), which always proves fresh.
    bool passive_qualified(std::uint64_t now=passive_now())const{
        if(!passive_inputs()){invalidate_passive();return false;}
        if(!functions_.profile_epoch)return qualified(); // Old hosts remain strict.
        const auto generation=functions_.profile_epoch();
        if(!generation){invalidate_passive();return false;}
        const auto key=passive_key(generation);
        if(const auto* cached=passive_basic_.find(key,now,1000))return *cached;
        const bool result=qualified();
        if(functions_.profile_epoch()!=generation){invalidate_passive();return false;}
        passive_basic_.store(key,now,result);return result;
    }
    bool passive_mandy_qualified(std::uint64_t now=passive_now())const{
        if(!passive_qualified(now)||!functions_.mandy_capability||!functions_.prepare_mandy)return false;
        if(!functions_.profile_epoch)return mandy_qualified();
        const auto generation=functions_.profile_epoch();
        if(!generation){invalidate_passive();return false;}
        const auto key=passive_key(generation);
        if(const auto* cached=passive_mandy_.find(key,now,1000))return *cached;
        const bool result=functions_.mandy_capability()==1;
        if(functions_.profile_epoch()!=generation){invalidate_passive();return false;}
        passive_mandy_.store(key,now,result);return result;
    }
    // Read-only catalog classification: one freshly guarded native batch, no
    // provider/source-row construction or transferable composition authority.
    std::optional<std::vector<CompositionPart>> observe_metadata(std::span<const pm::appearance::composition::MetadataQuery> queries,std::uint64_t now=passive_now())const{
        if(queries.empty())return std::vector<CompositionPart>{};
        if(queries.size()>128||!functions_.observe_metadata_batch||!passive_qualified(now))return {};
        const auto generation=functions_.profile_epoch?functions_.profile_epoch():0;
        std::array<pm::appearance::composition::Part,128> rows{};
        if(functions_.observe_metadata_batch(queries.data(),static_cast<std::uint32_t>(queries.size()),rows.data())!=0){invalidate_passive();return {};}
        if(functions_.profile_epoch&&(!generation||functions_.profile_epoch()!=generation)){invalidate_passive();return {};}
        std::vector<CompositionPart> result;result.reserve(queries.size());
        for(std::size_t i=0;i<queries.size();++i){const auto& row=rows[i];
            if(row.key!=queries[i].key||row.state!=queries[i].state||row.kind>3||row.registered>1){invalidate_passive();return {};}
            result.push_back({row.key,row.state,row.category,row.context,static_cast<CompositionKind>(row.kind),row.registered==1});
        }
        return result;
    }
private:
    static std::uint64_t passive_now(){return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());}
    QualificationKey passive_key(std::uint64_t generation)const{return {process_token_,generation,(std::uint64_t(host_->size)<<32)|(std::uint64_t(host_->major)<<16)|host_->minor};}
    void invalidate_passive()const{passive_basic_.invalidate();passive_mandy_.invalidate();}
    bool passive_inputs()const{
        if(!host_||!host_->entity_ptr||!host_->is_blocked||host_->is_blocked()||!process_token_)return false;
        if(!functions_.source_bytes||!functions_.capability||!functions_.lookup||!functions_.capture||!functions_.prepare||!functions_.matches||!functions_.definitions||!functions_.replace||!functions_.release)return false;
        // Registry availability may change independently of the image profile.
        // These eight cheap lookups remain live even on a display-cache hit.
        for(auto name:{"GET_PLAYER_INDEX","VI_GET_PLAYER_CHARACTER_HASH","PLAYER_PED_ID","DOES_ENTITY_EXIST","IS_ENTITY_A_PED","GET_ENTITY_MODEL","_GET_PERSCHAR_OUTFIT"})if(!native_.available(name))return false;
        return native_.available_hash(kOutfitReadyNative);
    }
    bool qualified_fresh()const{
        if(!functions_.source_bytes)return false;
        std::uint32_t source{};{ScopedPhaseTiming timing(qualification_timing_.source_bytes);source=functions_.source_bytes();}
        if(source!=24||!host_||!host_->entity_ptr||!host_->is_blocked||host_->is_blocked()||!process_token_||!functions_.capability||!functions_.lookup||!functions_.capture||!functions_.prepare||!functions_.matches||!functions_.definitions||!functions_.replace||!functions_.release)return false;
        std::uint32_t capability{};{ScopedPhaseTiming timing(qualification_timing_.capability);capability=functions_.capability();}
        if(capability!=1)return false;
        ScopedPhaseTiming timing(qualification_timing_.native_bindings);
        for(auto name:{"GET_PLAYER_INDEX","VI_GET_PLAYER_CHARACTER_HASH","PLAYER_PED_ID","DOES_ENTITY_EXIST","IS_ENTITY_A_PED","GET_ENTITY_MODEL","_GET_PERSCHAR_OUTFIT"})if(!native_.available(name))return false;
        return native_.available_hash(kOutfitReadyNative);
    }
public:
    const QualificationTiming& qualification_timing()const{return qualification_timing_;}
    bool mandy_qualified()const{return qualified()&&functions_.mandy_capability&&functions_.prepare_mandy&&functions_.mandy_capability()==1;}
    std::optional<CompositionPart> lookup(std::uint32_t key,std::uint32_t state)const{
        if(!passive_qualified())return {};
        return lookup_registered(key,state);
    }
    std::optional<CompositionSubject> capture(){
        if(!passive_qualified())return {};
        auto subject=identity();if(!subject)return {};
        const auto pointer=ped_pointer(subject->ped);if(!pointer)return {};
        std::array<pm::appearance::composition::SourceRow,128> rows{};std::uint32_t count=0;
        if(timed_capture(functions_.capture,pointer,rows.data(),static_cast<std::uint32_t>(rows.size()),&count)!=0||count>rows.size())return {};
        std::array<pm::appearance::composition::Part,128> metadata{};
        if(count&&functions_.lookup_batch){
            std::array<pm::appearance::composition::MetadataQuery,128> queries{};
            for(std::uint32_t i=0;i<count;++i)queries[i]={rows[i].key,rows[i].selected_state};
            // Refusal never falls back to consuming a partial or zeroed batch.
            if(functions_.lookup_batch(queries.data(),count,metadata.data())!=0)return {};
        }
        std::set<std::uint32_t> seen;
        for(std::uint32_t i=0;i<count;++i){
            const auto& row=rows[i];std::optional<CompositionPart> part;
            if(functions_.lookup_batch){const auto& value=metadata[i];
                if(!value.registered||value.key!=row.key||value.state!=row.selected_state||value.kind>3)return {};
                part=CompositionPart{value.key,value.state,value.category,value.context,static_cast<CompositionKind>(value.kind),true};
            }else part=lookup_registered(row.key,row.selected_state);
            if(!part||!row.state||!row.selected_state||part->category!=row.category||!seen.insert(row.key).second)return {};
            auto actual=*part;actual.context=row.context;actual.requested_state=row.state;actual.source_extra=row.extra;actual.source_provenance=true;actual.source_basis=CompositionSource::ActualActor;subject->parts.push_back(actual);
        }
        const auto again=identity();if(!again||!same_subject(*subject,*again)||ped_pointer(again->ped)!=pointer)return {};
        return subject;
    }
    std::optional<CompositionSubject> capture_selected(){return selected_snapshot(false);}
    // Observation grants no recipe authority. The selected-capture C ABI itself
    // freshly verifies its mapped base profile; avoid two redundant whole-source
    // fingerprint passes while merely comparing the idle desired selection.
    struct ObservationDiagnostic {std::uint32_t stage{},count{},key{},persona{},selector{};std::uint64_t model{},process_token{};int native_code{-1},source_code{-1};bool source_fallback{};std::uint32_t nonresident{};PhaseTiming source_read,metadata_read;std::string basis,reason;};
    const ObservationDiagnostic& observation_diagnostic()const{return observation_diagnostic_;}
    std::optional<CompositionSubject> observe_selected(){return selected_snapshot(true);}
private:
    mutable PassiveQualificationCache<bool> passive_basic_,passive_mandy_;
    ObservationDiagnostic observation_diagnostic_;
    std::optional<CompositionSubject> selected_snapshot(bool observation_only){
        if(observation_only)observation_diagnostic_={};
        auto refuse=[&](std::uint32_t stage,const char* why)->std::optional<CompositionSubject>{if(observation_only){observation_diagnostic_.stage=stage;observation_diagnostic_.reason=why;}return {};};
        if(observation_only){
            if(target_)return refuse(1,"Read-only active-player observer cannot use an explicit research target resolver");
            if(!functions_.selected_capture&&!functions_.owned_observe)return refuse(1,"Host selected-capture/owned-observation exports are missing");
            if(!host_||!host_->entity_ptr||!host_->is_blocked)return refuse(1,"Host entity/blocking interface is missing");
            if(!process_token_)return refuse(1,"Current process token is unavailable");
            if(host_->is_blocked())return refuse(1,"Host currently blocks native calls; no identity read attempted");
            for(auto name:{"GET_PLAYER_INDEX","VI_GET_PLAYER_CHARACTER_HASH","PLAYER_PED_ID","DOES_ENTITY_EXIST","IS_ENTITY_A_PED","GET_ENTITY_MODEL","_GET_PERSCHAR_OUTFIT"})if(!native_.available(name)){observation_diagnostic_.reason=std::string("Missing read-only native: ")+name;observation_diagnostic_.stage=2;return {};}
        }
        if(target_){const auto target=identity();return target?capture_entity(*target,[this]{return identity();}):std::nullopt;}
        if(!functions_.selected_capture&&!(observation_only&&functions_.owned_observe))return capture(); // Strict old-host fallback.
        if(!observation_only&&!passive_qualified())return {};
        auto subject=identity();if(!subject)return refuse(3,"Actual player identity unavailable before readback");
        if(observation_only){observation_diagnostic_.process_token=subject->process_token;observation_diagnostic_.model=subject->model;observation_diagnostic_.persona=subject->persona;observation_diagnostic_.selector=subject->selector;}
        const auto pointer=ped_pointer(subject->ped);if(!pointer)return refuse(4,"Actual player entity pointer unavailable");
        if(observation_only&&functions_.owned_observe){
            std::array<pm::appearance::composition::OwnedPartObservation,128> rows{};std::uint32_t count=0;
            const auto code=[&]{ScopedPhaseTiming timing(observation_diagnostic_.source_read);return timed_capture(functions_.owned_observe,pointer,rows.data(),128,&count);}();
            observation_diagnostic_.native_code=observation_diagnostic_.source_code=code;observation_diagnostic_.count=count;observation_diagnostic_.basis="actor-owned-definitions";
            if(code||count>rows.size())return refuse(13,"Fresh actor-owned definition/source snapshot refused");
            std::set<std::uint32_t> seen;
            for(std::uint32_t i=0;i<count;++i){const auto& entry=rows[i];const auto& row=entry.source;
                if(!row.key||!row.state||!row.selected_state||!row.category||entry.kind>3||entry.catalogue_status>1||!seen.insert(row.key).second){observation_diagnostic_.key=row.key;return refuse(14,"Owned definition is invalid/duplicated or present catalogue metadata could not validate");}
                CompositionPart part{row.key,row.selected_state,row.category,row.context,static_cast<CompositionKind>(entry.kind),entry.catalogue_status==1};
                part.requested_state=row.state;part.source_extra=row.extra;part.owned_definition_observed=true;
                // These raw fields bind a read-only comparison. No constructor
                // source/registration authority is synthesized for an absent leaf.
                if(!part.registered)++observation_diagnostic_.nonresident;subject->parts.push_back(part);
            }
            const auto after=identity();if(!after||!same_subject(*subject,*after)||ped_pointer(after->ped)!=pointer)return refuse(7,"Actual player changed during owned-definition observation");
            observation_diagnostic_.stage=12;observation_diagnostic_.reason="Fresh actual-player owned definitions observed; catalogue residency reported separately";return subject;
        }
        std::array<pm::appearance::composition::Part,128> parts{};std::uint32_t count=0;
        const auto code=timed_capture(functions_.selected_capture,pointer,parts.data(),128,&count);
        if(observation_only){observation_diagnostic_.native_code=code;observation_diagnostic_.count=count;}
        // Only an ordinary stable-snapshot refusal may use the independently
        // qualified, stronger actual-source receipt. A profile/consent failure
        // never falls through to a different reader. This remains observation:
        // no constructor, prepare, lease, or state write is involved.
        if(observation_only&&code==4&&functions_.targeted_capture&&functions_.lookup_batch){
            std::array<pm::appearance::composition::SourceRow,128> source{};std::uint32_t source_count=0;
            const auto source_code=[&]{ScopedPhaseTiming measured(observation_diagnostic_.source_read);return timed_capture(functions_.targeted_capture,pointer,source.data(),128,&source_count);}();
            observation_diagnostic_.source_code=source_code;observation_diagnostic_.source_fallback=true;
            if(source_code||source_count>source.size())return refuse(9,"Actual owned Source24 observation refused; old selected reader also refused");
            std::array<pm::appearance::composition::MetadataQuery,128> queries{};
            for(std::uint32_t i=0;i<source_count;++i)queries[i]={source[i].key,source[i].selected_state};
            if(source_count){ScopedPhaseTiming measured(observation_diagnostic_.metadata_read);if(functions_.lookup_batch(queries.data(),source_count,parts.data()))return refuse(10,"Source24 selected-state registration batch refused");}
            std::set<std::uint32_t> source_keys;
            for(std::uint32_t i=0;i<source_count;++i){const auto& row=source[i];const auto& part=parts[i];
                if(!row.key||!row.state||!row.selected_state||!row.category||!source_keys.insert(row.key).second||
                   !part.registered||part.key!=row.key||part.state!=row.selected_state||part.category!=row.category||part.kind>3){
                    observation_diagnostic_.key=row.key;return refuse(11,"Actual Source24 and registered selected-state metadata disagree");}
            }
            count=source_count;observation_diagnostic_.count=count;
        }else if(code||count>parts.size())return refuse(5,"Fresh host selected-capture profile or stable snapshot refused");
        std::set<std::uint32_t> seen;
        for(std::uint32_t i=0;i<count;++i){const auto& p=parts[i];if(!p.key||!p.state||!p.registered||p.kind>3||!seen.insert(p.key).second){if(observation_only)observation_diagnostic_.key=p.key;return refuse(6,"Host row invalid, duplicated, unregistered or unknown kind");}
            subject->parts.push_back({p.key,p.state,p.category,p.context,static_cast<CompositionKind>(p.kind),true});
        }
        const auto after=identity();if(!after||!same_subject(*subject,*after)||ped_pointer(after->ped)!=pointer)return refuse(7,"Actual player identity or entity pointer changed during observation");
        if(observation_only){observation_diagnostic_.stage=8;observation_diagnostic_.reason=observation_diagnostic_.source_fallback?"Fresh actual-player owned Source24 and registered selection observed":"Fresh actual-player registered selection observed";}
        // These are classification/state observations, not Source24 rows. No
        // requested state, constructed context or provenance flag is invented.
        return subject;
    }
public:
    // Exact current-owner Source24 plus independently classified owned parts.
    // Catalogue absence stays absence; a resident metadata conflict refuses.
    std::optional<CompositionSubject> capture_owned_sources(){
        if(!functions_.targeted_capture||!functions_.owned_observe||!qualified())return {};
        auto subject=identity();if(!subject)return {};const auto pointer=ped_pointer(subject->ped);if(!pointer)return {};
        std::array<pm::appearance::composition::OwnedPartObservation,128> observed{};
        std::array<pm::appearance::composition::SourceRow,128> source{};std::uint32_t count=0,again=0;
        if(timed_capture(functions_.owned_observe,pointer,observed.data(),128,&count)||!count||count>128||
           timed_capture(functions_.targeted_capture,pointer,source.data(),128,&again)||again!=count)return {};
        std::set<std::uint32_t> seen;
        for(std::uint32_t i=0;i<count;++i){const auto& entry=observed[i];const auto& row=entry.source;
            if(!row.key||!row.state||!row.selected_state||!row.category||entry.kind>3||entry.catalogue_status>1||!seen.insert(row.key).second)return {};
            const auto found=std::find_if(source.begin(),source.begin()+count,[&](const auto& actual){return actual.key==row.key;});
            if(found==source.begin()+count||*found!=row)return {};
            CompositionPart part{row.key,row.selected_state,row.category,row.context,static_cast<CompositionKind>(entry.kind),entry.catalogue_status==1};
            part.requested_state=row.state;part.source_extra=row.extra;part.source_provenance=true;part.source_basis=CompositionSource::ActualActor;part.owned_definition_observed=true;subject->parts.push_back(part);
        }
        const auto after=identity();if(!after||!same_subject(*subject,*after)||ped_pointer(after->ped)!=pointer)return {};
        return subject;
    }
    // Genuine selected-object/owner Source24 receipts, separately qualified
    // from whole-composition construction. No metadata-derived context/flags.
    std::optional<CompositionSubject> capture_targeted(){
        if(functions_.owned_observe)return capture_owned_sources();
        if(!functions_.targeted_capture||!qualified())return {};
        auto subject=identity();if(!subject)return {};const auto pointer=ped_pointer(subject->ped);if(!pointer)return {};
        std::array<pm::appearance::composition::SourceRow,128> rows{};std::uint32_t count=0;
        if(timed_capture(functions_.targeted_capture,pointer,rows.data(),128,&count)||count>rows.size())return {};
        std::array<pm::appearance::composition::Part,128> metadata{};
        if(count&&functions_.lookup_batch){std::array<pm::appearance::composition::MetadataQuery,128> queries{};
            for(std::uint32_t i=0;i<count;++i)queries[i]={rows[i].key,rows[i].selected_state};
            if(functions_.lookup_batch(queries.data(),count,metadata.data()))return {};
        }
        std::set<std::uint32_t> seen;
        for(std::uint32_t i=0;i<count;++i){const auto& row=rows[i];std::optional<CompositionPart> part;
            if(functions_.lookup_batch){const auto& p=metadata[i];if(!p.registered||p.key!=row.key||p.state!=row.selected_state||p.kind>3)return {};part=CompositionPart{p.key,p.state,p.category,p.context,static_cast<CompositionKind>(p.kind),true};}
            else part=lookup_registered(row.key,row.selected_state);
            if(!part||!row.state||!row.selected_state||!row.category||part->category!=row.category||!seen.insert(row.key).second)return {};
            part->requested_state=row.state;part->context=row.context;part->source_extra=row.extra;part->source_provenance=true;part->source_basis=CompositionSource::ActualActor;subject->parts.push_back(*part);
        }
        const auto after=identity();if(!after||!same_subject(*subject,*after)||ped_pointer(after->ped)!=pointer)return {};
        return subject;
    }
    // Actual entity metadata capture, with an independent real-target resolver
    // on both sides. This never replaces or fabricates PLAYER_PED_ID.
    std::optional<CompositionSubject> capture_entity(const CompositionSubject& expected,const TargetResolver& resolve){
        if(!functions_.selected_capture||!resolve||!qualified())return {};
        auto subject=resolve();if(!subject||!same_subject(expected,*subject)||subject->process_token!=process_token_||!subject->parts.empty())return {};
        const auto pointer=ped_pointer(subject->ped);if(!pointer)return {};
        std::array<pm::appearance::composition::Part,128> parts{};std::uint32_t count=0;
        if(timed_capture(functions_.selected_capture,pointer,parts.data(),128,&count)||count>parts.size())return {};
        std::set<std::uint32_t> seen;
        for(std::uint32_t i=0;i<count;++i){const auto& p=parts[i];if(!p.key||!p.state||!p.category||!p.registered||p.kind>3||!seen.insert(p.key).second)return {};
            subject->parts.push_back({p.key,p.state,p.category,p.context,static_cast<CompositionKind>(p.kind),true});}
        const auto after=resolve();if(!after||!same_subject(*subject,*after)||ped_pointer(after->ped)!=pointer)return {};
        return subject;
    }
    bool passive_replacement_qualified()const{return functions_.replacement_rows&&functions_.prepare_replacement&&passive_qualified();}
    bool replacement_qualified()const{return qualified()&&functions_.replacement_rows&&functions_.prepare_replacement;}
    std::optional<std::vector<CompositionPart>> replacement_source()const{
        if(!replacement_qualified()||!assets_)return {};const auto desc=assets_->source_descriptor();if(!desc.low)return {};
        std::array<pm::appearance::composition::SourceRow,128> rows{};std::uint32_t count=0;
        if(functions_.replacement_rows(desc.low,desc.high,rows.data(),128,&count)||!count||count>128)return {};
        std::vector<CompositionPart> result;result.reserve(count);
        for(std::uint32_t i=0;i<count;++i){const auto& row=rows[i];const auto part=lookup_registered(row.key,row.selected_state);
            if(!part||!part->registered||part->category!=row.category)return {};auto value=*part;
            value.requested_state=row.state;value.context=row.context;value.source_extra=row.extra;value.source_provenance=true;value.source_basis=CompositionSource::ExactProvider;result.push_back(value);}
        return result;
    }
    CompositionLookup planner_lookup(){if(!passive_qualified())return {};return [this](auto key,auto state){return lookup_registered(key,state);};}
    CompositionLookup planner_lookup(const CompositionSubject& subject){if(!passive_qualified())return {};return [this,subject](auto key,auto state){return lookup_registered(key,state,&subject);};}
    CompositionBackend backend(){return {
        // Controller readiness is read-only. Actual preparation/replacement/
        // release callbacks below still prove fresh mutation authority.
        [this](){return passive_qualified();},[this](){return capture();},
        [this](const CompositionPlan& plan){
            if(!qualified())return CompositionPrepared{};
            const auto current=capture();if(!current||!same_subject(*current,plan.before)||!same_parts(current->parts,plan.before.parts))return CompositionPrepared{};
            const auto before=source_rows(plan.before.parts),desired=source_rows(plan.rows);OutfitDescriptor descriptor{};
            const auto provider=assets_?assets_->source_descriptor():OutfitDescriptor{};
            for(const auto& row:desired){
                if(std::find(before.begin(),before.end(),row)!=before.end()||
                    ((row.key==0xc4a50ff5&&row.selected_state==0x44e21c90)||(row.key==0x7d49e472&&row.selected_state==0x339ebdba)))continue;
                pm::appearance::composition::SourceRow proof{};
                bool proven=provider.low&&functions_.source_lookup&&functions_.source_lookup(provider.low,provider.high,row.key,row.selected_state,&proof)==0&&proof==row;
                if(!proven&&functions_.template_capability&&functions_.template_capability()==1&&functions_.template_resolve){
                    proven=functions_.template_resolve(ped_pointer(plan.before.ped),provider.low,provider.high,row.key,row.selected_state,&proof)==0&&proof==row;
                }
                if(!proven)return CompositionPrepared{};
            }
            if(plan.replacement_model){
                if(!functions_.prepare_replacement||!provider.low||provider.low!=plan.replacement_provider.low)return CompositionPrepared{};
                const auto result=functions_.prepare_replacement(ped_pointer(plan.before.ped),provider.low,provider.high,before.data(),static_cast<std::uint32_t>(before.size()),desired.data(),static_cast<std::uint32_t>(desired.size()),&descriptor);
                return CompositionPrepared{submission(result),result==0?descriptor:OutfitDescriptor{}};
            }
            const auto prepare=plan.mandy_identity?(mandy_qualified()?functions_.prepare_mandy:nullptr):plan.body_change?functions_.prepare_body:functions_.prepare;if(!prepare)return CompositionPrepared{};
            const auto result=prepare(ped_pointer(plan.before.ped),before.data(),static_cast<std::uint32_t>(before.size()),desired.data(),static_cast<std::uint32_t>(desired.size()),&descriptor);
            return CompositionPrepared{submission(result),result==0?descriptor:OutfitDescriptor{}};
        },
        [this](OutfitDescriptor desc,const CompositionPlan& plan){
            if(plan.host_recovery){const auto current=identity();return qualified()&&functions_.recovery_matches&&current&&same_subject(*current,plan.before)&&functions_.recovery_matches(desc.low,desc.high,ped_pointer(plan.before.ped))==1;}
            const auto desired=source_rows(plan.rows);return functions_.matches(desc.low,desc.high,desired.data(),static_cast<std::uint32_t>(desired.size()))==1;},
        [this](OutfitDescriptor desc){return passive_qualified()&&outfit_ready(native_,desc);},
        [this](OutfitDescriptor desc,const CompositionPlan&){return functions_.definitions(desc.low,desc.high)==1;},
        [this](Entity target,OutfitDescriptor desc){const auto current=identity();if(!qualified()||!current||current->ped.lo!=target.lo||current->ped.hi!=target.hi)return GarmentSubmission::Refused;return submission(functions_.replace(ped_pointer(target),desc.low,desc.high));},
        [this](OutfitDescriptor desc){if(!qualified())return GarmentSubmission::Refused;return submission(functions_.release(desc.low,desc.high));},
        [this](Entity target,OutfitDescriptor desc){return passive_qualified()&&functions_.attached&&functions_.attached(ped_pointer(target),desc.low,desc.high)==1;},
        [this](OutfitDescriptor desc){return qualified()&&functions_.abandon_attached?submission(functions_.abandon_attached(desc.low,desc.high)):GarmentSubmission::Refused;},
        [this](const CompositionPlan& plan){if(!qualified()||!functions_.prepare_restore)return CompositionPrepared{};const auto current=identity();if(!current||!same_subject(*current,plan.before))return CompositionPrepared{};OutfitDescriptor descriptor{};const auto result=functions_.prepare_restore(ped_pointer(plan.before.ped),&descriptor);return CompositionPrepared{submission(result),result==0?descriptor:OutfitDescriptor{}};},assets_,[this](){return identity();}
    };}
private:
    template<class Function,class... Args> int timed_capture(Function function,Args&&... args)const{
        ScopedPhaseTiming measured(qualification_timing_.host_capture);
        return function(std::forward<Args>(args)...);
    }
    mutable QualificationTiming qualification_timing_;
    mutable LookupDiagnostic lookup_diagnostic_;
    const HostApi* host_;NativePort& native_;CompositionFunctions functions_;std::uint64_t process_token_;std::shared_ptr<CompositionAssets> assets_;TargetResolver target_;
    std::optional<CompositionPart> lookup_registered(std::uint32_t key,std::uint32_t state,const CompositionSubject* subject=nullptr)const{
        lookup_diagnostic_={key,state};
        if(!functions_.lookup)return {};pm::appearance::composition::Part value{};
        lookup_diagnostic_.metadata_code=functions_.lookup(key,state,&value);
        if(lookup_diagnostic_.metadata_code!=0||!value.registered||value.key!=key||value.state!=state||value.kind>3)return {};
        CompositionPart out{value.key,value.state,value.category,value.context,static_cast<CompositionKind>(value.kind),true};
        if(subject){for(const auto& actual:subject->parts)if(actual.key==key&&actual.state==state&&actual.category==value.category&&actual.source_provenance)return actual;}
        pm::appearance::composition::SourceRow source{};
        const auto provider=assets_?assets_->source_descriptor():OutfitDescriptor{};
        lookup_diagnostic_.provider=provider;
        if(provider.low&&functions_.source_lookup)lookup_diagnostic_.provider_code=functions_.source_lookup(provider.low,provider.high,key,state,&source);
        if(lookup_diagnostic_.provider_code==0&&source.key==key&&source.selected_state==state&&source.category==value.category){out.context=source.context;out.requested_state=source.state;out.source_extra=source.extra;out.source_provenance=true;out.source_basis=CompositionSource::ExactProvider;}
        // Exact native anatomy recipe rows are independently measured. All other
        // additions need actual compiled-provider provenance, never context0.
        if(!out.source_provenance&&known_body_part(out)){out.requested_state=state;out.source_provenance=true;out.source_basis=CompositionSource::NativeBody;}
        if(!out.source_provenance&&out.kind==CompositionKind::Clothing&&subject&&functions_.template_capability&&functions_.template_capability()==1&&functions_.template_resolve&&
            functions_.template_resolve(ped_pointer(subject->ped),provider.low,provider.high,key,state,&source)==0&&source.key==key&&source.selected_state==state&&source.category==value.category){
            out.context=source.context;out.requested_state=source.state;out.source_extra=source.extra;out.source_basis=CompositionSource::CategoryTemplate;
        }
        return out;
    }
    static GarmentSubmission submission(int code){return code==0?GarmentSubmission::Accepted:code==6?GarmentSubmission::Uncertain:GarmentSubmission::Refused;}
    std::uint64_t ped_pointer(Entity target)const{return host_&&host_->entity_ptr?reinterpret_cast<std::uintptr_t>(host_->entity_ptr(&target)):0;}
    std::optional<CompositionSubject> identity(){
        if(target_){const auto actual=target_();if(!actual||!actual->ped||!actual->persona||!actual->model||actual->process_token!=process_token_||!actual->parts.empty()||
            !(native_.call("DOES_ENTITY_EXIST",{actual->ped.lo,actual->ped.hi})[0]&0xff)||!(native_.call("IS_ENTITY_A_PED",{actual->ped.lo,actual->ped.hi})[0]&0xff)||
            native_.call("GET_ENTITY_MODEL",{actual->ped.lo,actual->ped.hi})[0]!=actual->model||static_cast<std::uint32_t>(native_.call("_GET_PERSCHAR_OUTFIT",{actual->persona})[0])!=actual->selector)return {};return actual;}
        const auto index=native_.call("GET_PLAYER_INDEX",{})[0];CompositionSubject result;
        result.persona=static_cast<std::uint32_t>(native_.call("VI_GET_PLAYER_CHARACTER_HASH",{index})[0]);
        result.ped=slot_value<Entity>(native_.call("PLAYER_PED_ID",{}));result.process_token=process_token_;
        if(!result.ped||!result.persona||!(native_.call("DOES_ENTITY_EXIST",{result.ped.lo,result.ped.hi})[0]&0xff)||!(native_.call("IS_ENTITY_A_PED",{result.ped.lo,result.ped.hi})[0]&0xff))return {};
        result.model=native_.call("GET_ENTITY_MODEL",{result.ped.lo,result.ped.hi})[0];
        result.selector=static_cast<std::uint32_t>(native_.call("_GET_PERSCHAR_OUTFIT",{result.persona})[0]);
        if(!result.model)return {};return result;
    }
    static std::vector<pm::appearance::composition::SourceRow> source_rows(const std::vector<CompositionPart>& parts){std::vector<pm::appearance::composition::SourceRow> out;for(const auto& part:parts)out.push_back({part.key,part.requested_state?part.requested_state:part.state,part.state,part.category,part.context,part.source_extra});return out;}
    static std::vector<pm::appearance::composition::SourceRow> source_rows(const std::vector<CompositionRow>& rows){std::vector<pm::appearance::composition::SourceRow> out;for(const auto& row:rows)out.push_back({row.key,row.state,row.selected_state,row.category,row.context,row.extra});return out;}
};
}
