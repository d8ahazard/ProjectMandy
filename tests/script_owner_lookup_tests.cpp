#include "../src/trainer/script_owner_lookup.hpp"
#include <iostream>
#include <map>
#include <stdexcept>
using namespace mandy;
unsigned checks{};void check(bool ok,const char* why){++checks;if(!ok)throw std::runtime_error(why);}
struct Memory {
    static constexpr std::uint64_t title=0x100000000ull,table=0x200000000ull,object=0x300000000ull;
    std::map<std::uint64_t,std::vector<unsigned char>> regions;unsigned reads{},tables{};bool drift{};
    template<class T>void put(std::uint64_t p,T value){std::vector<unsigned char> bytes(sizeof(T));std::memcpy(bytes.data(),&value,sizeof(T));regions[p]=std::move(bytes);}
    Memory(){std::array<unsigned char,16> header{};std::uint32_t count=4;std::memcpy(header.data(),&count,4);std::memcpy(header.data()+8,&table,8);regions[title+0x98c1840]={header.begin(),header.end()};regions[table].resize(64);set(1,25,object);put(object+0x2b8,std::uint32_t{0x12345678});put(object+0x348,std::uint32_t{25});}
    void set(unsigned i,std::uint32_t uid,std::uint64_t p){std::memcpy(regions[table].data()+i*16,&uid,4);std::memcpy(regions[table].data()+i*16+8,&p,8);}
    bool read(std::uint64_t p,void* out,std::size_t n){++reads;for(const auto&[base,bytes]:regions)if(p>=base&&p-base<=bytes.size()&&n<=bytes.size()-(p-base)){std::memcpy(out,bytes.data()+p-base,n);if(p==table&&++tables==2&&drift)static_cast<unsigned char*>(out)[0]^=1;return true;}return false;}
    std::optional<std::uint32_t> lookup(std::uint32_t uid=25){return read_script_owner_program([&](auto p,auto o,auto n){return read(p,o,n);},title,uid);}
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
    std::cout<<checks<<" owner map checks passed\n";return 0;
}catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}}

