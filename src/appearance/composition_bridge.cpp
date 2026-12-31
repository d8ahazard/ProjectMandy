#include "composition_bridge.hpp"
#include "session_baseline.hpp"
#include "appearance_intent.hpp"
#include "selection_snapshot.hpp"
#include "tls_lock_profile.hpp"
#include "clothing_leaf_native.hpp"
#include "clothing_remove_bridge.hpp"
#include "targeted_provenance.hpp"
#include "clothing_leaf_bridge.hpp"
#include "mandy_identity_policy.hpp"
#include "replacement_identity.hpp"
#include "appearance.hpp"
#include "transient.hpp"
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

namespace pm::appearance::composition {
namespace {
using transient::ApplyResult;
using transient::Descriptor;
using transient::EmptyCapture;
constexpr unsigned nibble(char c){return c<='9'?c-'0':c-'a'+10;}
constexpr std::array<unsigned char,32> digest(const char* p){
 std::array<unsigned char,32> out{};
 for(unsigned i=0;i<32;++i)out[i]=static_cast<unsigned char>(nibble(p[i*2])*16+nibble(p[i*2+1]));
 return out;
}
// Hash, acquisition, disposal, cache identity, row expansion, and merge chain.
constexpr std::array<Span,profile_parts> spans{{
 {0x27978e0,163,digest("001617b53e7e2f0f832840b9e2bee67651fb54abdd393daeea39b7acba79ebed")},
 {0xb46a10,1812,digest("3e125587a5b2be32fb29b2d6c88dbcca26a24643a4bb9d22dde05f32d73f75c4")},
 {0xc3c670,356,digest("9bf33b71d2cb1ba1366b347651b2600cd8c89ca12132e91bb5703e9a61e303aa")},
 {0xb47170,88,digest("645ea68926b8b206de771881c3224d2745035616c080a9f183ef40173ab2183c")},
 {0x2774620,36,digest("420f8ab4355899490097ad98a789cf3a9c0f90ec4cfc9dbdb86c191430e7b4c0")},
 {0x2774650,826,digest("1023a8219b11df0af07f477e462576edea20a632c6edcbfc34b56b8b40f34889")},
 {0x50382e0,90,digest("1d69107d3ce33b660116a9730c6b4d65924e33b31a38b697646dd7867dc9431c")},
 {0x2795d70,83,digest("e570cb143df94c24a8864570fc691f74ba4b4b01b1e78ed4fe0041cb3423a186")},
 {0x19e4e60,151,digest("cd35a9fb4a451cea198653cd79d96e9a13b705009b6a2bc760c68bb522105902")},
 {0x6fbc0,33,digest("cd892a2017a693b1e0bbf397fa076bb8abddd81596bbc043ebfe72c26ca4f9a9")},
 {0xfe8650,231,digest("d0f1a0d9026239e1d877a125c86cc71b0e76c14cae53c2c0127cfa16446fbf5a")},
 {0x118dd90,121,digest("82d3493f9369cab020fcbc08cd0ea99a0c49957faa1317e8c09637349beaa12d")},
 {0x118e2b0,1275,digest("46b68cec02d1b7ae236b75280ab377f576335737c9a9719a54daaf92256d499e")},
 {0x2778940,253,digest("cd8e29e23b0a42a94ef042ab96145cefade9b0eb75053574f8dc698b3e3b1d06")},
 {0x65fb0,22,digest("dea28896fc3249c0b2452c55e61df9808d64a0dd76807e481b2b3ea56873a0a4")},
 {0x3e47940,86,digest("4917401482ff2a9851c484ed7ae4a1ca9a51aec7663a3730acc627172f544249")},
 {0x3e24460,287,digest("004af435a0701bb8775d2520c2474779d53a840b4b5b01882abd731ff416ce3d")},
 {0x50a16e0,256,digest("61b7311059d95622d4074459a1ee84ec43f0637efb335ececa8350c9d347cc2a")},
 {0x3eb12b0,128,digest("42298bf3fad74ff7c271840f7bede10e18e00f1ab4ddf6d84b3dad3a6191173a")},
 {0x3997f50,107,digest("eb76cb6619a486ab849ea9c476e1b24717f078b31100cec30b5b091f117a934e")},
 {0x3e98f10,952,digest("c233720b66eebe4011ee64d2e8edcf7889333c4e4a60a2ba75e89c0fc60ea322")}
}};
constexpr std::array<Span,attachment_parts> attachment_spans{{
 {0xcfb6f0,74,digest("04a75c8661651a99d4703a6ec5b4fcf6f605bb528766954309c137e27b818385")},
 {0x27749a0,153,digest("b2b66b79df885b1d44b7caecb47ed8926a8801739e3c9577f4b0ee3f0d8a042a")},
 {0xf9f000,272,digest("f5fd3bb0bd81be966605425b074e8cc7df8ed3f7544f22c40d2d95f3d8b3ad33")},
 {0xf9eef0,272,digest("d2c03da054aedbab842198e67f5540556fa393dc1b2801736b19284081b21e13")},
 {0xf9ee00,239,digest("d473d08920ae2012287111ce2fc8b0fe3cf768273e6c858d133d0c1061e068e3")},
 {0xf9ecf0,272,digest("7e6e281124992c5949e11d2171574aaeab0265b82e32ee48c2b4df126901e78e")}
}};
constexpr std::array<Span,mandy_parts> mandy_spans{{
 {0x1029fa0,33,digest("c0ad82676b5fed676d009cef776e22b74c1e2d104d96e349dc3874a114631cc9")},
 {0x4e23c00,256,digest("1af5747b1362455a249e0580d7b6daf9b695bcb78608eed5b664423f94eec43d")},
 {0x52efd90,256,digest("96f1361ece55bbe47c8b902889122f3b8d49074d8a1edf8b3db5890d04688b43")}
}};
constexpr std::array<Span,source_parts> source_spans{{
 {0x5567d20,90,digest("d0aef981e08840e8ff3089b4615fb9838b8de16458305c115447ab28bd04c58c")},
 {0xfd6e0,395,digest("9cb05f4cb1908f016ba79f07f2112897edc029de77562ecc95459e129855614a")},
 {0x522430,320,digest("30b1be38c3b2ce0789bab879ef34e396d1355b7f5cda3646a0078224d851a5cf")},
 {0x1808c0,173,digest("a8f0827093f2fa68e562857b7da53bfda14c748ee1483ae4d18aeafb87e94e0f")}
}};
// The two primary callers copy the complete constructed24B row, including the
// opaque final2 bytes that the row constructor itself leaves untouched.
constexpr std::array<Span,snapshot_copy_parts> snapshot_copy_spans{{
 {0x2776768,19,digest("3d3f0376339710570460aecbbe890a038e5ed565dae247f88492a61a30a071ab")},
 {0x2774850,22,digest("114441c35122c85c2db8fdbbe21fb4a5c5392fe883680bb98fb2c68ac4f08369")}
}};
enum class SourceBasis {ExactProvider,ActorCategory,ProviderCategory};
struct SourceAuthority {
    Descriptor provider{};std::uintptr_t resource{};SourceRow row{};
    SourceBasis basis{SourceBasis::ExactProvider};SourceRow template_row{};
    std::uint64_t ped{},model{};std::uint32_t handle{};
};
std::array<SourceAuthority,128> source_authority{};std::uint32_t source_authority_count=0,source_authority_next=0;
struct ReplacementCore {std::uint64_t model{},provider{};std::array<SourceRow,128> rows{};std::uint32_t count{};};
std::array<ReplacementCore,2> replacement_cores{};
struct ActorDetails {
    std::uint64_t ped{},model{};
    std::uint32_t handle{};
    replacement_identity::IntroducedDetails<SourceRow> details;
};
std::array<ActorDetails,2> actor_details{};
struct Binding {
 std::uintptr_t base=0;std::uint64_t size=0;bool consent=false;
 std::uint32_t timestamp=1794606036;
 std::array<Span,profile_parts> spans=composition::spans;
 std::uint32_t cache_count_rva=0x7895a20,cache_data_rva=0x7895a28;
 std::uint32_t stride_rva=0xabbeecc,indices_rva=0xabbeed8,pool_rva=0xabbeee8;
 std::array<Span,attachment_parts> attachment=attachment_spans;
 std::uint32_t attachment_dispatch_rva=0x6750b10;
 std::array<Span,mandy_parts> mandy=mandy_spans;
 std::array<Span,source_parts> source=source_spans;
 std::array<Span,snapshot_copy_parts> snapshot_copy=snapshot_copy_spans;
} binding;
std::mutex access;
std::uint64_t binding_epoch=1;
struct Owned {
 Descriptor desc{};std::array<Row,128> before{},rows{};
 std::uint32_t before_count=0,count=0,handle=0;std::uint64_t ped=0;std::uintptr_t resource=0;
 bool held=false,poisoned=false,submitted=false;
 std::uint64_t model=0;int body_action=0;Row body{};
 bool recovering=false,mandy_identity=false;
 bool provenance24=false;std::array<SourceRow,128> source_before{},source_rows{};
 std::uint64_t baseline_token=0;
 std::uint64_t baseline_session=0;
 std::uint64_t intent_revision=0,intent_session=0;session_baseline::Identity intent_target{};bool snapshot_authority=false;
} owned;
struct BodyAdded {std::uint64_t ped=0,model=0;std::uint32_t handle=0;Row row{};} body_added;
struct Recovery {
    std::array<Row,128> rows{};std::uint32_t count=0,handle=0;
    std::uint64_t ped=0,model=0;BodyAdded previous_body{};bool valid=false,mandy_identity=false;
    bool provenance24=false;std::array<SourceRow,128> source_rows{};bool snapshot_authority=false;
} recovery;
struct LeafReservation {std::uint64_t token{};leaf::Subject before{};BodyAdded previous_body{};} leaf_reservation;
std::uint64_t leaf_serial=0;
session_baseline::Store baselines;
intent::Store desired_intent;
struct PreserveError { DWORD saved=GetLastError(); ~PreserveError(){SetLastError(saved);} };
bool readable(std::uintptr_t ptr, std::size_t bytes) noexcept {
    if (ptr<0x10000 || !bytes || ptr>(std::numeric_limits<std::uintptr_t>::max)()-bytes) return false;
    const auto end=ptr+bytes;
    for (unsigned regions=0; ptr<end && regions<64; ++regions) {
        MEMORY_BASIC_INFORMATION info{};
        if (!VirtualQuery(reinterpret_cast<void*>(ptr),&info,sizeof(info)) || info.State!=MEM_COMMIT ||
            (info.Protect&(PAGE_GUARD|PAGE_NOACCESS)) || !(info.Protect&(PAGE_READONLY|PAGE_READWRITE|
            PAGE_WRITECOPY|PAGE_EXECUTE_READ|PAGE_EXECUTE_READWRITE|PAGE_EXECUTE_WRITECOPY))) return false;
        const auto start=reinterpret_cast<std::uintptr_t>(info.BaseAddress);
        if (!info.RegionSize || start>(std::numeric_limits<std::uintptr_t>::max)()-info.RegionSize) return false;
        const auto next=start+info.RegionSize;
        if(next<=ptr) return false;
        ptr=(std::min)(next,end);
    }
    return ptr==end;
}
bool writable(std::uintptr_t ptr,std::size_t bytes) noexcept {
    if(!readable(ptr,bytes))return false;const auto end=ptr+bytes;
    for(unsigned n=0;ptr<end&&n<64;++n){MEMORY_BASIC_INFORMATION info{};
        if(!VirtualQuery(reinterpret_cast<void*>(ptr),&info,sizeof(info))||!(info.Protect&(PAGE_READWRITE|PAGE_WRITECOPY|PAGE_EXECUTE_READWRITE|PAGE_EXECUTE_WRITECOPY)))return false;
        const auto next=reinterpret_cast<std::uintptr_t>(info.BaseAddress)+info.RegionSize;if(next<=ptr)return false;ptr=(std::min)(next,end);}
    return ptr==end;
}
bool copy(std::uintptr_t at,void* out,std::size_t bytes)noexcept{
    if(at<0x10000||!out||!bytes||at>UINTPTR_MAX-bytes)return false;
    SIZE_T done=0;return ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<void*>(at),out,bytes,&done)!=0&&done==bytes;
}
bool profile() noexcept {
    if(!binding.base || binding.size>UINT32_MAX || binding.size<4096 ||
       binding.base>(std::numeric_limits<std::uintptr_t>::max)()-binding.size) return false;
    IMAGE_DOS_HEADER dos{}; IMAGE_NT_HEADERS64 nt{};
    if(!copy(binding.base,&dos,sizeof(dos)) || dos.e_magic!=IMAGE_DOS_SIGNATURE ||
       dos.e_lfanew<0 || dos.e_lfanew>3500 || !copy(binding.base+dos.e_lfanew,&nt,sizeof(nt))) return false;
    return nt.Signature==IMAGE_NT_SIGNATURE && nt.FileHeader.Machine==IMAGE_FILE_MACHINE_AMD64 &&
        nt.FileHeader.TimeDateStamp==binding.timestamp && nt.OptionalHeader.Magic==IMAGE_NT_OPTIONAL_HDR64_MAGIC &&
        nt.OptionalHeader.SizeOfImage==binding.size;
}
template<std::size_t N> bool verify_fingerprints(const std::array<Span,N>& spans) noexcept {
    if(!profile()) return false;
    for(const auto& span:spans) {
        if(!span.bytes || span.bytes>2048 || span.rva>binding.size || span.bytes>binding.size-span.rva) return false;
        const auto address=binding.base+span.rva;
        MEMORY_BASIC_INFORMATION info{};
        if(!VirtualQuery(reinterpret_cast<void*>(address),&info,sizeof(info)) || info.State!=MEM_COMMIT ||
           (info.Protect&(PAGE_GUARD|PAGE_NOACCESS)) || !(info.Protect&(PAGE_EXECUTE|PAGE_EXECUTE_READ|
           PAGE_EXECUTE_READWRITE|PAGE_EXECUTE_WRITECOPY))) return false;
        std::array<unsigned char,2048> bytes{};std::array<unsigned char,32> hash{};
        if(!copy(address,bytes.data(),span.bytes)||!sha256(bytes.data(),span.bytes,hash))return false;
        if(hash!=span.hash&&binding.timestamp==1794606036&&span.rva==0xfd6e0&&span.bytes==395&&span.hash==source_spans[1].hash){
            const auto reader=[](std::uint64_t at,void* out,std::size_t size){return copy(static_cast<std::uintptr_t>(at),out,size);};
            const auto query=[](std::uint64_t at,TlsThunkPageInfo& out){
                MEMORY_BASIC_INFORMATION page{};if(!VirtualQuery(reinterpret_cast<const void*>(at),&page,sizeof(page)))return false;
                out={reinterpret_cast<std::uintptr_t>(page.AllocationBase),reinterpret_cast<std::uintptr_t>(page.BaseAddress),page.RegionSize,page.Protect,
                    page.State==MEM_COMMIT,page.Type==MEM_PRIVATE,(page.Protect&(PAGE_READONLY|PAGE_READWRITE|PAGE_WRITECOPY|PAGE_EXECUTE_READ|PAGE_EXECUTE_READWRITE|PAGE_EXECUTE_WRITECOPY))!=0,
                    (page.Protect&(PAGE_EXECUTE|PAGE_EXECUTE_READ|PAGE_EXECUTE_READWRITE|PAGE_EXECUTE_WRITECOPY))!=0,
                    (page.Protect&(PAGE_READWRITE|PAGE_WRITECOPY|PAGE_EXECUTE_READWRITE|PAGE_EXECUTE_WRITECOPY))!=0,(page.Protect&(PAGE_GUARD|PAGE_NOACCESS))!=0};return true;
            };
            if(normalize_victory_lock_tls(std::span<unsigned char>(bytes.data(),span.bytes),address,binding.base,binding.size,reader,query)!=TlsLockNormalization::Normalized||
                !sha256(bytes.data(),span.bytes,hash))return false;
        }
        if(hash!=span.hash)return false;
    }
    return true;
}
// A verified span set is trusted for at most one second, the same window as the
// trainer's passive proof; install() bumps binding_epoch, which drops every proof.
// Polling callers otherwise repeat a page query, copy and SHA-256 per span per call.
constexpr ULONGLONG fingerprint_proof_ms=1000;
struct FingerprintProof {const Span* spans=nullptr;std::uint64_t epoch=0;ULONGLONG at=0;};
std::array<FingerprintProof,8> fingerprint_proofs{};
template<std::size_t N> bool fingerprints(const std::array<Span,N>& spans) noexcept {
    const auto now=GetTickCount64();
    auto slot=std::find_if(fingerprint_proofs.begin(),fingerprint_proofs.end(),[&](const FingerprintProof& p){return p.spans==spans.data();});
    if(slot!=fingerprint_proofs.end()&&slot->epoch==binding_epoch&&now-slot->at<fingerprint_proof_ms)return true;
    if(slot==fingerprint_proofs.end())slot=std::min_element(fingerprint_proofs.begin(),fingerprint_proofs.end(),[](const FingerprintProof& a,const FingerprintProof& b){return a.at<b.at;});
    if(!verify_fingerprints(spans)){*slot={};return false;}
    *slot={spans.data(),binding_epoch,now};return true;
}
bool ped_handle(std::uint64_t ptr,std::uint32_t& handle) noexcept {
    if(ptr>(std::numeric_limits<std::uintptr_t>::max)()-0xa0 || !readable(static_cast<std::uintptr_t>(ptr),0xa0)) return false;
    return copy(static_cast<std::uintptr_t>(ptr)+0x9c,&handle,4) && (handle&0x3e0000)==0x60000;
}
constexpr std::uint32_t joaat(const char* text){
    std::uint32_t value=0;for(;*text;++text){value+=static_cast<unsigned char>(*text);value+=value<<10;value^=value>>6;}
    value+=value<<3;value^=value>>11;return value+(value<<15);
}
constexpr const char* clothing_names[]{"pants","bras","shorts","shirts","shades","tanktops","skirts","tshirts","socks","hats","undies","sweatshirts","shoes","watches","jackets","piercings","braceletleft","bracelets","dress","necklaces","boots","rings","hoodies","basebottoms","armortorso","gloves","costume","cape","masks"};
// Registered category of garment bb95c020 in the game's superhero costume
// (Lucia's Colossus, Jason's Costume Party); its source name is not resolved.
constexpr std::uint32_t costume_piece_category=0xcb9390d3;
constexpr const char* identity_names[]{"haircolor","browscolor","eyes","hair","fingernails","heads","chesthaircolor","beard","makeupeyeshadow","makeuplipstick","chesthair","toenails","bodyhair","teeth","makeupblush","eyecaps"};
std::uint32_t kind(std::uint32_t category) noexcept {
    if(category==joaat("bodynipples")||category==joaat("bodygenitals"))return 3;
    if(category==costume_piece_category)return 2;
    for(const auto* name:clothing_names)if(category==joaat(name))return 2;
    for(const auto* name:identity_names)if(category==joaat(name))return 1;
    return 0;
}
using Leaf=std::uintptr_t(*)(std::uint32_t,std::uint32_t);
using State=bool(*)(std::uint32_t,std::uint32_t,std::uint32_t);
bool query_leaf(std::uint32_t key,std::uint32_t state,std::uintptr_t& record) noexcept {
    __try{
        record=reinterpret_cast<Leaf>(binding.base+binding.spans[14].rva)(0,key);
        return record&&reinterpret_cast<State>(binding.base+binding.spans[15].rva)(0,key,state);
    }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
bool parent_record(std::uint32_t key,std::uintptr_t& record) noexcept {
    __try{record=reinterpret_cast<Leaf>(binding.base+binding.spans[14].rva)(0,key);return record!=0;}
    __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
bool metadata(std::uint32_t key,std::uint32_t state,Part& result) noexcept {
    result={};if(!key||!state)return false;
    std::uintptr_t record=0;if(!query_leaf(key,state,record))return false;
    std::array<std::array<unsigned char,88>,32> records{};std::array<std::uintptr_t,32> pointers{};
    std::uint32_t category=0,current_key=key;unsigned used=0;
    while(current_key&&!category){
        if(used==records.size())return false;for(unsigned i=0;i<used;++i)if(pointers[i]==record)return false;
        pointers[used]=record;auto& raw=records[used++];
        if(!copy(record,raw.data(),raw.size()))return false;
        std::uint32_t actual=0,parent=0;std::memcpy(&actual,raw.data(),4);std::memcpy(&parent,raw.data()+4,4);std::memcpy(&category,raw.data()+0x18,4);
        if(actual!=current_key)return false;current_key=parent;
        if(current_key&&!category&&!parent_record(current_key,record))return false;
    }
    for(unsigned i=0;i<used;++i){std::array<unsigned char,88> again{};if(!copy(pointers[i],again.data(),again.size())||again!=records[i])return false;}
    const auto context=key==0xc4a50ff5&&state==0x44e21c90?0x3a30a5f3u:key==0x7d49e472&&state==0x339ebdba?0xb2a72a35u:0u;
    result={key,state,category,context,kind(category),1};return true;
}
int guard(bool mutation=false) noexcept {
    if(!binding.base)return static_cast<int>(ApplyResult::Unconfigured);
    if(!fingerprints(binding.spans))return static_cast<int>(ApplyResult::UnsupportedImage);
    if(mutation&&!binding.consent)return static_cast<int>(ApplyResult::ExperimentalConsentRequired);
    return 0;
}
bool write_out(void* target,const void* value,std::size_t bytes) noexcept {
    __try{std::memcpy(target,value,bytes);return true;}
    __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
bool source_current(std::uint64_t ped,std::array<SourceRow,128>& rows,std::uint32_t& count){
    SourceProvenance snapshot;std::string why;
    const SelectionReadProfile selected{binding.base,binding.size,true,binding.stride_rva,binding.indices_rva,binding.pool_rva};
    if(!capture_with_salon_undo([](std::uint64_t at,void* out,std::size_t bytes){return copy(static_cast<std::uintptr_t>(at),out,bytes);},
        SourceReadProfile{selected,true},ped,snapshot,why)||snapshot.rows.size()>rows.size())return false;
    count=static_cast<std::uint32_t>(snapshot.rows.size());std::copy(snapshot.rows.begin(),snapshot.rows.end(),rows.begin());return true;
}
Row projection(const SourceRow& row) noexcept{return {row.key,row.state,row.selected_state,row.category,row.context};}
bool current(std::uint64_t ped,std::array<Row,128>& rows,std::uint32_t& count,bool allow_empty=false,bool provenance24=false){
    if(provenance24){std::array<SourceRow,128> actual{};if(!source_current(ped,actual,count)||(!count&&!allow_empty))return false;
        for(std::uint32_t i=0;i<count;++i)rows[i]=projection(actual[i]);return true;}
    SelectionSnapshot snapshot;std::string why;
    const SelectionReadProfile profile{binding.base,binding.size,true,binding.stride_rva,binding.indices_rva,binding.pool_rva};
    if(!capture_selection([](std::uint64_t at,void* out,std::size_t size){return copy(static_cast<std::uintptr_t>(at),out,size);},profile,ped,snapshot,why)||(!allow_empty&&snapshot.parts.empty()))return false;
    count=static_cast<std::uint32_t>(snapshot.parts.size());
    for(std::uint32_t i=0;i<count;++i){
        const auto& selected=snapshot.parts[i];Part part{};
        if(!metadata(selected.key,selected.state,part)||part.category!=selected.category)return false;
        rows[i]={part.key,part.state,part.state,part.category,part.context};
    }
    return true;
}
bool valid_rows(const std::array<Row,128>& rows,std::uint32_t count) noexcept {
    if(!count||count>128)return false;
    for(std::uint32_t i=0;i<count;++i){
        const auto& row=rows[i];Part part{};
        if((i&&rows[i-1].key>=row.key)||row.state!=row.selected_state||!metadata(row.key,row.state,part)||part.category!=row.category||part.context!=row.context)return false;
    }
    return true;
}
bool equal_rows(const std::array<Row,128>& a,std::uint32_t ac,const std::array<Row,128>& b,std::uint32_t bc) noexcept {
    if(ac!=bc)return false;for(std::uint32_t i=0;i<ac;++i){bool found=false;
        for(std::uint32_t j=0;j<bc;++j)if(a[i]==b[j]){found=true;break;}if(!found)return false;}return true;
}
bool protection(const std::array<Row,128>& before,std::uint32_t before_count,const std::array<Row,128>& desired,std::uint32_t desired_count,const Row* body_delta=nullptr) noexcept {
    unsigned protected_count=0;
    for(std::uint32_t i=0;i<before_count;++i)if(kind(before[i].category)!=2){
        ++protected_count;bool found=false;for(std::uint32_t j=0;j<desired_count;++j)found|=before[i]==desired[j];if(!found&&(!body_delta||before[i]!=*body_delta))return false;
    }
    if(!protected_count)return false;
    for(std::uint32_t i=0;i<desired_count;++i)if(kind(desired[i].category)!=2){
        bool found=false;for(std::uint32_t j=0;j<before_count;++j)found|=before[j]==desired[i];if(!found&&(!body_delta||desired[i]!=*body_delta))return false;
    }
    return true;
}
bool contains(const std::array<Row,128>& rows,std::uint32_t count,const Row& item) noexcept {
    for(std::uint32_t i=0;i<count;++i)if(rows[i]==item)return true;return false;
}
bool known_body(const Row& row) noexcept {
    return (row.key==0xc4a50ff5&&row.state==0x44e21c90&&row.selected_state==row.state&&row.category==0x560bfb65&&row.context==0x3a30a5f3)||
           (row.key==0x7d49e472&&row.state==0x339ebdba&&row.selected_state==row.state&&row.category==0x2a7a13a4&&row.context==0xb2a72a35);
}
bool body_delta(const std::array<Row,128>& before,std::uint32_t bc,const std::array<Row,128>& desired,std::uint32_t dc,int& action,Row& delta) noexcept {
    action=0;delta={};
    for(std::uint32_t i=0;i<bc;++i)if(kind(before[i].category)!=2&&!contains(desired,dc,before[i])){
        if(action||!known_body(before[i]))return false;action=-1;delta=before[i];
    }
    for(std::uint32_t i=0;i<dc;++i)if(kind(desired[i].category)!=2&&!contains(before,bc,desired[i])){
        if(action||!known_body(desired[i]))return false;action=1;delta=desired[i];
    }
    return true;
}
bool actual_model(std::uint64_t ped,std::uint64_t& model) noexcept {
    std::uintptr_t info=0,again=0;std::uint64_t check=0;
    return copy(static_cast<std::uintptr_t>(ped)+0x20,&info,8)&&info<UINT64_MAX-0x68&&
        copy(info+0x60,&model,8)&&model&&copy(static_cast<std::uintptr_t>(ped)+0x20,&again,8)&&again==info&&copy(info+0x60,&check,8)&&check==model;
}
bool body_profile(std::uint64_t model,const std::array<Row,128>& rows,std::uint32_t count,const Row& target) noexcept {
    auto has=[&](std::uint32_t key){for(std::uint32_t i=0;i<count;++i)if(rows[i].key==key&&rows[i].selected_state==0x44e21c90)return true;return false;};
    if(target.key==0xc4a50ff5){
        if(model!=0x6b13b6b43f959856ull&&model!=0x95460bfdb3907738ull)return false;
        return (has(0xda41b1ae)&&has(0x806b7d17)&&has(0x2d338191))||
               (has(0x144e6ee3)&&has(0x492eee75)&&has(0x07d27af3));
    }
    return target.key==0x7d49e472&&model==0xfbf1dae41545b75dull&&has(0x1ffa54dc)&&has(0xb9bab173)&&has(0x25789079);
}
bool actual_persona(std::uint32_t handle,std::uint32_t& persona) noexcept {
    if(!fingerprints(binding.mandy))return false;
    std::uintptr_t first=0,second=0,record=0,recheck=0;std::uint32_t again=0;
    using Getter=void*(*)(std::uint32_t);
    __try {first=reinterpret_cast<std::uintptr_t>(reinterpret_cast<Getter>(binding.base+binding.mandy[0].rva)(handle));}
    __except(EXCEPTION_EXECUTE_HANDLER){return false;}
    if(first<0x10000||first>UINTPTR_MAX-0x58||!copy(first+0x50,&record,8)||!copy(record,&persona,4))return false;
    __try {second=reinterpret_cast<std::uintptr_t>(reinterpret_cast<Getter>(binding.base+binding.mandy[0].rva)(handle));}
    __except(EXCEPTION_EXECUTE_HANDLER){return false;}
    return second==first&&copy(second+0x50,&recheck,8)&&recheck==record&&copy(record,&again,4)&&again==persona;
}
bool mandy_protection(std::uint32_t handle,std::uint64_t model,const std::array<Row,128>& before,std::uint32_t before_count,const std::array<Row,128>& desired,std::uint32_t count){
    std::uint32_t persona=0;if(!actual_persona(handle,persona))return false;std::string why;
    auto registered=[](const Row& row){Part part{};return metadata(row.key,row.state,part)&&part.category==row.category&&part.context==row.context;};
    auto replaceable=[](const Row& row){const auto value=kind(row.category);return value!=2&&value!=3;};
    return mandy_identity::validate(model,persona,std::span<const Row>(before.data(),before_count),std::span<const Row>(desired.data(),count),registered,replaceable,why);
}
struct SourceSpan{const Row* rows;std::uint32_t count,padding;};
static_assert(sizeof(SourceSpan)==16);
using Hash=std::uint32_t(*)(const Row*,std::int32_t);
using Acquire=void*(*)(const Descriptor*,std::uint32_t,const void*,const SourceSpan*);
using Dispose=void(*)(const Descriptor*);
using CacheKey=void(*)(std::uint32_t*,const Descriptor*);
using Merge=bool(*)(void*,const Descriptor*,std::uint8_t,void*,const EmptyCapture*,const EmptyCapture*);
bool hash_rows(const Row* rows,std::uint32_t count,std::uint32_t& hash) noexcept {
    __try{hash=reinterpret_cast<Hash>(binding.base+binding.spans[0].rva)(rows,static_cast<std::int32_t>(count));return hash!=0;}
    __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
bool cache_key(const Descriptor* desc,std::array<std::uint32_t,2>& key) noexcept {
    __try{reinterpret_cast<CacheKey>(binding.base+binding.spans[3].rva)(key.data(),desc);return true;}
    __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
int acquire(const Descriptor* desc,const Row* rows,std::uint32_t count,std::uintptr_t& resource) noexcept {
    alignas(16) const std::array<float,4> origin{};const SourceSpan span{rows,count,0};
    __try{
        resource=reinterpret_cast<std::uintptr_t>(reinterpret_cast<Acquire>(binding.base+binding.spans[1].rva)(desc,0x1d,origin.data(),&span));
        return static_cast<int>(resource?ApplyResult::Accepted:ApplyResult::EngineRejected);
    }__except(EXCEPTION_EXECUTE_HANDLER){return static_cast<int>(ApplyResult::EngineFault);}
}
int dispose(const Descriptor* desc) noexcept {
    __try{reinterpret_cast<Dispose>(binding.base+binding.spans[2].rva)(desc);return 0;}
    __except(EXCEPTION_EXECUTE_HANDLER){return static_cast<int>(ApplyResult::EngineFault);}
}
int submit(std::uint64_t ped,const Descriptor* desc) noexcept {
    const EmptyCapture first{},second{};
    __try{return static_cast<int>(reinterpret_cast<Merge>(binding.base+binding.spans[8].rva)(
        reinterpret_cast<void*>(ped),desc,2,nullptr,&first,&second)?ApplyResult::Accepted:ApplyResult::EngineRejected);}
    __except(EXCEPTION_EXECUTE_HANDLER){return static_cast<int>(ApplyResult::EngineFault);}
}
int cached(const Descriptor& desc,std::uintptr_t& resource) noexcept {
    std::array<std::uint32_t,2> key{};resource=0;if(!cache_key(&desc,key))return -1;
    const auto ca=binding.base+binding.cache_count_rva,pa=binding.base+binding.cache_data_rva;
    std::uint32_t count=0;std::uintptr_t data=0;
    if(binding.cache_count_rva>binding.size||binding.cache_data_rva>binding.size||
       4>binding.size-binding.cache_count_rva||8>binding.size-binding.cache_data_rva||
       !copy(ca,&count,4)||!copy(pa,&data,8)||!count||count>8192||(count&(count-1)))return -1;
    if(data>(std::numeric_limits<std::uintptr_t>::max)()-static_cast<std::size_t>(count)*272)return -1;
    auto index=(key[0]>>7)&(count-1);
    for(std::uint32_t seen=0;seen<count;++seen,index=(index+1)&(count-1)){
        std::array<unsigned char,272> group{},again{};const auto at=data+static_cast<std::size_t>(index)*272;
        if(!copy(at,group.data(),group.size()))return -1;bool empty=false;unsigned matches=0;
        for(unsigned slot=0;slot<16;++slot){
            empty|=group[slot]==0x80;if(group[slot]!=(key[0]&127))continue;
            std::uint32_t k=0,s=0;std::memcpy(&k,group.data()+16+slot*16,4);std::memcpy(&s,group.data()+20+slot*16,4);
            if(k==key[0]&&s==key[1]){std::memcpy(&resource,group.data()+24+slot*16,8);++matches;}
        }
        std::uint32_t count_after=0;std::uintptr_t data_after=0;
        if(!copy(at,again.data(),again.size())||again!=group||!copy(ca,&count_after,4)||!copy(pa,&data_after,8)||count_after!=count||data_after!=data)return -1;
        if(matches>1||(matches&&!resource))return -1;
        if(matches)return 1;if(empty)return 0;
    }
    return -1;
}
bool source_exact24(std::uintptr_t resource,const Descriptor& desc,const std::array<SourceRow,128>& rows,std::uint32_t count) noexcept {
    if(!count||count>128||resource>UINTPTR_MAX-0x3ec)return false;
    Descriptor first{},last{};struct Header{std::uint32_t capacity,count;std::uintptr_t pointer;bool operator==(const Header&)const=default;};
    Header a{},b{};std::array<SourceRow,128> actual{},again{};
    if(!copy(resource+0x3e0,&first,12)||std::memcmp(&first,&desc,12)||!copy(resource+0x188,&a,16)||a.count!=count||a.count>a.capacity||a.capacity>4096||
        !copy(a.pointer,actual.data(),count*24u)||!std::equal(rows.begin(),rows.begin()+count,actual.begin())||
        !copy(resource+0x188,&b,16)||a!=b||!copy(a.pointer,again.data(),count*24u)||actual!=again||
        !copy(resource+0x3e0,&last,12)||std::memcmp(&first,&last,12))return false;return true;
}
bool source_exact(std::uintptr_t resource,const Descriptor& desc,const std::array<Row,128>& rows,std::uint32_t count) noexcept {
    if(owned.provenance24&&resource==owned.resource&&count==owned.count&&std::memcmp(&desc,&owned.desc,12)==0)
        return source_exact24(resource,desc,owned.source_rows,count);
    if(resource>(std::numeric_limits<std::uintptr_t>::max)()-0x3ec)return false;
    Descriptor actual{},again{};std::array<unsigned char,16> header{},check{};
    if(!copy(resource+0x3e0,&actual,12)||std::memcmp(&actual,&desc,12)||!copy(resource+0x188,header.data(),header.size()))return false;
    std::uint32_t capacity=0,source_count=0;std::uintptr_t source=0;
    std::memcpy(&capacity,header.data(),4);std::memcpy(&source_count,header.data()+4,4);std::memcpy(&source,header.data()+8,8);
    if(source_count!=count||source_count>capacity||capacity>4096||source>(std::numeric_limits<std::uintptr_t>::max)()-count*24u)return false;
    std::array<unsigned char,128*24> bytes{},recheck{};
    if(!copy(source,bytes.data(),count*24u))return false;
    for(std::uint32_t i=0;i<count;++i)if(std::memcmp(bytes.data()+i*24,&rows[i],20)||bytes[i*24+20]!=0||bytes[i*24+21]>1)return false;
    return copy(source,recheck.data(),count*24u)&&bytes==recheck&&copy(resource+0x188,check.data(),check.size())&&header==check&&
        copy(resource+0x3e0,&again,12)&&!std::memcmp(&again,&actual,12);
}
std::uint32_t definitions(std::uintptr_t resource,const Descriptor& desc,const std::array<Row,128>& rows,std::uint32_t count) noexcept {
    if(!source_exact(resource,desc,rows,count))return UINT32_MAX;
    std::array<unsigned char,16> header{},again{};
    if(!copy(resource+0x270,header.data(),header.size()))return UINT32_MAX;
    std::uint32_t capacity=0,defined=0;std::uintptr_t parts=0;
    std::memcpy(&capacity,header.data(),4);std::memcpy(&defined,header.data()+4,4);std::memcpy(&parts,header.data()+8,8);
    if(capacity>4096||defined>capacity||(capacity&&!parts)||parts>(std::numeric_limits<std::uintptr_t>::max)()-static_cast<std::size_t>(defined)*128)return UINT32_MAX;
    if(defined<count)return 0;if(defined!=count)return UINT32_MAX;
    std::array<bool,128> found{};
    for(std::uint32_t i=0;i<defined;++i){
        std::array<unsigned char,128> part{},check{};const auto at=parts+static_cast<std::size_t>(i)*128;
        if(!copy(at,part.data(),part.size()))return UINT32_MAX;
        std::uint32_t key=0,state=0,category=0;std::memcpy(&key,part.data()+0x50,4);std::memcpy(&state,part.data()+0x3c,4);std::memcpy(&category,part.data()+0x54,4);
        bool matched=false;
        for(std::uint32_t j=0;j<count;++j)if(rows[j].key==key&&rows[j].selected_state==state&&rows[j].category==category){if(found[j])return UINT32_MAX;found[j]=true;matched=true;break;}
        if(!matched||!copy(at,check.data(),check.size())||part!=check)return UINT32_MAX;
    }
    return copy(resource+0x270,again.data(),again.size())&&header==again&&source_exact(resource,desc,rows,count)?1u:UINT32_MAX;
}
bool matches(std::uint64_t low,std::uint32_t high) noexcept {
    return owned.held&&!owned.poisoned&&owned.desc.key==static_cast<std::uint32_t>(low)&&owned.desc.state==static_cast<std::uint32_t>(low>>32)&&owned.desc.flags==high;
}
bool attachment_profile() noexcept {
    if(!fingerprints(binding.attachment)||binding.attachment_dispatch_rva>binding.size||16>binding.size-binding.attachment_dispatch_rva)return false;
    std::array<std::int32_t,4> dispatch{};
    if(!copy(binding.base+binding.attachment_dispatch_rva,dispatch.data(),16))return false;
    constexpr std::array<std::uint32_t,4> cases{0x1d,0x3e,0x28,0x33};
    for(unsigned i=0;i<4;++i)if(static_cast<std::int64_t>(binding.attachment_dispatch_rva)+dispatch[i]!=static_cast<std::int64_t>(binding.attachment[0].rva)+cases[i])return false;
    return true;
}
std::uint32_t attached() {
    constexpr auto invalid=UINT32_MAX;
    if(!owned.held||owned.poisoned||!owned.submitted||!owned.resource||!attachment_profile())return invalid;
    SelectionSnapshot first,last;std::string why;
    const SelectionReadProfile selection{binding.base,binding.size,true,binding.stride_rva,binding.indices_rva,binding.pool_rva};
    const auto reader=[](std::uint64_t at,void* out,std::size_t size){return copy(static_cast<std::uintptr_t>(at),out,size);};
    if(!capture_selection(reader,selection,owned.ped,first,why)||first.handle!=owned.handle)return invalid;
    std::uint64_t model=0;if(!actual_model(owned.ped,model)||model!=owned.model)return invalid;
    // The context begins at component+C8. Its +288 build lock covers both the
    // component owner array and the corresponding resource actor references.
    const auto component=first.component;std::uint8_t lock=1,stage=0,needed=0;
    if(component>UINT64_MAX-0x351||!copy(component+0x350,&lock,1)||lock||!copy(component+0x2f0,&stage,1)||stage>3)return invalid;
    struct Header{std::uint32_t capacity,count;std::uintptr_t pointer;bool operator==(const Header&)const=default;};
    static_assert(sizeof(Header)==16);
    Header owners{},actors{},owners_after{},actors_after{};
    if(!copy(component+0x150,&owners,16)||owners.capacity>64||owners.count>24||owners.count>owners.capacity)return invalid;
    std::vector<std::uintptr_t> owner_rows(owners.count),owner_again(owners.count);
    if(owners.count&&!copy(owners.pointer,owner_rows.data(),owners.count*8))return invalid;
    const auto found=std::count(owner_rows.begin(),owner_rows.end(),owned.resource);
    if(found>1)return invalid;
    if(!found)return 0;
    // F9F000/F9EEF0/F9EE00/F9ECF0 record CPed pointers separately from
    // the request's DWORD caller IDs. Disposing our caller ID cannot erase
    // this independent actor reference (27749A0 ORs both reference counts).
    constexpr std::array<std::uint32_t,4> offsets{0x440,0x450,0x28,0x410};
    constexpr std::array<std::uint8_t,4> masks{15,7,3,1};
    const auto actor_address=owned.resource+offsets[stage];
    if(owned.resource>UINT64_MAX-0x480||!copy(actor_address,&actors,16)||actors.capacity>4096||actors.count>actors.capacity)return invalid;
    std::vector<std::uintptr_t> actor_rows(actors.count),actor_again(actors.count);
    if(actors.count&&!copy(actors.pointer,actor_rows.data(),actors.count*8))return invalid;
    const bool reverse=std::find(actor_rows.begin(),actor_rows.end(),static_cast<std::uintptr_t>(owned.ped))!=actor_rows.end();
    if(!copy(owned.resource+0x38,&needed,1)||(needed&masks[stage])!=masks[stage])return invalid;
    Descriptor actual{},again{};if(!copy(owned.resource+0x3e0,&actual,12)||std::memcmp(&actual,&owned.desc,12))return invalid;
    std::uint8_t lock_after=1,stage_after=0,needed_after=0;std::uint64_t model_after=0;
    if(!copy(component+0x150,&owners_after,16)||owners_after!=owners||!copy(actor_address,&actors_after,16)||actors_after!=actors||
       (owners.count&&!copy(owners.pointer,owner_again.data(),owners.count*8))||owner_rows!=owner_again||
       (actors.count&&!copy(actors.pointer,actor_again.data(),actors.count*8))||actor_rows!=actor_again||
       !copy(component+0x350,&lock_after,1)||lock_after||!copy(component+0x2f0,&stage_after,1)||stage_after!=stage||
       !copy(owned.resource+0x38,&needed_after,1)||needed_after!=needed||!copy(owned.resource+0x3e0,&again,12)||std::memcmp(&again,&actual,12)||
       !actual_model(owned.ped,model_after)||model_after!=model||!capture_selection(reader,selection,owned.ped,last,why)||last.component!=component||last.handle!=first.handle)return invalid;
    return reverse?1u:0u;
}
bool install(const Binding& value) noexcept {
    if(owned.held||owned.poisoned||recovery.valid||leaf_reservation.token)return false;
    if(++binding_epoch==0)++binding_epoch;
    binding=value;source_authority={};source_authority_count=source_authority_next=0;replacement_cores={};actor_details={};
    if(!fingerprints(binding.spans)){binding={};return false;}
    HMODULE module=nullptr;
    if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,
       reinterpret_cast<LPCWSTR>(&pm_composition_capability),&module)){binding={};fingerprint_proofs={};return false;}
    return true;
}
}
bool configure(void* base,std::uint64_t size,bool consent) noexcept {
    PreserveError error;std::lock_guard lock(access);return install({reinterpret_cast<std::uintptr_t>(base),size,consent});
}
#ifdef PM_APPEARANCE_TEST
bool configure_fixture(const FixtureProfile& value,bool consent) noexcept {
    PreserveError error;std::lock_guard lock(access);
    Binding candidate{reinterpret_cast<std::uintptr_t>(value.base),value.size,consent,value.timestamp};
    candidate.spans=value.spans;candidate.cache_count_rva=value.cache_count_rva;candidate.cache_data_rva=value.cache_data_rva;
    candidate.stride_rva=value.stride_rva;candidate.indices_rva=value.indices_rva;candidate.pool_rva=value.pool_rva;
    candidate.attachment=value.attachment;candidate.attachment_dispatch_rva=value.attachment_dispatch_rva;candidate.mandy=value.mandy;candidate.source=value.source;candidate.snapshot_copy=value.snapshot_copy;
    return install(candidate);
}
#endif

bool source24_profile() noexcept{return !guard()&&fingerprints(binding.source);}
bool snapshot_copy_profile()noexcept{return source24_profile()&&fingerprints(binding.snapshot_copy);}
bool row_metadata(const SourceRow& row,bool actual_context=false) noexcept {
    std::uintptr_t requested=0;Part part{};return row.key&&row.state&&row.selected_state&&(row.context||actual_context)&&(row.extra&0xffff0000u)==0&&
        (row.extra&0xff)<=1&&((row.extra>>8)&0xff)<=1&&metadata(row.key,row.selected_state,part)&&
        part.category==row.category&&query_leaf(row.key,row.state,requested);
}
bool source24_rows(const std::array<SourceRow,128>& rows,std::uint32_t count,bool actual_context=false) noexcept {
    if(!count||count>128)return false;
    for(std::uint32_t i=0;i<count;++i){if(!row_metadata(rows[i],actual_context))return false;for(std::uint32_t j=0;j<i;++j)if(rows[i].key==rows[j].key)return false;}return true;
}
// A baseline restore observes the current actor; these rows are never passed to
// the constructor. Actual registered clothing may carry opaque padding in its
// final DWORD. Retain and compare that DWORD verbatim without interpreting it.
bool baseline_observed_rows(const std::array<SourceRow,128>& rows,std::uint32_t count,
    const session_baseline::Snapshot* original=nullptr)noexcept{
    if(!count||count>128)return false;
    for(std::uint32_t i=0;i<count;++i){const auto& row=rows[i];Part part{};std::uintptr_t requested=0;
        if(!row.key||!row.state||!row.selected_state||!metadata(row.key,row.selected_state,part)||part.category!=row.category||
           !query_leaf(row.key,row.state,requested))return false;
        if(part.kind!=2&&!row_metadata(row,true)){
            bool captured=false;
            if(original&&(row.extra&0xff)<=1&&((row.extra>>8)&0xff)<=1)
                for(std::uint32_t j=0;j<original->count;++j){const auto& prior=original->rows[j];
                    captured|=prior.key==row.key&&prior.state==row.state&&prior.category==row.category&&prior.extra==row.extra;
                }
            if(!captured)return false;
        }
        for(std::uint32_t j=0;j<i;++j)if(rows[j].key==row.key)return false;
    }return true;
}
// Only an actual host-owned original snapshot may retain opaque tail bytes.
// The constructor still has to reproduce its first22 bytes exactly at restore.
bool baseline_snapshot_rows(const std::array<SourceRow,128>& rows,std::uint32_t count)noexcept{
    if(!count||count>128)return false;
    for(std::uint32_t i=0;i<count;++i){const auto& row=rows[i];Part part{};std::uintptr_t requested=0;
        if(!row.key||!row.state||!row.selected_state||(row.extra&0xff)>1||((row.extra>>8)&0xff)>1||
           !metadata(row.key,row.selected_state,part)||part.category!=row.category||!query_leaf(row.key,row.state,requested))return false;
        for(std::uint32_t j=0;j<i;++j)if(rows[j].key==rows[i].key)return false;
    }return true;
}

// The caller supplies only its held native descriptor, never a resource pointer.
// Cache identity and the complete row are revalidated again before acquisition.
bool provider_source(const Descriptor& desc,std::uint32_t key,std::uint32_t state,SourceRow& out,std::uintptr_t& resource,SourceDiagnostic* diagnostic=nullptr) noexcept {
    SourceDiagnostic detail{};const auto stop=[&](std::uint32_t stage){detail.stage=stage;if(diagnostic)*diagnostic=detail;return false;};
    if(desc.flags!=0xff030404||!desc.key||!desc.state)return stop(1);
    detail.cache_result=cached(desc,resource);
    if(detail.cache_result!=1||resource>UINTPTR_MAX-0x3ec)return stop(2);
    Descriptor actual{},again{};std::uint8_t ready=0;
    if(!copy(resource+0x3e0,&actual,12)||std::memcmp(&actual,&desc,12))return stop(3);
    if(!copy(resource+0x39,&ready,1))return stop(4);detail.ready=ready;
    // This exact provider descriptor requests stage03. 19E4DD0 passes its
    // byteA to2797CC0/55B1FC0, whose bit2 branch requires ready&3==3.
    // This grants stable metadata authority only: the new complete recipe
    // retains its separate FF0F0002 readiness, definitions and apply checks.
    if((ready&3)!=3)return stop(4);
    struct Header{std::uint32_t capacity,count;std::uintptr_t pointer;bool operator==(const Header&)const=default;};Header a{},b{};
    if(!copy(resource+0x188,&a,16)||a.count>a.capacity||a.capacity>4096)return stop(5);detail.source_count=a.count;
    std::array<SourceRow,4096> rows{},after{};
    if(a.count&&!copy(a.pointer,rows.data(),a.count*24u))return stop(6);
    bool found=false;
    for(std::uint32_t i=0;i<a.count;++i)if(rows[i].key==key&&rows[i].selected_state==state){
        ++detail.matches;detail.metadata_valid=row_metadata(rows[i])?1u:0u;
        if(!detail.metadata_valid)return stop(8);if(found&&out!=rows[i])return stop(9);out=rows[i];found=true;detail.row_valid=1;
    }
    if(!found)return stop(7);
    std::uintptr_t cache_after=0;
    const bool stable=copy(resource+0x188,&b,16)&&a==b&&(!a.count||copy(a.pointer,after.data(),a.count*24u))&&rows==after&&
        copy(resource+0x3e0,&again,12)&&!std::memcmp(&desc,&again,12)&&copy(resource+0x39,&ready,1)&&(ready&3)==3&&cached(desc,cache_after)==1&&cache_after==resource;
    if(!stable)return stop(10);detail.stable=1;detail.stage=11;if(diagnostic)*diagnostic=detail;return true;
}
bool proven_source(const SourceRow& row) noexcept {
    for(std::uint32_t i=0;i<source_authority_count;++i)if(source_authority[i].basis==SourceBasis::ExactProvider&&source_authority[i].row==row){
        SourceRow current{};std::uintptr_t resource=0;
        return provider_source(source_authority[i].provider,row.key,row.selected_state,current,resource)&&resource==source_authority[i].resource&&current==row;
    }return false;
}
void retain_authority(const SourceAuthority& receipt) noexcept {
    std::uint32_t index=source_authority_count;
    for(std::uint32_t i=0;i<source_authority_count;++i)if(source_authority[i].row.key==receipt.row.key){index=i;break;}
    if(index==source_authority.size())index=source_authority_next++%static_cast<std::uint32_t>(source_authority.size());
    source_authority[index]=receipt;if(index==source_authority_count)++source_authority_count;
}
bool replacement_source(const Descriptor& desc,std::array<SourceRow,128>& rows,std::uint32_t& count) noexcept {
    const auto low=(static_cast<std::uint64_t>(desc.state)<<32)|desc.key;
    if(desc.flags!=0xff030404||!replacement_identity::donor_model(low))return false;
    std::uintptr_t resource=0;if(cached(desc,resource)!=1||resource>UINTPTR_MAX-0x3ec)return false;
    struct Header{std::uint32_t capacity,count;std::uintptr_t pointer;bool operator==(const Header&)const=default;};
    Descriptor first{},last{};Header a{},b{};std::uint8_t ready=0;
    if(!copy(resource+0x3e0,&first,12)||std::memcmp(&first,&desc,12)||!copy(resource+0x39,&ready,1)||(ready&3)!=3||
       !copy(resource+0x188,&a,16)||!a.count||a.count>128||a.count>a.capacity||a.capacity>4096||!copy(a.pointer,rows.data(),a.count*24u))return false;
    for(std::uint32_t i=0;i<a.count;++i){if(!row_metadata(rows[i],true))return false;
        for(std::uint32_t j=0;j<i;++j)if(rows[i].key==rows[j].key)return false;}
    std::array<SourceRow,128> again{};std::uintptr_t after=0;
    if(!copy(resource+0x188,&b,16)||a!=b||!copy(a.pointer,again.data(),a.count*24u)||rows!=again||
       !copy(resource+0x3e0,&last,12)||std::memcmp(&first,&last,12)||!copy(resource+0x39,&ready,1)||(ready&3)!=3||cached(desc,after)!=1||after!=resource)return false;
    count=a.count;return true;
}
bool complete_replacement(std::span<const SourceRow> rows){
    if(intent::complete_mandy(rows))return true;
    for(const auto& core:replacement_cores)if(core.count&&replacement_identity::styled_core_matches(rows,std::span<const SourceRow>{core.rows.data(),core.count},kind))return true;
    return false;
}
int replacement_rows_v3(std::uint64_t low,std::uint32_t high,void* out,std::uint32_t capacity,std::uint32_t* count_out){
    PreserveError error;std::lock_guard lock(access);if(const auto code=guard())return code;
    if(!source24_profile()||!out||!count_out||!capacity||capacity>128)return 3;
    std::array<SourceRow,128> rows{};std::uint32_t count=0;
    const Descriptor desc{static_cast<std::uint32_t>(low),static_cast<std::uint32_t>(low>>32),high};
    if(!replacement_source(desc,rows,count)||count>capacity)return 3;
    return write_out(out,rows.data(),count*24u)&&write_out(count_out,&count,4)?0:6;
}
bool template_roles_equal(const SourceRow& a,const SourceRow& b) noexcept {
    return a.category==b.category&&a.context==b.context&&a.extra==b.extra;
}
bool actor_template(const std::array<SourceRow,128>& rows,std::uint32_t count,std::uint32_t category,SourceRow& out) noexcept {
    bool found=false;
    for(std::uint32_t i=0;i<count;++i)if(rows[i].category==category&&kind(category)==2){
        if(!row_metadata(rows[i],true)||(found&&!template_roles_equal(out,rows[i])))return false;
        if(!found)out=rows[i];found=true;
    }return found;
}
bool provider_template(const Descriptor& desc,std::uint32_t category,SourceRow& out,std::uintptr_t& resource) noexcept {
    if(desc.flags!=0xff030404||!desc.key||!desc.state||kind(category)!=2||cached(desc,resource)!=1||resource>UINTPTR_MAX-0x3ec)return false;
    Descriptor first{},last{};std::uint8_t ready=0;
    if(!copy(resource+0x3e0,&first,12)||std::memcmp(&desc,&first,12)||!copy(resource+0x39,&ready,1)||(ready&15)!=15)return false;
    struct Header{std::uint32_t capacity,count;std::uintptr_t pointer;bool operator==(const Header&)const=default;};Header a{},b{};
    if(!copy(resource+0x188,&a,16)||a.count>a.capacity||a.capacity>4096)return false;
    std::array<SourceRow,4096> rows{},again{};
    if(a.count&&!copy(a.pointer,rows.data(),a.count*24u))return false;
    bool found=false;
    for(std::uint32_t i=0;i<a.count;++i)if(rows[i].category==category){
        if(!row_metadata(rows[i])||(found&&!template_roles_equal(out,rows[i])))return false;
        if(!found)out=rows[i];found=true;
    }
    std::uintptr_t after=0;
    return found&&copy(resource+0x188,&b,16)&&a==b&&(!a.count||copy(a.pointer,again.data(),a.count*24u))&&rows==again&&
        copy(resource+0x3e0,&last,12)&&!std::memcmp(&first,&last,12)&&copy(resource+0x39,&ready,1)&&(ready&15)==15&&cached(desc,after)==1&&after==resource;
}
bool proven_template(std::uint64_t ped,std::uint64_t model,std::uint32_t handle,const std::array<SourceRow,128>& before,std::uint32_t count,const SourceRow& row) noexcept {
    Part part{};if(!row_metadata(row,true)||!metadata(row.key,row.selected_state,part)||part.kind!=2)return false;
    for(std::uint32_t i=0;i<source_authority_count;++i){const auto& receipt=source_authority[i];
        if(receipt.basis==SourceBasis::ExactProvider||receipt.row!=row||receipt.ped!=ped||receipt.model!=model||receipt.handle!=handle)continue;
        if(!template_roles_equal(row,receipt.template_row)||row.state!=row.selected_state)return false;
        SourceRow current{};
        if(receipt.basis==SourceBasis::ActorCategory)return actor_template(before,count,row.category,current)&&current==receipt.template_row;
        std::uintptr_t resource=0;
        return provider_template(receipt.provider,row.category,current,resource)&&current==receipt.template_row&&resource==receipt.resource;
    }return false;
}
std::uint32_t template_capability_v2() noexcept {PreserveError error;std::lock_guard lock(access);return binding.consent&&source24_profile()?1u:0u;}
int template_resolve_v2(std::uint64_t ped,std::uint64_t low,std::uint32_t high,std::uint32_t key,std::uint32_t state,void* out){
    PreserveError error;std::lock_guard lock(access);if(const auto result=guard(true))return result;
    if(!source24_profile())return static_cast<int>(ApplyResult::UnsupportedImage);
    Part part{};if(!out||!metadata(key,state,part)||part.kind!=2)return static_cast<int>(ApplyResult::InvalidDescriptor);
    std::uint32_t handle=0,count=0;std::uint64_t model=0;std::array<SourceRow,128> before{};
    if(!ped_handle(ped,handle)||!actual_model(ped,model)||!source_current(ped,before,count))return static_cast<int>(ApplyResult::InvalidPed);
    SourceAuthority receipt{};receipt.ped=ped;receipt.model=model;receipt.handle=handle;
    if(actor_template(before,count,part.category,receipt.template_row))receipt.basis=SourceBasis::ActorCategory;
    else{
        if(!low)return static_cast<int>(ApplyResult::InvalidDescriptor);
        receipt.provider={static_cast<std::uint32_t>(low),static_cast<std::uint32_t>(low>>32),high};
        if(!provider_template(receipt.provider,part.category,receipt.template_row,receipt.resource))return static_cast<int>(ApplyResult::InvalidDescriptor);
        receipt.basis=SourceBasis::ProviderCategory;
    }
    // Context and the complete role word are copied from a real native row.
    // This is a constructed candidate, not an assertion that the target occurs
    // in that compiled provider, fits this body, or belongs to saved inventory.
    receipt.row={key,state,state,part.category,receipt.template_row.context,receipt.template_row.extra};
    if(!row_metadata(receipt.row,true)||!write_out(out,&receipt.row,24))return static_cast<int>(ApplyResult::InvalidDescriptor);
    retain_authority(receipt);return 0;
}
bool exact_native_body(const SourceRow& row) noexcept {
    return row.extra==0&&known_body(projection(row));
}
// This is the measured original source-row constructor. Never synthesize the
// final word, rewrite request flags, or modify a request whose builder started.
int construct_fresh_source24(std::uintptr_t resource,const Descriptor& desc,const std::array<SourceRow,128>& rows,std::uint32_t count,bool authoritative_copy=false) noexcept {
    using Lock=void(*)(void*);using Construct=void*(*)(void*,const Row*,std::uint32_t,bool);
    bool locked=false;int result=static_cast<int>(ApplyResult::EngineRejected);
    __try {
        __try {
            reinterpret_cast<Lock>(binding.base+binding.source[1].rva)(reinterpret_cast<void*>(resource+0x50));locked=true;
            Descriptor actual{};std::uint8_t state=0xff,ready=0xff;std::uint32_t defined=UINT32_MAX;
            struct Header{std::uint32_t capacity,count;std::uintptr_t pointer;};Header source{};
            if(!copy(resource+0x3e0,&actual,12)||std::memcmp(&actual,&desc,12)||
                !copy(resource+0x3b,&state,1)||state||!copy(resource+0x39,&ready,1)||ready||
                !copy(resource+0x274,&defined,4)||defined||!copy(resource+0x188,&source,16)||
                source.count!=count||source.count>source.capacity||source.capacity>4096||!writable(source.pointer,count*24u))__leave;
            // Check every original projection before reconstructing any row.
            for(std::uint32_t i=0;i<count;++i){SourceRow current{};
                if(!copy(source.pointer+i*24u,&current,24)||projection(current)!=projection(rows[i])||
                    (!authoritative_copy&&(current.extra&0xffff0000u)!=(rows[i].extra&0xffff0000u)))__leave;
                if(i+1==count)result=0;
            }
            if(result)__leave;
            result=static_cast<int>(ApplyResult::EngineFault);
            for(std::uint32_t i=0;i<count;++i){const auto projected=projection(rows[i]);
                reinterpret_cast<Construct>(binding.base+binding.source[0].rva)(reinterpret_cast<void*>(source.pointer+i*24u),&projected,0,(rows[i].extra&0xff)!=0);
                SourceRow made{};if(!copy(source.pointer+i*24u,&made,24))__leave;
                if(authoritative_copy){
                    // Both primary callers copy a complete24B constructed row.
                    // The constructor owns bytes0..21; the final2 bytes are
                    // copied opaquely from this exact host-owned original.
                    if(std::memcmp(&made,&rows[i],22)){result=static_cast<int>(ApplyResult::EngineRejected);__leave;}
                    std::memcpy(reinterpret_cast<void*>(source.pointer+i*24u),&rows[i],sizeof(SourceRow));
                    if(!copy(source.pointer+i*24u,&made,24)||made!=rows[i])__leave;
                }else if(made!=rows[i])__leave;
            }
            result=source_exact24(resource,desc,rows,count)?0:static_cast<int>(ApplyResult::EngineFault);
        } __finally {if(locked)reinterpret_cast<Lock>(binding.base+binding.source[2].rva)(reinterpret_cast<void*>(resource+0x50));}
    } __except(EXCEPTION_EXECUTE_HANDLER){result=static_cast<int>(ApplyResult::EngineFault);}
    return result;
}
int acquire_source24(const Descriptor& desc,const std::array<SourceRow,128>& rows,std::uint32_t count) noexcept {
    // For a replacement the only opaque bytes are in unchanged clothing
    // confirmed against the host capture in prepare_v2. The constructor still
    // has to reproduce all 22 meaningful bytes of every row.
    bool authoritative_copy=false;
    if(owned.snapshot_authority&&!owned.recovering){
        if(!snapshot_copy_profile()||rows!=owned.source_rows||count!=owned.count)return 5;
        authoritative_copy=true;
    }
    if(owned.baseline_token){const auto* original=baselines.find(owned.baseline_token,owned.ped,owned.baseline_session);
        if(!original||!snapshot_copy_profile()||original->count!=count||original->rows!=rows)return static_cast<int>(ApplyResult::EngineRejected);
        authoritative_copy=true;
    }
    if(owned.intent_revision){const auto* wanted=desired_intent.find(owned.intent_session,owned.intent_revision);
        if(!wanted||!snapshot_copy_profile()||wanted->count!=count||wanted->rows!=rows)return 5;authoritative_copy=true;}
    if(owned.snapshot_authority&&owned.recovering){if(!recovery.valid||!recovery.snapshot_authority||recovery.count!=count||recovery.source_rows!=rows||!snapshot_copy_profile())return 5;authoritative_copy=true;}
    std::array<Row,128> projected{};for(std::uint32_t i=0;i<count;++i)projected[i]=projection(rows[i]);
    std::uintptr_t previous=0;const auto hit=cached(desc,previous);
    if(hit<0||(hit&&!source_exact24(previous,desc,rows,count)))return static_cast<int>(ApplyResult::EngineRejected);
    const auto acquired=acquire(&desc,projected.data(),count,owned.resource);
    if(acquired)return acquired;
    int result=0;
    if(hit){if(owned.resource!=previous||!source_exact24(owned.resource,desc,rows,count))result=static_cast<int>(ApplyResult::EngineRejected);}
    else result=construct_fresh_source24(owned.resource,desc,rows,count,authoritative_copy);
    if(result==static_cast<int>(ApplyResult::EngineFault)){owned.poisoned=true;return result;}
    if(result){owned.held=false;owned.poisoned=true;const auto cleanup=dispose(&desc);if(!cleanup)owned={};return cleanup?cleanup:result;}
    return 0;
}
std::uint32_t source_bytes_v2() noexcept {PreserveError error;std::lock_guard lock(access);return source24_profile()?24u:0u;}
int capture_v2(std::uint64_t ped,void* out,std::uint32_t capacity,std::uint32_t* count_out){
    PreserveError error;std::lock_guard lock(access);if(!source24_profile())return static_cast<int>(ApplyResult::UnsupportedImage);
    if(!out||!count_out||!capacity||capacity>128)return static_cast<int>(ApplyResult::InvalidDescriptor);
    std::array<SourceRow,128> rows{};std::uint32_t count=0;if(!source_current(ped,rows,count))return static_cast<int>(ApplyResult::InvalidPed);
    return count<=capacity&&write_out(out,rows.data(),count*24u)&&write_out(count_out,&count,4)?0:static_cast<int>(ApplyResult::InvalidDescriptor);
}
int source_lookup_v2(std::uint64_t low,std::uint32_t high,std::uint32_t key,std::uint32_t state,void* out){
    PreserveError error;std::lock_guard lock(access);if(!source24_profile())return static_cast<int>(ApplyResult::UnsupportedImage);
    SourceRow row{};std::uintptr_t resource=0;const Descriptor desc{static_cast<std::uint32_t>(low),static_cast<std::uint32_t>(low>>32),high};
    if(!out||!provider_source(desc,key,state,row,resource))return static_cast<int>(ApplyResult::InvalidDescriptor);
    if(!write_out(out,&row,24))return static_cast<int>(ApplyResult::InvalidDescriptor);
    retain_authority(SourceAuthority{desc,resource,row});return 0;
}
int source_diagnostic_v2(std::uint64_t low,std::uint32_t high,std::uint32_t key,std::uint32_t state,void* out){
    PreserveError error;std::lock_guard lock(access);if(!source24_profile())return static_cast<int>(ApplyResult::UnsupportedImage);
    if(!out)return static_cast<int>(ApplyResult::InvalidDescriptor);
    SourceRow row{};std::uintptr_t resource=0;SourceDiagnostic diagnostic{};
    const Descriptor desc{static_cast<std::uint32_t>(low),static_cast<std::uint32_t>(low>>32),high};
    provider_source(desc,key,state,row,resource,&diagnostic);
    // This export deliberately does not retain_authority or acquire anything.
    return write_out(out,&diagnostic,sizeof(diagnostic))?0:static_cast<int>(ApplyResult::InvalidDescriptor);
}
int prepare_v2(std::uint64_t ped,const void* before,std::uint32_t before_count,const void* desired,std::uint32_t count,void* out,bool body_request=false,bool mandy_request=false,const Descriptor* replacement_provider=nullptr){
    PreserveError error;std::lock_guard lock(access);if(const auto result=guard(true))return result;
    if(!source24_profile())return static_cast<int>(ApplyResult::UnsupportedImage);
    if(owned.held||owned.poisoned||recovery.valid||leaf_reservation.token)return static_cast<int>(ApplyResult::EngineRejected);
    if(!before_count||before_count>128||!count||count>128||!before||!desired||!out)return static_cast<int>(ApplyResult::InvalidDescriptor);
    std::array<SourceRow,128> old{},rows{},actual{};std::uint32_t actual_count=0,handle=0;std::uint64_t model=0;
    if(!copy(reinterpret_cast<std::uintptr_t>(before),old.data(),before_count*24u)||!copy(reinterpret_cast<std::uintptr_t>(desired),rows.data(),count*24u))return static_cast<int>(ApplyResult::InvalidDescriptor);
    if(!ped_handle(ped,handle)||!actual_model(ped,model)||!source_current(ped,actual,actual_count)||actual_count!=before_count||
        !std::equal(old.begin(),old.begin()+before_count,actual.begin()))return static_cast<int>(ApplyResult::InvalidPed);
    const bool retained_snapshot=replacement_provider&&std::any_of(actual.begin(),actual.begin()+actual_count,
        [](const SourceRow& row){return (row.extra&0xffff0000u)!=0;});
    const auto actor_rows=std::span<const SourceRow>(actual.data(),actual_count);
    const auto qualified_row=[&](const SourceRow& row){
        return row_metadata(row,true)||(retained_snapshot&&(
            replacement_identity::retained_clothing(row,actor_rows,kind)||
            replacement_identity::outgoing_salon_hair(row,actor_rows,kind)));
    };
    if(retained_snapshot){
        // Require full metadata, unique keys, valid constructor flags and a
        // measured copy profile. The derived provider plan below must reproduce
        // the ordered result byte for byte. New provider rows stay strict.
        if(!snapshot_copy_profile()||!baseline_snapshot_rows(actual,actual_count)||!baseline_snapshot_rows(rows,count))
            return static_cast<int>(ApplyResult::InvalidDescriptor);
    }else if(!source24_rows(old,before_count,true)||!source24_rows(rows,count,true))
        return static_cast<int>(ApplyResult::InvalidDescriptor);
    std::array<Row,128> old20{},rows20{};
    for(std::uint32_t i=0;i<before_count;++i)old20[i]=projection(old[i]);
    for(std::uint32_t i=0;i<count;++i)rows20[i]=projection(rows[i]);
    const bool replacement_request=replacement_provider!=nullptr;
    if(replacement_request){
        std::uint32_t persona=0,provider_count=0;std::array<SourceRow,128> provider_rows{};
        if(!actual_persona(handle,persona)||!replacement_source(*replacement_provider,provider_rows,provider_count))return 3;
        const auto provider_low=(static_cast<std::uint64_t>(replacement_provider->state)<<32)|replacement_provider->key;
        const auto donor_model=replacement_identity::donor_model(provider_low);
        std::vector<SourceRow> expected;std::string why;
        const auto source=std::span<const SourceRow>{provider_rows.data(),provider_count};
        const auto valid=[&](const replacement_identity::IntroducedDetails<SourceRow>* prior){
            return replacement_identity::plan(model,persona,actor_rows,source,kind,qualified_row,expected,why,prior)&&
                   expected.size()==count&&std::equal(expected.begin(),expected.end(),rows.begin());
        };
        const ActorDetails* outgoing=nullptr;
        for(const auto& entry:actor_details)
            if(entry.ped==ped&&entry.model==model&&entry.handle==handle&&entry.details.matches(actor_rows,kind)){
                outgoing=&entry;break;
            }
        if(!replacement_identity::supported(donor_model,provider_low)||(!valid(nullptr)&&(!outgoing||!valid(&outgoing->details))))return 3;
        std::uintptr_t resource=0;if(cached(*replacement_provider,resource)!=1)return 3;
        for(std::uint32_t i=0;i<provider_count;++i)retain_authority(SourceAuthority{*replacement_provider,resource,provider_rows[i]});
        // Returning to stock never grants replacement persistence authority.
        if(donor_model!=0x6b13b6b43f959856ull){
            const auto index=provider_low==0x13ee48c8c9754acfull?1:0;
            ActorDetails next{ped,model,handle,{}};
            if(outgoing)next.details=outgoing->details;
            next.details.remember(actor_rows,source,kind);
            actor_details[index]=std::move(next);
            auto& core=replacement_cores[index];
            core={donor_model,provider_low,provider_rows,provider_count};
        }
    }
    int action=0;Row delta{};
    if(body_request&&!body_delta(old20,before_count,rows20,count,action,delta))return static_cast<int>(ApplyResult::InvalidDescriptor);
    if(!mandy_request&&!replacement_request&&!protection(old20,before_count,rows20,count,action?&delta:nullptr))return static_cast<int>(ApplyResult::InvalidDescriptor);
    if(mandy_request){
        std::uint32_t persona=0;std::string why;
        const auto registered=[](const SourceRow& row){return row_metadata(row,true);};
        const auto replaceable=[](const SourceRow& row){return kind(row.category)!=2&&kind(row.category)!=3;};
        if(!actual_persona(handle,persona)||!mandy_identity::validate(model,persona,std::span<const SourceRow>(old.data(),before_count),
            std::span<const SourceRow>(rows.data(),count),registered,replaceable,why))return static_cast<int>(ApplyResult::InvalidDescriptor);
    }
    if(!mandy_request&&!replacement_request){
        for(std::uint32_t i=0;i<before_count;++i)if(kind(old[i].category)!=2&&!(action<0&&projection(old[i])==delta)){
            bool present=false;for(std::uint32_t j=0;j<count;++j)present|=rows[j]==old[i];if(!present)return static_cast<int>(ApplyResult::InvalidDescriptor);
        }
        for(std::uint32_t i=0;i<count;++i)if(kind(rows[i].category)!=2&&!(action>0&&projection(rows[i])==delta)){
            bool present=false;for(std::uint32_t j=0;j<before_count;++j)present|=rows[i]==old[j];if(!present)return static_cast<int>(ApplyResult::InvalidDescriptor);
        }
    }
    // Retained components cannot silently change provenance. Additions require
    // exact native provider evidence, except the two measured native body rows.
    for(std::uint32_t i=0;i<count;++i){bool retained=false;
        for(std::uint32_t j=0;j<before_count;++j)if(rows[i]==old[j])retained=true;
        if(retained)continue;
        if(!(action>0&&exact_native_body(rows[i])&&projection(rows[i])==delta)&&!proven_source(rows[i])&&!proven_template(ped,model,handle,old,before_count,rows[i]))return static_cast<int>(ApplyResult::InvalidDescriptor);
    }
    if(action){
        if(!body_profile(model,old20,before_count,delta))return static_cast<int>(ApplyResult::InvalidPed);
        if(action<0&&(body_added.ped!=ped||body_added.handle!=handle||body_added.model!=model||body_added.row!=delta))return static_cast<int>(ApplyResult::InvalidDescriptor);
        if(action>0)for(std::uint32_t i=0;i<before_count;++i)if(old[i].category==delta.category)return static_cast<int>(ApplyResult::InvalidDescriptor);
    }
    const Descriptor empty{};if(!write_out(out,&empty,12))return static_cast<int>(ApplyResult::InvalidDescriptor);
    std::uint32_t hash=0;if(!hash_rows(rows20.data(),count,hash))return static_cast<int>(ApplyResult::EngineRejected);
    const Descriptor desc{hash,0,0xff0f0002};owned={desc,old20,rows20,before_count,count,handle,ped,0,true,false,false,model,action,delta,false,mandy_request||replacement_request};
    owned.provenance24=true;owned.source_before=actual;owned.source_rows=rows;owned.snapshot_authority=retained_snapshot;
    const auto result=acquire_source24(desc,rows,count);if(result){if(!owned.resource&&result!=6)owned={};else if(result==6)owned.poisoned=true;return result;}
    if(!write_out(out,&desc,12)){owned.poisoned=true;return 6;}return 0;
}
std::uint32_t source_matches_v2(std::uint64_t low,std::uint32_t high,const void* desired,std::uint32_t count) noexcept {
    PreserveError error;std::lock_guard lock(access);if(!owned.provenance24||!matches(low,high)||count!=owned.count||!desired)return 0;
    std::array<SourceRow,128> rows{};return copy(reinterpret_cast<std::uintptr_t>(desired),rows.data(),count*24u)&&rows==owned.source_rows?1u:0u;
}

bool targeted_current(std::uint64_t ped,std::array<SourceRow,128>& rows,std::uint32_t& count){
    if(source_current(ped,rows,count))return true;
    SourceProvenance snapshot;std::string why;
    const SourceReadProfile profile{{binding.base,binding.size,true,binding.stride_rva,binding.indices_rva,binding.pool_rva},true};
    if(!capture_targeted_provenance([](auto at,auto* target,auto bytes){return copy(static_cast<std::uintptr_t>(at),target,bytes);},profile,ped,snapshot,why)||snapshot.rows.size()>128)return false;
    rows={};count=static_cast<std::uint32_t>(snapshot.rows.size());std::copy(snapshot.rows.begin(),snapshot.rows.end(),rows.begin());return true;
}
bool baseline_identity(std::uint64_t ped,std::uint64_t session,session_baseline::Identity& out)noexcept{
    out={};if(!session||!fingerprints(binding.mandy))return false;
    std::uint32_t handle=0,again=0;std::uint64_t model=0,model_again=0;
    if(!ped_handle(ped,handle)||!actual_model(ped,model))return false;
    using Getter=void*(*)(std::uint32_t);std::uintptr_t first=0,second=0,record=0,record_again=0;
    std::uint32_t persona=0,persona_again=0,selector=0,selector_again=0;
    __try {first=reinterpret_cast<std::uintptr_t>(reinterpret_cast<Getter>(binding.base+binding.mandy[0].rva)(handle));}
    __except(EXCEPTION_EXECUTE_HANDLER){return false;}
    if(first<0x10000||first>UINTPTR_MAX-0x58||!copy(first+0x50,&record,8)||record>UINTPTR_MAX-0x18||
       !copy(record,&persona,4)||!persona||!copy(record+0x14,&selector,4))return false;
    __try {second=reinterpret_cast<std::uintptr_t>(reinterpret_cast<Getter>(binding.base+binding.mandy[0].rva)(handle));}
    __except(EXCEPTION_EXECUTE_HANDLER){return false;}
    if(second!=first||!copy(second+0x50,&record_again,8)||record_again!=record||!copy(record_again,&persona_again,4)||persona_again!=persona||
       !copy(record_again+0x14,&selector_again,4)||selector_again!=selector||!ped_handle(ped,again)||again!=handle||!actual_model(ped,model_again)||model_again!=model)return false;
    out={ped,model,session,handle,persona,selector};return true;
}
bool baseline_binding(std::uint64_t token,std::uint64_t ped,std::uint64_t session,const session_baseline::Snapshot*& snapshot){
    snapshot=baselines.find(token,ped,session);session_baseline::Identity actual{};
    return snapshot&&baseline_identity(ped,session,actual)&&actual==snapshot->identity;
}
bool owned_baseline_binding(){
    if(owned.intent_revision){session_baseline::Identity actual{};const auto* wanted=desired_intent.find(owned.intent_session,owned.intent_revision);
        return wanted&&baseline_identity(owned.ped,owned.intent_session,actual)&&actual==owned.intent_target&&intent::same_role(wanted->identity,actual);}
    if(!owned.baseline_token)return true;const session_baseline::Snapshot* snapshot=nullptr;
    return baseline_binding(owned.baseline_token,owned.ped,owned.baseline_session,snapshot);
}
bool owned_source_current(std::uint64_t ped,std::array<SourceRow,128>& source,std::uint32_t& count){
    return (owned.baseline_token||owned.intent_revision||owned.snapshot_authority)?targeted_current(ped,source,count):source_current(ped,source,count);
}
bool owned_current(std::uint64_t ped,std::array<Row,128>& rows,std::uint32_t& count,bool allow_empty=false){
    if(!owned.baseline_token&&!owned.intent_revision&&!owned.snapshot_authority)return current(ped,rows,count,allow_empty,owned.provenance24);
    std::array<SourceRow,128> source{};if(!targeted_current(ped,source,count)||(!count&&!allow_empty))return false;
    for(std::uint32_t i=0;i<count;++i)rows[i]=projection(source[i]);return true;
}
std::uint64_t reserve_leaf(const leaf::Subject& before)noexcept{
    PreserveError error;std::lock_guard lock(access);
    try{
        if(guard(true)||!source24_profile()||owned.held||owned.poisoned||recovery.valid||leaf_reservation.token||!before.count||before.count>128||before.source_count!=before.count)return 0;
        std::uint32_t handle=0,count=0,persona=0;std::uint64_t model=0;std::array<SourceRow,128> actual{};
        if(!ped_handle(before.ped,handle)||handle!=before.handle||!actual_model(before.ped,model)||model!=before.model||!actual_persona(handle,persona)||persona!=before.persona||
            !targeted_current(before.ped,actual,count)||count!=before.source_count||actual!=before.sources)return 0;
        if(++leaf_serial==0)++leaf_serial;
        leaf_reservation={leaf_serial,before,body_added};return leaf_serial;
    }catch(...){return 0;}
}
int finish_leaf(std::uint64_t token,leaf::Finish finish)noexcept{
    PreserveError error;std::lock_guard lock(access);
    if(!token||token!=leaf_reservation.token||owned.held||owned.poisoned)return 5;
    if(finish==leaf::Finish::Recovery){
        if(recovery.valid)return 5;const auto& before=leaf_reservation.before;std::uint64_t model=0;std::uint32_t handle=0,persona=0;
        if(!ped_handle(before.ped,handle)||handle!=before.handle||!actual_model(before.ped,model)||model!=before.model||!actual_persona(handle,persona)||persona!=before.persona)return 4;
        recovery={};recovery.count=before.source_count;recovery.handle=before.handle;recovery.ped=before.ped;recovery.model=before.model;recovery.previous_body=leaf_reservation.previous_body;
        recovery.valid=recovery.provenance24=recovery.snapshot_authority=true;recovery.source_rows=before.sources;
        for(std::uint32_t i=0;i<recovery.count;++i)recovery.rows[i]=projection(before.sources[i]);
    }
    leaf_reservation={};return 0;
}
bool configure_leaf_runtime(void* base,std::uint64_t size,bool consent) noexcept {
    return leaf::configure_backend(leaf::native_backend(base,size,consent,leaf::RecoveryHooks{reserve_leaf,finish_leaf}));
}
std::uint32_t classify_category(std::uint32_t category) noexcept {return kind(category);}
bool configure_removal_runtime(void* base,std::uint64_t size,bool consent) noexcept {
    return remove_clothing::configure_runtime(base,size,consent,leaf::RecoveryHooks{reserve_leaf,finish_leaf});
}

#ifdef PM_APPEARANCE_TEST
bool read_copy_fixture(std::uintptr_t at,void* out,std::size_t size) noexcept{return copy(at,out,size);}
std::uint64_t reserve_leaf_fixture(const leaf::Subject& before)noexcept{return reserve_leaf(before);}
int finish_leaf_fixture(std::uint64_t token,leaf::Finish finish)noexcept{return finish_leaf(token,finish);}
#endif
std::uint32_t capability() noexcept {PreserveError error;std::lock_guard lock(access);return !guard()?1u:0u;}
std::uint64_t profile_epoch() noexcept {PreserveError error;std::lock_guard lock(access);return profile()?binding_epoch:0;}
int metadata_observe(const void* input,std::uint32_t count,void* out) noexcept {
    PreserveError error;std::lock_guard lock(access);if(const auto result=guard())return result;
    if(!input||!out||!count||count>128)return static_cast<int>(ApplyResult::InvalidDescriptor);
    std::array<MetadataQuery,128> queries{};std::array<Part,128> parts{};
    if(!copy(reinterpret_cast<std::uintptr_t>(input),queries.data(),static_cast<std::size_t>(count)*sizeof(MetadataQuery)))return static_cast<int>(ApplyResult::InvalidDescriptor);
    for(std::uint32_t i=0;i<count;++i){
        parts[i]={queries[i].key,queries[i].state,0,0,0,0};Part found{};
        if(queries[i].key&&queries[i].state&&metadata(queries[i].key,queries[i].state,found))parts[i]=found;
    }
    const auto bytes=static_cast<std::size_t>(count)*sizeof(Part);
    if(!writable(reinterpret_cast<std::uintptr_t>(out),bytes)||!write_out(out,parts.data(),bytes))return static_cast<int>(ApplyResult::InvalidDescriptor);
    return 0;
}
std::uint32_t mandy_capability() noexcept {PreserveError error;std::lock_guard lock(access);return !guard()&&fingerprints(binding.mandy)?1u:0u;}
int lookup(std::uint32_t key,std::uint32_t state,void* out) noexcept {
    PreserveError error;std::lock_guard lock(access);if(const auto result=guard())return result;
    Part part{};if(!out||!metadata(key,state,part)||!write_out(out,&part,sizeof(part)))return static_cast<int>(ApplyResult::InvalidDescriptor);return 0;
}
int lookup_batch(const void* input,std::uint32_t count,void* out)noexcept{
    PreserveError error;std::lock_guard lock(access);if(const auto result=guard())return result;
    if(!input||!out||!count||count>128)return static_cast<int>(ApplyResult::InvalidDescriptor);
    std::array<MetadataQuery,128> queries{};std::array<Part,128> parts{};
    if(!copy(reinterpret_cast<std::uintptr_t>(input),queries.data(),static_cast<std::size_t>(count)*sizeof(MetadataQuery)))return static_cast<int>(ApplyResult::InvalidDescriptor);
    for(std::uint32_t i=0;i<count;++i)if(!metadata(queries[i].key,queries[i].state,parts[i]))return static_cast<int>(ApplyResult::InvalidDescriptor);
    const auto bytes=static_cast<std::size_t>(count)*sizeof(Part);
    if(!writable(reinterpret_cast<std::uintptr_t>(out),bytes)||!write_out(out,parts.data(),bytes))return static_cast<int>(ApplyResult::InvalidDescriptor);return 0;
}
int selected_capture(std::uint64_t ped,void* out,std::uint32_t capacity,std::uint32_t* count_out){
    PreserveError error;std::lock_guard lock(access);if(const auto result=guard())return result;
    if(!out||!count_out||!capacity||capacity>128)return 3;
    std::array<Row,128> rows{};std::array<Part,128> parts{};std::uint32_t count=0;
    if(!current(ped,rows,count,true)||count>capacity)return 4;
    for(std::uint32_t i=0;i<count;++i)parts[i]={rows[i].key,rows[i].selected_state,rows[i].category,rows[i].context,kind(rows[i].category),1};
    return write_out(out,parts.data(),count*sizeof(Part))&&write_out(count_out,&count,4)?0:3;
}
int observed_leaf_presence(std::uint32_t key,std::uintptr_t& record)noexcept{
    __try{record=reinterpret_cast<Leaf>(binding.base+binding.spans[14].rva)(0,key);return record?1:0;}
    __except(EXCEPTION_EXECUTE_HANDLER){return -1;}
}
bool owned_row_observation(const SourceRow& row,OwnedPartObservation& out) noexcept {
    if(!row.key||!row.state||!row.selected_state||!row.category||(row.extra&0xff)>1||((row.extra>>8)&0xff)>1)return false;
    out={row,kind(row.category),0};std::uintptr_t leaf=0;Part part{};
    const auto presence=observed_leaf_presence(row.key,leaf);if(presence<0)return false;
    if(presence)out.catalogue_status=metadata(row.key,row.selected_state,part)&&part.category==row.category?1u:2u;
    return true;
}
int observe_owned(std::uint64_t ped,void* out,std::uint32_t capacity,std::uint32_t* count_out){
    PreserveError error;std::lock_guard lock(access);if(const auto result=guard())return result;
    if(!source24_profile())return 2;if(!out||!count_out||!capacity||capacity>128)return 3;
    std::array<SourceRow,128> rows{};std::array<OwnedPartObservation,128> parts{};std::uint32_t count=0;
    if(!targeted_current(ped,rows,count)||count>capacity)return 4;
    for(std::uint32_t i=0;i<count;++i)if(!owned_row_observation(rows[i],parts[i]))return 4;
    return write_out(out,parts.data(),count*sizeof(OwnedPartObservation))&&write_out(count_out,&count,4)?0:3;
}
int targeted_capture(std::uint64_t ped,void* out,std::uint32_t capacity,std::uint32_t* count_out){
    PreserveError error;std::lock_guard lock(access);if(const auto result=guard(true))return result;
    if(!source24_profile())return 2;if(!out||!count_out||!capacity||capacity>128)return 3;
    std::array<SourceRow,128> rows{};std::uint32_t count=0;if(!targeted_current(ped,rows,count)||count>capacity)return 4;
    return write_out(out,rows.data(),count*24u)&&write_out(count_out,&count,4)?0:3;
}
int capture(std::uint64_t ped,void* out,std::uint32_t capacity,std::uint32_t* count_out){
    PreserveError error;std::lock_guard lock(access);if(const auto result=guard())return result;
    if(!out||!count_out||!capacity||capacity>128)return static_cast<int>(ApplyResult::InvalidDescriptor);
    std::array<Row,128> rows{};std::uint32_t count=0;
    if(!current(ped,rows,count,true))return static_cast<int>(ApplyResult::InvalidPed);
    if(count>capacity||!write_out(out,rows.data(),count*sizeof(Row))||!write_out(count_out,&count,4))return static_cast<int>(ApplyResult::InvalidDescriptor);return 0;
}
int prepare(std::uint64_t ped,const void* before,std::uint32_t before_count,const void* desired,std::uint32_t count,void* out,bool body_request=false,bool mandy_request=false){
    PreserveError error;std::lock_guard lock(access);if(const auto result=guard(true))return result;
    if(owned.held||owned.poisoned||recovery.valid||leaf_reservation.token)return static_cast<int>(ApplyResult::EngineRejected);
    if(!before_count||before_count>128||!count||count>128||!before||!desired||!out)return static_cast<int>(ApplyResult::InvalidDescriptor);
    std::array<Row,128> old{},rows{},actual{};std::uint32_t actual_count=0,handle=0;
    if(!copy(reinterpret_cast<std::uintptr_t>(before),old.data(),before_count*sizeof(Row))||
       !copy(reinterpret_cast<std::uintptr_t>(desired),rows.data(),count*sizeof(Row))||!valid_rows(old,before_count)||!valid_rows(rows,count))return static_cast<int>(ApplyResult::InvalidDescriptor);
    int body_action=0;Row delta{};std::uint64_t model=0;
    if(body_request&&!body_delta(old,before_count,rows,count,body_action,delta))return static_cast<int>(ApplyResult::InvalidDescriptor);
    if(!mandy_request&&!protection(old,before_count,rows,count,body_action?&delta:nullptr))return static_cast<int>(ApplyResult::InvalidDescriptor);
    if(!ped_handle(ped,handle)||!actual_model(ped,model)||!current(ped,actual,actual_count)||!equal_rows(old,before_count,actual,actual_count))return static_cast<int>(ApplyResult::InvalidPed);
    if(mandy_request&&!mandy_protection(handle,model,old,before_count,rows,count))return static_cast<int>(ApplyResult::InvalidDescriptor);
    if(body_action){
        if(!actual_model(ped,model)||!body_profile(model,old,before_count,delta))return static_cast<int>(ApplyResult::InvalidPed);
        if(body_action<0&&(body_added.ped!=ped||body_added.handle!=handle||body_added.model!=model||body_added.row!=delta))return static_cast<int>(ApplyResult::InvalidDescriptor);
        // Adding a known native part must not replace any preexisting component
        // in that category; this path acquires ownership only of a missing part.
        if(body_action>0)for(std::uint32_t i=0;i<before_count;++i)if(old[i].category==delta.category)return static_cast<int>(ApplyResult::InvalidDescriptor);
    }
    const Descriptor empty{};if(!write_out(out,&empty,12))return static_cast<int>(ApplyResult::InvalidDescriptor);
    std::uint32_t hash=0;if(!hash_rows(rows.data(),count,hash))return static_cast<int>(ApplyResult::EngineRejected);
    const Descriptor desc{hash,0,0xff0f0002};std::uintptr_t previous=0;
    const auto hit=cached(desc,previous);
    if(hit<0||(hit&&definitions(previous,desc,rows,count)!=1))return static_cast<int>(ApplyResult::EngineRejected);
    owned={desc,old,rows,before_count,count,handle,ped,0,true,false,false,model,body_action,delta,false,mandy_request};
    const auto result=acquire(&desc,rows.data(),count,owned.resource);
    if(result==static_cast<int>(ApplyResult::EngineRejected)){owned={};return result;}
    if(result){owned.poisoned=true;return result;}
    // A cache hit may ignore the supplied span. Exact source rows are proved
    // again AFTER acquiring our lease, including category and dependency context.
    if(!source_exact(owned.resource,desc,rows,count)){
        owned.held=false;owned.poisoned=true;const auto cleanup=dispose(&desc);if(!cleanup)owned={};
        return cleanup?cleanup:static_cast<int>(ApplyResult::EngineRejected);
    }
    if(!write_out(out,&desc,12)){owned.poisoned=true;return static_cast<int>(ApplyResult::EngineFault);}return 0;
}
std::uint32_t matches_public(std::uint64_t low,std::uint32_t high,const void* desired,std::uint32_t count) noexcept {
    PreserveError error;std::lock_guard lock(access);if(!matches(low,high)||count!=owned.count||!desired)return 0;
    std::array<Row,128> rows{};return copy(reinterpret_cast<std::uintptr_t>(desired),rows.data(),count*sizeof(Row))&&equal_rows(rows,count,owned.rows,owned.count)?1u:0u;
}
std::uint32_t definition_public(std::uint64_t low,std::uint32_t high) noexcept {
    PreserveError error;std::lock_guard lock(access);return !guard()&&matches(low,high)?definitions(owned.resource,owned.desc,owned.rows,owned.count):UINT32_MAX;
}
std::uint32_t attached_public(std::uint64_t ped,std::uint64_t low,std::uint32_t high){
    PreserveError error;std::lock_guard lock(access);
    return !guard()&&matches(low,high)&&ped==owned.ped&&owned_baseline_binding()?attached():UINT32_MAX;
}
int replace(std::uint64_t ped,std::uint64_t low,std::uint32_t high){
    PreserveError error;std::lock_guard lock(access);if(const auto result=guard(true))return result;
    if(!matches(low,high)||owned.submitted||ped!=owned.ped)return static_cast<int>(ApplyResult::InvalidDescriptor);
    if(!owned_baseline_binding())return static_cast<int>(ApplyResult::InvalidPed);
    std::uint32_t handle=0,count=0;std::uint64_t model=0;std::array<Row,128> actual{};
    if(!ped_handle(ped,handle)||handle!=owned.handle||!actual_model(ped,model)||model!=owned.model||
       !owned_current(ped,actual,count,owned.recovering)||!equal_rows(actual,count,owned.before,owned.before_count))return static_cast<int>(ApplyResult::InvalidPed);
    if(owned.provenance24){std::array<SourceRow,128> source{};std::uint32_t source_count=0;
        if(!owned_source_current(ped,source,source_count)||source_count!=owned.before_count||source!=owned.source_before)return static_cast<int>(ApplyResult::InvalidPed);}
    if(owned.mandy_identity){std::uint32_t persona=0;if(!actual_persona(handle,persona)||persona!=0xd058819f)return static_cast<int>(ApplyResult::InvalidPed);}
    if(owned.body_action){std::uint64_t body_model=0;if(!actual_model(ped,body_model)||body_model!=owned.model||!body_profile(body_model,actual,count,owned.body))return static_cast<int>(ApplyResult::InvalidPed);}
    if(definitions(owned.resource,owned.desc,owned.rows,owned.count)!=1)return static_cast<int>(ApplyResult::EngineRejected);
    const auto result=submit(ped,&owned.desc);if(result==0)owned.submitted=true;if(result==static_cast<int>(ApplyResult::EngineFault))owned.poisoned=true;return result;
}
int release(std::uint64_t low,std::uint32_t high) {
    PreserveError error;std::lock_guard lock(access);if(const auto result=guard(true))return result;
    if(!matches(low,high))return static_cast<int>(ApplyResult::InvalidDescriptor);
    if(owned.submitted&&!owned_baseline_binding())return static_cast<int>(ApplyResult::InvalidPed);
    if((owned.baseline_token||owned.intent_revision)&&owned.submitted&&attached()!=1)return static_cast<int>(ApplyResult::EngineRejected);
    if(owned.submitted&&(owned.body_action||owned.recovering||owned.provenance24)){
        std::array<Row,128> actual{};std::uint32_t count=0;std::uint64_t model=0;
        if(!actual_model(owned.ped,model)||model!=owned.model||!owned_current(owned.ped,actual,count)||!equal_rows(actual,count,owned.rows,owned.count))return static_cast<int>(ApplyResult::EngineRejected);
        if(owned.provenance24){std::array<SourceRow,128> source{};std::uint32_t source_count=0;
            if(!owned_source_current(owned.ped,source,source_count)||source_count!=owned.count||source!=owned.source_rows)return static_cast<int>(ApplyResult::EngineRejected);}

    }
    owned.held=false;owned.poisoned=true;const auto result=dispose(&owned.desc);
    if(!result){
        if(owned.submitted&&owned.recovering){body_added=recovery.previous_body;recovery={};}
        else {
            if(owned.submitted&&owned.body_action>0)body_added={owned.ped,owned.model,owned.handle,owned.body};
            if(owned.submitted&&owned.body_action<0)body_added={};
        }
        owned={};
    }
    return result;
}
int abandon(std::uint64_t low,std::uint32_t high){
    PreserveError error;std::lock_guard lock(access);if(const auto result=guard(true))return result;
    if(!matches(low,high)||!owned.submitted||attached()!=1)return static_cast<int>(ApplyResult::EngineRejected);
    if(!recovery.valid){
        if(owned.recovering||!owned.before_count||owned.before_count>128||!owned.model)return static_cast<int>(ApplyResult::InvalidDescriptor);
        recovery={owned.before,owned.before_count,owned.handle,owned.ped,owned.model,body_added,true,owned.mandy_identity};
        recovery.provenance24=owned.provenance24;recovery.source_rows=owned.source_before;recovery.snapshot_authority=owned.snapshot_authority||owned.intent_revision!=0;
    }else if(!owned.recovering||recovery.ped!=owned.ped||recovery.handle!=owned.handle||recovery.model!=owned.model){
        return static_cast<int>(ApplyResult::InvalidDescriptor);
    }
    // Independent actor ownership is proven before decrementing our caller ID.
    // A failed restore never replaces this original snapshot with partial data.
    owned.held=false;owned.poisoned=true;const auto result=dispose(&owned.desc);
    if(!result)owned={};
    return result;
}
int prepare_restore(std::uint64_t ped,void* out){
    PreserveError error;std::lock_guard lock(access);if(const auto result=guard(true))return result;
    if(owned.held||owned.poisoned||leaf_reservation.token||!recovery.valid)return static_cast<int>(ApplyResult::EngineRejected);
    if(!out||!recovery.count||recovery.count>128||(recovery.provenance24?!source24_profile()||(recovery.snapshot_authority?!snapshot_copy_profile()||!baseline_snapshot_rows(recovery.source_rows,recovery.count):!source24_rows(recovery.source_rows,recovery.count,true)):!valid_rows(recovery.rows,recovery.count)))return static_cast<int>(ApplyResult::InvalidDescriptor);
    std::array<Row,128> partial{};std::uint32_t count=0,handle=0;std::uint64_t model=0;
    if(ped!=recovery.ped||!ped_handle(ped,handle)||handle!=recovery.handle||!actual_model(ped,model)||model!=recovery.model||
       !(recovery.snapshot_authority?([&](){std::array<SourceRow,128> rows{};if(!targeted_current(ped,rows,count))return false;for(std::uint32_t i=0;i<count;++i)partial[i]=projection(rows[i]);return true;})():current(ped,partial,count,true,recovery.provenance24)))return static_cast<int>(ApplyResult::InvalidPed);
    if(recovery.mandy_identity){std::uint32_t persona=0;if(!actual_persona(handle,persona)||persona!=0xd058819f)return static_cast<int>(ApplyResult::InvalidPed);}
    const Descriptor empty{};if(!write_out(out,&empty,12))return static_cast<int>(ApplyResult::InvalidDescriptor);
    std::uint32_t hash=0;if(!hash_rows(recovery.rows.data(),recovery.count,hash))return static_cast<int>(ApplyResult::EngineRejected);
    const Descriptor desc{hash,0,0xff0f0002};std::uintptr_t previous=0;
    const auto hit=cached(desc,previous);
    if(!recovery.provenance24&&(hit<0||(hit&&definitions(previous,desc,recovery.rows,recovery.count)!=1)))return static_cast<int>(ApplyResult::EngineRejected);
    // The identity exemption is exactly the host's original validated snapshot,
    // never the partial current view and never arbitrary rows supplied by UI.
    owned={desc,partial,recovery.rows,count,recovery.count,handle,ped,0,true,false,false,model,0,{},true,recovery.mandy_identity};
    if(recovery.provenance24){
        owned.provenance24=true;owned.source_rows=recovery.source_rows;owned.snapshot_authority=recovery.snapshot_authority;
        std::uint32_t captured=0;if(!(owned.snapshot_authority?targeted_current(ped,owned.source_before,captured):source_current(ped,owned.source_before,captured))||captured!=count){owned={};return static_cast<int>(ApplyResult::InvalidPed);}
    }
    const auto result=owned.provenance24?acquire_source24(desc,owned.source_rows,owned.count):acquire(&desc,owned.rows.data(),owned.count,owned.resource);
    if(result==static_cast<int>(ApplyResult::EngineRejected)){owned={};return result;}
    if(result){owned.poisoned=true;return result;}
    if(!source_exact(owned.resource,desc,owned.rows,owned.count)){
        owned.held=false;owned.poisoned=true;const auto cleanup=dispose(&desc);if(!cleanup)owned={};
        return cleanup?cleanup:static_cast<int>(ApplyResult::EngineRejected);
    }
    if(!write_out(out,&desc,12)){owned.poisoned=true;return static_cast<int>(ApplyResult::EngineFault);}return 0;
}
std::uint32_t recovery_matches(std::uint64_t low,std::uint32_t high,std::uint64_t ped){
    PreserveError error;std::lock_guard lock(access);
    if(guard()||!source24_profile()||!recovery.valid||!recovery.provenance24||!owned.provenance24||!owned.recovering||
       !matches(low,high)||ped!=owned.ped||ped!=recovery.ped||owned.handle!=recovery.handle||owned.model!=recovery.model||
       owned.count!=recovery.count||owned.source_rows!=recovery.source_rows||!owned_baseline_binding())return 0;
    std::uint32_t handle=0;std::uint64_t model=0;
    if(!ped_handle(ped,handle)||handle!=recovery.handle||!actual_model(ped,model)||model!=recovery.model)return 0;
    return source_exact24(owned.resource,owned.desc,recovery.source_rows,recovery.count)?1u:0u;
}
std::uint32_t baseline_capability(){
    PreserveError error;std::lock_guard lock(access);
    return snapshot_copy_profile()&&fingerprints(binding.mandy)?1u:0u;
}
int capture_baseline(std::uint64_t ped,std::uint64_t session,std::uint64_t* out,std::uint64_t previous=0){
    PreserveError error;std::lock_guard lock(access);const std::uint64_t zero=0;
    if(!out||!write_out(out,&zero,8))return 3;
    if(guard()||!snapshot_copy_profile()||!fingerprints(binding.mandy))return 2;
    if(owned.held||owned.poisoned||leaf_reservation.token||recovery.valid)return 5;
    session_baseline::Identity identity{},after{};std::array<SourceRow,128> rows{};std::uint32_t count=0;
    if(!baseline_identity(ped,session,identity)||!targeted_current(ped,rows,count)||!baseline_snapshot_rows(rows,count)||
       !baseline_identity(ped,session,after)||identity!=after)return 4;
    const auto saved=baselines;std::uint64_t token=0;
    const auto code=previous?baselines.recapture(previous,identity,{rows.data(),count},token,false):baselines.capture(identity,{rows.data(),count},token);
    if(code)return code;if(!write_out(out,&token,8)){baselines=saved;return 6;}return 0;
}
int baseline_original(std::uint64_t token,std::uint64_t ped,std::uint64_t session,void* out,std::uint32_t capacity,std::uint32_t* count_out){
    PreserveError error;std::lock_guard lock(access);const std::uint32_t zero=0;
    if(!count_out||!write_out(count_out,&zero,4)||!out||!capacity||capacity>128)return 3;
    if(!snapshot_copy_profile())return 2;const session_baseline::Snapshot* original=nullptr;
    if(!baseline_binding(token,ped,session,original))return 4;if(capacity<original->count)return 3;
    return write_out(out,original->rows.data(),original->count*24u)&&write_out(count_out,&original->count,4)?0:6;
}
int prepare_baseline(std::uint64_t token,std::uint64_t ped,std::uint64_t session,void* out){
    PreserveError error;std::lock_guard lock(access);if(const auto code=guard(true))return code;
    const Descriptor empty{};if(!out||!write_out(out,&empty,12))return 3;
    if(owned.held||owned.poisoned||leaf_reservation.token||recovery.valid)return 5;
    if(!snapshot_copy_profile())return 2;const session_baseline::Snapshot* original=nullptr;
    if(!baseline_binding(token,ped,session,original))return 4;
    std::array<SourceRow,128> actual{};std::uint32_t count=0;session_baseline::Identity identity{},again{};
    if(!baseline_identity(ped,session,identity)||!targeted_current(ped,actual,count)||!baseline_observed_rows(actual,count,original)||
       !baseline_snapshot_rows(original->rows,original->count)||!session_baseline::allowed_current(*original,identity,{actual.data(),count},[](auto cat){return kind(cat);})||
       !baseline_identity(ped,session,again)||identity!=again)return 4;
    std::array<Row,128> before{},desired{};
    for(std::uint32_t i=0;i<count;++i)before[i]=projection(actual[i]);
    for(std::uint32_t i=0;i<original->count;++i)desired[i]=projection(original->rows[i]);
    std::uint32_t hash=0;if(!hash_rows(desired.data(),original->count,hash))return 5;
    const Descriptor desc{hash,0,0xff0f0002};
    owned={desc,before,desired,count,original->count,identity.handle,ped,0,true,false,false,identity.model};
    owned.provenance24=true;owned.source_before=actual;owned.source_rows=original->rows;
    owned.baseline_token=token;owned.baseline_session=session;
    const auto result=acquire_source24(desc,owned.source_rows,owned.count);
    if(result){if(!owned.resource&&result!=6)owned={};else if(result==6)owned.poisoned=true;return result;}
    if(!source_exact24(owned.resource,desc,owned.source_rows,owned.count)){
        owned.held=false;owned.poisoned=true;const auto cleanup=dispose(&desc);if(!cleanup)owned={};return cleanup?cleanup:5;
    }
    if(!write_out(out,&desc,12)){owned.poisoned=true;return 6;}return 0;
}
std::uint32_t baseline_matches(std::uint64_t token,std::uint64_t ped,std::uint64_t session,std::uint64_t low,std::uint32_t high){
    PreserveError error;std::lock_guard lock(access);const session_baseline::Snapshot* original=nullptr;
    return snapshot_copy_profile()&&owned.baseline_token==token&&owned.baseline_session==session&&owned.ped==ped&&matches(low,high)&&
        baseline_binding(token,ped,session,original)&&owned.count==original->count&&owned.source_rows==original->rows?1u:0u;
}
std::uint32_t baseline_verified(std::uint64_t token,std::uint64_t ped,std::uint64_t session){
    PreserveError error;std::lock_guard lock(access);if(!snapshot_copy_profile())return UINT32_MAX;
    const session_baseline::Snapshot* original=nullptr;if(!baseline_binding(token,ped,session,original))return UINT32_MAX;
    if(owned.held||owned.poisoned||leaf_reservation.token||recovery.valid)return 0;
    std::array<SourceRow,128> current_rows{};std::uint32_t count=0;
    if(!targeted_current(ped,current_rows,count)||count!=original->count||!baseline_snapshot_rows(current_rows,count)||current_rows!=original->rows)return 0;
    const session_baseline::Snapshot* after=nullptr;return baseline_binding(token,ped,session,after)&&after==original?1u:UINT32_MAX;
}
// Explicit user intent is independent of Reset baselines and observed story outfits.
std::uint32_t intent_capability(){PreserveError error;std::lock_guard lock(access);return !guard()&&snapshot_copy_profile()&&fingerprints(binding.mandy)?1u:0u;}
bool intent_observed_rows(const std::array<SourceRow,128>& rows,std::uint32_t count) noexcept {
    if(!count||count>128)return false;
    for(std::uint32_t i=0;i<count;++i){OwnedPartObservation part{};if(!owned_row_observation(rows[i],part)||part.catalogue_status==2)return false;
        if(part.catalogue_status==1){std::uintptr_t requested=0;if(!query_leaf(rows[i].key,rows[i].state,requested))return false;}
        for(std::uint32_t j=0;j<i;++j)if(rows[i].key==rows[j].key)return false;
    }return true;
}
int capture_intent(std::uint64_t ped,std::uint64_t session,std::uint64_t expected,std::uint64_t* revision){
    PreserveError error;std::lock_guard lock(access);const std::uint64_t zero=0;
    if(!revision||!write_out(revision,&zero,8))return 3;
    if(guard()||!snapshot_copy_profile()||!fingerprints(binding.mandy))return 2;
    if(owned.held||owned.poisoned||leaf_reservation.token||recovery.valid)return 5;
    session_baseline::Identity actual{},again{};std::array<SourceRow,128> rows{};std::uint32_t count=0;
    if(!baseline_identity(ped,session,actual)||!intent::eligible(actual)||!targeted_current(ped,rows,count)||
       !intent_observed_rows(rows,count)||!complete_replacement({rows.data(),count})||!baseline_identity(ped,session,again)||again!=actual)return 4;
    const auto old=desired_intent;std::uint64_t next=0;const auto result=desired_intent.capture(actual,{rows.data(),count},expected,false,next,complete_replacement({rows.data(),count}));
    if(result)return result;if(!write_out(revision,&next,8)){desired_intent=old;return 6;}
    for(auto& entry:actor_details)
        if(entry.ped==ped&&entry.model==actual.model&&entry.handle==actual.handle)
            entry.details.confirm_hair({rows.data(),count},kind);
    return 0;
}
int intent_original(std::uint64_t session,std::uint64_t revision,void* out,std::uint32_t capacity,std::uint32_t* count){
    PreserveError error;std::lock_guard lock(access);const std::uint32_t zero=0;
    if(!count||!write_out(count,&zero,4)||!out||!capacity||capacity>128)return 3;
    if(!snapshot_copy_profile())return 2;const auto* wanted=desired_intent.find(session,revision);
    if(!wanted||capacity<wanted->count)return 4;
    return write_out(out,wanted->rows.data(),wanted->count*24u)&&write_out(count,&wanted->count,4)?0:6;
}
int prepare_intent(std::uint64_t ped,std::uint64_t session,std::uint64_t revision,void* out){
    PreserveError error;std::lock_guard lock(access);if(const auto code=guard(true))return code;
    const Descriptor zero{};if(!out||!write_out(out,&zero,12))return 3;
    if(owned.held||owned.poisoned||leaf_reservation.token||recovery.valid)return 5;
    if(!snapshot_copy_profile())return 2;const auto* wanted=desired_intent.find(session,revision);
    session_baseline::Identity actual{},again{};std::array<SourceRow,128> before{};std::uint32_t count=0;
    if(!wanted||!baseline_identity(ped,session,actual)||!intent::same_role(wanted->identity,actual)||
       !targeted_current(ped,before,count)||!baseline_observed_rows(before,count)||!baseline_snapshot_rows(wanted->rows,wanted->count)||
       !(mandy_identity::actual_lucia_subject(actual.model,actual.persona,std::span<const SourceRow>{before.data(),count})||complete_replacement({before.data(),count}))||
       !complete_replacement({wanted->rows.data(),wanted->count})||!baseline_identity(ped,session,again)||again!=actual)return 4;
    std::array<Row,128> old{},desired{};for(std::uint32_t i=0;i<count;++i)old[i]=projection(before[i]);
    for(std::uint32_t i=0;i<wanted->count;++i)desired[i]=projection(wanted->rows[i]);
    std::uint32_t hash=0;if(!hash_rows(desired.data(),wanted->count,hash))return 5;const Descriptor desc{hash,0,0xff0f0002};
    owned={desc,old,desired,count,wanted->count,actual.handle,ped,0,true,false,false,actual.model,0,{},false,true};
    owned.provenance24=true;owned.source_before=before;owned.source_rows=wanted->rows;
    owned.intent_revision=revision;owned.intent_session=session;owned.intent_target=actual;
    const auto result=acquire_source24(desc,owned.source_rows,owned.count);
    if(result){if(!owned.resource&&result!=6)owned={};else if(result==6)owned.poisoned=true;return result;}
    if(!source_exact24(owned.resource,desc,owned.source_rows,owned.count)){owned.held=false;owned.poisoned=true;const auto cleanup=dispose(&desc);if(!cleanup)owned={};return cleanup?cleanup:5;}
    if(!write_out(out,&desc,12)){owned.poisoned=true;return 6;}return 0;
}
std::uint32_t intent_matches(std::uint64_t session,std::uint64_t revision,std::uint64_t low,std::uint32_t high){
    PreserveError error;std::lock_guard lock(access);const auto* wanted=desired_intent.find(session,revision);
    return !guard()&&snapshot_copy_profile()&&wanted&&owned.intent_revision==revision&&owned.intent_session==session&&matches(low,high)&&
        owned_baseline_binding()&&owned.count==wanted->count&&owned.source_rows==wanted->rows?1u:0u;
}
// Batch qualification is fresh once; each actor still receives its own stable
// handle/model/local-selector and selected-marker proof. This never grants a
// clone appearance mutation or a resource lifetime/cleanup acknowledgement.
int observe_actors(const void* pointers,const void* handles,std::uint32_t count,void* out){
    PreserveError error;std::lock_guard lock(access);
    if(!pointers||!handles||!out||!count||count>32)return 3;
    std::array<std::uint64_t,32> peds{};std::array<std::uint32_t,32> expected{};std::array<ActorObservation,32> result{};
    if(!copy(reinterpret_cast<std::uintptr_t>(pointers),peds.data(),count*8u)||!copy(reinterpret_cast<std::uintptr_t>(handles),expected.data(),count*4u)||!write_out(out,result.data(),count*40u))return 3;
    if(guard()||!snapshot_copy_profile()||!fingerprints(binding.mandy))return 2;
    const auto qualification=(static_cast<std::uint64_t>(binding.base)^binding.size^binding.timestamp)|1ull;
    for(std::uint32_t i=0;i<count;++i){session_baseline::Identity first{},last{};
        if(!baseline_identity(peds[i],qualification,first)||first.handle!=expected[i]||!intent::eligible(first))continue;
        std::array<Row,128> rows{};std::uint32_t selected=0;if(!current(peds[i],rows,selected)||!mandy_identity::actual_lucia_subject(first.model,first.persona,std::span<const Row>{rows.data(),selected})||
            !baseline_identity(peds[i],qualification,last)||first!=last)continue;
        auto has=[&](std::uint32_t key){for(std::uint32_t j=0;j<selected;++j)if(rows[j].key==key&&rows[j].selected_state==0x44e21c90)return true;return false;};
        const std::uint32_t markers=has(0xda41b1ae)&&has(0x806b7d17)&&has(0x2d338191)?2u:1u;
        std::uint64_t ticket=1469598103934665603ull;for(auto value:{first.ped,first.model,static_cast<std::uint64_t>(first.handle),static_cast<std::uint64_t>(first.persona),static_cast<std::uint64_t>(first.selector),static_cast<std::uint64_t>(markers),qualification}){ticket^=value;ticket*=1099511628211ull;}
        result[i]={first.model,first.persona,first.selector,first.handle,markers,ticket|1ull,qualification};
    }
    return write_out(out,result.data(),count*40u)?0:6;
}
int discard_intent(std::uint64_t session,std::uint64_t revision){PreserveError error;std::lock_guard lock(access);
    return desired_intent.discard(session,revision,owned.intent_revision==revision&&(owned.held||owned.poisoned))?0:5;
}
int release_baseline(std::uint64_t token,std::uint64_t ped,std::uint64_t session){
    PreserveError error;std::lock_guard lock(access);
    // This frees only host memory. No live actor is required, and it does not
    // assert successful Reset. An uncertain native decrement keeps authority.
    return baselines.discard(token,ped,session,owned.baseline_token==token&&(owned.held||owned.poisoned));
}
}
extern "C" __declspec(dllexport) std::uint32_t pm_composition_capability() noexcept{return pm::appearance::composition::capability();}
extern "C" __declspec(dllexport) int pm_composition_lookup(std::uint32_t key,std::uint32_t state,void* out) noexcept{return pm::appearance::composition::lookup(key,state,out);}
extern "C" __declspec(dllexport) int pm_composition_lookup_batch(const void* input,std::uint32_t count,void* out)noexcept{return pm::appearance::composition::lookup_batch(input,count,out);}
extern "C" __declspec(dllexport) int pm_composition_capture(std::uint64_t ped,void* out,std::uint32_t capacity,std::uint32_t* count) noexcept{try{return pm::appearance::composition::capture(ped,out,capacity,count);}catch(...){return 6;}}
extern "C" __declspec(dllexport) int pm_prepare_composition(std::uint64_t ped,const void* before,std::uint32_t before_count,const void* desired,std::uint32_t count,void* out) noexcept{try{return pm::appearance::composition::prepare(ped,before,before_count,desired,count,out);}catch(...){return 6;}}
extern "C" __declspec(dllexport) int pm_prepare_composition_body(std::uint64_t ped,const void* before,std::uint32_t before_count,const void* desired,std::uint32_t count,void* out) noexcept{try{return pm::appearance::composition::prepare(ped,before,before_count,desired,count,out,true);}catch(...){return 6;}}
extern "C" __declspec(dllexport) std::uint32_t pm_composition_matches(std::uint64_t low,std::uint32_t high,const void* desired,std::uint32_t count) noexcept{return pm::appearance::composition::matches_public(low,high,desired,count);}
extern "C" __declspec(dllexport) std::uint32_t pm_composition_definitions(std::uint64_t low,std::uint32_t high) noexcept{return pm::appearance::composition::definition_public(low,high);}
extern "C" __declspec(dllexport) int pm_replace_composition(std::uint64_t ped,std::uint64_t low,std::uint32_t high) noexcept{try{return pm::appearance::composition::replace(ped,low,high);}catch(...){return 6;}}
extern "C" __declspec(dllexport) int pm_release_composition(std::uint64_t low,std::uint32_t high) noexcept{try{return pm::appearance::composition::release(low,high);}catch(...){return 6;}}
extern "C" __declspec(dllexport) std::uint32_t pm_composition_attached(std::uint64_t ped,std::uint64_t low,std::uint32_t high) noexcept{try{return pm::appearance::composition::attached_public(ped,low,high);}catch(...){return UINT32_MAX;}}
extern "C" __declspec(dllexport) int pm_abandon_attached_composition(std::uint64_t low,std::uint32_t high) noexcept{try{return pm::appearance::composition::abandon(low,high);}catch(...){return 6;}}
extern "C" __declspec(dllexport) int pm_prepare_composition_restore(std::uint64_t ped,void* out) noexcept{try{return pm::appearance::composition::prepare_restore(ped,out);}catch(...){return 6;}}
extern "C" __declspec(dllexport) std::uint32_t pm_composition_recovery_matches(std::uint64_t low,std::uint32_t high,std::uint64_t ped)noexcept{try{return pm::appearance::composition::recovery_matches(low,high,ped);}catch(...){return 0;}}
extern "C" __declspec(dllexport) std::uint32_t pm_appearance_baseline_capability()noexcept{try{return pm::appearance::composition::baseline_capability();}catch(...){return 0;}}
extern "C" __declspec(dllexport) int pm_capture_appearance_baseline(std::uint64_t ped,std::uint64_t session,std::uint64_t* out)noexcept{try{return pm::appearance::composition::capture_baseline(ped,session,out);}catch(...){return 6;}}
extern "C" __declspec(dllexport) int pm_recapture_appearance_baseline(std::uint64_t previous,std::uint64_t ped,std::uint64_t session,std::uint64_t* out)noexcept{try{return previous?pm::appearance::composition::capture_baseline(ped,session,out,previous):3;}catch(...){return 6;}}
extern "C" __declspec(dllexport) int pm_appearance_baseline_original(std::uint64_t token,std::uint64_t ped,std::uint64_t session,void* out,std::uint32_t capacity,std::uint32_t* count)noexcept{try{return pm::appearance::composition::baseline_original(token,ped,session,out,capacity,count);}catch(...){return 6;}}
extern "C" __declspec(dllexport) int pm_prepare_appearance_baseline_restore(std::uint64_t token,std::uint64_t ped,std::uint64_t session,void* out)noexcept{try{return pm::appearance::composition::prepare_baseline(token,ped,session,out);}catch(...){return 6;}}
extern "C" __declspec(dllexport) std::uint32_t pm_appearance_baseline_matches(std::uint64_t token,std::uint64_t ped,std::uint64_t session,std::uint64_t low,std::uint32_t high)noexcept{try{return pm::appearance::composition::baseline_matches(token,ped,session,low,high);}catch(...){return 0;}}
extern "C" __declspec(dllexport) std::uint32_t pm_appearance_baseline_verified(std::uint64_t token,std::uint64_t ped,std::uint64_t session)noexcept{try{return pm::appearance::composition::baseline_verified(token,ped,session);}catch(...){return UINT32_MAX;}}
extern "C" __declspec(dllexport) int pm_release_appearance_baseline(std::uint64_t token,std::uint64_t ped,std::uint64_t session)noexcept{try{return pm::appearance::composition::release_baseline(token,ped,session);}catch(...){return 6;}}

extern "C" __declspec(dllexport) std::uint32_t pm_mandy_composition_capability() noexcept{return pm::appearance::composition::mandy_capability();}
extern "C" __declspec(dllexport) int pm_prepare_composition_mandy(std::uint64_t ped,const void* before,std::uint32_t before_count,const void* desired,std::uint32_t count,void* out) noexcept{try{return pm::appearance::composition::prepare(ped,before,before_count,desired,count,out,false,true);}catch(...){return 6;}}

extern "C" __declspec(dllexport) std::uint32_t pm_composition_source_bytes_v2() noexcept{return pm::appearance::composition::source_bytes_v2();}
extern "C" __declspec(dllexport) std::uint64_t pm_composition_profile_epoch_v3() noexcept{return pm::appearance::composition::profile_epoch();}
extern "C" __declspec(dllexport) int pm_composition_metadata_observe_v3(const void* queries,std::uint32_t count,void* rows) noexcept{return pm::appearance::composition::metadata_observe(queries,count,rows);}
extern "C" __declspec(dllexport) int pm_composition_capture_v2(std::uint64_t ped,void* out,std::uint32_t capacity,std::uint32_t* count) noexcept{try{return pm::appearance::composition::capture_v2(ped,out,capacity,count);}catch(...){return 6;}}
extern "C" __declspec(dllexport) int pm_composition_source_lookup_v2(std::uint64_t low,std::uint32_t high,std::uint32_t key,std::uint32_t state,void* out) noexcept{try{return pm::appearance::composition::source_lookup_v2(low,high,key,state,out);}catch(...){return 6;}}
extern "C" __declspec(dllexport) int pm_composition_source_diagnostic_v2(std::uint64_t low,std::uint32_t high,std::uint32_t key,std::uint32_t state,void* out) noexcept{try{return pm::appearance::composition::source_diagnostic_v2(low,high,key,state,out);}catch(...){return 6;}}
extern "C" __declspec(dllexport) int pm_prepare_composition_v2(std::uint64_t ped,const void* before,std::uint32_t bc,const void* desired,std::uint32_t count,void* out) noexcept{try{return pm::appearance::composition::prepare_v2(ped,before,bc,desired,count,out);}catch(...){return 6;}}
extern "C" __declspec(dllexport) int pm_prepare_composition_body_v2(std::uint64_t ped,const void* before,std::uint32_t bc,const void* desired,std::uint32_t count,void* out) noexcept{try{return pm::appearance::composition::prepare_v2(ped,before,bc,desired,count,out,true);}catch(...){return 6;}}
extern "C" __declspec(dllexport) int pm_prepare_composition_mandy_v2(std::uint64_t ped,const void* before,std::uint32_t bc,const void* desired,std::uint32_t count,void* out) noexcept{try{return pm::appearance::composition::prepare_v2(ped,before,bc,desired,count,out,false,true);}catch(...){return 6;}}
extern "C" __declspec(dllexport) std::uint32_t pm_composition_matches_v2(std::uint64_t low,std::uint32_t high,const void* desired,std::uint32_t count) noexcept{return pm::appearance::composition::source_matches_v2(low,high,desired,count);}

extern "C" __declspec(dllexport) std::uint32_t pm_composition_template_capability_v2() noexcept{return pm::appearance::composition::template_capability_v2();}
extern "C" __declspec(dllexport) int pm_composition_template_resolve_v2(std::uint64_t ped,std::uint64_t low,std::uint32_t high,std::uint32_t key,std::uint32_t state,void* out) noexcept{try{return pm::appearance::composition::template_resolve_v2(ped,low,high,key,state,out);}catch(...){return 6;}}

extern "C" __declspec(dllexport) int pm_capture_selected_appearance(std::uint64_t ped,void* out,std::uint32_t capacity,std::uint32_t* count)noexcept{try{return pm::appearance::composition::selected_capture(ped,out,capacity,count);}catch(...){return 6;}}
extern "C" __declspec(dllexport) int pm_capture_targeted_sources(std::uint64_t ped,void* out,std::uint32_t capacity,std::uint32_t* count)noexcept{try{return pm::appearance::composition::targeted_capture(ped,out,capacity,count);}catch(...){return 6;}}

extern "C" __declspec(dllexport) std::uint32_t pm_appearance_intent_capability()noexcept{try{return pm::appearance::composition::intent_capability();}catch(...){return 0;}}
extern "C" __declspec(dllexport) int pm_capture_appearance_intent(std::uint64_t ped,std::uint64_t session,std::uint64_t expected,std::uint64_t* revision)noexcept{try{return pm::appearance::composition::capture_intent(ped,session,expected,revision);}catch(...){return 6;}}
extern "C" __declspec(dllexport) int pm_appearance_intent_original(std::uint64_t session,std::uint64_t revision,void* out,std::uint32_t capacity,std::uint32_t* count)noexcept{try{return pm::appearance::composition::intent_original(session,revision,out,capacity,count);}catch(...){return 6;}}
extern "C" __declspec(dllexport) int pm_prepare_appearance_intent(std::uint64_t ped,std::uint64_t session,std::uint64_t revision,void* out)noexcept{try{return pm::appearance::composition::prepare_intent(ped,session,revision,out);}catch(...){return 6;}}
extern "C" __declspec(dllexport) std::uint32_t pm_appearance_intent_matches(std::uint64_t session,std::uint64_t revision,std::uint64_t low,std::uint32_t high)noexcept{try{return pm::appearance::composition::intent_matches(session,revision,low,high);}catch(...){return 0;}}
extern "C" __declspec(dllexport) int pm_release_appearance_intent(std::uint64_t session,std::uint64_t revision)noexcept{try{return pm::appearance::composition::discard_intent(session,revision);}catch(...){return 6;}}

extern "C" __declspec(dllexport) int pm_observe_appearance_actors(const void* peds,const void* handles,std::uint32_t count,void* out)noexcept{try{return pm::appearance::composition::observe_actors(peds,handles,count,out);}catch(...){return 6;}}

extern "C" __declspec(dllexport) int pm_observe_owned_appearance(std::uint64_t ped,void* out,std::uint32_t capacity,std::uint32_t* count)noexcept{try{return pm::appearance::composition::observe_owned(ped,out,capacity,count);}catch(...){return 6;}}

extern "C" __declspec(dllexport) int pm_composition_replacement_rows_v3(std::uint64_t low,std::uint32_t high,void* rows,std::uint32_t capacity,std::uint32_t* count) noexcept{try{return pm::appearance::composition::replacement_rows_v3(low,high,rows,capacity,count);}catch(...){return 6;}}
extern "C" __declspec(dllexport) int pm_prepare_replacement_identity_v3(std::uint64_t ped,std::uint64_t low,std::uint32_t high,const void* before,std::uint32_t before_count,const void* desired,std::uint32_t count,void* out) noexcept{try{const pm::appearance::transient::Descriptor provider{static_cast<std::uint32_t>(low),static_cast<std::uint32_t>(low>>32),high};return pm::appearance::composition::prepare_v2(ped,before,before_count,desired,count,out,false,false,&provider);}catch(...){return 6;}}
