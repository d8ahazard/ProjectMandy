#include "../src/trainer/trainer_stats.hpp"
#include <cassert>
#include <thread>
int main(){
    mandy::TrainerStats stats;std::array<std::uint32_t,14> out{};out.fill(0xdeadbeef);
    assert(!stats.read(out.data(),12));
    mandy::TrainerStats::Words words{};words.fill(8);stats.publish(words);
    assert(!stats.read(out.data(),11));assert(!stats.read(nullptr,12));
    assert(stats.read(out.data(),12));assert(out[0]==1&&out[1]==12&&out[2]==8);
    assert(out[12]==0xdeadbeef&&out[13]==0xdeadbeef);
    std::atomic<bool> done{};
    std::thread writer([&]{for(std::uint32_t n=9;n<10009;++n){words.fill(n);stats.publish(words);}done=true;});
    do{if(stats.read(out.data(),12)){for(unsigned i=3;i<12;++i)assert(out[i]==out[2]);}}while(!done);
    writer.join();stats.invalidate();assert(!stats.read(out.data(),12));
}
