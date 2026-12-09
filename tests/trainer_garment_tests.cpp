#include "../src/trainer/garment_controller.hpp"
#include "../src/trainer/garment_catalog.hpp"
#include "../src/trainer/body_detail.hpp"
#include "../src/trainer/native_subject_profile.hpp"
#include <cstring>
#include <iostream>
#include <map>
#include <stdexcept>

namespace {
int checks{};void check(bool value,const char* message){++checks;if(!value)throw std::runtime_error(message);}
struct Event{std::string kind;std::uint64_t value;};
struct Harness;Harness* running{};
struct Harness:mandy::NativePort{
    struct Pair{std::uint32_t key,state,category;};
    inline static constexpr std::array<Pair,11> policy_rows{{{0xf7b47268,0x0ca9532a,0x917311a8},{0x2bef8f94,0x44e21c90,0xd7c6badd},{0x4c8626cc,0x44e21c90,0x7fe84e9e},{0x9a933fc0,0x44e21c90,0xe42fa6f7},{0xdc09f658,0x1e2f0834,0xd7c6badd},{0x00f906ae,0x44e21c90,0x3f50f104},{0xbcb9eef9,0x44e21c90,0x284f1925},{0x7ed8f429,0x9ed83011,0x70d4be6a},{0xaf27cfab,0x44e21c90,0x4e347dc1},{0x12510f45,0x44e21c90,0x7b420f92},{0xe043fc8f,0x44e21c90,0x768bc00a}}};
    mandy::HostApi api{};mandy::Entity ped{0x123456789abcdef0ull,0xfedcba9876543210ull};
    std::uint64_t type{0x210000},base_type{0x220000};std::uint32_t persona{0xd058819f},outfit{};
    std::uint64_t actual_model{0x6b13b6b43f959856ull},provider_model{0x95460bfdb3907738ull};std::uint32_t provider_selector{0xefe7506b},provider_name{0xd7c0cdff};bool male_policy{};
    std::uint32_t synthetic_prepare_entry{},child_flags{0xff030401};
    bool blocked{},exists{true},qualified{true},pending_child{},delay_submission{},throw_submission{},refuse_submission{},replace_identity{},replace_clothes{},reset_provider{},release_throws{},lie_policy{};
    std::map<std::uint64_t,unsigned char> memory;std::map<std::uint64_t,std::uint64_t> pins;std::map<std::uint32_t,std::uint32_t> selected;
    std::vector<Event> events;std::vector<std::uint64_t> objects;std::vector<std::vector<std::uint64_t>> script_args;unsigned merges{},removes{};
    std::uint32_t queued_key{},queued_state{};bool queued_remove{};unsigned player_reads{};
    Harness(){
        running=this;api.size=sizeof(api);api.major=1;api.minor=7;api.game_build=[](){return mandy::kAppearanceBuild;};api.is_blocked=[](){return running->blocked?1:0;};
        api.script_function_call=[](std::uint32_t program,std::uint32_t entry,const std::uint64_t* args,std::uint32_t argc,std::uint64_t* out,std::uint32_t retc){check(program==mandy::kAppearanceProgram&&retc==1,"fixed garment program/return ABI");return running->script(entry,args,argc,out);};
        api.script_object_pin=[](std::uint64_t object,std::uint64_t* pin){*pin=object+0x800000;running->pins[*pin]=object;running->events.push_back({"pin",object});return 0;};
        api.script_object_unpin=[](std::uint64_t pin){const auto found=running->pins.find(pin);check(found!=running->pins.end(),"garment strong pin released once");running->events.push_back({"unpin",found->second});running->pins.erase(found);return 0;};
        put(type+0x18,std::uint32_t{0x2e391c0b});put(type+0x1c,std::uint32_t{0xf80});put(type+0x20,base_type);put(type+0x34,std::uint32_t{0x8000002f});put(type+0x70,std::uint32_t{0x04030020});put(base_type+0x18,std::uint32_t{0x478e07d0});put(base_type+0x1c,std::uint32_t{0x8000002e});
        for(auto key:mandy::SelectivePreview::kIdentityKits)selected[key]=mandy::SelectivePreview::kState;
    }
    template<class T>void put(std::uint64_t address,T value){const auto* data=reinterpret_cast<const unsigned char*>(&value);for(std::size_t i=0;i<sizeof(value);++i)memory[address+i]=data[i];}
    bool read(std::uint64_t address,void* output,std::size_t size){auto* data=static_cast<unsigned char*>(output);for(std::size_t i=0;i<size;++i){auto found=memory.find(address+i);if(found==memory.end())return false;data[i]=found->second;}return true;}
    mandy::MemoryReader reader(){return [this](auto address,auto output,auto size){return read(address,output,size);};}
    std::uint32_t policy(std::uint32_t key,std::uint32_t state)const{if(male_policy){if(key==0x7d49e472&&state==0x339ebdba)return 0x2a7a13a4;if(key==0x5f119040&&state==0x1e2f0834)return 0xd7c6badd;if(key==0x683e9b0a&&state==0x44e21c90)return 0x917311a8;if(key==0xafec22c6&&state==0x44e21c90)return 0xb7174333;if(key==0xf454bfe1&&state==0x6d3254dc)return 0x284f1925;}for(const auto& pair:policy_rows)if(pair.key==key&&pair.state==state)return pair.category;return lie_policy?1u:0u;}
    void apply_queued(){if(queued_remove)selected.erase(queued_key);else{if(replace_identity)selected.clear();if(replace_clothes)for(const auto& row:policy_rows)selected.erase(row.key);const auto category=policy(queued_key,queued_state);for(const auto& row:policy_rows)if(row.category==category)selected.erase(row.key);selected[queued_key]=queued_state;}events.push_back({"selected",queued_key});}
    mandy::GarmentBackend backend(){return {
        [this](){return qualified;},[this](auto key,auto state){return policy(key,state);},
        [this](mandy::Entity target,mandy::OutfitDescriptor desc){check(target.lo==ped.lo&&target.hi==ped.hi,"garment backend receives full target Entity16");check(desc.high==child_flags,"garment owner/qualified context flags exact");++merges;queued_key=static_cast<std::uint32_t>(desc.low);queued_state=static_cast<std::uint32_t>(desc.low>>32);queued_remove=false;events.push_back({"merge",queued_key});if(refuse_submission)return mandy::GarmentSubmission::Refused;if(!delay_submission)apply_queued();if(throw_submission)throw std::runtime_error("uncertain engine transport");return delay_submission?mandy::GarmentSubmission::Uncertain:mandy::GarmentSubmission::Accepted;},
        [this](mandy::Entity target,std::uint32_t key,std::uint32_t state){check(target.lo==ped.lo&&target.hi==ped.hi&&selected[key]==state,"remove only exact selected policy pair");++removes;queued_key=key;queued_state=state;queued_remove=true;events.push_back({"remove",key});if(refuse_submission)return mandy::GarmentSubmission::Refused;if(!delay_submission)apply_queued();if(throw_submission)throw std::runtime_error("uncertain remove transport");return delay_submission?mandy::GarmentSubmission::Uncertain:mandy::GarmentSubmission::Accepted;}
    };}
    int script(std::uint32_t entry,const std::uint64_t* args,std::uint32_t count,std::uint64_t* out){
        const bool provider=entry==mandy::kAppearanceEntry;const bool custom=synthetic_prepare_entry&&entry==synthetic_prepare_entry;check(provider||entry==mandy::kSelectiveEntry||custom,"only fixed fixture garment wrappers used");
        if(provider)check(count==3&&args[0]==provider_model&&args[1]==provider_selector&&!args[2],"subject-bound exact provider args");
        else if(custom)check(count==7&&args[0]==ped.lo&&args[1]==ped.hi&&policy(static_cast<std::uint32_t>(args[2]),static_cast<std::uint32_t>(args[3]))&&!args[4]&&!args[5]&&!args[6],"synthetic ped-aware wrapper preserves two full entity cells");
        else check(count==5&&!args[0]&&policy(static_cast<std::uint32_t>(args[1]),static_cast<std::uint32_t>(args[2]))&&args[3]==(child_flags==0xff0f0401?1u:0u)&&!args[4],"known component child typed ABI and stage mask");
        const auto object=0x400000ull+0x100ull*(objects.size()+1);objects.push_back(object);script_args.emplace_back(args,args+count);put(object,type);put(object+0x12,std::uint8_t{provider||!pending_child?std::uint8_t{5}:std::uint8_t{3}});
        put(object+0x28,provider?(static_cast<std::uint64_t>(provider_name)<<32)|provider_selector:custom?(args[3]<<32)|args[2]:(args[2]<<32)|args[1]);put(object+0x30,std::uint32_t{provider?0xff030404u:child_flags});*out=object;events.push_back({provider?"provider":"child",object});return 0;
    }
    bool available(std::string_view)const override{return true;}bool available_hash(std::uint64_t)const override{return true;}
    mandy::Slots call(std::string_view name,std::initializer_list<std::uint64_t>)override{mandy::Slots result{};if(name=="GET_PLAYER_INDEX"||name=="VI_GET_PLAYER_CHARACTER_HASH"||name=="PLAYER_PED_ID")++player_reads;if(name=="VI_GET_PLAYER_CHARACTER_HASH")result[0]=persona;if(name=="PLAYER_PED_ID")std::memcpy(result.data(),&ped,sizeof(ped));if(name=="DOES_ENTITY_EXIST"||name=="IS_ENTITY_A_PED")result[0]=exists;if(name=="_GET_PERSCHAR_OUTFIT")result[0]=outfit;if(name=="GET_ENTITY_MODEL")result[0]=actual_model;return result;}
    mandy::Slots call_hash(std::uint64_t hash,std::span<const std::uint64_t> args)override{
        mandy::Slots result{};
        if(hash==mandy::kOutfitReadyNative){check(args.size()==2,"garment readiness packed2");result[0]=1;}
        else if(hash==mandy::kOutfitReleaseNative){check(args.size()==2,"garment release packed2");events.push_back({"release",args[0]});if(release_throws)throw std::runtime_error("uncertain void release");if(reset_provider&&args[0]==0xd7c0cdffefe7506bull)selected.clear();}
        else if(hash==mandy::kSelectedKitStateNative){check(args.size()==3&&args[0]==ped.lo&&args[1]==ped.hi,"garment readback full Entity16");result[0]=selected[static_cast<std::uint32_t>(args[2])];events.push_back({"readback",args[2]});}
        return result;
    }
};
using mandy::GarmentAction;using mandy::GarmentChange;using mandy::GarmentController;
const GarmentChange shorts{0xf7b47268,0x0ca9532a,GarmentAction::Merge},shoes{0x2bef8f94,0x44e21c90,GarmentAction::Merge},watch{0x4c8626cc,0x44e21c90,GarmentAction::Merge},lucia_shoes{0xdc09f658,0x1e2f0834,GarmentAction::Merge};
void pump(GarmentController& controller,std::uint64_t start=0,std::uint64_t end=20000){for(auto now=start;controller.active()&&now<=end;now+=100)controller.advance(now);}
std::size_t event(const Harness& harness,const std::string& kind,std::uint64_t key){for(std::size_t i=0;i<harness.events.size();++i)if(harness.events[i].kind==kind&&harness.events[i].value==key)return i;return harness.events.size();}
void qualification_tests(){
    Harness harness;GarmentController controller(&harness.api,harness,harness.reader(),harness.backend());
    harness.qualified=false;check(!controller.begin(harness.type,0,{shorts})&&harness.objects.empty(),"unqualified garment candidate never calls scripts");harness.qualified=true;
    check(!controller.begin(harness.type,0,{{0x12345678,1,GarmentAction::Merge}})&&harness.objects.empty(),"unmapped inventory hash never becomes clothing");
    check(!controller.begin(harness.type,0,{shoes,lucia_shoes})&&harness.objects.empty(),"two shoe choices cannot coexist in one merge plan");
    harness.lie_policy=true;check(!controller.begin(harness.type,0,{{mandy::SelectivePreview::kIdentityKits.front(),0x44e21c90,GarmentAction::Remove}})&&harness.objects.empty(),"protected Mandy identity survives a lying policy callback");harness.lie_policy=false;
    harness.selected.erase(mandy::SelectivePreview::kIdentityKits.front());check(!controller.begin(harness.type,0,{shorts})&&harness.objects.empty(),"incomplete Mandy identity refuses clothing mutations");
}
void successful_lifetime_tests(){
    Harness harness;GarmentController controller(&harness.api,harness,harness.reader(),harness.backend());check(controller.begin(harness.type,0,{shorts,watch},true),"known preview starts");pump(controller);
    check(!controller.active()&&controller.states_verified()&&controller.identity_preserved()&&controller.confirmed_changes()==2,"final simultaneous garment and all26 identity states survive provider release");
    check(harness.merges==2&&harness.removes==0&&harness.pins.empty(),"known merge requests execute once with no retained pins");
    const auto child_release=event(harness,"release",(std::uint64_t(shorts.state)<<32)|shorts.key);check(child_release>event(harness,"merge",shorts.key)&&child_release<event(harness,"release",0xd7c0cdffefe7506bull),"child released after merge readback and before provider");
    unsigned readbacks{};for(auto i=event(harness,"merge",shorts.key);i<child_release;++i)if(harness.events[i].kind=="readback"&&harness.events[i].value==shorts.key)++readbacks;check(readbacks>=2,"child lease remains held through two actual selected-state reads");
    check(event(harness,"unpin",harness.objects[1])>child_release,"child strong pin released after descriptor disposal");
    const auto provider_release=event(harness,"release",0xd7c0cdffefe7506bull);check(provider_release>event(harness,"unpin",harness.objects.back()),"provider released after final child cleanup");
}
void removal_and_skip_tests(){
    Harness harness;harness.selected[shorts.key]=shorts.state;GarmentController controller(&harness.api,harness,harness.reader(),harness.backend());
    check(controller.begin(harness.type,0,{shorts}),"already-selected known garment plan starts");pump(controller);check(controller.states_verified()&&harness.merges==0&&controller.skipped_changes()==1,"already-selected garment causes no redundant merge");
    GarmentChange remove=shorts;remove.action=GarmentAction::Remove;check(controller.begin(harness.type,30000,{remove}),"known selected removal starts");pump(controller,30000,40000);check(controller.states_verified()&&harness.removes==1&&harness.selected[shorts.key]==0,"targeted known removal confirms absence and preserves identity");
    harness.selected[shorts.key]=0xdeadbeef;check(controller.begin(harness.type,50000,{remove}),"known key with unknown active state prepares only");pump(controller,50000,60000);check(!controller.states_verified()&&harness.removes==1,"unknown active clothing state is not removed");
}
void pending_cancel_tests(){
    Harness harness;harness.pending_child=true;GarmentController controller(&harness.api,harness,harness.reader(),harness.backend());controller.begin(harness.type,0,{shorts});
    const auto stage=controller.stage();check(!controller.begin(harness.type,1,{watch})&&controller.stage()==stage&&harness.objects.size()==1,"repeated begin preserves active stage and provider ownership");
    pump(controller,0,300);check(harness.objects.size()==2,"pending garment child is created once");controller.cancel(400);check(controller.active()&&harness.pins.size()==2&&harness.merges==0,"pending cancel retains child/provider without fake cancellation");
    harness.put(harness.objects.back()+0x12,std::uint8_t{5});pump(controller,500,2000);check(!controller.active()&&harness.pins.empty()&&harness.merges==0,"late successful preparation drains child then provider without apply");
    const auto child=(std::uint64_t(shorts.state)<<32)|shorts.key;check(event(harness,"release",child)<event(harness,"release",0xd7c0cdffefe7506bull),"pending cancel resource cleanup is child first");
}
void uncertain_submission_tests(){
    Harness harness;harness.delay_submission=true;GarmentController controller(&harness.api,harness,harness.reader(),harness.backend());controller.begin(harness.type,0,{shorts});pump(controller,0,6000);
    check(controller.active()&&controller.lease_held()&&harness.pins.size()==2&&harness.merges==1,"unconfirmed accepted/uncertain queue retains resources after deadline without retry");
    controller.cancel(6100);check(harness.merges==1&&harness.pins.size()==2,"cancel does not release a still-unconfirmed queued garment");harness.apply_queued();pump(controller,6200,8000);
    check(!controller.active()&&!controller.states_verified()&&harness.pins.empty()&&harness.merges==1,"late queued readback permits once-only cleanup without rollback claim");
    Harness thrown;thrown.throw_submission=true;GarmentController exception(&thrown.api,thrown,thrown.reader(),thrown.backend());exception.begin(thrown.type,0,{shorts});pump(exception);check(exception.states_verified()&&thrown.merges==1,"exception after actual queue uses readback rather than blind release or reexecution");
}
void coexistence_and_cleanup_tests(){
    Harness replacement;replacement.replace_clothes=true;GarmentController historical(&replacement.api,replacement,replacement.reader(),replacement.backend());historical.begin(replacement.type,0,{shorts,watch});pump(historical);
    check(!historical.states_verified()&&historical.completed_steps()==2&&historical.confirmed_changes()==1,"historical per-item successes cannot hide lost earlier garments");
    Harness identity;identity.replace_identity=true;GarmentController corrupted(&identity.api,identity,identity.reader(),identity.backend());corrupted.begin(identity.type,0,{shorts});pump(corrupted);check(!corrupted.states_verified()&&!corrupted.identity_preserved(),"garment operation cannot claim success after Mandy identity is reset");
    Harness released;released.reset_provider=true;GarmentController post(&released.api,released,released.reader(),released.backend());post.begin(released.type,0,{shorts});pump(post);check(!post.states_verified(),"provider-release state loss is detected by post-release checks");
    Harness unclear;unclear.release_throws=true;GarmentController retained(&unclear.api,unclear,unclear.reader(),unclear.backend());retained.begin(unclear.type,0,{shorts});pump(retained,0,2000);
    const auto child=(std::uint64_t(shorts.state)<<32)|shorts.key;const auto releases=std::count_if(unclear.events.begin(),unclear.events.end(),[&](const Event& value){return value.kind=="release"&&value.value==child;});check(retained.active()&&unclear.pins.size()==2&&releases==1,"uncertain void release is not repeated and both pins remain owned");
}
void catalog_and_plan_tests(){
    using namespace mandy;Harness harness;GarmentCatalog catalog;WardrobeReply scene;scene.ok=true;scene.status=WardrobeStatus::Available;scene.scene_snapshot_id="current-process-scene";scene.categories={{"unclassified","Unclassified",WardrobeKind::Unknown}};
    for(const auto& pair:GarmentCatalog::original_scene){WardrobeItem item;item.id="scene-"+std::to_string(pair.key);item.category="unclassified";item.label="Captured runtime leaf";item.scene=true;item.key=pair.key;item.state=pair.state;scene.items.push_back(item);harness.selected[pair.key]=pair.state;}
    auto policy=[&](auto key,auto state){return harness.policy(key,state);};catalog.ingest(scene,WardrobeSource::Scene,WardrobeOperation::SceneSnapshot,policy,true);
    check(scene.caps.restore_scene&&scene.caps.clear_known&&std::all_of(scene.items.begin(),scene.items.end(),[](const auto& item){return item.compatible;}),"host-positive scene mappings qualify only captured recognised garments");
    WardrobeRequest request;request.operation=WardrobeOperation::ClearKnown;std::vector<GarmentChange> plan;std::string why;auto selected=[&](auto key){return harness.selected[key];};
    check(catalog.plan(request,policy,selected,plan,why)&&plan.size()==4&&std::all_of(plan.begin(),plan.end(),[](const auto& change){return change.action==GarmentAction::Remove;}),"Clear plans current recognised4 only, not identity or inventory deletion");
    harness.selected[0xe043fc8f]=0x44e21c90;harness.selected[kBodyDetailKey]=kBodyDetailState;
    check(catalog.plan(request,policy,selected,plan,why)&&plan.size()==5&&std::any_of(plan.begin(),plan.end(),[](const auto& change){return change.key==0xe043fc8f&&change.action==GarmentAction::Remove;})&&std::none_of(plan.begin(),plan.end(),[](const auto& change){return change.key==kBodyDetailKey;}),"Clear includes the verified coverage layer while preserving separate body detail");
    harness.selected.clear();harness.selected[shorts.key]=shorts.state;request.operation=WardrobeOperation::RestoreScene;request.scene_snapshot_id="current-process-scene";
    check(catalog.plan(request,policy,selected,plan,why)&&plan.size()==5,"Restore removes known extra clothing and merges exactly4 captured originals");request.scene_snapshot_id="different-token";check(!catalog.plan(request,policy,selected,plan,why),"unmatched scene token cannot restore");
    WardrobeReply owned;owned.ok=true;owned.status=WardrobeStatus::Available;owned.categories={{"inventory:shoes","Shoes",WardrobeKind::Clothing}};WardrobeItem item;item.id="inventory:unmapped";item.category="inventory:shoes";item.ownership_known=item.owned=true;owned.items={item};catalog.ingest(owned,WardrobeSource::Owned,WardrobeOperation::Catalog,policy,true);check(!owned.caps.apply&&!owned.items[0].compatible,"unmapped inventory hash remains unavailable for gameplay");
    item.id="inventory:proven";item.key=lucia_shoes.key;item.state=lucia_shoes.state;item.runtime_mapping_verified=true;owned.items={item};catalog.ingest(owned,WardrobeSource::Owned,WardrobeOperation::Catalog,policy,true);check(owned.caps.apply&&owned.items[0].compatible,"explicit positive Owned runtime mapping can qualify under current host policy");
}
void body_detail_tests(){
    using namespace mandy;check(body_detail_policy(kBodyDetailKey,kBodyDetailState)==kBodyDetailCategory&&!body_detail_policy(kBodyDetailKey,1)&&!body_detail_policy(shorts.key,shorts.state),"body detail policy never becomes general clothing");
    check(body_detail_target_allowed(0xd058819f,0x6b13b6b43f959856ull)&&body_detail_target_allowed(0xd058819f,0x95460bfdb3907738ull)&&!body_detail_target_allowed(0x072b3ff4,0x6b13b6b43f959856ull),"body detail only allows logical Lucia with measured female models");
    Harness harness;harness.lie_policy=true;std::uint64_t model=0x1234;auto backend=harness.backend();backend.policy=body_detail_policy;backend.qualified=[&](){return harness.qualified&&body_detail_target_allowed(harness.persona,model);};GarmentController body(&harness.api,harness,harness.reader(),backend);
    const GarmentChange on{kBodyDetailKey,kBodyDetailState,GarmentAction::Merge};check(!body.begin(harness.type,0,{on})&&harness.objects.empty(),"wrong body model prevents body-detail preparation");model=0x6b13b6b43f959856ull;
    check(body.begin(harness.type,100,{on}),"measured body-detail candidate uses separate controller");pump(body,100,20000);check(body.states_verified()&&harness.selected[kBodyDetailKey]==kBodyDetailState,"body-detail On requires actual selected-state and identity readback");
    check(std::none_of(GarmentCatalog::known.begin(),GarmentCatalog::known.end(),[](const auto& pair){return pair.key==kBodyDetailKey;}),"recognised clothing Clear can never enumerate body detail");
    auto off=on;off.action=GarmentAction::Remove;check(body.begin(harness.type,30000,{off}),"body-detail Off starts targeted separate removal");pump(body,30000,40000);check(body.states_verified()&&harness.selected[kBodyDetailKey]==0,"body-detail Off confirms absence while preserving every identity selection");
}
void prepared_mapping_generation_tests(){
    using namespace mandy;GarmentCatalog catalog;
    WardrobeReply reply;reply.ok=true;reply.status=WardrobeStatus::Available;reply.catalog_id="prepared-one";
    reply.categories={{"0x00000033","Invented tops",WardrobeKind::Clothing}};
    WardrobeItem item;item.id="prepared-coat";item.category="0x00000033";item.label="Invented coat";item.key=1;item.state=2;item.body=WardrobeBodyTag::Female;item.application_mapped=true;reply.items={item};
    auto policy=[](auto key,auto state){return key==1&&state==2?0x33u:0u;};
    catalog.ingest(reply,WardrobeSource::FullCompatibleCatalog,WardrobeOperation::Catalog,policy,true,WardrobeBodyTag::Unknown);
    check(!reply.items[0].compatible&&!reply.caps.apply,"static definition never substitutes for a qualified actual actor body");
    reply.items={item};catalog.ingest(reply,WardrobeSource::FullCompatibleCatalog,WardrobeOperation::Catalog,policy,true,WardrobeBodyTag::Male);
    check(!reply.items[0].compatible&&!reply.caps.apply,"exact definition pair for another body cannot become usable through its label");
    reply.items={item};catalog.ingest(reply,WardrobeSource::FullCompatibleCatalog,WardrobeOperation::Catalog,policy,true,WardrobeBodyTag::Female);
    check(reply.items[0].compatible&&reply.caps.apply,"proved definition and exact runtime pair for this body qualify together");
    WardrobeRequest request;request.source=WardrobeSource::FullCompatibleCatalog;request.selections={{item.category,item.id,true}};std::vector<CompositionChoice> choices;std::string why;
    check(catalog.composition_choices(request,policy,choices,why,false,WardrobeBodyTag::Female),"current generation resolves exact item into one appearance choice");
    check(!catalog.composition_choices(request,policy,choices,why,false,WardrobeBodyTag::Male),"actor body is revalidated at dispatch rather than reusing earlier female qualification");
    reply.catalog_id="prepared-two";reply.items.clear();catalog.ingest(reply,WardrobeSource::FullCompatibleCatalog,WardrobeOperation::Catalog,policy,true,WardrobeBodyTag::Female);
    check(!reply.caps.apply&&!catalog.composition_choices(request,policy,choices,why,false,WardrobeBodyTag::Female),"new index generation removes stale per-source capability and item authority");
    item.category="0x00000034";reply.items={item};catalog.ingest(reply,WardrobeSource::FullCompatibleCatalog,WardrobeOperation::Catalog,policy,true,WardrobeBodyTag::Female);
    check(!reply.items[0].compatible&&!reply.caps.apply,"mismatched prepared slot is rejected rather than silently reclassified");
    item.category="0x00000033";item.ownership_known=item.owned=item.runtime_catalog_candidate=true;item.runtime_mapping_verified=false;reply.items={item};
    catalog.ingest(reply,WardrobeSource::Owned,WardrobeOperation::Catalog,policy,true,WardrobeBodyTag::Female,true);
    check(!reply.items[0].compatible&&!reply.caps.apply,"experimental same-key saved inventory candidates do not prove an owned appearance mapping");

    GarmentCatalog preparable;reply.catalog_id="preparation-only";reply.items={item};auto absent=[](auto,auto){return 0u;};
    preparable.ingest(reply,WardrobeSource::FullCompatibleCatalog,WardrobeOperation::Catalog,absent,true,WardrobeBodyTag::Female,false,false);
    check(!reply.items[0].preparation_available&&!reply.items[0].compatible,"static item alone cannot unlock an unqualified resource preparation channel");
    reply.items={item};preparable.ingest(reply,WardrobeSource::FullCompatibleCatalog,WardrobeOperation::Catalog,absent,true,WardrobeBodyTag::Female,false,true);
    check(reply.items[0].preparation_available&&!reply.items[0].compatible,"qualified exact-source preparation is distinct from a ready runtime garment");
    check(preparable.composition_choices(request,absent,choices,why,true,WardrobeBodyTag::Female)&&choices.size()==1&&choices[0].key==1&&choices[0].state==2,"preflight can freeze only the exact proven definition pair while its resource is unloaded");
    check(!preparable.composition_choices(request,absent,choices,why,false,WardrobeBodyTag::Female),"actual composition remains blocked until the pair registers after preparation");
    check(preparable.composition_choices(request,policy,choices,why,false,WardrobeBodyTag::Female),"strict post-preparation check observes the exact newly registered category before composition");
    auto mismatch=[](auto,auto){return 0x34u;};check(!preparable.composition_choices(request,mismatch,choices,why,true,WardrobeBodyTag::Female),"preparation cannot excuse a positively mismatched runtime category");
}
void bulk_passive_binding_tests(){
    using namespace mandy;GarmentCatalog catalog;WardrobeReply prepared;prepared.ok=true;prepared.status=WardrobeStatus::Available;prepared.catalog_id="complete-private-generation";prepared.categories={{"0x00000033","Invented tops",WardrobeKind::Clothing}};
    WardrobeItem item;item.id="prepared-coat";item.category="0x00000033";item.label="Invented coat";item.key=1;item.state=2;item.body=WardrobeBodyTag::Female;item.application_mapped=true;item.compatible=item.binding_available=true;prepared.items={item};prepared.total_items=1;
    check(catalog.ingest_prepared(prepared,WardrobeSource::FullCompatibleCatalog,false,WardrobeBodyTag::Unknown),"bulk static rows ingest before a player exists without executing any pair scan");
    check(!prepared.items[0].compatible&&!prepared.items[0].binding_available&&!catalog.capabilities(WardrobeSource::FullCompatibleCatalog,true).apply,"JSON-ready booleans cannot qualify gameplay or a passive binding channel");
    check(catalog.qualify_prepared_scope(WardrobeSource::FullCompatibleCatalog,true,WardrobeBodyTag::Female,11)&&!catalog.qualify_prepared_scope(WardrobeSource::FullCompatibleCatalog,true,WardrobeBodyTag::Female,11),"qualified actor scope is cached rather than rescanning all definitions every tick");
    WardrobeRequest request;request.source=WardrobeSource::FullCompatibleCatalog;request.selections={{item.category,item.id,true}};std::vector<CompositionChoice> choices;std::string why;unsigned reads{};
    auto absent=[&](auto,auto){++reads;return 0u;};check(!catalog.composition_choices(request,absent,choices,why,false,WardrobeBodyTag::Female)&&reads==1,"selected unloaded pair is checked once and refuses without a resource request");
    check(!catalog.composition_choices(request,absent,choices,why,true,WardrobeBodyTag::Female),"binding eligibility cannot masquerade as qualified asset preparation");
    auto exact=[&](auto key,auto state){++reads;return key==1&&state==2?0x33u:0u;};check(catalog.composition_choices(request,exact,choices,why,false,WardrobeBodyTag::Female)&&choices.size()==1&&choices[0].key==1&&choices[0].state==2,"positive exact registered key/state/slot resolves only the selected garment before composition");
    auto wrong=[](auto,auto){return 0x34u;};check(!catalog.composition_choices(request,wrong,choices,why,false,WardrobeBodyTag::Female),"a mismatched current slot is rejected rather than rewriting prepared metadata");
    catalog.qualify_prepared_scope(WardrobeSource::FullCompatibleCatalog,true,WardrobeBodyTag::Male,12);check(!catalog.composition_choices(request,exact,choices,why,false,WardrobeBodyTag::Male),"new actor cannot reuse a previous body's binding eligibility");
}
void generic_subject_tests(){
    using namespace mandy;Harness harness;const auto profile=jason_subject_profile(true);harness.persona=profile.persona;harness.actual_model=profile.model;harness.provider_model=profile.provider_model;harness.provider_selector=profile.provider_selector;harness.provider_name=profile.provider_model_name;harness.male_policy=true;harness.selected.clear();for(const auto& part:profile.protected_parts)harness.selected[part.key]=part.state;
    auto backend=harness.backend();backend.subject=[profile](){return profile;};GarmentController controller(&harness.api,harness,harness.reader(),backend);
    check(!controller.begin(harness.type,0,{shorts})&&harness.objects.empty(),"female garment cannot enter a male subject's managed-pair profile");
    harness.actual_model=0x1234;check(!controller.begin(harness.type,0,{{0xafec22c6,0x44e21c90,GarmentAction::Merge}})&&harness.objects.empty(),"logical Jason alone cannot bypass actual model guard");harness.actual_model=profile.model;
    check(controller.begin(harness.type,0,{{0xafec22c6,0x44e21c90,GarmentAction::Merge}}),"qualified actual Jason uses own provider and protected snapshot");pump(controller);
    check(controller.states_verified()&&harness.script_args.front()[0]==profile.provider_model&&harness.script_args.front()[1]==profile.provider_selector,"male provider descriptor is validated against AE2449EF rather than Mandy prefix");
    harness.selected.erase(profile.protected_parts.front().key);check(!controller.begin(harness.type,30000,{{0x7d49e472,0x339ebdba,GarmentAction::Merge}}),"male native part requires actual primary body markers");
}
void prepare_spec_tests(){
    using namespace mandy;auto make_spec=[](Entity target,const GarmentChange& change){GarmentPrepareSpec spec;spec.wrapper={kAppearanceBuild,kAppearanceProgram,0x20000,7,true,true};spec.arguments={target.lo,target.hi,change.key,change.state,0,0,0};spec.entity_cell=0;spec.key_cell=2;spec.state_cell=3;spec.flags_mask=0xff00ffff;spec.allowed_contexts={1,3,7,15};return spec;};
    Harness harness;harness.synthetic_prepare_entry=0x20000;harness.child_flags=0xff010401;auto backend=harness.backend();backend.prepare=make_spec;GarmentController controller(&harness.api,harness,harness.reader(),backend);controller.begin(harness.type,0,{shorts});pump(controller);check(controller.states_verified()&&harness.script_args[1][0]==harness.ped.lo&&harness.script_args[1][1]==harness.ped.hi,"qualified per-part prepare supports full Entity16 and measured non3 context");
    Harness truncated;auto invalid=truncated.backend();invalid.prepare=[&](Entity target,const GarmentChange& change){auto spec=make_spec(target,change);spec.arguments[1]=0;return spec;};GarmentController refused(&truncated.api,truncated,truncated.reader(),invalid);refused.begin(truncated.type,0,{shorts});pump(refused);check(!refused.states_verified()&&truncated.objects.size()==1&&truncated.merges==0&&truncated.pins.empty(),"truncated ped-aware entity is refused before child call and provider drains");
    Harness context;context.synthetic_prepare_entry=0x20000;context.child_flags=0xff020401;auto restricted=context.backend();restricted.prepare=make_spec;GarmentController flags(&context.api,context,context.reader(),restricted);flags.begin(context.type,0,{shorts});pump(flags);check(!flags.states_verified()&&context.merges==0,"unqualified descriptor context is never passed to host apply");
    Harness empty;auto guarded=empty.backend();guarded.preflight=[](OutfitDescriptor){return std::string("prepared body request empty");};GarmentController preflight(&empty.api,empty,empty.reader(),guarded);preflight.begin(empty.type,0,{shorts});pump(preflight);check(!preflight.active()&&!preflight.states_verified()&&empty.merges==0&&empty.pins.empty(),"empty ready request refuses before enqueue and drains child/provider pins");
    Harness fullmask;fullmask.child_flags=0xff0f0401;auto staged=fullmask.backend();staged.prepare=[](Entity,const GarmentChange& change){GarmentPrepareSpec spec;spec.wrapper={kAppearanceBuild,kAppearanceProgram,kSelectiveEntry,5,true,true};spec.arguments={0,change.key,change.state,1,0};spec.key_cell=1;spec.state_cell=2;spec.descriptor_flags=0xff0f0401;return spec;};GarmentController allstages(&fullmask.api,fullmask,fullmask.reader(),staged);allstages.begin(fullmask.type,0,{shorts});pump(allstages);check(allstages.states_verified()&&fullmask.script_args[1][3]==1,"reviewed existing wrapper true requests all stages and exact F descriptor");
}
void direct_preparation_tests(){
    using namespace mandy;
    auto direct=[](Harness& h,GarmentBackend& backend){
        h.child_flags=0xff0f0401;
        backend.prepare_direct=[&h](Entity target,const GarmentChange& change){check(target.lo==h.ped.lo&&target.hi==h.ped.hi,"direct preparation preserves Entity16");h.events.push_back({"direct-acquire",change.key});return GarmentDirectPreparation{GarmentSubmission::Accepted,{(std::uint64_t(change.state)<<32)|change.key,0xff0f0401}};};
    };
    Harness h;auto backend=h.backend();direct(h,backend);GarmentController good(&h.api,h,h.reader(),backend);check(good.begin(h.type,0,{shorts}),"direct lease candidate starts provider");pump(good);
    const auto low=(std::uint64_t(shorts.state)<<32)|shorts.key;
    check(good.states_verified()&&h.objects.size()==1&&h.pins.empty()&&h.merges==1,"direct child uses one provider Task and no child Task/pin");
    check(std::count_if(h.events.begin(),h.events.end(),[&](const Event& e){return e.kind=="release"&&e.value==low;})==1,"direct lease released exactly once");
    check(event(h,"release",low)>event(h,"merge",shorts.key)&&event(h,"release",low)<event(h,"release",0xd7c0cdffefe7506bull),"direct child readback precedes release and provider is released last");
    Harness empty;auto guarded=empty.backend();direct(empty,guarded);guarded.preflight=[](OutfitDescriptor){return std::string("no matching resolved definition");};GarmentController refused(&empty.api,empty,empty.reader(),guarded);refused.begin(empty.type,0,{shorts});pump(refused);
    check(!refused.active()&&!refused.states_verified()&&empty.merges==0&&empty.objects.size()==1&&empty.pins.empty(),"empty direct definition refuses before enqueue and releases child/provider");
    Harness cancel;auto cancellable=cancel.backend();direct(cancel,cancellable);GarmentController stopped(&cancel.api,cancel,cancel.reader(),cancellable);stopped.begin(cancel.type,0,{shorts});for(std::uint64_t now=0;now<2000&&stopped.stage()!="waiting-garment-assets";now+=100)stopped.advance(now);stopped.cancel(2100);pump(stopped,2100,4000);
    check(!stopped.active()&&cancel.merges==0&&cancel.pins.empty()&&event(cancel,"release",low)<event(cancel,"release",0xd7c0cdffefe7506bull),"canceling a direct lease before enqueue performs terminal once-only cleanup");
    Harness nolease;auto denied=nolease.backend();denied.prepare_direct=[](Entity,const GarmentChange&){return GarmentDirectPreparation{};};GarmentController no(&nolease.api,nolease,nolease.reader(),denied);no.begin(nolease.type,0,{shorts});pump(no);
    check(!no.active()&&nolease.merges==0&&event(nolease,"release",low)==nolease.events.size(),"refused direct acquisition never releases an unowned descriptor");
    Harness unknown;auto uncertain=unknown.backend();uncertain.prepare_direct=[](Entity,const GarmentChange&){return GarmentDirectPreparation{GarmentSubmission::Uncertain,{}};};GarmentController retained(&unknown.api,unknown,unknown.reader(),uncertain);retained.begin(unknown.type,0,{shorts});pump(retained,0,3000);
    check(retained.active()&&retained.lease_held()&&retained.stage()=="direct-acquisition-unresolved"&&unknown.merges==0&&unknown.pins.size()==1,"uncertain acquisition retains provider without retry or blind release");
    Harness wrong;auto mismatch=wrong.backend();mismatch.prepare_direct=[](Entity,const GarmentChange&){return GarmentDirectPreparation{GarmentSubmission::Accepted,{0x1234,0xff0f0401}};};GarmentController malformed(&wrong.api,wrong,wrong.reader(),mismatch);malformed.begin(wrong.type,0,{shorts});pump(malformed,0,3000);
    check(malformed.active()&&malformed.lease_held()&&wrong.merges==0&&wrong.objects.size()==1,"unexpected acquired descriptor cannot be applied or falsely released");
    Harness recipe;auto recipe_backend=recipe.backend();unsigned releases=0,preparations=0;
    recipe_backend.direct_descriptor_flags=0xff0f0002;
    recipe_backend.prepare_direct=[&](Entity,const GarmentChange&){++preparations;return GarmentDirectPreparation{GarmentSubmission::Accepted,{0x76543210,0xff0f0002}};};
    recipe_backend.direct_descriptor_valid=[](OutfitDescriptor desc,const GarmentChange& change){return desc.low==0x76543210&&desc.high==0xff0f0002&&change.key==shorts.key&&change.state==shorts.state;};
    recipe_backend.release_direct=[&](OutfitDescriptor desc){check(desc.low==0x76543210&&desc.high==0xff0f0002,"tracked recipe release receives source-hash descriptor");++releases;recipe.events.push_back({"recipe-release",desc.low});return GarmentSubmission::Accepted;};
    recipe_backend.merge=[&](Entity,OutfitDescriptor desc){check(desc.low==0x76543210&&desc.high==0xff0f0002,"recipe merge uses owned source ID rather than fabricated leaf descriptor");++recipe.merges;recipe.selected[shorts.key]=shorts.state;return GarmentSubmission::Accepted;};
    recipe_backend.preflight=[](OutfitDescriptor desc){return desc.low==0x76543210?std::string{}:std::string("wrong recipe");};
    GarmentController composed(&recipe.api,recipe,recipe.reader(),recipe_backend);check(composed.begin(recipe.type,0,{shorts}),"qualified Kind2 direct recipe starts");pump(composed);
    check(composed.states_verified()&&preparations==1&&releases==1&&recipe.objects.size()==1&&recipe.pins.empty(),"Kind2 source-hash lease is merged and released once without a child Task");
    check(event(recipe,"recipe-release",0x76543210)<event(recipe,"release",0xd7c0cdffefe7506bull),"tracked recipe releases before source provider");
    Harness no_proof;unsigned unproved_acquisitions=0;auto unbound=no_proof.backend();unbound.direct_descriptor_flags=0xff0f0002;unbound.prepare_direct=[&](Entity,const GarmentChange&){++unproved_acquisitions;return GarmentDirectPreparation{};};
    GarmentController protected_recipe(&no_proof.api,no_proof,no_proof.reader(),unbound);protected_recipe.begin(no_proof.type,0,{shorts});pump(protected_recipe);
    check(!protected_recipe.active()&&!unproved_acquisitions&&no_proof.objects.size()==1&&no_proof.merges==0&&no_proof.pins.empty(),"Kind2 recipe refuses before acquire without owned-descriptor proof and exact release callbacks");
}
void explicit_target_tests(){
    using namespace mandy;Harness npc;const auto profile=jason_subject_profile(true);npc.male_policy=true;npc.actual_model=profile.model;npc.provider_model=profile.provider_model;npc.provider_selector=profile.provider_selector;npc.provider_name=profile.provider_model_name;
    npc.selected.clear();for(const auto& part:profile.protected_parts)npc.selected[part.key]=part.state;
    auto backend=npc.backend();backend.subject=[&](){return profile;};
    GarmentTargetSnapshot actual{npc.ped,profile.model,123,profile.persona,0};backend.target_capture=[&](){return std::optional{actual};};
    GarmentController targeted(&npc.api,npc,npc.reader(),backend);const GarmentChange male_shorts{0x683e9b0a,0x44e21c90,GarmentAction::Merge};
    check(targeted.begin(npc.type,0,{male_shorts}),"explicit existing target prepares without any player identity substitution");pump(targeted);
    check(targeted.states_verified()&&npc.merges==1&&npc.player_reads==0&&npc.pins.empty(),"explicit target actual Entity16 receives mutation/readback and player getters remain unused");
    npc.selected.erase(male_shorts.key);check(targeted.begin(npc.type,30000,{male_shorts}),"new targeted operation captures a new actual binding");actual.process_token++;pump(targeted,30000,40000);
    check(!targeted.states_verified()&&!targeted.active()&&npc.merges==1&&npc.pins.empty(),"target process drift before mutation drains provider without redirecting to player");
    actual.process_token=123;check(targeted.begin(npc.type,50000,{male_shorts}),"selector drift fixture binds actual zero selector");actual.selector++;pump(targeted,50000,60000);
    check(!targeted.states_verified()&&npc.merges==1&&npc.player_reads==0,"explicit target selector drift never fabricates zero or applies to player");
    Harness player;GarmentController unchanged(&player.api,player,player.reader(),player.backend());check(unchanged.begin(player.type,0,{shorts}),"normal player default still starts");pump(unchanged);check(unchanged.states_verified()&&player.player_reads>0,"ordinary default player path remains unchanged without target callback");
}
}
int main(){try{qualification_tests();successful_lifetime_tests();removal_and_skip_tests();pending_cancel_tests();uncertain_submission_tests();coexistence_and_cleanup_tests();catalog_and_plan_tests();body_detail_tests();prepared_mapping_generation_tests();bulk_passive_binding_tests();generic_subject_tests();prepare_spec_tests();direct_preparation_tests();explicit_target_tests();std::cout<<checks<<" garment controller checks passed\n";return 0;}catch(const std::exception& error){std::cerr<<"FAIL: "<<error.what()<<'\n';return 1;}}
