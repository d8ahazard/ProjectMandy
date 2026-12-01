// Original synthetic tests; no title assets, registry data or game operations.
#include "../src/trainer/mandy_composition.hpp"
#include <iostream>
#include <stdexcept>
using namespace mandy;
namespace {unsigned checks=0;void check(bool okay,const char* text){++checks;if(!okay)throw std::runtime_error(text);}
struct Fixture {
    std::map<std::uint32_t,CompositionPart> registry;
    CompositionSubject current;
    Fixture(){
        namespace p=pm::appearance::mandy_identity;
        for(unsigned i=0;i<p::core.size();++i){const auto& part=p::core[i];const auto context=i<4?0x918bb8a2u:i<6?0xafec3f81u:i<9?0xde172cc1u:i<21?0xd915aeceu:0x8241e9c0u;
            registry.emplace(part.key,CompositionPart{part.key,p::base_state,part.category,context,CompositionKind::Identity,true,p::base_state,i<21?0u:1u,true});}
        auto add=[&](std::uint32_t key,std::uint32_t category,CompositionKind kind,std::uint32_t context=0){CompositionPart part{key,p::base_state,category,context?context:0x1234u,kind,true,p::base_state,0,true};registry[key]=part;current.parts.push_back(part);};
        current.ped={17,9};current.persona=0xd058819f;current.model=0x6b13b6b43f959856ull;current.process_token=987;
        add(0x144e6ee3,0x378ad10c,CompositionKind::Identity);add(0x492eee75,0x3817131d,CompositionKind::Identity);add(0x07d27af3,0x44925bfd,CompositionKind::Identity);add(0xc3705dc9,0x864b03ae,CompositionKind::Identity);
        add(100,0x3f50f104,CompositionKind::Clothing);add(101,0x12345678,CompositionKind::Unknown);add(0xc4a50ff5,0x560bfb65,CompositionKind::BodyDetail,0x3a30a5f3);
    }
    CompositionLookup lookup(){return [this](std::uint32_t key,std::uint32_t state)->std::optional<CompositionPart>{const auto at=registry.find(key);if(at==registry.end()||at->second.state!=state)return {};return at->second;};}
};
void test(){
    Fixture f;MandyAppearancePlan plan;std::string why;
    check(plan_mandy_preserving_clothes(f.current,f.lookup(),plan,why),"actual Lucia can plan fixed Mandy appearance");
    check(plan.rows.size()==35,"all32 Mandy parts coexist with retained garment unknown and body detail");
    check(same_subject(plan.before,f.current),"logical identity model selector entity and process remain unchanged");
    for(const auto key:{100u,101u,0xc4a50ff5u})check(std::any_of(plan.rows.begin(),plan.rows.end(),[&](const auto& row){return row.key==key;}),"all existing noncore rows survive");
    check(std::none_of(plan.rows.begin(),plan.rows.end(),[](const auto& row){return row.key==0xc3705dc9;}),"old hair is replaced through explicit core permission");
    check(valid_mandy_appearance(plan,f.lookup(),why),"independent narrow policy validates generated plan");
    auto recipe=mandy_composition_recipe(plan);check(recipe.mandy_identity&&valid_mandy_composition_plan(recipe,f.lookup()),"explicit Mandy plan carries only narrow fixed32 identity permission");
    check(!valid_composition_plan(recipe),"generic clothing validator remains strict for identity operations");recipe.mandy_identity=false;check(!valid_mandy_composition_plan(recipe,f.lookup()),"Mandy validator cannot be used without explicit operation type");
    auto actual=plan.before;actual.parts.clear();for(const auto& row:plan.rows)actual.parts.push_back(*f.lookup()(row.key,row.state));
    check(mandy_appearance_matches(actual,plan),"full selected recipe must match simultaneous appearance and wardrobe");
    actual.parts.pop_back();check(!mandy_appearance_matches(actual,plan),"partial appearance never qualifies");
    auto bad=plan;bad.rows.erase(std::find_if(bad.rows.begin(),bad.rows.end(),[](const auto& row){return row.key==100;}));check(!valid_mandy_appearance(bad,f.lookup(),why),"Mandy permission cannot remove original clothes");
    bad=plan;for(auto& row:bad.rows)if(row.key==0x5d788b10)row.state=row.selected_state=1;check(!valid_mandy_appearance(bad,f.lookup(),why),"wrong hair colour state refused");
    bad=plan;std::erase_if(bad.rows,[](const auto& row){return row.key==0x5d788b10;});check(!valid_mandy_appearance(bad,f.lookup(),why),"all32 including exact hair colour required");
    bad=plan;bad.rows.back().context=1;check(!valid_mandy_appearance(bad,f.lookup(),why),"unqualified dependency context refused");
    bad=plan;bad.rows.push_back(bad.rows.back());check(!valid_mandy_appearance(bad,f.lookup(),why),"duplicate recipe rows refused");
    bad=plan;bad.before.persona=0x03a885e6;check(!valid_mandy_appearance(bad,f.lookup(),why),"NPC Mandy logical identity cannot masquerade as Lucia player");
    bad=plan;bad.before.model=0xfbf1dae41545b75dull;check(!valid_mandy_appearance(bad,f.lookup(),why),"male physical model cannot use female Mandy policy");
    bad=plan;bad.before.parts.erase(bad.before.parts.begin());check(!valid_mandy_appearance(bad,f.lookup(),why),"unqualified body marker triple refused");
    f.registry[0x5d788b10].registered=false;check(!plan_mandy_preserving_clothes(f.current,f.lookup(),bad,why),"missing current-provider metadata prevents plan");
    check(why.find(std::to_string(0x5d788b10))!=std::string::npos&&why.find("not registered")!=std::string::npos,"failed core predicate names the exact key and registration cause");f.registry[0x5d788b10].registered=true;
    f.registry[100].category=0x864b03ae;f.current.parts[4].category=0x864b03ae;check(!plan_mandy_preserving_clothes(f.current,f.lookup(),bad,why),"positive garment core-category collision is never removed");
}
}
int main(){try{test();std::cout<<checks<<" original Mandy composition checks passed\n";return 0;}catch(const std::exception& error){std::cerr<<"FAIL: "<<error.what()<<'\n';return 1;}}
