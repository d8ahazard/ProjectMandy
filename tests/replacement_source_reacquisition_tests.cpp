// SPDX-License-Identifier: GPL-3.0-or-later
// Synthetic parts only; no recovered appearance rows.
#include "../src/trainer/replacement_source_reacquisition.hpp"
#include <iostream>
#include <stdexcept>
using namespace mandy;
namespace {
unsigned checks{};void check(bool v,const char*s){++checks;if(!v)throw std::runtime_error(s);}
struct Assets:CompositionAssets {
 bool holding{},release_ok{true},throw_begin{};unsigned begins{},polls{},releases{};CompositionAssetState state{CompositionAssetState::Pending};
 CompositionAssetState begin(const CompositionPlan& p,std::uint64_t)override{++begins;check(p.replacement_model==default_mandy_profile().model&&p.replacement_provider.low==default_mandy_profile().expected_descriptor(),"reacquire exact verified outgoing profile only");holding=true;if(throw_begin)throw std::runtime_error("synthetic uncertain acquisition");return state;}
 CompositionAssetState poll(std::uint64_t)override{++polls;return state;}
 bool release(std::uint64_t)override{++releases;if(release_ok)holding=false;return release_ok;}
 bool held()const override{return holding;}
};
CompositionSubject subject(){
 CompositionSubject s{{1,2},0xd058819f,7,0x6b13b6b43f959856ull,100,{}};
 for(unsigned i=1;i<=4;++i){CompositionPart p{i,10+i,i==1?0x378ad10cu:i==2?0x864b03aeu:i==3?900u:901u,100+i,i==4?CompositionKind::Clothing:CompositionKind::Identity,i==4};p.requested_state=20+i;p.source_extra=0x100;p.source_provenance=true;p.source_basis=CompositionSource::ActualActor;p.owned_definition_observed=true;s.parts.push_back(p);}return s;
}
std::vector<CompositionPart> provider(const CompositionSubject&s){auto p=s.parts;for(auto&x:p){x.registered=true;x.source_basis=CompositionSource::ExactProvider;}return p;}
CompositionSubject strict(const CompositionSubject&s){auto out=s;for(auto&p:out.parts)p.registered=true;return out;}
}
int main(){try{
 const auto selected=default_mandy_profile();
 {Assets a;auto original=subject();auto source=provider(original);auto owned=original;
  owned.parts[1].source_extra=0x12120001;
  auto exact=verified_salon_source(original,owned);
  check(exact&&*exact==composition_row(owned.parts[1]),"undo recaptures native source even when selection did not change");
  ReplacementSourceReacquisition r(a,[&]{return owned;},[]{return std::optional<CompositionSubject>{};});
  check(r.begin(selected,source,0,exact),"undo does not block switching");
  auto bad=owned;bad.parts[1].key++;
  check(!verified_salon_source(original,bad),"different haircut refused");
  bad=owned;bad.parts[1].state++;
  check(!verified_salon_source(original,bad),"different variant refused");
  bad=owned;bad.parts[1].source_basis=CompositionSource::ExactProvider;
  check(!verified_salon_source(original,bad),"provider cannot stand in for actual actor");
  bad=owned;bad.parts.push_back(owned.parts[1]);
  check(!verified_salon_source(original,bad),"duplicate hair refused");
  bad=owned;bad.persona=0x072b3ff4u;
  check(!verified_salon_source(original,bad)&&!verified_salon_source(bad,bad),"Jason cannot replace Lucia's confirmed row");
 }
 {Assets a;auto owned=subject();auto source=provider(owned);
  auto retained=owned.parts.back();retained.key=99;retained.category=88;
  retained.kind=CompositionKind::Unknown;retained.registered=false;owned.parts.push_back(retained);
  ReplacementSourceReacquisition r(a,[&]{return owned;},[]{return std::optional<CompositionSubject>{};});
  check(r.begin(selected,source,0),"retained unknown category can bind the outgoing source");
  check(r.stage_switch(1)==CompositionAssetState::Pending&&!r.staged_subject(),"wait for outgoing task");
  a.state=CompositionAssetState::Ready;
  check(r.stage_switch(2)==CompositionAssetState::Ready&&r.staged_subject()&&!r.ready_subject()&&a.held(),"stage incoming without treating outgoing as registered");
  const auto fresh=strict(owned);
  check(same_exact_source_snapshot(*r.staged_subject(),fresh),"same actor and full rows survive change of registration");
  auto changed=fresh;changed.parts.back().source_extra^=1;
  check(!same_exact_source_snapshot(*r.staged_subject(),changed),"changed source flags refuse the handoff");
  check(r.release(3)&&!r.staged_subject()&&!r.ready_subject(),"release clears both forms of evidence");}
 {Assets a;auto owned=subject();auto source=provider(owned);
  ReplacementSourceReacquisition r(a,[&]{return owned;},[]{return std::optional<CompositionSubject>{};});
  check(r.begin(selected,source,0),"bind current generation");a.state=CompositionAssetState::Ready;
  ++owned.ped.hi;
  check(r.stage_switch(1)==CompositionAssetState::Refused&&!r.staged_subject()&&r.release(2),"no incoming request after player handle changes");}

 {Assets a;auto owned=subject(),registered=strict(owned);const auto source=provider(owned);ReplacementSourceReacquisition r(a,[&]{return owned;},[&]{return registered;});
 check(r.begin(selected,source,0)&&a.begins==1&&r.held(),"actor-owned nonresident rows bind one provider request without registration authority");check(r.missing_keys()==std::vector<std::uint32_t>({1,2,3}),"missing exact keys retained for diagnostics");check(r.advance(10)==CompositionAssetState::Pending&&!r.ready_subject(),"pending source does not publish mutation-ready appearance");a.state=CompositionAssetState::Ready;check(r.advance(11)==CompositionAssetState::Ready&&r.ready_subject()&&same_exact_source_snapshot(*r.ready_subject(),owned),"only full strict registered recapture authorizes next preflight");check(r.held()&&a.releases==0,"outgoing lease remains held through incoming work");a.release_ok=false;check(!r.release(12)&&r.held()&&a.begins==1,"failed cleanup retains lease and cannot replay acquisition");a.release_ok=true;check(r.release(13)&&!r.held(),"explicit cleanup acknowledgement releases previous provider");}
 {Assets a;auto owned=subject();const auto source=provider(owned);ReplacementSourceReacquisition r(a,[&]{return owned;},[]{return std::optional<CompositionSubject>{};});r.begin(selected,source,0);a.state=CompositionAssetState::Ready;check(r.advance(1)==CompositionAssetState::Refused&&!r.ready_subject()&&r.held(),"ready provider never substitutes for missing strict registration");check(r.message().find("0x1,0x2,0x3")!=std::string::npos,"exact unresolved keys included instead of generic loading failure");}
 {Assets a;auto owned=subject(),registered=strict(owned);const auto source=provider(owned);ReplacementSourceReacquisition r(a,[&]{return owned;},[&]{return registered;});r.begin(selected,source,0);owned.parts[0].source_extra^=1;check(r.advance(1)==CompositionAssetState::Refused&&a.polls==0,"changed sixth Source24 DWORD invalidates binding before provider poll");}
 {Assets a;auto owned=subject(),registered=strict(owned);const auto source=provider(owned);ReplacementSourceReacquisition r(a,[&]{return owned;},[&]{return registered;});r.begin(selected,source,0);registered.parts[1].requested_state++;a.state=CompositionAssetState::Ready;check(r.advance(1)==CompositionAssetState::Refused&&!r.ready_subject(),"changed requested state cannot pass strict recapture equality");}
 {Assets a;auto owned=subject();auto source=provider(owned);source[0].key=999;ReplacementSourceReacquisition r(a,[&]{return owned;},[]{return std::optional<CompositionSubject>{};});check(!r.begin(selected,source,0)&&a.begins==0,"unmatched previous replacement core cannot acquire a guessed provider");}
 {Assets a;auto owned=subject();auto source=provider(owned);source[0].source_basis=CompositionSource::Metadata;ReplacementSourceReacquisition r(a,[&]{return owned;},[]{return std::optional<CompositionSubject>{};});check(!r.begin(selected,source,0)&&a.begins==0,"metadata-only provider is not previous genuine source authority");}
 {Assets a;auto owned=subject();const auto source=provider(owned);owned.parts[0].owned_definition_observed=false;ReplacementSourceReacquisition r(a,[&]{return owned;},[]{return std::optional<CompositionSubject>{};});check(!r.begin(selected,source,0)&&a.begins==0,"unobserved actual actor source cannot bind a source request");}
 {Assets a;auto owned=subject();const auto source=provider(owned);ReplacementSourceReacquisition r(a,[&]{return owned;},[]{return std::optional<CompositionSubject>{};});r.begin(selected,source,0);check(r.advance(60000)==CompositionAssetState::Refused&&r.held()&&a.polls==0,"bounded readiness timeout retains source cleanup ownership without another poll/request");}
 {Assets a;a.throw_begin=true;auto owned=subject();const auto source=provider(owned);ReplacementSourceReacquisition r(a,[&]{return owned;},[]{return std::optional<CompositionSubject>{};});check(r.begin(selected,source,0)&&r.held()&&r.advance(1)==CompositionAssetState::Uncertain&&!r.begin(selected,source,2)&&a.begins==1,"unknown initial acquisition stays owned and cannot replay");}

 {Assets a;auto owned=subject();const auto source=provider(owned);std::string detail="Synthetic source Task waiting";std::uint32_t status=0;
 ReplacementSourceReacquisition r(a,[&]{return owned;},[]{return std::optional<CompositionSubject>{};},[&]{return ReplacementSourceProviderDiagnostic{detail,status,a.holding,true};});
 r.begin(selected,source,0);check(r.message().find(detail)!=std::string::npos,"initial source diagnostic is reported without claiming readiness");
 detail="Synthetic native Task still pending";r.advance(1);check(r.message().find(detail)!=std::string::npos&&std::string(r.provider_state())=="pending","pending polling updates the actual provider diagnostic");
 detail="Synthetic source Task ended: native completion deadline";status=7;a.state=CompositionAssetState::Refused;r.advance(2);
 check(r.message().find(detail)!=std::string::npos&&r.provider_diagnostic().native_task_status==7&&std::string(r.provider_state())=="refused","provider refusal preserves exact task diagnostic and raw status");
 const auto terminal=r.message();a.holding=true;r.release(3);detail="Released source has no authority";check(r.message()==terminal&&r.provider_diagnostic().message.find("completion deadline")!=std::string::npos&&r.provider_diagnostic().held&&!r.held(),"cleanup cannot erase terminal evidence or confuse last observed held with current ownership");}
 {Assets a;auto owned=subject();const auto source=provider(owned);ReplacementSourceReacquisition r(a,[&]{return owned;},[]{return std::optional<CompositionSubject>{};},[]{return ReplacementSourceProviderDiagnostic{"Synthetic uncertain task lease",4,true,true};});r.begin(selected,source,0);a.state=CompositionAssetState::Uncertain;check(r.advance(1)==CompositionAssetState::Uncertain&&r.message().find("Synthetic uncertain task lease")!=std::string::npos&&!r.begin(selected,source,2)&&a.begins==1,"uncertain provider reason survives and never permits acquisition replay");}
 {Assets a;auto owned=subject();const auto source=provider(owned);
  ReplacementSourceReacquisition r(a,[&]{return owned;},[&]{return strict(owned);});
  owned.parts[1].key=501;
  auto hair=composition_row(owned.parts[1]);
  check(!r.begin(selected,source,1),"unconfirmed cut cannot qualify outgoing appearance");
  ++owned.parts[1].state;
  check(!r.begin(selected,source,2,hair),"stale salon state refused");
  --owned.parts[1].state;++owned.parts[0].key;
  check(!r.begin(selected,source,3,hair),"confirmed cut does not authorize another head");
  --owned.parts[0].key;
  check(r.begin(selected,source,4,hair)&&a.begins==1,"exact confirmed hair retains original provider");
  check(r.release(5),"release confirmed salon fixture");
 }
 std::cout<<checks<<" replacement source reacquisition checks passed\n";return 0;
}catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}}
