#include "item_thunk_host.hpp"
#include "thunk_arena_policy.hpp"
#include "../trainer/item_thunk.hpp"
#include "../trainer/player_handoff_vm.hpp"
#include "../appearance/appearance.hpp"
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <algorithm>
#include <cstring>
#include <limits>
#include <mutex>
namespace pm::features {
namespace {
std::mutex lock;std::uintptr_t title{},image_bytes{},program{},code{},page_slot{};std::array<std::uintptr_t,3> installed{};bool consent{},tail_allowed{},owned{};
std::uint32_t native_rva=mandy::kItemNativeRva,native_bytes=125,native_base_rva=0x98c1810;bool refuse_owned_allocation{};
std::array<unsigned char,32> native_expected{},donor_expected{};bool fixture_hashes{};
std::uint32_t vehicle_rva=mandy::kVehicleNativeRva,vehicle_bytes=127;std::array<unsigned char,32> vehicle_expected{};
std::uint32_t player_rva=mandy::kPlayerHandoffNativeRva,player_bytes=124;std::array<unsigned char,32> player_expected{};
struct PreserveError{DWORD saved=GetLastError();~PreserveError(){SetLastError(saved);}};
bool read(std::uintptr_t address,void* output,std::size_t size)noexcept{SIZE_T copied{};return address>=0x10000&&size&&address<=(std::numeric_limits<std::uintptr_t>::max)()-size&&ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<void*>(address),output,size,&copied)&&copied==size;}
template<class T>bool field(std::uintptr_t address,std::size_t offset,T& value)noexcept{return address<=(std::numeric_limits<std::uintptr_t>::max)()-offset&&read(address+offset,&value,sizeof(value));}
bool digest(std::uintptr_t address,std::size_t size,const char* expected)noexcept{std::array<unsigned char,256> bytes{};std::array<unsigned char,32> hash{};if(size>bytes.size()||!read(address,bytes.data(),size)||!appearance::sha256(bytes.data(),size,hash))return false;for(unsigned i=0;i<32;++i){auto nibble=[](char c){return c<='9'?c-'0':c-'a'+10;};if(hash[i]!=static_cast<unsigned char>(nibble(expected[2*i])*16+nibble(expected[2*i+1])))return false;}return true;}
bool digest_bytes(std::uintptr_t address,std::size_t size,const std::array<unsigned char,32>& expected)noexcept{std::array<unsigned char,256> bytes{};std::array<unsigned char,32> hash{};return size&&size<=bytes.size()&&read(address,bytes.data(),size)&&appearance::sha256(bytes.data(),size,hash)&&hash==expected;}
bool image_profile()noexcept{IMAGE_DOS_HEADER dos{};IMAGE_NT_HEADERS64 pe{};std::uintptr_t native_base{};return title&&image_bytes>static_cast<std::uint64_t>(native_base_rva)+8&&native_rva<image_bytes&&native_bytes<=image_bytes-native_rva&&field(title,native_base_rva,native_base)&&native_base==title&&field(title,0,dos)&&dos.e_magic==IMAGE_DOS_SIGNATURE&&dos.e_lfanew>=0&&dos.e_lfanew<3500&&field(title,static_cast<std::size_t>(dos.e_lfanew),pe)&&pe.Signature==IMAGE_NT_SIGNATURE&&pe.FileHeader.Machine==IMAGE_FILE_MACHINE_AMD64&&pe.FileHeader.TimeDateStamp==1794606036&&pe.OptionalHeader.Magic==IMAGE_NT_OPTIONAL_HDR64_MAGIC&&pe.OptionalHeader.SizeOfImage==image_bytes&&(fixture_hashes?digest_bytes(title+native_rva,native_bytes,native_expected):digest(title+native_rva,native_bytes,"17af32abaa0ef4eda5edf5cc45c2b93e49e4b1ec6cba43ad6893f67ed05c4a38"));}
bool vehicle_profile()noexcept{return vehicle_rva<image_bytes&&vehicle_bytes&&vehicle_bytes<=image_bytes-vehicle_rva&&(fixture_hashes?digest_bytes(title+vehicle_rva,vehicle_bytes,vehicle_expected):digest(title+vehicle_rva,vehicle_bytes,"4c33a4931edc3f85b82a86688cbc60b7d4e1c5ebce83028231558409ad40030c"));}
bool player_profile()noexcept{return player_rva<image_bytes&&player_bytes&&player_bytes<=image_bytes-player_rva&&(fixture_hashes?digest_bytes(title+player_rva,player_bytes,player_expected):digest(title+player_rva,player_bytes,"83e6397b0e4e40f8db005f2e939be9032dde97bd0874d66aa1950a3dc83b0bfc"));}
std::vector<std::uint8_t> thunk(bool encoded,unsigned kind){return kind==2?mandy::player_handoff_thunk(encoded):mandy::creation_thunk(encoded,kind==1);}
bool metadata(std::uintptr_t candidate,std::uintptr_t& candidate_code,std::uintptr_t& occupied_end,std::uintptr_t& imports_end,unsigned kind)noexcept{
    std::uint32_t name{},code_bytes{},types_count{},imports_count{},handle{},type_name{},layout{},closed{},base_name{},base_handle{};std::uintptr_t types{},imports{},data{},base{},type{};std::uint16_t version{};
    if(!field(candidate,0x10,name)||name!=mandy::kItemProgram||!field(candidate,0x18,version)||version!=111||!field(candidate,0xe8,candidate_code)||!field(candidate,0xf8,code_bytes)||code_bytes!=0x30528||!field(candidate,0x2c,types_count)||types_count!=4028||!field(candidate,0x30,types)||!field(candidate,0x144,imports_count)||!imports_count||imports_count>64||!field(candidate,0x148,imports)||!field(candidate,0xf0,data)||data>imports)return false;
    for(const auto pointer:{static_cast<std::uintptr_t>(candidate),candidate_code,types,imports,data})if(pointer<0x10000||pointer>=0x800000000000ull)return false;
    if(types>(std::numeric_limits<std::uintptr_t>::max)()-static_cast<std::size_t>(types_count)*136||imports>(std::numeric_limits<std::uintptr_t>::max)()-static_cast<std::size_t>(imports_count)*24||candidate_code>(std::numeric_limits<std::uintptr_t>::max)()-code_bytes)return false;
    const bool vehicle=kind==1;
    if(kind!=2){const auto token=vehicle?mandy::kVehicleTaskToken:mandy::kItemTaskToken;type=types+token*136;
    if(!field(type,0x18,type_name)||type_name!=(vehicle?mandy::kVehicleTaskName:mandy::kItemTaskName)||!field(type,0x1c,handle)||handle!=token||!field(type,0x70,layout)||layout!=(vehicle?mandy::kVehicleTaskLayout:mandy::kItemTaskLayout)||!field(type,0x34,closed)||closed!=0x8000002f||!field(type,0x20,base)||!field(base,0x18,base_name)||base_name!=0x478e07d0||!field(base,0x1c,base_handle)||base_handle!=0x8000002e)return false;} // BOOL handoff has no Task<T> relationship.
    if(fixture_hashes?!digest_bytes(candidate_code+0x1395c,32,donor_expected):!digest(candidate_code+0x1395c,32,"150164cad237c27723b14bcf272282d3985589c14b086a593386ab676783b6b0"))return false;
    imports_end=imports+static_cast<std::size_t>(imports_count)*24;
    occupied_end=(std::max)({candidate+0x150,candidate_code+code_bytes,types+static_cast<std::size_t>(types_count)*136,imports_end,data});return true;
}
bool writable_view(std::uintptr_t ptr,MEMORY_BASIC_INFORMATION& info)noexcept{return VirtualQuery(reinterpret_cast<void*>(ptr),&info,sizeof(info))&&info.State==MEM_COMMIT&&!(info.Protect&(PAGE_GUARD|PAGE_NOACCESS))&&(info.Protect==PAGE_READWRITE||info.Protect==PAGE_WRITECOPY);}
std::uintptr_t reserve(std::uintptr_t begin)noexcept{if(refuse_owned_allocation)return 0;std::uintptr_t at=(begin+65535)&~std::uintptr_t{65535};const auto end=begin+(std::min)(std::uintptr_t{UINT32_MAX},(std::numeric_limits<std::uintptr_t>::max)()-begin);for(unsigned i=0;i<4096&&at<end;++i){MEMORY_BASIC_INFORMATION info{};if(!VirtualQuery(reinterpret_cast<void*>(at),&info,sizeof(info))||!info.RegionSize)break;const auto start=reinterpret_cast<std::uintptr_t>(info.BaseAddress);if(start>(std::numeric_limits<std::uintptr_t>::max)()-info.RegionSize)break;const auto next=start+info.RegionSize;if(info.State==MEM_FREE&&next-at>=4096){if(auto* memory=VirtualAlloc(reinterpret_cast<void*>(at),4096,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE))return reinterpret_cast<std::uintptr_t>(memory);}if(next<=at)break;at=(next+65535)&~std::uintptr_t{65535};}return 0;}
}
bool configure_item_thunk(void* base,std::uint64_t bytes,bool experimental,bool allow_tail)noexcept{PreserveError error;std::lock_guard guard(lock);if(page_slot)return false;title=reinterpret_cast<std::uintptr_t>(base);image_bytes=static_cast<std::uintptr_t>(bytes);consent=experimental;tail_allowed=allow_tail;return image_profile();}
#ifdef PM_FEATURE_TEST
bool configure_item_thunk_fixture(const ItemThunkFixture& value,bool experimental,bool allow_tail)noexcept{PreserveError error;std::lock_guard guard(lock);if(page_slot&&owned)VirtualFree(reinterpret_cast<void*>(page_slot),0,MEM_RELEASE);program=code=page_slot=0;installed={};owned=false;title=reinterpret_cast<std::uintptr_t>(value.title);image_bytes=static_cast<std::uintptr_t>(value.image_bytes);consent=experimental;tail_allowed=allow_tail;native_rva=value.native_rva;native_bytes=value.native_bytes;native_base_rva=value.native_base_rva;native_expected=value.native_hash;donor_expected=value.donor_hash;fixture_hashes=true;refuse_owned_allocation=value.refuse_owned_allocation;vehicle_rva=value.vehicle_rva;vehicle_bytes=value.vehicle_bytes;vehicle_expected=value.vehicle_hash;player_rva=value.player_rva;player_bytes=value.player_bytes;player_expected=value.player_hash;return image_profile();}
#endif
std::uint32_t prepare(std::uint64_t address,unsigned kind){
    PreserveError error;std::lock_guard guard(lock);if(kind>2||!consent||!image_profile()||(kind==1&&!vehicle_profile())||(kind==2&&!player_profile()))return 0;std::uintptr_t new_code{},occupied_end{},imports_end{};if(!metadata(static_cast<std::uintptr_t>(address),new_code,occupied_end,imports_end,kind))return 0;
    std::uint8_t flags{};if(!field(static_cast<std::uintptr_t>(address),0x111,flags))return 0;const bool encoded=(flags&1)!=0;const auto bytes=thunk(encoded,kind);const unsigned index=kind;
    if(page_slot&&(program!=address||code!=new_code))return 0;
    auto page=page_slot?page_slot:reserve(new_code+0x30528);const bool new_owned=!page_slot&&page!=0;
    if(!page&&tail_allowed){
        // Victory maps the program header and its final import table through
        // different 64-KiB views. The qualified tail belongs to the import-table
        // view; comparing its AllocationBase to the header falsely rejects it.
        // Require imports to be the final measured program extent and bind the
        // tail to that exact committed writable view instead.
        MEMORY_BASIC_INFORMATION info{},imports_view{};
        if(occupied_end!=imports_end||!writable_view(occupied_end-1,info)||!writable_view(imports_end-24,imports_view)||
           info.AllocationBase!=imports_view.AllocationBase||info.BaseAddress!=imports_view.BaseAddress||
           info.RegionSize!=imports_view.RegionSize||info.Protect!=imports_view.Protect||info.Type!=imports_view.Type)return 0;
        const auto start=reinterpret_cast<std::uintptr_t>(info.BaseAddress);if(start>(std::numeric_limits<std::uintptr_t>::max)()-info.RegionSize||info.RegionSize<16384)return 0;const auto end=start+info.RegionSize;
        page=(end-12288+15)&~std::uintptr_t{15};if(page<occupied_end||page-occupied_end<4096)return 0;
        // This measured program places its import table after data/type records.
        // Keep the final 8192 bytes outside our page: the current core's
        // vehicle tail and the newer core's 2KiB task arena must not overlap
        // our full-page stability guard. Imports still need a 4KiB gap.
    }
    const auto slot=page+index*64;
    auto refuse=[&](){if(new_owned&&page)VirtualFree(reinterpret_cast<void*>(page),0,MEM_RELEASE);return 0u;};
    if(!page||page>(std::numeric_limits<std::uintptr_t>::max)()-4096||slot<=new_code||slot-new_code>UINT32_MAX)return refuse();
    MEMORY_BASIC_INFORMATION page_view{};if(!writable_view(page,page_view))return refuse();const auto page_base=reinterpret_cast<std::uintptr_t>(page_view.BaseAddress);
    if(page_base>page||page_view.RegionSize<4096||page-page_base>page_view.RegionSize-4096)return refuse();
    std::array<unsigned char,4096> expected{},first{},second{};
    for(unsigned i=0;i<installed.size();++i)if(installed[i]){if(installed[i]!=page+i*64)return refuse();const auto prior=thunk(encoded,i);std::copy(prior.begin(),prior.end(),expected.begin()+i*64);}
    if(!read(page,first.data(),first.size())||!read(page,second.data(),second.size()))return refuse();
    const auto arena=classify_thunk_arena(first,second,expected,owned||new_owned);
    if(arena==ThunkArenaState::Refused)return refuse();
    if(arena==ThunkArenaState::ClearedTail)installed.fill(0); // Only the requested slot is reinstalled below.
    if(installed[index])return static_cast<std::uint32_t>(installed[index]-code);
    HMODULE owner{};if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,reinterpret_cast<LPCWSTR>(&pm_item_thunk_prepare),&owner))return refuse();
    SIZE_T written{};if(!WriteProcessMemory(GetCurrentProcess(),reinterpret_cast<void*>(slot),bytes.data(),bytes.size(),&written)||written!=bytes.size())return refuse();
    program=static_cast<std::uintptr_t>(address);code=new_code;page_slot=page;if(new_owned)owned=true;installed[index]=slot;return static_cast<std::uint32_t>(slot-code);
}
std::uint32_t capability()noexcept{PreserveError error;std::lock_guard guard(lock);return consent&&image_profile()?1u:0u;}
std::uint32_t player_capability()noexcept{PreserveError error;std::lock_guard guard(lock);return consent&&image_profile()&&player_profile()?1u:0u;}
std::uint32_t vehicle_capability()noexcept{PreserveError error;std::lock_guard guard(lock);return consent&&image_profile()&&vehicle_profile()?1u:0u;}
}
extern "C" __declspec(dllexport) std::uint32_t pm_item_thunk_prepare(std::uint64_t program)noexcept{try{return pm::features::prepare(program,false);}catch(...){return 0;}}
extern "C" __declspec(dllexport) std::uint32_t pm_item_thunk_capability()noexcept{return pm::features::capability();}
extern "C" __declspec(dllexport) std::uint32_t pm_vehicle_thunk_prepare(std::uint64_t program)noexcept{try{return pm::features::prepare(program,true);}catch(...){return 0;}}
extern "C" __declspec(dllexport) std::uint32_t pm_vehicle_thunk_capability()noexcept{return pm::features::vehicle_capability();}

extern "C" __declspec(dllexport) std::uint32_t pm_player_handoff_thunk_prepare(std::uint64_t program)noexcept{try{return pm::features::prepare(program,2);}catch(...){return 0;}}
extern "C" __declspec(dllexport) std::uint32_t pm_player_handoff_thunk_capability()noexcept{return pm::features::player_capability();}
