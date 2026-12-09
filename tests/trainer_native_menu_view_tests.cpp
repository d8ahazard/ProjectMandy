#include "../src/trainer/native_menu_view.hpp"
#include "../src/trainer/trainer_model.hpp"
#include <iostream>
#include <stdexcept>
#include <thread>
#include <vector>
using namespace mandy;
namespace {
unsigned checks{};
void check(bool value,const char* why){++checks;if(!value)throw std::runtime_error(why);}
struct Model {
    std::vector<Row> entries;std::size_t selected{};std::string identity{"weapons"},message{"Ready"};
    bool open()const{return true;}const std::string& page()const{return identity;}
    std::string page_title()const{return "Weapons & Armor";}const auto& rows()const{return entries;}
    std::size_t cursor()const{return selected;}const std::string& last()const{return message;}
    std::string blocked(const Row& row)const{return row.unavailable;}
    std::string suffix(const Row& row)const{return row.kind==Kind::Toggle?"ON":"Ready";}
    std::string row_description(const Row&)const{return "Select one indexed item. Ownership and fit are separate.";}
    bool toggled(const std::string&)const{return true;}double number(const std::string&)const{return 12;}
};
Model model(std::size_t count){Model result;for(std::size_t i=0;i<count;++i)result.entries.push_back({"weapons.select.entry."+std::to_string(i),"Item "+std::to_string(i),Kind::Action});return result;}
bool valid_utf8(const char* value){const std::string_view text(value);for(std::size_t at=0;at<text.size();){const auto n=native_view_detail::utf8_width(text,at);if(!n)return false;at+=n;}return true;}
struct NoCalls:NativePort {
    unsigned calls{};bool available(std::string_view)const override{return false;}
    Slots call(std::string_view,std::initializer_list<std::uint64_t>)override{++calls;throw std::runtime_error("View must not call a game native");}
};
void real_model(){
    NoCalls port;Trainer trainer(port);NativeMenuViewV1 view;build_native_menu_view(view,trainer,1);
    check(port.calls==0,"real model presentation uses cached eligibility without game-native probes");
    check(view.total_rows==trainer.rows().size()&&view.row_count==7,"view derives the existing seven primary sections");
    check(!(view.flags&NativeViewBreadcrumbFallback),"real model navigation frames provide the breadcrumb");
    for(std::size_t i=0;i<view.row_count;++i)check(std::string(view.rows[i].id.data())==trainer.rows()[i].id,"real source action IDs are preserved");
    check(trainer.activate("character").ok,"real model page navigation remains the authority");
    build_native_menu_view(view,trainer,2);
    check(std::string(view.page.data())=="character"&&std::string(view.breadcrumb.data()).find(" / Character")!=std::string::npos,"view follows real model submenu ancestry without navigating separately");
    check(port.calls==0,"submenu snapshot does not probe game natives");
}
void viewport_and_identity(){
    auto source=model(100);source.selected=50;NativeMenuViewV1 out;build_native_menu_view(out,source,9);
    check(out.size==sizeof(out)&&out.version==1&&out.header_size==offsetof(NativeMenuViewV1,rows)&&out.row_size==sizeof(NativeMenuRowV1),"explicit fixed ABI sizes");
    check(out.row_count==32&&out.first==34&&out.selected_index==50&&out.selected_local==16,"bounded viewport follows actual cursor");
    check((out.flags&(NativeViewBefore|NativeViewAfter))==(NativeViewBefore|NativeViewAfter),"overflow remains available as viewport context, not a partial catalogue claim");
    check(std::string(out.rows[16].id.data())==source.entries[50].id,"viewport preserves stable item IDs");
    check(out.rows[16].flags&NativeRowSelected,"selected row flagged explicitly");
    source.selected=999;build_native_menu_view(out,source,10);check(out.first==68&&out.selected_index==99&&out.row_count==32,"stale external cursor is clamped without changing the model");
    check(source.selected==999,"view construction never navigates or mutates the model");
    source.entries[99].id=std::string(300,'x');build_native_menu_view(out,source,11);
    check(out.rows[31].id[0]==0&&(out.rows[31].flags&NativeRowInvalidId)&&!(out.rows[31].flags&NativeRowAvailable),"overbound action ID is rejected, never truncated into another action");
}
void text_and_numeric(){
    auto source=model(3);source.entries[0].label=std::string(189,'a')+"\xf0\x9f\x8e\xae";source.entries[1].label="A\xc0\xaf";source.message="Task pointer 0x7ffab1234567 and token 1234567890123";
    source.entries[2].kind=Kind::Number;source.entries[2].minimum=0;source.entries[2].maximum=100;source.entries[2].step=1;
    NativeMenuViewV1 out;build_native_menu_view(out,source,1);
    check(valid_utf8(out.rows[0].label.data())&&(out.rows[0].flags&NativeRowTextTruncated),"UTF8 truncation never emits a partial character");
    check(valid_utf8(out.rows[1].label.data())&&(out.rows[1].flags&NativeRowTextRedacted),"malformed UTF8 is replaced by valid text");
    check(std::string(out.footer.data()).find("7ffab")==std::string::npos&&std::string(out.footer.data()).find("1234567890123")==std::string::npos,"free text excludes address-shaped machine identifiers");
    check(out.rows[2].value==12&&out.rows[2].minimum==0&&out.rows[2].maximum==100&&out.rows[2].step==1,"actual bounded numeric semantics copied as values, not fake toggles");
    source.entries[2].step=std::numeric_limits<double>::quiet_NaN();build_native_menu_view(out,source,2);
    check((out.rows[2].flags&NativeRowInvalidNumber)&&!(out.rows[2].flags&NativeRowAvailable)&&std::isfinite(out.rows[2].step),"invalid numeric metadata disables row without NaN ABI payload");
    source.entries[1].unavailable="Wait for the current task";build_native_menu_view(out,source,3);
    check(!(out.rows[1].flags&NativeRowAvailable)&&std::string(out.rows[1].help.data())==source.entries[1].unavailable,"real blocked reason appears in row help");
}
void cache_demand_and_bounds(){
    NativeMenuView cache;std::array<unsigned char,sizeof(NativeMenuViewV1)+16> bytes;bytes.fill(0xab);unsigned built{};
    auto build=[&](auto& out,auto revision){++built;build_native_menu_view(out,model(1),revision);};
    check(cache.read(bytes.data(),NativeMenuView::bytes,9)==-1,"unknown ABI version refused");
    check(cache.read(nullptr,NativeMenuView::bytes,1)==-2&&cache.read(bytes.data(),1,1)==-2,"null and short buffers refused");
    check(cache.read(reinterpret_cast<void*>(UINTPTR_MAX-4),NativeMenuView::bytes,1)==-2,"overflowing destination range refused before copy");
    check(cache.advance(0,false,build)&&built==1,"one startup seed available before native frontend can pause script work");
    for(std::uint64_t now=250;now<10000;now+=250)cache.advance(now,false,build);
    check(built==1,"no recurrent hidden menu reconstruction");
    check(cache.read(bytes.data(),NativeMenuView::bytes,1)==1,"reader receives cached packet and requests a bounded visibility lease");
    for(std::size_t i=NativeMenuView::bytes;i<bytes.size();++i)check(bytes[i]==0xab,"reader respects caller output bounds");
    check(cache.advance(10000,false,build)&&!cache.advance(10001,false,build),"demand publication paced to four per second");
    cache.advance(10250,false,build);cache.advance(10500,false,build);cache.advance(10750,false,build);
    check(!cache.advance(11000,false,build),"unrefreshed demand expires while hidden");
    check(cache.advance(11500,true,build),"visible legacy menu permits current view refresh");
    try{cache.advance(11750,true,[](auto&,auto){throw std::runtime_error("synthetic snapshot failure");});}catch(const std::exception&){}
    check(cache.read(bytes.data(),NativeMenuView::bytes,1)==1&&!cache.advance(11751,true,build),"failed refresh retains last immutable packet and is paced");
    cache.invalidate();check(cache.read(bytes.data(),NativeMenuView::bytes,1)==0&&!cache.advance(12000,true,build),"shutdown invalidates readers and forbids further publishing");
}
void coherent_threads(){
    NativeMenuView cache;std::atomic<bool> done{},bad{};std::atomic<unsigned> reads{};
    auto publish=[&](auto& out,std::uint64_t revision){out={};out.size=sizeof(out);out.version=1;out.revision=revision;out.row_count=32;for(auto& row:out.rows){row.value=static_cast<double>(revision);row.index=static_cast<std::uint32_t>(revision);}};
    cache.advance(0,true,publish);
    std::thread reader([&]{NativeMenuViewV1 view;do{if(cache.read(&view,sizeof(view),1)==1){++reads;for(const auto& row:view.rows)if(row.value!=static_cast<double>(view.revision)||row.index!=view.revision)bad=true;}}while(!done);});
    for(std::uint64_t n=1;n<=500;++n)cache.advance(n*250,true,publish);done=true;reader.join();
    check(reads>0&&!bad,"concurrent reader never receives mixed publication generations");
}
}
int main(){try{real_model();viewport_and_identity();text_and_numeric();cache_demand_and_bounds();coherent_threads();std::cout<<checks<<" native menu view checks passed\n";return 0;}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
