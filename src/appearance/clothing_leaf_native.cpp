#include "clothing_leaf_native.hpp"
#include "composition_bridge.hpp"
#include "appearance.hpp"
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <memory>
#include <limits>
namespace pm::appearance::leaf {
namespace {
using composition::Span;
constexpr unsigned nibble(char c){return c<='9'?c-'0':c-'a'+10;}
constexpr std::array<unsigned char,32> digest(const char* p){std::array<unsigned char,32> out{};for(unsigned i=0;i<32;++i)out[i]=static_cast<unsigned char>(nibble(p[i*2])*16+nibble(p[i*2+1]));return out;}
constexpr std::array<Span,13> native_spans{{
 {0xb46a10,1812,digest("3e125587a5b2be32fb29b2d6c88dbcca26a24643a4bb9d22dde05f32d73f75c4")},
 {0xc3c670,356,digest("9bf33b71d2cb1ba1366b347651b2600cd8c89ca12132e91bb5703e9a61e303aa")},
 {0xb47170,88,digest("645ea68926b8b206de771881c3224d2745035616c080a9f183ef40173ab2183c")},
 {0x19e4e60,151,digest("cd35a9fb4a451cea198653cd79d96e9a13b705009b6a2bc760c68bb522105902")},
 {0xcfb6f0,74,digest("04a75c8661651a99d4703a6ec5b4fcf6f605bb528766954309c137e27b818385")},
 {0x27749a0,153,digest("b2b66b79df885b1d44b7caecb47ed8926a8801739e3c9577f4b0ee3f0d8a042a")},
 {0xf9f000,272,digest("f5fd3bb0bd81be966605425b074e8cc7df8ed3f7544f22c40d2d95f3d8b3ad33")},
 {0xf9eef0,272,digest("d2c03da054aedbab842198e67f5540556fa393dc1b2801736b19284081b21e13")},
 {0xf9ee00,239,digest("d473d08920ae2012287111ce2fc8b0fe3cf768273e6c858d133d0c1061e068e3")},
 {0xf9ecf0,272,digest("7e6e281124992c5949e11d2171574aaeab0265b82e32ee48c2b4df126901e78e")},
 {0x1029fa0,33,digest("c0ad82676b5fed676d009cef776e22b74c1e2d104d96e349dc3874a114631cc9")},
 {0x4e23c00,256,digest("1af5747b1362455a249e0580d7b6daf9b695bcb78608eed5b664423f94eec43d")},
 {0x52efd90,256,digest("96f1361ece55bbe47c8b902889122f3b8d49074d8a1edf8b3db5890d04688b43")}
}};
bool copy(std::uintptr_t at,void* out,std::size_t bytes)noexcept{
    if(at<0x10000||!out||!bytes||at>UINTPTR_MAX-bytes)return false;
    SIZE_T done=0;return ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<void*>(at),out,bytes,&done)!=0&&done==bytes;
}
using Acquire=void*(*)(const Descriptor*,std::uint32_t,const void*,const void*);
Acquisition native_acquire(std::uintptr_t call,Descriptor desc)noexcept{
    alignas(16) const std::array<float,4> origin{};
    __try{const auto resource=reinterpret_cast<std::uintptr_t>(reinterpret_cast<Acquire>(call)(&desc,0x1d,origin.data(),nullptr));return {resource?0:5,resource};}
    __except(EXCEPTION_EXECUTE_HANDLER){return {6,0};}
}
int native_dispose(std::uintptr_t call,Descriptor desc)noexcept{using Fn=void(*)(const Descriptor*);__try{reinterpret_cast<Fn>(call)(&desc);return 0;}__except(EXCEPTION_EXECUTE_HANDLER){return 6;}}
int native_merge(std::uintptr_t call,std::uint64_t ped,Descriptor desc)noexcept{
    using Fn=bool(*)(void*,const Descriptor*,std::uint8_t,void*,const transient::EmptyCapture*,const transient::EmptyCapture*);
    const transient::EmptyCapture a{},b{};__try{return reinterpret_cast<Fn>(call)(reinterpret_cast<void*>(ped),&desc,1,nullptr,&a,&b)?0:5;}__except(EXCEPTION_EXECUTE_HANDLER){return 6;}
}
bool native_cache_key(std::uintptr_t call,const Descriptor& desc,std::array<std::uint32_t,2>& out)noexcept{using Fn=void(*)(std::uint32_t*,const Descriptor*);__try{reinterpret_cast<Fn>(call)(out.data(),&desc);return true;}__except(EXCEPTION_EXECUTE_HANDLER){return false;}}
std::uintptr_t native_persona_component(std::uintptr_t call,std::uint32_t handle)noexcept{using Fn=void*(*)(std::uint32_t);__try{return reinterpret_cast<std::uintptr_t>(reinterpret_cast<Fn>(call)(handle));}__except(EXCEPTION_EXECUTE_HANDLER){return 0;}}
struct Header{std::uint32_t capacity{},count{};std::uintptr_t pointer{};bool operator==(const Header&)const=default;};static_assert(sizeof(Header)==16);
struct Native {
    std::uintptr_t base{};std::uint64_t size{};bool consent{};RecoveryHooks recovery;Subject reserved{};
    bool qualified()const{
        if(!consent||!base||size>UINT32_MAX||!recovery.reserve||!recovery.finish||pm_composition_capability()!=1||pm_composition_source_bytes_v2()!=24)return false;
        IMAGE_DOS_HEADER dos{};IMAGE_NT_HEADERS64 nt{};
        if(!copy(base,&dos,sizeof(dos))||dos.e_magic!=IMAGE_DOS_SIGNATURE||dos.e_lfanew<0||dos.e_lfanew>3500||!copy(base+dos.e_lfanew,&nt,sizeof(nt))||nt.Signature!=IMAGE_NT_SIGNATURE||nt.FileHeader.Machine!=IMAGE_FILE_MACHINE_AMD64||nt.OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR64_MAGIC||nt.FileHeader.TimeDateStamp!=1794606036||nt.OptionalHeader.SizeOfImage!=size)return false;
        for(const auto& span:native_spans){
            if(span.rva>size||span.bytes>size-span.rva)return false;MEMORY_BASIC_INFORMATION info{};
            if(!VirtualQuery(reinterpret_cast<void*>(base+span.rva),&info,sizeof(info))||info.State!=MEM_COMMIT||(info.Protect&(PAGE_GUARD|PAGE_NOACCESS))||!(info.Protect&(PAGE_EXECUTE|PAGE_EXECUTE_READ|PAGE_EXECUTE_READWRITE|PAGE_EXECUTE_WRITECOPY)))return false;
            std::array<unsigned char,2048> bytes{};std::array<unsigned char,32> hash{};
            if(!copy(base+span.rva,bytes.data(),span.bytes)||!sha256(bytes.data(),span.bytes,hash)||hash!=span.hash)return false;
        }
        std::array<std::int32_t,4> dispatch{};if(0x6750b10+16>size||!copy(base+0x6750b10,dispatch.data(),16))return false;
        constexpr std::array<std::uint32_t,4> cases{0x1d,0x3e,0x28,0x33};
        for(unsigned i=0;i<4;++i)if(static_cast<std::int64_t>(0x6750b10)+dispatch[i]!=static_cast<std::int64_t>(0xcfb6f0)+cases[i])return false;
        return true;
    }
    bool metadata(std::uint32_t key,std::uint32_t state,Part& out)const{composition::Part part{};if(pm_composition_lookup(key,state,&part)||!part.registered||part.kind>3)return false;out={part.key,part.state,part.category,part.kind};return true;}
    bool batch_metadata(std::span<const Part> input,std::span<Part> out)const{
        if(input.size()!=out.size()||input.size()>128)return false;if(input.empty())return true;
        std::array<composition::MetadataQuery,128> queries{};std::array<composition::Part,128> parts{};
        for(std::size_t i=0;i<input.size();++i)queries[i]={input[i].key,input[i].state};
        if(pm_composition_lookup_batch(queries.data(),static_cast<std::uint32_t>(input.size()),parts.data()))return false;
        for(std::size_t i=0;i<input.size();++i)if(!parts[i].registered||parts[i].key!=input[i].key||parts[i].state!=input[i].state||parts[i].kind>3)return false;
        for(std::size_t i=0;i<input.size();++i)out[i]={parts[i].key,parts[i].state,parts[i].category,parts[i].kind};return true;
    }
    bool identity(std::uint64_t ped,std::uint32_t handle,Subject& out)const{
        std::uintptr_t info=0,again=0;std::uint64_t model=0,model_again=0;
        if(!copy(static_cast<std::uintptr_t>(ped)+0x20,&info,8)||info>UINTPTR_MAX-0x68||!copy(info+0x60,&model,8)||!model)return false;
        const auto component=native_persona_component(base+0x1029fa0,handle);std::uintptr_t record=0,record_again=0;std::uint32_t persona=0,selector=0,persona_again=0,selector_again=0;
        if(!component||component>UINTPTR_MAX-0x58||!copy(component+0x50,&record,8)||record>UINTPTR_MAX-0x18||!copy(record,&persona,4)||!persona||!copy(record+0x14,&selector,4))return false;
        if(!copy(static_cast<std::uintptr_t>(ped)+0x20,&again,8)||again!=info||!copy(info+0x60,&model_again,8)||model_again!=model||
            native_persona_component(base+0x1029fa0,handle)!=component||!copy(component+0x50,&record_again,8)||record_again!=record||!copy(record,&persona_again,4)||persona_again!=persona||!copy(record+0x14,&selector_again,4)||selector_again!=selector)return false;
        out.ped=ped;out.handle=handle;out.model=model;out.persona=persona;out.selector=selector;return true;
    }
    bool capture(std::uint64_t ped,bool sources,Subject& out)const{
        out={};if(!qualified())return false;SelectionSnapshot snap;std::string why;
        const SelectionReadProfile profile{base,size,true,0xabbeecc,0xabbeed8,0xabbeee8};
        if(!capture_selection([](auto at,auto* target,auto bytes){return copy(static_cast<std::uintptr_t>(at),target,bytes);},profile,ped,snap,why)||snap.parts.size()>128||!identity(ped,snap.handle,out))return false;
        Header owners{},check{};if(!copy(snap.component+0x150,&owners,16)||owners.count>owners.capacity||owners.capacity>64||owners.count>24)return false;out.owners=owners.count;
        out.count=static_cast<std::uint32_t>(snap.parts.size());std::array<Part,128> queries{};
        for(std::uint32_t i=0;i<out.count;++i)queries[i]={snap.parts[i].key,snap.parts[i].state,snap.parts[i].category,0};
        std::array<composition::OwnedPartObservation,128> observed{};std::uint32_t observed_count=0;
        if(pm_observe_owned_appearance(ped,observed.data(),128,&observed_count)||observed_count!=out.count||
           !owned_baseline_metadata({queries.data(),out.count},{observed.data(),observed_count},{out.parts.data(),out.count}))return false;
        for(std::uint32_t i=0;i<out.count;++i)if(out.parts[i].category!=snap.parts[i].category)return false;
        if(sources){if(pm_capture_targeted_sources(ped,out.sources.data(),128,&out.source_count)||out.source_count!=out.count)return false;
            for(std::uint32_t i=0;i<out.source_count;++i){const auto& row=out.sources[i];const auto found=std::find_if(observed.begin(),observed.begin()+observed_count,[&](const auto& value){return value.source.key==row.key;});if(found==observed.begin()+observed_count||found->source!=row)return false;}}
        Subject after{};return copy(snap.component+0x150,&check,16)&&check==owners&&identity(ped,snap.handle,after)&&after.model==out.model&&after.persona==out.persona&&after.selector==out.selector;
    }
    bool automatic_resolution(const Subject& before,const Subject& after)const{
        if(!resolution_mismatches_only(before,after)||!qualified())return false;
        Subject current=after;
        // Ordinary exact readbacks never reach this path. An actual mismatch
        // requires fresh target-bound Source24, not a category/body-name hint.
        if(current.source_count!=current.count){
            current.sources={};current.source_count=0;
            if(pm_capture_targeted_sources(current.ped,current.sources.data(),128,&current.source_count)||current.source_count!=current.count)return false;
        }
        for(std::uint32_t i=0;i<current.count;++i){unsigned matches=0;const auto part=current.parts[i];
            for(std::uint32_t j=0;j<current.source_count;++j){const auto row=current.sources[j];
                matches+=row.key==part.key&&row.selected_state==part.state&&row.category==part.category;
            }if(matches!=1)return false;
        }
        std::array<Part,5> old_queries{},new_queries{},old_metadata{},new_metadata{};
        for(std::size_t i=0;i<resolution_keys.size();++i){
            unsigned a=0,b=0;
            for(std::uint32_t j=0;j<before.count;++j)if(before.parts[j].key==resolution_keys[i]){old_queries[i]=before.parts[j];++a;}
            for(std::uint32_t j=0;j<current.count;++j)if(current.parts[j].key==resolution_keys[i]){new_queries[i]=current.parts[j];++b;}
            if(a!=1||b!=1)return false;
        }
        if(!batch_metadata(old_queries,old_metadata)||!batch_metadata(new_queries,new_metadata)||
           !measured_resolution(before,current,old_metadata,new_metadata))return false;
        Subject actual{};
        return identity(current.ped,current.handle,actual)&&actual.model==current.model&&
            actual.persona==current.persona&&actual.selector==current.selector;
    }
    bool cached(Descriptor desc,std::uintptr_t& resource)const{
        std::array<std::uint32_t,2> key{};if(!native_cache_key(base+0xb47170,desc,key))return false;
        std::uint32_t groups=0;std::uintptr_t data=0;if(!copy(base+0x7895a20,&groups,4)||!copy(base+0x7895a28,&data,8)||!groups||groups>8192||(groups&(groups-1)))return false;
        if(data>UINTPTR_MAX-static_cast<std::size_t>(groups)*272)return false;
        auto index=(key[0]>>7)&(groups-1);resource=0;
        for(std::uint32_t n=0;n<groups;++n,index=(index+1)&(groups-1)){
            std::array<unsigned char,272> a{},b{};const auto at=data+static_cast<std::size_t>(index)*272;if(!copy(at,a.data(),272))return false;bool empty=false;unsigned matches=0;
            for(unsigned slot=0;slot<16;++slot){empty|=a[slot]==0x80;if(a[slot]!=(key[0]&127))continue;std::uint32_t k=0,s=0;std::memcpy(&k,a.data()+16+slot*16,4);std::memcpy(&s,a.data()+20+slot*16,4);if(k==key[0]&&s==key[1]){++matches;std::memcpy(&resource,a.data()+24+slot*16,8);}}
            std::uint32_t ga=0;std::uintptr_t da=0;
            if(!copy(at,b.data(),272)||a!=b||!copy(base+0x7895a20,&ga,4)||!copy(base+0x7895a28,&da,8)||ga!=groups||da!=data)return false;
            if(matches)return matches==1&&resource!=0;if(empty)return false;
        }return false;
    }
    bool resource_identity(Descriptor desc,std::uintptr_t resource)const{
        std::uintptr_t found=0;Descriptor actual{};
        if(!cached(desc,found)||found!=resource||resource>UINTPTR_MAX-0x480||!copy(resource+0x3e0,&actual,12)||actual.key!=desc.key||actual.state!=desc.state||(actual.flags&0xff00ffff)!=0xff000401)return false;
        const auto mask=(actual.flags>>16)&0xff;return mask==1||mask==3||mask==7||mask==15;
    }
    Definition definition(Descriptor desc,std::uintptr_t resource,Part target)const{
        if(!qualified()||!resource_identity(desc,resource))return Definition::Invalid;std::uint8_t ready=0;if(!copy(resource+0x39,&ready,1))return Definition::Invalid;if((ready&15)!=15)return Definition::Pending;
        Header a{},b{};if(!copy(resource+0x270,&a,16)||a.capacity>4096||a.count>a.capacity||(a.capacity&&!a.pointer))return Definition::Invalid;
        if(!a.count){return copy(resource+0x270,&b,16)&&a==b&&resource_identity(desc,resource)&&copy(resource+0x39,&ready,1)&&(ready&15)==15?Definition::Empty:Definition::Pending;}
        if(a.count!=1)return Definition::Invalid;
        std::array<unsigned char,128> part{},again{};if(!copy(a.pointer,part.data(),128))return Definition::Invalid;std::uint32_t key=0,state=0,category=0;
        std::memcpy(&key,part.data()+0x50,4);std::memcpy(&state,part.data()+0x3c,4);std::memcpy(&category,part.data()+0x54,4);
        if(key!=target.key||state!=target.state||category!=target.category||(target.kind!=2&&!hair(target))||!copy(a.pointer,again.data(),128)||again!=part||!copy(resource+0x270,&b,16)||a!=b||!resource_identity(desc,resource)||!copy(resource+0x39,&ready,1)||(ready&15)!=15)return Definition::Invalid;
        return Definition::Exact;
    }
    std::uint32_t attached(std::uint64_t ped,Descriptor desc,std::uintptr_t resource)const{
        if(!qualified()||!resource_identity(desc,resource))return UINT32_MAX;Subject current{};if(!capture(ped,false,current)||current.handle!=reserved.handle||current.model!=reserved.model||current.persona!=reserved.persona||current.selector!=reserved.selector)return UINT32_MAX;
        SelectionSnapshot snap,last;std::string why;const SelectionReadProfile profile{base,size,true,0xabbeecc,0xabbeed8,0xabbeee8};const auto read=[](auto at,auto* out,auto bytes){return copy(static_cast<std::uintptr_t>(at),out,bytes);};
        if(!capture_selection(read,profile,ped,snap,why))return UINT32_MAX;std::uint8_t lock=1,stage=0,needed=0;Header owners{},owners_again{},actors{},actors_again{};
        if(!copy(snap.component+0x350,&lock,1)||lock||!copy(snap.component+0x2f0,&stage,1)||stage>3||!copy(snap.component+0x150,&owners,16)||owners.count>24||owners.count>owners.capacity||owners.capacity>64)return UINT32_MAX;
        std::array<std::uintptr_t,24> owner{},owner2{};if(owners.count&&!copy(owners.pointer,owner.data(),owners.count*8u))return UINT32_MAX;
        const auto count=std::count(owner.begin(),owner.begin()+owners.count,resource);if(count>1)return UINT32_MAX;if(!count)return 0;
        constexpr std::array<std::uint32_t,4> offsets{0x440,0x450,0x28,0x410};constexpr std::array<unsigned char,4> masks{15,7,3,1};const auto at=resource+offsets[stage];
        if(!copy(at,&actors,16)||actors.count>actors.capacity||actors.capacity>4096)return UINT32_MAX;
        std::array<std::uintptr_t,4096> actor{},actor2{};if(actors.count&&!copy(actors.pointer,actor.data(),actors.count*8u))return UINT32_MAX;
        const bool reverse=std::find(actor.begin(),actor.begin()+actors.count,static_cast<std::uintptr_t>(ped))!=actor.begin()+actors.count;
        if(!copy(resource+0x38,&needed,1)||(needed&masks[stage])!=masks[stage])return UINT32_MAX;
        const auto expected_stage=stage;const auto expected_needed=needed;
        if(!copy(snap.component+0x150,&owners_again,16)||owners_again!=owners||(owners.count&&!copy(owners.pointer,owner2.data(),owners.count*8u))||owner!=owner2||
            !copy(at,&actors_again,16)||actors_again!=actors||(actors.count&&!copy(actors.pointer,actor2.data(),actors.count*8u))||actor!=actor2||
            !copy(snap.component+0x350,&lock,1)||lock||!copy(snap.component+0x2f0,&stage,1)||stage!=expected_stage||!copy(resource+0x38,&needed,1)||needed!=expected_needed||!resource_identity(desc,resource)||
            !capture_selection(read,profile,ped,last,why)||last.component!=snap.component||last.handle!=snap.handle)return UINT32_MAX;
        Subject after{};if(!identity(ped,current.handle,after)||after.model!=current.model||after.persona!=current.persona||after.selector!=current.selector)return UINT32_MAX;
        return reverse?1u:0u;
    }
};
}
Backend native_backend(void* image,std::uint64_t image_bytes,bool consent,RecoveryHooks hooks)noexcept{
    try{auto state=std::make_shared<Native>();state->base=reinterpret_cast<std::uintptr_t>(image);state->size=image_bytes;state->consent=consent;state->recovery=std::move(hooks);
        return Backend{[state](){return state->qualified();},[state](auto key,auto variant,Part& out){return state->qualified()&&state->metadata(key,variant,out);},
            [state](auto ped,bool sources,Subject& out){return state->capture(ped,sources,out);},
            [state](const Subject& before){const auto token=state->recovery.reserve(before);if(token)state->reserved=before;return token;},
            [state](auto token,Finish finish){return state->recovery.finish(token,finish);},
            [state](Descriptor desc){if(!state->qualified())return Acquisition{2,0};return native_acquire(state->base+0xb46a10,desc);},
            [state](Descriptor desc,auto resource,Part target){return state->definition(desc,resource,target);},
            [state](auto ped,Descriptor desc){return state->qualified()?native_merge(state->base+0x19e4e60,ped,desc):2;},
            [state](auto ped,Descriptor desc,auto resource){return state->attached(ped,desc,resource);},
            [state](Descriptor desc){return state->qualified()?native_dispose(state->base+0xc3c670,desc):2;},
            [state](std::span<const Part> input,std::span<Part> out){return state->batch_metadata(input,out);},
            [state](const Subject& before,const Subject& after){return state->automatic_resolution(before,after);}};
    }catch(...){return {};}
}
}
