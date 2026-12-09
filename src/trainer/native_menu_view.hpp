// Cached native presentation only. Readers never invoke trainer/game methods.
#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <memory>
#include <map>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace mandy {
enum NativeViewFlag : std::uint32_t {
    NativeViewReadOnly=1,NativeViewTrainerOpen=2,NativeViewBefore=4,NativeViewAfter=8,
    NativeViewTextTruncated=16,NativeViewTextRedacted=32,NativeViewInvalidId=64,
    NativeViewBreadcrumbFallback=128
};
enum NativeRowFlag : std::uint32_t {
    NativeRowAvailable=1,NativeRowToggleOn=2,NativeRowSelected=4,NativeRowExperimental=8,
    NativeRowTextTruncated=16,NativeRowTextRedacted=32,NativeRowInvalidId=64,
    NativeRowInvalidNumber=128,
    NativeRowEnterApplies=256 // v2 immutable pages only; v1 exports unchanged
};
// Fixed Windows x64 C ABI: no pointers, STL containers, process identity or
// native binding records cross the boundary. UTF-8 arrays are NUL terminated.
struct alignas(8) NativeMenuRowV1 {
    std::uint32_t index{},kind{},flags{},reserved{}; // kinds Page/Action/Toggle/Number/Info =0..4
    double value{},minimum{},maximum{},step{};
    std::array<char,256> id{};
    std::array<char,192> label{};
    std::array<char,128> value_text{};
    std::array<char,256> help{};
};
struct alignas(8) NativeMenuViewV1 {
    std::uint32_t size{},version{},header_size{},row_size{};
    std::uint64_t revision{};
    std::uint32_t flags{},total_rows{},first{},row_count{},selected_local{},selected_index{};
    std::array<char,128> page{};
    std::array<char,192> title{};
    std::array<char,512> breadcrumb{};
    std::array<char,384> help{};
    std::array<char,384> footer{};
    std::array<NativeMenuRowV1,32> rows{};
};
static_assert(std::is_standard_layout_v<NativeMenuRowV1> && std::is_trivially_copyable_v<NativeMenuRowV1>);
static_assert(std::is_standard_layout_v<NativeMenuViewV1> && std::is_trivially_copyable_v<NativeMenuViewV1>);
static_assert(sizeof(NativeMenuRowV1)==880 && offsetof(NativeMenuViewV1,rows)==1648);
static_assert(sizeof(NativeMenuViewV1)==29808 && alignof(NativeMenuViewV1)==8);

namespace native_view_detail {
inline bool hex(unsigned char c){return (c>='0'&&c<='9')||(c>='a'&&c<='f')||(c>='A'&&c<='F');}
inline bool digit(unsigned char c){return c>='0'&&c<='9';}
inline std::size_t utf8_width(std::string_view text,std::size_t at){
    const auto first=static_cast<unsigned char>(text[at]);
    if(first<0x80)return 1;
    const std::size_t n=first>=0xc2&&first<=0xdf?2:first>=0xe0&&first<=0xef?3:first>=0xf0&&first<=0xf4?4:0;
    if(!n||n>text.size()-at)return 0;
    for(std::size_t i=1;i<n;++i)if((static_cast<unsigned char>(text[at+i])&0xc0)!=0x80)return 0;
    const auto second=static_cast<unsigned char>(text[at+1]);
    if((first==0xe0&&second<0xa0)||(first==0xed&&second>=0xa0)||
       (first==0xf0&&second<0x90)||(first==0xf4&&second>=0x90))return 0;
    return n;
}
template<std::size_t N> bool identity(std::array<char,N>& out,std::string_view text){
    out[0]=0;
    if(text.empty()||text.size()>=N)return false;
    for(std::size_t at=0;at<text.size();){const auto n=utf8_width(text,at);if(!n||static_cast<unsigned char>(text[at])<32||text[at]==127)return false;at+=n;}
    std::memcpy(out.data(),text.data(),text.size());out[text.size()]=0;return true;
}
struct TextState{bool truncated{},redacted{};};
template<std::size_t N> TextState display(std::array<char,N>& out,std::string_view text){
    TextState state;std::size_t at{},used{};
    auto append=[&](std::string_view piece){if(piece.size()>N-1-used){state.truncated=true;return false;}std::memcpy(out.data()+used,piece.data(),piece.size());used+=piece.size();return true;};
    while(at<text.size()){
        // Human display text excludes hex machine tokens and long decimal
        // identifiers. Stable logical action IDs are copied separately.
        std::size_t end=at;
        if(text[at]=='0'&&at+2<text.size()&&(text[at+1]=='x'||text[at+1]=='X')&&hex(text[at+2])){
            end=at+2;while(end<text.size()&&hex(text[end]))++end;
        }else if(digit(text[at])&&(at==0||!digit(text[at-1]))){
            while(end<text.size()&&digit(text[end]))++end;
            if(end-at<10)end=at;
        }
        if(end>at){state.redacted=true;if(!append("[id]"))break;at=end;continue;}
        const auto width=utf8_width(text,at);
        if(!width){state.redacted=true;if(!append("\xef\xbf\xbd"))break;++at;continue;}
        if(static_cast<unsigned char>(text[at])<32||text[at]==127){if(!append(" "))break;}
        else if(!append(text.substr(at,width)))break;
        at+=width;
    }
    if(at<text.size())state.truncated=true;
    out[used]=0;
    return state;
}
inline std::uint64_t after(std::uint64_t now,std::uint64_t delta){return now>UINT64_MAX-delta?UINT64_MAX:now+delta;}
}

