// SPDX-License-Identifier: GPL-3.0-or-later
// Reacquire only an already verified replacement's genuine provider. Actor-
// owned observation binds the request; it never becomes registration authority.
#pragma once
#include "replacement_composition.hpp"
#include <functional>
#include <iomanip>
#include <sstream>
namespace mandy {
inline bool same_exact_source_snapshot(const CompositionSubject&a,const CompositionSubject&b){
 if(!same_subject(a,b)||a.parts.empty()||a.parts.size()!=b.parts.size())return false;
 for(std::size_t i=0;i<a.parts.size();++i)if(composition_row(a.parts[i])!=composition_row(b.parts[i])||a.parts[i].kind!=b.parts[i].kind)return false;
 return true;
}
// Both Enter and Back can install a new actor-owned leaf. The displayed
// selection is insufficient to identify its context and constructor bytes.
inline std::optional<CompositionRow> verified_salon_source(const CompositionSubject& verified,const CompositionSubject& owned){
 if(verified.persona!=0xd058819f||!same_subject(verified,owned))return {};
 const auto only_hair=[](const CompositionSubject& subject)->const CompositionPart*{
  const CompositionPart* hair=nullptr;
  for(const auto& part:subject.parts)if(part.category==0x864b03ae){
   if(hair||part.kind!=CompositionKind::Identity||!part.key||!part.state)return nullptr;
   hair=&part;
  }
  return hair;
 };
 const auto* selected=only_hair(verified);
 const auto* actual=only_hair(owned);
 if(!selected||!actual||actual->key!=selected->key||actual->state!=selected->state||
    !actual->source_provenance||!actual->owned_definition_observed||actual->source_basis!=CompositionSource::ActualActor)return {};
 return composition_row(*actual);
}
struct ReplacementSourceProviderDiagnostic {std::string message;std::uint32_t native_task_status{};bool held{},task_present{};};
class ReplacementSourceReacquisition {
public:
 using Capture=std::function<std::optional<CompositionSubject>()>;
 using Diagnostic=std::function<ReplacementSourceProviderDiagnostic()>;
 ReplacementSourceReacquisition(CompositionAssets& assets,Capture owned,Capture strict,Diagnostic diagnostic={}):assets_(assets),owned_(std::move(owned)),strict_(std::move(strict)),diagnostic_(std::move(diagnostic)){}
 bool begin(const ReplacementProfile& selected,std::span<const CompositionPart> verified_source,std::uint64_t now,std::optional<CompositionRow> confirmed_hair={}){
  if(assets_.held()||state_==CompositionAssetState::Uncertain)return false;before_.reset();ready_.reset();staged_.reset();missing_.clear();provider_diagnostic_={};last_provider_state_=state_=CompositionAssetState::Refused;
  if(!selected.valid()||!pm::appearance::replacement_identity::supported(selected.model,selected.expected_descriptor())||verified_source.empty()||verified_source.size()>128||now>UINT64_MAX-60000)return fail("No exact previously verified replacement provider is available");
  const auto before=capture(owned_);
  if(!before||before->persona!=0xd058819f||!pm::appearance::replacement_identity::player_model(before->model)||before->parts.empty()||before->parts.size()>128)return fail("Current actor-owned replacement snapshot is unavailable");
  std::vector<CompositionRow> actual,provider;std::map<std::uint32_t,unsigned> categories;std::set<std::uint32_t> keys;
  for(const auto& part:before->parts){if(!part.key||!part.state||!part.category||!part.source_provenance||part.source_basis!=CompositionSource::ActualActor||!part.owned_definition_observed||!keys.insert(part.key).second)return fail("Outgoing actor source ownership is not exact");actual.push_back(composition_row(part));categories[part.category]=static_cast<unsigned>(part.kind);if(!part.registered)missing_.push_back(part.key);}
  for(const auto& part:verified_source){if(!part.registered||!part.source_provenance||part.source_basis!=CompositionSource::ExactProvider)return fail("Previous replacement provider lacks genuine source provenance");provider.push_back(composition_row(part));if(const auto it=categories.find(part.category);it!=categories.end()&&it->second!=static_cast<unsigned>(part.kind))return fail("Outgoing provider classification conflicts with actor-owned data");categories[part.category]=static_cast<unsigned>(part.kind);}
  // The outgoing catalog is still the original provider. Only the exact
  // observed hair row kept through the salon may differ in the comparison.
  if(confirmed_hair&&confirmed_hair->category==0x864b03ae&&confirmed_hair->key&&
     confirmed_hair->state&&confirmed_hair->selected_state&&
     std::count(actual.begin(),actual.end(),*confirmed_hair)==1){
   for(auto& row:provider)if(row.category==0x864b03ae)row=*confirmed_hair;
  }
  if(!pm::appearance::replacement_identity::core_matches(std::span<const CompositionRow>(actual),std::span<const CompositionRow>(provider),[&](auto category){return categories.at(category);}))return fail("Current actor does not match the last verified replacement core");
  before_=*before;CompositionPlan plan;plan.before=*before;plan.rows=actual;plan.replacement_model=selected.model;plan.replacement_provider={selected.expected_descriptor(),0xff030404};
  deadline_=now+60000;state_=CompositionAssetState::Uncertain;try{state_=assets_.begin(plan,now);}catch(...){remember_provider(CompositionAssetState::Uncertain);message_=provider_message("Outgoing provider acquisition outcome is uncertain; no replay");return true;}remember_provider(state_);message_=provider_message("Reacquiring the outgoing verified replacement provider before strict capture");return state_!=CompositionAssetState::Refused||assets_.held();
 }
 // The incoming provider can own retained parts that went nonresident after
 // the previous swap. This stage can only bind the next provider request.
 // It never publishes a mutation-ready subject.
 CompositionAssetState stage_switch(std::uint64_t now){
  staged_.reset();ready_.reset();
  if(state_!=CompositionAssetState::Pending&&state_!=CompositionAssetState::Ready)return state_;
  if(now>=deadline_){fail("Outgoing provider readiness deadline expired; no replacement submitted");return state_;}
  const auto fresh=capture(owned_);
  if(!fresh||!before_||!same_exact_source_snapshot(*before_,*fresh)){fail("Actual outgoing appearance changed during provider reacquisition");return state_;}
  missing_.clear();for(const auto& part:fresh->parts)if(!part.registered)missing_.push_back(part.key);
  try{state_=assets_.poll(now);}catch(...){state_=CompositionAssetState::Uncertain;remember_provider(state_);message_=provider_message("Outgoing provider polling failed; ownership retained without replay");return state_;}
  remember_provider(state_);
  if(state_!=CompositionAssetState::Ready){message_=provider_message(state_==CompositionAssetState::Pending?"Outgoing provider pending":state_==CompositionAssetState::Refused?"Outgoing provider refused":"Outgoing provider uncertain; ownership retained");return state_;}
  if(!assets_.held()){fail("Outgoing provider lost before incoming preparation");return state_;}
  staged_=*fresh;
  message_="Outgoing source held. Waiting for all retained components before applying the character";
  return state_;
 }
 const std::optional<CompositionSubject>& staged_subject()const{return staged_;}
 CompositionAssetState advance(std::uint64_t now){
  const auto result=stage_switch(now);
  if(result!=CompositionAssetState::Ready)return result;
  const auto strict=capture(strict_);
  if(!strict||!same_exact_source_snapshot(*before_,*strict)||std::any_of(strict->parts.begin(),strict->parts.end(),[](const auto& part){return !part.registered||!part.source_provenance;})){
   std::ostringstream text;text<<"Outgoing provider ready but strict Source24 capture still refused; unresolved keys="<<std::hex;
   for(std::size_t i=0;i<missing_.size();++i){if(i)text<<',';text<<"0x"<<missing_[i];}fail(text.str());return state_;
  }
  ready_=*strict;missing_.clear();message_="Outgoing provider held; exact strict registered actor Source24 confirmed";return state_;
 }
 bool release(std::uint64_t now){
  if(state_==CompositionAssetState::Uncertain&&!assets_.held())return false;
  staged_.reset();ready_.reset();
  if(!assets_.held())return true;
  try{if(!assets_.release(now))return false;}catch(...){state_=CompositionAssetState::Uncertain;message_="Outgoing source release outcome is uncertain; no acquisition replay";return false;}
  state_=CompositionAssetState::Refused;ready_.reset();return true;
 }
 bool held()const{return assets_.held()||state_==CompositionAssetState::Uncertain;}
 const std::optional<CompositionSubject>& ready_subject()const{return ready_;}
 const std::vector<std::uint32_t>& missing_keys()const{return missing_;}
 const std::string& message()const{return message_;}
 const ReplacementSourceProviderDiagnostic& provider_diagnostic()const{return provider_diagnostic_;}
 const char* provider_state()const{switch(last_provider_state_){case CompositionAssetState::Pending:return "pending";case CompositionAssetState::Ready:return "ready";case CompositionAssetState::Refused:return "refused";case CompositionAssetState::Uncertain:return "uncertain";}return "unknown";}
private:
 CompositionAssets& assets_;Capture owned_,strict_;Diagnostic diagnostic_;ReplacementSourceProviderDiagnostic provider_diagnostic_{};CompositionAssetState last_provider_state_{CompositionAssetState::Refused};std::optional<CompositionSubject> before_,ready_,staged_;std::uint64_t deadline_{};
 CompositionAssetState state_{CompositionAssetState::Refused};std::vector<std::uint32_t> missing_;std::string message_;
 void remember_provider(CompositionAssetState state){last_provider_state_=state;if(diagnostic_)try{provider_diagnostic_=diagnostic_();}catch(...){provider_diagnostic_={"Provider diagnostic unavailable",0,false,false};}}
 std::string provider_message(const char* prefix)const{
  std::ostringstream out;out<<prefix<<"; provider_state="<<provider_state();
  if(diagnostic_)out<<"; task_status="<<provider_diagnostic_.native_task_status<<" task_present="<<provider_diagnostic_.task_present<<" held_at_observation="<<provider_diagnostic_.held<<"; "<<provider_diagnostic_.message;
  return out.str();
 }
 static std::optional<CompositionSubject> capture(const Capture& read){try{return read?read():std::nullopt;}catch(...){return {};}}
 bool fail(std::string message){state_=CompositionAssetState::Refused;message_=std::move(message);return false;}
};
}
