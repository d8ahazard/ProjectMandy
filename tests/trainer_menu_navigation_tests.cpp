// Original synthetic page-state tests. No host, game, OS input or native calls.
#include "../src/trainer/trainer_model.hpp"
#include <iostream>
#include <stdexcept>
using namespace mandy;
unsigned checks{};
void check(bool pass,const char* message){++checks;if(!pass)throw std::runtime_error(message);}
struct NoGame:NativePort{unsigned calls{};bool available(std::string_view)const override{return false;}Slots call(std::string_view,std::initializer_list<std::uint64_t>)override{++calls;throw std::runtime_error("Unexpected game call");}};
std::string catalogue(std::initializer_list<unsigned> keys){
    std::string text=R"({"version":1,"build":1794606036,"entries":[)";bool first=true;
    for(const auto key:keys){if(!first)text+=',';first=false;text+="{\"kind\":\"weapon\",\"key\":\"0x"+std::to_string(key)+"\",\"label\":\"Authored weapon "+std::to_string(key)+"\",\"category\":\"Pistols\",\"source\":\"synthetic\"}";}
    return text+"]}";
}
void state_tests(){
    MenuNavigation nav;nav.reconcile({"a","b","c"});nav.current().cursor=2;nav.current().selected="c";nav.current().first_visible=1;
    check(nav.open("child")&&nav.depth()==1,"Opening child pushes its parent's actual state");nav.reconcile({"x","y"});check(nav.back(),"Back pops one page");
    check(nav.current().page=="root"&&nav.current().selected=="c"&&nav.current().cursor==2&&nav.current().first_visible==1,"Parent action/cursor/real viewport restore together");
    nav.reconcile({"c","a","b"});check(nav.current().cursor==0&&nav.current().first_visible==0,"Stable action wins after reordered rows and viewport remains valid");
    nav.reconcile({"a"});check(nav.current().cursor==0&&nav.current().selected=="a","Missing action clamps to a valid row");nav.reconcile({});check(nav.current().selected.empty()&&nav.current().cursor==0,"Empty pages have a safe empty selection");
    check(!nav.route({MenuNavigation::Frame{"wrong-root"}})&&!nav.route({MenuNavigation::Frame{"root"},MenuNavigation::Frame{"root"}}),"Invalid/cyclic direct routes do not replace navigation");
    nav.route({MenuNavigation::Frame{"root"}});for(unsigned i=0;i<MenuNavigation::max_depth;++i)check(nav.open("child"+std::to_string(i)),"Finite stack level accepted");check(!nav.open("overflow"),"Stack overflow is rejected without losing its parent");
}
void trainer_tests(){
    NoGame native;Trainer trainer(native);trainer.show(true);check(trainer.rows().size()==8,"Eight primary sections including Character behavior");
    check(trainer.select("behavior")&&trainer.activate("behavior").ok&&trainer.activate("behavior.fun").ok,"Presets open from Character behavior");
    check(trainer.breadcrumb_pages()==std::vector<std::string>{"root","behavior","behavior.fun"},"Behavior route owns the presets page");
    trainer.back();trainer.back();
    check(trainer.page()=="root"&&trainer.rows()[trainer.cursor()].id=="behavior","Return to Character behavior");
    check(trainer.select("weapons")&&trainer.activate("weapons").ok,"Root weapon section opens");check(trainer.select("armor")&&trainer.activate("armor").ok,"Body armor is a child page");
    trainer.select("armor.more");trainer.set_menu_viewport(1);check(trainer.activate("armor.more").ok,"Advanced armor opens one more level");
    check(trainer.breadcrumb_pages()==std::vector<std::string>{"root","weapons","armor","armor.more"}&&trainer.navigation_frames().back().page==trainer.page(),"Demand-read breadcrumbs reflect the actual shared stack");
    check(trainer.page_title("weapons")=="Weapons & Armor"&&trainer.page()=="armor.more","Reading an ancestor title cannot navigate the live model");
    trainer.back();check(trainer.page()=="armor"&&trainer.rows()[trainer.cursor()].id=="armor.more"&&trainer.navigation().current().first_visible==1,"Back restores selected parent action and supplied viewport");
    trainer.back();check(trainer.page()=="weapons"&&trainer.rows()[trainer.cursor()].id=="armor","Back restores body armor selection on Weapons");
    trainer.back();check(trainer.page()=="root"&&trainer.rows()[trainer.cursor()].id=="weapons","Root remembers which section was opened");
    trainer.activate("vehicle");trainer.activate("vehicle.controls");trainer.set_page("teleport.casino");
    check(trainer.navigation().depth()==3,"Direct automation creates a logical route through Advanced instead of unrelated history");trainer.back();check(trainer.page()=="teleport.advanced"&&trainer.rows()[trainer.cursor()].id=="teleport.casino","Direct casino route returns to Advanced");trainer.back();check(trainer.page()=="teleport"&&trainer.rows()[trainer.cursor()].id=="teleport.advanced","Advanced route returns to Teleport");trainer.back();check(trainer.page()=="root"&&trainer.rows()[trainer.cursor()].id=="teleport","Direct route returns to the correct root section");
    check(trainer.set_page("inspection"),"Direct inspection route exists");trainer.back();check(trainer.page()=="saves"&&trainer.rows()[trainer.cursor()].id=="save.review","Inspection has a logical Save tools parent");
    trainer.set_page("progress");trainer.activate("progress.review");trainer.back();check(trainer.page()=="progress"&&trainer.rows()[trainer.cursor()].id=="progress.review","Interactive inspection remembers its actual Progress parent");
    const auto depth=trainer.navigation().depth();const auto page=trainer.page();trainer.details_selected();check(trainer.navigation().depth()==depth&&trainer.page()==page,"Details side panel does not add a page");
    trainer.show(false);check(!trainer.open()&&trainer.navigation().depth()==depth,"F4 closes the whole trainer without popping a child");trainer.show(true);check(trainer.page()==page,"Reopening retains the chosen page");
    check(trainer.load_feature_catalogue(catalogue({1,2,3})),"Authored feature catalogue accepted");trainer.set_page("weapons.catalog.0");const std::string chosen="weapons.select.0x0000000000000002:0x00000000";check(trainer.select(chosen),"Select stable catalogue action");
    check(trainer.load_feature_catalogue(catalogue({3,1,4,2}))&&trainer.rows()[trainer.cursor()].id==chosen&&trainer.cursor()==1,"Alphabetical category rebuild restores the stable action after source reordering");
    check(trainer.load_feature_catalogue(catalogue({3,1,4}))&&trainer.cursor()==1&&trainer.rows()[trainer.cursor()].label=="Authored weapon 3","Removed selection retains the nearest valid alphabetical row");
    check(trainer.load_feature_catalogue(catalogue({}))&&trainer.page()=="weapons"&&!trainer.set_page("weapons.catalog.0"),"Removed category falls back to its parent, leaving no stale page");
    trainer.back();check(trainer.page()=="root"&&trainer.rows()[trainer.cursor()].id=="weapons","Category fallback retains correct root ancestry");check(native.calls==0,"Navigation invokes no game natives");
}
void imported_page_tests(){
    NoGame native;Trainer trainer(native,{},{});
    check(trainer.set_page("teleport.bookmarks")&&trainer.rows().size()==9,"all nine saved-place slots are directly browsable");
    check(trainer.set_page("teleport.bookmark.7")&&trainer.page_title()=="Saved place 7","saved-place page has a readable title");
    trainer.back();check(trainer.page()=="teleport.bookmarks","saved-place Back returns to its list");trainer.back();check(trainer.page()=="teleport","saved-place list Back returns to Teleport");
    check(trainer.set_page("vehicle.controls.doors")&&trainer.rows().size()==5,"vehicle door controls share one concise submenu");
    trainer.back();check(trainer.page()=="vehicle.controls","vehicle child retains actual parent");
    check(trainer.set_page("vehicle.controls.lights")&&trainer.rows().size()==9,"vehicle lighting controls have direct actions");
    check(trainer.set_page("world.controls.population")&&trainer.rows().size()==9,"population keeps area controls, police spawning moved to Police behavior");
    check(!trainer.toggled("world.controls.traffic.enabled")&&!trainer.toggled("world.controls.peds.enabled"),"population overrides default off");
    check(native.calls==0,"imported menu browsing constructs no assets or calls game natives");
}
int main(){try{state_tests();trainer_tests();imported_page_tests();std::cout<<checks<<" shared navigation checks passed\n";return 0;}catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<'\n';return 1;}}
