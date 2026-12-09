// Cached display evidence only. It never authorizes an engine mutation.
#pragma once
#include <cstdint>
#include <optional>

namespace mandy {
struct QualificationKey {
    std::uint64_t process{},generation{},abi{};
    bool operator==(const QualificationKey&)const=default;
};
template<class T> class PassiveQualificationCache {
public:
    const T* find(QualificationKey key,std::uint64_t now,std::uint64_t ttl)const{
        return value_&&key.process&&key.generation&&key==key_&&now>=at_&&now-at_<ttl?&*value_:nullptr;
    }
    void store(QualificationKey key,std::uint64_t now,T value){key_=key;at_=now;value_=value;}
    void invalidate(){value_.reset();}
private:
    QualificationKey key_{};std::uint64_t at_{};std::optional<T> value_;
};
}
