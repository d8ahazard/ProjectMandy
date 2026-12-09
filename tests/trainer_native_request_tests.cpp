#include "../src/trainer/trainer_native_requests.hpp"
#include <cassert>
int main(){
    mandy::NativeTrainerRequests q;
    assert(q.submit(0,1,1)==-1);assert(q.submit(1,9,1)==-1);assert(q.submit(1,1,2)==-1);
    assert(q.submit(1,1,1)==1);assert(q.submit(1,1,1)==1);assert(q.submit(2,2,1)==0);
    const auto first=q.take();assert(first==q.packet(1,1,1));assert(q.take()==0);
    assert(q.submit(1,1,1)==1);assert(q.submit(1,1,0)==-1);assert(q.submit(2,2,1)==0);
    q.complete(first);assert(q.completed_id()==1);assert(q.submit(1,1,1)==1);assert(q.take()==0);
    assert(q.submit(1,1,0)==-1);assert(q.submit(2,2,0)==1);
    const auto second=q.take();q.complete(second);assert(q.completed_id()==2);assert(q.submit(1,1,1)==-1);
}
