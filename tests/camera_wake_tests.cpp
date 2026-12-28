// SPDX-License-Identifier: GPL-3.0-or-later
// Invented actors and input observations only.
#include "../src/trainer/camera_aim.hpp"
#include <iostream>
#include <stdexcept>
#include <vector>
using namespace mandy;
namespace {
unsigned checks{};void check(bool v,const char* s){++checks;if(!v)throw std::runtime_error(s);}
struct Port:NativePort {
 Entity actor{1,2};std::uint64_t model{3};float control{};bool gameplay{},idle{},read_bad{},identity_bad{},accept{true};unsigned positive{},zero{};
 NativeCallState positive_state{NativeCallState::Returned},zero_state{NativeCallState::Returned};
 bool available(std::string_view)const override{return true;}
 Slots call(std::string_view n,std::initializer_list<std::uint64_t> input)override{
  const std::vector<std::uint64_t>a(input);Slots out{};
  if(n=="PLAYER_PED_ID"){if(identity_bad)throw std::runtime_error("synthetic identity failure");std::memcpy(out.data(),&actor,16);}
  else if(n=="DOES_ENTITY_EXIST")out[0]=1;
  else if(n=="GET_ENTITY_MODEL")out[0]=model;
  else if(n=="GET_ENTITY_COORDS"){}
  else if(n=="GET_CONTROL_NORMAL"){if(read_bad)throw std::runtime_error("synthetic unavailable getter");check(a.size()==2&&a[0]==0&&a[1]==0xFDA83190u,"fixed group0 and installed movement action for readback");out[0]=fslot(control);}
  else if(n=="IS_GAMEPLAY_CAM_RENDERING")out[0]=gameplay;
  else if(n=="IS_CINEMATIC_IDLE_CAM_RENDERING")out[0]=idle;
  else if(n=="SET_CONTROL_VALUE_NEXT_FRAME"){
   check(a.size()==3&&a[0]==0&&a[1]==0xFDA83190u,"fixed typed movement input only");const float v=float_value(a[2]);
   check(v==0.f||v==.15f,"only tiny positive or neutral cleanup allowed");if(v>0)++positive;else ++zero;
   if(accept)control=v;out[0]=1; // BOOL cannot prove action accepted.
  }else throw std::runtime_error("unexpected native");
  return out;
 }
 NativeCallResult checked_call(std::string_view n,std::initializer_list<std::uint64_t> a)override{
  auto r=NativePort::checked_call(n,a);if(n=="SET_CONTROL_VALUE_NEXT_FRAME")r.state=float_value(*(a.begin()+2))>0?positive_state:zero_state;return r;
 }
};
}
int main(){try{
 auto ready=[](){return CameraWakeQualification{9,true,true};};
 {Port p;CameraWakeController c(p,ready);check(!c.begin(0,false,true)&&p.positive==0,"diagnostic opt-in mandatory");check(!c.begin(0,true,false)&&p.positive==0,"menus or another motion owner block start");}
 {Port p;CameraWakeController c(p,[]{return CameraWakeQualification{9,false,true};});check(!c.begin(0,true,true)&&p.positive==0,"unqualified profile performs no injection");}
 {Port p;p.gameplay=true;CameraWakeController c(p,ready);check(!c.begin(0,true,true)&&p.positive==0,"already active gameplay camera needs no pulse");}
 {Port p;CameraWakeController c(p,ready);check(c.begin(0,true,true)&&p.positive==1&&!c.result().exit_verified,"one pulse does not claim camera exit");check(!c.begin(1,true,true)&&p.positive==1,"pending wake cannot replay");c.advance(1,false,true);check(p.zero==0,"neutral waits for owning gameplay tick");c.advance(2,true,true);check(p.zero==1&&c.result().input_observed,"next owning tick releases once and observes input");p.gameplay=true;c.advance(3,true,true);c.advance(4,true,true);check(c.active(),"two gameplay samples insufficient");c.advance(5,true,true);check(c.result().exit_verified&&c.result().cleanup_verified&&!c.active()&&p.positive==1&&p.zero==1,"three actual gameplay and neutral samples establish only camera wake");}
 {Port p;p.accept=false;CameraWakeController c(p,ready);c.begin(0,true,true);c.advance(1,true,true);c.advance(1000,true,true);check(!c.active()&&!c.result().exit_verified&&!c.result().input_observed&&p.positive==1&&p.zero==1,"returned true with ignored input fails boundedly without fabricated success");}
 {Port p;CameraWakeController c(p,ready);c.begin(0,true,true);p.read_bad=true;c.advance(1,true,false);check(p.zero==1,"failed camera/input readback or newly open menu cannot skip same-actor neutral cleanup");c.advance(1000,true,true);check(!c.active()&&c.result().unknown&&!c.begin(1001,true,true)&&p.positive==1&&p.zero==1,"unknown unreconciled cleanup prevents a new positive pulse");}
 {Port p;p.positive_state=NativeCallState::Failed;CameraWakeController c(p,ready);c.begin(0,true,true);c.advance(1,true,true);p.gameplay=true;c.advance(2,true,true);c.advance(3,true,true);c.advance(4,true,true);check(c.result().exit_verified&&!c.result().unknown&&p.positive==1,"actual neutral/gameplay readback reconciles original uncertain pulse, never repeats it");}
 {Port p;p.zero_state=NativeCallState::Failed;CameraWakeController c(p,ready);c.begin(0,true,true);c.advance(1,true,true);c.advance(1000,true,true);check(p.zero==1&&c.result().cleanup_verified&&!c.result().exit_verified,"uncertain neutral submission reconciles by actual neutral read without retry");}
 {Port p;CameraWakeController c(p,ready);c.begin(0,true,true);p.actor={8,9};c.advance(1,true,true);check(!c.active()&&p.zero==0&&p.positive==1&&!c.result().cleanup_verified,"actor handoff cannot redirect neutral input or claim cleanup");}
 {Port p;std::uint64_t token=9;CameraWakeController c(p,[&]{return CameraWakeQualification{token,true,true};});c.begin(0,true,true);token=10;c.advance(1,true,true);check(!c.active()&&p.zero==0,"process change cannot borrow previous pulse authority");}
 {Port p;bool qualified=true;CameraWakeController c(p,[&]{return CameraWakeQualification{9,qualified,true};});c.begin(0,true,true);qualified=false;c.advance(1,true,true);check(c.active()&&p.zero==0,"withdrawn qualification forbids cleanup calls");qualified=true;c.advance(2,true,true);check(p.zero==1&&p.positive==1,"restored same identity can perform the one deferred neutral cleanup");}

 {Port p;p.gameplay=p.idle=true;CameraWakeController c(p,ready);check(c.begin(0,true,true)&&c.result().idle_before,"gameplay renderer plus idle cinematic still needs wake");c.advance(1,true,true);c.advance(2,true,true);c.advance(3,true,true);c.advance(4,true,true);check(!c.result().exit_verified&&c.active(),"gameplay rendering alone cannot prove idle cinematic exit");p.idle=false;c.advance(5,true,true);c.advance(6,true,true);c.advance(7,true,true);check(c.result().exit_verified&&!c.result().idle_after&&!c.active(),"three neutral gameplay and idle-false observations prove actual exit");}
 {Port p;bool q=true;CameraWakeController c(p,[&]{return CameraWakeQualification{9,q,true};});c.begin(0,true,true);q=false;c.advance(1000,true,true);check(!c.active()&&c.result().unknown&&!c.result().cleanup_verified&&p.zero==0,"qualification loss times out without claiming cleanup or emitting unqualified neutral");q=true;check(!c.begin(1001,true,true)&&p.positive==1,"expired unknown cleanup cannot replay wake");}
 {Port p;CameraWakeController c(p,ready);c.begin(0,true,true);p.identity_bad=true;c.advance(1000,true,true);check(!c.active()&&c.result().unknown&&!c.result().cleanup_verified&&p.zero==0,"identity observation failure ends pending at deadline without unsafe cleanup");p.identity_bad=false;check(!c.begin(1001,true,true)&&p.positive==1,"unknown identity expiry forbids positive replay");}
 {Port p;CameraWakeController c(p,ready);c.begin(0,true,true);c.advance(1000,false,true);check(!c.active()&&c.result().unknown&&p.zero==0,"missing owning tick cannot leave motion blocked indefinitely");}
 std::cout<<checks<<" camera wake checks passed\n";return 0;
}catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}}
