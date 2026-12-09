#include "../src/trainer/trainer_model.hpp"
#include "../src/trainer/menu_input.hpp"
#include <iostream>
#include <stdexcept>
namespace {unsigned checks{};void check(bool pass,const char* message){++checks;if(!pass)throw std::runtime_error(message);}struct Port:mandy::NativePort{unsigned calls{};bool available(std::string_view)const override{return false;}mandy::Slots call(std::string_view,std::initializer_list<std::uint64_t>)override{++calls;return {};}};}
int main(){try{
    Port p;mandy::Trainer t(p);check(t.rows().size()==7,"seven clean primary sections remain");
    check(t.load_feature_catalogue(R"({"version":1,"build":1794606036,"entries":[{"kind":"weapon","key":"0x1","label":"RPG","category":"Launchers & heavy","source":"synthetic"},{"kind":"weapon","key":"0x2","label":"Rocket Turret Apc","category":"Launchers & heavy","source":"synthetic"},{"kind":"weapon","key":"0x3","label":"Weapon 0x00000003","category":"Other","source":"synthetic"}]})"),"synthetic registered catalogue loads");
    t.set_page("weapons.search");check(t.search_items("rpg").ok&&t.page()=="weapons.search"&&t.rows().size()==1&&t.rows()[0].label=="RPG","RPG search never substitutes a turret or ammunition name");
    check(t.details_selected().ok&&t.page()=="weapons.search"&&!t.details_lines().empty()&&p.calls==0,"Y details are cached and do not navigate or probe a native");
    check(!t.row_description(t.rows()[0]).empty(),"item row has a useful action description");
    check(!t.search_items(std::string(65,'x')).ok,"search is bounded");
    t.set_page("weapons");check(t.search_items("rocket").ok&&t.page()=="weapons","typing preserves the current menu page");
    mandy::MenuTextInput text;text.begin();check(text.keyboard('R',true)&&text.keyboard('R',true),"search consumes ordinary and repeated key events");text.keyboard('R',false);text.keyboard('P',true);text.keyboard('P',false);text.keyboard('G',true);auto value=text.take();check(value.changed&&value.text=="rpg","search deduplicates held key presses");
    text.keyboard(0x0d,true);check(text.take().submitted&&text.active(),"Enter submits search without leaking a menu activation");text.end();check(!text.keyboard('A',true),"ended search returns keyboard routing to menu");
    text.begin();text.keyboard(0x1b,true);check(text.take().cancelled,"Escape cancels text mode");
    std::cout<<checks<<" trainer search checks passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
