// Original single-leaf clothing transaction policy, independent of whole recipes.
#pragma once
#include "source_provenance.hpp"
#include "transient.hpp"
#include "jason_body_resolution.hpp"
#include <functional>
#include <optional>
#include <span>

namespace pm::appearance::leaf {
using transient::Descriptor;
struct Part {std::uint32_t key{},state{},category{},kind{};bool operator==(const Part&)const=default;};
struct Subject {
    std::uint64_t ped{},model{};std::uint32_t handle{},persona{},selector{},owners{},count{},source_count{};
    std::array<Part,128> parts{};std::array<ProvenanceRow,128> sources{};
};
inline constexpr std::array<std::uint32_t,5> resolution_keys{0x1ffa54dc,0xb9bab173,0x25789079,0x7d49e472,0x76978833};
// The metadata span is fresh registered output, not a label/body classification.
// Source rows must have come from the actual owner-bound capture for this subject.
inline bool resolution_evidence(const Subject& subject,std::span<const Part> metadata,
    std::array<jason_resolution::State,5>& out){
    if(subject.count>128||subject.source_count!=subject.count||metadata.size()!=resolution_keys.size())return false;
    for(std::size_t i=0;i<resolution_keys.size();++i){
        const Part* part=nullptr;const ProvenanceRow* source=nullptr;
        for(std::uint32_t j=0;j<subject.count;++j)if(subject.parts[j].key==resolution_keys[i]){if(part)return false;part=&subject.parts[j];}
        if(!part||metadata[i]!=*part)return false;
        for(std::uint32_t j=0;j<subject.source_count;++j)if(subject.sources[j].key==part->key){if(source)return false;source=&subject.sources[j];}
        if(!source||source->selected_state!=part->state||source->category!=part->category)return false;
        out[i]={part->key,source->state,part->state,part->category,source->context,source->extra,true,true};
    }return true;
}
inline bool measured_resolution(const Subject& before,const Subject& current,
    std::span<const Part> before_metadata,std::span<const Part> current_metadata){
    std::array<jason_resolution::State,5> a{},b{};
    if(!resolution_evidence(before,before_metadata,a)||!resolution_evidence(current,current_metadata,b))return false;
    const jason_resolution::Subject old{before.ped,before.handle,before.model,before.persona,before.selector,a},
        now{current.ped,current.handle,current.model,current.persona,current.selector,b};
    bool changed=false;
    for(unsigned i=3;i<5;++i)if(a[i].selected!=b[i].selected){
        changed=true;if(!jason_resolution::equivalent(old,now,a[i].key))return false;
    }return changed;
}
inline bool protected_parts_equal(const Subject& before,const Subject& current){
    if(before.count>128||current.count>128)return false;
    auto contains=[](const Subject& subject,const Part& part){for(std::uint32_t i=0;i<subject.count;++i)if(subject.parts[i]==part)return true;return false;};
    for(std::uint32_t i=0;i<before.count;++i)if(before.parts[i].kind!=2&&!contains(current,before.parts[i]))return false;
    for(std::uint32_t i=0;i<current.count;++i)if(current.parts[i].kind!=2&&!contains(before,current.parts[i]))return false;
    return true;
}
// The title's own merge removes or re-states conflicting garments (a dress
// drops trousers, a jacket re-tucks a top); it never introduces another one.
inline bool unrelated_clothing_compatible(const Subject& before,const Subject& current,std::uint32_t category){
    if(!category||before.count>128||current.count>128)return false;
    for(std::uint32_t i=0;i<current.count;++i){const auto& part=current.parts[i];
        if(part.kind!=2||part.category==category)continue;
        bool found=false;
        for(std::uint32_t j=0;j<before.count;++j){const auto& old=before.parts[j];found|=old.kind==2&&old.key==part.key&&old.category==part.category;}
        if(!found)return false;
    }return true;
}
inline bool resolution_mismatches_only(const Subject& before,const Subject& current){
    if(before.count>128||current.count>128||before.ped!=current.ped||before.handle!=current.handle||
       before.model!=0xfbf1dae41545b75dull||current.model!=before.model||before.persona!=0x072b3ff4||
       current.persona!=before.persona||before.selector!=current.selector)return false;
    const auto check=[](const Subject& a,const Subject& b){
        for(std::uint32_t i=0;i<a.count;++i){const auto p=a.parts[i];if(p.kind==2)continue;
            const Part* other=nullptr;for(std::uint32_t j=0;j<b.count;++j)if(b.parts[j].key==p.key){if(other)return false;other=&b.parts[j];}
            if(!other||other->category!=p.category||other->kind!=p.kind)return false;
            if(other->state==p.state)continue;
            const auto requested=p.key==0x7d49e472?0x339ebdbau:p.key==0x76978833?0x44e21c90u:0u;
            const auto category=p.key==0x7d49e472?0x2a7a13a4u:p.key==0x76978833?0x8c8f5410u:0u;
            if(!requested||p.category!=category||!((p.state==0x6e40ccf6&&other->state==requested)||
                (other->state==0x6e40ccf6&&p.state==requested)))return false;
        }return true;
    };
    return check(before,current)&&check(current,before);
}
inline bool hair(const Part& p){return p.kind==1&&p.category==0x864b03ae;}
inline bool single_hair(const Subject& s){
    if(s.count>128)return false;
    unsigned count=0;
    for(unsigned i=0;i<s.count;++i)if(hair(s.parts[i]))++count;
    return count==1;
}
inline bool hair_only(const Subject& before,const Subject& after,const Part& target){
    if(!hair(target)||before.count!=after.count||!single_hair(before)||!single_hair(after))return false;
    for(unsigned i=0;i<before.count;++i){
        const auto& wanted=hair(before.parts[i])?target:before.parts[i];
        unsigned matches=0;
        for(unsigned j=0;j<after.count;++j)if(after.parts[j]==wanted)++matches;
        if(matches!=1)return false;
    }
    return true;
}
struct Acquisition {int result{5};std::uintptr_t resource{};};
enum class Definition : std::uint32_t {Pending=0,Exact=1,Empty=2,Invalid=UINT32_MAX};
enum class Finish : std::uint32_t {Canceled=0,Confirmed=1,Recovery=2};
// Native adapters must fingerprint every invoked original function. acquire is
// B46A10(desc,1D,zeroOrigin,NULL): the native Kind1 builder, never a source span.
// definition requires readyF and exactly one128B definition with exact key,
// selected state and positive Clothing category. Empty is a terminal refusal.
// reserve/finish share exclusivity and exact-before recovery with composition.
struct Backend {
    std::function<bool()> qualified;
    std::function<bool(std::uint32_t,std::uint32_t,Part&)> metadata;
    std::function<bool(std::uint64_t,bool,Subject&)> capture;
    std::function<std::uint64_t(const Subject&)> reserve;
    std::function<int(std::uint64_t,Finish)> finish;
    std::function<Acquisition(Descriptor)> acquire;
    std::function<Definition(Descriptor,std::uintptr_t,Part)> definition;
    std::function<int(std::uint64_t,Descriptor)> merge;
    std::function<std::uint32_t(std::uint64_t,Descriptor,std::uintptr_t)> attached;
    std::function<int(Descriptor)> dispose;
    // Optional fresh batch: same per-leaf checks, one base profile guard for
    // this operation. No result/profile is retained across operations.
    std::function<bool(std::span<const Part>,std::span<Part>)> metadata_batch;
    // Optional measured engine resolution, read-only and invoked only after an
    // exact protected-state mismatch. No arbitrary identity equivalence exists.
    std::function<bool(const Subject&,const Subject&)> automatic_resolution;
};
inline bool protected_parts_preserved(const Backend& backend,const Subject& before,const Subject& current){
    if(protected_parts_equal(before,current))return true;
    return resolution_mismatches_only(before,current)&&backend.automatic_resolution&&backend.automatic_resolution(before,current);
}
class Bridge {
public:
    explicit Bridge(Backend backend):api_(std::move(backend)){}
    bool capable()const{return api_.qualified&&api_.metadata&&api_.capture&&api_.reserve&&api_.finish&&api_.acquire&&api_.definition&&api_.merge&&api_.attached&&api_.dispose&&api_.qualified();}
    bool busy()const{return held_||poisoned_||reservation_!=0;}
    int prepare(std::uint64_t ped,std::uint32_t key,std::uint32_t state,Descriptor& out,bool hairstyle=false){
        out={};if(!capable())return 2;if(busy())return 5;
        Part target{};Subject before{};
        if(!api_.metadata(key,state,target)||target.key!=key||target.state!=state||(hairstyle?!hair(target):target.kind!=2)||!target.category)return 3;
        if(!api_.capture(ped,true,before)||!valid_subject(before)||before.ped!=ped)return 4;
        // The normal merge may transiently require one additional actor owner.
        // Retiring an overridden owner is measured by readback, never assumed.
        if(hairstyle&&(!single_hair(before)||(before.persona!=0xd058819f&&before.persona!=0x072b3ff4)))return 3;
        if(before.owners>=24)return 9;
        unsigned protected_parts=0;std::array<Part,128> metadata{};
        // The native capture has already matched every live row to its owned
        // definition. A face may no longer be in the global catalog. For hair
        // require the registered target and exact source rows for everything kept.
        if(!hairstyle&&api_.metadata_batch&&!api_.metadata_batch(std::span<const Part>(before.parts.data(),before.count),std::span<Part>(metadata.data(),before.count)))return 3;
        for(std::uint32_t i=0;i<before.count;++i){const auto& part=before.parts[i];
            if(!hairstyle){
                Part actual{};
                if(api_.metadata_batch)actual=metadata[i];else if(!api_.metadata(part.key,part.state,actual))return 3;
                if(actual!=part)return 3;
            }else if(!part.key||!part.category||!part.state||part.kind>3)return 3;
            if(part.kind!=2)++protected_parts;
            for(std::uint32_t j=0;j<i;++j)if(before.parts[j].key==part.key)return 3;
        }
        if(!protected_parts||before.source_count!=before.count)return 3;
        if(contains(before,target))return 8; // Already selected; no native lease or owner is added.
        // These are actual captured rows. A native Kind1 row with context0 is
        // retained as evidence; context0 is never invented for a new recipe.
        for(std::uint32_t i=0;i<before.count;++i){const auto& part=before.parts[i];unsigned matches=0;
            for(std::uint32_t j=0;j<before.source_count;++j)matches+=before.sources[j].key==part.key&&before.sources[j].selected_state==part.state&&before.sources[j].category==part.category;
            if(matches!=1)return 3;
        }
        confirmed_=false;before_=before;target_=target;desc_={key,state,0xff0f0401};submitted_=false;resource_=0;
        reservation_=api_.reserve(before_);if(!reservation_)return 5;
        // A thrown acquisition has unknown reference-count effects. The caller
        // must latch it rather than repeating or blindly decrementing a lease.
        Acquisition acquired;try{acquired=api_.acquire(desc_);}catch(...){held_=poisoned_=true;return 6;}
        resource_=acquired.resource;
        if(acquired.result&&resource_){held_=poisoned_=true;return 6;}
        if(acquired.result==6){held_=poisoned_=true;return 6;}
        if(acquired.result||!resource_){const auto done=api_.finish(reservation_,Finish::Canceled);if(done){poisoned_=true;return 6;}reset();return acquired.result?acquired.result:5;}
        held_=true;out=desc_;return 0;
    }
    bool owned(std::uint64_t low,std::uint32_t high)const{return held_&&!poisoned_&&desc_.key==static_cast<std::uint32_t>(low)&&desc_.state==static_cast<std::uint32_t>(low>>32)&&desc_.flags==high;}
    Definition definitions(std::uint64_t low,std::uint32_t high){return capable()&&owned(low,high)?api_.definition(desc_,resource_,target_):Definition::Invalid;}
    int merge(std::uint64_t ped,std::uint64_t low,std::uint32_t high){
        if(!capable())return 2;if(!owned(low,high)||submitted_||ped!=before_.ped)return 3;
        Subject current{};if(!api_.capture(ped,false,current)||!same_subject(current,before_)||current.owners>=24||!same_parts(current,before_))return 4;
        if(api_.definition(desc_,resource_,target_)!=Definition::Exact)return 5;
        int result=6;try{result=api_.merge(ped,desc_);}catch(...){}
        if(result==0)submitted_=true;if(result==6){submitted_=true;poisoned_=true;}return result;
    }
    std::uint32_t verified(std::uint64_t low,std::uint32_t high){
        if(!capable())return UINT32_MAX;
        const bool live=owned(low,high)&&submitted_;
        const bool confirmed=confirmed_&&confirmed_desc_.key==static_cast<std::uint32_t>(low)&&confirmed_desc_.state==static_cast<std::uint32_t>(low>>32)&&confirmed_desc_.flags==high;
        if(!live&&!confirmed)return UINT32_MAX;
        const auto& before=live?before_:confirmed_before_;const auto& target_part=live?target_:confirmed_target_;
        Subject current{};if(!api_.capture(before.ped,false,current)||!valid_subject(current)||!same_subject(current,before))return UINT32_MAX;
        if(hair(target_part)){
            // Re-captured actor-owned definitions must match the complete
            // pre-change selection, with exactly the requested hair substituted.
            return hair_only(before,current,target_part)?1u:0u;
        }
        bool target=false;std::array<Part,128> metadata{};
        if(api_.metadata_batch&&!api_.metadata_batch(std::span<const Part>(current.parts.data(),current.count),std::span<Part>(metadata.data(),current.count)))return UINT32_MAX;
        for(std::uint32_t i=0;i<current.count;++i){const auto& part=current.parts[i];Part actual{};
            if(api_.metadata_batch)actual=metadata[i];else if(!api_.metadata(part.key,part.state,actual))return UINT32_MAX;
            if(actual!=part)return UINT32_MAX;
            target|=part==target_part;
        }
        if(!protected_parts_preserved(api_,before,current)||!unrelated_clothing_compatible(before,current,target_part.category))return 0;
        return target?1u:0u;
    }
    std::uint32_t attached(std::uint64_t low,std::uint32_t high){
        return capable()&&owned(low,high)&&submitted_?api_.attached(before_.ped,desc_,resource_):UINT32_MAX;
    }
    int release(std::uint64_t low,std::uint32_t high){
        if(!capable())return 2;if(!owned(low,high))return 3;
        if(submitted_&&verified(low,high)!=1)return 5;
        return dispose_then_finish(submitted_?Finish::Confirmed:Finish::Canceled);
    }
    int abandon(std::uint64_t low,std::uint32_t high){
        if(!capable())return 2;if(!owned(low,high)||!submitted_||attached(low,high)!=1)return 5;
        // Only proven independent actor ownership permits dropping our caller
        // lease before exact host-owned rollback of a filtered appearance.
        return dispose_then_finish(Finish::Recovery);
    }
    void poison()noexcept{poisoned_=true;}
private:
    Backend api_;Subject before_{},confirmed_before_{};Part target_{},confirmed_target_{};Descriptor desc_{},confirmed_desc_{};bool confirmed_{};
    std::uintptr_t resource_{};std::uint64_t reservation_{};bool held_{},poisoned_{},submitted_{};
    static bool valid_subject(const Subject& s){return s.ped>=0x10000&&s.model&&(s.handle&0x3e0000)==0x60000&&s.count<=128&&s.source_count<=128&&s.owners<=24;}
    static bool same_subject(const Subject& a,const Subject& b){return a.ped==b.ped&&a.model==b.model&&a.handle==b.handle&&a.persona==b.persona&&a.selector==b.selector;}
    static bool contains(const Subject& s,const Part& p){for(std::uint32_t i=0;i<s.count;++i)if(s.parts[i]==p)return true;return false;}
    static bool same_parts(const Subject& a,const Subject& b){if(a.count!=b.count)return false;for(std::uint32_t i=0;i<a.count;++i)if(!contains(b,a.parts[i]))return false;return true;}
    void reset(){before_={};target_={};desc_={};resource_=0;reservation_=0;held_=poisoned_=submitted_=false;}
    int dispose_then_finish(Finish disposition){
        held_=false;poisoned_=true;int result=6;try{result=api_.dispose(desc_);}catch(...){}
        if(result)return 6; // A decrement was attempted: never repeat.
        try{result=api_.finish(reservation_,disposition);}catch(...){result=6;}
        if(result)return 6;
        if(disposition==Finish::Confirmed){confirmed_before_=before_;confirmed_target_=target_;confirmed_desc_=desc_;confirmed_=true;}else confirmed_=false;
        reset();return 0;
    }
};
}