// Writer-only adapter. A real Trainer supplies rows and cached eligibility;
// there is no second list of menu definitions or native-action implementation.
template<class Model> void build_native_menu_view(NativeMenuViewV1& out,const Model& model,std::uint64_t revision){
    using namespace native_view_detail;
    out={};out.size=sizeof(out);out.version=1;out.header_size=offsetof(NativeMenuViewV1,rows);out.row_size=sizeof(NativeMenuRowV1);
    out.revision=revision;out.flags=NativeViewReadOnly|(model.open()?NativeViewTrainerOpen:0u);
    auto text=[&](auto& target,std::string_view source){const auto state=display(target,source);if(state.truncated)out.flags|=NativeViewTextTruncated;if(state.redacted)out.flags|=NativeViewTextRedacted;return state;};
    if(!identity(out.page,model.page()))out.flags|=NativeViewInvalidId;
    text(out.title,model.page_title());text(out.footer,model.last());
    std::string breadcrumb;
    if constexpr(requires{model.navigation_frames();model.page_title(std::string{});}){
        const auto frames=model.navigation_frames();
        for(std::size_t i=0;i<std::min<std::size_t>(frames.size(),33);++i){if(i)breadcrumb+=" / ";breadcrumb+=model.page_title(frames[i].page);if(breadcrumb.size()>2048)break;}
    }else{breadcrumb=model.page_title();out.flags|=NativeViewBreadcrumbFallback;}
    text(out.breadcrumb,breadcrumb);
    const auto& rows=model.rows();
    if(rows.size()>UINT32_MAX){out.flags|=NativeViewInvalidId;return;}
    out.total_rows=static_cast<std::uint32_t>(rows.size());if(rows.empty())return;
    const auto selected=std::min<std::size_t>(model.cursor(),rows.size()-1);
    auto first=selected>=16?selected-16:0;
    first=std::min(first,rows.size()>out.rows.size()?rows.size()-out.rows.size():0);
    out.first=static_cast<std::uint32_t>(first);out.row_count=static_cast<std::uint32_t>(std::min(rows.size()-first,out.rows.size()));
    out.selected_index=static_cast<std::uint32_t>(selected);out.selected_local=static_cast<std::uint32_t>(selected-first);
    if(first)out.flags|=NativeViewBefore;if(first+out.row_count<rows.size())out.flags|=NativeViewAfter;
    for(std::size_t i=0;i<out.row_count;++i){
        const auto& row=rows[first+i];auto& item=out.rows[i];item.index=static_cast<std::uint32_t>(first+i);
        item.kind=static_cast<std::uint32_t>(row.kind);if(item.kind>4)item.kind=4;
        const auto blocked=model.blocked(row);
        item.flags=(blocked.empty()&&item.kind!=4?NativeRowAvailable:0u)|(item.index==out.selected_index?NativeRowSelected:0u)|(row.experimental?NativeRowExperimental:0u);
        if(!identity(item.id,row.id)){item.flags=(item.flags|NativeRowInvalidId)&~NativeRowAvailable;out.flags|=NativeViewInvalidId;}
        auto row_text=[&](auto& target,std::string_view source){const auto state=text(target,source);if(state.truncated)item.flags|=NativeRowTextTruncated;if(state.redacted)item.flags|=NativeRowTextRedacted;};
        row_text(item.label,row.label);row_text(item.value_text,model.suffix(row));
        const auto help=blocked.empty()?model.row_description(row):blocked;row_text(item.help,help);
        if(item.index==out.selected_index)text(out.help,help);
        if(item.kind==2){item.value=model.toggled(row.id)?1:0;if(item.value)item.flags|=NativeRowToggleOn;}
        if(item.kind==3){item.value=model.number(row.id);item.minimum=row.minimum;item.maximum=row.maximum;item.step=row.step;
            if(!std::isfinite(item.value)||!std::isfinite(item.minimum)||!std::isfinite(item.maximum)||!std::isfinite(item.step)||item.minimum>item.maximum||item.step<=0){
                item.flags=(item.flags|NativeRowInvalidNumber)&~NativeRowAvailable;item.value=item.minimum=item.maximum=item.step=0;
            }
        }
    }
}

