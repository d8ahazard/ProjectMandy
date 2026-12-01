#include "../src/appearance/session_baseline.hpp"
#include <iostream>
#include <stdexcept>
#include <vector>
namespace s=pm::appearance::session_baseline;
using pm::appearance::ProvenanceRow;
namespace {
unsigned checks{};
void check(bool value,const char* text){++checks;if(!value)throw std::runtime_error(text);}
s::Identity actor(std::uint64_t ped=0x20000,std::uint64_t session=123){return {ped,0xfbf1dae41545b75dull,session,0x860000,0x072b3ff4,0};}
std::vector<ProvenanceRow> original(){return {
    {0x1ffa54dc,0x44e21c90,0x44e21c90,0x378ad10c,777,0},
    {0xb9bab173,0x44e21c90,0x44e21c90,0x3817131d,777,0},
    {0x25789079,0x44e21c90,0x44e21c90,0x44925bfd,777,0},
    {0x7d49e472,0x339ebdba,0x6e40ccf6,0x2a7a13a4,777,0},
    {0x76978833,0x44e21c90,0x6e40ccf6,0x8c8f5410,777,0},
    {0x100,0x44,0x44,0x12345678,777,0},
    {0x200,0x44,0x44,0x1d4c528a,777,0}};}
void ownership(){
    s::Store store;auto rows=original();std::uint64_t player=0,npc=0,third=0;
    check(store.capture(actor(),rows,player)==0&&player,"first actual actor receives a bounded readonly authority token");
    rows[6].selected_state=0x55;std::uint64_t repeated=0;
    check(store.capture(actor(),rows,repeated)==0&&repeated==player&&store.find(player,0x20000,123)->rows[6].selected_state==0x44,
          "ordinary same-actor capture never silently overwrites the original outfit");
    check(store.capture(actor(0x30000),original(),npc)==0&&npc!=player,"player and NPC hold distinct simultaneous snapshots");
    check(store.capture(actor(0x40000),original(),third)==5&&!third,"two actor slots are bounded and never clobbered");
    check(!store.find(player,0x20000,124)&&!store.find(player,0x30000,123),"session and actual CPed bind the opaque token");
    auto changed=actor();changed.handle^=0x400000;
    check(store.capture(changed,original(),third)==4&&store.find(player,0x20000,123),"recycled actor generation cannot replace original authority");
    check(store.discard(player,0x20000,123,true)==5&&store.find(player,0x20000,123),"a held or uncertain native restoration reference prevents snapshot discard");
    check(store.discard(player,0x20000,123,false)==0&&!store.find(player,0x20000,123),"clean readonly snapshot discard needs no live-actor mutation or restoration claim");
    check(store.discard(player,0x20000,123,false)==3,"discard is once-only and cannot affect another token");
    check(store.find(npc,0x30000,123)!=nullptr,"discarding player authority never clobbers NPC authority");
}
void atomic_recapture(){
    s::Store store;auto rows=original();std::uint64_t token=0,next=0;store.capture(actor(),rows,token);
    auto invalid=rows;invalid.push_back(rows[0]);
    check(store.recapture(token,actor(),invalid,next,false)==4&&!next&&store.find(token,0x20000,123),"failed recapture retains prior Reset authority");
    rows[6].state=rows[6].selected_state=0x55;
    check(store.recapture(token,actor(),rows,next,true)==5&&store.find(token,0x20000,123),"recapture cannot retire an authority referenced by a native lease");
    auto wrong=actor();wrong.model^=1;
    check(store.recapture(token,wrong,rows,next,false)==4&&store.find(token,0x20000,123),"identity drift keeps the prior snapshot intact");
    check(store.recapture(token,actor(),rows,next,false)==0&&next!=token&&!store.find(token,0x20000,123)&&
          store.find(next,0x20000,123)->rows[6].selected_state==0x55,"explicit successful recapture atomically changes token generation and exact current outfit");
}
void protected_resolution(){
    s::Store store;auto rows=original();std::uint64_t token=0;store.capture(actor(),rows,token);const auto* saved=store.find(token,0x20000,123);
    const auto clothing=[](auto category){return category==0x1d4c528a?2u:0u;};
    auto clear=rows;clear.pop_back();clear[3].selected_state=0x339ebdba;clear[4].selected_state=0x44e21c90;
    for(auto& row:clear){row.context=888;row.extra=1;}
    check(s::allowed_current(*saved,actor(),clear,clothing),"only measured body resolution plus actual clothing changes permits original recipe reconstruction");
    check(saved->rows[3].state==0x339ebdba&&saved->rows[3].selected_state==0x6e40ccf6,
          "the exact original keeps request339 and resolved6E separate; no6E request is synthesized");
    auto bad=clear;bad[4].state=0x1234;check(!s::allowed_current(*saved,actor(),bad,clothing),"companion requested-source change is not a masked-state equivalence");
    bad=clear;bad[5].selected_state^=1;check(!s::allowed_current(*saved,actor(),bad,clothing),"unrelated unknown state must stay exact");
    bad=clear;bad.erase(bad.begin()+5);check(!s::allowed_current(*saved,actor(),bad,clothing),"missing protected part cannot be silently reconstructed under a clothing permission");
    bad=clear;bad.push_back({0x999,1,1,0x777,888,1});check(!s::allowed_current(*saved,actor(),bad,clothing),"new unknown protected part is never removed by baseline restoration");
    bad=clear;bad[0].selected_state^=1;check(!s::allowed_current(*saved,actor(),bad,clothing),"head marker drift refuses original restore");
    auto id=actor();id.selector=1;check(!s::allowed_current(*saved,id,clear,clothing),"actual selector is bound independently of appearance rows");
    id=actor();++id.session;check(!s::allowed_current(*saved,id,clear,clothing),"another process/session cannot reuse original snapshot authority");
}
}
int main(){try{ownership();atomic_recapture();protected_resolution();std::cout<<checks<<" session baseline checks passed\n";return 0;}
    catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
