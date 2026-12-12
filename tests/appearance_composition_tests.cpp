#include "../src/trainer/composition_port.hpp"
#include "../src/appearance/selection_snapshot.hpp"
#include "../src/trainer/composition_session.hpp"
#include "../src/trainer/composition_assets.hpp"
#include "../src/trainer/garment_catalog.hpp"
#include "../src/trainer/player_wardrobe.hpp"
#include <cstring>
#include <iostream>
#include <map>
#include <stdexcept>

namespace {
unsigned checks{};void check(bool value,const char* why){++checks;if(!value)throw std::runtime_error(why);}
using namespace mandy;
CompositionPart identity{10,100,1000,7,CompositionKind::Identity,true};
CompositionPart unknown{11,101,1001,0,CompositionKind::Unknown,true};
CompositionPart clothing{12,102,1002,0,CompositionKind::Clothing,true};
CompositionPart replacement{13,103,1002,0,CompositionKind::Clothing,true};
CompositionSubject subject(){return {{1,2},3,0,4,5,{identity,unknown,clothing}};}
CompositionLookup lookup(){return [](std::uint32_t key,std::uint32_t state)->std::optional<CompositionPart>{for(const auto& part:{identity,unknown,clothing,replacement})if(part.key==key&&part.state==state)return part;return {};};}
CompositionPlan plan(bool clear=false){CompositionPlan result;std::string why;const std::array choices{CompositionChoice{1002,13,103,true}};check(plan_composition(subject(),clear?std::span<const CompositionChoice>{}:std::span<const CompositionChoice>{choices},clear,lookup(),result,why),"synthetic registered recipe plans");return result;}
struct CaptureHarness {
    inline static CaptureHarness* active{};
    HostApi api{};unsigned batches{},singles{},source_checks{},capability_checks{},binding_checks{},player_reads{},npc_reads{},observe_batches{};std::uint32_t count{2},persona{7},selector{5};std::uint64_t model{4},generation{1};int fault{};bool blocked{},missing_native{},source_refused{},generation_drift{};
    using Query=pm::appearance::composition::MetadataQuery;using Part=pm::appearance::composition::Part;using Row=pm::appearance::composition::SourceRow;
    std::array<Row,2> rows{{{10,111,100,1000,7,0x100},{12,102,102,1002,9,1}}};
    struct Native final:NativePort {
        CaptureHarness* h;explicit Native(CaptureHarness* value):h(value){}
        bool available(std::string_view)const override{++h->binding_checks;return !h->missing_native;}
        Slots call(std::string_view name,std::initializer_list<std::uint64_t>)override{
            if(name=="GET_PLAYER_INDEX"||name=="VI_GET_PLAYER_CHARACTER_HASH"||name=="PLAYER_PED_ID")++h->player_reads;
            if(name=="VI_GET_PERSISTENT_CHARACTER"||name=="_GET_PERSCHAR_PED_INDEX")++h->npc_reads;
            if(name=="VI_GET_PLAYER_CHARACTER_HASH")return {h->persona,0,0,0};
            if(name=="PLAYER_PED_ID")return {1,2,0,0};
            if(name=="GET_ENTITY_MODEL")return {h->model,0,0,0};
            if(name=="_GET_PERSCHAR_OUTFIT")return {h->selector,0,0,0};return {1,0,0,0};
        }
        bool available_hash(std::uint64_t)const override{++h->binding_checks;return !h->missing_native;}
        Slots call_hash(std::uint64_t,std::span<const std::uint64_t>)override{return {1,0,0,0};}
    }native{this};
    CaptureHarness(){active=this;api.is_blocked=[](){return int(active->blocked);};api.entity_ptr=[](const Entity* entity)->void*{return reinterpret_cast<void*>(std::uintptr_t(entity->lo==55&&entity->hi==66?0x30000:0x20000));};}
    static Part part(std::uint32_t key,std::uint32_t state){return {key,state,key==10?1000u:1002u,0,key==10?1u:2u,1};}
    CompositionFunctions functions(){CompositionFunctions f{};
        f.capability=[](){++active->capability_checks;if(active->generation_drift)++active->generation;return 1u;};f.source_bytes=[](){++active->source_checks;return active->source_refused?0u:24u;};
        f.capture=[](std::uint64_t,void* out,std::uint32_t cap,std::uint32_t* count){if(cap<active->count)return 3;*count=active->count;std::memcpy(out,active->rows.data(),*count*sizeof(Row));return 0;};
        f.lookup=[](std::uint32_t key,std::uint32_t state,void* out){++active->singles;*static_cast<Part*>(out)=part(key,state);return 0;};
        f.lookup_batch=[](const void* input,std::uint32_t count,void* output){auto& h=*active;++h.batches;const auto* q=static_cast<const Query*>(input);auto* parts=static_cast<Part*>(output);for(std::uint32_t i=0;i<count;++i)parts[i]=part(q[i].key,q[i].state);
            if(h.fault==1)return 3;if(h.fault==2)parts[0].category^=1;if(h.fault==3)parts[0].key^=1;if(h.fault==4)parts[0].state^=1;if(h.fault==5)parts[0].kind=4;if(h.fault==6)parts[0].registered=0;if(h.fault==7)h.persona^=1;return 0;};
        f.prepare=[](std::uint64_t,const void*,std::uint32_t,const void*,std::uint32_t,void*){return 3;};
        f.matches=[](std::uint64_t,std::uint32_t,const void*,std::uint32_t){return 0u;};f.definitions=[](std::uint64_t,std::uint32_t){return 0u;};
        f.replace=[](std::uint64_t,std::uint64_t,std::uint32_t){return 3;};f.release=[](std::uint64_t,std::uint32_t){return 3;};return f;
    }
};
void passive_qualification_tests(){
    CaptureHarness h;auto f=h.functions();f.profile_epoch=[](){return CaptureHarness::active->generation;};
    f.observe_metadata_batch=[](const void* in,std::uint32_t count,void* out){auto& h=*CaptureHarness::active;++h.observe_batches;
        const auto* queries=static_cast<const CaptureHarness::Query*>(in);auto* rows=static_cast<CaptureHarness::Part*>(out);
        for(std::uint32_t i=0;i<count;++i){const auto& q=queries[i];rows[i]=(q.key==10||q.key==12)?CaptureHarness::part(q.key,q.state):CaptureHarness::Part{q.key,q.state,0,0,0,0};}
        if(h.fault==8&&count)rows[0].key^=1;if(h.generation_drift)++h.generation;return 0;};
    CompositionPort port(&h.api,h.native,f,123);
    check(port.passive_qualified(100),"first passive request performs a full proof");
    for(unsigned i=0;i<1000;++i)check(port.passive_qualified(100+i%900),"valid same-generation passive cache remains available");
    check(h.source_checks==1&&h.capability_checks==1,"1000 passive polls do not repeat full source/capability fingerprints");
    check(port.passive_qualified(1100)&&h.source_checks==2,"passive proof expires after at most one second");
    ++h.generation;check(port.passive_qualified(1101)&&h.source_checks==3,"profile generation invalidates cached proof immediately");
    ++h.api.minor;check(port.passive_qualified(1102)&&h.source_checks==4,"host ABI change invalidates cached proof");
    h.blocked=true;check(!port.passive_qualified(1103),"blocking state is never cached away");h.blocked=false;
    check(port.passive_qualified(1104)&&h.source_checks==5,"unblocking requires a new full proof");
    h.missing_native=true;check(!port.passive_qualified(1105),"changed native registry availability refuses a cached proof");h.missing_native=false;
    check(port.passive_qualified(1106)&&h.source_checks==6,"restored registry triggers fresh proof");
    h.source_refused=true;const auto source_before=h.source_checks;
    check(port.backend().release({1,2})==GarmentSubmission::Refused&&h.source_checks==source_before+1,"actual release transaction proves fresh despite passive cache success");
    check(!port.passive_qualified(1107),"failed fresh proof invalidates prior passive success");h.source_refused=false;++h.generation;
    const std::array<CaptureHarness::Query,3> queries{{{10,100},{999,999},{12,102}}};
    const auto metadata=port.observe_metadata(queries,1200);
    check(metadata&&metadata->size()==3&&(*metadata)[0].registered&&!(*metadata)[1].registered&&(*metadata)[2].registered,"one passive batch retains valid rows around unregistered entries");
    check((*metadata)[1].kind==CompositionKind::Unknown,"unregistered metadata remains honestly unidentified");
    check(!(*metadata)[0].source_provenance&&!(*metadata)[2].source_provenance,"catalog metadata grants no source recipe authority");
    const auto proofs=h.source_checks;check(port.observe_metadata(queries,1201).has_value()&&h.source_checks==proofs&&h.observe_batches==2,"every page performs its guarded batch while valid UI proof is cached");
    h.fault=8;check(!port.observe_metadata(queries,1202),"batch key drift is refused without per-row fallback");h.fault=0;
    check(port.passive_qualified(1202)&&h.source_checks==proofs+1,"malformed native metadata invalidates prior passive success");
    h.generation_drift=true;check(!port.observe_metadata(queries,1203),"generation changes during batch invalidate the observation");
    check(!port.passive_qualified(2200),"generation changes during fresh proof cannot be cached");h.generation_drift=false;
    auto old=f;old.profile_epoch=nullptr;CompositionPort legacy(&h.api,h.native,old,123);
    const auto before_legacy=h.source_checks;check(legacy.passive_qualified(1)&&legacy.passive_qualified(2)&&h.source_checks==before_legacy+2,"hosts without a generation export retain fresh qualification");
    unsigned mandy_checks=0;static unsigned* mandy_counter=nullptr;mandy_counter=&mandy_checks;
    f.mandy_capability=[](){++*mandy_counter;return 1u;};f.prepare_mandy=[](std::uint64_t,const void*,std::uint32_t,const void*,std::uint32_t,void*){return 3;};
    CompositionPort appearance(&h.api,h.native,f,123);
    check(appearance.passive_mandy_qualified(3000)&&appearance.passive_mandy_qualified(3001)&&mandy_checks==1,"Mandy display proof is cached only within the same qualified generation");
    check(appearance.mandy_qualified()&&mandy_checks==2,"Mandy action qualification never consumes the passive cache");
    ++h.generation;check(appearance.passive_mandy_qualified(3002)&&mandy_checks==3,"Mandy passive cache follows host reconfiguration");
    PassiveQualificationCache<bool> cache;cache.store({1,2,3},10,true);
    check(cache.find({1,2,3},11,100)&&!cache.find({9,2,3},11,100)&&!cache.find({1,9,3},11,100)&&!cache.find({1,2,9},11,100)&&!cache.find({1,2,3},9,100),"pure proof cache binds process generation ABI and monotonic freshness");
}
void exact_provider_lookup_tests(){
    struct HeldProvider final:CompositionAssets {
        OutfitDescriptor descriptor{0xd7c0cdffefe7506bull,0xff030404};bool available{true};
        CompositionAssetState begin(const CompositionPlan&,std::uint64_t)override{return CompositionAssetState::Ready;}
        CompositionAssetState poll(std::uint64_t)override{return CompositionAssetState::Ready;}
        bool release(std::uint64_t)override{available=false;return true;}
        bool held()const override{return available;}
        OutfitDescriptor source_descriptor()const override{return available?descriptor:OutfitDescriptor{};}
    };
    CaptureHarness h;auto functions=h.functions();auto assets=std::make_shared<HeldProvider>();
    functions.source_lookup=[](std::uint64_t low,std::uint32_t high,std::uint32_t key,std::uint32_t state,void* output){
        check(low==0xd7c0cdffefe7506bull&&high==0xff030404,"planner passes the exact held provider descriptor without mask changes");
        *static_cast<CaptureHarness::Row*>(output)={key,state,state,1000,0x918bb8a2,1};return 0;};
    CompositionPort port(&h.api,h.native,functions,123,assets);auto found=port.planner_lookup()(10,100);
    check(found&&found->source_provenance&&found->source_basis==CompositionSource::ExactProvider&&found->context==0x918bb8a2&&found->source_extra==1,"held provider lookup preserves original complete source provenance");
    check(port.lookup_diagnostic().metadata_code==0&&port.lookup_diagnostic().provider_code==0,"successful metadata/provider predicate results remain separately reviewable");
    functions.source_lookup=[](std::uint64_t,std::uint32_t,std::uint32_t,std::uint32_t,void*){return 3;};
    CompositionPort refused(&h.api,h.native,functions,123,assets);found=refused.planner_lookup()(10,100);
    check(found&&!found->source_provenance&&refused.lookup_diagnostic().provider_code==3,"refused source lookup cannot acquire fabricated provider provenance");
    assets->available=false;found=refused.planner_lookup()(10,100);
    check(found&&!found->source_provenance&&refused.lookup_diagnostic().provider.low==0&&refused.lookup_diagnostic().provider_code==-1,"released provider is distinguished from actual source-lookup refusal");
}
void port_batch_tests(){
    CaptureHarness h;auto f=h.functions();CompositionPort batched(&h.api,h.native,f,123);auto captured=batched.capture();
    check(h.source_checks==1&&h.capability_checks==1&&h.binding_checks==16,"cold passive capture performs one full proof plus live availability checks");
    const auto measured=batched.qualification_timing();check(measured.host_capture.count==1,"actual host capture has one independent aggregated timing counter");check(measured.source_bytes.count==1&&measured.capability.count==1&&measured.native_bindings.count==1,"each executed qualification phase is timed once");
    check(captured&&h.batches==1&&h.singles==0,"capture uses exactly one fresh batch instead of per-row profile checks");
    check(captured&&captured->parts[0].key==10&&captured->parts[0].requested_state==111&&captured->parts[0].context==7&&captured->parts[0].source_extra==0x100&&captured->parts[1].key==12,"batch classification preserves actual engine source order and all construction words");
    h.batches=h.singles=0;f.lookup_batch=nullptr;CompositionPort legacy(&h.api,h.native,f,123);check(legacy.capture().has_value()&&h.batches==0&&h.singles==2,"older hosts retain the original individual metadata fallback");
    for(int fault=1;fault<=7;++fault){h.fault=fault;h.persona=7;h.singles=0;check(!batched.capture()&&h.singles==0,"failed partial mismatched or stale-subject batch is refused without fallback");}
    h.fault=0;h.persona=7;h.count=0;h.batches=h.singles=0;captured=batched.capture();check(captured&&captured->parts.empty()&&!h.batches&&!h.singles,"verified empty selection does not issue a zero-sized metadata batch");
}
void idle_observation_tests(){
    CaptureHarness h;auto f=h.functions();f.selected_capture=[](std::uint64_t,void* out,std::uint32_t,std::uint32_t* count){*count=1;*static_cast<CaptureHarness::Part*>(out)=CaptureHarness::part(10,100);return 0;};
    CompositionPort observed(&h.api,h.native,f,123);const auto snapshot=observed.observe_selected();
    check(observed.observation_diagnostic().stage==8&&observed.observation_diagnostic().native_code==0&&observed.observation_diagnostic().count==1,"successful observation reports actual fresh host result");
    check(snapshot&&snapshot->parts.size()==1&&!snapshot->parts[0].source_provenance,"idle observation has registered state only, never constructed source authority");
    check(h.source_checks==0&&h.capability_checks==0,"idle comparison delegates fresh profile proof to selected C ABI without redundant Source24/capability hashes");
    f.selected_capture=[](std::uint64_t,void*,std::uint32_t,std::uint32_t*){return 2;};CompositionPort unqualified(&h.api,h.native,f,123);check(!unqualified.observe_selected()&&unqualified.observation_diagnostic().stage==5&&unqualified.observation_diagnostic().native_code==2,"host profile refusal is diagnosed as unreadable, never fabricated role drift");
    f.selected_capture=[](std::uint64_t,void* out,std::uint32_t,std::uint32_t* count){*count=1;*static_cast<CaptureHarness::Part*>(out)=CaptureHarness::part(10,100);CaptureHarness::active->persona^=1;return 0;};CompositionPort changed(&h.api,h.native,f,123);check(!changed.observe_selected()&&changed.observation_diagnostic().stage==7,"actual double-read identity drift reports its own first-failure stage");
}
void stronger_idle_source_observation_tests(){
    CaptureHarness h;auto f=h.functions();unsigned source_reads=0;
    f.selected_capture=[](std::uint64_t,void*,std::uint32_t,std::uint32_t*){return 4;};
    static unsigned* reads=nullptr;reads=&source_reads;
    f.targeted_capture=[](std::uint64_t ped,void* output,std::uint32_t capacity,std::uint32_t* count){++*reads;check(ped==0x20000&&capacity==128,"observation fallback resolves the real PLAYER pointer afresh");*count=2;std::memcpy(output,CaptureHarness::active->rows.data(),sizeof(CaptureHarness::active->rows));return 0;};
    CompositionPort port(&h.api,h.native,f,123);auto result=port.observe_selected();
    check(result&&result->parts.size()==2&&result->parts[0].state==100&&!result->parts[0].source_provenance,"stronger observation keeps real selected states but grants no recipe authority");
    check(port.observation_diagnostic().stage==8&&port.observation_diagnostic().native_code==4&&port.observation_diagnostic().source_code==0&&port.observation_diagnostic().source_fallback&&source_reads==1&&h.batches==1,"original refusal and stronger proof basis stay explicit");
    check(port.observation_diagnostic().source_read.count==1&&port.observation_diagnostic().metadata_read.count==1,"fallback source and metadata costs are measured separately");
    check(h.capability_checks==0&&h.source_checks==0,"fallback delegates fresh guards to existing C ABIs without redundant frontend hash proofs");
    for(int fault=1;fault<=7;++fault){h.fault=fault;h.persona=7;CompositionPort bad(&h.api,h.native,f,123);check(!bad.observe_selected(),"source fallback refuses metadata mismatch, registration failure and actor reuse");}
    h.fault=0;h.persona=7;const auto real_pointer=h.api.entity_ptr;
    h.api.entity_ptr=[](const Entity*)->void*{return reinterpret_cast<void*>(std::uintptr_t(CaptureHarness::active->fault==8?0x40000:0x20000));};
    auto reused=f;reused.lookup_batch=[](const void* input,std::uint32_t count,void* output){const auto* q=static_cast<const CaptureHarness::Query*>(input);auto* parts=static_cast<CaptureHarness::Part*>(output);for(std::uint32_t i=0;i<count;++i)parts[i]=CaptureHarness::part(q[i].key,q[i].state);CaptureHarness::active->fault=8;return 0;};
    CompositionPort pointer_changed(&h.api,h.native,reused,123);check(!pointer_changed.observe_selected()&&pointer_changed.observation_diagnostic().stage==7,"same Entity values cannot hide a changed actual entity pointer after source observation");h.api.entity_ptr=real_pointer;
    h.fault=0;h.persona=7;h.rows[0].state=0;CompositionPort malformed(&h.api,h.native,f,123);check(!malformed.observe_selected()&&malformed.observation_diagnostic().stage==11,"zero genuine requested-state receipt refuses without normalization");h.rows[0].state=111;
    f.targeted_capture=[](std::uint64_t,void*,std::uint32_t,std::uint32_t*){return 4;};CompositionPort absent(&h.api,h.native,f,123);check(!absent.observe_selected()&&absent.observation_diagnostic().stage==9,"two refused readers remain unavailable");
    f.selected_capture=[](std::uint64_t,void*,std::uint32_t,std::uint32_t*){return 2;};CompositionPort profile(&h.api,h.native,f,123);check(!profile.observe_selected()&&profile.observation_diagnostic().stage==5&&!profile.observation_diagnostic().source_fallback,"profile refusal never falls through to an alternate reader");
}
void actual_owned_definition_observation_tests(){
    CaptureHarness h;auto f=h.functions();static unsigned state=0;state=0;
    f.owned_observe=[](std::uint64_t ped,void* output,std::uint32_t capacity,std::uint32_t* count){check(ped==0x20000&&capacity==128,"owned-definition observer uses actual player pointer");*count=2;
        auto* rows=static_cast<pm::appearance::composition::OwnedPartObservation*>(output);rows[0]={CaptureHarness::active->rows[0],1,state==1?2u:0u};rows[1]={CaptureHarness::active->rows[1],2,1};
        if(state==2)CaptureHarness::active->persona^=1;return state==3?2:0;};
    CompositionPort port(&h.api,h.native,f,123);const auto observed=port.observe_selected();
    check(observed&&observed->parts.size()==2&&observed->parts[0].owned_definition_observed&&!observed->parts[0].registered&&observed->parts[1].registered,"actor ownership and catalog registration stay distinct truthful proofs");
    check(observed&&!observed->parts[0].source_provenance&&observed->parts[0].requested_state==111&&observed->parts[0].source_extra==0x100,"owned observation retains raw request/extra for comparison but no constructor authority flag");
    check(port.observation_diagnostic().stage==12&&port.observation_diagnostic().nonresident==1&&port.observation_diagnostic().basis=="actor-owned-definitions"&&!h.batches&&!h.singles,"idle owned path never requires all catalog entries to remain resident or performs redundant lookup batch");
    f.targeted_capture=[](std::uint64_t,void* output,std::uint32_t,std::uint32_t* count){*count=2;std::memcpy(output,CaptureHarness::active->rows.data(),2*sizeof(CaptureHarness::Row));if(state==4)static_cast<CaptureHarness::Row*>(output)[0].state^=1;return 0;};
    CompositionPort sourced(&h.api,h.native,f,123);const auto exact=sourced.capture_owned_sources();
    check(exact&&exact->parts[0].source_provenance&&exact->parts[0].source_basis==CompositionSource::ActualActor&&!exact->parts[0].registered&&exact->parts[0].owned_definition_observed,"independent exact Source24 confirms owned baseline without inventing registry residency");
    state=1;check(!sourced.capture_owned_sources(),"resident metadata conflict blocks exact owned baseline");state=4;check(!sourced.capture_owned_sources(),"changed requested state between owned and Source24 captures refuses baseline");state=0;
    state=1;check(!port.observe_selected()&&port.observation_diagnostic().stage==14,"resident invalid metadata is not passed off as eviction");state=2;h.persona=7;check(!port.observe_selected()&&port.observation_diagnostic().stage==7,"actual player drift refuses owned observation");state=3;h.persona=7;check(!port.observe_selected()&&port.observation_diagnostic().stage==13,"owned-observation profile refusal does not fall through weaker readers");
}
void targeted_selected_capture_tests(){
    CaptureHarness h;auto f=h.functions();f.capture=[](std::uint64_t,void*,std::uint32_t,std::uint32_t*){return 4;};
    f.selected_capture=[](std::uint64_t,void* out,std::uint32_t,std::uint32_t* count){*count=2;auto* p=static_cast<CaptureHarness::Part*>(out);p[0]=CaptureHarness::part(10,100);p[1]=CaptureHarness::part(12,102);return 0;};
    CompositionPort selected(&h.api,h.native,f,123);check(!selected.capture(),"whole-source ambiguity is not relaxed by the targeted API");const auto actual=selected.capture_selected();
    check(actual&&actual->parts.size()==2&&actual->parts[0].key==10&&actual->parts[1].kind==CompositionKind::Clothing,"targeted state/metadata readback succeeds independently of ambiguous whole source owners");
    check(actual&&!actual->parts[0].source_provenance&&!actual->parts[0].requested_state&&!actual->parts[0].source_extra&&actual->parts[0].source_basis==CompositionSource::Metadata,"selected metadata does not fabricate Source24 construction or recovery authority");
    f.selected_capture=[](std::uint64_t,void*,std::uint32_t,std::uint32_t* count){*count=129;return 0;};CompositionPort excessive(&h.api,h.native,f,123);check(!excessive.capture_selected(),"targeted snapshot count remains bounded");
    f.selected_capture=[](std::uint64_t,void* out,std::uint32_t,std::uint32_t* count){*count=1;*static_cast<CaptureHarness::Part*>(out)=CaptureHarness::part(10,100);CaptureHarness::active->persona^=1;return 0;};CompositionPort changed(&h.api,h.native,f,123);check(!changed.capture_selected(),"actual persona is rechecked after the targeted readback");
    h.persona=7;f=h.functions();CompositionPort older(&h.api,h.native,f,123);check(older.capture_selected().has_value(),"old hosts retain their strict whole-source fallback rather than inventing metadata");
}
void explicit_entity_capture_tests(){
    CaptureHarness h;auto f=h.functions();unsigned calls=0;
    f.selected_capture=[](std::uint64_t ped,void* out,std::uint32_t,std::uint32_t* count){check(ped==0x30000,"explicit capture passes actual NPC CPed instead of player pointer");*count=1;*static_cast<CaptureHarness::Part*>(out)=CaptureHarness::part(10,100);return 0;};
    CompositionSubject target{{55,66},7,5,4,123,{}};auto current=target;
    CompositionPort scoped(&h.api,h.native,f,123,{},[&](){++calls;return std::optional{current};});
    const auto actual=scoped.capture_selected();check(actual&&actual->ped.lo==55&&actual->ped.hi==66&&actual->persona==7&&actual->parts.size()==1,"scoped port captures genuine resolver entity without altering player defaults");
    check(calls>=2&&h.player_reads==0,"NPC scoped capture makes no player getters or NativePort substitutions");
    unsigned pass=0;const auto changed=scoped.capture_entity(target,[&](){auto value=target;if(pass++)value.selector++;return std::optional{value};});check(!changed,"explicit target selector drift during metadata read refuses");
    current.process_token++;check(!scoped.capture_selected(),"explicit target process binding drift refuses before selection use");
    auto normal_functions=h.functions();normal_functions.selected_capture=[](std::uint64_t ped,void*,std::uint32_t,std::uint32_t* count){check(ped==0x20000,"normal player port still resolves actual player pointer");*count=0;return 0;};
    CompositionPort normal(&h.api,h.native,normal_functions,123);check(normal.capture_selected().has_value()&&h.player_reads>0,"explicit NPC port leaves normal player capture branch unchanged");
}
void genuine_target_source_and_recovery_tests(){
    CaptureHarness h;auto f=h.functions();h.rows={{{0x7d49e472,0x339ebdba,0x6e40ccf6,0x2a7a13a4,0x3d00fbce,1},{10,111,100,1000,7,0x100}}};
    unsigned source_reads=0,ownership_checks=0,releases=0;bool malformed=false;
    f.capture=[](std::uint64_t,void*,std::uint32_t,std::uint32_t*){return 4;};
    f.targeted_capture=[ ](std::uint64_t ped,void* out,std::uint32_t cap,std::uint32_t* count){check(ped==0x30000&&cap==128,"targeted Source24 export receives actual NPC pointer and bounded capacity");*count=2;std::memcpy(out,CaptureHarness::active->rows.data(),sizeof(CaptureHarness::active->rows));return 0;};
    f.lookup_batch=[](const void* input,std::uint32_t count,void* out){const auto* q=static_cast<const CaptureHarness::Query*>(input);auto* parts=static_cast<CaptureHarness::Part*>(out);for(std::uint32_t i=0;i<count;++i)parts[i]=q[i].key==0x7d49e472?CaptureHarness::Part{q[i].key,q[i].state,0x2a7a13a4,0,3,1}:CaptureHarness::part(q[i].key,q[i].state);return 0;};
    CompositionSubject target{{55,66},7,5,4,123,{}};CompositionPort port(&h.api,h.native,f,123,{},[&](){++source_reads;return std::optional{target};});
    const auto before=port.capture_targeted();check(before&&before->parts.size()==2&&before->parts[0].state==0x6e40ccf6&&before->parts[0].requested_state==0x339ebdba&&before->parts[0].context==0x3d00fbce&&before->parts[0].source_extra==1,"actual requested/resolved/context/extra survive genuine owner receipt capture");
    check(before&&before->parts[0].source_provenance&&before->parts[0].source_basis==CompositionSource::ActualActor&&source_reads>=2&&h.player_reads==0,"targeted provenance comes from actual host export and real-target rereads, not metadata normalization");
    check(!port.capture(),"targeted owner receipt does not relax normal whole-source capture");
    f.prepare_restore=[](std::uint64_t ped,void* out){check(ped==0x30000,"host-owned recovery is bound to actual NPC");*static_cast<OutfitDescriptor*>(out)={0x12345678,0xff0f0002};return 0;};
    // Function-pointer ABI fixtures use state through the active harness.
    f.matches=[](std::uint64_t,std::uint32_t,const void* rows,std::uint32_t count){if(count!=2)return 0u;return std::memcmp(rows,CaptureHarness::active->rows.data(),sizeof(CaptureHarness::active->rows))==0?1u:0u;};
    f.recovery_matches=[](std::uint64_t low,std::uint32_t high,std::uint64_t ped){return low==0x12345678&&high==0xff0f0002&&ped==0x30000?1u:0u;};
    f.definitions=[](std::uint64_t,std::uint32_t){return 1u;};f.replace=[](std::uint64_t,std::uint64_t,std::uint32_t){return 0;};f.release=[](std::uint64_t,std::uint32_t){return 0;};
    CompositionPort recovery_port(&h.api,h.native,f,123,{},[&](){return std::optional{target};});auto backend=recovery_port.backend();
    const auto owned=backend.owned;backend.owned=[&](OutfitDescriptor d,const CompositionPlan& p){++ownership_checks;const bool result=owned(d,p);malformed|=!result;return result;};
    backend.capture=[&](){return recovery_port.capture_targeted();};const auto release=backend.release;backend.release=[&](OutfitDescriptor d){++releases;return release(d);};
    CompositionController controller(backend);check(before&&controller.recover_external(*before,0),"real-source failed transaction can acquire exact host-owned recovery");for(std::uint64_t now=0;now<2000&&controller.active();now+=100)controller.advance(now);
    check(controller.rollback_verified()&&!controller.lease_held()&&!malformed&&ownership_checks==1&&releases==1,"requested339/resolved6E recovery matches original raw Source24 and releases once");
}
void actual_canonical_player_capture_tests(){
    CaptureHarness h;h.persona=0x072b3ff4;h.model=0xfbf1dae41545b75dull;h.selector=0;auto f=h.functions();
    static const std::array<CaptureHarness::Row,5> rows{{{0x1ffa54dc,0x44e21c90,0x44e21c90,0x378ad10c,0x3d00fbce,1},{0xb9bab173,0x44e21c90,0x44e21c90,0x3817131d,0x3d00fbce,1},{0x25789079,0x44e21c90,0x44e21c90,0x44925bfd,0x3d00fbce,1},{0x7d49e472,0x339ebdba,0x6e40ccf6,0x2a7a13a4,0x3d00fbce,1},{0x76978833,0x44e21c90,0x6e40ccf6,0x8c8f5410,0x3d00fbce,1}}};
    f.selected_capture=[](std::uint64_t ped,void* output,std::uint32_t cap,std::uint32_t* count){check(ped==0x20000&&cap==128,"canonical male capture uses actual PLAYER_PED_ID-resolved CPed");*count=5;auto* parts=static_cast<CaptureHarness::Part*>(output);for(unsigned i=0;i<5;++i)parts[i]={rows[i].key,rows[i].selected_state,rows[i].category,0,rows[i].key==0x7d49e472?3u:1u,1};return 0;};
    f.targeted_capture=[](std::uint64_t ped,void* output,std::uint32_t cap,std::uint32_t* count){check(ped==0x20000&&cap==128,"canonical male source export receives real player pointer, not NPC target");*count=5;std::memcpy(output,rows.data(),sizeof(rows));return 0;};
    f.lookup_batch=[](const void* input,std::uint32_t count,void* output){const auto* q=static_cast<const CaptureHarness::Query*>(input);auto* parts=static_cast<CaptureHarness::Part*>(output);for(std::uint32_t i=0;i<count;++i){bool found=false;for(const auto& row:rows)if(row.key==q[i].key&&row.selected_state==q[i].state){parts[i]={row.key,q[i].state,row.category,0,row.key==0x7d49e472?3u:1u,1};found=true;break;}if(!found)return 3;}return 0;};
    CompositionPort port(&h.api,h.native,f,123);unsigned enriched=0;
    const auto selected=[&](){return port.capture_selected();};const auto source=[&](){++enriched;return port.capture_targeted();};
    const auto actual=capture_player_wardrobe(selected,source);
    check(actual&&qualified_jason_player_source(*actual)&&actual->ped.lo==1&&actual->ped.hi==2&&actual->persona==0x072b3ff4&&enriched==1&&h.player_reads>0&&h.npc_reads==0,"normal male proof comes from actual player natives and owner Source24; no NPC reference/model spoofing");
    const auto rejects=[&](CompositionSubject bad,const char* message){check(!capture_player_wardrobe([&](){return port.capture_selected();},[&](){return std::optional{bad};}),message);};
    auto bad=*actual;bad.ped.hi++;rejects(bad,"player actor generation drift refuses source enrichment");
    bad=*actual;bad.process_token++;rejects(bad,"player process drift refuses source enrichment");
    bad=*actual;bad.selector++;rejects(bad,"player selector drift refuses source enrichment");
    bad=*actual;bad.parts.erase(bad.parts.begin());rejects(bad,"incomplete current male marker set refuses before a wardrobe mutation");
    bad=*actual;bad.parts[3].requested_state=0x6e40ccf6;rejects(bad,"resolved6E cannot masquerade as a male body request");
    bad=*actual;bad.parts[4].source_provenance=false;rejects(bad,"metadata-only body resolution cannot enable normal male wardrobe");
    bad=*actual;bad.parts.erase(bad.parts.begin()+3);rejects(bad,"missing male native part remains gated");
    h.persona=0xd058819f;h.model=0x6b13b6b43f959856ull;enriched=0;const auto female=capture_player_wardrobe(selected,source);check(female&&enriched==0&&!female->parts[0].source_provenance,"female/default selected capture remains exact and does not acquire male source policy");
    h.persona=0xd058819f;h.model=0xfbf1dae41545b75dull;check(!capture_player_wardrobe(selected,source),"physical-model-only Jason on logical Lucia does not enter canonical player wardrobe");
}
void qualification_timing_refusals(){
    passive_qualification_tests();
    CaptureHarness h;auto f=h.functions();f.source_bytes=[](){++CaptureHarness::active->source_checks;return 0u;};CompositionPort missing_source(&h.api,h.native,f,123);
    check(!missing_source.qualified()&&h.source_checks==1&&h.capability_checks==0&&h.binding_checks==0,"source refusal keeps later phases uncalled with timing enabled");
    check(missing_source.qualification_timing().source_bytes.count==1&&missing_source.qualification_timing().capability.count==0&&missing_source.qualification_timing().native_bindings.count==0,"refused source records only the executed phase");
    f=h.functions();f.capability=[](){++CaptureHarness::active->capability_checks;return 0u;};CompositionPort missing_capability(&h.api,h.native,f,123);
    check(!missing_capability.qualified()&&h.source_checks==2&&h.capability_checks==1&&h.binding_checks==0,"capability refusal preserves short-circuit behavior");
    check(missing_capability.qualification_timing().source_bytes.count==1&&missing_capability.qualification_timing().capability.count==1&&missing_capability.qualification_timing().native_bindings.count==0,"capability refusal records no unexecuted binding phase");
}
void restoration_order(){
    auto original=subject();original.parts={identity,clothing,unknown};
    for(auto& part:original.parts){part.source_provenance=true;part.source_basis=CompositionSource::ActualActor;part.requested_state=part.state;part.source_extra=1;}
    original.parts[1].requested_state=202;
    CompositionSession session;check(session.remember(original),"interleaved actual source outfit captured as session baseline");
    auto cleared=original;std::erase_if(cleared.parts,[](const auto& part){return part.kind==CompositionKind::Clothing;});
    CompositionPlan restored;std::string why;
    check(session.restore(cleared,lookup(),true,"",restored,why),"captured outfit can restore after removing its garment");
    check(restored.rows.size()==3&&restored.rows[0]==composition_row(original.parts[0])&&restored.rows[1]==composition_row(original.parts[1])&&restored.rows[2]==composition_row(original.parts[2]),"Reset preserves exact interleaved native order requested state context and final word");
    auto changed=cleared;auto new_head=changed.parts.front();new_head.key=14;new_head.state=new_head.requested_state=104;changed.parts.front()=new_head;
    auto current_lookup=[&](auto key,auto state)->std::optional<CompositionPart>{if(key==new_head.key&&state==new_head.state)return new_head;return lookup()(key,state);};
    check(session.restore(changed,current_lookup,true,"",restored,why)&&restored.rows.front().key==new_head.key&&std::none_of(restored.rows.begin(),restored.rows.end(),[](const auto& row){return row.key==identity.key;}),"an actual identity change retains the current head rather than imposing the baseline identity order");
}
void planning(){
    auto sourced=subject();std::reverse(sourced.parts.begin(),sourced.parts.end());
    for(auto& part:sourced.parts){part.requested_state=part.state;part.source_extra=1;part.source_provenance=true;}
    CompositionPlan native_order;std::string native_why;
    check(plan_composition(sourced,{},true,lookup(),native_order,native_why)&&native_order.rows.front().key==11&&native_order.rows.front().extra==1,"Clear preserves actual source order and final DWORD instead of sorting or rebuilding flags");
    auto drift=native_order;drift.rows.front().extra=0;check(!valid_composition_plan(drift),"protected native source extra cannot silently change");
    auto template_lookup=[&](std::uint32_t key,std::uint32_t state)->std::optional<CompositionPart>{auto found=lookup()(key,state);if(found&&found->key==replacement.key){found->context=999;found->source_extra=1;found->source_basis=CompositionSource::CategoryTemplate;}return found;};
    const std::array template_choice{CompositionChoice{replacement.category,replacement.key,replacement.state,true}};
    check(plan_composition(sourced,template_choice,false,template_lookup,native_order,native_why)&&valid_composition_plan(native_order)&&std::any_of(native_order.rows.begin(),native_order.rows.end(),[](const auto& row){return row.key==replacement.key&&row.context==999;}),"explicit category-template candidate can plan a new registered garment without claiming exact native source membership");
    auto template_part=template_lookup(replacement.key,replacement.state);check(template_part&&!template_part->source_provenance&&template_part->source_basis==CompositionSource::CategoryTemplate,"category construction does not set actual/provider provenance boolean");

    auto changed=plan();check(changed.rows.size()==3&&changed.protected_parts.size()==2&&valid_composition_plan(changed),"one garment replaces category while unknown identity remains protected");
    auto cleared=plan(true);check(cleared.rows.size()==2&&cleared.rows[0].key==10&&cleared.rows[1].key==11,"Clear removes positively classified clothing only");
    CompositionPlan invalid;std::string why;const std::array nonclothes{CompositionChoice{1000,10,100,true}};
    check(!plan_composition(subject(),nonclothes,false,lookup(),invalid,why),"registered identity can never be selected as a garment");
    const std::array duplicate{CompositionChoice{1002,12,102,true},CompositionChoice{1002,13,103,true}};
    check(!plan_composition(subject(),duplicate,false,lookup(),invalid,why),"duplicate category choices cannot produce conflicting complete recipe");
    const std::array missing{CompositionChoice{1002,12345,999,true}};check(!plan_composition(subject(),missing,false,lookup(),invalid,why),"unregistered garment state refused");
    auto forged=changed;forged.rows.erase(forged.rows.begin());check(!valid_composition_plan(forged),"forged recipe cannot omit native identity");
    forged=changed;forged.protected_parts.pop_back();check(!valid_composition_plan(forged),"unknown current components cannot be silently unprotected");
    auto normalized=subject();for(auto& part:normalized.parts){part.kind=CompositionKind::Unknown;part.registered=false;part.context=0;}
    check(plan_composition(normalized,{},true,lookup(),invalid,why)&&valid_composition_plan(invalid),"runtime selection classification is bound to registered metadata before planning");
}
struct Backend {
    CompositionSubject current{subject()};bool qualified{true},ready{true},definitions{true},defer{},release_fault{};
    unsigned preparations{},mutations{},releases{};CompositionPlan pending;
    CompositionBackend port(){return {
        [this](){return qualified;},[this](){return std::optional{current};},
        [this](const CompositionPlan& recipe){++preparations;pending=recipe;return CompositionPrepared{GarmentSubmission::Accepted,{0x12345678,0xff0f0002}};},
        [](OutfitDescriptor d,const CompositionPlan&){return d.low==0x12345678&&d.high==0xff0f0002;},
        [this](OutfitDescriptor){return ready;},[this](OutfitDescriptor,const CompositionPlan&){return definitions;},
        [this](Entity,OutfitDescriptor){++mutations;if(!defer)apply();return defer?GarmentSubmission::Uncertain:GarmentSubmission::Accepted;},
        [this](OutfitDescriptor){++releases;return release_fault?GarmentSubmission::Uncertain:GarmentSubmission::Accepted;}
    };}
    void apply(){current.parts.clear();for(const auto& row:pending.rows)current.parts.push_back({row.key,row.selected_state,row.category,row.context,CompositionKind::Unknown,true});}
};
void pump(CompositionController& controller,std::uint64_t end=10000){for(std::uint64_t now=0;now<=end&&controller.active();now+=100)controller.advance(now);}
void lifecycle(){
    Backend h;CompositionController normal(h.port());check(normal.begin(plan(),0),"whole composition begins");pump(normal);check(normal.states_verified()&&!normal.active()&&h.preparations==1&&h.mutations==1&&h.releases==1,"complete recipe is replaced once and verified after exact release");
    Backend empty;empty.definitions=false;CompositionController refused(empty.port());refused.begin(plan(),0);pump(refused);check(!refused.active()&&!refused.states_verified()&&!empty.mutations&&empty.releases==1,"missing resolved component releases without enqueue");
    Backend cancel;cancel.ready=false;CompositionController canceled(cancel.port());canceled.begin(plan(),0);canceled.cancel();check(!canceled.active()&&cancel.mutations==0&&cancel.releases==1,"cancel before enqueue releases one owned recipe");
    Backend change;CompositionController moved(change.port());moved.begin(plan(),0);change.current.model^=1;pump(moved);check(!moved.active()&&!change.mutations&&change.releases==1,"subject change before replacement refuses and drains");
    Backend queued;queued.defer=true;CompositionController delayed(queued.port());delayed.begin(plan(),0);pump(delayed,6000);check(delayed.active()&&delayed.lease_held()&&queued.mutations==1&&!queued.releases,"unconfirmed enqueue retains ownership without repeated replacement");queued.apply();for(std::uint64_t now=6100;now<7500&&delayed.active();now+=100)delayed.advance(now);check(delayed.states_verified()&&queued.releases==1,"later complete readback safely resolves retained queue ownership");
    Backend uncertain;uncertain.release_fault=true;CompositionController cleanup(uncertain.port());cleanup.begin(plan(),0);pump(cleanup);cleanup.cancel();pump(cleanup);check(cleanup.active()&&cleanup.lease_held()&&uncertain.releases==1,"uncertain recipe disposal is never repeated");
    Backend restore;CompositionController repeated(restore.port());for(unsigned i=0;i<32;++i){auto recipe=plan();recipe.before=restore.current;recipe.before.parts=subject().parts;restore.current=subject();check(repeated.begin(std::move(recipe),i*10000),"repeat whole-recipe transaction starts");for(std::uint64_t now=i*10000;now<(i+1)*10000&&repeated.active();now+=100)repeated.advance(now);check(repeated.states_verified(),"each repeated source recipe survives release");}check(restore.mutations==32&&restore.releases==32,"repeated changes use one complete transaction rather than per-leaf owners");
}
void post_release_owned_observation_tests(){
    Backend h;auto hooks=h.port();unsigned observed{},strict_after{};
    hooks.capture=[&]()->std::optional<CompositionSubject>{if(h.releases){++strict_after;return {};}return h.current;};
    hooks.observe_after_release=[&]()->std::optional<CompositionSubject>{
        ++observed;check(h.mutations==1&&h.releases==1,"owned observer only follows one submitted-and-released caller lease");
        auto physical=h.current;for(auto& part:physical.parts)part.registered=false;return physical;
    };
    CompositionController verified(hooks);check(verified.begin(plan(),0),"strictly prepared recipe begins before read-only fallback exists");pump(verified);
    check(verified.states_verified()&&!verified.active()&&!verified.lease_held()&&observed>=2&&strict_after==0,
        "exact actual owned selection verifies after catalogue residency ends without using registration as physical authority");
    check(h.preparations==1&&h.mutations==1&&h.releases==1,"post-release observation does not acquire, replace or release again");

    Backend blocked;auto b=blocked.port();unsigned early{};
    b.capture=[]()->std::optional<CompositionSubject>{return {};};
    b.observe_after_release=[&](){++early;return std::optional{blocked.current};};
    CompositionController denied(b);check(!denied.begin(plan(),0)&&early==0&&!blocked.preparations&&!blocked.mutations,
        "owned observer cannot authorize planning or bypass unavailable strict initial capture");

    Backend before_release;auto strict=before_release.port();unsigned premature{};
    strict.capture=[&]()->std::optional<CompositionSubject>{return before_release.mutations?std::nullopt:std::optional{before_release.current};};
    strict.observe_after_release=[&](){++premature;return std::optional{before_release.current};};
    CompositionController retained(strict);check(retained.begin(plan(),0),"pre-release refusal fixture begins");pump(retained,7000);
    check(!retained.states_verified()&&retained.lease_held()&&premature==0&&before_release.mutations==1&&!before_release.releases,
        "strict verification failure before caller release cannot use owned observer or release uncertain ownership");

    Backend legacy;auto old=legacy.port();old.capture=[&]()->std::optional<CompositionSubject>{return legacy.releases?std::nullopt:std::optional{legacy.current};};
    CompositionController unchanged(old);check(unchanged.begin(plan(),0),"legacy callback-free fixture begins");pump(unchanged,7000);
    check(!unchanged.states_verified()&&!unchanged.active()&&unchanged.stage()=="post-release-mismatch"&&legacy.mutations==1&&legacy.releases==1,
        "absent optional observer retains strict previous post-release semantics");

    for(unsigned fault=0;fault<11;++fault){
        Backend mismatch;auto m=mismatch.port();unsigned reads{};
        m.observe_after_release=[&]()->std::optional<CompositionSubject>{
            ++reads;if(fault==10)return {};auto actual=mismatch.current;
            switch(fault){
                case 0:actual.parts.push_back({99,999,9999});break;
                case 1:actual.parts.pop_back();break;
                case 2:actual.parts.back().state^=1;break;
                case 3:actual.parts.back().category^=1;break;
                case 4:actual.parts.back().key=actual.parts.front().key;break;
                case 5:actual.ped.hi^=1;break;
                case 6:actual.model^=1;break;
                case 7:actual.persona^=1;break;
                case 8:actual.process_token^=1;break;
                case 9:actual.parts.back().key^=0x100;break;
            }return actual;
        };
        CompositionController refused(m);check(refused.begin(plan(),0),"post-release mismatch fixture begins");pump(refused,7000);
        check(reads>0&&!refused.states_verified()&&!refused.active()&&refused.stage()=="post-release-mismatch",
            "extra missing duplicated changed tuple wrong actor/model/persona/process or failed owned read never verifies");
        check(mismatch.preparations==1&&mismatch.mutations==1&&mismatch.releases==1,
            "post-release mismatch is not permission to overwrite appearance or acquire another resource");
    }
}
struct ManagedAssetHarness {
    inline static ManagedAssetHarness* active{};HostApi api{};unsigned calls{},pins{},unpins{},disposals{};std::array<std::uint64_t,3> args{};bool assets_ready=true;std::map<std::uint64_t,unsigned char> memory;
    struct Native final:NativePort {ManagedAssetHarness* owner;explicit Native(ManagedAssetHarness* p):owner(p){}bool available(std::string_view)const override{return true;}Slots call(std::string_view,std::initializer_list<std::uint64_t>)override{return {};}bool available_hash(std::uint64_t)const override{return true;}Slots call_hash(std::uint64_t hash,std::span<const std::uint64_t>)override{if(hash==kOutfitReleaseNative)++owner->disposals;return {owner->assets_ready?1ull:0ull,0,0,0};}}native{this};
    template<class T>void put(std::uint64_t at,T value){const auto* p=reinterpret_cast<const unsigned char*>(&value);for(std::size_t i=0;i<sizeof(T);++i)memory[at+i]=p[i];}
    ManagedAssetHarness(){active=this;api.size=sizeof(api);api.major=1;api.minor=7;api.is_blocked=[](){return 0;};api.game_build=[](){return 1794606036u;};api.script_function_call=[](std::uint32_t program,std::uint32_t offset,const std::uint64_t* input_args,std::uint32_t count,std::uint64_t* out,std::uint32_t returns){if(program!=kAppearanceProgram||offset!=kAppearanceEntry||count!=3||returns!=1)return 1;auto& h=*active;++h.calls;std::copy(input_args,input_args+3,h.args.begin());*out=0x20000;return 0;};api.script_object_pin=[](std::uint64_t object,std::uint64_t* pin){if(object!=0x20000)return 1;++active->pins;*pin=1;return 0;};api.script_object_unpin=[](std::uint64_t){++active->unpins;return 0;};
        put(0x20000,std::uint64_t{0x30000});put(0x20012,std::uint8_t{5});put(0x30018,std::uint32_t{0x2e391c0b});put(0x3001c,std::uint32_t{0xf80});put(0x30020,std::uint64_t{0x40000});put(0x40018,std::uint32_t{0x478e07d0});put(0x4001c,std::uint32_t{0x8000002e});put(0x30034,std::uint32_t{0x8000002f});put(0x30070,std::uint32_t{0x04030020});
    }
    MemoryReader reader(){return [this](std::uint64_t at,void* out,std::size_t n){auto* bytes=static_cast<unsigned char*>(out);for(std::size_t i=0;i<n;++i){const auto p=memory.find(at+i);if(p==memory.end())return false;bytes[i]=p->second;}return true;};}
    void descriptor(std::uint64_t low){put(0x20028,low);put(0x20030,std::uint32_t{0xff030404});}
};
void managed_source_tests(){
    ManagedAssetHarness h;CompositionCatalogueAssets assets(&h.api,h.native,h.reader(),[](){return 0x30000ull;});auto recipe=plan();recipe.before.persona=0xd058819f;recipe.before.model=0x6b13b6b43f959856ull;recipe.before.parts={{0xda41b1ae,0x44e21c90,1,0,CompositionKind::Identity,true},{0x806b7d17,0x44e21c90,2,0,CompositionKind::Identity,true},{0x2d338191,0x44e21c90,3,0,CompositionKind::Identity,true}};
    check(assets.begin(recipe,0)==CompositionAssetState::Pending&&h.args==std::array<std::uint64_t,3>{0x95460bfdb3907738ull,0xefe7506b,0},"current Mandy physical appearance requests genuine Mandy provider without applying it");h.descriptor(0xd7c0cdffefe7506bull);check(assets.poll(0)==CompositionAssetState::Pending&&assets.poll(100)==CompositionAssetState::Pending&&assets.poll(200)==CompositionAssetState::Ready&&assets.held(),"provider defers publication and requires two stable later descriptor copies");check(h.pins==1&&h.unpins==0&&h.disposals==0,"ready catalogue keeps Task pin and descriptor lease");check(assets.release(300)&&h.unpins==1&&h.disposals==1&&!assets.held(),"provider descriptor disposed once before Task unpin");check(assets.release(400)&&h.unpins==1&&h.disposals==1,"terminal source cleanup does not dispose twice");
    recipe.mandy_identity=true;check(assets.begin(recipe,450)==CompositionAssetState::Pending&&h.args[0]==0x95460bfdb3907738ull,"Mandy identity transaction uses dedicated Mandy provider");h.descriptor(0xd7c0cdffefe7506bull);assets.poll(450);assets.poll(550);assets.poll(650);check(assets.begin(recipe,700)==CompositionAssetState::Ready&&h.calls==2,"completed preflight provider is adopted without duplicate Task or lease");check(assets.release(800),"adopted Mandy provider cleanup succeeds");recipe.mandy_identity=false;
    const CompositionPart body{0xc4a50ff5,0x44e21c90,0x560bfb65,0x3a30a5f3,CompositionKind::BodyDetail,true};recipe.rows.push_back(composition_row(body));recipe.body_change=CompositionPlan::BodyChange{body,true};check(assets.begin(recipe,900)==CompositionAssetState::Pending&&h.args[0]==0x6b13b6b43f959856ull&&h.args[1]==0x2f6863dd,"C4 dependencies request Lucia source provider even with current Mandy appearance");h.descriptor(0xe472b6872f6863ddull);assets.poll(900);assets.poll(1000);check(assets.poll(1100)==CompositionAssetState::Ready&&assets.release(1200),"Lucia provider remains until caller-controlled cleanup");
    recipe.body_change.reset();check(assets.begin(recipe,1300)==CompositionAssetState::Pending&&h.args[0]==0x95460bfdb3907738ull,"retaining C4 does not unnecessarily request Lucia catalogue");h.descriptor(0xd7c0cdffefe7506bull);assets.poll(1300);assets.poll(1400);check(assets.poll(1500)==CompositionAssetState::Ready&&assets.release(1600),"retained body follows actual Mandy source profile");
    auto retained=recipe;retained.rows.clear();for(auto& part:retained.before.parts){part.source_provenance=true;part.source_basis=CompositionSource::ActualActor;part.requested_state=part.state;retained.rows.push_back(composition_row(part));}
    const auto calls_before=h.calls;check(assets.begin(retained,1700)==CompositionAssetState::Ready&&!assets.held()&&h.calls==calls_before,"Clear/Reset of only currently actor-owned rows needs no unrelated catalogue Task");
}
void managed_intent_source_provider_test(){
    ManagedAssetHarness managed;CompositionCatalogueAssets assets(&managed.api,managed.native,managed.reader(),[](){return 0x30000ull;});
    auto request=plan();request.appearance_intent=true;request.host_recovery=true;request.mandy_identity=false;request.before.persona=0xd058819f;request.before.model=0x6b13b6b43f959856ull;
    request.rows.clear();for(auto& part:request.before.parts){part.source_provenance=true;part.source_basis=CompositionSource::ActualActor;request.rows.push_back(composition_row(part));}
    check(assets.begin(request,0)==CompositionAssetState::Pending&&managed.calls==1,"host-owned intent cannot skip transient provider as ordinary recovery or all-actor-owned rows");
    check(managed.args[0]==0x95460bfdb3907738ull&&managed.args[1]==0xefe7506b&&managed.args[2]==0,"intent always prepares genuine Mandy source, never streamed Lucia scene outfit");
    managed.descriptor(0xd7c0cdffefe7506bull);assets.poll(0);assets.poll(100);check(assets.poll(200)==CompositionAssetState::Ready&&assets.held(),"intent source keeps stable original descriptor and managed/native ownership");
    check(assets.begin(request,250)==CompositionAssetState::Ready&&managed.calls==1,"strict controller adopts the already held provider without second acquisition");
    check(assets.release(300)&&!assets.held()&&managed.disposals==1&&managed.unpins==1,"intent provider drains once with native disposal before Task unpin");
}
void managed_provider_port_lookup_test(){
    ManagedAssetHarness managed;CaptureHarness capture;
    auto assets=std::make_shared<CompositionCatalogueAssets>(&managed.api,managed.native,managed.reader(),[](){return 0x30000ull;});
    auto request=plan();request.mandy_identity=true;request.before.persona=0xd058819f;request.before.model=0x6b13b6b43f959856ull;
    check(assets->begin(request,0)==CompositionAssetState::Pending&&!assets->source_descriptor().low,"production asset class does not expose an unfinished Task as provider authority");
    managed.descriptor(0xd7c0cdffefe7506bull);
    assets->poll(0);assets->poll(100);
    check(assets->poll(200)==CompositionAssetState::Ready&&assets->held(),"production provider requires deferred stable Task payload plus native readiness");
    check(assets->source_descriptor().low==0xd7c0cdffefe7506bull&&assets->source_descriptor().high==0xff030404,"ready production provider exposes exact descriptor while its native lease remains held");
    auto functions=capture.functions();
    functions.source_lookup=[](std::uint64_t low,std::uint32_t high,std::uint32_t key,std::uint32_t state,void* output){
        check(low==0xd7c0cdffefe7506bull&&high==0xff030404,"port receives descriptor from the production polled asset object");
        *static_cast<CaptureHarness::Row*>(output)={key,state,state,1000,0x918bb8a2,0};return 0;};
    CompositionPort port(&capture.api,capture.native,functions,123,assets);
    auto part=port.planner_lookup()(10,100);
    check(part&&part->source_provenance&&part->context==0x918bb8a2,"actual asset poll to port lookup preserves provider membership and full source row");
    check(assets->begin(request,250)==CompositionAssetState::Ready&&managed.calls==1,"controller adoption does not reset or reacquire the preflight provider");
    check(assets->release(300)&&!assets->source_descriptor().low&&!assets->held()&&managed.disposals==1,"provider authority disappears only after exact-once native disposal and Task cleanup");
    part=port.planner_lookup()(10,100);check(part&&!part->source_provenance,"later metadata-only lookup cannot reuse released production authority");
}
struct Assets final:CompositionAssets {
    bool ready{},refused{},uncertain{},holding{},release_allowed{true};unsigned begins{},polls{},releases{};std::function<bool()> release_order;
    CompositionAssetState begin(const CompositionPlan&,std::uint64_t)override{++begins;holding=true;return uncertain?CompositionAssetState::Uncertain:refused?CompositionAssetState::Refused:ready?CompositionAssetState::Ready:CompositionAssetState::Pending;}
    CompositionAssetState poll(std::uint64_t)override{++polls;return uncertain?CompositionAssetState::Uncertain:refused?CompositionAssetState::Refused:ready?CompositionAssetState::Ready:CompositionAssetState::Pending;}
    bool release(std::uint64_t)override{if(!release_allowed)return false;if(release_order&&!release_order())throw std::runtime_error("Provider released before recipe");if(holding){++releases;holding=false;}return true;}
    bool held()const override{return holding;}
};
void source_provider_tests(){
    {
        Backend h;auto assets=std::make_shared<Assets>();assets->ready=true;assets->release_allowed=false;
        auto hooks=h.port();hooks.assets=assets;unsigned with_provider{},after_provider{};
        hooks.observe_after_release=[&](){
            check(h.releases==1&&h.mutations==1,"physical observer never precedes caller lease release");
            if(assets->held())++with_provider;else ++after_provider;
            auto physical=h.current;for(auto& part:physical.parts)part.registered=false;return std::optional{physical};
        };
        CompositionController controller(hooks);check(controller.begin(plan(),0),"owned post-release provider fixture begins");pump(controller,1800);
        check(controller.active()&&!controller.states_verified()&&controller.lease_held()&&with_provider>=2&&!after_provider,
            "matching owned observations cannot skip source-provider cleanup");
        assets->release_allowed=true;for(std::uint64_t now=1900;now<3500&&controller.active();now+=100)controller.advance(now);
        check(controller.states_verified()&&!controller.lease_held()&&assets->releases==1&&after_provider>=2,
            "source provider drains once before independent exact post-provider observations establish success");
    }
    Backend h;auto assets=std::make_shared<Assets>();auto backend=h.port();backend.assets=assets;CompositionController controller(backend);
    check(controller.begin(plan(),0)&&controller.active()&&h.preparations==0&&controller.lease_held(),"source provider is prepared and pinned before whole recipe acquisition");
    controller.advance(35000);check(h.preparations==0&&assets->polls==1,"pending provider never starts the recipe readiness timer");assets->ready=true;controller.advance(35100);check(h.preparations==1&&h.mutations==0,"recipe acquires once only after provider assets are ready");
    assets->release_order=[&](){return h.releases==1;};for(std::uint64_t now=35200;now<37000&&controller.active();now+=100)controller.advance(now);
    check(controller.states_verified()&&!controller.lease_held()&&h.releases==1&&assets->releases==1,"whole recipe readback and caller cleanup precede source-provider release and final verification");
    Backend c;auto draining=std::make_shared<Assets>();draining->release_allowed=false;auto cb=c.port();cb.assets=draining;CompositionController canceled(cb);canceled.begin(plan(),0);canceled.cancel();check(canceled.active()&&canceled.lease_held()&&c.preparations==0&&c.mutations==0,"cancel retains an unresolved provider Task without acquiring or applying a recipe");draining->release_allowed=true;canceled.advance(100);check(!canceled.active()&&!canceled.lease_held()&&draining->releases==1,"later terminal provider drain unblocks canceled operation exactly once");
    Backend e;e.definitions=false;auto a=std::make_shared<Assets>();a->ready=true;auto eb=e.port();eb.assets=a;a->release_order=[&](){return e.releases==1;};CompositionController empty(eb);empty.begin(plan(),0);pump(empty);check(!empty.active()&&e.mutations==0&&e.releases==1&&a->releases==1,"missing recipe definitions release recipe before provider and never enqueue");
    Backend u;auto uncertain=std::make_shared<Assets>();uncertain->uncertain=true;auto ub=u.port();ub.assets=uncertain;CompositionController retained(ub);retained.begin(plan(),0);retained.advance(100);retained.cancel();check(retained.active()&&retained.lease_held()&&!u.preparations&&!uncertain->releases,"uncertain provider acquisition is not retried or blindly released");
}
void provider_metadata_does_not_skip_full_recipe_readiness(){
    Backend h;h.ready=false;auto assets=std::make_shared<Assets>();assets->ready=true;auto hooks=h.port();hooks.assets=assets;
    hooks.ready=[&](OutfitDescriptor descriptor){check(descriptor.high==0xff0f0002,"constructed recipe still requests all stage0F readiness bits");return h.ready;};
    CompositionController controller(hooks);check(controller.begin(plan(),0),"metadata-ready provider can begin independent whole-recipe preparation");
    pump(controller,2000);check(controller.active()&&controller.lease_held()&&h.preparations==1&&h.mutations==0,"provider metadata readiness never counts as constructed recipe renderer readiness");
    h.ready=true;for(std::uint64_t now=2100;now<4000&&controller.active();now+=100)controller.advance(now);
    check(controller.states_verified()&&!controller.lease_held()&&h.mutations==1&&h.releases==1&&assets->releases==1,"full recipe readiness definitions protected selection and cleanup still precede success");
}
void streaming_capture_tests(){
    Backend h;unsigned full=0,bindings=0,ready_checks=0;auto assets=std::make_shared<Assets>();auto hooks=h.port();
    hooks.assets=assets;hooks.capture=[&](){++full;return std::optional{h.current};};hooks.identity=[&](){++bindings;auto bound=h.current;bound.parts.clear();return std::optional{bound};};
    hooks.ready=[&](OutfitDescriptor){++ready_checks;return h.ready;};
    CompositionController controller(hooks);check(controller.begin(plan(),0)&&full==1,"streaming begins with one exact full source capture");
    for(std::uint64_t now=0;now<1000;now+=10)controller.advance(now);
    check(full==1&&bindings==10&&assets->polls==10,"pending provider polls at100ms without repeated full source walks");
    assets->ready=true;controller.advance(1000);check(h.preparations==1,"ready provider proceeds through guarded acquisition once");
    h.ready=false;const auto before_full=full;for(std::uint64_t now=1100;now<2100;now+=10)controller.advance(now);
    check(full==before_full&&ready_checks==10&&!h.mutations,"pending recipe uses subject binding instead of full capture between readiness checks");
    h.current.parts[0].state^=1;h.ready=true;controller.advance(2100);
    check(!controller.active()&&!h.mutations&&h.releases==1&&assets->releases==1,"same-subject source drift is fully recaptured and refused before enqueue with exact cleanup");
    Backend altered;auto pending=std::make_shared<Assets>();auto a=altered.port();a.assets=pending;a.identity=[&](){auto bound=altered.current;bound.parts.clear();return std::optional{bound};};CompositionController changed(a);changed.begin(plan(),0);altered.current.parts[0].state^=1;pending->ready=true;changed.advance(0);
    check(!changed.active()&&!altered.preparations&&!altered.mutations&&pending->releases==1,"source drift during provider wait refuses before acquiring any recipe lease");
    Backend drift;auto waiting=std::make_shared<Assets>();auto d=drift.port();d.assets=waiting;d.identity=[&](){return std::optional{drift.current};};CompositionController moved(d);moved.begin(plan(),0);drift.current.model^=1;moved.advance(0);
    check(!moved.active()&&!drift.preparations&&!drift.mutations&&waiting->releases==1,"cheap model binding detects subject changes while provider is pending");
}
void rollback_tests(){
    Backend h;bool ack=false,restoring=false,refuse_restore=false;auto hooks=h.port();
    hooks.replace=[&](Entity,OutfitDescriptor){++h.mutations;if(restoring)h.apply();else h.current.parts={unknown,replacement};return GarmentSubmission::Accepted;};
    hooks.attached=[&](Entity,OutfitDescriptor){return ack;};
    hooks.abandon_attached=[&](OutfitDescriptor){++h.releases;return GarmentSubmission::Accepted;};
    hooks.restore_before=[&](const CompositionPlan& restore){++h.preparations;if(refuse_restore)return CompositionPrepared{};h.pending=restore;restoring=true;return CompositionPrepared{GarmentSubmission::Accepted,{0x12345678,0xff0f0002}};};
    CompositionController controller(hooks);check(controller.begin(plan(),0),"partial-filter fixture begins");pump(controller,6000);
    check(controller.active()&&controller.lease_held()&&!h.releases&&h.mutations==1,"readback timeout alone never releases or repeats an incompatible request");
    ack=true;for(std::uint64_t now=6100;now<8000&&controller.active();now+=100)controller.advance(now);
    check(!controller.active()&&!controller.lease_held()&&controller.rollback_verified()&&!controller.states_verified()&&h.releases==2&&h.mutations==2&&same_parts(h.current.parts,subject().parts),"stable independent attachment drains failed request then restores exact prior head hair and clothing");
    check(controller.actor_acknowledged()&&!controller.recovery_pending(),"successful exact rollback clears recovery authority without claiming requested garment success");
    h.current=subject();ack=true;restoring=false;refuse_restore=true;CompositionController pending(hooks);pending.begin(plan(),10000);
    for(std::uint64_t now=10000;now<17000&&pending.active();now+=100)pending.advance(now);
    check(!pending.active()&&!pending.lease_held()&&pending.recovery_pending(),"temporarily refused rollback acquisition leaves menu unblocked with exact Reset authority");
    refuse_restore=false;check(pending.recover(18000),"explicit Reset retries only exact host-owned prior appearance");for(std::uint64_t now=18000;now<21000&&pending.active();now+=100)pending.advance(now);
    check(pending.rollback_verified()&&!pending.recovery_pending()&&same_parts(h.current.parts,subject().parts),"explicit Reset restores missing protected identity after partial filtering");
    Backend uncertain;auto unsafe=uncertain.port();unsafe.replace=[&](Entity,OutfitDescriptor){++uncertain.mutations;uncertain.current.parts={unknown};return GarmentSubmission::Accepted;};unsafe.attached=[](Entity,OutfitDescriptor){return true;};unsafe.abandon_attached=[&](OutfitDescriptor){++uncertain.releases;return GarmentSubmission::Uncertain;};unsafe.restore_before=[](const CompositionPlan&){return CompositionPrepared{};};
    CompositionController retained(unsafe);retained.begin(plan(),0);pump(retained,10000);pump(retained,12000);
    check(retained.active()&&retained.lease_held()&&uncertain.releases==1&&uncertain.mutations==1,"uncertain acknowledged cleanup is never repeated or followed by another mutation");
}
void retained_observation_backoff(){
    Backend h;auto hooks=h.port();unsigned captures=0,attachments=0;bool attached=false;
    hooks.capture=[&](){++captures;return std::optional{h.current};};
    hooks.replace=[&](Entity,OutfitDescriptor){if(++h.mutations>1)h.apply();return GarmentSubmission::Accepted;};
    hooks.attached=[&](Entity,OutfitDescriptor){++attachments;return attached;};
    hooks.abandon_attached=[&](OutfitDescriptor){++h.releases;return GarmentSubmission::Accepted;};
    hooks.restore_before=[&](const CompositionPlan& restore){++h.preparations;h.pending=restore;return CompositionPrepared{GarmentSubmission::Accepted,{0x12345678,0xff0f0002}};};
    CompositionController c(hooks);check(c.begin(plan(),0),"retained observation fixture begins");
    for(std::uint64_t now=0;now<=8000;now+=100)c.advance(now);
    check(c.active()&&c.lease_held()&&c.stage()=="cleanup-unresolved"&&c.observation_interval_ms()==1000,"unchanged post-deadline ownership reaches bounded one-second polling");
    const auto before=captures,acks=attachments;
    for(std::uint64_t now=8010;now<=13000;now+=10)c.advance(now);
    check(captures-before<=5&&attachments-acks<=5&&h.mutations==1&&h.releases==0,"retained ownership avoids per-tick full captures while never resending or releasing");
    h.current.parts.back().state^=1;const auto before_change=captures;std::uint64_t progressed=13010;
    for(;progressed<=14000;progressed+=10){c.advance(progressed);if(captures>before_change)break;}
    check(c.observation_interval_ms()==100,"fresh actor appearance progress resets observation backoff");
    const auto before_cancel=captures;c.cancel();c.advance(progressed+1);
    check(captures==before_cancel+1&&c.active()&&c.lease_held()&&h.mutations==1,"explicit cancellation permits an immediate new observation without a repeated replacement");
    attached=true;
    for(std::uint64_t now=progressed+100;now<progressed+4000&&c.active();now+=100)c.advance(now);
    check(!c.active()&&c.rollback_verified()&&!c.lease_held()&&h.releases==2&&h.mutations==2,"independent attachment progress still cleans and restores exact retained baseline");
    check(c.observation_interval_ms()==100,"completed recovery returns to normal observation cadence");
}
struct Memory {
    std::map<std::uint64_t,unsigned char> bytes;unsigned reads{},count_reads{};bool stale{};
    inline static constexpr std::uint64_t ped=0x400000,component=0x300800;
    template<class T>void put(std::uint64_t address,const T& value){const auto* p=reinterpret_cast<const unsigned char*>(&value);for(std::size_t i=0;i<sizeof(value);++i)bytes[address+i]=p[i];}
    void zero(std::uint64_t address,std::size_t n){for(std::size_t i=0;i<n;++i)bytes[address+i]=0;}
    Memory(){put(ped+0x9c,std::uint32_t{0x60001});put(0x100020,std::uint32_t{8});put(0x100028,std::uint64_t{0x200000});put(0x100030,std::uint64_t{0x210000});put(0x20001e,std::uint16_t{2});put(0x210070,std::uint64_t{0x300000});put(0x210078,std::uint64_t{0x400});put(component+0x160,std::uint32_t{3});put(component+0x168,std::uint64_t{0x500000});
        for(std::uint32_t i=0;i<3;++i){zero(0x500000+i*40,40);put(0x500000+i*40,std::uint64_t{0x600000+i*256});put(0x500008+i*40,std::uint64_t{0x700000+i*256});zero(0x600000+i*256,128);zero(0x700000+i*256,16);put(0x600050+i*256,std::uint32_t{10+i});put(0x60003c+i*256,std::uint32_t{100+i});put(0x600054+i*256,std::uint32_t{1000+i});put(0x700000+i*256,std::uint32_t{10+i});put(0x700008+i*256,std::uint32_t{100+i});}}
    bool read(std::uint64_t address,void* out,std::size_t size){++reads;auto* p=static_cast<unsigned char*>(out);for(std::size_t i=0;i<size;++i){const auto at=bytes.find(address+i);if(at==bytes.end())return false;p[i]=at->second;}if(address==component+0x160&&++count_reads>1&&stale)p[0]^=1;return true;}
};
void snapshots(){
    using namespace pm::appearance;Memory m;SelectionReadProfile profile{0x100000,0x1000,true,0x20,0x28,0x30};SelectionSnapshot out;std::string why;auto reader=[&](auto address,auto target,auto n){return m.read(address,target,n);};
    check(capture_selection(reader,profile,Memory::ped,out,why)&&out.parts.size()==3&&out.parts[2].key==12&&out.parts[2].category==1002,"stable read-only snapshot ties selected keys/states to resolved categories");
    profile.qualified=false;const auto before=m.reads;check(!capture_selection(reader,profile,Memory::ped,out,why)&&m.reads==before,"unqualified profile performs no process reads");profile.qualified=true;
    m.stale=true;m.count_reads=0;check(!capture_selection(reader,profile,Memory::ped,out,why)&&out.parts.empty(),"changing count invalidates snapshot without partial output");m.stale=false;m.count_reads=0;
    m.put(0x600050,std::uint32_t{999});check(!capture_selection(reader,profile,Memory::ped,out,why),"selected object cannot inherit unrelated resolved identity");
}
void session_and_catalog(){
    CompositionPart body{0xc4a50ff5,0x44e21c90,0x560bfb65,0x3a30a5f3,CompositionKind::BodyDetail,true};
    auto registered=[&](std::uint32_t key,std::uint32_t state)->std::optional<CompositionPart>{if(key==body.key&&state==body.state)return body;return lookup()(key,state);};
    CompositionSession session;CompositionPlan clear;std::string why;auto current=subject();
    check(session.clear(current,registered,body,clear,why)&&clear.body_change&&clear.body_change->add&&valid_composition_plan(clear),"Clear creates one complete clothing-free source recipe plus qualified native body detail");
    auto actual=clear.before;actual.parts.clear();for(const auto& row:clear.rows)actual.parts.push_back(*registered(row.key,row.selected_state));
    session.completed(clear,actual,true);check(session.has_baseline()&&session.addon_parts()==1,"only confirmed addon-introduced body detail is owned by session");
    CompositionPlan reset;check(session.restore(actual,registered,true,{},reset,why)&&reset.body_change&&!reset.body_change->add&&valid_composition_plan(reset),"Reset restores captured clothes and permits only exact addon body removal");
    auto restored=reset.before;restored.parts.clear();for(const auto& row:reset.rows)restored.parts.push_back(*registered(row.key,row.selected_state));session.completed(reset,restored,true);
    check(session.addon_parts()==0&&composition_matches(restored,reset),"Reset clears addon-only token after confirmed complete result");
    CompositionSession preexisting;current.parts.push_back(body);check(preexisting.clear(current,registered,body,clear,why)&&!clear.body_change,"pre-existing native body detail is preserved without gaining addon ownership");
    actual=clear.before;actual.parts.clear();for(const auto& row:clear.rows)actual.parts.push_back(*registered(row.key,row.selected_state));preexisting.completed(clear,actual,true);
    check(preexisting.restore(actual,registered,true,{},reset,why)&&!reset.body_change&&std::any_of(reset.rows.begin(),reset.rows.end(),[&](const auto& row){return row.key==body.key;}),"Reset never strips pre-existing body anatomy");
    CompositionSession alternate_session;auto alternate_current=subject();auto alternate=body;alternate.key=0x11112222;alternate.context=0;alternate_current.parts.push_back(alternate);
    auto alternate_lookup=[&](std::uint32_t key,std::uint32_t state)->std::optional<CompositionPart>{if(key==alternate.key&&state==alternate.state)return alternate;return registered(key,state);};
    check(alternate_session.clear(alternate_current,alternate_lookup,body,clear,why)&&!clear.body_change&&std::none_of(clear.rows.begin(),clear.rows.end(),[&](const auto& row){return row.key==body.key;}),"Clear retains an existing registered anatomical variant without adding a competing body part");
    CompositionSession scene;scene.scene(subject(),"scene-bound-token");check(!scene.restore(subject(),registered,false,"wrong",reset,why),"Scene restoration requires exact captured token");
    check(scene.restore(subject(),registered,false,"scene-bound-token",reset,why),"current-process captured Scene wardrobe can be restored");
    GarmentCatalog catalog;auto positive=[](std::uint32_t key,std::uint32_t state){return key>=1000&&key<1200&&state==1?1002u:0u;};
    for(unsigned page=0;page<4;++page){WardrobeReply reply;reply.ok=true;reply.categories={{"0x000003ea","Synthetic jackets",WardrobeKind::Clothing}};for(unsigned i=0;i<50;++i){WardrobeItem item;item.id="full-"+std::to_string(page*50+i);item.category="0x000003ea";item.key=1000+page*50+i;item.state=1;item.body=WardrobeBodyTag::Male;reply.items.push_back(item);}catalog.ingest(reply,WardrobeSource::FullCompatibleCatalog,WardrobeOperation::Catalog,positive,true,WardrobeBodyTag::Female);check(reply.items.front().compatible&&reply.items.front().body==WardrobeBodyTag::Male,"registered cross-model garments qualify without rewriting native body metadata");}
    WardrobeRequest request;request.source=WardrobeSource::FullCompatibleCatalog;request.selections={{"0x000003ea","full-170",true}};std::vector<CompositionChoice> choices;
    check(catalog.composition_choices(request,positive,choices,why)&&choices[0].key==1170,"dynamic registered catalogue applies entries beyond old64-item whitelist");
    WardrobeReply owned;owned.items.push_back({"unmapped-inventory","inventory:jackets","Unmapped",WardrobeBodyTag::Any,true,true,true,false,1001,1,false});catalog.ingest(owned,WardrobeSource::Owned,WardrobeOperation::Catalog,positive,true);
    check(!owned.items[0].compatible,"owned inventory IDs remain browse-only without a measured runtime link");
    request.source=WardrobeSource::Owned;request.selections={{"0x000003ea","full-170",true}};check(!catalog.composition_choices(request,positive,choices,why),"full catalogue rows cannot masquerade as verified Owned inventory links");
    WardrobeReply candidate;WardrobeItem experimental;experimental.id="saved-guid:catalog:1";experimental.category="inventory:jackets";experimental.label="Saved item / catalog variant";experimental.ownership_known=experimental.owned=true;experimental.key=1001;experimental.state=1;experimental.runtime_catalog_candidate=true;candidate.items.push_back(experimental);
    catalog.ingest(candidate,WardrobeSource::Owned,WardrobeOperation::Catalog,positive,true);check(!candidate.items[0].compatible&&!candidate.items[0].runtime_catalog_candidate,"same-key Owned candidate requires explicit experimental opt-in");
    candidate.items[0]=experimental;catalog.ingest(candidate,WardrobeSource::Owned,WardrobeOperation::Catalog,positive,true,WardrobeBodyTag::Unknown,true);check(!candidate.items[0].compatible&&!candidate.items[0].runtime_mapping_verified,"experimental opt-in does not manufacture an exact Owned runtime mapping");
    request.selections={{"0x000003ea",experimental.id,true}};check(!catalog.composition_choices(request,positive,choices,why),"same-key Owned candidate remains unavailable without the actual native mapping");
    candidate.items[0]=experimental;candidate.items[0].runtime_mapping_verified=true;catalog.ingest(candidate,WardrobeSource::Owned,WardrobeOperation::Catalog,positive,true,WardrobeBodyTag::Unknown,true);check(catalog.composition_choices(request,positive,choices,why)&&choices[0].key==1001,"exact measured Owned mapping can use the complete composition path");
    candidate.items[0]=experimental;candidate.items[0].id="unowned-candidate";candidate.items[0].owned=false;catalog.ingest(candidate,WardrobeSource::Owned,WardrobeOperation::Catalog,positive,true,WardrobeBodyTag::Unknown,true);check(!candidate.items[0].compatible,"catalog candidate cannot manufacture saved-item ownership");
    candidate.items[0]=experimental;candidate.items[0].id="unknown-kind-candidate";candidate.items[0].key=1;catalog.ingest(candidate,WardrobeSource::Owned,WardrobeOperation::Catalog,positive,true,WardrobeBodyTag::Unknown,true);check(!candidate.items[0].compatible,"candidate projection cannot promote unknown or identity keys");

}
}
void repeated_readiness_tests(){
    CaptureHarness h;auto f=h.functions();f.profile_epoch=[](){return CaptureHarness::active->generation;};CompositionPort port(&h.api,h.native,f,123);
    auto backend=port.backend();
    for(unsigned i=0;i<1000;++i)check(backend.qualified(),"readiness still checks current host, registry and epoch");
    check(h.source_checks==1&&h.capability_checks==1,"1000 controller readiness polls reuse static proof once");
    ++h.generation;check(backend.qualified()&&h.source_checks==2,"controller readiness immediately invalidates on profile generation");
    h.blocked=true;check(!backend.qualified(),"controller readiness cannot cache away live blocking");h.blocked=false;
    h.source_refused=true;const auto before=h.source_checks;
    check(backend.release({1,2})==GarmentSubmission::Refused&&h.source_checks==before+1,"mutation release still bypasses successful readiness cache and proves fresh");
}
int main(){try{passive_qualification_tests();repeated_readiness_tests();idle_observation_tests();stronger_idle_source_observation_tests();actual_owned_definition_observation_tests();actual_canonical_player_capture_tests();genuine_target_source_and_recovery_tests();explicit_entity_capture_tests();targeted_selected_capture_tests();exact_provider_lookup_tests();port_batch_tests();qualification_timing_refusals();restoration_order();planning();lifecycle();post_release_owned_observation_tests();managed_source_tests();managed_intent_source_provider_test();managed_provider_port_lookup_test();source_provider_tests();provider_metadata_does_not_skip_full_recipe_readiness();streaming_capture_tests();rollback_tests();retained_observation_backoff();snapshots();session_and_catalog();std::cout<<checks<<" original composition checks passed\n";return 0;}catch(const std::exception& error){std::cerr<<"FAIL: "<<error.what()<<'\n';return 1;}}