class NativeMenuView {
public:
    static constexpr std::uint32_t bytes=sizeof(NativeMenuViewV1),version=1;
    // Return1=cached complete packet,0=not yet published/stopped,-1=version,
    // -2=buffer contract. Caller owns a writable buffer of the stated capacity.
    // Only demand telemetry and immutable cached memory are touched here.
    int read(void* destination,std::uint32_t capacity,std::uint32_t requested_version){
        if(requested_version!=version)return -1;
        const auto address=reinterpret_cast<std::uintptr_t>(destination);
        if(!destination||capacity<bytes||address>std::numeric_limits<std::uintptr_t>::max()-bytes)return -2;
        if(stopped_.load(std::memory_order_acquire))return 0;
        demand_.fetch_add(1,std::memory_order_relaxed);
        const auto value=current_.load(std::memory_order_acquire);if(!value)return 0;
        std::memcpy(destination,value.get(),bytes);return 1;
    }
    template<class Builder> bool advance(std::uint64_t now,bool visible,Builder build){
        if(stopped_.load(std::memory_order_acquire))return false;
        const auto requested=demand_.load(std::memory_order_relaxed);
        if(requested!=observed_){observed_=requested;until_=native_view_detail::after(now,1000);}
        const bool initial=!seeded_;
        // One initial seed makes a current root page available if the native
        // frontend pauses the script thread. There are no recurring hidden builds.
        if((!initial&&!visible&&now>=until_)||now<next_)return false;
        next_=native_view_detail::after(now,250);
        auto next=std::make_shared<NativeMenuViewV1>();build(*next,++revision_);
        current_.store(std::move(next),std::memory_order_release);seeded_=true;return true;
    }
    void invalidate(){stopped_.store(true,std::memory_order_release);current_.store({},std::memory_order_release);}
private:
    std::atomic<std::shared_ptr<const NativeMenuViewV1>> current_{};
    std::atomic<std::uint64_t> demand_{};std::atomic<bool> stopped_{};
    std::uint64_t observed_{},until_{},next_{},revision_{}; // script writer only
    bool seeded_{};
};

