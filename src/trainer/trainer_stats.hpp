// Versioned, cached, read-only telemetry. Never calls the game from a reader.
#pragma once
#include <array>
#include <atomic>
#include <cstdint>
namespace mandy {
class TrainerStats {
public:
    static constexpr std::uint32_t count=12;
    using Words=std::array<std::uint32_t,count>;
    // One script-thread writer, bounded lock-free readers. Sequentially
    // consistent atomic words make a mixed-generation read rejectable.
    void publish(Words words){
        words[0]=1;words[1]=count;
        sequence_.fetch_add(1);
        for(std::size_t i=0;i<count;++i)words_[i].store(words[i]);
        ready_.store(true);
        sequence_.fetch_add(1);
    }
    bool read(std::uint32_t* destination,std::uint32_t capacity)const{
        if(!destination||capacity<count||!ready_.load())return false;
        for(unsigned attempt=0;attempt<3;++attempt){
            const auto first=sequence_.load();if(first&1)continue;
            Words snapshot{};for(std::size_t i=0;i<count;++i)snapshot[i]=words_[i].load();
            if(first!=sequence_.load())continue;
            for(std::size_t i=0;i<count;++i)destination[i]=snapshot[i];
            return true;
        }
        return false;
    }
    void invalidate(){ready_.store(false);}
private:
    std::atomic<std::uint32_t> sequence_{};
    std::atomic<bool> ready_{};
    std::array<std::atomic<std::uint32_t>,count> words_{};
};
}
