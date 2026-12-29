// SPDX-License-Identifier: GPL-3.0-or-later
// Live money and police heat for GTA VI 1.0.2.1 (PE stamp 0x6AF783D4, image
// 0xB06D000). Addresses and call shapes follow Kerosene (MIT, (c) 2026 ACDevkit
// and the Kerosene contributors), src/wallet.cpp and src/heat.cpp; see
// src/trainer/live_wallet.hpp and heat_records.hpp for the upstream credits.
// Each function's first 12 bytes are compared with the recorded bytes before
// any call; every call, raw read and write is SEH-guarded in an isolated
// function, and a fault switches the feature off for the session.
#include "wallet_heat_host.hpp"
#include <bit>
#include "../trainer/live_wallet.hpp"
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <cstddef>
#include <cstring>
#include <limits>
#include <mutex>

namespace pm::features::wallet_heat {
namespace {
constexpr std::uint32_t kStamp=0x6AF783D4u;
constexpr std::uint64_t kImageBytes=0x0B06D000u;
// Wallet: the inventory walk and the game's balance getters.
constexpr std::uint32_t kInfoRva=0x0AB56E38,kPedHandleOff=0x9C,kEntityFromHandleRva=0x050AB0D0;
constexpr std::uint32_t kBankRva=0x00B7C910,kStashRva=0x00B7C990,kCashRva=0x00B7C9E0,kTotalRva=0x00B7CA30,kHudRva=0x00B7CA60;
constexpr std::uint32_t kReadyRva=0x00129270,kCurrencyDefRva=0x03338D40,kForEachRva=0x02EB7360,kItemLookupRva=0x02EB6CA0;
constexpr std::uint32_t kCopy16Rva=0x008D04C0,kNoopRva=0x00004380;
constexpr std::uint64_t kQtyOff=0x18,kDefOff=0x38,kDefHashOff=0x08,kQueryOff=0x198;
// Paying the inventory through its transaction query.
constexpr std::uint32_t kInventoryCashRva=0x00B7CA10,kPayRva=0x011FC930,kNoTransactionRva=0x0AB3CD80;
// The bank deposit: the same transaction built with the bank's slots.
constexpr std::uint32_t kNewTransactionRva=0x02EC2410,kFindSlotsRva=0x008F8C70,kMakeChangeRva=0x02EBA520,kAddChangeRva=0x015A4F20;
constexpr std::uint32_t kFreeChangeRva=0x00BFE920,kCommitRva=0x00DAABA0,kFreeRva=0x04D9C130,kNoItemIdRva=0x0ABB6900;
constexpr std::uint64_t kTxChangesOff=0x16C;constexpr std::uint32_t kSlotSize=0x38;

struct Sig {std::uint32_t rva;std::uint8_t bytes[12];};
constexpr Sig kWalletSigs[]={
    {kHudRva,{0x48,0x83,0xEC,0x48,0x48,0x8D,0x44,0x24,0x40,0x4C,0x8D,0x5C}},
    {kBankRva,{0x48,0x83,0xEC,0x28,0x48,0x8B,0x05,0x1D,0xA5,0xFD,0x09,0x48}},
    {kStashRva,{0x48,0x83,0xEC,0x28,0x48,0x8B,0x05,0x9D,0xA4,0xFD,0x09,0x48}},
    {kCashRva,{0x48,0x83,0xEC,0x28,0x48,0x8B,0x05,0x4D,0xA4,0xFD,0x09,0x48}},
    {kTotalRva,{0x48,0x83,0xEC,0x28,0x48,0x8B,0x05,0xFD,0xA3,0xFD,0x09,0x48}},
    {kReadyRva,{0x48,0x89,0xD0,0x48,0x85,0xD2,0x74,0x0A,0x89,0xCA,0x48,0x89}},
    {kCurrencyDefRva,{0x56,0x48,0x8B,0x05,0x58,0xE8,0x87,0x07,0x48,0x85,0xC0,0x74}},
    {kForEachRva,{0x41,0x56,0x56,0x57,0x53,0x48,0x81,0xEC,0xF8,0x00,0x00,0x00}},
    {kItemLookupRva,{0x56,0x57,0x66,0x85,0xD2,0x74,0x6D,0x0F,0xB7,0xD2,0xC1,0xE2}},
    {kCopy16Rva,{0x48,0x85,0xC9,0x74,0x08,0xC5,0xF8,0x10,0x02,0xC5,0xF8,0x11}},
    {kNoopRva,{0xC3,0xCC,0xCC,0xCC,0xCC,0xCC,0xCC,0xCC,0xCC,0xCC,0xCC,0xCC}},
    {kEntityFromHandleRva,{0x48,0x83,0xEC,0x28,0xE8,0x17,0x00,0x00,0x00,0x48,0x85,0xC0}},
};
constexpr Sig kPaySigs[]={
    {kInventoryCashRva,{0x48,0x85,0xC9,0x74,0x10,0xBA,0x83,0x70,0x40,0x7C,0x41,0xB8}},
    {kPayRva,{0x4D,0x85,0xC9,0x0F,0x8F,0xA7,0x7E,0xCC,0x01,0x8B,0x05,0x41}},
};
constexpr Sig kBankSigs[]={
    {kNewTransactionRva,{0x48,0x83,0xEC,0x28,0x89,0xD0,0x48,0x8D,0x54,0x24,0x27,0x44}},
    {kFindSlotsRva,{0x41,0x57,0x41,0x56,0x41,0x54,0x56,0x57,0x55,0x53,0x48,0x81}},
    {kMakeChangeRva,{0x41,0x57,0x41,0x56,0x56,0x57,0x55,0x53,0x48,0x81,0xEC,0x48}},
    {kAddChangeRva,{0x41,0x56,0x56,0x57,0x53,0x48,0x81,0xEC,0x18,0x02,0x00,0x00}},
    {kFreeChangeRva,{0x41,0x57,0x41,0x56,0x56,0x57,0x53,0x48,0x83,0xEC,0x20,0x48}},
    {kCommitRva,{0x56,0x57,0x53,0x48,0x83,0xEC,0x20,0x48,0x89,0xD6,0x49,0x8B}},
    {kFreeRva,{0xE9,0x1B,0x00,0x00,0x00,0xCC,0xCC,0xCC,0xCC,0xCC,0xCC,0xCC}},
};

using BalanceFn=std::int64_t(__fastcall*)();
using EntityFn=std::uint64_t(__fastcall*)(std::uint32_t);
using ReadyFn=std::uint32_t(__fastcall*)(std::uint32_t,std::uint64_t);
using CurrencyDefFn=void*(__fastcall*)(std::uint32_t);
using ForEachFn=void(__fastcall*)(std::uint64_t,void*,void*);
using ItemLookupFn=std::uint64_t(__fastcall*)(std::uint64_t,std::uint16_t,std::uint32_t,std::uint32_t);
using HudFn=void(__fastcall*)(std::int64_t,std::int64_t,std::int64_t,std::int64_t);
using PayFn=void(__fastcall*)(std::uint64_t,std::uint32_t*,std::uint32_t,std::int64_t,std::uint32_t,const std::uint8_t*);
using NewTransactionFn=std::uint64_t(__fastcall*)(std::uint64_t,std::uint32_t,std::uint8_t,std::uint32_t);
struct alignas(16) SlotList {std::uint32_t capacity,count;std::uint8_t* data;std::uint8_t own[4*kSlotSize];};
static_assert(offsetof(SlotList,data)==0x08&&offsetof(SlotList,own)==0x10);
using FindSlotsFn=std::uint8_t(__fastcall*)(std::uint64_t,std::uint32_t,std::int64_t,SlotList*,void*,void*);
using MakeChangeFn=void(__fastcall*)(void*,std::uint32_t,std::int64_t,const std::uint8_t*,std::uint32_t,std::uint8_t,std::uint32_t,const std::uint8_t*,std::uint64_t,std::uint8_t);
using AddChangeFn=void(__fastcall*)(std::uint64_t,void*,std::uint8_t);
using FreeChangeFn=void(__fastcall*)(void*);
using CommitFn=void(__fastcall*)(std::uint64_t,std::uint32_t*,std::uint64_t*);
using FreeFn=void(__fastcall*)(void*);
using DeleteTransactionFn=void(__fastcall*)(std::uint64_t,std::uint32_t);
// The game's in-place callback object: payload, then invoke / copy / destroy.
struct alignas(16) Callback {void* payload[10];void* invoke;void* copy;void* destroy;void* tail;};
static_assert(offsetof(Callback,invoke)==0x50&&offsetof(Callback,destroy)==0x60);
struct Collect {ItemLookupFn lookup;std::uint32_t count;std::uint64_t items[mandy::kWalletMaxStacks];};

std::mutex lock;std::uintptr_t title{};bool consent{};int wallet_state{},pay_state{},bank_state{};  // 0 unchecked, 1 usable, -1 refused

bool read(std::uintptr_t at,void* out,std::size_t n)noexcept{SIZE_T got{};return at>=0x10000&&n&&at<=(std::numeric_limits<std::uintptr_t>::max)()-n&&ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<const void*>(at),out,n,&got)&&got==n;}
bool writable(std::uintptr_t at,std::size_t n)noexcept{
    MEMORY_BASIC_INFORMATION info{};if(at<0x10000||!VirtualQuery(reinterpret_cast<const void*>(at),&info,sizeof(info)))return false;
    const auto start=reinterpret_cast<std::uintptr_t>(info.BaseAddress);
    return info.State==MEM_COMMIT&&!(info.Protect&(PAGE_GUARD|PAGE_NOACCESS))&&(info.Protect&(PAGE_READWRITE|PAGE_EXECUTE_READWRITE))&&at+n<=start+info.RegionSize;
}
bool image()noexcept{
    IMAGE_DOS_HEADER dos{};IMAGE_NT_HEADERS64 pe{};
    return title&&read(title,&dos,sizeof(dos))&&dos.e_magic==IMAGE_DOS_SIGNATURE&&dos.e_lfanew>0&&dos.e_lfanew<0x1000&&read(title+static_cast<std::uint32_t>(dos.e_lfanew),&pe,sizeof(pe))&&
        pe.Signature==IMAGE_NT_SIGNATURE&&pe.FileHeader.Machine==IMAGE_FILE_MACHINE_AMD64&&pe.FileHeader.TimeDateStamp==kStamp&&pe.OptionalHeader.SizeOfImage==kImageBytes;
}
template<std::size_t N> bool signatures(const Sig (&sigs)[N])noexcept{
    for(const auto& s:sigs){std::uint8_t now[12]{};if(!read(title+s.rva,now,sizeof(now))||std::memcmp(now,s.bytes,sizeof(now))!=0)return false;}
    return true;
}
int check(int& state,bool ok)noexcept{if(!state)state=ok?1:-1;return state;}
bool wallet_usable()noexcept{return consent&&check(wallet_state,image()&&signatures(kWalletSigs))>0;}
bool pay_usable()noexcept{return wallet_usable()&&check(pay_state,signatures(kPaySigs))>0;}
bool bank_usable()noexcept{return pay_usable()&&check(bank_state,signatures(kBankSigs))>0;}

// ---- guarded game calls: no C++ objects with destructors in these functions ----
bool guarded_balance(std::uint32_t rva,std::int64_t* out)noexcept{
    __try{*out=reinterpret_cast<BalanceFn>(title+rva)();return true;}
    __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
bool guarded_hud(std::int64_t total,std::int64_t cash,std::int64_t stash,std::int64_t bank)noexcept{
    __try{reinterpret_cast<HudFn>(title+kHudRva)(total,cash,stash,bank);return true;}
    __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
bool guarded_player(std::uint64_t* out)noexcept{
    *out=0;
    __try{
        const auto info=*reinterpret_cast<const std::uint64_t*>(title+kInfoRva);if(!info)return true;
        const auto handle=*reinterpret_cast<const std::uint32_t*>(info+kPedHandleOff);if(!handle)return true;
        *out=reinterpret_cast<EntityFn>(title+kEntityFromHandleRva)(handle);return true;
    }__except(EXCEPTION_EXECUTE_HANDLER){*out=0;return false;}
}
std::uint32_t __fastcall collect_item(void* payload,std::uint64_t element,std::uint32_t variant){
    auto* scan=*static_cast<Collect**>(payload);
    const auto list=*reinterpret_cast<const std::uint64_t*>(element+0x08);
    const auto count=*reinterpret_cast<const std::uint16_t*>(element+0x10);
    const auto item=scan->lookup(list,count,mandy::kWalletCashItem,variant);
    if(item&&scan->count<mandy::kWalletMaxStacks)scan->items[scan->count++]=item;
    return 1;
}
int guarded_collect(std::uint64_t inventory,std::uint32_t bucket,Collect* scan)noexcept{
    __try{
        const auto id=*reinterpret_cast<const std::uint32_t*>(inventory+0x0C);
        const auto storage=*reinterpret_cast<const std::uint64_t*>(inventory+0x10);
        if(!reinterpret_cast<ReadyFn>(title+kReadyRva)(id,storage))return 1;
        void* definition=reinterpret_cast<CurrencyDefFn>(title+kCurrencyDefRva)(bucket);if(!definition)return 2;
        Callback callback{};callback.payload[0]=scan;callback.invoke=reinterpret_cast<void*>(&collect_item);
        callback.copy=reinterpret_cast<void*>(title+kCopy16Rva);callback.destroy=reinterpret_cast<void*>(title+kNoopRva);
        reinterpret_cast<ForEachFn>(title+kForEachRva)(inventory,definition,&callback);return 0;
    }__except(EXCEPTION_EXECUTE_HANDLER){return 3;}
}
bool guarded_swap64(std::uint64_t at,std::int64_t expected,std::int64_t value,bool* swapped)noexcept{
    __try{*swapped=InterlockedCompareExchange64(reinterpret_cast<volatile LONG64*>(at),value,expected)==expected;return true;}
    __except(EXCEPTION_EXECUTE_HANDLER){*swapped=false;return false;}
}
struct Purse {std::uint32_t id;std::uint64_t storage,query;};
// The inventory's id, storage and transaction query, read without calling the game.
bool purse(std::uint64_t inventory,Purse& out)noexcept{
    std::uint64_t probe{};
    return read(inventory+0x0C,&out.id,4)&&read(inventory+0x10,&out.storage,8)&&read(inventory+kQueryOff,&out.query,8)&&read(out.query,&probe,8);
}
int guarded_pay(const Purse* p,std::int64_t amount)noexcept{
    __try{
        if(!reinterpret_cast<ReadyFn>(title+kReadyRva)(p->id,p->storage))return 1;
        const auto none=*reinterpret_cast<const std::uint32_t*>(title+kNoTransactionRva);std::uint32_t transaction=none;const std::uint8_t flags=0;
        reinterpret_cast<PayFn>(title+kPayRva)(p->query,&transaction,mandy::kWalletCashItem,amount,mandy::kWalletPayReason,&flags);
        return transaction!=none?0:2;
    }__except(EXCEPTION_EXECUTE_HANDLER){return 3;}
}
int guarded_bank_pay(const Purse* p,std::int64_t amount,std::int64_t* fits,std::uintptr_t base)noexcept{
    *fits=0;
    __try{
        if(!reinterpret_cast<ReadyFn>(base+kReadyRva)(p->id,p->storage))return 1;
        void* definition=reinterpret_cast<CurrencyDefFn>(base+kCurrencyDefRva)(mandy::kWalletBucketHash[1]);if(!definition)return 2;
        const auto none=*reinterpret_cast<const std::uint32_t*>(base+kNoTransactionRva);std::uint32_t transaction=none;
        std::uint64_t tx=reinterpret_cast<NewTransactionFn>(base+kNewTransactionRva)(p->query,mandy::kWalletPayReason,0,0);if(!tx)return 2;
        SlotList slots;slots.capacity=4;slots.count=0;slots.data=slots.own;
        const bool found=reinterpret_cast<FindSlotsFn>(base+kFindSlotsRva)(p->query,mandy::kWalletCashItem,amount,&slots,definition,nullptr)!=0;
        for(std::uint32_t k=0;found&&slots.data&&k<slots.count&&k<64;++k){
            const std::uint8_t* slot=slots.data+k*kSlotSize;
            const auto slot_id=*reinterpret_cast<const std::uint32_t*>(slot+0x30);const auto part=*reinterpret_cast<const std::int64_t*>(slot+0x20);
            if(!slot_id||!*reinterpret_cast<const std::uint64_t*>(slot)||!*reinterpret_cast<const std::uint64_t*>(slot+8)||part<=0||part>amount-*fits)continue;
            alignas(16) std::uint8_t change[0x200]={};alignas(16) std::uint8_t id[16];
            std::memcpy(id,reinterpret_cast<const void*>(base+kNoItemIdRva),16);
            reinterpret_cast<MakeChangeFn>(base+kMakeChangeRva)(change,mandy::kWalletCashItem,part,slot,slot_id,0,mandy::kWalletPayReason,id,0,1);
            reinterpret_cast<AddChangeFn>(base+kAddChangeRva)(tx,change,0);
            reinterpret_cast<FreeChangeFn>(base+kFreeChangeRva)(change);
            *fits+=part;
        }
        if(*reinterpret_cast<const std::uint32_t*>(tx+kTxChangesOff))reinterpret_cast<CommitFn>(base+kCommitRva)(p->query,&transaction,&tx);
        else{
            // An empty transaction is released through its own vtable; only
            // when that entry points into the title's image.
            const auto method=(*reinterpret_cast<const std::uint64_t* const*>(tx))[3];
            if(method>base+0x1000&&method<base+kImageBytes)reinterpret_cast<DeleteTransactionFn>(method)(tx,1);
        }
        if(slots.data&&slots.data!=slots.own)reinterpret_cast<FreeFn>(base+kFreeRva)(slots.data);
        if(transaction!=none)return 0;
        return found&&slots.count&&!*fits?4:2;
    }__except(EXCEPTION_EXECUTE_HANDLER){return 3;}
}

struct Engine {
    bool balance(int which,std::int64_t& out){static constexpr std::uint32_t rvas[4]{kCashRva,kBankRva,kStashRva,kTotalRva};return which>=0&&which<4&&guarded_balance(rvas[which],&out);}
    bool player(std::uint64_t& inventory){return guarded_player(&inventory);}
    int collect(std::uint64_t inventory,mandy::WalletBucket bucket,std::array<std::uint64_t,mandy::kWalletMaxStacks>& items,std::uint32_t& count){
        Collect scan{reinterpret_cast<ItemLookupFn>(title+kItemLookupRva),0,{}};
        const int r=guarded_collect(inventory,mandy::kWalletBucketHash[static_cast<int>(bucket)],&scan);
        count=scan.count;for(std::uint32_t i=0;i<scan.count;++i)items[i]=scan.items[i];return r;
    }
    bool stack(std::uint64_t item,std::uint32_t& type,std::int64_t& quantity){
        std::uint64_t definition{};return read(item+kDefOff,&definition,8)&&definition&&read(definition+kDefHashOff,&type,4)&&read(item+kQtyOff,&quantity,8);
    }
    bool swap(std::uint64_t item,std::int64_t expected,std::int64_t value,bool& swapped){
        swapped=false;if(!writable(item+kQtyOff,8))return false;return guarded_swap64(item+kQtyOff,expected,value,&swapped);
    }
    bool hud(const mandy::WalletBalances& b){return guarded_hud(b.total,b.cash,b.stash,b.bank);}
    int pay(std::uint64_t inventory,std::int64_t amount){Purse p{};return purse(inventory,p)?guarded_pay(&p,amount):1;}
    int bank_pay(std::uint64_t inventory,std::int64_t amount,std::int64_t& fits){Purse p{};return purse(inventory,p)?guarded_bank_pay(&p,amount,&fits,title):1;}
};
Engine engine;mandy::WalletCore<Engine> wallet{engine};

// Heat records can be in ordinary private allocations or anonymous XMem views.
int guarded_scan(std::uintptr_t at,std::size_t bytes,std::uint32_t* hits,int max)noexcept{
    int n=0;
    __try{
        const auto* d=reinterpret_cast<const std::uint32_t*>(at);
        for(std::size_t i=0;i+1<bytes/4&&n<max;i+=2)if(d[i+1]==mandy::kHeatTierTag&&mandy::heat_tier(d[i]))hits[n++]=static_cast<std::uint32_t>(i*4);
    }__except(EXCEPTION_EXECUTE_HANDLER){return -1;}
    return n;
}
bool guarded_peek(std::uintptr_t at,void* out,std::size_t bytes)noexcept{
    __try{std::memcpy(out,reinterpret_cast<const void*>(at),bytes);return true;}
    __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
int guarded_swap32(std::uintptr_t at,std::uint32_t want,std::uint32_t put)noexcept{
    __try{return static_cast<std::uint32_t>(InterlockedCompareExchange(reinterpret_cast<volatile LONG*>(at),static_cast<LONG>(put),static_cast<LONG>(want)))==want?0:1;}
    __except(EXCEPTION_EXECUTE_HANDLER){return 2;}
}
struct Memory {
    bool region(std::uintptr_t at,std::uintptr_t& end,bool& searchable){
        MEMORY_BASIC_INFORMATION info{};if(!VirtualQuery(reinterpret_cast<const void*>(at),&info,sizeof(info)))return false;
        end=reinterpret_cast<std::uintptr_t>(info.BaseAddress)+info.RegionSize;
        searchable=false;
        if(info.State==MEM_COMMIT&&info.Protect==PAGE_READWRITE){
            if(info.Type==MEM_PRIVATE)searchable=true;
            else if(info.Type==MEM_MAPPED){
                WIN32_MEMORY_REGION_INFORMATION region{};
                using QueryRegion=decltype(&QueryVirtualMemoryInformation);
                static const auto query=[](){
                    for(auto module:{L"kernelbase.dll",L"kernel32.dll"}){
                        const auto loaded=GetModuleHandleW(module);if(!loaded)continue;
                        if(const auto fn=GetProcAddress(loaded,"QueryVirtualMemoryInformation"))
                            return std::bit_cast<QueryRegion>(fn);
                    }
                    return QueryRegion{};
                }();
                searchable=query&&query(GetCurrentProcess(),info.BaseAddress,MemoryRegionInfo,
                    &region,sizeof(region),nullptr)&&region.MappedPageFile&&!region.MappedImage&&!region.MappedDataFile;
            }
        }
        return end>at;
    }
    int scan(std::uintptr_t at,std::size_t bytes,std::uint32_t* hits,int max){return guarded_scan(at,bytes,hits,max);}
    bool peek(std::uintptr_t at,void* out,std::size_t bytes){return guarded_peek(at,out,bytes);}
    int swap32(std::uintptr_t at,std::uint32_t want,std::uint32_t put){
        std::uintptr_t end{};bool eligible{};
        if(!region(at,end,eligible)||!eligible||end-at<4||!writable(at,4))return 1;  // never written: memory the game has since released or protected
        return guarded_swap32(at,want,put);
    }
    std::uint64_t now_us(){LARGE_INTEGER c{},f{};QueryPerformanceCounter(&c);QueryPerformanceFrequency(&f);return f.QuadPart?static_cast<std::uint64_t>(c.QuadPart)*1000000ull/static_cast<std::uint64_t>(f.QuadPart):0;}
};
Memory memory;mandy::HeatRecords<Memory> heat{memory};int heat_state{};
bool heat_usable()noexcept{return consent&&check(heat_state,image())>0&&!heat.status().faulted;}
struct PreserveError {DWORD saved=GetLastError();~PreserveError(){SetLastError(saved);}};
}
bool configure(void* base,std::uint64_t bytes,bool experimental)noexcept{
    PreserveError error;std::lock_guard guard(lock);
    if(title)return title==reinterpret_cast<std::uintptr_t>(base);
    if(!base||bytes!=kImageBytes)return false;
    title=reinterpret_cast<std::uintptr_t>(base);consent=experimental;return experimental&&image();
}
std::uint32_t capability()noexcept{
    PreserveError error;std::lock_guard guard(lock);if(wallet.faulted()||!wallet_usable())return 0;
    return 1u|(pay_usable()?2u:0u)|(bank_usable()?4u:0u);
}
int balances(std::int64_t* out)noexcept{
    PreserveError error;std::lock_guard guard(lock);if(!out)return static_cast<int>(mandy::WalletResult::Invalid);if(!wallet_usable())return static_cast<int>(mandy::WalletResult::Unsupported);
    mandy::WalletBalances b{};const auto r=wallet.balances(b);out[0]=b.cash;out[1]=b.bank;out[2]=b.stash;out[3]=b.total;return static_cast<int>(r);
}
int cash(bool absolute,std::int64_t value,std::int64_t* before,std::int64_t* after)noexcept{
    PreserveError error;std::lock_guard guard(lock);if(!before||!after)return static_cast<int>(mandy::WalletResult::Invalid);if(!wallet_usable())return static_cast<int>(mandy::WalletResult::Unsupported);
    return static_cast<int>(wallet.cash(absolute,value,*before,*after));
}
int pay(bool bank,std::int64_t amount,std::int64_t* before,std::int64_t* paid)noexcept{
    PreserveError error;std::lock_guard guard(lock);if(!before||!paid)return static_cast<int>(mandy::WalletResult::Invalid);
    if(!(bank?bank_usable():pay_usable()))return static_cast<int>(mandy::WalletResult::Unsupported);
    return static_cast<int>(bank?wallet.pay_bank(amount,*before,*paid):wallet.pay_cash(amount,*before,*paid));
}
std::uint32_t heat_capability()noexcept{PreserveError error;std::lock_guard guard(lock);return heat_usable()?1u:0u;}
int heat_request(std::uint32_t op,std::uint32_t mask)noexcept{
    PreserveError error;std::lock_guard guard(lock);if(!heat_usable()||(op!=1&&op!=2&&op!=3))return 2;
    return heat.request(static_cast<mandy::HeatOp>(op),mask);
}
void heat_step(std::uint64_t budget)noexcept{PreserveError error;std::lock_guard guard(lock);if(heat_usable())heat.step(budget>20000?20000:budget);}
std::uint32_t heat_status(mandy::HeatStatus* out,std::uint32_t bytes)noexcept{
    PreserveError error;std::lock_guard guard(lock);if(!out||bytes<sizeof(mandy::HeatStatus))return 0;*out=heat.status();return sizeof(mandy::HeatStatus);
}
}
extern "C" __declspec(dllexport) std::uint32_t pm_wallet_capability()noexcept{return pm::features::wallet_heat::capability();}
extern "C" __declspec(dllexport) int pm_wallet_balances(std::int64_t* out)noexcept{return pm::features::wallet_heat::balances(out);}
extern "C" __declspec(dllexport) int pm_wallet_cash(std::uint32_t absolute,std::int64_t value,std::int64_t* before,std::int64_t* after)noexcept{return pm::features::wallet_heat::cash(absolute!=0,value,before,after);}
extern "C" __declspec(dllexport) int pm_wallet_pay_cash(std::int64_t amount,std::int64_t* before,std::int64_t* paid)noexcept{return pm::features::wallet_heat::pay(false,amount,before,paid);}
extern "C" __declspec(dllexport) int pm_wallet_pay_bank(std::int64_t amount,std::int64_t* before,std::int64_t* paid)noexcept{return pm::features::wallet_heat::pay(true,amount,before,paid);}
extern "C" __declspec(dllexport) std::uint32_t pm_heat_capability()noexcept{return pm::features::wallet_heat::heat_capability();}
extern "C" __declspec(dllexport) int pm_heat_request(std::uint32_t op,std::uint32_t mask)noexcept{return pm::features::wallet_heat::heat_request(op,mask);}
extern "C" __declspec(dllexport) void pm_heat_step(std::uint64_t budget_us)noexcept{pm::features::wallet_heat::heat_step(budget_us);}
extern "C" __declspec(dllexport) std::uint32_t pm_heat_status(mandy::HeatStatus* out,std::uint32_t bytes)noexcept{return pm::features::wallet_heat::heat_status(out,bytes);}
