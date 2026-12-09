#include "../src/trainer/clothing_leaf_port.hpp"
#include "../src/trainer/player_wardrobe.hpp"
#include "../src/appearance/clothing_leaf_native.hpp"
#include <iostream>
#include <stdexcept>
using namespace mandy;
unsigned checks{};void check(bool ok,const char* why){++checks;if(!ok)throw std::runtime_error(why);}
int main(){try{
 CompositionSubject selected{{1,2},3,4,5,6,{{10,11,12,0,CompositionKind::Identity,true},{20,21,22,0,CompositionKind::Clothing,true}}};
 auto exact=selected;for(auto& p:exact.parts){p.requested_state=p.state+100;p.context=123;p.source_extra=0x55aa0001;p.source_provenance=true;p.source_basis=CompositionSource::ActualActor;}std::reverse(exact.parts.begin(),exact.parts.end());
 const auto before=sourced_leaf_before(selected,exact);check(before.has_value(),"exact matching source capture is retained independently of coarse selected view");
 check(before->parts[0].key==20&&before->parts[0].requested_state==121&&before->parts[0].context==123&&before->parts[0].source_extra==0x55aa0001,"source order/requested state/context/opaque tail survive byte-exact recovery intent");
 check(!sourced_leaf_before(selected,selected),"metadata-only context zero cannot gain recovery authority");
 auto changed=exact;changed.parts[0].state=999;check(!sourced_leaf_before(selected,changed),"changed selected state refuses before native acquire");changed=exact;changed.ped.hi=7;check(!sourced_leaf_before(selected,changed),"actor handoff refuses source reuse");
 changed=exact;changed.parts[0].source_basis=CompositionSource::ExactProvider;check(!sourced_leaf_before(selected,changed),"provider data cannot replace actual actor source capture");
 auto owned=exact;owned.persona=0xd058819f;for(auto& p:owned.parts){p.registered=false;p.owned_definition_observed=true;}
 check(sourced_leaf_before(owned,owned).has_value(),"actual owned Source24 baseline survives global registry eviction without inventing registration");
 changed=owned;changed.parts[0].owned_definition_observed=false;check(!sourced_leaf_before(owned,changed),"unregistered row without owned witness remains refused");
 const auto fallback=capture_player_wardrobe([](){return std::optional<CompositionSubject>{};},[]{return std::optional<CompositionSubject>{};},[&](){return std::optional{owned};});
 check(fallback&&!fallback->parts[0].registered&&fallback->parts[0].source_provenance,"logical Lucia fallback retains nonresident status and actual source proof");
 changed=owned;changed.persona=0x072b3ff4;check(!capture_player_wardrobe([](){return std::optional<CompositionSubject>{};},{},[&](){return std::optional{changed};}),"male/cross-player fallback cannot bypass canonical Jason policy");
 namespace leaf=pm::appearance::leaf;namespace composition=pm::appearance::composition;
 std::array<leaf::Part,2> keys{{{1,2,3,0},{4,5,6,0}}},parts{};
 std::array<composition::OwnedPartObservation,2> witness{{{{4,7,5,6,8,1},0,0},{{1,7,2,3,8,1},1,1}}};
 check(leaf::owned_baseline_metadata(keys,witness,parts)&&parts[0].kind==1&&parts[1].kind==0,"native baseline matches full key/state/category by identity despite source order and nonresidency");
 witness[0].catalogue_status=2;check(!leaf::owned_baseline_metadata(keys,witness,parts),"resident state/category conflict cannot become owned baseline authority");witness[0].catalogue_status=0;
 witness[0].source.selected_state=99;check(!leaf::owned_baseline_metadata(keys,witness,parts),"wrong owned selected state refuses");witness[0].source.selected_state=5;
 witness[0]=witness[1];check(!leaf::owned_baseline_metadata(keys,witness,parts),"duplicate/absent owned key cannot match a baseline");
 std::cout<<checks<<" source-bound leaf baseline checks passed\n";return 0;
}catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}}
