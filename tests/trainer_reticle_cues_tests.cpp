#include "../src/trainer/reticle_cues.hpp"
#include <iostream>
#include <stdexcept>
using namespace mandy;
int main(){
 unsigned n{};
 const auto check=[&](bool ok){if(!ok)throw std::runtime_error("Reticle cue "+std::to_string(n));++n;};
 using S=ReticleSurface;
 CameraProbeFrame frame{{1,2},3,4,{0,0,0},{0,1,0}};
 CameraProbeSnapshot hit;hit.status=2;hit.hit=1;hit.point={0,100,0};hit.normal={0,0,1};hit.guarded=hit.observed=true;
 ReticleCueCache cache;
 check(cache.update(frame,&hit,100)==S::Floor);
 check(cache.update(frame,nullptr,160)==S::Floor);
 hit.ray_index=1;hit.hit=0;
 check(cache.update(frame,&hit,170)==S::Floor);
 frame.origin.y=5;
 check(cache.update(frame,nullptr,180)==S::Floor);
 frame.origin.x=2;
 check(cache.update(frame,nullptr,190)==S::Unknown);
 frame.origin.x=0;hit.ray_index=0;hit.hit=1;hit.entity={7,8};
 check(cache.update(frame,&hit,200)==S::Contact);
 check(cache.update(frame,nullptr,400)==S::Unknown);
 hit.entity={};hit.normal={1,0,0};
 check(cache.update(frame,&hit,410)==S::Contact);
 hit.guarded=false;
 check(cache.update(frame,&hit,420)==S::Unknown);
 hit.guarded=true;hit.normal={};
 check(cache.update(frame,&hit,430)==S::Unknown);
 hit.normal={0,0,1};hit.entity=frame.actor;
 check(cache.update(frame,&hit,440)==S::Unknown);
 hit.entity={};hit.hit=0;
 check(cache.update(frame,&hit,450)==S::Miss);
 frame.model=8;
 check(cache.update(frame,nullptr,460)==S::Unknown);
 const auto mixed=reticle_cues(2,S::Floor,false,false,true,true,true);
 check(mixed.floor&&mixed.grab&&mixed.dot==0x62eaffff);
 const auto held=reticle_cues(2,S::Floor,true,false,true,true,true);
 check(!held.floor&&!held.grab&&held.brackets==0xb793ffff);
 const auto busy=reticle_cues(2,S::Floor,false,true,true,true,true);
 check(!busy.floor&&!busy.grab&&busy.dot==0xffca49ff);
 const auto off=reticle_cues(2,S::Floor,false,false,false,false,false);
 check(!off.floor&&!off.grab&&off.dot==0xffffffff);
 check(reticle_cues(1,S::Miss,false,false,true,true,true).brackets==off.brackets);
 check(reticle_cues(1,S::Unknown,false,false,true,true,true).brackets!=off.brackets);
 std::cout<<n<<" reticle cue checks passed\n";
}
