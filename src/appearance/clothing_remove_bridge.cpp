#include "clothing_remove_bridge.hpp"
#include "appearance.hpp"
#include "persona_snapshot.hpp"
#include "composition_bridge.hpp"
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <memory>
#include <mutex>
namespace pm::appearance::remove_clothing {
namespace {
std::mutex access;std::unique_ptr<Bridge> bridge;
struct PreserveError{DWORD value=GetLastError();~PreserveError(){SetLastError(value);}};
constexpr unsigned nibble(char c){return c<='9'?c-'0':c-'a'+10;}
constexpr auto digest(const char* p){std::array<unsigned char,32> out{};for(unsigned i=0;i<32;++i)out[i]=static_cast<unsigned char>(nibble(p[i*2])*16+nibble(p[i*2+1]));return out;}
struct Span{std::uint32_t rva,size;std::array<unsigned char,32> hash;};
constexpr std::array<Span,4> spans{{
{0x19e50c0,70,digest("5f6fb0e8bfd9c03b082b166037a59d12cb0164040ba83f6ec1041d124f92b80d")},
{0x39989b0,162,digest("dd455158f813039bd163bc735826d95ee8c9c8bde664616baa4d685551367a55")},
{0x27a9bc0,331,digest("2240ef408c688f11cb125497d38498358db7ccdcee34afab389b6cf88d0e1fef")},
{0x2798b60,1720,digest("94026d9036733345b834a4374b7780714746091bd5e8d3a675267839d9066d46")}}};
bool read(std::uintptr_t at,void* out,std::size_t n)noexcept{if(at<0x10000||!n||at>UINTPTR_MAX-n)return false;SIZE_T done=0;return ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<void*>(at),out,n,&done)!=0&&done==n;}
bool fingerprints(std::uintptr_t base,std::uint64_t size)noexcept{
    for(const auto& span:spans){if(span.rva>size||span.size>size-span.rva||base>UINTPTR_MAX-span.rva)return false;
        MEMORY_BASIC_INFORMATION page{};const auto at=base+span.rva;
        if(!VirtualQuery(reinterpret_cast<void*>(at),&page,sizeof(page))||page.State!=MEM_COMMIT||(page.Protect&(PAGE_GUARD|PAGE_NOACCESS))||!(page.Protect&(PAGE_EXECUTE|PAGE_EXECUTE_READ|PAGE_EXECUTE_READWRITE|PAGE_EXECUTE_WRITECOPY)))return false;
        std::array<unsigned char,2048> bytes{};std::array<unsigned char,32> hash{};if(!read(at,bytes.data(),span.size)||!sha256(bytes.data(),span.size,hash)||hash!=span.hash)return false;
    }return true;
}
bool observe_capture(std::uintptr_t base,std::uint64_t size,std::uint64_t ped,const leaf::Subject& before,leaf::Subject& out){
    out={};if(!base||size>UINT32_MAX||size<4096)return false;
    IMAGE_DOS_HEADER dos{};IMAGE_NT_HEADERS64 nt{};
    if(!read(base,&dos,sizeof(dos))||dos.e_magic!=IMAGE_DOS_SIGNATURE||dos.e_lfanew<0||dos.e_lfanew>3500||!read(base+dos.e_lfanew,&nt,sizeof(nt))||nt.Signature!=IMAGE_NT_SIGNATURE||nt.FileHeader.TimeDateStamp!=1794606036||nt.FileHeader.Machine!=IMAGE_FILE_MACHINE_AMD64||nt.OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR64_MAGIC||nt.OptionalHeader.SizeOfImage!=size)return false;
    const SelectionReader reader=[](std::uint64_t at,void* data,std::size_t n){return read(static_cast<std::uintptr_t>(at),data,n);};
    SelectionSnapshot selected;PersonaSnapshot persona;std::string why;
    if(!capture_selection(reader,{base,size,true},ped,selected,why)||!capture_persona(reader,{base,size,true},ped,persona,why)||persona.handle!=selected.handle)return false;
    struct Header{std::uint32_t capacity,count;std::uint64_t pointer;bool operator==(const Header&)const=default;};Header owners{},again{};
    if(!read(selected.component+0x150,&owners,sizeof(owners))||owners.count>owners.capacity||owners.capacity>64||owners.count>24||!read(selected.component+0x150,&again,sizeof(again))||again!=owners)return false;
    out.ped=ped;out.handle=persona.handle;out.model=persona.model;out.persona=persona.persona;out.selector=persona.selector;out.owners=owners.count;out.count=static_cast<std::uint32_t>(selected.parts.size());
    for(std::uint32_t i=0;i<out.count;++i){const auto p=selected.parts[i];bool known=false;
        for(std::uint32_t j=0;j<before.count;++j)if(before.parts[j].key==p.key&&before.parts[j].state==p.state&&before.parts[j].category==p.category){out.parts[i]=before.parts[j];known=true;break;}
        if(!known)out.parts[i]={p.key,p.state,p.category,composition::classify_category(p.category)};
    }
    return true;
}
int invoke(std::uintptr_t fn,std::uint32_t handle,std::uint32_t key)noexcept{using Fn=void(*)(std::uint32_t,std::uint32_t,std::uint32_t);__try{reinterpret_cast<Fn>(fn)(handle,key,0);return 0;}__except(EXCEPTION_EXECUTE_HANDLER){return 6;}}
}
bool configure_backend(Backend backend)noexcept{PreserveError error;std::lock_guard lock(access);if(bridge&&bridge->busy())return false;try{bridge=std::make_unique<Bridge>(std::move(backend));return bridge->capable();}catch(...){bridge.reset();return false;}}
bool configure_runtime(void* image,std::uint64_t size,bool consent,leaf::RecoveryHooks hooks)noexcept{
    try{const auto base=reinterpret_cast<std::uintptr_t>(image);auto subject=leaf::native_backend(image,size,consent,std::move(hooks));const auto qualified=subject.qualified;
        subject.qualified=[base,size,qualified](){return qualified&&qualified()&&fingerprints(base,size);};
        return configure_backend({std::move(subject),[base](std::uint32_t handle,std::uint32_t key){return invoke(base+spans[0].rva,handle,key);},[base,size](auto ped,const auto& before,auto& out){return observe_capture(base,size,ped,before,out);}});
    }catch(...){return false;}
}
std::uint32_t capability()noexcept{PreserveError error;std::lock_guard lock(access);try{return bridge&&bridge->capable()?1u:0u;}catch(...){return 0;}}
int begin(std::uint64_t ped,std::uint32_t key,std::uint32_t state)noexcept{PreserveError error;std::lock_guard lock(access);try{return bridge?bridge->begin(ped,key,state):2;}catch(...){return bridge&&bridge->busy()?6:3;}}
std::uint32_t observe()noexcept{PreserveError error;std::lock_guard lock(access);try{return bridge?bridge->observe():UINT32_MAX;}catch(...){return UINT32_MAX;}}
int finish(bool recovery)noexcept{PreserveError error;std::lock_guard lock(access);try{return bridge?bridge->finish(recovery):2;}catch(...){return 6;}}
}
extern "C" __declspec(dllexport) std::uint32_t pm_clothing_remove_registered_capability()noexcept{return pm::appearance::remove_clothing::capability();}
extern "C" __declspec(dllexport) int pm_begin_clothing_remove(std::uint64_t ped,std::uint32_t key,std::uint32_t state)noexcept{return pm::appearance::remove_clothing::begin(ped,key,state);}
extern "C" __declspec(dllexport) std::uint32_t pm_observe_clothing_remove()noexcept{return pm::appearance::remove_clothing::observe();}
extern "C" __declspec(dllexport) int pm_finish_clothing_remove(std::uint32_t recovery)noexcept{return recovery<=1?pm::appearance::remove_clothing::finish(recovery!=0):3;}
