// SPDX-License-Identifier: GPL-3.0-or-later
// Original, script-thread-only adapter. Rendering must only read visible().
#pragma once
#include "host_abi.hpp"
#include <algorithm>
#include <array>
#include <string>
#include <string_view>
#include <vector>
namespace mandy {
struct NativeGameplayPromptContract {
 bool signatures{},label_resolution{},text_representation{},binding_mapping{},placement{};
 std::string text_setter,identity_setter;
 std::uint32_t gameplay_type{12};
 bool contextual_coexistence_verified{};
 friend bool operator==(const NativeGameplayPromptContract&,const NativeGameplayPromptContract&)=default;
 bool qualified()const{return signatures&&label_resolution&&text_representation&&binding_mapping&&placement&&gameplay_type==12&&!text_setter.empty()&&!identity_setter.empty();}
};
struct NativeGameplayPromptOwner {
 std::uint64_t process{},actor_low{},actor_high{},model{};
 friend bool operator==(const NativeGameplayPromptOwner&,const NativeGameplayPromptOwner&)=default;
 explicit operator bool()const{return process&&(actor_low||actor_high)&&model;}
};
// Display text resolves through the original 32-bit text-entry path. The
// separate 64-bit prompt-identity setter is not a text setter. Neither accepts
// an addon c_str() as a registered display label. A caller must establish that
// this key resolves in the current process before requesting a visible hint.
struct NativeGameplayPromptLabel {
 std::uint32_t key{};std::uint64_t process{};bool resolved{};
 friend bool operator==(const NativeGameplayPromptLabel&,const NativeGameplayPromptLabel&)=default;
 bool valid_for(NativeGameplayPromptOwner owner)const{return key&&resolved&&process==owner.process;}
};
struct NativeGameplayPromptSpec {
 std::uint32_t action{};NativeGameplayPromptLabel label;
 std::array<std::uint32_t,3> additional_actions{};
 bool contextual_coexist{},flight_supplement{},independent_grip{};
 friend bool operator==(const NativeGameplayPromptSpec&,const NativeGameplayPromptSpec&)=default;
};
// A bounded value snapshot of addon registration work, never an engine
// visibility readback or permission to mutate a handle from another process.
struct NativeGameplayPromptRegistration {
 NativeGameplayPromptSpec requested{};std::uint32_t handle{};
 bool owned{},registration_complete{},delete_submitted{},contextual_attribute_submitted{};
 std::string_view state{"not_attempted"};
 std::array<int,4> control_slots{-1,-1,-1,-1};
};
class NativeGameplayPrompts {
public:
 static constexpr std::size_t capacity=12;
 // Attribute-37 prompts append to a four-slot engine list with no bounds
 // check (original 0x6f9e28); a fifth entry overwrites the list count. The
 // limit applies only to these entries, never to ordinary flight prompts.
 static constexpr std::size_t contextual_capacity=4;
 void set_contextual_limit(std::size_t limit){contextual_limit_=std::clamp<std::size_t>(limit,1,contextual_capacity);}
 std::size_t contextual_limit()const{return contextual_limit_;}
 explicit NativeGameplayPrompts(NativePort& port):port_(port){}
 // Engine text references replace addon-owned pointer lifetimes. Explicit
 // prompt-handle cleanup still belongs to the owning script thread.
 ~NativeGameplayPrompts()=default;
 NativeGameplayPrompts(const NativeGameplayPrompts&)=delete;
 NativeGameplayPrompts& operator=(const NativeGameplayPrompts&)=delete;
 // The caller supplies a current-process qualified contract and only exact
 // engine action bindings. Win32 virtual keys are NOT valid action hashes.
 // Same owner and contract keep their handles. A grab, release, or dash
 // change rewrites labels and adds or removes only the rows that differ.
 // Player, model, process, and contract changes still replace the whole set.
 bool synchronize(NativeGameplayPromptOwner owner,const NativeGameplayPromptContract& contract,
                  const std::vector<NativeGameplayPromptSpec>& wanted,bool gameplay,bool transport_ready){
  if(!transport_ready){visible_=false;interrupted_=true;return false;}
  if(interrupted_&&!clear(true))return false;
  if(!gameplay||!owner||!contract.qualified()){clear(true);return false;}
  if(owner==owner_&&contract==contract_&&visible_&&retiring_pending()&&!drain_retiring())return visible_;
  if(owner==owner_&&wanted==wanted_&&contract==contract_){
   if(retiring_pending())drain_retiring();
   return visible_;
  }
  if(!acceptable(wanted,contract,owner)){clear(true);return false;}
  if(visible_&&owner==owner_&&contract==contract_&&count_==wanted_.size()&&!retiring_pending())return revise(owner,contract,wanted);
  clear(true);if(has_owned())return false; // unresolved deletion owns its handles
  return register_all(owner,contract,wanted);
 }
 // Explicit cleanup on menu/focus/model/death/unload, on the owning script
 // thread before host teardown. No native calls from a destructor or renderer.
 bool clear(bool transport_ready){
  visible_=false;
  if(!transport_ready){interrupted_=has_owned();return !has_owned();} // no false zero readbacks after host block
  for(auto& slot:owned_)release(slot);
  for(auto& slot:retiring_)release(slot);
  if(has_owned())return false;
  owned_={};retiring_={};count_=0;owner_={};wanted_.clear();contract_={};interrupted_=false;return true;
 }
 bool visible()const{return visible_;}
 std::size_t requested_count()const{return wanted_.size();}
 std::size_t owned_count()const{std::size_t count{};for(const auto& slot:owned_)if(slot.present)++count;for(const auto& slot:retiring_)if(slot.present)++count;return count;}
 bool cleanup_pending()const{return !visible_&&has_owned();}
 std::vector<NativeGameplayPromptRegistration> registrations()const{
  std::vector<NativeGameplayPromptRegistration> out;out.reserve(wanted_.size());
  for(std::size_t i=0;i<wanted_.size();++i){
   NativeGameplayPromptRegistration row;row.requested=wanted_[i];
   if(i<count_){const auto& slot=owned_[i];row.handle=slot.handle;row.owned=slot.present;row.registration_complete=slot.registration_complete;row.delete_submitted=slot.delete_submitted;row.contextual_attribute_submitted=slot.contextual_attribute_submitted;row.state=slot.state;row.control_slots=slot.control_slots;}
   out.push_back(row);
  }
  return out; // Copies only; callers cannot alter controller ownership/state.
 }
private:
 struct Owned {std::uint32_t handle{};bool present{},delete_submitted{},registration_complete{},contextual_attribute_submitted{};std::string_view state{"not_attempted"};std::array<int,4> control_slots{-1,-1,-1,-1};};
 static bool same_binding(const NativeGameplayPromptSpec& a,const NativeGameplayPromptSpec& b){
  return a.action==b.action&&a.additional_actions==b.additional_actions&&a.contextual_coexist==b.contextual_coexist;
 }
 bool acceptable(const std::vector<NativeGameplayPromptSpec>& wanted,const NativeGameplayPromptContract& contract,NativeGameplayPromptOwner owner)const{
  if(wanted.empty()||wanted.size()>capacity||!available(contract))return false;
  const bool contextual=std::any_of(wanted.begin(),wanted.end(),[](const auto& s){return s.contextual_coexist;});
  std::size_t shared{},flight{},grips{};
  for(const auto& spec:wanted){
   if(!spec.action||!spec.label.valid_for(owner))return false;
   if(spec.flight_supplement){
    if(spec.independent_grip||++flight>2||spec.label.key<0x71e0000c||spec.label.key>0x71e0000e)return false;
    if(spec.contextual_coexist&&spec.label.key!=0x71e0000e)return false;
   }else if(spec.independent_grip){
    if(flight||spec.contextual_coexist||++grips>1||
       (spec.label.key!=0x71e00001&&spec.label.key!=0x71e00002)||
       spec.action!=static_cast<std::uint32_t>(engine_hash("INPUT_FRONTEND_Y"))||
       spec.additional_actions!=std::array<std::uint32_t,3>{})return false;
   }else if(flight||spec.contextual_coexist!=contextual)return false;
   if(spec.contextual_coexist&&++shared>contextual_limit_)return false;
  }
  if(contextual&&(!contract.contextual_coexistence_verified||!port_.available("_UI_PROMPT_SET_ATTRIBUTE")))return false;

  return true;
 }
 // A rejected registration is not automatically retried: the unchanged request
 // remains visibly failed. Handle validation precedes every setter.
 bool register_slot(Owned& slot,const NativeGameplayPromptSpec& spec,const NativeGameplayPromptContract& contract){
  slot={};slot.handle=static_cast<std::uint32_t>(port_.call("_UI_PROMPT_REGISTER_BEGIN",{})[0]);
  slot.present=true;slot.state="allocated";
  if(!valid(slot.handle)){slot.present=false;slot.state="invalid_handle";return false;}
  // The HUD uses this 64-bit value to identify its presentation record. Keep
  // it distinct from the 32-bit display label and unique across live handles.
  // Original gameplay HUD requires category bit 12. Without a category,
  // a registered prompt is filtered before text/glyph presentation.
  port_.call("_UI_PROMPT_SET_TYPE",{slot.handle,contract.gameplay_type});
  port_.call(contract.identity_setter,{slot.handle,0x504d4e5000000000ULL|slot.handle});
  port_.call(contract.text_setter,{slot.handle,spec.label.key});
  // The original binding returns slot 0..3, or 4 for an unresolved/full
  // control list. Native availability does not establish binding success.
  const auto bind=[&](std::uint32_t action,std::size_t index){
   const auto result=port_.call("_UI_PROMPT_SET_CONTROL_ACTION",{slot.handle,action})[0];
   slot.control_slots[index]=result<4?static_cast<int>(result):4;
   if(result>=4){slot.state="control_rejected";return false;}return true;
  };
  if(!bind(spec.action,0))return false;
  for(std::size_t i=0;i<spec.additional_actions.size();++i)if(spec.additional_actions[i]&&!bind(spec.additional_actions[i],i+1))return false;
  if(spec.contextual_coexist){
   // Original attribute 37 enters the contextual visible list without the
   // shared-control winner arbitration. All prompts in this set use it;
   // ordinary native rows can be replaced while this powers set is owned.
   // Deleting these handles on holster/menu/model change removes the policy.
   slot.contextual_attribute_submitted=true;
   port_.call("_UI_PROMPT_SET_ATTRIBUTE",{slot.handle,37,1});
  }
  port_.call("_UI_PROMPT_SET_STANDARD_MODE",{slot.handle,1});
  port_.call("_UI_PROMPT_SET_ENABLED",{slot.handle,1});
  port_.call("_UI_PROMPT_SET_VISIBLE",{slot.handle,1});
  port_.call("_UI_PROMPT_REGISTER_END",{slot.handle});
  if(!valid(slot.handle)){slot.state="invalid_after_register_end";return false;}
  slot.registration_complete=true;slot.state="registered";return true;
 }
 bool register_all(NativeGameplayPromptOwner owner,const NativeGameplayPromptContract& contract,const std::vector<NativeGameplayPromptSpec>& wanted){
  owner_=owner;wanted_=wanted;contract_=contract;
  for(const auto& spec:wanted){
   auto& slot=owned_[count_++];
   if(!register_slot(slot,spec,contract)){
    if(spec.flight_supplement&&std::any_of(wanted.begin(),wanted.end(),[](const auto& s){return !s.flight_supplement&&s.contextual_coexist;})){retire(slot);slot.present=false;continue;}
    return fail();
   }
  }
  visible_=true;return true;
 }
 bool revise(NativeGameplayPromptOwner owner,const NativeGameplayPromptContract& contract,const std::vector<NativeGameplayPromptSpec>& wanted){
  std::array<int,capacity> source{};source.fill(-1);std::array<bool,capacity> used{};
  for(std::size_t i=0;i<wanted.size();++i)for(std::size_t j=0;j<count_;++j){
   if(used[j]||!owned_[j].present||!owned_[j].registration_complete)continue;
   if(!same_binding(wanted_[j],wanted[i]))continue;source[i]=static_cast<int>(j);used[j]=true;break;
  }
  for(std::size_t j=0;j<count_;++j)if(!used[j])retire(owned_[j]);
  std::array<Owned,capacity> next{};
  for(std::size_t i=0;i<wanted.size();++i){
   if(source[i]>=0){
    next[i]=owned_[static_cast<std::size_t>(source[i])];
    if(wanted_[static_cast<std::size_t>(source[i])].label!=wanted[i].label)port_.call(contract.text_setter,{next[i].handle,wanted[i].label.key});
   }else if(!register_slot(next[i],wanted[i],contract)){
    // A rejected extra key must not tear down four working prompts
    // or lose ownership of a later handle being kept through this edit.
    if(wanted[i].flight_supplement&&std::any_of(wanted.begin(),wanted.end(),[](const auto& s){return !s.flight_supplement&&s.contextual_coexist;})){
     retire(next[i]);next[i].present=false;continue;
    }
    for(std::size_t k=i+1;k<wanted.size();++k)
     if(source[k]>=0)retire(owned_[static_cast<std::size_t>(source[k])]);
    for(std::size_t k=0;k<=i;++k)owned_[k]=next[k];
    for(std::size_t k=i+1;k<capacity;++k)owned_[k]={};
    count_=i+1;wanted_=wanted;owner_=owner;contract_=contract;return fail();
   }
  }
  owned_=next;count_=wanted.size();wanted_=wanted;owner_=owner;contract_=contract;visible_=true;return true;
 }
 void release(Owned& slot){
  if(!slot.present)return;
  if(!valid(slot.handle)){slot.present=false;return;}
  if(!slot.delete_submitted){
   port_.call("_UI_PROMPT_SET_VISIBLE",{slot.handle,0});
   port_.call("_UI_PROMPT_SET_ENABLED",{slot.handle,0});
   slot.delete_submitted=true;port_.call("_UI_PROMPT_DELETE",{slot.handle});
  }
  if(!valid(slot.handle))slot.present=false;
 }
 void retire(Owned slot){
  release(slot);if(!slot.present)return;
  for(auto& row:retiring_)if(!row.present){row=slot;return;}
 }
 bool retiring_pending()const{for(const auto& slot:retiring_)if(slot.present)return true;return false;}
 bool drain_retiring(){for(auto& slot:retiring_)release(slot);return !retiring_pending();}
 bool valid(std::uint32_t handle){return port_.call("_UI_PROMPT_IS_VALID",{handle})[0]!=0;}
 bool has_owned()const{
  for(const auto& slot:owned_)if(slot.present)return true;
  for(const auto& slot:retiring_)if(slot.present)return true;return false;
 }
 bool available(const NativeGameplayPromptContract& c)const{
  for(const auto name:{"_UI_PROMPT_REGISTER_BEGIN","_UI_PROMPT_REGISTER_END","_UI_PROMPT_IS_VALID","_UI_PROMPT_SET_CONTROL_ACTION","_UI_PROMPT_SET_STANDARD_MODE","_UI_PROMPT_SET_TYPE","_UI_PROMPT_SET_ENABLED","_UI_PROMPT_SET_VISIBLE","_UI_PROMPT_DELETE"})if(!port_.available(name))return false;
  return port_.available(c.text_setter)&&port_.available(c.identity_setter);
 }
 bool fail(){visible_=false;for(auto& slot:owned_)if(slot.present){port_.call("_UI_PROMPT_SET_VISIBLE",{slot.handle,0});port_.call("_UI_PROMPT_SET_ENABLED",{slot.handle,0});}return false;}
 NativePort& port_;std::array<Owned,capacity> owned_{},retiring_{};std::size_t count_{},contextual_limit_{contextual_capacity};NativeGameplayPromptOwner owner_{};
 std::vector<NativeGameplayPromptSpec> wanted_;NativeGameplayPromptContract contract_;bool visible_{},interrupted_{};
};
}
