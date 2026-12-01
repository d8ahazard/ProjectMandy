#include "../src/features/vehicle_reference_model.hpp"
#include "../src/features/vehicle_task_lookup.hpp"
#include <cstring>
#include <map>
#include <vector>
#include <cassert>
#include <iostream>
using namespace pm::features::vehicle;
namespace {
struct Memory {
    std::map<std::uint64_t,std::uint8_t> bytes;std::uint64_t changed_at{};unsigned changed_reads{};
    template<class T>void put(std::uint64_t at,T value){const auto* data=reinterpret_cast<const std::uint8_t*>(&value);for(unsigned i=0;i<sizeof(value);++i)bytes[at+i]=data[i];}
    bool read(std::uint64_t at,void* out,std::size_t n){
        auto* data=static_cast<std::uint8_t*>(out);for(std::size_t i=0;i<n;++i){const auto it=bytes.find(at+i);if(it==bytes.end())return false;data[i]=it->second;}
        if(at==changed_at&&++changed_reads>1)data[0]^=1;return true;
    }
};
void lookup_tests(){
    constexpr std::uint64_t manager=0x100000,buckets=0x200000,gc=0x300000,slots=0x400000,task=0x500000;
    constexpr std::uint32_t creation=0xf0000022,handle=0x80000051;
    Memory m;m.put(manager+0x60,std::uint32_t(8));m.put(manager+0x64,std::uint32_t(2));m.put(manager+0x68,buckets);
    // Independent signed-input vector: Murmur finalizer(F0000022 sign-extended)
    // is13A5FE4D7D317DCD, whose low three bits select bucket5.
    constexpr unsigned index=5,selected=6;
    for(unsigned i=0;i<8;++i)m.put(buckets+i*40,std::uint32_t(0xffffffffu));
    m.put(buckets+index*40,std::uint32_t(123));m.put(buckets+selected*40,creation);m.put(buckets+selected*40+12,handle);
    m.put(gc+0x1590+64,slots);m.put(gc+0x159c+64,std::uint32_t(16));m.put(slots+5*16,task|0xab00000000000000ull);
    auto lookup=[&]{return creation_task([&](auto a,auto o,auto n){return m.read(a,o,n);},manager,creation,gc);};
    auto result=lookup();assert(result.code==LookupCode::Matched&&result.task==task&&result.handle==handle&&result.bucket==buckets+selected*40);
    assert(creation_task([&](auto a,auto o,auto n){return m.read(a,o,n);},manager,0xffffffffu,gc).code==LookupCode::CreationMissing);
    m.put(manager+0x60,std::uint32_t(7));assert(lookup().code==LookupCode::MapInvalid);m.put(manager+0x60,std::uint32_t(8));
    m.put(buckets+selected*40,std::uint32_t(0xffffffffu));assert(lookup().code==LookupCode::CreationMissing);m.put(buckets+selected*40,creation);
    m.put(buckets+selected*40+12,std::uint32_t(0x51));assert(lookup().code==LookupCode::HandleInvalid);m.put(buckets+selected*40+12,handle);
    m.put(gc+0x159c+64,std::uint32_t(0));assert(lookup().code==LookupCode::GroupInvalid);m.put(gc+0x159c+64,std::uint32_t(16));
    m.put(slots+5*16,std::uint64_t(0));assert(lookup().code==LookupCode::ObjectMissing);m.put(slots+5*16,task);
    m.changed_at=buckets+selected*40+12;assert(lookup().code==LookupCode::Changed);m.changed_at=0;m.changed_reads=0;
    m.changed_at=slots+5*16;assert(lookup().code==LookupCode::Changed);m.changed_at=0;m.changed_reads=0;
    m.put(slots+5*16,task+0x1000);assert(lookup().code==LookupCode::Matched&&lookup().task!=task);m.put(slots+5*16,task);
    m.put(manager+0x68,std::uint64_t(0xfffffffffffffff0));assert(lookup().code==LookupCode::MapInvalid);m.put(manager+0x68,buckets);
    // A full table with no matching key remains bounded; it never inserts/grows.
    for(unsigned i=0;i<8;++i)m.put(buckets+i*40,std::uint32_t(i));assert(lookup().code==LookupCode::CreationMissing);
    m.put(buckets+selected*40,creation);
    // No resolver access is accepted when the caller never supplied its own pinned VM domain.
    assert(creation_task([&](auto a,auto o,auto n){return m.read(a,o,n);},manager,creation,0).code==LookupCode::ManagerMissing);
    Correlations tracked;assert(tracked.track(task,42,10,1,gc)==0);unsigned visited=0;
    tracked.each_tracked([&](Correlation& row){++visited;assert(row.gc_group==gc&&row.task==task);});assert(visited==1);
    tracked.forget(task,11);tracked.each_tracked([&](Correlation&){++visited;});assert(visited==1);
}
void domain_tests(){
    Memory m;constexpr std::uint64_t title=0x10000000,manager=0x100000,buckets=0x200000,task=0x500000;constexpr std::uint32_t creation=7,handle=0xb00002d0;
    GcDomains expected{0x300000,0x310000,0x320000};m.put(manager+0x60,std::uint32_t(1));m.put(manager+0x64,std::uint32_t(1));m.put(manager+0x68,buckets);m.put(buckets,creation);m.put(buckets+12,handle);
    for(unsigned i=0;i<3;++i){m.put(title+kGcDomainsRva+i*8,expected[i]);m.put(expected[i]+0x3988,std::uint32_t(i));m.put(expected[i]+0x1590,std::uint64_t(0x400000+i*0x10000));m.put(expected[i]+0x159c,std::uint32_t(16));m.put(0x400000+i*0x10000+0x2d*16,std::uint64_t(0x2e));}
    m.put(0x420000+0x2d*16,task|0x0100000000000000ull);
    auto read=[&](auto a,auto o,auto n){return m.read(a,o,n);};GcDomains captured{};
    assert(gc_domains(read,title,captured,expected[0])&&captured==expected);
    assert(creation_task(read,manager,creation,expected[0]).code==LookupCode::ObjectMissing);
    auto lookup=[&]{return creation_task_domains(read,title,manager,creation,captured,task);};auto result=lookup();
    assert(result.code==DomainCode::Matched&&result.matching_mask==4&&result.gc==expected[2]&&result.lookup.task==task);
    // The engine returns to heap0 after creating under heap2. Its free-list
    // value46 must never become a Task pointer or prevent the exact heap2 match.
    m.put(0x410000+0x2d*16,task|0x0200000000000000ull);assert(lookup().code==DomainCode::Ambiguous&&lookup().matching_mask==6);m.put(0x410000+0x2d*16,std::uint64_t(0x2e));
    m.put(expected[1]+0x3988,std::uint32_t(99));assert(lookup().code==DomainCode::DomainsChanged);m.put(expected[1]+0x3988,std::uint32_t(1));
    m.put(title+kGcDomainsRva,std::uint64_t(0x330000));m.put(0x330000+0x3988,std::uint32_t(0));assert(lookup().code==DomainCode::DomainsChanged);m.put(title+kGcDomainsRva,expected[0]);
    m.changed_at=title+kGcDomainsRva;assert(lookup().code==DomainCode::DomainsChanged);m.changed_at=0;m.changed_reads=0;
    assert(!gc_domains(read,title,captured,0x990000));
}
}
int main(){
    lookup_tests();
    domain_tests();
    PhysicalStamp stamp{1,2,3,4,5,6,256,700,1,7,8};Correlations model;
    assert(model.track(10,6,100,1000)==0);assert(model.eligible(10,100,1100));
    assert(model.observe(10,22,stamp,1100));auto* row=model.eligible(10,100,1100);assert(row&&row->observed&&row->creation_id==22);
    assert(model.eligible(10,101,1100));assert(!model.eligible(10,100,121001));
    assert(model.observe(10,22,stamp,1101));auto changed=stamp;changed.flags=9;assert(!model.observe(10,22,changed,1102));assert(!model.eligible(10,100,1102));
    assert(model.track(10,6,100,1200)!=0);model.forget(10,101);assert(model.track(10,6,100,1200)==0);
    Correlations early;assert(early.observe(20,33,stamp,2000));assert(early.track(20,6,100,2001)==0);assert(early.eligible(20,100,2001)->physical==stamp);
    assert(!early.claim(20,101,2002,changed));assert(early.claim(20,101,2002,stamp));assert(!early.claim(20,100,2003,stamp));
    Correlations stale;assert(stale.observe(20,33,stamp,2000));assert(stale.track(20,6,100,3001)!=0);
    Correlations wrong;assert(wrong.observe(20,33,stamp,2000));assert(wrong.track(20,8,100,2001)!=0);
    Correlations bounded;for(unsigned i=1;i<=Correlations::capacity;++i)assert(bounded.track(i,6,100,1)==0);assert(bounded.track(999,6,100,1)!=0);
    assert(!bounded.observe(999,1,stamp,2));
    std::cout<<"Vehicle exact-callback correlation fixtures passed\n";
}
