// Original synthetic TLS compatibility tests; no title code or assets.
#include "../src/appearance/tls_lock_profile.hpp"
#include <iostream>
#include <stdexcept>
using namespace pm::appearance;
namespace {
unsigned checks=0;void check(bool okay,const char* why){++checks;if(!okay)throw std::runtime_error(why);}
struct Fixture {
    std::uint64_t image=0x50000000,size=0x200000,thunk=0x4fff0000;
    std::array<unsigned char,395> original{},code{};std::array<unsigned char,4096> page{};
    TlsThunkPageInfo info{};unsigned reads=0,queries=0;bool change_page=false,change_code=false,change_protection=false;
    Fixture(){original.fill(0x90);for(auto at:kVictoryLockTlsSites)std::copy(kGsRaxTlsRead.begin(),kGsRaxTlsRead.end(),original.begin()+at);code=original;generate(31);patch();}
    void generate(std::uint32_t index){
        page.fill(0);for(unsigned reg=0;reg<16;++reg){
            const auto upper=reg>=8?1u:0u,lower=reg%8;const unsigned start=reg*32;
            const std::array<unsigned char,9> load{0x65,static_cast<unsigned char>(0x48+upper*4),0x8b,static_cast<unsigned char>(4+lower*8),0x25,0x58,0,0,0};
            std::copy(load.begin(),load.end(),page.begin()+start);page[start+9]=static_cast<unsigned char>(0x48+upper*5);page[start+10]=0x8d;page[start+11]=static_cast<unsigned char>(0x80+lower*9);
            const auto disp_at=start+12+(lower==4?1:0);if(lower==4)page[start+12]=0x24;
            const auto displacement=index*8;std::memcpy(page.data()+disp_at,&displacement,4);page[disp_at+4]=0xc3;
        }
        info={thunk,thunk,4096,0x20,true,true,true,true,false,false};
    }
    void patch(){code=original;for(auto at:kVictoryLockTlsSites){const auto relative=static_cast<std::int32_t>(static_cast<std::int64_t>(thunk)-static_cast<std::int64_t>(image+0xfd6e0+at+5));
        code[at]=0xe8;std::memcpy(code.data()+at+1,&relative,4);code[at+5]=0x0f;code[at+6]=0x1f;code[at+7]=0x40;code[at+8]=0;}}
    bool read(std::uint64_t at,void* out,std::size_t bytes){++reads;
        if(at==image+0xfd6e0&&bytes==code.size()){std::memcpy(out,code.data(),bytes);if(change_code)static_cast<unsigned char*>(out)[42]^=1;return true;}
        if(at==thunk&&bytes==page.size()){std::memcpy(out,page.data(),bytes);if(change_page&&reads>=3)static_cast<unsigned char*>(out)[1000]^=1;return true;}return false;
    }
    bool query(std::uint64_t at,TlsThunkPageInfo& out){++queries;if(at!=thunk)return false;out=info;if(change_protection&&queries>1)out.protection^=1;return true;}
    TlsLockNormalization run(std::array<unsigned char,395>& normalized,std::uint32_t* index=nullptr){normalized=code;return normalize_victory_lock_tls(normalized,image+0xfd6e0,image,size,[this](auto at,auto* out,auto n){return read(at,out,n);},[this](auto at,auto& out){return query(at,out);},index);}
};
void tests(){
    std::array<unsigned char,395> normalized{};Fixture good;std::uint32_t index=0;
    check(good.run(normalized,&index)==TlsLockNormalization::Normalized&&normalized==good.original&&index==31,"all five exact loader redirects normalize with fully verified generated page");
    check(good.code!=good.original&&good.reads==4&&good.queries==2,"normalization never writes mapped code and requires stable code/page/protection reads");
    Fixture original;original.code=original.original;check(original.run(normalized)==TlsLockNormalization::Original&&original.reads==0,"unredirected exact sites need no unknown thunk read");
    Fixture mixed;std::copy(kGsRaxTlsRead.begin(),kGsRaxTlsRead.end(),mixed.code.begin()+kVictoryLockTlsSites[2]);check(mixed.run(normalized)==TlsLockNormalization::Refused,"mixed original and patched sites are not accepted");
    Fixture wrong_nop;wrong_nop.code[kVictoryLockTlsSites[0]+8]=0x90;check(wrong_nop.run(normalized)==TlsLockNormalization::Refused,"only exact loader four-byte NOP padding is accepted");
    Fixture different_target;different_target.code[kVictoryLockTlsSites[1]+1]^=0x20;check(different_target.run(normalized)==TlsLockNormalization::Refused,"all sites must call the same exact register0 thunk");
    Fixture interior;interior.thunk=interior.image+0x10000;interior.generate(31);interior.patch();check(interior.run(normalized)==TlsLockNormalization::Refused,"an arbitrary in-image function cannot qualify as the loader allocation");
    Fixture misaligned;misaligned.thunk+=32;misaligned.generate(31);misaligned.patch();check(misaligned.run(normalized)==TlsLockNormalization::Refused,"calling another register thunk is refused");
    Fixture body;body.page[10]=0x89;check(body.run(normalized)==TlsLockNormalization::Refused,"wrong thunk opcode cannot be masked by site normalization");
    Fixture wrong_register;wrong_register.page[15*32+3]^=8;check(wrong_register.run(normalized)==TlsLockNormalization::Refused,"complete16-register template is checked rather than only first thunk");
    Fixture wrong_index;wrong_index.page[7*32+12]^=8;check(wrong_index.run(normalized)==TlsLockNormalization::Refused,"different TLS displacement in another generated thunk is rejected");
    Fixture no_index;no_index.generate(0);check(no_index.run(normalized)==TlsLockNormalization::Refused,"index0 would not be redirected by this loader");
    Fixture unaligned_index;unaligned_index.page[12]=1;check(unaligned_index.run(normalized)==TlsLockNormalization::Refused,"TLS-slot displacement must be a positive multiple of8");
    Fixture tail;tail.page.back()=1;check(tail.run(normalized)==TlsLockNormalization::Refused,"entire zero-filled generated allocation is validated");
    Fixture writable;writable.info.writable=true;check(writable.run(normalized)==TlsLockNormalization::Refused,"writable thunk pages are refused");
    Fixture image_page;image_page.info.private_memory=false;check(image_page.run(normalized)==TlsLockNormalization::Refused,"an image-mapped substitute is refused");
    Fixture wrong_region;wrong_region.info.bytes=8192;check(wrong_region.run(normalized)==TlsLockNormalization::Refused,"allocation must match the exact loader page extent");
    Fixture unstable;unstable.change_page=true;check(unstable.run(normalized)==TlsLockNormalization::Refused,"changing thunk bytes refuse qualification");
    Fixture unstable_code;unstable_code.change_code=true;check(unstable_code.run(normalized)==TlsLockNormalization::Refused,"changing mapped function bytes refuse qualification");
    Fixture unstable_protection;unstable_protection.change_protection=true;check(unstable_protection.run(normalized)==TlsLockNormalization::Refused,"changing page protection refuses qualification");
    Fixture other_byte;other_byte.code[42]^=1;check(other_byte.run(normalized)==TlsLockNormalization::Normalized&&normalized!=other_byte.original,"unrelated code changes survive normalization and therefore fail the caller's whole-function hash");
    Fixture relocated;relocated.image+=0x100000000ull;relocated.thunk+=0x100000000ull;relocated.generate(47);relocated.patch();check(relocated.run(normalized,&index)==TlsLockNormalization::Normalized&&normalized==relocated.original&&index==47,"ASLR relocation and another valid generated TLS index preserve strict ABI matching");
    Fixture above;above.thunk=above.image+0x300000;above.generate(31);above.patch();check(above.run(normalized)==TlsLockNormalization::Normalized,"documented above-image near allocation also qualifies");
    Fixture bounded;std::array<unsigned char,394> short_code{};
    check(normalize_victory_lock_tls(std::span<unsigned char>(short_code),bounded.image+0xfd6e0,bounded.image,bounded.size,[&](auto at,auto* out,auto n){return bounded.read(at,out,n);},[&](auto at,auto& out){return bounded.query(at,out);})==TlsLockNormalization::Refused&&bounded.reads==0,"only exact measured395-byte lock span can be normalized");
}
}
int main(){try{tests();std::cout<<checks<<" original TLS lock profile checks passed\n";return 0;}catch(const std::exception& error){std::cerr<<"FAIL: "<<error.what()<<'\n';return 1;}}
