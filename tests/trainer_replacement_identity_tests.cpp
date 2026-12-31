// Original invented source rows; no recovered character fixture.
#include "../src/trainer/replacement_composition.hpp"
#include "../src/trainer/appearance_persistence.hpp"
#include "../src/trainer/outfit_presets.hpp"
#include <iostream>
#include <stdexcept>
using namespace mandy;
namespace {
unsigned checks{};void check(bool good,const char* message){++checks;if(!good)throw std::runtime_error(message);}
CompositionPart part(std::uint32_t key,std::uint32_t category,CompositionKind kind){
    CompositionPart p{key,1,category,71,kind,true};p.source_provenance=true;p.source_basis=CompositionSource::ExactProvider;p.requested_state=1;p.source_extra=3;return p;
}
void source_policy(){
    {
        std::vector<CompositionPart> worn;
        for(const auto& piece:kColossusPieces){
            auto item=part(piece.key,99,CompositionKind::Clothing);item.state=piece.state;worn.push_back(item);
        }
        check(wearing_colossus(worn),"all seven pieces required for staged transfer");
        const auto light=find_outfit_preset("colossus_light");
        check(light&&!wearing_colossus(worn,*light),"light version cannot claim an existing cape or cowl");
        auto light_parts=worn;light_parts.erase(light_parts.begin()+4);light_parts.erase(light_parts.begin()+1);
        check(wearing_colossus(light_parts,*light)&&!wearing_colossus(light_parts),"only the explicit five-piece variant can stage without cape and cowl");
        ++worn[2].state;check(!wearing_colossus(worn),"custom state is not the preset");--worn[2].state;
        worn.push_back(worn.front());check(!wearing_colossus(worn),"duplicate cannot establish a complete costume");
        worn.pop_back();worn.pop_back();check(!wearing_colossus(worn),"partial preset cannot trigger automatic dressing");
    }
    CompositionSubject current;current.ped={0x60001,3};current.model=0x6b13b6b43f959856ull;current.persona=0xd058819f;current.process_token=11;
    current.parts={part(10,0x378ad10c,CompositionKind::Identity),part(11,0x864b03ae,CompositionKind::Identity),part(12,300,CompositionKind::Unknown),part(13,400,CompositionKind::Clothing),part(14,500,CompositionKind::BodyDetail)};
    for(auto& p:current.parts)p.source_basis=CompositionSource::ActualActor;
    const auto profile=default_vicki_profile();std::vector<CompositionPart> donor{part(20,0x378ad10c,CompositionKind::Identity),part(21,0x864b03ae,CompositionKind::Identity),part(22,300,CompositionKind::Unknown),part(23,400,CompositionKind::Clothing),part(24,500,CompositionKind::BodyDetail)};
    {
        auto cut=composition_row(current.parts[1]);cut.extra=0x12340001;
        const auto kind=[](auto){return 1;};
        std::vector<CompositionRow> live{cut};
        const auto outgoing=[&](const CompositionRow& row){
            return pm::appearance::replacement_identity::outgoing_salon_hair(row,std::span<const CompositionRow>(live),kind);
        };
        check(outgoing(live.front()),"native salon tail accepted on outgoing actor");
        check(!outgoing(cut),"identical provider copy is not outgoing");
        live.front().category=0x378ad10c;check(!outgoing(live.front()),"cannot borrow exception for head");
        live.front()=cut;live.front().extra|=2;check(!outgoing(live.front()),"invalid primary hair flag");
        live.front()=cut;live.front().extra|=0x200;check(!outgoing(live.front()),"invalid secondary hair flag");
        live.front()=cut;live.push_back(cut);check(!outgoing(live.front()),"ambiguous actor hair");
    }
    {
        auto garment=composition_row(current.parts[3]);garment.extra=0x12340001;
        const auto kind=[](auto category){return category==400?2:1;};
        std::vector<CompositionRow> live{garment};
        auto retained=[&](const CompositionRow& row){return pm::appearance::replacement_identity::retained_clothing(row,std::span<const CompositionRow>(live),kind);};
        check(retained(garment),"exact captured clothing tail allowed");
        auto modified=garment;modified.extra^=0x10000;
        check(!retained(modified),"caller cannot substitute a different tail");
        modified=garment;modified.context++;
        check(!retained(modified),"changed context cannot inherit opaque bytes");
        live.push_back(garment);check(!retained(garment),"duplicate source rejected");
        live.resize(1);live[0].category=300;check(!retained(live[0]),"identity cannot borrow clothing exception");
        live[0]=garment;live[0].extra|=2;check(!retained(live[0]),"invalid constructor flag rejected");
        live[0]=garment;live[0].extra|=0x200;check(!retained(live[0]),"invalid secondary flag rejected");
    }
    CompositionPlan plan;std::string why;
    {
        auto incoming=donor;
        incoming.push_back(part(91,901,CompositionKind::Unknown)); // donor decoration
        incoming.push_back(part(92,902,CompositionKind::Unknown)); // shared with original
        incoming.push_back(part(93,0x8cbffd53,CompositionKind::Identity));
        auto original=current;original.parts.push_back(incoming[6]);
        ReplacementDetails details;
        remember_details(details,original,incoming);
        auto worn=current;
        worn.parts={incoming[0],incoming[1],incoming[2],incoming[5],incoming[6],incoming[7],
                    current.parts[3],current.parts[4],part(94,904,CompositionKind::Unknown)};
        remember_details(details,worn,incoming);
        auto has=[&](unsigned key){return std::any_of(plan.rows.begin(),plan.rows.end(),[&](const auto& row){return row.key==key;});};
        check(plan_replacement_preserving_clothes(worn,default_lucia_profile(),donor,plan,why,&details)&&
              valid_replacement_recipe(plan,donor,&details),"both stages verify outgoing details");
        check(!has(91)&&!has(93)&&has(92)&&has(94)&&has(13)&&has(14),"drop donor-only decoration and makeup, keep original extras, garments and body detail");
        check(!valid_replacement_recipe(plan,donor),"no deletion authority without exact previous provider");
        worn.parts[0].key=9010;
        check(plan_replacement_preserving_clothes(worn,default_lucia_profile(),donor,plan,why,&details)&&has(91),"other core cannot borrow removal authority");
    }
    auto stock=default_lucia_profile();
    auto swapped=current;swapped.model=profile.model;
    check(plan_replacement_preserving_clothes(swapped,stock,donor,plan,why)&&plan.replacement_model==current.model&&plan.rows[3]==composition_row(current.parts[3]),"restore Lucia with current clothes from Vicki");
    check(valid_replacement_recipe(plan,donor),"second validator accepts stock head, hair and retained clothes");
    auto altered_recipe=plan;altered_recipe.replacement_provider.low=profile.expected_descriptor();
    check(!valid_replacement_recipe(altered_recipe,donor),"second validator rejects a substituted provider");
    altered_recipe=plan;altered_recipe.rows.pop_back();
    check(!valid_replacement_recipe(altered_recipe,donor),"second validator rejects missing protected components");
    swapped.persona=0x072b3ff4;
    check(!plan_replacement_preserving_clothes(swapped,stock,donor,plan,why),"never substitute Lucia on Jason");
    stock.outfit=profile.outfit;
    check(!stock.valid()&&!plan_replacement_preserving_clothes(current,stock,donor,plan,why),"stock provider cannot be overridden");
    check(!resolve_replacement_profile("","lucia",1794606036),"no Lucia startup redirect");
    check(plan_replacement_preserving_clothes(current,profile,donor,plan,why),"exact held Vicki source plans without Mandy core identifiers");
    check(valid_replacement_recipe(plan,donor),"Vicki retains strict validation");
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
    check(persistence.wardrobe_identity(actual),"registered Vicki core qualifies clothing without old story markers");
    auto story=current;story.parts.clear();
    for(auto key:{0xda41b1aeu,0x806b7d17u,0x2d338191u}){
        auto row=part(key,71,CompositionKind::Identity);row.state=0x44e21c90;story.parts.push_back(row);
    }
    check(persistence.wardrobe_identity(story)&&!persistence.matches_selected_core(story),"a fresh story outfit allows Clear without adopting it as the selected replacement");
    story.parts[0].registered=false;check(!persistence.wardrobe_identity(story),"unqualified marker cannot authorize Clear");
    story.parts[0].registered=true;story.persona=0x072b3ff4;check(!persistence.wardrobe_identity(story),"unrelated role cannot use female wardrobe authority");
    actual.parts[1].state=2;check(!persistence.wardrobe_identity(actual)&&!persistence.matches_selected_core(actual),"a stale hair state cannot qualify the selected replacement");
    actual=current;actual.parts={donor[0],donor[1],donor[2],current.parts[3],current.parts[4]};actual.model=profile.model;
    persistence.timeout(6000);check(persistence.suspended()&&!persistence.held(),"timeout suspends automatic retries without inventing ownership");
    check(persistence.matches_selected_core(actual),"future supported Vicki base-model resolution retains the same actual source-core guard");
}
}
int main(){try{source_policy();std::cout<<checks<<" original replacement identity checks passed\n";return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
