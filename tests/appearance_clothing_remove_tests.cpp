// Original synthetic removal/phase tests. No game code or data.
#include "../src/appearance/clothing_remove.hpp"
#include "../src/trainer/targeted_clothing.hpp"
#include "../src/appearance/persona_snapshot.hpp"
#include <map>
#include <iostream>
#include <stdexcept>
namespace r=pm::appearance::remove_clothing;namespace l=pm::appearance::leaf;
using namespace mandy;
namespace {unsigned checks{};void check(bool good,const char* why){++checks;if(!good)throw std::runtime_error(why);}
struct Removal {
    l::Subject subject{},original{};unsigned calls{},finishes{},reservations{};bool exclusive{},apply=true,damage=false,throw_after=false;
    Removal(){subject.ped=0x20000;subject.model=11;subject.persona=12;subject.selector=13;subject.handle=0x60000;subject.owners=2;subject.count=subject.source_count=3;subject.parts[0]={10,1,100,1};subject.parts[1]={20,2,200,2};subject.parts[2]={30,3,300,0};for(unsigned i=0;i<3;++i){auto p=subject.parts[i];subject.sources[i]={p.key,p.state,p.state,p.category,777,1};}original=subject;}
    r::Backend backend(){l::Backend b{};b.qualified=[](){return true;};b.metadata=[&](auto key,auto state,l::Part& out){for(auto p:original.parts)if(p.key==key&&(p.state==state||(key==20&&state==9))){out=p;out.state=state;return true;}return false;};b.capture=[&](auto,bool sources,l::Subject& out){out=subject;if(sources){out.source_count=out.count;out.sources={};for(std::uint32_t i=0;i<out.count;++i){const auto p=out.parts[i];out.sources[i]={p.key,p.state,p.state,p.category,777,1};}}return true;};b.reserve=[&](const l::Subject&){if(exclusive)return std::uint64_t{};exclusive=true;++reservations;return std::uint64_t{99};};b.finish=[&](auto token,l::Finish kind){check(token==99&&exclusive,"only original shared reservation is finished");++finishes;exclusive=false;return kind==l::Finish::Recovery?0:0;};
        return {b,[&](auto handle,auto key){++calls;check(handle==subject.handle&&key==20,"only actual selected native handle/key is submitted");if(apply){subject.parts[1]=subject.parts[2];--subject.count;if(damage){subject.parts[0]=subject.parts[1];--subject.count;}}if(throw_after)throw std::runtime_error("uncertain native result");return 0;}};
    }
};
void removal_tests(){
    Removal h;r::Bridge b(h.backend());check(b.begin(h.subject.ped,10,1)==3&&b.begin(h.subject.ped,30,3)==3&&!h.calls,"identity and unknown parts cannot become clothing removal targets");
    check(b.begin(h.subject.ped,20,9)==3&&!h.calls,"different registered state on same selected key is refused");
    check(b.begin(h.subject.ped,20,2)==0&&h.calls==1&&b.busy(),"one actual registered clothing target reserves then removes once");
    check(b.finish(false)==5&&h.finishes==0,"accepted native call alone cannot release shared reservation");
    check(b.observe()==0&&b.observe()==1&&b.finish(false)==0&&!b.busy()&&h.finishes==1,"two stable actual target-absent protected snapshots permit exact ownership finish");
    check(b.begin(h.subject.ped,20,2)==8&&h.calls==1&&h.reservations==1,"already absent target acquires no ownership and makes no call");
    Removal pending;pending.apply=false;r::Bridge p(pending.backend());p.begin(pending.subject.ped,20,2);for(unsigned i=0;i<100;++i)check(p.observe()==0,"arbitrarily long pending state is not actual acknowledgment");check(p.finish(false)==5&&pending.calls==1&&!pending.finishes,"no deadline or polling count permits blind reservation release or repeated removal");
    Removal damage;damage.damage=true;r::Bridge d(damage.backend());d.begin(damage.subject.ped,20,2);check(d.observe()==0&&d.observe()==2&&d.finish(false)==5&&d.finish(true)==0,"protected identity mismatch promotes exact before recovery instead of success");
    Removal exception;exception.throw_after=true;r::Bridge e(exception.backend());check(e.begin(exception.subject.ped,20,2)==6&&e.observe()==0&&e.observe()==1&&e.finish(false)==0&&exception.calls==1,"uncertain return is resolved by actual stable acknowledgment without repeating native mutation");
    Removal changed;r::Bridge c(changed.backend());c.begin(changed.subject.ped,20,2);changed.subject.model^=1;check(c.observe()==UINT32_MAX&&c.finish(false)==5&&!changed.finishes,"changed native model cannot acknowledge another subject's removal");
}
struct Phase {
    CompositionSubject subject{{1,2},7,3,4,5,{{10,1,100,0,CompositionKind::Identity,true},{20,2,200,0,CompositionKind::Clothing,true},{21,3,201,0,CompositionKind::Clothing,true}}};
    unsigned removes{},wears{},finishes{},polls{};std::uint32_t removed{};bool ack=true,damaged=false;
    TargetedClothingBackend backend(){return {
        [&](){return std::optional{subject};},[](auto key,auto state)->std::optional<CompositionPart>{if(key==10)return CompositionPart{10,1,100,0,CompositionKind::Identity,true};if(key==20||key==21)return CompositionPart{key,state,key==20?200u:201u,0,CompositionKind::Clothing,true};return {};},
        [&](Entity,auto key,auto){++removes;removed=key;if(ack)std::erase_if(subject.parts,[&](const auto& p){return p.key==key;});return 0;},[&](){++polls;return ack?1u:0u;},[&](bool){++finishes;return 0;},
        [&](Entity,auto key,auto state,auto){++wears;subject.parts.push_back({key,state,key==20?200u:201u,0,CompositionKind::Clothing,true});return true;},[](auto){return WardrobeFlowJobResult{WardrobeFlowJobState::Succeeded,true,"confirmed"};},[](){},[](const auto&,auto){return false;},[](){return WardrobeFlowJobResult{};}};}
};
WardrobeFlowSubject flow_subject(){return {{1,2},4,7,NativeBodyType::Female,"synthetic"};}
void phase_tests(){
    Phase h;TargetedClothingBatch b(h.backend());const std::array changes{WardrobeFlowChange{{20,2,200},WardrobeFlowChangeKind::Remove},WardrobeFlowChange{{21,3,201},WardrobeFlowChangeKind::Remove}};
    check(b.begin(flow_subject(),changes,0),"fresh actual clothing phase begins");b.advance(0);check(h.removes==1&&b.held(),"only one targeted removal may be in flight");b.advance(50);check(!h.polls,"phase read-only polls are bounded to500ms");b.advance(500);check(h.removes==2&&h.finishes==1,"second removal begins only after first acknowledgment and shared ownership cleanup");b.advance(1000);check(b.verified()&&!b.active()&&!b.held()&&h.subject.parts.size()==1,"all garments cleared while actual nonclothing identity remains");
    const std::array restore{WardrobeFlowChange{{20,2,200},WardrobeFlowChangeKind::Merge},WardrobeFlowChange{{21,3,201},WardrobeFlowChangeKind::Merge}};check(b.begin(flow_subject(),restore,1500),"captured exact garment states can begin sequential restoration");b.advance(1500);b.advance(2000);b.advance(2500);check(b.verified()&&h.wears==2&&h.subject.parts.size()==3,"Restore uses individual original states without whole recipe or source context invention");
    Phase waiting;waiting.ack=false;TargetedClothingBatch p(waiting.backend());p.begin(flow_subject(),changes,0);p.advance(0);p.cancel();for(std::uint64_t now=100;now<10000;now+=100)p.advance(now);check(p.active()&&p.held()&&waiting.removes==1&&!waiting.finishes,"cancel while removal is pending never starts another mutation or blindly ends ownership");waiting.ack=true;std::erase_if(waiting.subject.parts,[](const auto& part){return part.key==20;});p.advance(10000);check(!p.active()&&!p.verified()&&!p.held()&&waiting.removes==1,"late actual acknowledgment permits canceled phase to stop before next item");
    Phase protected_target;TargetedClothingBatch denied(protected_target.backend());const std::array bad{WardrobeFlowChange{{10,1,100},WardrobeFlowChangeKind::Remove}};check(!denied.begin(flow_subject(),bad,0)&&!protected_target.removes,"phase cannot promote nonclothing identity into Clear input");
}
void fast_observer_tests(){
    Removal h;auto backend=h.backend();unsigned proofs=0,full=0,fast=0;const auto qualified=backend.subject.qualified;const auto capture=backend.subject.capture;
    backend.subject.qualified=[&](){++proofs;return qualified();};backend.subject.capture=[&](auto ped,bool sources,l::Subject& out){++full;return capture(ped,sources,out);};backend.observe_capture=[&](auto ped,const l::Subject&,l::Subject& out){++fast;return capture(ped,false,out);};
    r::Bridge b(backend);check(b.begin(h.subject.ped,20,2)==0&&proofs&&full,"fast observer still begins with full fresh qualification and metadata/source capture");const auto prior_proofs=proofs,prior_full=full;
    check(b.observe()==0&&b.observe()==1&&fast==2&&proofs==prior_proofs&&full==prior_full,"read-only acknowledgment uses bounded actual snapshots without repeating profile or metadata proofs");
    check(b.finish(false)==0&&proofs>prior_proofs&&full>prior_full,"ownership FINISH restores fresh full qualification and actual Source24/metadata checks");
    Removal changed;auto hooks=changed.backend();hooks.observe_capture=[&](auto ped,const l::Subject&,l::Subject& out){return hooks.subject.capture(ped,false,out);};r::Bridge invalid(hooks);invalid.begin(changed.subject.ped,20,2);invalid.observe();invalid.observe();changed.subject.selector^=1;check(invalid.finish(false)==5&&!changed.finishes,"selector drift after fast acknowledgment refuses fresh final ownership mutation");
}
struct PersonaMemory {
    std::map<std::uint64_t,unsigned char> bytes;unsigned reads{},persona_reads{};bool stale{};
    template<class T>void put(std::uint64_t at,T value){const auto* p=reinterpret_cast<const unsigned char*>(&value);for(std::size_t i=0;i<sizeof(value);++i)bytes[at+i]=p[i];}
    PersonaMemory(){put(0x20009c,std::uint32_t{0x60001});put(0x200020,std::uint64_t{0x210000});put(0x210060,std::uint64_t{0x123456789abcdef0ull});put(0x100020,std::uint32_t{64});put(0x100028,std::uint64_t{0x300000});put(0x100030,std::uint64_t{0x310000});put(0x100038,std::uint64_t{0x400000});put(0x3000e0,std::uint16_t{3});put(0x310300,std::uint64_t{0x500000});put(0x310308,std::uint64_t{128});put(0x5001c8,std::uint32_t{0x400002});put(0x400000,std::uint64_t{0x600000});put(0x400008,std::uint32_t{128});put(0x400028,std::uint64_t{0x610000});put(0x400030,std::uint32_t{0x400000});put(0x610008,std::uint32_t{0x400002});put(0x600150,std::uint64_t{0x700000});put(0x700000,std::uint32_t{77});put(0x700014,std::uint32_t{0});}
    bool read(std::uint64_t at,void* out,std::size_t size){++reads;auto* p=static_cast<unsigned char*>(out);for(std::size_t i=0;i<size;++i){const auto found=bytes.find(at+i);if(found==bytes.end())return false;p[i]=found->second;}if(at==0x700000&&++persona_reads>1&&stale)p[0]^=1;return true;}
};
void persona_snapshot_tests(){
    using namespace pm::appearance;PersonaMemory memory;PersonaReadProfile profile{0x100000,4096,true,0x20,0x28,0x30,0x38};PersonaSnapshot out;std::string why;auto reader=[&](auto at,auto target,auto bytes){return memory.read(at,target,bytes);};
    check(capture_persona(reader,profile,0x200000,out,why)&&out.handle==0x60001&&out.model==0x123456789abcdef0ull&&out.persona==77&&out.selector==0&&out.component==0x600100,"pure read-only persona mirror resolves actual generation-bound model/persona and valid zero selector");
    memory.stale=true;memory.persona_reads=0;check(!capture_persona(reader,profile,0x200000,out,why)&&out.persona==0,"changing actual persona invalidates stable read without a fabricated prior identity");memory.stale=false;
    memory.put(0x610008,std::uint32_t{0x800002});check(!capture_persona(reader,profile,0x200000,out,why),"persona object generation mismatch is rejected");memory.put(0x610008,std::uint32_t{0x400002});
    memory.put(0x3000e0,std::uint16_t{65535});check(!capture_persona(reader,profile,0x200000,out,why),"absent native ECS persona component is rejected");memory.put(0x3000e0,std::uint16_t{3});
    memory.put(0x700000,std::uint32_t{0});check(!capture_persona(reader,profile,0x200000,out,why),"missing actual logical persona is never replaced with the before snapshot's persona");
    const auto before=memory.reads;profile.qualified=false;check(!capture_persona(reader,profile,0x200000,out,why)&&memory.reads==before,"unqualified pure persona profile performs no reads");
}

struct Integrated {
    CompositionSubject actual{{101,102},7,3,4,5,{}};NativeBodyType sex;std::uint32_t body_state;std::vector<CompositionPart> registry;
    bool exclusive{},body_job{},preexisting{};unsigned removal_calls{},wear_calls{},body_adds{},body_removes{},wear_polls{};std::uint64_t now{};CompositionPart wearing;
    std::vector<WardrobeFlowChange> body_changes;std::unique_ptr<r::Bridge> removal;std::unique_ptr<TargetedClothingBatch> batch;std::unique_ptr<WardrobeFlow> flow;
    Integrated(bool male,bool existing):sex(male?NativeBodyType::Male:NativeBodyType::Female),body_state(male?339u:44u),preexisting(existing){
        actual.persona=male?17u:7u;actual.model=male?14u:4u;
        registry={{10,1,100,0,CompositionKind::Identity,true},{11,2,101,0,CompositionKind::Identity,true},{12,3,102,0,CompositionKind::Unknown,true},{30,body_state,300,0,CompositionKind::BodyDetail,true}};
        actual.parts.assign(registry.begin(),registry.begin()+3);
        for(unsigned i=0;i<10;++i){CompositionPart p{100+i,20+i,1000+i,0,CompositionKind::Clothing,true};registry.push_back(p);actual.parts.push_back(p);}
        if(existing)actual.parts.push_back(registry[3]);
        l::Backend subject{};subject.qualified=[](){return true;};subject.metadata=[&](auto key,auto state,l::Part& out){const auto p=metadata(key,state);if(!p)return false;out={p->key,p->state,p->category,static_cast<std::uint32_t>(p->kind)};return true;};
        subject.capture=[&](auto,bool sources,l::Subject& out){out={};out.ped=0x20000;out.model=actual.model;out.handle=0x60000;out.persona=actual.persona;out.selector=actual.selector;out.owners=1;out.count=static_cast<std::uint32_t>(actual.parts.size());if(sources)out.source_count=out.count;for(std::uint32_t i=0;i<out.count;++i){const auto& p=actual.parts[i];out.parts[i]={p.key,p.state,p.category,static_cast<std::uint32_t>(p.kind)};if(sources)out.sources[i]={p.key,p.state,p.state,p.category,777,1};}return true;};
        subject.reserve=[&](const auto&){if(exclusive)return std::uint64_t{};exclusive=true;return std::uint64_t{1};};subject.finish=[&](auto token,l::Finish){check(token==1&&exclusive,"integrated removal releases only its current shared reservation");exclusive=false;return 0;};
        removal=std::make_unique<r::Bridge>(r::Backend{subject,[&](auto handle,auto key){check(handle==0x60000,"integrated removal uses actual native handle");++removal_calls;std::erase_if(actual.parts,[&](const auto& p){return p.key==key;});return 0;}});
        batch=std::make_unique<TargetedClothingBatch>(TargetedClothingBackend{
            [&](){return std::optional{actual};},[&](auto key,auto state){return metadata(key,state);},[&](Entity,auto key,auto state){return removal->begin(0x20000,key,state);},[&](){return removal->observe();},[&](bool recovery){return removal->finish(recovery);},
            [&](Entity,auto key,auto state,auto){if(exclusive)return false;const auto p=metadata(key,state);if(!p||p->kind!=CompositionKind::Clothing)return false;wearing=*p;wear_polls=0;exclusive=true;++wear_calls;return true;},
            [&](auto){if(++wear_polls<2)return WardrobeFlowJobResult{WardrobeFlowJobState::Pending,false,"caller lease retained"};std::erase_if(actual.parts,[&](const auto& p){return p.category==wearing.category;});actual.parts.push_back(wearing);exclusive=false;return WardrobeFlowJobResult{WardrobeFlowJobState::Succeeded,true,"exact single-state wear released"};},[](){},[](const auto&,auto){return false;},[](){return WardrobeFlowJobResult{};}});
        flow=std::make_unique<WardrobeFlow>(WardrobeFlowBackend{
            [&](){WardrobeFlowSnapshot out;out.supported=true;out.subject=flow_subject();out.selector=actual.selector;out.required_parts={{30,body_state,300}};out.complete_clothing_coverage=false;for(const auto& p:actual.parts){WardrobeFlowPart q{p.key,p.state,p.category};if(p.kind==CompositionKind::Clothing)out.clothing.push_back(q);else if(p.kind==CompositionKind::BodyDetail)out.native_parts.push_back(q);else out.identity.push_back(q);}return out;},
            [&](const WardrobeFlowSubject& target,WardrobeFlowPhase phase,const std::vector<WardrobeFlowChange>& changes){body_job=phase==WardrobeFlowPhase::EnableNativeParts||phase==WardrobeFlowPhase::RemoveAddedParts;if(!body_job)return WardrobeFlowStart{batch->begin(target,changes,now),batch->message()};
                check(!exclusive&&std::none_of(actual.parts.begin(),actual.parts.end(),[](const auto& p){return p.kind==CompositionKind::Clothing;}),"body enable/removal starts only after all targeted clothing and leases are clear");body_changes=changes;return WardrobeFlowStart{true,"body queued"};},
            [&](){if(!body_job){batch->advance(now);return WardrobeFlowJobResult{batch->active()?WardrobeFlowJobState::Pending:batch->verified()?WardrobeFlowJobState::Succeeded:WardrobeFlowJobState::Failed,!batch->active()&&!batch->held(),batch->message()};}
                for(const auto& change:body_changes){check(change.part.key==30&&change.part.state==body_state,"actual sex-specific native body state is preserved");std::erase_if(actual.parts,[](const auto& p){return p.key==30;});if(change.kind==WardrobeFlowChangeKind::Merge){actual.parts.push_back(registry[3]);++body_adds;}else ++body_removes;}body_changes.clear();return WardrobeFlowJobResult{WardrobeFlowJobState::Succeeded,true,"native body selected and resources released"};},[&](){if(!body_job)batch->cancel();}});
    }
    std::optional<CompositionPart> metadata(std::uint32_t key,std::uint32_t state){for(const auto& p:registry)if(p.key==key&&p.state==state)return p;return {};}
    WardrobeFlowSubject flow_subject()const{return {actual.ped,actual.model,actual.persona,sex,sex==NativeBodyType::Male?"actual-male-fixture":"actual-female-fixture"};}
    void pump(){for(unsigned i=0;i<300&&flow->active();++i){now+=100;flow->advance(now);}}
};
void integrated_flow_tests(){
    for(bool male:{false,true})for(bool existing:{false,true}){
        Integrated h(male,existing);const auto identity=h.actual.parts[0],hair=h.actual.parts[1],unknown=h.actual.parts[2];
        check(h.flow->clear(h.now),"integrated male/female Clear begins with dynamic actual ten-garment capture");h.pump();
        check(h.flow->verified()&&!h.flow->active()&&!h.exclusive&&h.removal_calls==10&&h.actual.parts.size()==4,"actual registered removal bridge clears all ten categories before native body completion");
        check(h.actual.parts[0].key==identity.key&&h.actual.parts[1].state==hair.state&&h.actual.parts[2].key==unknown.key,"integrated clothing clear preserves head hair and unknown identity");
        check(h.flow->addon_parts()==(existing?0u:1u)&&h.body_adds==(existing?0u:1u),"only an actual addon-introduced native part is recorded as owned");
        check(h.flow->reset(h.now),"integrated male/female captured Reset starts");h.pump();
        check(h.flow->verified()&&!h.flow->active()&&!h.exclusive&&h.wear_calls==10&&h.flow->addon_parts()==0,"captured ten-garment Restore serializes individual wear and caller cleanup without whole Kind2");
        check(h.body_removes==(existing?0u:1u)&&h.actual.parts.size()==(existing?14u:13u),"Reset preserves pre-existing native body but removes only the addon-owned sex-specific part");
    }
    Phase stale;auto hooks=stale.backend();hooks.wear=[](Entity,auto,auto,auto){return true;};TargetedClothingBatch rejected(hooks);
    std::erase_if(stale.subject.parts,[](const auto& p){return p.kind==CompositionKind::Clothing;});const std::array wanted{WardrobeFlowChange{{20,2,200},WardrobeFlowChangeKind::Merge}};
    check(rejected.begin(flow_subject(),wanted,0),"dishonest-success wear fixture begins");rejected.advance(0);rejected.advance(500);check(!rejected.verified()&&!rejected.active(),"backend success alone cannot replace fresh actual requested garment readback");
}

struct JasonResolutionFixture {
    l::Subject subject{};std::vector<l::Part> registry;unsigned proof_calls{},finishes{},disposes{},mutations{};
    bool exclusive{},transition=true,registered=true,source_owned=true;
    JasonResolutionFixture(){
        subject.ped=0x22000;subject.handle=0x860000;subject.model=0xfbf1dae41545b75dull;subject.persona=0x072b3ff4;subject.owners=1;
        registry={{0x1ffa54dc,0x44e21c90,0x378ad10c,1},{0xb9bab173,0x44e21c90,0x3817131d,1},
            {0x25789079,0x44e21c90,0x44925bfd,1},{0x7d49e472,0x6e40ccf6,0x2a7a13a4,3},
            {0x76978833,0x6e40ccf6,0x8c8f5410,0},{99,1,999,0},{0x3266b406,0x44e21c90,0x1d4c528a,2},
            {0x7d49e472,0x339ebdba,0x2a7a13a4,3},{0x76978833,0x44e21c90,0x8c8f5410,0}};
        subject.count=7;std::copy_n(registry.begin(),7,subject.parts.begin());sources();
    }
    void sources(){subject.source_count=subject.count;subject.sources={};bool exposed=false;
        for(unsigned i=0;i<subject.count;++i)exposed|=subject.parts[i].key==0x7d49e472&&subject.parts[i].state==0x339ebdba;
        for(unsigned i=0;i<subject.count;++i){const auto p=subject.parts[i];
        subject.sources[i]={p.key,p.key==0x7d49e472?0x339ebdbau:p.key==0x76978833?0x44e21c90u:p.state,p.state,p.category,
            exposed?0xa9b35519u:0xb2a72a35u,exposed?1u:0u};}}
    void covered(bool value){for(unsigned i=0;i<subject.count;++i){auto& p=subject.parts[i];
        if(p.key==0x7d49e472)p.state=value?0x6e40ccf6:0x339ebdba;
        if(p.key==0x76978833)p.state=value?0x6e40ccf6:0x44e21c90;}sources();}
    bool metadata(auto key,auto state,l::Part& out){for(const auto p:registry)if(p.key==key&&p.state==state){out=p;return true;}return false;}
    std::array<l::Part,5> proof_metadata(const l::Subject& s){std::array<l::Part,5> result{};
        for(unsigned i=0;i<5;++i)for(unsigned j=0;j<s.count;++j)if(s.parts[j].key==l::resolution_keys[i])metadata(s.parts[j].key,s.parts[j].state,result[i]);return result;}
    l::Backend backend(){l::Backend b{};b.qualified=[](){return true;};b.metadata=[&](auto key,auto state,l::Part& out){return metadata(key,state,out);};
        b.capture=[&](auto ped,bool source,l::Subject& out){if(ped!=subject.ped)return false;out=subject;if(!source){out.source_count=0;out.sources={};}return true;};
        b.reserve=[&](const auto&){if(exclusive)return std::uint64_t{};exclusive=true;return std::uint64_t{7};};
        b.finish=[&](auto token,l::Finish){check(token==7&&exclusive,"resolution fixture retains its real reservation");++finishes;exclusive=false;return 0;};
        b.acquire=[](auto){return l::Acquisition{0,0x50000};};b.definition=[](auto,auto,auto){return l::Definition::Exact;};
        b.merge=[&](auto ped,auto){check(ped==subject.ped,"wear uses same actual CPed");++mutations;subject.parts[subject.count++]=registry[6];if(transition)covered(true);else sources();return 0;};
        b.attached=[](auto,auto,auto){return 1u;};b.dispose=[&](auto){++disposes;return 0;};
        b.automatic_resolution=[&](const l::Subject& before,const l::Subject& after){++proof_calls;
            // Model the native adapter's independent fresh metadata/Source24
            // reads; the observed fast snapshot itself carries no source rows.
            auto current=subject;auto a=proof_metadata(before),c=proof_metadata(current);
            if(!registered)c[0].category^=1;if(!source_owned)current.source_count=0;
            if(current.ped!=after.ped||current.handle!=after.handle||current.model!=after.model||current.persona!=after.persona||current.selector!=after.selector)return false;
            return l::measured_resolution(before,current,a,c);};return b;
    }
    r::Backend removal(){auto b=backend();return {b,[&](auto handle,auto key){check(handle==subject.handle&&key==0x3266b406,"only actual requested garment removed");++mutations;
        for(unsigned i=0;i<subject.count;++i)if(subject.parts[i].key==key){for(unsigned j=i+1;j<subject.count;++j)subject.parts[j-1]=subject.parts[j];--subject.count;break;}
        if(transition)covered(false);else sources();return 0;}};}
};
void jason_resolution_host_tests(){
    JasonResolutionFixture f;r::Bridge remove(f.removal());
    check(remove.begin(f.subject.ped,0x3266b406,0x44e21c90)==0,"actual male garment removal begins with captured requested-source receipts");
    check(remove.observe()==0&&remove.observe()==1&&remove.finish(false)==0&&f.finishes==1&&!f.exclusive,
        "both measured automatic body resolutions permit stable removal acknowledgment and final reservation release");
    check(f.proof_calls==3&&f.mutations==1,"only actual mismatches read extra receipts; no body setter is submitted");
    l::Bridge wear(f.backend());l::Descriptor d{};check(wear.prepare(f.subject.ped,0x3266b406,0x44e21c90,d)==0,"male captured pants can prepare after clear");
    const auto low=std::uint64_t(d.state)<<32|d.key;
    check(wear.merge(f.subject.ped,low,d.flags)==0&&wear.verified(low,d.flags)==1&&wear.release(low,d.flags)==0&&f.disposes==1,
        "leaf verified/release accepts only the inverse measured resolution while restoring actual clothing");
    check(f.mutations==2&&f.subject.parts[3].state==0x6e40ccf6,"restored clothing re-covers through engine behavior, not a body mutation");
    JasonResolutionFixture exact;exact.transition=false;r::Bridge unchanged(exact.removal());unchanged.begin(exact.subject.ped,0x3266b406,0x44e21c90);
    check(unchanged.observe()==0&&unchanged.observe()==1&&unchanged.finish(false)==0&&exact.proof_calls==0,"exact protected-state equality never invokes the extra source proof path");
    const std::vector<std::function<void(JasonResolutionFixture&)>> failures={
        [](auto& x){x.subject.model^=1;},[](auto& x){x.subject.persona=0xd058819f;},
        [](auto& x){x.registered=false;},[](auto& x){x.source_owned=false;},
        [](auto& x){x.subject.sources[4].state=0x12345678;},
        [](auto& x){x.subject.sources[3].state=0x12345678;}};
    for(auto alter:failures){JasonResolutionFixture bad;alter(bad);r::Bridge rejected(bad.removal());
        check(rejected.begin(bad.subject.ped,0x3266b406,0x44e21c90)==0,"negative receipt fixture enters an ordinary garment operation");
        check(rejected.observe()==0&&rejected.observe()==2&&rejected.finish(false)==5&&!bad.finishes,
            "wrong model/persona/registration/ownership/requested source cannot relax protected-state acknowledgment");}
    JasonResolutionFixture unknown;r::Bridge blocked(unknown.removal());blocked.begin(unknown.subject.ped,0x3266b406,0x44e21c90);
    unknown.subject.parts[5].state^=1;unknown.sources();
    check(blocked.observe()==0&&blocked.observe()==2&&unknown.proof_calls==0,"unrelated unknown-state changes never reach the measured equivalence callback");
    JasonResolutionFixture invalid;l::Subject before=invalid.subject;invalid.covered(false);auto a=invalid.proof_metadata(before),b=invalid.proof_metadata(invalid.subject);
    auto bad_request=invalid.subject;bad_request.sources[4].state=0x12345678;
    check(!l::measured_resolution(before,bad_request,a,b),"current companion requested state must also be proved, not inferred from its selected state");
    invalid.subject.parts[0].state^=1;invalid.sources();b=invalid.proof_metadata(invalid.subject);
    check(!l::measured_resolution(before,invalid.subject,a,b),"any changed male identity marker refuses paired body resolution");
}

}
int main(){try{removal_tests();phase_tests();fast_observer_tests();persona_snapshot_tests();integrated_flow_tests();jason_resolution_host_tests();std::cout<<checks<<" targeted clothing removal checks passed\n";return 0;}catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<'\n';return 1;}}
