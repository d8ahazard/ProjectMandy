// SPDX-License-Identifier: GPL-3.0-or-later
// Original guarded adapter for the title's registered player-switch graph node.
#include "player_handoff_schedule_host.hpp"
#include "player_handoff_schedule_queue.hpp"
#include "../appearance/appearance.hpp"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <MinHook.h>
#include <array>
#include <atomic>
#include <cstring>
#include <limits>
#include <mutex>

namespace pm::features::handoff {
namespace {
using Node=bool(*)(void*);
using Resolve=std::uintptr_t(*)(const void*);
using Current=std::uintptr_t(*)(std::uint8_t);
using Model=std::uint64_t(*)(const void*);
using Persona=std::uint32_t(*)(std::uint8_t);
using Persistent=std::uintptr_t(*)(std::uint32_t);
using InstanceActor=std::uintptr_t(*)(std::uintptr_t);
using Coordinates=void(*)(void*,const void*,bool);
using Manager=std::uintptr_t(*)();
using Transfer=bool(*)(std::uintptr_t,std::uintptr_t,bool,bool,bool);
std::uintptr_t title{};std::uint64_t image_size{},process{};std::mutex mutex;
Queue queue;std::atomic<bool> installed{},owned_pending{};std::atomic<unsigned> callbacks{};
Node original_node{},original_predicate{};std::array<unsigned char,16> node_patch{};std::array<unsigned char,35> predicate_patch{};
thread_local bool servicing{};
struct PreserveError {DWORD value=GetLastError();~PreserveError(){SetLastError(value);}};
struct CallbackScope {CallbackScope(){++callbacks;}~CallbackScope(){--callbacks;}};
struct ServiceScope {ServiceScope(){servicing=true;}~ServiceScope(){servicing=false;}};
bool canonical(std::uintptr_t at){return at>=0x10000&&at<0x800000000000ull;}
bool read(std::uintptr_t at,void* output,std::size_t n)noexcept{SIZE_T got{};return canonical(at)&&n&&at<=(std::numeric_limits<std::uintptr_t>::max)()-n&&ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<void*>(at),output,n,&got)&&got==n;}
template<class T>bool field(std::uintptr_t at,std::size_t offset,T& value){return at<=(std::numeric_limits<std::uintptr_t>::max)()-offset&&read(at+offset,&value,sizeof(value));}
std::uint64_t creation()noexcept{FILETIME a{},b{},c{},d{};return GetProcessTimes(GetCurrentProcess(),&a,&b,&c,&d)?(static_cast<std::uint64_t>(a.dwHighDateTime)<<32)|a.dwLowDateTime:0;}
struct Span {std::uint32_t rva,bytes;const char* sha;};
constexpr Span spans[]{
 {0x21d0450,16,"5fddeee925c0a91ffe26a5b4920c6d165635bebbcc82405953650fff08cd5e67"},
 {0x21d0460,35,"fe8c1ff4743e32e2a3f0c2e314610040a8e854ba59230876fe74da1fdcf5a1a4"},
 {0x21c737b,192,"ac2b48f6b8f37c4a947068690f2bf27ac5718f79fad34960e19c73d12a3942e4"},
 {0x59aca70,33,"d033118ec2c847be6615db1170b4e1cf4d5dcdd325171bfb32363857929af9b1"},
 {0x1ca1f10,191,"004d8fba1b3515133c3c5ca9529d204335aab55e6a9d2f428a88d2702cef9fa8"},
 {0x284a940,204,"13e20070e9e9303f8cbb691710fe8abefe5f489346652cdbcd2af572efa74e0d"},
 {0x5506990,13,"6ca999be272fa0d969348428e5b08c2eba8b414c514dfade578f8c283de1e703"},
 {0x4372d0,96,"3dd3f99df98846bdae2d536629959a1d6ea32681a45eebe07aae796802d953b6"},
 {0x526e340,49,"59336f8321bfd0998098fc5ef8b09c8dae530d892c6d572e3124e2d897827ffc"},
 {0x4b0330,15,"52830b846eea50793a9cca60791b4c72f0ce2c95425a4732d9232a27e79328d4"},
 {0x20f4d80,47,"aff6c96464959960375ebcb38bd2b39c3fc9be537d06a75363007a1a0f6da183"},
 {0x1029fa0,33,"c0ad82676b5fed676d009cef776e22b74c1e2d104d96e349dc3874a114631cc9"},
 {0x4e23c00,75,"c6b348c7206b1f75ce8caf1c9f56bfc078c9370b670f300d73a0a51ff7f978b1"},
 {0x52efd90,72,"2e7c106795b0958c43689dbbd204f9e0d830fecee1bb4b12c6df199d696e4402"},
 {0xc51630,76,"9833a56096a56d705dfecccca8b6348580b378e08d716dc584df9bc8dd1ef752"},
 {0xc51680,49,"e821facb92d16eecac040b002db7eccca059b02c39a755c588e384f5797d02fc"},
 {0x4e929d0,87,"52a49cb53f550cb85f24c68eaedea8cee90830186ddc388689d741eb9a9daf77"},
 {0x5c72ef0,28,"0a6ebc8cfe3d9f2dfa03ead6d6e3fee29d523e2639a827b51dcdb0fb9ed99e52"},
 {0x350100,68,"011d51f6e0e3adadb2d2192bd03005c3aa38206d965a224ff132f05ce5eb41cb"},
 {0x350150,28,"5801debb41cb52c4a3435cfcc1a1f4f3be87bf70fa116fa53a7bf8bb6f469d8b"},
 {0x350170,49,"54774f3b863e02e0489a9b061c284f0665677e2417cf1787736625f766f99b6b"},
 {0x3501b0,67,"14fb64404342a35c12765c72f50b9fc29f0c5b44e573a7f8fe702beb543b7be0"},
 {0x350200,5,"ec7d2aa54ab353ae3e298f2752ca2bce4eae1ebdb8c1ddeefde03cd044576859"},
 {0x350210,45,"4194b0a6f12d070a57fcccaf660d4c9f2e2f0f7c218ccb22cd77723be84ff0ae"},
 {0x4dc3790,36,"c0966b9a30be3a8e8d3701be39540a20f1be2344762939b8e463b2c38a243cd3"},
 {0x4fdec90,103,"78f2503fe86178f00ac88c8db913b5005527ddd4d97a278d24dd244b69626909"}
};
bool fingerprint(const Span& span)noexcept{
 std::array<unsigned char,256> bytes{};std::array<unsigned char,32> hash{};
 if(span.bytes>bytes.size()||span.rva>=image_size||span.bytes>image_size-span.rva||!read(title+span.rva,bytes.data(),span.bytes)||!appearance::sha256(bytes.data(),span.bytes,hash))return false;
 for(unsigned i=0;i<32;++i){auto digit=[](char c){return c<='9'?c-'0':c-'a'+10;};if(hash[i]!=static_cast<unsigned char>(digit(span.sha[2*i])*16+digit(span.sha[2*i+1])))return false;}return true;
}
bool patch_intact()noexcept{
 std::array<unsigned char,16> a{};std::array<unsigned char,35> b{};std::uintptr_t native_base{};
 return installed.load(std::memory_order_acquire)&&process&&process==creation()&&field(title,0x98c1810,native_base)&&native_base_admitted(native_base,title,false)&&read(title+0x21d0450,a.data(),a.size())&&a==node_patch&&read(title+0x21d0460,b.data(),b.size())&&b==predicate_patch;
}
bool image_profile()noexcept{
 IMAGE_DOS_HEADER dos{};IMAGE_NT_HEADERS64 pe{};std::uintptr_t native_base{};
 if(!canonical(title)||image_size<=0xabbeef0||image_size>=0x40000000||!field(title,0,dos)||dos.e_magic!=IMAGE_DOS_SIGNATURE||dos.e_lfanew<0||dos.e_lfanew>3500||!field(title,static_cast<std::size_t>(dos.e_lfanew),pe)||pe.Signature!=IMAGE_NT_SIGNATURE||pe.FileHeader.Machine!=IMAGE_FILE_MACHINE_AMD64||pe.FileHeader.TimeDateStamp!=1794606036||pe.OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR64_MAGIC||pe.OptionalHeader.SizeOfImage!=image_size||!field(title,0x98c1810,native_base)||!native_base_admitted(native_base,title,true))return false;
 for(const auto& span:spans)if(!fingerprint(span))return false;return true;
}
// Exact manager accessor; no invented pending ID and no writes to its fields.
bool manager_pending(bool& pending,std::uintptr_t& manager)noexcept{
 __try{manager=reinterpret_cast<Manager>(title+0x5506990)();std::uint32_t id{};if(!canonical(manager)||!field(manager,0x10,id))return false;pending=id!=0;return true;}
 __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
struct Stamp {std::uintptr_t old_actor{},target{};std::uint32_t old_uid{},target_uid{};};
bool stamp(const Request& request,Stamp& out)noexcept{
 __try{
  if(request.process_token!=process||process!=creation()||request.expected_index!=0)return false;
  const auto resolve=reinterpret_cast<Resolve>(title+0x526e340);const auto model=reinterpret_cast<Model>(title+0xc51630);
  const auto old=resolve(&request.expected_actor),target=resolve(&request.target);
  if(!canonical(old)||!canonical(target)||old==target||reinterpret_cast<Current>(title+0x4b0330)(0)!=old)return false;
  std::uint32_t old_uid{},target_uid{};
  if(!field(old,0x9c,old_uid)||!field(target,0x9c,target_uid)||(old_uid&0x3e0000)!=0x60000||(target_uid&0x3e0000)!=0x60000)return false;
  if(model(&request.expected_actor)!=request.expected_model||model(&request.target)!=request.target_model||reinterpret_cast<Persona>(title+0x20f4d80)(0)!=request.expected_persona)return false;
  if(request.target_persona){
   const auto instance=reinterpret_cast<Persistent>(title+0x1029fa0)(target_uid);std::uintptr_t definition{},reference{};std::uint32_t persona{};
   if(!canonical_persona(request.target_persona)||!canonical(instance)||!field(instance,0x50,definition)||!field(definition,0,persona)||persona!=request.target_persona||!field(instance,0x38,reference)||!canonical(reference)||reinterpret_cast<InstanceActor>(title+0x4fdec90)(reference)!=target)return false;
  }else{
   // Same exact position getter/true flag used by the candidate pose observer.
   // Outputs are the original aligned four-float vector, not a guessed Vec3 ABI.
   alignas(16) std::array<float,4> a{},b{};
   const auto coords=reinterpret_cast<Coordinates>(title+0x350100);
   coords(a.data(),&request.expected_actor,true);coords(b.data(),&request.target,true);
   if(!fresh_pose(a,b))return false;
  }
  std::uint32_t old_again{},target_again{};
  if(resolve(&request.expected_actor)!=old||resolve(&request.target)!=target||reinterpret_cast<Current>(title+0x4b0330)(0)!=old||!field(old,0x9c,old_again)||!field(target,0x9c,target_again)||old_again!=old_uid||target_again!=target_uid)return false;
  out={old,target,old_uid,target_uid};return true;
 }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
bool same(const Stamp& a,const Stamp& b){return a.old_actor==b.old_actor&&a.target==b.target&&a.old_uid==b.old_uid&&a.target_uid==b.target_uid;}
bool invoke(const Request& request,std::uintptr_t manager,std::uintptr_t target,bool& value)noexcept{
 __try{value=reinterpret_cast<Transfer>(title+0x284a940)(manager,target,request.flags[0]!=0,request.flags[1]!=0,request.flags[2]!=0);return true;}
 __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
void service()noexcept{
 if(servicing||!owned_pending.load(std::memory_order_acquire)||!patch_intact())return;ServiceScope scope;bool pending{};std::uintptr_t manager{};
 if(!manager_pending(pending,manager)||pending)return;
 std::optional<Request> request;{std::lock_guard guard(mutex);const auto now=GetTickCount64();request=queue.claim(now);owned_pending.store(queue.pending(now),std::memory_order_release);}if(!request)return;
 Stamp first{},second{};State state=State::Refused;Reason reason=Identity;bool result=false;
 if(stamp(*request,first)&&stamp(*request,second)&&same(first,second)&&patch_intact()){
  bool again{};std::uintptr_t fresh{};
  if(manager_pending(again,fresh)&&fresh==manager&&!again){state=State::Unknown;reason=EngineFault;if(invoke(*request,manager,second.target,result)){state=State::Returned;reason=None;}}
 }
 {std::lock_guard guard(mutex);queue.finish(request->correlation,state,reason,result);}
}
bool predicate(void* context){CallbackScope scope;const bool original=original_predicate(context);if(original||!owned_pending.load(std::memory_order_acquire))return original;PreserveError error;if(!patch_intact())return original;std::lock_guard guard(mutex);const bool pending=queue.pending(GetTickCount64());owned_pending.store(pending,std::memory_order_release);return pending;}
bool node(void* context){CallbackScope scope;const bool result=original_node(context);PreserveError error;service();return result;}
bool copy_request(const Request* from,Request& to)noexcept{return from&&read(reinterpret_cast<std::uintptr_t>(from),&to,sizeof(to));}
bool copy_receipt(Receipt* output,const Receipt& receipt)noexcept{__try{if(!output)return false;std::memcpy(output,&receipt,sizeof(receipt));return true;}__except(EXCEPTION_EXECUTE_HANDLER){return false;}}
}
bool configure(void* image,std::uint64_t bytes,bool experimental)noexcept{
 PreserveError error;std::lock_guard guard(mutex);if(installed)return title==reinterpret_cast<std::uintptr_t>(image)&&image_size==bytes&&patch_intact();
 if(!experimental||callbacks.load())return false;title=reinterpret_cast<std::uintptr_t>(image);image_size=bytes;process=creation();if(!process||!image_profile())return false;queue=Queue(process);
 const auto init=MH_Initialize();if(init!=MH_OK&&init!=MH_ERROR_ALREADY_INITIALIZED)return false;
 auto* callback_target=reinterpret_cast<void*>(title+0x21d0450);auto* predicate_target=reinterpret_cast<void*>(title+0x21d0460);
 if(MH_CreateHook(callback_target,reinterpret_cast<void*>(&node),reinterpret_cast<void**>(&original_node))!=MH_OK)return false;
 if(MH_CreateHook(predicate_target,reinterpret_cast<void*>(&predicate),reinterpret_cast<void**>(&original_predicate))!=MH_OK){MH_RemoveHook(callback_target);return false;}
 HMODULE module{};
 if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,reinterpret_cast<LPCWSTR>(&node),&module)||MH_QueueEnableHook(predicate_target)!=MH_OK||MH_QueueEnableHook(callback_target)!=MH_OK||MH_ApplyQueued()!=MH_OK){MH_DisableHook(callback_target);MH_DisableHook(predicate_target);MH_RemoveHook(callback_target);MH_RemoveHook(predicate_target);return false;}
 if(!read(title+0x21d0450,node_patch.data(),node_patch.size())||!read(title+0x21d0460,predicate_patch.data(),predicate_patch.size())){MH_DisableHook(callback_target);MH_DisableHook(predicate_target);MH_RemoveHook(callback_target);MH_RemoveHook(predicate_target);return false;}
 installed.store(true,std::memory_order_release);return true;
}
bool shutdown()noexcept{
 PreserveError error;std::lock_guard guard(mutex);if(!installed)return true;if(callbacks.load())return false;queue.stop();owned_pending.store(false,std::memory_order_release);if(queue.active())return false;
 installed.store(false,std::memory_order_release);const auto a=MH_DisableHook(reinterpret_cast<void*>(title+0x21d0450));const auto b=MH_DisableHook(reinterpret_cast<void*>(title+0x21d0460));
 // The module stays pinned. Keep trampolines allocated so an already entering
 // original callback cannot execute freed code during shutdown.
 return (a==MH_OK||a==MH_ERROR_DISABLED)&&(b==MH_OK||b==MH_ERROR_DISABLED);
}
std::uint32_t capability()noexcept{PreserveError error;return patch_intact()?1u:0u;}
std::uint32_t submit(const Request* input,Receipt* output)noexcept{
 PreserveError error;Request request;if(!patch_intact()||!copy_request(input,request)||!output)return 0;
 std::lock_guard guard(mutex);const auto now=GetTickCount64();const auto receipt=queue.submit(request,now);owned_pending.store(queue.pending(now),std::memory_order_release);return copy_receipt(output,receipt)?1u:0u;
}
std::uint32_t status(std::uint64_t token,std::uint64_t correlation,Receipt* output)noexcept{
 PreserveError error;std::lock_guard guard(mutex);const auto now=GetTickCount64();const auto receipt=queue.status(token,correlation,now);owned_pending.store(queue.pending(now),std::memory_order_release);return receipt&&copy_receipt(output,*receipt)?1u:0u;
}
}
extern "C" __declspec(dllexport) std::uint32_t pm_player_handoff_schedule_capability()noexcept{return pm::features::handoff::capability();}
extern "C" __declspec(dllexport) std::uint32_t pm_player_handoff_schedule(const mandy::PlayerHandoffScheduleRequest* request,mandy::PlayerHandoffScheduleReceipt* receipt)noexcept{return pm::features::handoff::submit(request,receipt);}
extern "C" __declspec(dllexport) std::uint32_t pm_player_handoff_schedule_status(std::uint64_t token,std::uint64_t correlation,mandy::PlayerHandoffScheduleReceipt* receipt)noexcept{return pm::features::handoff::status(token,correlation,receipt);}
extern "C" __declspec(dllexport) std::uint32_t pm_player_handoff_schedule_shutdown()noexcept{return pm::features::handoff::shutdown()?1u:0u;}
