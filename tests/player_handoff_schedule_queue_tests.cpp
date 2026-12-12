// SPDX-License-Identifier: GPL-3.0-or-later
#include "../src/features/player_handoff_schedule_queue.hpp"
#include <iostream>
#include <stdexcept>
using namespace pm::features::handoff;
namespace {unsigned checks{};void check(bool value,const char* text){++checks;if(!value)throw std::runtime_error(text);}Request request(std::uint64_t id){Request r;r.process_token=77;r.correlation=id;r.expected_actor={11,12};r.target={21,22};r.expected_model=101;r.target_model=202;return r;}}
int main(){try{
 check(native_base_admitted(0,0x140000000,true),"static hooks may install before native linking");
 check(!native_base_admitted(0,0x140000000,false),"zero native base cannot grant mutation capability");
 check(native_base_admitted(0x140000000,0x140000000,true)&&native_base_admitted(0x140000000,0x140000000,false),"matching linked title is admitted in both stages");
 check(!native_base_admitted(0x150000000,0x140000000,true)&&!native_base_admitted(0x150000000,0x140000000,false),"foreign native base fails both stages");
 check(!native_base_admitted(0,0,true),"invalid image cannot qualify zero initializer");
 Queue q(77);auto r=request(1);check(q.submit(r,0).state==State::Pending,"accepted queues without invocation");
 check(q.pending(0),"owned request schedules node");check(q.active(),"pending owns queue");
 check(q.submit(r,1).state==State::Pending,"duplicate correlation observes same request");
 auto changed=r;changed.target.hi++;check(q.submit(changed,2).reason==Correlation,"changed generation cannot reuse correlation");
 check(q.submit(request(2),2).reason==Busy,"second request cannot displace pending");
 auto claimed=q.claim(10);check(claimed&&claimed->target.hi==22,"claim retains full GUID");check(!q.claim(11),"claimed request cannot execute twice");
 check(q.status(77,1,11)->state==State::Executing,"execution visible without lock across native");
 q.finish(1,State::Returned,None,true);check(q.status(77,1,12)->value==1,"actual true result recorded");check(!q.active(),"terminal result releases queue");
 check(q.submit(r,12).state==State::Returned,"terminal duplicate cannot re-execute");
 check(q.submit(request(2),20).state==State::Pending,"new correlated operation accepted");
 check(!q.status(78,2,20),"wrong process cannot read receipt");
 check(q.status(77,2,15020)->reason==Deadline,"unentered request has bounded deadline");check(!q.claim(15021),"deadline cannot later execute");
 q.submit(request(3),16000);q.claim(16000);q.finish(3,State::Unknown,EngineFault);check(q.active(),"uncertain entry remains quarantined");
 check(q.submit(request(4),17000).reason==Busy,"unknown native outcome blocks conflicting submission");
 check(q.submit(request(3),17000).state==State::Unknown,"unknown duplicate never retries");
 Queue fail(77);auto malformed=request(5);malformed.version=2;check(fail.submit(malformed,0).reason==Malformed,"ABI mismatch rejected");
 malformed=request(5);malformed.expected_index=1;check(fail.submit(malformed,0).reason==Malformed,"unsupported player index rejected");
 malformed=request(5);malformed.flags[2]=2;check(fail.submit(malformed,0).reason==Malformed,"invalid flag rejected");
 malformed=request(5);malformed.process_token=78;check(fail.submit(malformed,0).reason==Process,"process creation mismatch rejected");
 malformed=request(5);malformed.target=malformed.expected_actor;check(fail.submit(malformed,0).reason==Malformed,"self handoff rejected");
 malformed=request(5);malformed.target_persona=123;check(fail.submit(malformed,0).reason==Malformed,"invented return persona rejected");
 check(fresh_pose({0,0,0,0},{0.5f,0,0,0}),"strict pose includes exact half metre boundary");
 check(!fresh_pose({0,0,0,0},{0.5001f,0,0,0}),"strict pose not weakened after queue wait");
 check(!fresh_pose({0,0,0,0},{0.4f,0.4f,0,0}),"pose uses combined spatial distance");
 check(!fresh_pose({0,0,0,0},{std::numeric_limits<float>::infinity(),0,0,0}),"nonfinite pose refused");
 check(canonical_persona(0xd058819f)&&canonical_persona(0x072b3ff4),"only original story return identities admitted");
 fail.submit(request(5),0);fail.claim(0);fail.finish(5,State::Refused,Identity);check(fail.status(77,5,1)->state==State::Refused,"identity failure before helper is definite refusal");
 fail.submit(request(6),2);fail.claim(2);fail.finish(6,State::Returned,None,false);check(fail.status(77,6,3)->state==State::Returned&&!fail.status(77,6,3)->value,"helper false stays returned rather than not-submitted");
 Queue bounded(77);for(std::uint64_t i=1;i<=70;++i){bounded.submit(request(i),i);bounded.claim(i);bounded.finish(i,State::Returned,None,true);}
 check(!bounded.status(77,1,71),"bounded receipt retention");check(bounded.submit(request(1),72).reason==Correlation,"evicted correlation cannot replay");
 check(bounded.status(77,70,73)->state==State::Returned,"latest receipt retained");
 Queue stop(77);stop.submit(request(10),0);stop.stop();check(stop.status(77,10,1)->reason==Unavailable&&!stop.claim(1),"shutdown cancels only not-entered request");
 std::cout<<checks<<" scheduled handoff queue checks passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
