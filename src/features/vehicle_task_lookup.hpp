// Original read-only mirrors of the measured creation map and strong-handle table.
#pragma once
#include <array>
#include <cstdint>
#include <cstring>
#include <limits>

namespace pm::features::vehicle {
enum class LookupCode : std::uint32_t { Matched, ManagerMissing, MapInvalid, CreationMissing, HandleInvalid, GroupInvalid, ObjectMissing, Changed };
struct TaskLookup { LookupCode code{LookupCode::ManagerMissing};std::uint64_t bucket{},task{};std::uint32_t handle{}; };
using GcDomains=std::array<std::uint64_t,3>;
// This build has exactly three heap slots before its separate lock-pointer table.
inline constexpr std::uint32_t kGcDomainsRva=0xabc3c20;
template<class Reader>bool gc_domains(Reader read,std::uint64_t title,GcDomains& out,std::uint64_t restored=0){
    GcDomains before{},after{};if(!read(title+kGcDomainsRva,before.data(),sizeof(before)))return false;
    bool restored_found=!restored;
    for(std::size_t i=0;i<before.size();++i){std::uint32_t index{};if(before[i]<0x10000||before[i]>=(1ull<<47)-0x398c||!read(before[i]+0x3988,&index,4)||index!=i)return false;
        for(std::size_t j=0;j<i;++j)if(before[j]==before[i])return false;
        restored_found=restored_found||before[i]==restored;
    }
    if(!restored_found||!read(title+kGcDomainsRva,after.data(),sizeof(after))||after!=before)return false;
    out=before;return true;
}
template<class Reader> TaskLookup creation_task(Reader read,std::uint64_t manager,std::uint32_t creation,std::uint64_t gc) {
    auto field=[&]<class T>(std::uint64_t p,std::uint64_t offset,T& out){return p>=0x10000&&p<(1ull<<47)&&offset<(1ull<<47)-p&&read(p+offset,&out,sizeof(out));};
    TaskLookup out;std::uint32_t count{},used{};std::uint64_t buckets{};
    if(!manager||!gc)return out;
    if(creation==0xffffffffu){out.code=LookupCode::CreationMissing;return out;}
    if(!field(manager,0x60,count)||!field(manager,0x64,used)||!field(manager,0x68,buckets)||!count||count>65536||(count&(count-1))||used>count||buckets<0x10000||buckets>=(1ull<<47)-std::uint64_t(count)*40){out.code=LookupCode::MapInvalid;return out;}
    // The native map hashes its signed 32-bit creation ID with Murmur's finalizer.
    std::uint64_t h=static_cast<std::uint64_t>(static_cast<std::int64_t>(static_cast<std::int32_t>(creation)));
    h^=h>>33;h*=0xff51afd7ed558ccdull;h^=h>>33;h*=0xc4ceb9fe1a85ec53ull;h^=h>>33;
    auto index=static_cast<std::uint32_t>(h)&(count-1);bool found=false;
    for(std::uint32_t n=0;n<count;++n,index=(index+1)&(count-1)){
        const auto at=buckets+std::uint64_t(index)*40;std::uint32_t key{};
        if(!field(at,0,key)){out.code=LookupCode::MapInvalid;return out;}
        if(key==creation){out.bucket=at;found=true;break;}
        if(key==0xffffffffu)break;
    }
    if(!found){out.code=LookupCode::CreationMissing;return out;}
    if(!field(out.bucket,0xc,out.handle)||(out.handle&0x80000000u)==0){out.code=LookupCode::HandleInvalid;return out;}
    const auto group=std::uint64_t(out.handle&15)*64;std::uint64_t data{};std::uint32_t stride{};
    if(!field(gc,0x1590+group,data)||!field(gc,0x159c+group,stride)||!data||stride<8||stride>4096){out.code=LookupCode::GroupInvalid;return out;}
    const auto offset=std::uint64_t((out.handle>>4)&0xffffu)*stride;std::uint64_t tagged{},again{};
    if(!field(data,offset,tagged)){out.code=LookupCode::ObjectMissing;return out;}
    out.task=tagged&0x00ffffffffffffffull;
    if(out.task<0x10000||out.task>=(1ull<<47)){out.code=LookupCode::ObjectMissing;return out;}
    std::uint32_t count2{},key2{},handle2{},stride2{};std::uint64_t buckets2{},data2{};
    if(!field(manager,0x60,count2)||count2!=count||!field(manager,0x68,buckets2)||buckets2!=buckets||
       !field(out.bucket,0,key2)||key2!=creation||!field(out.bucket,0xc,handle2)||handle2!=out.handle||
       !field(gc,0x1590+group,data2)||data2!=data||!field(gc,0x159c+group,stride2)||stride2!=stride||
       !field(data,offset,again)||again!=tagged){out.code=LookupCode::Changed;out.task=0;return out;}
    out.code=LookupCode::Matched;return out;
}
enum class DomainCode : std::uint32_t { Matched, DomainsChanged, NoMatch, Ambiguous };
struct DomainLookup {DomainCode code{DomainCode::DomainsChanged};TaskLookup lookup{};std::uint64_t gc{};std::uint32_t matching_mask{};};
template<class Reader>DomainLookup creation_task_domains(Reader read,std::uint64_t title,std::uint64_t manager,std::uint32_t creation,const GcDomains& expected,std::uint64_t tracked){
    DomainLookup out;GcDomains current{};if(!tracked||!gc_domains(read,title,current)||current!=expected)return out;
    for(std::size_t i=0;i<current.size();++i){const auto item=creation_task(read,manager,creation,current[i]);
        if(item.code==LookupCode::Matched&&item.task==tracked){out.matching_mask|=1u<<i;out.gc=current[i];out.lookup=item;}
        else if(!out.matching_mask)out.lookup=item;
    }
    GcDomains after{};if(!gc_domains(read,title,after)||after!=expected)return out;
    if(!out.matching_mask){out.code=DomainCode::NoMatch;return out;}
    if(out.matching_mask&(out.matching_mask-1)){out.code=DomainCode::Ambiguous;return out;}
    out.code=DomainCode::Matched;return out;
}
}
