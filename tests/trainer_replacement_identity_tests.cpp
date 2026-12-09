// Original invented source rows; no recovered character fixture.
#include "../src/trainer/replacement_composition.hpp"
#include "../src/trainer/appearance_persistence.hpp"
#include <iostream>
#include <stdexcept>
using namespace mandy;
namespace {
unsigned checks{};void check(bool good,const char* message){++checks;if(!good)throw std::runtime_error(message);}
CompositionPart part(std::uint32_t key,std::uint32_t category,CompositionKind kind){
    CompositionPart p{key,1,category,71,kind,true};p.source_provenance=true;p.source_basis=CompositionSource::ExactProvider;p.requested_state=1;p.source_extra=3;return p;
}
void source_policy(){
    CompositionSubject current;current.ped={0x60001,3};current.model=0x6b13b6b43f959856ull;current.persona=0xd058819f;current.process_token=11;
    current.parts={part(10,0x378ad10c,CompositionKind::Identity),part(11,0x864b03ae,CompositionKind::Identity),part(12,300,CompositionKind::Unknown),part(13,400,CompositionKind::Clothing),part(14,500,CompositionKind::BodyDetail)};
    for(auto& p:current.parts)p.source_basis=CompositionSource::ActualActor;
    const auto profile=default_vicki_profile();std::vector<CompositionPart> donor{part(20,0x378ad10c,CompositionKind::Identity),part(21,0x864b03ae,CompositionKind::Identity),part(22,300,CompositionKind::Unknown),part(23,400,CompositionKind::Clothing),part(24,500,CompositionKind::BodyDetail)};
    CompositionPlan plan;std::string why;
    check(plan_replacement_preserving_clothes(current,profile,donor,plan,why),"exact held Vicki source plans without Mandy core identifiers");
    check(!plan.mandy_identity&&plan.replacement_model==profile.model&&plan.replacement_provider.low==profile.expected_descriptor(),"replacement retains its own provider identity and no fake Mandy permission");
    check(plan.rows.size()==5&&plan.rows[0].key==20&&plan.rows[1].key==21&&plan.rows[2].key==22,"face hair and all actual provider identity branches retain their exact source order");
    check(plan.rows[3]==composition_row(current.parts[3])&&plan.rows[4]==composition_row(current.parts[4]),"current clothes and anatomy survive byte-exact rather than NPC outfit substitutions");
    auto with_unknown=current;with_unknown.parts.push_back(part(15,600,CompositionKind::Unknown));with_unknown.parts.back().source_basis=CompositionSource::ActualActor;
    check(plan_replacement_preserving_clothes(with_unknown,profile,donor,plan,why)&&plan.rows.back()==composition_row(with_unknown.parts.back()),"unknown current categories absent from the donor are retained byte-exact");
    auto bad=donor;bad[0].source_provenance=false;check(!plan_replacement_preserving_clothes(current,profile,bad,plan,why),"metadata-only identity cannot become a replacement source");
    bad=donor;bad[1].category=777;check(!plan_replacement_preserving_clothes(current,profile,bad,plan,why),"a provider missing actual hair refuses instead of keeping the old hair silently");
    bad=donor;bad[2].key=13;check(!plan_replacement_preserving_clothes(current,profile,bad,plan,why),"provider identity cannot collide with retained clothing");
    auto other=current;other.persona=0x072b3ff4;check(!plan_replacement_preserving_clothes(other,profile,donor,plan,why),"logical Jason is never an eligible replacement target");
    other=current;other.model=1234;check(!plan_replacement_preserving_clothes(other,profile,donor,plan,why),"unknown physical base models refuse");
    check(plan_replacement_preserving_clothes(current,default_mandy_profile(),donor,plan,why),"same source-backed pipeline accepts the supported Mandy profile too");
    auto invalid=profile;invalid.model_name^=1;check(!plan_replacement_preserving_clothes(current,invalid,donor,plan,why),"arbitrary provider descriptor cannot impersonate a supported character");
    AppearancePersistence persistence({}, {}, {},11,{});
    persistence.replacement_profile(profile.model,profile.expected_descriptor(),donor);
    check(!persistence.matches_selected_core(current),"Vicki profile never calls the old Lucia source a completed replacement");
    CompositionSubject actual=current;actual.parts={donor[0],donor[1],donor[2],current.parts[3],current.parts[4]};
    check(persistence.matches_selected_core(actual),"selected exact donor core qualifies independently of arbitrary current clothes");
    actual.parts[1].state=2;check(!persistence.matches_selected_core(actual),"a stale hair state cannot qualify the selected replacement");
    actual=current;actual.parts={donor[0],donor[1],donor[2],current.parts[3],current.parts[4]};actual.model=profile.model;
    check(persistence.matches_selected_core(actual),"future supported Vicki base-model resolution retains the same actual source-core guard");
}
}
int main(){try{source_policy();std::cout<<checks<<" original replacement identity checks passed\n";return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
