// Original bounded compatibility check for Victory's generated TLS adapter.
// Does not patch code: only the caller's local fingerprint buffer is normalized.
#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <limits>
#include <span>

namespace pm::appearance {
struct TlsThunkPageInfo {
    std::uint64_t allocation{},region{},bytes{};std::uint32_t protection{};
    bool committed{},private_memory{},readable{},executable{},writable{},guarded{};
    bool operator==(const TlsThunkPageInfo&)const=default;
};
enum class TlsLockNormalization {Refused,Original,Normalized};
inline constexpr std::array<std::size_t,5> kVictoryLockTlsSites{0x13,0x2f,0x116,0x147,0x16e};
inline constexpr std::array<unsigned char,9> kGsRaxTlsRead{0x65,0x48,0x8b,0x04,0x25,0x58,0,0,0};
// Specific to FD6E0/395B in title1794606036. The caller must additionally hash
// every normalized byte against that original whole-function SHA256. All five
// sites must be original, or all five must call the same register0 thunk.
template<class Reader,class Query>
TlsLockNormalization normalize_victory_lock_tls(std::span<unsigned char> function,
    std::uint64_t address,std::uint64_t image,std::uint64_t image_size,
    Reader read,Query query,std::uint32_t* index_out=nullptr){
    if(index_out)*index_out=0;
    constexpr std::uint64_t ceiling=0x800000000000ull;
    if(function.size()!=395||image<0x10000||image>=ceiling||image_size>=0x40000000||image_size<0xfd6e0+395||
        image_size>ceiling-image||address!=image+0xfd6e0)return TlsLockNormalization::Refused;
    unsigned originals=0;std::uint64_t target=0;
    for(const auto at:kVictoryLockTlsSites){
        if(std::equal(kGsRaxTlsRead.begin(),kGsRaxTlsRead.end(),function.begin()+at)){++originals;continue;}
        if(function[at]!=0xe8||function[at+5]!=0x0f||function[at+6]!=0x1f||function[at+7]!=0x40||function[at+8])return TlsLockNormalization::Refused;
        std::int32_t relative=0;std::memcpy(&relative,function.data()+at+1,4);
        const auto from=address+at+5;
        const auto signed_target=static_cast<std::int64_t>(from)+relative;
        if(signed_target<0x10000||static_cast<std::uint64_t>(signed_target)>=ceiling)return TlsLockNormalization::Refused;
        const auto next=static_cast<std::uint64_t>(signed_target);
        if(target&&next!=target)return TlsLockNormalization::Refused;target=next;
    }
    if(originals==kVictoryLockTlsSites.size())return TlsLockNormalization::Original;
    if(originals||!target||(target&0xffff))return TlsLockNormalization::Refused;
    const auto end=image+image_size;
    const auto above=(end+0xffff)&~std::uint64_t{0xffff};
    const bool below=target<image&&image-target<=0x40000000&&((image-target)&0xffff)==0;
    const bool higher=target>=above&&target-above<0x40000000&&((target-above)&0xffff)==0;
    if(!below&&!higher)return TlsLockNormalization::Refused;
    TlsThunkPageInfo info{},after{};
    if(!query(target,info)||info.allocation!=target||info.region!=target||info.bytes!=4096||!info.committed||!info.private_memory||
        !info.readable||!info.executable||info.writable||info.guarded)return TlsLockNormalization::Refused;
    std::array<unsigned char,395> code_again{};
    std::array<unsigned char,4096> page{},page_again{},expected{};
    if(!read(address,code_again.data(),code_again.size())||!std::equal(function.begin(),function.end(),code_again.begin())||
        !read(target,page.data(),page.size()))return TlsLockNormalization::Refused;
    std::uint32_t displacement=0;std::memcpy(&displacement,page.data()+12,4);
    // The loader's LEA uses a positive signeddisp32 of TLS index*8. This is
    // its one runtime parameter; every generated register thunk must agree.
    if(!displacement||(displacement&7)||displacement>0x7fffffffu)return TlsLockNormalization::Refused;
    for(unsigned reg=0;reg<16;++reg){
        const auto high=reg>>3,low=reg&7;const auto start=static_cast<std::size_t>(reg)*32;
        expected[start]=0x65;expected[start+1]=static_cast<unsigned char>(0x48|(high<<2));expected[start+2]=0x8b;
        expected[start+3]=static_cast<unsigned char>((low<<3)|4);expected[start+4]=0x25;expected[start+5]=0x58;
        expected[start+9]=static_cast<unsigned char>(0x48|(high<<2)|high);expected[start+10]=0x8d;
        expected[start+11]=static_cast<unsigned char>(0x80|(low<<3)|low);std::size_t at=start+12;
        if(low==4)expected[at++]=0x24;
        std::memcpy(expected.data()+at,&displacement,4);expected[at+4]=0xc3;
    }
    if(page!=expected||!read(target,page_again.data(),page_again.size())||page_again!=page||
        !query(target,after)||after!=info||!read(address,code_again.data(),code_again.size())||
        !std::equal(function.begin(),function.end(),code_again.begin()))return TlsLockNormalization::Refused;
    for(const auto at:kVictoryLockTlsSites)std::copy(kGsRaxTlsRead.begin(),kGsRaxTlsRead.end(),function.begin()+at);
    if(index_out)*index_out=displacement/8;
    return TlsLockNormalization::Normalized;
}
}
