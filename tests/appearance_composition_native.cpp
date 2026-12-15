#ifndef PM_APPEARANCE_TEST
#define PM_APPEARANCE_TEST
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include "appearance/composition_bridge.hpp"
#include "appearance/appearance.hpp"
#include "appearance/transient.hpp"
#include "appearance/mandy_identity_policy.hpp"
#include "appearance/clothing_leaf.hpp"
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace c=pm::appearance::composition;
namespace t=pm::appearance::transient;
namespace {
unsigned checks=0,acquired=0,released=0,replaced=0,leases=0,max_leases=0;
bool exact=false,fault_release=false,source24_testing=false,source_padding_bad=false;
bool source_prefix_bad=false,source_prestarted=false;
unsigned constructor_calls=0,source_lock_depth=0;bool source_lock_exact=true;
alignas(16) std::array<unsigned char,0x500> actor_source_resource{},template_provider_resource{};
std::array<c::SourceRow,2> template_provider_rows{};
std::array<c::SourceRow,128> actor_source_rows{};
alignas(16) std::array<unsigned char,272> group{};
std::uint32_t groups=1;std::uintptr_t cache_data=reinterpret_cast<std::uintptr_t>(group.data());
alignas(16) std::array<unsigned char,0x500> resource{};
std::array<unsigned char,128*24> source_bytes{};
std::array<std::array<unsigned char,128>,128> definitions{};
std::array<std::array<unsigned char,88>,64> leaf_records{};
std::array<c::Row,128> prepared_rows{};std::uint32_t prepared_count=0;
alignas(16) std::array<unsigned char,0xa0> ped{};
std::array<unsigned char,0x100> model_info{};
std::array<unsigned char,0x60> persona_component{};std::uint32_t logical_persona=0xd058819f;
std::uint32_t stride=8;std::array<std::uint16_t,16> indices{};
std::uintptr_t indices_ptr=reinterpret_cast<std::uintptr_t>(indices.data());
std::array<unsigned char,128> pool{};std::uintptr_t pool_ptr=reinterpret_cast<std::uintptr_t>(pool.data());
std::array<unsigned char,0x400> component{};
std::array<std::uintptr_t,2> component_owners{},resource_actors{};
alignas(16) std::array<std::int32_t,4> attachment_dispatch{};
std::array<std::array<unsigned char,120>,43> chunks{};
std::array<std::array<unsigned char,16>,128> objects{};
std::array<std::array<unsigned char,128>,128> scene_definitions{};
const c::Row head{0x100,0x44,0x44,0x378ad10c,0};
const c::Row shoes{0x200,0x44,0x44,0xd7c6badd,0};
const c::Row shirt{0x300,0x44,0x44,0x1b3e549c,0};
const c::Row unknown{0x400,0x44,0x44,0x12345678,0};
const c::Row mandy_head{0xda41b1ae,0x44e21c90,0x44e21c90,0x378ad10c,0};
const c::Row mandy_upper{0x806b7d17,0x44e21c90,0x44e21c90,0x3817131d,0};
const c::Row mandy_lower{0x2d338191,0x44e21c90,0x44e21c90,0x44925bfd,0};
const c::Row female_part{0xc4a50ff5,0x44e21c90,0x44e21c90,0x560bfb65,0x3a30a5f3};
const c::Row jason_head{0x1ffa54dc,0x44e21c90,0x44e21c90,0x378ad10c,0};
const c::Row jason_upper{0xb9bab173,0x44e21c90,0x44e21c90,0x3817131d,0};
const c::Row jason_lower{0x25789079,0x44e21c90,0x44e21c90,0x44925bfd,0};
const c::Row male_part{0x7d49e472,0x339ebdba,0x339ebdba,0x2a7a13a4,0xb2a72a35};
void verify(bool value,const char* why){++checks;if(!value){std::fprintf(stderr,"FAILED composition native: %s\n",why);std::exit(1);}}
template<class T> void put(void* target,std::size_t at,const T& value){std::memcpy(static_cast<unsigned char*>(target)+at,&value,sizeof(T));}
void scene(const c::Row* rows,std::uint32_t count){
    put(component.data(),0x160,count);
    for(std::uint32_t i=0;i<(count+2)/3;++i)put(component.data(),0x168+i*8,reinterpret_cast<std::uintptr_t>(chunks[i].data()));
    for(std::uint32_t i=0;i<count;++i){
        put(chunks[i/3].data(),(i%3)*40,reinterpret_cast<std::uintptr_t>(scene_definitions[i].data()));
        put(chunks[i/3].data(),(i%3)*40+8,reinterpret_cast<std::uintptr_t>(objects[i].data()));
        put(objects[i].data(),0,rows[i].key);put(objects[i].data(),8,rows[i].selected_state);
        put(scene_definitions[i].data(),0x50,rows[i].key);put(scene_definitions[i].data(),0x3c,rows[i].selected_state);put(scene_definitions[i].data(),0x54,rows[i].category);
    }
}
__declspec(noinline) std::uintptr_t leaf_fixture(std::uint32_t owner,std::uint32_t key){
    if(owner)return 0;for(auto& row:leaf_records){std::uint32_t stored=0;std::memcpy(&stored,row.data(),4);if(stored==key)return reinterpret_cast<std::uintptr_t>(row.data());}return 0;
}
__declspec(noinline) bool state_fixture(std::uint32_t owner,std::uint32_t key,std::uint32_t state){return leaf_fixture(owner,key)&&state==(key<=0x400?0x44u:key==0x7d49e472?0x339ebdbau:0x44e21c90u);}
__declspec(noinline) std::uint32_t hash_fixture(const c::Row* rows,std::int32_t count){
    std::uint32_t hash=0x12340000;for(std::int32_t i=0;i<count;++i)hash^=rows[i].key*0x10001+rows[i].selected_state;return hash;
}
__declspec(noinline) void cache_key_fixture(std::uint32_t* out,const t::Descriptor* desc){out[0]=desc->key;out[1]=desc->state;}
struct SourceSpan{const c::Row* rows;std::uint32_t count,padding;};
__declspec(noinline) void* acquire_fixture(const t::Descriptor* desc,std::uint32_t priority,const void* origin,const SourceSpan* span){
    ++acquired;++leases;max_leases=(std::max)(max_leases,leases);
    const std::array<float,4> zero{};
    exact=desc&&desc->key&&desc->state==0&&desc->flags==0xff0f0002&&priority==0x1d&&origin&&reinterpret_cast<std::uintptr_t>(origin)%16==0&&!std::memcmp(origin,zero.data(),16)&&span&&span->count&&span->count<=128&&!span->padding;
    std::uint32_t cached_key=0;std::memcpy(&cached_key,group.data()+16,4);
    if(group[0]<128&&cached_key==desc->key)return resource.data(); // Same semantics: supplied rows ignored on a hit.
    resource.fill(0);source_bytes.fill(0);prepared_count=span->count;
    std::copy_n(span->rows,prepared_count,prepared_rows.begin());
    put(resource.data(),0x3e0,*desc);put(resource.data(),0x188,prepared_count);put(resource.data(),0x18c,prepared_count);
    put(resource.data(),0x190,reinterpret_cast<std::uintptr_t>(source_bytes.data()));
    put(resource.data(),0x270,prepared_count);put(resource.data(),0x274,prepared_count);put(resource.data(),0x278,reinterpret_cast<std::uintptr_t>(definitions.data()));
    if(source24_testing){put(resource.data(),0x274,std::uint32_t{0});put(resource.data(),0x3b,static_cast<std::uint8_t>(source_prestarted?1:0));}
    for(std::uint32_t i=0;i<prepared_count;++i){
        std::memcpy(source_bytes.data()+i*24,&prepared_rows[i],20);if(source24_testing&&source_padding_bad)source_bytes[i*24+22]=1;definitions[i].fill(0);
        put(definitions[i].data(),0x50,prepared_rows[i].key);put(definitions[i].data(),0x3c,prepared_rows[i].selected_state);put(definitions[i].data(),0x54,prepared_rows[i].category);
    }
    group.fill(0x80);group[0]=static_cast<unsigned char>(desc->key&127);
    put(group.data(),16,desc->key);put(group.data(),20,desc->state);put(group.data(),24,reinterpret_cast<std::uintptr_t>(resource.data()));
    return resource.data();
}
__declspec(noinline) void release_fixture(const t::Descriptor*){
    ++released;--leases;if(fault_release)RaiseException(0xe0000045,0,0,nullptr);
}
__declspec(noinline) bool replace_fixture(void* target,const t::Descriptor* desc,std::uint8_t mode,void* extra,const t::EmptyCapture* a,const t::EmptyCapture* b){
    ++replaced;const t::EmptyCapture zero{};
    exact=target==ped.data()&&desc&&desc->flags==0xff0f0002&&mode==2&&!extra&&a&&b&&!std::memcmp(a,&zero,sizeof(zero))&&!std::memcmp(b,&zero,sizeof(zero));
    scene(prepared_rows.data(),prepared_count);
    if(source24_testing){component_owners[0]=reinterpret_cast<std::uintptr_t>(resource.data());put(component.data(),0x150,std::uint32_t{2});put(component.data(),0x154,std::uint32_t{1});put(component.data(),0x158,reinterpret_cast<std::uintptr_t>(component_owners.data()));}
    return true;
}
__declspec(noinline) void source_lock_fixture(void* at){++source_lock_depth;source_lock_exact&=at==resource.data()+0x50;}
__declspec(noinline) void source_unlock_fixture(void* at){source_lock_exact&=source_lock_depth==1&&at==resource.data()+0x50;--source_lock_depth;}
__declspec(noinline) void* source_construct_fixture(void* out,const c::Row* row,std::uint32_t owner,bool root){
    ++constructor_calls;source_lock_exact&=source_lock_depth==1&&owner==0;
    std::memcpy(out,row,20);static_cast<unsigned char*>(out)[20]=static_cast<unsigned char>(root);
    static_cast<unsigned char*>(out)[21]=static_cast<unsigned char>(row->context==0x8888);
    if(source_prefix_bad)static_cast<unsigned char*>(out)[0]^=1;return out;
}
void source_scene(const c::SourceRow* rows,std::uint32_t count){
    std::array<c::Row,128> selected{};for(std::uint32_t i=0;i<count;++i){selected[i]={rows[i].key,rows[i].state,rows[i].selected_state,rows[i].category,rows[i].context};actor_source_rows[i]=rows[i];}
    scene(selected.data(),count);actor_source_resource.fill(0);
    const t::Descriptor desc{0xabc,0xdef,0xff030404};put(actor_source_resource.data(),0x3e0,desc);
    put(actor_source_resource.data(),0x188,count);put(actor_source_resource.data(),0x18c,count);put(actor_source_resource.data(),0x190,reinterpret_cast<std::uintptr_t>(actor_source_rows.data()));
    component_owners[0]=reinterpret_cast<std::uintptr_t>(actor_source_resource.data());
    put(component.data(),0x150,std::uint32_t{2});put(component.data(),0x154,std::uint32_t{1});put(component.data(),0x158,reinterpret_cast<std::uintptr_t>(component_owners.data()));
}
void source_complete(){put(resource.data(),0x274,prepared_count);put(resource.data(),0x39,std::uint8_t{15});put(resource.data(),0x3b,std::uint8_t{6});}
__declspec(noinline) void* persona_fixture(std::uint32_t handle){return handle==0x60000?persona_component.data():nullptr;}
c::FixtureProfile fixture(){
    auto* base=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));const auto* dos=reinterpret_cast<IMAGE_DOS_HEADER*>(base);
    const auto* nt=reinterpret_cast<IMAGE_NT_HEADERS64*>(base+dos->e_lfanew);
    c::FixtureProfile profile{base,nt->OptionalHeader.SizeOfImage,nt->FileHeader.TimeDateStamp,{},{},{},{},{},{}};
    auto rva=[&](const void* p){return static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(p)-reinterpret_cast<std::uintptr_t>(base));};
    auto span=[&](const void* fn){c::Span value{rva(fn),64,{}};verify(pm::appearance::sha256(fn,64,value.hash),"synthetic helper hashed");return value;};
    for(auto& value:profile.spans)value=span(reinterpret_cast<void*>(&hash_fixture));
    for(auto& value:profile.attachment)value=span(reinterpret_cast<void*>(&hash_fixture));
    for(auto& value:profile.mandy)value=span(reinterpret_cast<void*>(&hash_fixture));
    for(auto& value:profile.source)value=span(reinterpret_cast<void*>(&hash_fixture));
    for(auto& value:profile.snapshot_copy)value=span(reinterpret_cast<void*>(&hash_fixture));
    profile.source[0]=span(reinterpret_cast<void*>(&source_construct_fixture));profile.source[1]=span(reinterpret_cast<void*>(&source_lock_fixture));profile.source[2]=span(reinterpret_cast<void*>(&source_unlock_fixture));
    profile.mandy[0]=span(reinterpret_cast<void*>(&persona_fixture));
    profile.attachment_dispatch_rva=rva(attachment_dispatch.data());
    constexpr std::array<std::uint32_t,4> offsets{0x1d,0x3e,0x28,0x33};
    for(unsigned i=0;i<4;++i)attachment_dispatch[i]=static_cast<std::int32_t>(static_cast<std::int64_t>(profile.attachment[0].rva)+offsets[i]-profile.attachment_dispatch_rva);
    profile.spans[1]=span(reinterpret_cast<void*>(&acquire_fixture));profile.spans[2]=span(reinterpret_cast<void*>(&release_fixture));
    profile.spans[3]=span(reinterpret_cast<void*>(&cache_key_fixture));profile.spans[8]=span(reinterpret_cast<void*>(&replace_fixture));
    profile.spans[14]=span(reinterpret_cast<void*>(&leaf_fixture));profile.spans[15]=span(reinterpret_cast<void*>(&state_fixture));
    profile.cache_count_rva=rva(&groups);profile.cache_data_rva=rva(&cache_data);profile.stride_rva=rva(&stride);profile.indices_rva=rva(&indices_ptr);profile.pool_rva=rva(&pool_ptr);
    return profile;
}
void attachment(std::uint8_t stage=0,bool reverse=true){
    const std::uint32_t capacity=2,count=1;component_owners[0]=reinterpret_cast<std::uintptr_t>(resource.data());
    resource_actors[0]=reverse?reinterpret_cast<std::uintptr_t>(ped.data()):reinterpret_cast<std::uintptr_t>(model_info.data());
    put(component.data(),0x150,capacity);put(component.data(),0x154,count);put(component.data(),0x158,reinterpret_cast<std::uintptr_t>(component_owners.data()));
    put(component.data(),0x2f0,stage);put(component.data(),0x350,std::uint8_t{0});
    constexpr std::array<std::uint32_t,4> offsets{0x440,0x450,0x28,0x410};constexpr std::array<std::uint8_t,4> masks{15,7,3,1};
    put(resource.data(),offsets[stage],capacity);put(resource.data(),offsets[stage]+4,count);put(resource.data(),offsets[stage]+8,reinterpret_cast<std::uintptr_t>(resource_actors.data()));put(resource.data(),0x38,masks[stage]);
}
std::uint64_t low(const t::Descriptor& desc){return static_cast<std::uint64_t>(desc.state)<<32|desc.key;}
}
unsigned test_composition_bridge(){
    SYSTEM_INFO system{};GetSystemInfo(&system);const auto page_bytes=static_cast<std::size_t>(system.dwPageSize);
    auto* pages=static_cast<unsigned char*>(VirtualAlloc(nullptr,page_bytes*2,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE));verify(pages!=nullptr,"safe copier fixture allocates real private pages");
    std::array<unsigned char,8> copy_result{},copy_expected{1,2,3,4,5,6,7,8};std::copy(copy_expected.begin(),copy_expected.end(),pages+page_bytes-4);
    const auto cross=reinterpret_cast<std::uintptr_t>(pages+page_bytes-4);
    verify(c::read_copy_fixture(cross,copy_result.data(),copy_result.size())&&copy_result==copy_expected,"safe OS copier reads exact bounded bytes across readable page boundaries");
    DWORD previous=0;verify(VirtualProtect(pages+page_bytes,page_bytes,PAGE_NOACCESS,&previous)!=0,"synthetic inaccessible page configured");
    verify(!c::read_copy_fixture(cross,copy_result.data(),copy_result.size()),"partial or inaccessible page read is refused rather than consumed");
    verify(VirtualProtect(pages+page_bytes,page_bytes,PAGE_READWRITE|PAGE_GUARD,&previous)!=0,"synthetic guard page configured");
    verify(!c::read_copy_fixture(cross,copy_result.data(),copy_result.size()),"guard-page read is safely refused");
    verify(VirtualFree(pages,0,MEM_RELEASE)!=0&&!c::read_copy_fixture(cross,copy_result.data(),copy_result.size()),"unmapped page read safely fails");
    verify(!c::read_copy_fixture(UINTPTR_MAX-3,copy_result.data(),8)&&!c::read_copy_fixture(0xffff,copy_result.data(),1)&&!c::read_copy_fixture(cross,nullptr,1),"overflow low address and missing output reject before OS copy");
    group.fill(0x80);const std::array<c::Row,12> all{head,shoes,shirt,unknown,mandy_head,mandy_upper,mandy_lower,female_part,jason_head,jason_upper,jason_lower,male_part};
    for(unsigned i=0;i<all.size();++i){put(leaf_records[i].data(),0,all[i].key);put(leaf_records[i].data(),0x18,all[i].category);}
    for(unsigned i=0;i<pm::appearance::mandy_identity::core.size();++i){const auto& item=pm::appearance::mandy_identity::core[i];put(leaf_records[all.size()+i].data(),0,item.key);put(leaf_records[all.size()+i].data(),0x18,item.category);}
    put(persona_component.data(),0x50,reinterpret_cast<std::uintptr_t>(&logical_persona));
    const auto ptr=reinterpret_cast<std::uint64_t>(ped.data());const std::uint32_t handle=0x60000;put(ped.data(),0x9c,handle);
    put(ped.data(),0x20,reinterpret_cast<std::uintptr_t>(model_info.data()));
    const std::uint64_t female_model=0x6b13b6b43f959856ull,male_model=0xfbf1dae41545b75dull;put(model_info.data(),0x60,female_model);
    const auto component_ptr=reinterpret_cast<std::uintptr_t>(component.data());const std::uint64_t component_stride=component.size();put(pool.data(),0x70,component_ptr);put(pool.data(),0x78,component_stride);
    std::array<c::Row,2> before{head,shoes},desired{head,shirt};scene(before.data(),2);
    verify(pm_composition_capability()==0,"unconfigured capability refused");
    verify(pm_composition_profile_epoch_v3()==0,"unconfigured passive stamp is unavailable");
    auto profile=fixture();verify(!c::configure(profile.base,profile.size,true),"production profile refuses synthetic image");
    verify(c::configure_fixture(profile,false)&&pm_composition_capability()==1,"complete synthetic profile qualified");
    SetLastError(0x1313);const auto display_epoch=pm_composition_profile_epoch_v3();
    verify(display_epoch&&GetLastError()==0x1313,"passive stamp identifies the installed profile without changing LastError");
    c::Part part{};verify(pm_composition_lookup(head.key,head.state,&part)==0&&part.kind==1,"positive native identity classified and protected");
    verify(pm_composition_lookup(shirt.key,shirt.state,&part)==0&&part.kind==2,"runtime clothing beyond hardcoded old15 accepted");
    verify(pm_composition_lookup(unknown.key,unknown.state,&part)==0&&part.kind==0,"unknown registered category stays protected");
    verify(pm_composition_lookup(shirt.key,1,&part)==3,"unregistered state rejected");
    const std::array<c::MetadataQuery,3> batch_queries{{{head.key,head.state},{shirt.key,shirt.state},{unknown.key,unknown.state}}};
    std::array<c::Part,3> batch_parts{};SetLastError(0x1212);
    verify(pm_composition_lookup_batch(batch_queries.data(),3,batch_parts.data())==0&&GetLastError()==0x1212,"bounded batch validates fresh identity clothing and unknown metadata preserving LastError");
    verify(batch_parts[0].kind==1&&batch_parts[1].kind==2&&batch_parts[2].kind==0,"batch never promotes unknown or protected categories to clothing");
    for(unsigned i=0;i<batch_queries.size();++i){c::Part single{};verify(pm_composition_lookup(batch_queries[i].key,batch_queries[i].state,&single)==0&&!std::memcmp(&single,&batch_parts[i],sizeof(single)),"batch retains exact same per-leaf/state/category results as single lookup");}
    const auto untouched=batch_parts;auto invalid_batch=batch_queries;invalid_batch[1].state=0xdeadbeef;
    verify(pm_composition_lookup_batch(invalid_batch.data(),3,batch_parts.data())==3&&!std::memcmp(batch_parts.data(),untouched.data(),sizeof(batch_parts)),"one invalid state refuses whole batch without publishing partially zeroed rows");
    verify(pm_composition_lookup_batch(nullptr,3,batch_parts.data())==3&&pm_composition_lookup_batch(batch_queries.data(),0,batch_parts.data())==3&&pm_composition_lookup_batch(batch_queries.data(),129,batch_parts.data())==3,"batch input/count bounds reject before metadata reads");
    SetLastError(0x1414);
    verify(pm_composition_metadata_observe_v3(invalid_batch.data(),3,batch_parts.data())==0&&GetLastError()==0x1414,"read-only catalog observation preserves valid neighbors and LastError around an unavailable state");
    verify(batch_parts[0].registered&&batch_parts[0].kind==1&&!batch_parts[1].registered&&!batch_parts[1].kind&&!batch_parts[1].category&&batch_parts[2].registered&&!batch_parts[2].kind,"read-only batch reports unknown and unavailable metadata honestly");
    verify(batch_parts[1].key==invalid_batch[1].key&&batch_parts[1].state==invalid_batch[1].state,"unavailable metadata remains correlated with its exact request");
    verify(pm_composition_metadata_observe_v3(nullptr,3,batch_parts.data())==3&&pm_composition_metadata_observe_v3(batch_queries.data(),0,batch_parts.data())==3&&pm_composition_metadata_observe_v3(batch_queries.data(),129,batch_parts.data())==3,"read-only metadata count and input bounds remain strict");
    const auto observed_before=batch_parts;
    verify(pm_composition_metadata_observe_v3(reinterpret_cast<const void*>(1),3,batch_parts.data())==3&&!std::memcmp(batch_parts.data(),observed_before.data(),sizeof(batch_parts)),"unreadable metadata requests publish no output");
    std::array<c::Row,128> captured{};std::uint32_t count=0;
    verify(pm_composition_capture(ptr,captured.data(),128,&count)==0&&count==2&&captured[0]==head&&captured[1]==shoes,"actual native selection captured with runtime metadata");
    std::array<c::Part,128> targeted_parts{};std::uint32_t targeted_count=0;
    verify(pm_capture_selected_appearance(ptr,targeted_parts.data(),128,&targeted_count)==0&&targeted_count==2&&targeted_parts[0].key==head.key&&targeted_parts[1].key==shoes.key&&targeted_parts[0].kind==1&&targeted_parts[1].kind==2,"fresh selected API reports registered identity and garments without requiring source construction context");
    verify(pm_capture_selected_appearance(ptr,nullptr,128,&targeted_count)==3&&pm_capture_selected_appearance(ptr,targeted_parts.data(),129,&targeted_count)==3,"fresh selected API output and capacity bounds remain strict");
    t::Descriptor desc{};
    verify(pm_prepare_composition(ptr,before.data(),2,desired.data(),2,&desc)==7,"mutation requires separate consent");
    verify(c::configure_fixture(profile,true),"mutation consent enabled");
    verify(pm_composition_profile_epoch_v3()!=display_epoch,"reconfiguration changes the passive cache generation");
    verify(pm_prepare_composition(ptr,before.data(),2,&shirt,1,&desc)==3,"cannot remove protected head");
    const std::array<c::Row,3> injected{head,shirt,unknown};
    verify(pm_prepare_composition(ptr,before.data(),2,injected.data(),3,&desc)==3,"cannot add new unknown component");
    auto wrong=before;wrong[1]=shirt;
    verify(pm_prepare_composition(ptr,wrong.data(),2,desired.data(),2,&desc)==4,"invented before selection refused");
    SetLastError(0xabcdef);
    verify(pm_prepare_composition(ptr,before.data(),2,desired.data(),2,&desc)==0&&exact&&leases==1,"whole recipe acquires one direct lease");
    verify(GetLastError()==0xabcdef,"acquisition preserves LastError");
    verify(pm_composition_matches(low(desc),desc.flags,desired.data(),2)==1,"tracked source rows match exact request");
    verify(pm_composition_definitions(low(desc),desc.flags)==1,"every exact requested definition present");
    verify(pm_composition_attached(ptr,low(desc),desc.flags)==UINT32_MAX,"unsubmitted direct recipe has no actor-attachment acknowledgment");
    verify(pm_prepare_composition(ptr,before.data(),2,desired.data(),2,&desc)==5,"overlap cannot acquire another lease");
    verify(pm_release_composition(low(desc),desc.flags)==0&&leases==0,"direct resource released once");
    verify(pm_release_composition(low(desc),desc.flags)==3,"duplicate release refused");
    const auto calls=acquired;const std::uint32_t corrupt=0x999;put(source_bytes.data(),16,corrupt);
    verify(pm_prepare_composition(ptr,before.data(),2,desired.data(),2,&desc)==5&&acquired==calls,"same hash with wrong cached context cannot be reused");
    const std::uint32_t zero=0;put(source_bytes.data(),16,zero);
    verify(pm_prepare_composition(ptr,before.data(),2,desired.data(),2,&desc)==0&&leases==1,"exact cached source and resolved parts safely reacquired");
    verify(pm_replace_composition(ptr,low(desc),desc.flags)==0&&exact&&replaced==1,"single mode2 whole replacement preserves complete source");
    verify(pm_composition_attached(ptr,low(desc),desc.flags)==0,"selected-state success alone is not an independent actor ownership acknowledgment");
    for(std::uint8_t stage=0;stage<4;++stage){attachment(stage);verify(pm_composition_attached(ptr,low(desc),desc.flags)==1,"each measured stage proves two-way independent actor/resource ownership");}
    attachment();put(component.data(),0x350,std::uint8_t{1});verify(pm_composition_attached(ptr,low(desc),desc.flags)==UINT32_MAX,"active appearance build cannot acknowledge completed attachment");
    attachment(0,false);verify(pm_composition_attached(ptr,low(desc),desc.flags)==0,"component forward pointer without reverse actor reference cannot authorize cleanup");
    attachment();component_owners[0]=reinterpret_cast<std::uintptr_t>(model_info.data());verify(pm_composition_attached(ptr,low(desc),desc.flags)==0,"resource back-reference alone does not prove component attachment");
    attachment();put(component.data(),0x2f0,std::uint8_t{4});verify(pm_composition_attached(ptr,low(desc),desc.flags)==UINT32_MAX,"unknown reference stage is refused");
    attachment();put(resource.data(),0x38,std::uint8_t{0});verify(pm_composition_attached(ptr,low(desc),desc.flags)==UINT32_MAX,"resource demand mask must retain actual actor stage");
    attachment();const auto before_last_error=GetLastError();SetLastError(0x13579);verify(pm_composition_attached(ptr,low(desc),desc.flags)==1&&GetLastError()==0x13579,"read-only attachment query preserves LastError");SetLastError(before_last_error);
    verify(pm_composition_attached(ptr+8,low(desc),desc.flags)==UINT32_MAX,"another actor cannot inherit this submitted recipe acknowledgment");
    verify(pm_replace_composition(ptr,low(desc),desc.flags)==3&&replaced==1,"same recipe never enqueued twice");
    verify(pm_release_composition(low(desc),desc.flags)==0&&leases==0,"post-apply direct lease released");
    verify(pm_composition_capture(ptr,captured.data(),128,&count)==0&&count==2&&captured[0]==head&&captured[1]==shirt,"all identity and clothing coexist in selected readback");
    before=desired;
    for(unsigned i=0;i<64;++i){
        verify(pm_prepare_composition(ptr,before.data(),2,desired.data(),2,&desc)==0,"repeated cached switch acquires normal lease");
        verify(pm_replace_composition(ptr,low(desc),desc.flags)==0&&exact,"repeated switch remains mode2");
        verify(pm_release_composition(low(desc),desc.flags)==0&&leases==0,"repeated switch releases one direct owner");
    }
    verify(max_leases==1,"64 repeated switches never stack direct leases");
    std::array<c::Row,3> no_markers{head,shirt,female_part};
    verify(pm_prepare_composition_body(ptr,before.data(),2,no_markers.data(),3,&desc)==4,"physical female model alone cannot authorize body detail without actual markers");
    auto sorted=[](auto rows){std::sort(rows.begin(),rows.end(),[](const auto& a,const auto& b){return a.key<b.key;});return rows;};
    auto female_before=sorted(std::array<c::Row,4>{shoes,mandy_head,mandy_upper,mandy_lower});
    auto female_clear=sorted(std::array<c::Row,4>{female_part,mandy_head,mandy_upper,mandy_lower});
    scene(female_before.data(),4);put(model_info.data(),0x60,male_model);
    verify(pm_prepare_composition_body(ptr,female_before.data(),4,female_clear.data(),4,&desc)==4,"UI/body markers cannot authorize female part on actual male model");
    put(model_info.data(),0x60,female_model);
    verify(pm_prepare_composition(ptr,female_before.data(),4,female_clear.data(),4,&desc)==3,"generic composition keeps strict anatomical protection");
    verify(pm_prepare_composition_body(ptr,female_before.data(),4,female_clear.data(),4,&desc)==0&&pm_release_composition(low(desc),desc.flags)==0,"canceled female preparation releases without minting body ownership");
    scene(female_clear.data(),4);
    verify(pm_prepare_composition_body(ptr,female_clear.data(),4,female_before.data(),4,&desc)==3,"unapplied preparation never authorizes removal of a preexisting native part");
    scene(female_before.data(),4);
    verify(pm_prepare_composition_body(ptr,female_before.data(),4,female_clear.data(),4,&desc)==0,"explicit mature Clear builds one actor-qualified female recipe");
    verify(pm_replace_composition(ptr,low(desc),desc.flags)==0&&exact,"female native part and clothes clear submitted together in mode2");
    verify(pm_release_composition(low(desc),desc.flags)==0,"confirmed female addition records host ownership on release");
    verify(pm_prepare_composition_body(ptr,female_clear.data(),4,female_before.data(),4,&desc)==0,"Reset may remove only this host-added female part");
    verify(pm_replace_composition(ptr,low(desc),desc.flags)==0&&pm_release_composition(low(desc),desc.flags)==0,"female Reset restores garment and clears addon ownership");
    scene(female_clear.data(),4);
    verify(pm_prepare_composition_body(ptr,female_clear.data(),4,female_before.data(),4,&desc)==3,"preexisting female native part never becomes removable on Reset");
    auto male_before=sorted(std::array<c::Row,4>{shoes,jason_head,jason_upper,jason_lower});
    auto male_clear=sorted(std::array<c::Row,4>{male_part,jason_head,jason_upper,jason_lower});
    scene(male_before.data(),4);put(model_info.data(),0x60,female_model);
    verify(pm_prepare_composition_body(ptr,male_before.data(),4,male_clear.data(),4,&desc)==4,"male markers cannot override actual female model");
    put(model_info.data(),0x60,male_model);
    verify(pm_prepare_composition_body(ptr,male_before.data(),4,male_clear.data(),4,&desc)==0,"Jason exact body state and actual model qualify one complete recipe");
    verify(pm_replace_composition(ptr,low(desc),desc.flags)==0&&pm_release_composition(low(desc),desc.flags)==0,"Jason addition confirmed and owned after exact readback");
    verify(pm_prepare_composition_body(ptr,male_clear.data(),4,male_before.data(),4,&desc)==0,"Jason addon-only Reset is authorized");
    verify(pm_replace_composition(ptr,low(desc),desc.flags)==0&&pm_release_composition(low(desc),desc.flags)==0,"Jason Reset removes only addon body detail");
    scene(male_clear.data(),4);
    verify(pm_prepare_composition_body(ptr,male_clear.data(),4,male_before.data(),4,&desc)==3,"preexisting Jason detail never becomes addon-owned");
    scene(before.data(),2);
    const std::array<c::Row,2> attempted{head,shoes};
    put(model_info.data(),0x60,male_model);
    verify(pm_prepare_composition(ptr,before.data(),2,attempted.data(),2,&desc)==0&&pm_replace_composition(ptr,low(desc),desc.flags)==0,"filtered-result fixture submits one genuine whole recipe");
    scene(&shoes,1);attachment(0,false);
    verify(pm_abandon_attached_composition(low(desc),desc.flags)==5&&leases==1,"partial readback without reverse actor ownership never releases caller lease");
    attachment();verify(pm_abandon_attached_composition(low(desc),desc.flags)==0&&leases==0,"independent stable actor attachment safely drains failed transaction");
    verify(!c::configure_fixture(profile,true),"pending exact recovery authority cannot be erased by reconfiguration");
    verify(pm_prepare_composition(ptr,&shoes,1,attempted.data(),2,&desc)==5,"normal appearance changes remain blocked until protected identity recovery");
    put(model_info.data(),0x60,female_model);verify(pm_prepare_composition_restore(ptr,&desc)==4,"exact recovery cannot migrate to another actual model");put(model_info.data(),0x60,male_model);
    verify(pm_prepare_composition_restore(ptr,&desc)==0&&pm_composition_matches(low(desc),desc.flags,before.data(),2)==1,"restore authority selects original before recipe rather than partial current selection");
    verify(pm_replace_composition(ptr,low(desc),desc.flags)==0&&pm_release_composition(low(desc),desc.flags)==0,"missing protected head is restored only through exact host-owned recovery recipe");
    verify(pm_composition_capture(ptr,captured.data(),128,&count)==0&&count==2&&captured[0]==head&&captured[1]==shirt,"failed clothing transaction restores prior identity and clothes together");
    verify(pm_prepare_composition(ptr,before.data(),2,attempted.data(),2,&desc)==0&&pm_replace_composition(ptr,low(desc),desc.flags)==0,"empty-selection recovery fixture submits bounded recipe once");
    scene(nullptr,0);attachment();
    verify(pm_composition_capture(ptr,captured.data(),128,&count)==0&&count==0,"verified empty native selection is readable without ordinary identity-add permission");
    verify(pm_abandon_attached_composition(low(desc),desc.flags)==0&&pm_prepare_composition_restore(ptr,&desc)==0,"exact recovery is available after an acknowledged completely filtered result");
    verify(pm_replace_composition(ptr,low(desc),desc.flags)==0&&pm_release_composition(low(desc),desc.flags)==0,"exact host-owned identity can recover from an empty component selection");
    for(unsigned i=0;i<profile.attachment.size();++i){auto unsupported=profile;unsupported.attachment[i].hash[0]^=1;
        verify(c::configure_fixture(unsupported,true)&&pm_composition_capability()==1,"attachment fingerprint is independently qualified from normal recipes");
        verify(pm_prepare_composition(ptr,before.data(),2,attempted.data(),2,&desc)==0&&pm_replace_composition(ptr,low(desc),desc.flags)==0,"normal recipe remains usable when attachment acknowledgment is unavailable");
        attachment();verify(pm_composition_attached(ptr,low(desc),desc.flags)==UINT32_MAX,"each ownership-proof fingerprint guards failed-transaction cleanup");
        verify(pm_release_composition(low(desc),desc.flags)==0,"confirmed normal-result fixture cleanup still uses original lease path");scene(before.data(),2);
    }
    verify(c::configure_fixture(profile,true),"complete attachment profile restored");
    group.fill(0x80);put(model_info.data(),0x60,female_model);logical_persona=0xd058819f;
    auto core_before=sorted(std::array<c::Row,6>{shoes,unknown,female_part,mandy_head,mandy_upper,mandy_lower});scene(core_before.data(),static_cast<std::uint32_t>(core_before.size()));
    std::vector<c::Row> core_desired{shoes,unknown,female_part};for(const auto& item:pm::appearance::mandy_identity::core)core_desired.push_back({item.key,0x44e21c90,0x44e21c90,item.category,0});std::sort(core_desired.begin(),core_desired.end(),[](const auto& a,const auto& b){return a.key<b.key;});
    verify(pm_mandy_composition_capability()==1,"Mandy-specific pure persona profile independently qualifies");
    verify(pm_prepare_composition(ptr,core_before.data(),6,core_desired.data(),35,&desc)==3,"generic clothing operation never receives Mandy identity permission");
    auto missing=core_desired;std::erase_if(missing,[](const auto& row){return row.key==0x5d788b10;});verify(pm_prepare_composition_mandy(ptr,core_before.data(),6,missing.data(),34,&desc)==3,"Mandy operation requires all32 including exact native hair colour");
    missing=core_desired;std::erase_if(missing,[](const auto& row){return row.key==shoes.key;});verify(pm_prepare_composition_mandy(ptr,core_before.data(),6,missing.data(),34,&desc)==3,"Mandy core permission cannot discard existing clothes");
    logical_persona=0x03a885e6;verify(pm_prepare_composition_mandy(ptr,core_before.data(),6,core_desired.data(),35,&desc)==3,"actual logical Mandy NPC cannot impersonate Lucia player");logical_persona=0xd058819f;
    put(model_info.data(),0x60,male_model);verify(pm_prepare_composition_mandy(ptr,core_before.data(),6,core_desired.data(),35,&desc)==3,"Mandy identity operation refuses actual male model");put(model_info.data(),0x60,female_model);
    SetLastError(0x5a5a);verify(pm_prepare_composition_mandy(ptr,core_before.data(),6,core_desired.data(),35,&desc)==0&&GetLastError()==0x5a5a,"Mandy32 plus captured clothes unknown and body acquires one recipe preserving LastError");
    logical_persona=0x072b3ff4;verify(pm_replace_composition(ptr,low(desc),desc.flags)==4,"queued Mandy preparation cannot follow a logical-character transition");logical_persona=0xd058819f;
    verify(pm_replace_composition(ptr,low(desc),desc.flags)==0&&exact&&pm_release_composition(low(desc),desc.flags)==0,"Mandy replacement uses original one-owner mode2 and exact cleanup");
    verify(pm_composition_capture(ptr,captured.data(),128,&count)==0&&count==35,"all Mandy32 and original garment unknown anatomy coexist");
    for(unsigned i=0;i<profile.mandy.size();++i){auto unsupported=profile;unsupported.mandy[i].hash[0]^=1;verify(c::configure_fixture(unsupported,true)&&pm_composition_capability()==1&&pm_mandy_composition_capability()==0,"each Mandy persona dependency fingerprint is optional for ordinary clothes but mandatory for Mandy");}
    verify(c::configure_fixture(profile,true),"Mandy-specific qualification restored");
    scene(before.data(),2);group.fill(0x80);
    source24_testing=true;group.fill(0x80);
    const std::array<c::SourceRow,3> native_before{{{head.key,head.state,head.selected_state,head.category,0x7777,1},
        {unknown.key,unknown.state,unknown.selected_state,unknown.category,0x8888,0x100},
        {shoes.key,shoes.state,shoes.selected_state,shoes.category,0x9999,1}}};
    const std::array<c::SourceRow,2> native_clear{{native_before[0],native_before[1]}};
    source_scene(native_before.data(),3);std::array<c::SourceRow,128> source_capture{};
    verify(pm_composition_source_bytes_v2()==24,"distinct version2 source ABI reports exact24-byte width");
    verify(pm_composition_capture_v2(ptr,source_capture.data(),128,&count)==0&&count==3&&std::equal(native_before.begin(),native_before.end(),source_capture.begin()),"version2 capture preserves native order context and final DWORD");
    SetLastError(0x7474);const auto made_before=constructor_calls;
    verify(pm_prepare_composition_v2(ptr,native_before.data(),3,native_clear.data(),2,&desc)==0&&GetLastError()==0x7474,"actual24B provenance Clear uses native acquisition and preserves LastError");
    verify(constructor_calls-made_before==2&&source_lock_exact&&source_lock_depth==0,"only original constructor runs under exact resource lock with original per-row root argument");
    verify(pm_composition_matches_v2(low(desc),desc.flags,native_clear.data(),2)==1,"owned24B sources retain root and context-derived flags");
    auto altered=native_clear;altered[0].extra=0;
    verify(pm_composition_matches_v2(low(desc),desc.flags,altered.data(),2)==0,"matching cannot ignore final DWORD");
    verify(pm_composition_definitions(low(desc),desc.flags)==0,"fresh recipe is never treated as ready before native definitions exist");source_complete();
    verify(pm_composition_definitions(low(desc),desc.flags)==1&&pm_replace_composition(ptr,low(desc),desc.flags)==0&&pm_release_composition(low(desc),desc.flags)==0,"complete native24B Clear submits once and releases normally after selection");
    source_scene(native_before.data(),3);group.fill(0x80);source_padding_bad=true;const auto constructors_before_padding=constructor_calls;
    verify(pm_prepare_composition_v2(ptr,native_before.data(),3,native_clear.data(),2,&desc)==5&&constructor_calls==constructors_before_padding&&leases==0,"uninitialized native padding mismatch refuses and drains before any constructor mutation");source_padding_bad=false;
    source_scene(native_before.data(),3);group.fill(0x80);altered=native_clear;altered[0].context=0;
    const auto refused_before=acquired;
    verify(pm_prepare_composition_v2(ptr,native_before.data(),3,altered.data(),2,&desc)==3&&acquired==refused_before,"fabricated context0 is refused before acquisition");
    auto changed_before=native_before;std::swap(changed_before[0],changed_before[1]);
    verify(pm_prepare_composition_v2(ptr,changed_before.data(),3,native_clear.data(),2,&desc)==4,"caller cannot sort or reorder actual before provenance");
    // A different registered garment in the same category is not falsely
    // presented as a row contained in the current compiled native provider.
    put(leaf_records[55].data(),0,std::uint32_t{0x210});put(leaf_records[55].data(),0x18,shoes.category);
    put(leaf_records[56].data(),0,std::uint32_t{0x220});put(leaf_records[56].data(),0x18,shoes.category);
    put(leaf_records[57].data(),0,std::uint32_t{0x310});put(leaf_records[57].data(),0x18,shirt.category);
    source_scene(native_before.data(),3);group.fill(0x80);c::SourceRow template_row{};
    verify(pm_composition_template_capability_v2()==1,"native source profile and explicit consent expose separate template capability");
    SetLastError(0x8282);verify(pm_composition_template_resolve_v2(ptr,0,0,0x210,0x44,&template_row)==0&&GetLastError()==0x8282,"same-category target resolves from actual actor source without a catalogue Task");
    const c::SourceRow new_shoes{0x210,0x44,0x44,shoes.category,native_before[2].context,native_before[2].extra};
    verify(template_row==new_shoes,"category resolver preserves actual root/context and uses only registered target key/state/category");
    verify(pm_composition_source_lookup_v2(0,0,0x210,0x44,&template_row)==3,"template candidate never masquerades as exact compiled-provider membership");
    verify(pm_composition_template_resolve_v2(ptr,0,0,head.key,head.state,&template_row)==3,"category fallback cannot mint authority for identity");
    verify(pm_composition_template_resolve_v2(ptr,0,0,0x210,0xdeadbeef,&template_row)==3,"unregistered target state is refused before recipe preparation");
    verify(pm_composition_template_resolve_v2(ptr,0,0,shirt.key,shirt.state,&template_row)==3,"a category absent from current actor and provider remains unavailable");
    std::array<c::SourceRow,3> alternate{native_before[0],native_before[1],new_shoes};
    put(model_info.data(),0x60,male_model);
    verify(pm_prepare_composition_v2(ptr,native_before.data(),3,alternate.data(),3,&desc)==3,"template receipt cannot follow a physical model change");put(model_info.data(),0x60,female_model);
    verify(pm_composition_template_resolve_v2(ptr,0,0,0x210,0x44,&template_row)==0,"fresh subject-specific template receipt restored");
    verify(pm_prepare_composition_v2(ptr,native_before.data(),3,alternate.data(),3,&desc)==0,"new registered shoe not present in provider can acquire one guarded whole recipe");source_complete();
    verify(pm_replace_composition(ptr,low(desc),desc.flags)==0&&pm_release_composition(low(desc),desc.flags)==0,"category candidate retains protected identity and exact states after native apply/release");
    auto moved_role=native_before;moved_role[2].context=0xaaaa;source_scene(moved_role.data(),3);group.fill(0x80);
    verify(pm_prepare_composition_v2(ptr,moved_role.data(),3,alternate.data(),3,&desc)==3,"changed actor source role invalidates a previously minted template receipt");
    const std::array<c::SourceRow,4> ambiguous{native_before[0],native_before[1],native_before[2],c::SourceRow{0x220,0x44,0x44,shoes.category,0xbbbb,0}};
    source_scene(ambiguous.data(),4);
    verify(pm_composition_template_resolve_v2(ptr,0,0,0x210,0x44,&template_row)==3,"conflicting same-category source contexts are not silently chosen");
    // Missing subject categories may use only an explicitly supplied ready
    // provider's same-category role, never a generic guessed root or context0.
    source_scene(native_clear.data(),2);group.fill(0x80);template_provider_resource.fill(0);
    const t::Descriptor provider_desc{0xaabb,0xccdd,0xff030404};
    template_provider_rows[0]={shirt.key,shirt.state,shirt.selected_state,shirt.category,0x5555,1};
    put(template_provider_resource.data(),0x3e0,provider_desc);put(template_provider_resource.data(),0x39,std::uint8_t{15});
    put(template_provider_resource.data(),0x188,std::uint32_t{1});put(template_provider_resource.data(),0x18c,std::uint32_t{1});put(template_provider_resource.data(),0x190,reinterpret_cast<std::uintptr_t>(template_provider_rows.data()));
    group[1]=static_cast<unsigned char>(provider_desc.key&127);put(group.data(),32,provider_desc.key);put(group.data(),36,provider_desc.state);put(group.data(),40,reinterpret_cast<std::uintptr_t>(template_provider_resource.data()));
    c::SourceDiagnostic provider_diagnostic{};
    const auto diagnostic_acquired=acquired,diagnostic_released=released,diagnostic_replaced=replaced;
    SetLastError(0x7474);
    verify(pm_composition_source_diagnostic_v2(low(provider_desc),provider_desc.flags,shirt.key,shirt.selected_state,&provider_diagnostic)==0&&provider_diagnostic.stage==11&&provider_diagnostic.cache_result==1&&provider_diagnostic.ready==15&&provider_diagnostic.source_count==1&&provider_diagnostic.matches==1&&provider_diagnostic.stable==1,"read-only diagnostic proves the exact same successful provider predicates");
    verify(GetLastError()==0x7474&&acquired==diagnostic_acquired&&released==diagnostic_released&&replaced==diagnostic_replaced,"provider diagnostic preserves LastError and never acquires releases or applies a resource");
    verify(pm_composition_source_diagnostic_v2(low(provider_desc),provider_desc.flags,0x310,0x44,&provider_diagnostic)==0&&provider_diagnostic.stage==7&&provider_diagnostic.matches==0,"missing provider key is distinct from cache or readiness refusal");
    verify(pm_composition_source_diagnostic_v2(low(provider_desc),provider_desc.flags^0x10000u,shirt.key,shirt.selected_state,&provider_diagnostic)==0&&provider_diagnostic.stage==1,"diagnostic refuses unsupported descriptor flags without loosening them");
    put(template_provider_resource.data(),0x39,std::uint8_t{3});
    verify(pm_composition_source_diagnostic_v2(low(provider_desc),provider_desc.flags,shirt.key,shirt.selected_state,&provider_diagnostic)==0&&provider_diagnostic.stage==11&&provider_diagnostic.ready==3&&provider_diagnostic.stable==1,"exact stage03 provider can supply stable metadata before complete-recipe renderer readiness");
    verify(pm_composition_source_lookup_v2(low(provider_desc),provider_desc.flags,shirt.key,shirt.selected_state,&template_row)==0&&template_row==template_provider_rows[0],"provider stage03 exposes only its exact unchanged registered source row");
    for(const auto incomplete:{0u,1u,2u}){
        put(template_provider_resource.data(),0x39,static_cast<std::uint8_t>(incomplete));
        verify(pm_composition_source_diagnostic_v2(low(provider_desc),provider_desc.flags,shirt.key,shirt.selected_state,&provider_diagnostic)==0&&provider_diagnostic.stage==4&&provider_diagnostic.ready==incomplete,"provider without both required metadata bits still refuses");
        verify(pm_composition_source_lookup_v2(low(provider_desc),provider_desc.flags,shirt.key,shirt.selected_state,&template_row)==3,"incomplete provider never retains source authority");
    }
    put(template_provider_resource.data(),0x39,std::uint8_t{3});
    const std::array<c::SourceRow,3> exact_provider_candidate{native_clear[0],native_clear[1],template_provider_rows[0]};
    verify(pm_prepare_composition_v2(ptr,native_clear.data(),2,exact_provider_candidate.data(),3,&desc)==0&&desc.flags==0xff0f0002,"metadata-ready provider acquires a separate full-stage0F complete recipe without lowering its descriptor");source_complete();
    verify(pm_replace_composition(ptr,low(desc),desc.flags)==0&&pm_release_composition(low(desc),desc.flags)==0,"complete recipe still uses definition selection and cleanup verification");
    source_scene(native_clear.data(),2);group.fill(0x80);
    group[1]=static_cast<unsigned char>(provider_desc.key&127);put(group.data(),32,provider_desc.key);put(group.data(),36,provider_desc.state);put(group.data(),40,reinterpret_cast<std::uintptr_t>(template_provider_resource.data()));
    put(template_provider_resource.data(),0x39,std::uint8_t{15});
    verify(pm_composition_source_lookup_v2(low(provider_desc),provider_desc.flags,shirt.key,shirt.selected_state,&template_row)==0&&template_row==template_provider_rows[0],"positive provider lookup retains the unchanged guarded exact row");
    verify(pm_composition_template_resolve_v2(ptr,low(provider_desc),provider_desc.flags,0x310,0x44,&template_row)==0&&template_row.context==0x5555&&template_row.extra==1,"ready native provider supplies an absent category's exact actual role");
    verify(pm_composition_source_lookup_v2(low(provider_desc),provider_desc.flags,0x310,0x44,&template_row)==3,"provider-category fallback does not alter exact provider lookup semantics");
    std::array<c::SourceRow,3> provider_candidate{native_clear[0],native_clear[1],c::SourceRow{0x310,0x44,0x44,shirt.category,0x5555,1}};
    put(template_provider_resource.data(),0x39,std::uint8_t{3});
    verify(pm_prepare_composition_v2(ptr,native_clear.data(),2,provider_candidate.data(),3,&desc)==3,"provider readiness and identity are revalidated before acquiring any recipe");
    put(template_provider_resource.data(),0x39,std::uint8_t{15});
    verify(pm_prepare_composition_v2(ptr,native_clear.data(),2,provider_candidate.data(),3,&desc)==0,"native provider-category role can build a new target not contained in that provider");source_complete();
    verify(pm_replace_composition(ptr,low(desc),desc.flags)==0&&pm_release_composition(low(desc),desc.flags)==0,"new-category transaction uses existing exact state/readback/cleanup protocol");
    source_scene(native_before.data(),3);group.fill(0x80);
    // Genuine standalone Kind1 sources may carry context0. Only exact captured
    // before/retained or revalidated category authority can authorize it.
    auto zero_before=native_before;zero_before[2].context=0;zero_before[2].extra=0;source_scene(zero_before.data(),3);group.fill(0x80);
    verify(pm_prepare_composition_v2(ptr,zero_before.data(),3,zero_before.data(),3,&desc)==0,"actual captured native context0 can be retained without inventing dependency metadata");source_complete();
    verify(pm_replace_composition(ptr,low(desc),desc.flags)==0&&pm_release_composition(low(desc),desc.flags)==0,"actual context0 survives guarded native constructor and selection readback");
    source_scene(zero_before.data(),3);group.fill(0x80);
    auto guessed_zero=native_before;guessed_zero[2]={0x210,0x44,0x44,shoes.category,0,0};
    verify(pm_prepare_composition_v2(ptr,zero_before.data(),3,guessed_zero.data(),3,&desc)==3,"unproven new context0 target does not receive blanket permission");
    verify(pm_composition_template_resolve_v2(ptr,0,0,0x210,0x44,&template_row)==0&&template_row.context==0&&template_row.extra==0,"actual native context0 role can provide explicit same-category authority");
    verify(pm_prepare_composition_v2(ptr,zero_before.data(),3,guessed_zero.data(),3,&desc)==0&&pm_release_composition(low(desc),desc.flags)==0,"revalidated actual zero-context role can construct a registered same-category candidate");
    source_scene(zero_before.data(),3);group.fill(0x80);
    pm::appearance::leaf::Subject leaf_before{};leaf_before.ped=ptr;leaf_before.model=female_model;leaf_before.handle=handle;leaf_before.persona=logical_persona;leaf_before.count=leaf_before.source_count=3;std::copy(zero_before.begin(),zero_before.end(),leaf_before.sources.begin());
    const auto reservation=c::reserve_leaf_fixture(leaf_before);verify(reservation!=0,"native leaf reserves the exact host-validated subject/source baseline");
    verify(pm_prepare_composition_v2(ptr,zero_before.data(),3,zero_before.data(),3,&desc)==5&&!c::configure_fixture(profile,true),"leaf reservation blocks composition/reconfiguration overlap");
    verify(c::finish_leaf_fixture(reservation+1,pm::appearance::leaf::Finish::Canceled)==5,"reservation cannot be finished by another token");
    verify(c::finish_leaf_fixture(reservation,pm::appearance::leaf::Finish::Canceled)==0,"unsubmitted leaf cancellation releases exclusivity without recovery mutation");
    const auto failed_reservation=c::reserve_leaf_fixture(leaf_before);verify(failed_reservation!=0,"second native leaf captures a fresh exact before baseline");
    source_scene(&zero_before[1],2);
    verify(c::finish_leaf_fixture(failed_reservation,pm::appearance::leaf::Finish::Recovery)==0,"acknowledged failed leaf promotes only its original captured snapshot to recovery");
    verify(pm_prepare_composition_v2(ptr,&zero_before[1],2,&zero_before[1],2,&desc)==5,"normal changes remain blocked until host-owned leaf recovery finishes");
    verify(pm_prepare_composition_restore(ptr,&desc)==0,"leaf recovery reconstructs missing protected identity plus actual captured zero-context garment");
    auto unrelated_ui_rows=zero_before;std::reverse(unrelated_ui_rows.begin(),unrelated_ui_rows.end());for(auto& row:unrelated_ui_rows){row.context=0;row.extra=0;}
    verify(pm_composition_matches_v2(low(desc),desc.flags,unrelated_ui_rows.data(),3)==0,"coarse reordered UI rows cannot impersonate exact host recovery authority");
    verify(pm_composition_recovery_matches(low(desc),desc.flags,ptr)==1,"host-only recovery matcher verifies exact reserved snapshot instead of caller reconstruction");
    verify(pm_composition_recovery_matches(low(desc),desc.flags,ptr+16)==0,"recovery authority cannot transfer to another actor");
    source_complete();
    verify(pm_replace_composition(ptr,low(desc),desc.flags)==0&&pm_release_composition(low(desc),desc.flags)==0,"exact whole-recipe recovery restores original snapshot and clears leaf exclusivity");
    // Host-owned original snapshot is independent of each confirmed leaf.
    std::array<unsigned char,32> baseline_persona{};put(baseline_persona.data(),0,logical_persona);
    put(persona_component.data(),0x50,reinterpret_cast<std::uintptr_t>(baseline_persona.data()));
    source_scene(native_before.data(),3);group.fill(0x80);std::uint64_t baseline_token=0,unchanged_token=0;
    verify(pm_appearance_baseline_capability()==1&&pm_capture_appearance_baseline(ptr,0x12345,&baseline_token)==0&&baseline_token,
        "host snapshot captures actual original Source24 and full native actor identity");
    std::array<c::SourceRow,128> baseline_rows{};std::uint32_t baseline_count=0;
    verify(pm_appearance_baseline_original(baseline_token,ptr,0x12345,baseline_rows.data(),128,&baseline_count)==0&&baseline_count==3&&
        std::equal(native_before.begin(),native_before.end(),baseline_rows.begin()),"opaque snapshot getter retains original order/context/requested/resolved/extra");
    source_scene(native_clear.data(),2);
    verify(pm_capture_appearance_baseline(ptr,0x12345,&unchanged_token)==0&&unchanged_token==baseline_token&&
        pm_appearance_baseline_verified(baseline_token,ptr,0x12345)==0,"per-operation changes do not overwrite the original session snapshot or claim Reset");
    const auto baseline_acquires=acquired;
    verify(pm_prepare_appearance_baseline_restore(baseline_token,ptr,0x12346,&desc)==4&&acquired==baseline_acquires,"wrong process/session token never acquires an engine lease");
    put(baseline_persona.data(),0x14,std::uint32_t{1});
    verify(pm_prepare_appearance_baseline_restore(baseline_token,ptr,0x12345,&desc)==4&&acquired==baseline_acquires,"actual logical selector drift refuses original authority");
    put(baseline_persona.data(),0x14,std::uint32_t{0});
    auto opaque_current=native_before;opaque_current[2].extra=0x3f800001;
    auto unsupported_prefix=opaque_current;unsupported_prefix[2].extra=0x3f800002;source_scene(unsupported_prefix.data(),3);
    std::uint64_t refused_recapture=0;
    verify(pm_recapture_appearance_baseline(baseline_token,ptr,0x12345,&refused_recapture)==4&&!refused_recapture&&
        pm_appearance_baseline_original(baseline_token,ptr,0x12345,baseline_rows.data(),128,&baseline_count)==0&&baseline_rows[2].extra==native_before[2].extra,
        "unsupported constructor flag prefix refuses atomic recapture while retaining the prior original");
    source_scene(opaque_current.data(),3);
    verify(pm_prepare_appearance_baseline_restore(baseline_token,ptr,0x12345,&desc)==0&&leases==1&&
        pm_appearance_baseline_matches(baseline_token,ptr,0x12345,low(desc),desc.flags)==1,"token-only restore acquires exactly one normal original-source engine lease");
    verify(pm_release_appearance_baseline(baseline_token,ptr,0x12345)==5&&pm_appearance_baseline_verified(baseline_token,ptr,0x12345)==0,
        "read-only baseline cannot be discarded or verified while its native restoration lease is held");
    auto drifted_current=opaque_current;drifted_current[2].extra^=0x10000;source_scene(drifted_current.data(),3);
    verify(pm_replace_composition(ptr,low(desc),desc.flags)==4&&leases==1,"opaque current clothing DWORD is compared verbatim and never ignored during pre-enqueue consistency");
    source_scene(opaque_current.data(),3);
    source_complete();verify(pm_replace_composition(ptr,low(desc),desc.flags)==0,"original snapshot rebuild uses the existing qualified whole-recipe mode2 constructor");
    verify(pm_release_composition(low(desc),desc.flags)==5&&leases==1,"exact selected states alone do not replace independent actor ownership proof");
    attachment();const auto baseline_releases=released;
    verify(pm_release_composition(low(desc),desc.flags)==0&&leases==0&&pm_appearance_baseline_verified(baseline_token,ptr,0x12345)==1,
        "complete exact original Source24 plus actor attachment and successful caller cleanup qualify Reset");
    verify(pm_release_composition(low(desc),desc.flags)==3&&released==baseline_releases+1,"baseline restoration never decrements the same caller lease twice");
    verify(pm_release_appearance_baseline(baseline_token,ptr,0x12345)==0&&pm_release_appearance_baseline(baseline_token,ptr,0x12345)==3,
        "snapshot data cleanup is independently once-only after exact restoration");
    // A genuine Kind1 row's opaque tail is retained only by host snapshot authority.
    source_scene(opaque_current.data(),3);std::uint64_t opaque_token=0;
    verify(pm_capture_appearance_baseline(ptr,0x12345,&opaque_token)==0&&opaque_token&&
        pm_appearance_baseline_original(opaque_token,ptr,0x12345,baseline_rows.data(),128,&baseline_count)==0&&baseline_rows[2].extra==0x3f800001,
        "actual original Kind1 full24 snapshot preserves opaque3F800001 without interpretation");
    source_scene(native_clear.data(),2);const auto mismatch_acquires=acquired,mismatch_constructors=constructor_calls;
    verify(pm_prepare_appearance_baseline_restore(opaque_token,ptr,0x12345,&desc)==5&&acquired==mismatch_acquires&&constructor_calls==mismatch_constructors&&leases==0,
        "cache hit with different original tail refuses before acquisition or any source write");
    group.fill(0x80);source_prefix_bad=true;const auto prefix_releases=released;
    verify(pm_prepare_appearance_baseline_restore(opaque_token,ptr,0x12345,&desc)==5&&released==prefix_releases+1&&leases==0,
        "unreproducible constructor first22 bytes refuses and cleans exactly its own fresh caller lease");source_prefix_bad=false;
    group.fill(0x80);source_prestarted=true;const auto inflight_constructors=constructor_calls,inflight_releases=released;
    verify(pm_prepare_appearance_baseline_restore(opaque_token,ptr,0x12345,&desc)==5&&constructor_calls==inflight_constructors&&released==inflight_releases+1&&leases==0,
        "already-started resource never receives a constructor or full24 copy");source_prestarted=false;
    for(unsigned i=0;i<profile.snapshot_copy.size();++i){auto unsupported=profile;unsupported.snapshot_copy[i].hash[0]^=1;
        verify(c::configure_fixture(unsupported,true)&&pm_appearance_baseline_capability()==0&&pm_composition_source_bytes_v2()==24&&
            pm_prepare_appearance_baseline_restore(opaque_token,ptr,0x12345,&desc)==2,
            "each primary full24-copy profile dependency independently gates baseline restore without weakening generic Source24");}
    verify(c::configure_fixture(profile,true),"qualified snapshot copy profile restored");
    const auto generic_acquires=acquired;
    verify(pm_prepare_composition_v2(ptr,native_clear.data(),2,opaque_current.data(),3,&desc)==3&&acquired==generic_acquires,
        "generic caller-supplied Source24 never gains opaque-tail construction permission");
    group.fill(0x80);source_padding_bad=true;
    verify(pm_prepare_appearance_baseline_restore(opaque_token,ptr,0x12345,&desc)==0&&leases==1,"host-only original snapshot may rebuild a fresh source with a different uninitialized tail");source_padding_bad=false;
    c::SourceRow restored_tail{};std::memcpy(&restored_tail,source_bytes.data()+48,24);
    verify(restored_tail==opaque_current[2]&&source_lock_exact&&!source_lock_depth,"qualified constructor prefix then full24 copy retains the exact actual original tail under its native builder lock");
    source_complete();verify(pm_replace_composition(ptr,low(desc),desc.flags)==0,"original opaque-tail snapshot submits through the normal qualified mode2 replacement");attachment();
    verify(pm_release_composition(low(desc),desc.flags)==0&&pm_appearance_baseline_verified(opaque_token,ptr,0x12345)==1&&leases==0,
        "Kind1 original to Clear to full Reset requires exact all24 readback plus actor ownership and caller cleanup");
    const auto hit_constructors=constructor_calls,hit_releases=released;
    verify(pm_prepare_appearance_baseline_restore(opaque_token,ptr,0x12345,&desc)==0&&constructor_calls==hit_constructors&&leases==1,
        "exact full24 cache hit acquires a lease without reconstructing or rewriting existing source rows");
    verify(pm_release_composition(low(desc),desc.flags)==0&&released==hit_releases+1&&leases==0&&pm_release_appearance_baseline(opaque_token,ptr,0x12345)==0,
        "canceling unsubmitted exact cache reuse drains once then permits read-only snapshot disposal");
    // Desired selection is distinct from Reset baselines and cannot be replaced
    // by story observation. Only this actual-source capture grants replay.
    std::vector<c::SourceRow> chosen_rows;for(const auto& row:core_desired)chosen_rows.push_back({row.key,row.state,row.selected_state,row.category,0x1111,0});
    source_scene(chosen_rows.data(),static_cast<std::uint32_t>(chosen_rows.size()));group.fill(0x80);
    std::uint64_t intent_revision=0,refused_revision=0;
    SetLastError(0x1a2b);verify(pm_appearance_intent_capability()==1&&pm_capture_appearance_intent(ptr,0x34567,0,&intent_revision)==0&&intent_revision&&GetLastError()==0x1a2b,"desired actual Mandy32/clothes snapshot preserves LastError and acquires no native lease");
    const auto intent_acquires=acquired;
    std::array<c::OwnedPartObservation,128> owned_observation{};std::uint32_t observed_count=0;
    const auto head_record=leaf_fixture(0,mandy_head.key);verify(head_record!=0,"Mandy head metadata initially resident");const auto leaf_records_backup=leaf_records;for(auto& record:leaf_records){std::uint32_t key=0;std::memcpy(&key,record.data(),4);if(key==mandy_head.key)put(record.data(),0,std::uint32_t{0});}
    SetLastError(0x1a2b);verify(pm_observe_owned_appearance(ptr,owned_observation.data(),128,&observed_count)==0&&observed_count==chosen_rows.size()&&GetLastError()==0x1a2b,"owned definition/source observer survives catalog eviction with stable actual bindings and LastError");
    const auto missing_owned=std::find_if(owned_observation.begin(),owned_observation.begin()+observed_count,[](const auto& row){return row.source.key==mandy_head.key;});
    verify(missing_owned!=owned_observation.begin()+observed_count&&missing_owned->catalogue_status==0&&missing_owned->kind==1,"evicted actual head remains an owned definition, never falsely registered");
    verify(pm_capture_selected_appearance(ptr,targeted_parts.data(),128,&targeted_count)==4,"old registered metadata capture remains strict");
    verify(pm_prepare_appearance_intent(ptr,0x34567,intent_revision,&desc)!=0&&acquired==intent_acquires&&leases==0,"observation does not weaken provider-backed strict prepare or acquire any native lease");
    std::uint64_t fresh_intent=0;verify(pm_capture_appearance_intent(ptr,0x34567,intent_revision,&fresh_intent)==0&&fresh_intent&&acquired==intent_acquires,"successful explicit intent snapshot can retain actual owned source without catalog residency or mutation");intent_revision=fresh_intent;
    leaf_records=leaf_records_backup;
    verify(pm_observe_owned_appearance(ptr,nullptr,128,&observed_count)==3&&pm_observe_owned_appearance(ptr,owned_observation.data(),129,&observed_count)==3,"owned observation bounds/output checks remain strict");

    verify(pm_capture_appearance_intent(ptr,0x34567,0,&refused_revision)==4&&!refused_revision&&acquired==intent_acquires,"stale desired revision cannot overwrite explicit selection");
    std::array<c::SourceRow,128> wanted_rows{};std::uint32_t wanted_count=0;
    verify(pm_appearance_intent_original(0x34567,intent_revision,wanted_rows.data(),128,&wanted_count)==0&&wanted_count==chosen_rows.size()&&std::equal(chosen_rows.begin(),chosen_rows.end(),wanted_rows.begin()),"desired getter copies host-owned original24 rows, not a caller recipe");
    auto streamed=chosen_rows;std::erase_if(streamed,[&](const auto& row){return row.key==shoes.key;});source_scene(streamed.data(),static_cast<std::uint32_t>(streamed.size()));
    put(baseline_persona.data(),0x14,std::uint32_t{0x777});
    verify(pm_prepare_appearance_intent(ptr,0x34567,intent_revision,&desc)==0&&leases==1&&pm_appearance_intent_matches(0x34567,intent_revision,low(desc),desc.flags)==1,"fresh same-role target/selector may prepare recorded model/core and original clothes in one owner");
    verify(pm_capture_appearance_intent(ptr,0x34567,intent_revision,&refused_revision)==5&&!refused_revision&&pm_release_appearance_intent(0x34567,intent_revision)==5,"held desired owner prevents capture/discard races");
    source_complete();verify(pm_replace_composition(ptr,low(desc),desc.flags)==0,"desired selection uses original qualified mode2 without setting logical selector");attachment();
    verify(pm_release_composition(low(desc),desc.flags)==0&&leases==0,"desired complete selection and independent attachment release caller exactly once");
    std::uint64_t observed_ped=ptr;std::uint32_t observed_handle=handle;c::ActorObservation ticket{};
    SetLastError(0x1a2b);verify(pm_observe_appearance_actors(&observed_ped,&observed_handle,1,&ticket)==0&&ticket.ticket&&ticket.markers&&ticket.selector==0x777&&ticket.handle==handle&&GetLastError()==0x1a2b,"passive actor ticket uses real local selector/handle/markers and preserves LastError; no active-player claim");
    observed_handle^=1;verify(pm_observe_appearance_actors(&observed_ped,&observed_handle,1,&ticket)==0&&!ticket.ticket,"wrong full ECS handle cannot receive a scene actor discovery ticket");
    for(unsigned i=0;i<profile.snapshot_copy.size();++i){auto unsupported=profile;unsupported.snapshot_copy[i].hash[0]^=1;
        verify(c::configure_fixture(unsupported,true)&&pm_appearance_intent_capability()==0&&pm_prepare_appearance_intent(ptr,0x34567,intent_revision,&desc)==2,"every source-copy fingerprint gates desired replay independently");}
    verify(c::configure_fixture(profile,true)&&pm_release_appearance_intent(0x34567,intent_revision)==0,"clean desired metadata discard never mutates actor or native leases");
    put(baseline_persona.data(),0x14,std::uint32_t{0});
    put(persona_component.data(),0x50,reinterpret_cast<std::uintptr_t>(&logical_persona));
    source_scene(native_before.data(),3);group.fill(0x80);
    for(unsigned i=0;i<profile.source.size();++i){auto unsupported=profile;unsupported.source[i].hash[0]^=1;
        verify(c::configure_fixture(unsupported,true)&&pm_composition_capability()==1&&pm_composition_source_bytes_v2()==0,"each constructor and lock dependency independently gates version2 only");}
    verify(c::configure_fixture(profile,false)&&pm_composition_template_capability_v2()==0&&pm_prepare_composition_v2(ptr,native_before.data(),3,native_clear.data(),2,&desc)==7,"version2 constructor mutations require explicit experimental consent");
    verify(c::configure_fixture(profile,true),"version2 fixture profile restored");source24_testing=false;scene(before.data(),2);group.fill(0x80);
    auto bad=profile;bad.spans[14].hash[0]^=1;verify(!c::configure_fixture(bad,true),"native registry fingerprint mismatch blocks qualification");
    verify(pm_composition_profile_epoch_v3()==0&&pm_composition_metadata_observe_v3(batch_queries.data(),3,batch_parts.data())!=0,"failed profile installation invalidates passive evidence and refuses read-only batches");
    verify(c::configure_fixture(profile,true),"qualified profile restored");
    verify(pm_prepare_composition(ptr,before.data(),2,desired.data(),2,&desc)==0,"final direct lease acquired");
    fault_release=true;verify(pm_release_composition(low(desc),desc.flags)==6,"uncertain release is reported");fault_release=false;
    const auto release_calls=released;verify(pm_release_composition(low(desc),desc.flags)==3&&released==release_calls,"uncertain release is never repeated");
    verify(pm_prepare_composition(ptr,before.data(),2,desired.data(),2,&desc)==5,"uncertain ownership prevents new requests");
    verify(c::classify_category(0x596dbab8)==2&&c::classify_category(0xd26c92cc)==2&&c::classify_category(0x7505ef42)==2&&c::classify_category(0xcb9390d3)==2,"superhero costume, cape, masks and the unnamed costume piece category are clothing");
    verify(c::classify_category(0x4e347dc1)==2&&c::classify_category(0x1234abcd)==0,"existing clothing stays clothing and an unlisted category stays unknown");
    return checks;
}
