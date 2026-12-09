// SPDX-License-Identifier: GPL-3.0-or-later
// Original, script-thread-only adapter. Rendering must only read visible().
#pragma once
#include "host_abi.hpp"
#include <array>
#include <memory>
#include <string>
#include <vector>
namespace mandy {
struct NativeGameplayPromptContract {
 bool signatures{},text_pointer_lifetime{},text_representation{},binding_mapping{},placement{};
 std::string text_setter;
 bool qualified()const{return signatures&&text_pointer_lifetime&&text_representation&&binding_mapping&&placement&&!text_setter.empty();}
};
struct NativeGameplayPromptOwner {
 std::uint64_t process{},actor_low{},actor_high{},model{};
 friend bool operator==(const NativeGameplayPromptOwner&,const NativeGameplayPromptOwner&)=default;
 explicit operator bool()const{return process&&(actor_low||actor_high)&&model;}
};
struct NativeGameplayPromptSpec {
 std::uint32_t action{};std::string label;
 friend bool operator==(const NativeGameplayPromptSpec&,const NativeGameplayPromptSpec&)=default;
};
class NativeGameplayPrompts {
public:
 static constexpr std::size_t capacity=6;
 explicit NativeGameplayPrompts(NativePort& port):port_(port){}
 ~NativeGameplayPrompts(){
  // An uncertain engine deletion can still reference the supplied text. On
  // teardown preserve at most six labels until process exit rather than leave
  // dangling engine pointers. Normal explicit cleanup releases every label.
  for(auto& slot:owned_)if(slot.present)static_cast<void>(slot.label.release());
 }
 NativeGameplayPrompts(const NativeGameplayPrompts&)=delete;
 NativeGameplayPrompts& operator=(const NativeGameplayPrompts&)=delete;
 // The caller supplies a current-process qualified contract and only exact
 // engine action bindings. Win32 virtual keys are NOT valid action hashes.
 bool synchronize(NativeGameplayPromptOwner owner,const NativeGameplayPromptContract& contract,
                  const std::vector<NativeGameplayPromptSpec>& wanted,bool gameplay,bool transport_ready){
  if(!transport_ready){visible_=false;interrupted_=true;return false;}
  if(interrupted_&&!clear(true))return false;
  if(!gameplay||!owner||!contract.qualified()){clear(true);return false;}
  if(owner==owner_&&wanted==wanted_)return visible_;
  clear(true);if(has_owned())return false; // unresolved deletion owns its handles
  if(wanted.empty()||wanted.size()>capacity||!available(contract))return false;
  for(const auto& spec:wanted)if(!spec.action||spec.label.empty())return false;
  owner_=owner;wanted_=wanted; // text storage below remains at stable addresses
  for(const auto& spec:wanted){
   auto& slot=owned_[count_++];slot.label=std::make_unique<std::string>(spec.label);
   slot.handle=static_cast<std::uint32_t>(port_.call("_UI_PROMPT_REGISTER_BEGIN",{})[0]);
   slot.present=true;
   // Handle validation precedes every setter. A rejected registration is not
   // automatically retried: the unchanged request remains visibly failed.
   if(!valid(slot.handle)){slot.present=false;return fail();}
   port_.call(contract.text_setter,{slot.handle,reinterpret_cast<std::uintptr_t>(slot.label->c_str())});
   port_.call("_UI_PROMPT_SET_CONTROL_ACTION",{slot.handle,spec.action});
   port_.call("_UI_PROMPT_SET_STANDARD_MODE",{slot.handle,1});
   port_.call("_UI_PROMPT_SET_ENABLED",{slot.handle,1});
   port_.call("_UI_PROMPT_SET_VISIBLE",{slot.handle,1});
   port_.call("_UI_PROMPT_REGISTER_END",{slot.handle});
   if(!valid(slot.handle))return fail();
  }
  visible_=true;return true;
 }
 // Explicit cleanup on menu/focus/model/death/unload, on the owning script
 // thread before host teardown. No native calls from a destructor or renderer.
 bool clear(bool transport_ready){
  visible_=false;
  if(!transport_ready){interrupted_=has_owned();return !has_owned();} // no false zero readbacks after host block
  for(auto& slot:owned_)if(slot.present){
   if(!valid(slot.handle)){slot.present=false;continue;}
   if(!slot.delete_submitted){
    port_.call("_UI_PROMPT_SET_VISIBLE",{slot.handle,0});
    port_.call("_UI_PROMPT_SET_ENABLED",{slot.handle,0});
    slot.delete_submitted=true;port_.call("_UI_PROMPT_DELETE",{slot.handle});
   }
   if(!valid(slot.handle))slot.present=false;
  }
  if(has_owned())return false;
  owned_={};count_=0;owner_={};wanted_.clear();interrupted_=false;return true;
 }
 bool visible()const{return visible_;}
 bool cleanup_pending()const{return !visible_&&has_owned();}
private:
 struct Owned {std::uint32_t handle{};std::unique_ptr<std::string> label;bool present{},delete_submitted{};};
 bool valid(std::uint32_t handle){return port_.call("_UI_PROMPT_IS_VALID",{handle})[0]!=0;}
 bool has_owned()const{for(const auto& slot:owned_)if(slot.present)return true;return false;}
 bool available(const NativeGameplayPromptContract& c)const{
  for(const auto name:{"_UI_PROMPT_REGISTER_BEGIN","_UI_PROMPT_REGISTER_END","_UI_PROMPT_IS_VALID","_UI_PROMPT_SET_CONTROL_ACTION","_UI_PROMPT_SET_STANDARD_MODE","_UI_PROMPT_SET_ENABLED","_UI_PROMPT_SET_VISIBLE","_UI_PROMPT_DELETE"})if(!port_.available(name))return false;
  return port_.available(c.text_setter);
 }
 bool fail(){visible_=false;for(auto& slot:owned_)if(slot.present){port_.call("_UI_PROMPT_SET_VISIBLE",{slot.handle,0});port_.call("_UI_PROMPT_SET_ENABLED",{slot.handle,0});}return false;}
 NativePort& port_;std::array<Owned,capacity> owned_{};std::size_t count_{};NativeGameplayPromptOwner owner_{};
 std::vector<NativeGameplayPromptSpec> wanted_;bool visible_{},interrupted_{};
};
}
