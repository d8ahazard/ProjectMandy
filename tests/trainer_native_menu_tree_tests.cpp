#include "../src/trainer/native_menu_view.hpp"
#include <iostream>
#include <stdexcept>
#include <thread>
namespace {
enum class Kind{Page,Action,Toggle,Number,Info};
struct Row{std::string id,label;Kind kind{};std::string unavailable;double minimum{},maximum{},step{1};bool experimental{};};
struct Model{
    using MenuRow=Row;
    std::map<std::string,std::vector<Row>> pages;
    std::string message{"Ready"};double target{10};
    const auto& menu_pages()const{return pages;}
    std::size_t page_cursor(const std::string&)const{return 0;}
    std::string page_title(const std::string& page)const{return page;}
    const auto& last()const{return message;}
    auto blocked(const Row& row)const{return row.unavailable;}
    std::string suffix(const Row&)const{return "Ready";}
    std::string row_description(const Row&)const{return "Synthetic description";}
    bool toggled(const std::string&)const{return true;}
    double number(const std::string&)const{return target;}
    bool activate_on_enter(const Row& row)const{return row.kind==Kind::Action||row.kind==Kind::Toggle;}
};
unsigned checks{};void check(bool value,const char* why){++checks;if(!value)throw std::runtime_error(why);}
Model fixture(){Model value;value.pages["root"]={{"weapons","Weapons",Kind::Page},{"heal","Heal",Kind::Action},{"target","Target",Kind::Number,{},0,100,1},{"clip","No reload",Kind::Toggle},{"note","Unavailable feature",Kind::Info}};for(unsigned i=0;i<100;++i)value.pages["weapons"].push_back({"weapon."+std::to_string(i),"Item "+std::to_string(i),Kind::Action});return value;}
void windows_and_search(){
    mandy::NativeMenuTree tree;auto model=fixture();check(tree.publish(model,7),"initial all-page snapshot published");check(!tree.publish(model,7),"unchanged epoch does no recurring build");
    mandy::NativeMenuViewV1 out;
    check(tree.read("root",4,0,0,7,nullptr,0,&out,sizeof(out))==1&&out.version==2,"v2 page uses explicit version with existing fixed layout");
    check(out.row_count==5&&out.rows[0].kind==0&&out.rows[1].kind==1&&out.rows[2].kind==3&&out.rows[3].kind==2&&out.rows[4].kind==4,"all row kinds survive");
    check((out.rows[1].flags&256)&&!(out.rows[2].flags&256)&&(out.rows[3].flags&256),"Enter behavior derives shared-model metadata");
    check(!(out.rows[4].flags&mandy::NativeRowAvailable),"information never masquerades as an actionable item");
    check(tree.read("weapons",7,32,50,7,nullptr,0,&out,sizeof(out))==1&&out.total_rows==100&&out.first==32&&out.row_count==32&&out.selected_index==50,"arbitrary virtual window works while writer is idle");
    check(std::string(out.rows[18].id.data())=="weapon.50"&&(out.rows[18].flags&mandy::NativeRowSelected),"stable item identity and highlight survive windowing");
    check(tree.read("weapons",7,0,0,7,"iTeM 9",6,&out,sizeof(out))==1&&out.total_rows==11,"case-insensitive search covers the complete page before windowing");
    check(std::string(out.rows[0].id.data())=="weapon.9"&&std::string(out.rows[1].id.data())=="weapon.90"&&out.rows[1].index==1,"filtering preserves action IDs and contiguous view indexes");
    check(tree.read("weapons",7,0,0,7,"not present",11,&out,sizeof(out))==1&&out.total_rows==0&&out.row_count==0,"empty search is an explicit empty result");
}
void contracts_and_generation(){
    auto model=fixture();mandy::NativeMenuTree tree;mandy::NativeMenuViewV1 out;
    check(tree.read("root",4,0,0,0,nullptr,0,&out,sizeof(out))==0,"unseeded reader unavailable");tree.publish(model,1);
    check(tree.read("root",4,0,0,2,nullptr,0,&out,sizeof(out))==-3,"old actor/catalog authority rejected");
    check(tree.read("missing",7,0,0,0,nullptr,0,&out,sizeof(out))==-4,"missing page allows explicit parent fallback");
    check(tree.read("root",4,0,0,0,nullptr,129,&out,sizeof(out))==-1,"overlong search rejected");
    check(tree.read("root",4,0,0,0,nullptr,0,nullptr,sizeof(out))==-2,"null output rejected");
    check(tree.read("root",4,0,0,0,nullptr,0,reinterpret_cast<void*>(UINTPTR_MAX-4),sizeof(out))==-2,"overflowing output rejected");
    check(tree.read("r\0ot",4,0,0,0,nullptr,0,&out,sizeof(out))==-1,"embedded NUL page rejected");
    model.target=20;check(tree.publish(model,2),"dirty epoch publishes new immutable values");check(tree.read("root",4,0,2,2,nullptr,0,&out,sizeof(out))==1&&out.rows[2].value==20,"new numeric state visible");
    tree.invalidate();check(tree.read("root",4,0,0,0,nullptr,0,&out,sizeof(out))==0&&!tree.publish(model,3),"shutdown releases readers and prevents republishing");
}
void concurrent_readers(){
    mandy::NativeMenuTree tree;auto model=fixture();tree.publish(model,1);std::atomic<bool> stop{},bad{};std::atomic<unsigned> reads{};
    std::thread reader([&]{mandy::NativeMenuViewV1 out;while(!stop){if(tree.read("weapons",7,20,35,0,nullptr,0,&out,sizeof(out))==1){++reads;for(unsigned i=0;i<out.row_count;++i)if(std::string(out.rows[i].id.data())!="weapon."+std::to_string(out.first+i))bad=true;}}});
    for(std::uint64_t epoch=2;epoch<60;++epoch)tree.publish(model,epoch);stop=true;reader.join();check(reads>0&&!bad,"concurrent paused reader gets one complete tree generation");
}
}
int main(){try{windows_and_search();contracts_and_generation();concurrent_readers();std::cout<<checks<<" immutable native tree checks passed\n";return 0;}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
