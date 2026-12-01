// Original targeted removal policy. No prepared-resource lease is created.
#pragma once
#include "clothing_leaf.hpp"
namespace pm::appearance::remove_clothing {
struct Backend {
    leaf::Backend subject;
    std::function<int(std::uint32_t,std::uint32_t)> remove;
    // Optional read-only bounded snapshot. Available only within an already
    // fresh-qualified owned operation; BEGIN/FINISH keep full fresh proof.
    std::function<bool(std::uint64_t,const leaf::Subject&,leaf::Subject&)> observe_capture;
};
class Bridge {
public:
    explicit Bridge(Backend backend):api_(std::move(backend)){}
    bool capable()const{return api_.subject.qualified&&api_.subject.qualified()&&api_.subject.metadata&&api_.subject.capture&&api_.subject.reserve&&api_.subject.finish&&api_.remove;}
    bool busy()const{return reservation_!=0||uncertain_;}
    int begin(std::uint64_t ped,std::uint32_t key,std::uint32_t state){
        if(!capable())return 2;if(busy())return 5;
        leaf::Part target{};leaf::Subject before{};
        if(!api_.subject.metadata(key,state,target)||target.key!=key||target.state!=state||target.kind!=2||!target.category)return 3;
        if(!api_.subject.capture(ped,true,before)||!valid(before)||before.ped!=ped)return 4;
        std::array<leaf::Part,128> metadata{};
        if(api_.subject.metadata_batch&&!api_.subject.metadata_batch({before.parts.data(),before.count},{metadata.data(),before.count}))return 3;
        bool selected=false,protected_part=false;
        for(std::uint32_t i=0;i<before.count;++i){const auto part=before.parts[i];leaf::Part registered{};
            if(api_.subject.metadata_batch)registered=metadata[i];else if(!api_.subject.metadata(part.key,part.state,registered))return 3;
            if(registered!=part)return 3;selected|=part==target;protected_part|=part.kind!=2;
            for(std::uint32_t j=0;j<i;++j)if(before.parts[j].key==part.key)return 3;
        }
        if(!protected_part||before.source_count!=before.count)return 3;
        if(!selected)return contains_key(before,key)?3:8; // A different selected variant is never removed.
        before_=before;target_=target;last_={};stable_=observed_=0;submitted_=false;
        reservation_=api_.subject.reserve(before_);if(!reservation_)return 5;
        int code=6;try{code=api_.remove(before_.handle,target_.key);}catch(...){}
        // An exceptional native return can still have changed the actual
        // selection. Keep the reservation and observe; never repeat the call.
        if(code==0||code==6){submitted_=true;uncertain_=code==6;return code;}
        const auto done=api_.subject.finish(reservation_,leaf::Finish::Canceled);
        if(done){uncertain_=true;return 6;}reset();return code;
    }
    //0 pending;1 two stable absent+protected snapshots;2 absent but protected
    // state differed (exact recovery is required);MAX invalid/changed subject.
    std::uint32_t observe(){
        if(!busy()||!submitted_)return UINT32_MAX;
        leaf::Subject current{};
        const bool captured=api_.observe_capture?api_.observe_capture(before_.ped,before_,current):(capable()&&api_.subject.capture(before_.ped,false,current));
        if(!captured||!valid(current)||!same_subject(current,before_))return UINT32_MAX;
        if(contains_key(current,target_.key)){stable_=observed_=0;return 0;}
        const bool protected_ok=leaf::protected_parts_preserved(api_.subject,before_,current);
        if(stable_&&same_parts(last_,current))++stable_;else{last_=current;stable_=1;}
        if(stable_<2)return 0;observed_=protected_ok?1u:2u;return observed_;
    }
    int finish(bool recovery){
        if(!busy()||!submitted_||stable_<2||!observed_||(recovery?observed_!=2:observed_!=1))return 5;
        // FINISH is an ownership mutation: restore full fresh profile,
        // registered metadata and actual Source24 checks before releasing.
        if(!capable())return 2;
        leaf::Subject current{};
        if(!api_.subject.capture(before_.ped,true,current)||!valid(current)||current.source_count!=current.count||!same_subject(current,before_)||!same_parts(current,last_)||contains_key(current,target_.key))return 5;
        const bool protected_ok=leaf::protected_parts_preserved(api_.subject,before_,current);
        if(protected_ok==recovery)return 5;
        int result=6;try{result=api_.subject.finish(reservation_,recovery?leaf::Finish::Recovery:leaf::Finish::Confirmed);}catch(...){}
        if(result){uncertain_=true;return result;}reset();return 0;
    }
private:
    Backend api_;leaf::Subject before_{},last_{};leaf::Part target_{};std::uint64_t reservation_{};unsigned stable_{},observed_{};bool submitted_{},uncertain_{};
    static bool valid(const leaf::Subject& s){return s.ped>=0x10000&&s.model&&(s.handle&0x3e0000)==0x60000&&s.count<=128&&s.source_count<=128&&s.owners<=24;}
    static bool same_subject(const leaf::Subject& a,const leaf::Subject& b){return a.ped==b.ped&&a.handle==b.handle&&a.model==b.model&&a.persona==b.persona&&a.selector==b.selector;}
    static bool contains(const leaf::Subject& s,const leaf::Part& p){for(std::uint32_t i=0;i<s.count;++i)if(s.parts[i]==p)return true;return false;}
    static bool contains_key(const leaf::Subject& s,std::uint32_t key){for(std::uint32_t i=0;i<s.count;++i)if(s.parts[i].key==key)return true;return false;}
    static bool same_parts(const leaf::Subject& a,const leaf::Subject& b){if(a.count!=b.count)return false;for(std::uint32_t i=0;i<a.count;++i)if(!contains(b,a.parts[i]))return false;return true;}
    void reset(){before_={};last_={};target_={};reservation_=0;stable_=observed_=0;submitted_=uncertain_=false;}
};
}
