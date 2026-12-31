#include "clothing_leaf_bridge.hpp"
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <memory>
#include <mutex>
namespace pm::appearance::leaf {
namespace {std::mutex mutex;std::unique_ptr<Bridge> bridge;
struct PreserveError {DWORD saved=GetLastError();~PreserveError(){SetLastError(saved);}};
bool output(void* out,const Descriptor& value)noexcept{if(!out)return false;__try{std::memcpy(out,&value,12);return true;}__except(EXCEPTION_EXECUTE_HANDLER){return false;}}
template<class Fn> int action(Fn&& fn)noexcept{PreserveError error;std::lock_guard lock(mutex);if(!bridge)return 2;try{return fn(*bridge);}catch(...){bridge->poison();return 6;}}
template<class Fn> std::uint32_t inspect(Fn&& fn,std::uint32_t missing=UINT32_MAX)noexcept{PreserveError error;std::lock_guard lock(mutex);if(!bridge)return missing;try{return fn(*bridge);}catch(...){return missing;}}
}
bool configure_backend(Backend backend)noexcept{PreserveError error;std::lock_guard lock(mutex);if(bridge&&bridge->busy())return false;try{bridge=std::make_unique<Bridge>(std::move(backend));return bridge->capable();}catch(...){bridge.reset();return false;}}
int prepare(std::uint64_t ped,std::uint32_t key,std::uint32_t state,void* out,bool hairstyle=false)noexcept{return action([&](Bridge& current){Descriptor desc{};if(!output(out,desc))return 3;const auto result=current.prepare(ped,key,state,desc,hairstyle);if(!result&&!output(out,desc)){current.poison();return 6;}return result;});}
}
extern "C" __declspec(dllexport) std::uint32_t pm_clothing_leaf_capability()noexcept{return pm::appearance::leaf::inspect([](auto& b){return b.capable()?1u:0u;},0);}
extern "C" __declspec(dllexport) int pm_prepare_clothing_leaf(std::uint64_t ped,std::uint32_t key,std::uint32_t state,void* out)noexcept{return pm::appearance::leaf::prepare(ped,key,state,out);}
extern "C" __declspec(dllexport) int pm_prepare_hairstyle_leaf(std::uint64_t ped,std::uint32_t key,std::uint32_t state,void* out)noexcept{return pm::appearance::leaf::prepare(ped,key,state,out,true);}
extern "C" __declspec(dllexport) std::uint32_t pm_clothing_leaf_owned(std::uint64_t low,std::uint32_t high)noexcept{return pm::appearance::leaf::inspect([&](auto& b){return b.owned(low,high)?1u:0u;},0);}
extern "C" __declspec(dllexport) std::uint32_t pm_clothing_leaf_definitions(std::uint64_t low,std::uint32_t high)noexcept{return pm::appearance::leaf::inspect([&](auto& b){return static_cast<std::uint32_t>(b.definitions(low,high));});}
extern "C" __declspec(dllexport) int pm_merge_clothing_leaf(std::uint64_t ped,std::uint64_t low,std::uint32_t high)noexcept{return pm::appearance::leaf::action([&](auto& b){return b.merge(ped,low,high);});}
extern "C" __declspec(dllexport) std::uint32_t pm_clothing_leaf_verified(std::uint64_t low,std::uint32_t high)noexcept{return pm::appearance::leaf::inspect([&](auto& b){return b.verified(low,high);});}
extern "C" __declspec(dllexport) std::uint32_t pm_clothing_leaf_attached(std::uint64_t low,std::uint32_t high)noexcept{return pm::appearance::leaf::inspect([&](auto& b){return b.attached(low,high);});}
extern "C" __declspec(dllexport) int pm_release_clothing_leaf(std::uint64_t low,std::uint32_t high)noexcept{return pm::appearance::leaf::action([&](auto& b){return b.release(low,high);});}
extern "C" __declspec(dllexport) int pm_abandon_clothing_leaf(std::uint64_t low,std::uint32_t high)noexcept{return pm::appearance::leaf::action([&](auto& b){return b.abandon(low,high);});}
