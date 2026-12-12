#include "../src/trainer/script_owner_lookup.hpp"
#include <iostream>
#include <map>
#include <stdexcept>
using namespace mandy;
unsigned checks{};void check(bool ok,const char* why){++checks;if(!ok)throw std::runtime_error(why);}
struct Memory {
    static constexpr std::uint64_t title=0x100000000ull,table=0x200000000ull,object=0x300000000ull;
    std::map<std::uint64_t,std::vector<unsigned char>> regions;unsigned reads{},tables{};bool drift{};
    std::map<std::uint64_t,unsigned> address_reads;std::function<void(std::uint64_t,void*,std::size_t,unsigned)> on_read;
    template<class T>void put(std::uint64_t p,T value){std::vector<unsigned char> bytes(sizeof(T));std::memcpy(bytes.data(),&value,sizeof(T));regions[p]=std::move(bytes);}
    Memory(){std::array<unsigned char,16> header{};std::uint32_t count=4;std::memcpy(header.data(),&count,4);std::memcpy(header.data()+8,&table,8);regions[title+0x98c1840]={header.begin(),header.end()};regions[table].resize(64);set(1,25,object);put(object+0x2b8,std::uint32_t{0x12345678});put(object+0x348,std::uint32_t{25});}
    void set(unsigned i,std::uint32_t uid,std::uint64_t p){std::memcpy(regions[table].data()+i*16,&uid,4);std::memcpy(regions[table].data()+i*16+8,&p,8);}
    bool read(std::uint64_t p,void* out,std::size_t n){++reads;const auto nth=++address_reads[p];for(const auto&[base,bytes]:regions)if(p>=base&&p-base<=bytes.size()&&n<=bytes.size()-(p-base)){std::memcpy(out,bytes.data()+p-base,n);if(p==table&&++tables==2&&drift)static_cast<unsigned char*>(out)[0]^=1;if(on_read)on_read(p,out,n,nth);return true;}return false;}
    std::optional<std::uint32_t> lookup(std::uint32_t uid=25){return read_script_owner_program([&](auto p,auto o,auto n){return read(p,o,n);},title,uid);}
    std::optional<ScriptResourceOwnerObservation> resource(std::uint32_t uid=25){return read_script_resource_owner([&](auto p,auto o,auto n){return read(p,o,n);},title,uid);}
};
int main(){try{
    Memory m;check(m.lookup()==0x12345678u,"exact UID resolves through stable original map");
    Memory zero;check(!zero.lookup(0)&&zero.reads==0,"UID zero never dereferences a missing VM instance");
    Memory absent;check(!absent.lookup(99),"missing UID returns no mutation authority");
    Memory duplicate;duplicate.set(2,25,Memory::object);check(!duplicate.lookup(),"duplicate UID map entries refused");
    Memory wrong;wrong.put(Memory::object+0x348,std::uint32_t{26});check(!wrong.lookup(),"instance self UID must match map key");
    Memory no_program;no_program.put(Memory::object+0x2b8,std::uint32_t{0});check(!no_program.lookup(),"zero program is not a script context");
    Memory drift;drift.drift=true;check(!drift.lookup(),"changing UID map cannot publish a program");
    Memory malformed;auto& head=malformed.regions[Memory::title+0x98c1840];std::uint32_t count=3;std::memcpy(head.data(),&count,4);check(!malformed.lookup(),"non-power-of-two count rejected before table walk");
    count=32768;std::memcpy(head.data(),&count,4);check(!malformed.lookup(),"oversize map bounded before allocation");
    Memory invalid;invalid.set(1,25,0x2b8);check(!invalid.lookup(),"invalid instance pointer rejected before field reads");
    check(!read_script_owner_program({},Memory::title,25),"missing reader is unavailable");
    {
        Memory stable;stable.put(Memory::object+0x378,std::uint64_t{0x400000000ull});const auto result=stable.resource();
        check(result&&result->uid==25&&result->program==0x12345678u&&result->script_instance==Memory::object&&result->resource_owner==0x400000000ull,"resource observation preserves exact UID/program/instance/owner");
        check(stable.reads==10&&stable.address_reads[0x400000000ull]==0,"lookup is bounded and never follows or invokes the observed owner");
    }
    {
        Memory missing;check(!missing.resource(),"unreadable resource owner is unavailable");
        missing.put(Memory::object+0x378,std::uint64_t{});check(!missing.resource(),"null resource owner is unavailable");
        for(const auto pointer:{std::uint64_t{0x10001},std::uint64_t{0x800000000000ull},std::uint64_t{0xffff800000000000ull}}){Memory bad;bad.put(Memory::object+0x378,pointer);check(!bad.resource(),"unaligned or noncanonical resource owner rejected");}
    }
    for(const auto changed:{Memory::object+0x2b8,Memory::object+0x348,Memory::object+0x378,Memory::title+0x98c1840,Memory::table}){
        Memory changing;changing.put(Memory::object+0x378,std::uint64_t{0x400000000ull});
        changing.on_read=[=](auto address,void* out,std::size_t,unsigned nth){if(address==changed&&nth==2)static_cast<unsigned char*>(out)[0]^=1;};
        check(!changing.resource(),"map, identity and resource owner must agree across both observations");
    }
    for(unsigned failed_read=1;failed_read<=10;++failed_read){
        Memory failed;failed.put(Memory::object+0x378,std::uint64_t{0x400000000ull});unsigned attempt{};
        check(!read_script_resource_owner([&](auto p,auto out,auto n){return ++attempt!=failed_read&&failed.read(p,out,n);},Memory::title,25),"failure of any initial or repeated read refuses observation");
    }
    {
        Memory malformed_owner;std::uint32_t oversized_count=32768;std::memcpy(malformed_owner.regions[Memory::title+0x98c1840].data(),&oversized_count,4);
        check(!malformed_owner.resource()&&malformed_owner.reads==1,"resource lookup retains map allocation bound");
        Memory overflow;overflow.set(1,25,0x7ffffffffc88ull);check(!overflow.resource()&&overflow.address_reads[0x7fffffffff40ull]==0,"instance field range is bounded before pointer following");
    }
    {
        Memory duplicate_owner;duplicate_owner.put(Memory::object+0x378,std::uint64_t{0x400000000ull});duplicate_owner.set(2,25,Memory::object);check(!duplicate_owner.resource(),"duplicate UID cannot publish resource owner");
        Memory absent_owner;check(!absent_owner.resource(99)&&absent_owner.address_reads[Memory::object+0x378]==0,"missing UID cannot follow a resource pointer");
        Memory zero_owner;check(!zero_owner.resource(0)&&zero_owner.reads==0,"zero UID resource lookup performs no reads");
        Memory reused;reused.put(Memory::object+0x378,std::uint64_t{0x400000000ull});reused.put(Memory::object+0x348,std::uint32_t{26});check(!reused.resource(),"reused instance UID refuses resource observation");
        check(!read_script_resource_owner({},Memory::title,25),"missing reader cannot observe an owner");
    }
    std::cout<<checks<<" owner map checks passed\n";return 0;
}catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}}