// A separately published, immutable browse tree. The UI thread can query any
// page while the gameplay script is paused; it never invokes the Trainer,
// catalog broker or a native. Generation is an actor/catalog/model epoch owned
// by the script publisher, NOT a display timer or cursor counter.
class NativeMenuTree {
    struct Page {
        std::array<std::uint8_t,offsetof(NativeMenuViewV1,rows)> header{};
        std::vector<NativeMenuRowV1> rows;
    };
    struct Tree {std::uint64_t generation{};std::map<std::string,Page,std::less<>> pages;};
    template<class Model> struct PageModel {
        const Model& model;const std::string& id;const std::vector<typename Model::MenuRow>& entries;
        bool open()const{return true;}
        const std::string& page()const{return id;}
        auto page_title()const{return model.page_title(id);}
        const auto& rows()const{return entries;}
        std::size_t cursor()const{return std::min(model.page_cursor(id),entries.empty()?std::size_t{}:entries.size()-1);}
        const auto& last()const{return model.last();}
        auto blocked(const auto& row)const{return model.blocked(row);}
        auto suffix(const auto& row)const{return model.suffix(row);}
        auto row_description(const auto& row)const{return model.row_description(row);}
        bool toggled(const std::string& row)const{return model.toggled(row);}
        double number(const std::string& row)const{return model.number(row);}
    };
public:
    // Script writer only. Calling again with an unchanged epoch does no work.
    // prepare_menu_snapshot() must have populated dynamic pages before this call.
    template<class Model> bool publish(const Model& model,std::uint64_t generation){
        if(!generation||stopped_.load(std::memory_order_acquire))return false;
        const auto previous=current_.load(std::memory_order_acquire);
        if(previous&&previous->generation==generation)return false;
        auto next=std::make_shared<Tree>();next->generation=generation;
        for(const auto& [id,entries]:model.menu_pages()){
            if(id.empty()||id.size()>127||entries.size()>1000000)continue;
            Page page;const PageModel<Model> adapter{model,id,entries};
            // Reuse the canonical row/value/eligibility adapter. Each window is
            // built on the writer; readers only copy already validated records.
            for(std::size_t first=0;first<std::max<std::size_t>(entries.size(),1);first+=32){
                struct Window:PageModel<Model>{
                    std::size_t selected{};
                    std::size_t cursor()const{return selected;}
                } window{adapter,std::min(first+16,entries.empty()?std::size_t{}:entries.size()-1)};
                NativeMenuViewV1 packet;build_native_menu_view(packet,window,generation);
                if(first==0){std::memcpy(page.header.data(),&packet,page.header.size());page.rows.resize(entries.size());}
                for(std::size_t i=0;i<packet.row_count;++i)page.rows[packet.first+i]=packet.rows[i];
            }
            const std::uint32_t version=2;std::memcpy(page.header.data()+offsetof(NativeMenuViewV1,version),&version,sizeof(version));
            if constexpr(requires{model.activate_on_enter(entries.front());}){
                for(std::size_t i=0;i<entries.size();++i)if(model.activate_on_enter(entries[i]))page.rows[i].flags|=NativeRowEnterApplies;
            }
            next->pages.emplace(id,std::move(page));
        }
        if(!next->pages.contains("root"))return false;
        current_.store(std::move(next),std::memory_order_release);return true;
    }
    // 1=immutable packet,0=unavailable,-1=bad request,-2=bad buffer,
    // -3=obsolete actor/catalog generation,-4=page unavailable.
    int read(const char* page,std::uint32_t page_length,std::uint32_t first,
             std::uint32_t selected,std::uint64_t expected_generation,
             const char* search,std::uint32_t search_length,void* destination,std::uint32_t capacity)const{
        if(!page||!page_length||page_length>127)return -1;
        const std::string_view id(page,page_length);
        if(id.find('\0')!=id.npos||std::any_of(id.begin(),id.end(),[](unsigned char c){return c<32||c==127;}))return -1;
        const auto address=reinterpret_cast<std::uintptr_t>(destination);
        if(!destination||capacity<sizeof(NativeMenuViewV1)||address>UINTPTR_MAX-sizeof(NativeMenuViewV1))return -2;
        if(search_length>128||(search_length&&!search))return -1;
        const std::string_view query=search_length?std::string_view(search,search_length):std::string_view{};
        if(query.find('\0')!=query.npos)return -1;
        if(stopped_.load(std::memory_order_acquire))return 0;
        const auto tree=current_.load(std::memory_order_acquire);if(!tree)return 0;
        if(expected_generation&&expected_generation!=tree->generation)return -3;
        const auto found=tree->pages.find(id);if(found==tree->pages.end())return -4;
        const auto& source=found->second;NativeMenuViewV1 packet{};std::memcpy(&packet,source.header.data(),source.header.size());
        packet.revision=tree->generation;packet.rows={};packet.flags&=~(NativeViewBefore|NativeViewAfter);
        std::vector<std::uint32_t> matches;
        if(!query.empty()){
            auto fold=[](unsigned char c){return c>='A'&&c<='Z'?static_cast<unsigned char>(c+32):c;};
            for(std::size_t n=0;n<source.rows.size();++n){const auto& row=source.rows[n];const std::string_view label(row.label.data());
                if(std::search(label.begin(),label.end(),query.begin(),query.end(),[&](unsigned char a,unsigned char b){return fold(a)==fold(b);})!=label.end())matches.push_back(static_cast<std::uint32_t>(n));}
        }
        const auto total=static_cast<std::uint32_t>(query.empty()?source.rows.size():matches.size());packet.total_rows=total;
        if(!total){packet.first=packet.row_count=packet.selected_index=packet.selected_local=0;}
        else{
            selected=std::min(selected,total-1);first=std::min(first,total>32?total-32:0u);
            if(selected<first)first=selected;
            if(selected>=first+32)first=selected-31;
            packet.first=first;packet.row_count=std::min(total-first,32u);
            packet.selected_index=selected;packet.selected_local=selected-first;
            if(first)packet.flags|=NativeViewBefore;
            if(first+packet.row_count<total)packet.flags|=NativeViewAfter;
            for(std::uint32_t i=0;i<packet.row_count;++i){packet.rows[i]=source.rows[query.empty()?first+i:matches[first+i]];packet.rows[i].index=first+i;packet.rows[i].flags&=~NativeRowSelected;if(first+i==selected)packet.rows[i].flags|=NativeRowSelected;}
            native_view_detail::display(packet.help,packet.rows[packet.selected_local].help.data());
        }
        std::memcpy(destination,&packet,sizeof(packet));return 1;
    }
    std::uint64_t generation()const{const auto tree=current_.load(std::memory_order_acquire);return tree?tree->generation:0;}
    void invalidate(){stopped_.store(true,std::memory_order_release);current_.store({},std::memory_order_release);}
private:
    std::atomic<std::shared_ptr<const Tree>> current_{};
    std::atomic<bool> stopped_{};
};
}
