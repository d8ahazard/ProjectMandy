// Original synthetic memory fixtures. No VM instructions execute in these tests.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <bcrypt.h>
#include "../src/features/item_thunk_host.hpp"
#include "../src/trainer/item_thunk.hpp"
#include "../src/trainer/player_handoff_vm.hpp"
#include <cstring>
#include <climits>
#include <iostream>
#include <stdexcept>
namespace pm::appearance {
bool sha256(const void* data,std::size_t size,std::array<unsigned char,32>& output)noexcept{if(size>ULONG_MAX)return false;BCRYPT_ALG_HANDLE algorithm{};if(BCryptOpenAlgorithmProvider(&algorithm,BCRYPT_SHA256_ALGORITHM,nullptr,0)<0)return false;const auto result=BCryptHash(algorithm,nullptr,0,const_cast<unsigned char*>(static_cast<const unsigned char*>(data)),static_cast<ULONG>(size),output.data(),static_cast<ULONG>(output.size()));BCryptCloseAlgorithmProvider(algorithm,0);return result>=0;}
}
namespace {
unsigned checks{};void check(bool value,const char* text){++checks;if(!value)throw std::runtime_error(text);}
struct Fixture{
    unsigned char* memory{};pm::features::ItemThunkFixture profile;std::uintptr_t title{},program{},code{},types{},base{},imports{};
    Fixture(){memory=static_cast<unsigned char*>(VirtualAlloc(nullptr,2<<20,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE));check(memory!=nullptr,"synthetic view allocation");title=reinterpret_cast<std::uintptr_t>(memory);program=title+0x4000;code=title+0x20000;types=title+0x60000;base=title+0x180000;imports=title+0xf0000;
        IMAGE_DOS_HEADER dos{};dos.e_magic=IMAGE_DOS_SIGNATURE;dos.e_lfanew=0x80;put(title,dos);IMAGE_NT_HEADERS64 pe{};pe.Signature=IMAGE_NT_SIGNATURE;pe.FileHeader.Machine=IMAGE_FILE_MACHINE_AMD64;pe.FileHeader.TimeDateStamp=1794606036;pe.OptionalHeader.Magic=IMAGE_NT_OPTIONAL_HDR64_MAGIC;pe.OptionalHeader.SizeOfImage=2<<20;put(title+0x80,pe);put(title+0x1000,title);
        for(unsigned i=0;i<32;++i){memory[0x2000+i]=static_cast<unsigned char>(i*7+11);memory[0x2100+i]=static_cast<unsigned char>(i*5+9);memory[0x2200+i]=static_cast<unsigned char>(i*11+19);memory[0x20000+0x1395c+i]=static_cast<unsigned char>(i*3+17);}
        put(program+0x10,std::uint32_t{0x48391b87});put(program+0x18,std::uint16_t{111});put(program+0xe8,code);put(program+0xf8,std::uint32_t{0x30528});put(program+0x2c,std::uint32_t{4028});put(program+0x30,types);put(program+0x144,std::uint32_t{1});put(program+0x148,imports);put(program+0xf0,title+0x10000);put(program+0x111,std::uint8_t{1});
        const auto type=types+mandy::kItemTaskToken*136;put(type+0x18,mandy::kItemTaskName);put(type+0x1c,mandy::kItemTaskToken);put(type+0x70,mandy::kItemTaskLayout);put(type+0x34,std::uint32_t{0x8000002f});put(type+0x20,base);put(base+0x18,std::uint32_t{0x478e07d0});put(base+0x1c,std::uint32_t{0x8000002e});profile.title=memory;profile.image_bytes=2<<20;profile.native_rva=0x2000;profile.native_bytes=32;profile.native_base_rva=0x1000;check(pm::appearance::sha256(memory+0x2000,32,profile.native_hash)&&pm::appearance::sha256(memory+0x20000+0x1395c,32,profile.donor_hash),"synthetic fingerprints");
        const auto vehicle_type=types+mandy::kVehicleTaskToken*136;put(vehicle_type+0x18,mandy::kVehicleTaskName);put(vehicle_type+0x1c,mandy::kVehicleTaskToken);put(vehicle_type+0x70,mandy::kVehicleTaskLayout);put(vehicle_type+0x34,std::uint32_t{0x8000002f});put(vehicle_type+0x20,base);profile.vehicle_rva=0x2100;profile.vehicle_bytes=32;check(pm::appearance::sha256(memory+0x2100,32,profile.vehicle_hash),"synthetic vehicle fingerprint");
        profile.player_rva=0x2200;profile.player_bytes=32;check(pm::appearance::sha256(memory+0x2200,32,profile.player_hash),"synthetic BOOL handoff fingerprint");
    }
    ~Fixture(){VirtualFree(memory,0,MEM_RELEASE);}
    template<class T>void put(std::uintptr_t address,T value){std::memcpy(reinterpret_cast<void*>(address),&value,sizeof(value));}
};
void profile_tests(){Fixture f;SetLastError(0x123456);check(pm::features::configure_item_thunk_fixture(f.profile,false,true)&&pm_item_thunk_capability()==0,"consent required independently of image profile");check(pm_item_thunk_prepare(f.program)==0,"no thunk write without consent");check(pm::features::configure_item_thunk_fixture(f.profile,true,false)&&pm_item_thunk_capability()==1,"synthetic measured profile accepted");f.memory[0x2000]^=1;check(pm_item_thunk_capability()==0&&pm_item_thunk_prepare(f.program)==0,"mapped native fingerprint mutation refuses install");f.memory[0x2000]^=1;f.put(f.types+mandy::kItemTaskToken*136+0x70,std::uint32_t{0x04030020});check(pm_item_thunk_prepare(f.program)==0,"wrong closed Task layout never installs wrapper");f.put(f.types+mandy::kItemTaskToken*136+0x70,mandy::kItemTaskLayout);f.memory[0x20000+0x1395c]^=1;check(pm_item_thunk_prepare(f.program)==0,"native-program donor fingerprint must match");f.memory[0x20000+0x1395c]^=1;
    const auto offset=pm_item_thunk_prepare(f.program);check(offset>0x30528,"original allocated thunk has explicit32bit offset beyond original code size");const auto bytes=mandy::item_thunk(true);check(!std::memcmp(reinterpret_cast<void*>(f.code+offset),bytes.data(),bytes.size()),"installed bytes are our original generator output");check(pm_item_thunk_prepare(f.program)==offset,"repeat prepare reuses exact owned thunk without another write");auto* stub=reinterpret_cast<unsigned char*>(f.code+offset);*stub^=1;check(pm_item_thunk_prepare(f.program)==0,"changed owned thunk is never overwritten or silently repaired");*stub^=1;std::memset(stub,0,4096);check(pm_item_thunk_prepare(f.program)==0,"an unexpectedly cleared owned allocation is not treated as a program reload");check(GetLastError()==0x123456,"host preparation preserves LastError");}
void player_vm_tests(){Fixture f;check(pm::features::configure_item_thunk_fixture(f.profile,false,false),"configure handoff without consent");check(!pm_player_handoff_thunk_capability()&&!pm_player_handoff_thunk_prepare(f.program),"BOOL handoff requires explicit experimental consent");
    check(pm::features::configure_item_thunk_fixture(f.profile,true,false)&&pm_player_handoff_thunk_capability()==1,"exact synthetic player handler qualifies independently");
    f.memory[0x2200]^=1;check(!pm_player_handoff_thunk_capability()&&!pm_player_handoff_thunk_prepare(f.program),"full handoff handler mutation refuses prepare");f.memory[0x2200]^=1;
    f.put(f.types+mandy::kItemTaskToken*136+0x70,std::uint32_t{});check(!pm_item_thunk_prepare(f.program),"invented invalid item Task remains refused");
    f.put(f.program+0x30,std::uintptr_t{});check(!pm_player_handoff_thunk_prepare(f.program),"BOOL preparation still requires a real linked type table");f.put(f.program+0x30,f.types);
    const auto handoff=pm_player_handoff_thunk_prepare(f.program);check(handoff>0x30528,"BOOL wrapper needs no managed Task token");const auto bytes=mandy::player_handoff_thunk(true);check(!std::memcmp(reinterpret_cast<void*>(f.code+handoff),bytes.data(),bytes.size()),"owned BOOL slot is exact original generator");check(pm_player_handoff_thunk_prepare(f.program)==handoff,"revalidation reuses immutable BOOL wrapper");
    f.put(f.types+mandy::kItemTaskToken*136+0x70,mandy::kItemTaskLayout);const auto item=pm_item_thunk_prepare(f.program);const auto vehicle=pm_vehicle_thunk_prepare(f.program);check(item&&vehicle&&handoff==item+128&&vehicle==item+64,"three independent slots share one guarded arena");
    check(pm_player_handoff_thunk_prepare(f.program)==handoff,"other generators preserve BOOL slot");auto* stub=reinterpret_cast<unsigned char*>(f.code+handoff);stub[11]^=1;check(!pm_player_handoff_thunk_prepare(f.program)&&!pm_item_thunk_prepare(f.program),"altered calltarget invalidates whole shared arena without rewrite");stub[11]^=1;
    f.put(f.program+0xe8,f.code+16);check(!pm_player_handoff_thunk_prepare(f.program),"changed code identity refuses old relative offset");f.put(f.program+0xe8,f.code);
    f.memory[0x20000+0x1395c]^=1;check(!pm_player_handoff_thunk_prepare(f.program),"donor program prefix mutation refuses BOOL prepare");f.memory[0x20000+0x1395c]^=1;
    check(pm::features::configure_item_thunk_fixture(f.profile,false,false),"clear BOOL fixture arena");
}
void tail_tests(){Fixture f;f.profile.refuse_owned_allocation=true;check(pm::features::configure_item_thunk_fixture(f.profile,true,false),"configure dedicated tail fixture");check(pm_item_thunk_prepare(f.program)==0,"tail fallback never enabled implicitly");check(pm::features::configure_item_thunk_fixture(f.profile,true,true),"qualified tail opt-in");const auto slot=f.title+(2<<20)-12288;*reinterpret_cast<unsigned char*>(slot)=7;check(pm_item_thunk_prepare(f.program)==0,"nonzero private tail bytes are never overwritten");*reinterpret_cast<unsigned char*>(slot)=0;
    // Simulate the independent external-core vehicle stub at its own end-256 slot.
    f.memory[(2<<20)-256]=0x55;f.memory[(2<<20)-6144]=0x66;const auto offset=pm_item_thunk_prepare(f.program);check(offset&&f.code+offset==slot,"item thunk uses separate earlier page");check(f.memory[(2<<20)-256]==0x55,"existing vehicle stub byte remains untouched");bool preserved=true;for(std::size_t i=(2<<20)-0x1100;i<(2<<20)-256;++i)preserved&=f.memory[i]==0;check(preserved,"item installation preserves the external vehicle zero-guard interval");
    check(pm_vehicle_thunk_capability()==1,"mapped vehicle native profile independently qualified");const auto vehicle=pm_vehicle_thunk_prepare(f.program);check(vehicle==offset+64,"original vehicle adapter owns disjoint slot in same qualified page");const auto vehicle_bytes=mandy::vehicle_thunk(true);check(!std::memcmp(reinterpret_cast<void*>(f.code+vehicle),vehicle_bytes.data(),vehicle_bytes.size()),"vehicle slot contains our original complete-cell generator output");check(pm_item_thunk_prepare(f.program)==offset&&pm_vehicle_thunk_prepare(f.program)==vehicle,"both original stubs coexist without rewriting each other");f.memory[0x2100]^=1;check(pm_vehicle_thunk_capability()==0&&pm_vehicle_thunk_prepare(f.program)==0,"vehicle mapped native drift refuses adapter despite valid item profile");f.memory[0x2100]^=1;
    std::memset(reinterpret_cast<void*>(slot),0,4096); // Same program/code, freshly cleared imported tail.
    check(pm_item_thunk_prepare(f.program)==offset,"unchanged-address reload reinstalls a fully zero tail");
    check(!std::memcmp(reinterpret_cast<void*>(slot),mandy::item_thunk(true).data(),mandy::item_thunk(true).size()),"item bytes restored after tail reload");
    check(*reinterpret_cast<unsigned char*>(slot+64)==0,"a cleared vehicle slot is not falsely reported as still installed");
    check(pm_vehicle_thunk_prepare(f.program)==vehicle,"vehicle slot independently reinstalls after tail reload");
    auto* bad=reinterpret_cast<unsigned char*>(slot+300);*bad=7;
    check(pm_item_thunk_prepare(f.program)==0&&*bad==7,"foreign nonzero tail content remains untouched after reload recovery");
    check(f.memory[(2<<20)-256]==0x55&&f.memory[(2<<20)-6144]==0x66,"external-core vehicle and async-task arenas remain untouched across reinstalls");
}
void split_view_tail_tests(){
    Fixture f;f.profile.refuse_owned_allocation=true;
    // Two actual VirtualAlloc allocations reproduce the relevant mapping fact:
    // the program header and final imports have different AllocationBase values.
    unsigned char* tail{};auto address=(f.title+(2<<20)+65535)&~std::uintptr_t{65535};
    for(unsigned i=0;i<4096&&address>f.code&&address-f.code<UINT32_MAX;++i){MEMORY_BASIC_INFORMATION view{};if(!VirtualQuery(reinterpret_cast<void*>(address),&view,sizeof(view))||!view.RegionSize)break;
        if(view.State==MEM_FREE){tail=static_cast<unsigned char*>(VirtualAlloc(reinterpret_cast<void*>(address),65536,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE));if(tail)break;}
        const auto next=reinterpret_cast<std::uintptr_t>(view.BaseAddress)+view.RegionSize;if(next<=address)break;address=(next+65535)&~std::uintptr_t{65535};}
    check(tail!=nullptr,"separate import-view fixture allocation");
    struct Release{unsigned char* value;~Release(){VirtualFree(value,0,MEM_RELEASE);}}release{tail};
    f.imports=reinterpret_cast<std::uintptr_t>(tail)+0x100;f.put(f.program+0x148,f.imports);
    MEMORY_BASIC_INFORMATION header_view{},tail_view{};check(VirtualQuery(reinterpret_cast<void*>(f.program),&header_view,sizeof(header_view))&&VirtualQuery(tail,&tail_view,sizeof(tail_view))&&header_view.AllocationBase!=tail_view.AllocationBase,"fixture has genuinely distinct allocation views");
    check(pm::features::configure_item_thunk_fixture(f.profile,true,true),"configure split-view profile");
    DWORD old{};check(VirtualProtect(tail,65536,PAGE_READONLY,&old)!=0,"protect import-view negative fixture");check(pm_item_thunk_prepare(f.program)==0,"read-only import-tail view refuses installation");check(VirtualProtect(tail,65536,PAGE_READWRITE,&old)!=0,"restore writable import-view fixture");
    const auto offset=pm_item_thunk_prepare(f.program);const auto slot=reinterpret_cast<std::uintptr_t>(tail)+65536-12288;
    check(offset&&f.code+offset==slot,"separate import allocation accepts qualified zero tail");const auto bytes=mandy::item_thunk(true);check(!std::memcmp(reinterpret_cast<void*>(slot),bytes.data(),bytes.size()),"split-view tail contains only our generated wrapper");
    check(pm_item_thunk_prepare(f.program)==offset,"split-view prepared thunk is reused without rewrite");
    // Reset module-owned bookkeeping before the synthetic view is released.
    check(pm::features::configure_item_thunk_fixture(f.profile,false,false),"clear split-view fixture bookkeeping");
}
}
int main(){try{profile_tests();player_vm_tests();tail_tests();split_view_tail_tests();std::cout<<checks<<" original item host checks passed\n";return 0;}catch(const std::exception& error){std::cerr<<"FAIL: "<<error.what()<<'\n';return 1;}}
