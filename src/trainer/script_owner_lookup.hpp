// Original bounded read-only implementation of the qualified UID map contract.
#pragma once
#include <array>
#include <cstdint>
#include <cstring>
#include <functional>
#include <optional>
#include <vector>
namespace mandy {
using OwnerLookupRead=std::function<bool(std::uint64_t,void*,std::size_t)>;
inline bool owner_lookup_pointer(std::uint64_t p){return p>=0x10000&&p<0x800000000000ull&&(p&7)==0;}
struct ScriptResourceOwnerObservation {
    std::uint32_t uid{},program{};
    std::uint64_t script_instance{},resource_owner{};
};
// Read-only observation, not retained mutation authority. Callers must qualify
// their owning context again before use; this does not pin a VM instance.
inline std::optional<ScriptResourceOwnerObservation> read_script_resource_owner(const OwnerLookupRead& read,std::uint64_t title,std::uint32_t uid){
    if(!read||!uid||!owner_lookup_pointer(title)||title>0x800000000000ull-0x98c1850)return {};
    std::array<unsigned char,16> head{},again{};
    if(!read(title+0x98c1840,head.data(),head.size()))return {};
    std::uint32_t count{};std::uint64_t table{};
    std::memcpy(&count,head.data(),4);std::memcpy(&table,head.data()+8,8);
    if(!count||count>16384||(count&(count-1))||!owner_lookup_pointer(table)||table>0x800000000000ull-std::uint64_t(count)*16)return {};
    std::vector<unsigned char> slots(std::size_t(count)*16),verify(slots.size());
    if(!read(table,slots.data(),slots.size()))return {};
    std::uint64_t instance{};unsigned matches{};
    for(std::uint32_t i=0;i<count;++i){
        std::uint32_t key{};std::memcpy(&key,slots.data()+std::size_t(i)*16,4);
        if(key==uid){++matches;std::memcpy(&instance,slots.data()+std::size_t(i)*16+8,8);}
    }
    if(matches!=1||!owner_lookup_pointer(instance)||instance>0x800000000000ull-0x380)return {};
    ScriptResourceOwnerObservation result{uid,0,instance,0};
    std::uint32_t self{},program_again{},self_again{};std::uint64_t owner_again{};
    if(!read(instance+0x2b8,&result.program,4)||!read(instance+0x348,&self,4)||!read(instance+0x378,&result.resource_owner,8)||
       !result.program||self!=uid||!owner_lookup_pointer(result.resource_owner))return {};
    if(!read(table,verify.data(),verify.size())||verify!=slots||!read(title+0x98c1840,again.data(),again.size())||again!=head||
       !read(instance+0x2b8,&program_again,4)||!read(instance+0x348,&self_again,4)||!read(instance+0x378,&owner_again,8)||
       program_again!=result.program||self_again!=uid||owner_again!=result.resource_owner)return {};
    return result;
}
inline std::optional<std::uint32_t> read_script_owner_program(const OwnerLookupRead& read,std::uint64_t title,std::uint32_t uid){
    if(!read||!uid||!owner_lookup_pointer(title)||title>0x800000000000ull-0x98c1850)return {};
    std::array<unsigned char,16> head{},again{};
    if(!read(title+0x98c1840,head.data(),head.size()))return {};
    std::uint32_t count{};std::uint64_t table{};
    std::memcpy(&count,head.data(),4);std::memcpy(&table,head.data()+8,8);
    if(!count||count>16384||(count&(count-1))||!owner_lookup_pointer(table)||table>0x800000000000ull-std::uint64_t(count)*16)return {};
    std::vector<unsigned char> slots(std::size_t(count)*16),verify(slots.size());
    if(!read(table,slots.data(),slots.size()))return {};
    std::uint64_t instance{};unsigned matches{};
    for(std::uint32_t i=0;i<count;++i){
        std::uint32_t key{};std::memcpy(&key,slots.data()+std::size_t(i)*16,4);
        if(key==uid){++matches;std::memcpy(&instance,slots.data()+std::size_t(i)*16+8,8);}
    }
    if(matches!=1||!owner_lookup_pointer(instance)||instance>0x800000000000ull-0x34c)return {};
    std::uint32_t program{},self{},program_again{},self_again{};
    if(!read(instance+0x2b8,&program,4)||!read(instance+0x348,&self,4)||!program||self!=uid)return {};
    if(!read(table,verify.data(),verify.size())||verify!=slots||!read(title+0x98c1840,again.data(),again.size())||again!=head||
       !read(instance+0x2b8,&program_again,4)||!read(instance+0x348,&self_again,4)||program_again!=program||self_again!=uid)return {};
    return program;
}
}
