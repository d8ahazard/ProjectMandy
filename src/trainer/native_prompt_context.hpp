// SPDX-License-Identifier: GPL-3.0-or-later
// Original no-yield context scope for native HUD ownership. No game code copied.
#pragma once
#include "script_owner_lookup.hpp"
#include <functional>
#include <utility>
namespace mandy {
struct NativePromptContextHooks {
 std::function<bool(std::uint32_t)> enter;
 std::function<void()> leave;
 std::function<std::optional<ScriptResourceOwnerObservation>()> observe;
};
inline bool same_prompt_script_owner(const ScriptResourceOwnerObservation& a,const ScriptResourceOwnerObservation& b){
 return a.uid==b.uid&&a.program==b.program&&a.script_instance==b.script_instance&&a.resource_owner==b.resource_owner;
}
class NativePromptContextScope {
public:
 NativePromptContextScope(NativePromptContextHooks hooks,std::uint32_t program,const std::optional<ScriptResourceOwnerObservation>& expected={}):hooks_(std::move(hooks)){
  if(!program||!hooks_.enter||!hooks_.leave||!hooks_.observe)return;
  try{
   if(!hooks_.enter(program))return;
   entered_=true;owner_=hooks_.observe();
   ready_=owner_&&owner_->uid&&owner_->program==program&&owner_lookup_pointer(owner_->script_instance)&&owner_lookup_pointer(owner_->resource_owner)&&(!expected||same_prompt_script_owner(*owner_,*expected));
   if(!ready_)close();
  }catch(...){ready_=false;close();}
 }
 ~NativePromptContextScope(){close();}
 NativePromptContextScope(const NativePromptContextScope&)=delete;
 NativePromptContextScope& operator=(const NativePromptContextScope&)=delete;
 explicit operator bool()const{return ready_;}
 const std::optional<ScriptResourceOwnerObservation>& owner()const{return owner_;}
private:
 NativePromptContextHooks hooks_;std::optional<ScriptResourceOwnerObservation> owner_;bool entered_{},ready_{};
 void close()noexcept{
  if(!entered_)return;entered_=false; // once-only leave, even if its outcome is uncertain
  try{hooks_.leave();}catch(...){}
 }
};
}
