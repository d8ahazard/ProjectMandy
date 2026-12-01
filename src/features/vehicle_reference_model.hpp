#pragma once
#include <array>
#include <cstdint>
#include "vehicle_task_lookup.hpp"

namespace pm::features::vehicle {
// Original bookkeeping only. Native callbacks and Task payloads are never changed.
struct PhysicalStamp {
    std::uint64_t pointer{},pool{},items{},info{},model_info{},model{};
    std::uint32_t stride{},capacity{},index{},flags{},entity_id{};
    bool operator==(const PhysicalStamp&) const = default;
};
struct Correlation {
    std::uint64_t task{},expected_model{},observed_at{},tracked_at{},gc_group{};
    GcDomains gc_domains{};
    std::uint32_t creation_id{},script_thread{};
    PhysicalStamp physical{};
    bool observed{},tracked{},attempted{},poisoned{},resolved{};
    std::array<std::uint64_t,2> reference{};
};
class Correlations {
public:
    static constexpr std::size_t capacity=16;
    bool observe(std::uint64_t task,std::uint32_t creation,PhysicalStamp physical,std::uint64_t now) noexcept {
        if(!task||!physical.pointer||!physical.model)return false;
        auto* row=find(task);if(!row)row=empty(now);
        if(!row)return false;
        if(row->observed){if(row->creation_id!=creation||row->physical!=physical)row->poisoned=true;return !row->poisoned;}
        row->task=task;row->creation_id=creation;row->physical=physical;row->observed_at=now;row->observed=true;
        if(row->tracked&&row->expected_model!=physical.model)row->poisoned=true;
        return !row->poisoned;
    }
    int track(std::uint64_t task,std::uint64_t model,std::uint32_t thread,std::uint64_t now,std::uint64_t gc_group=0,GcDomains domains={}) noexcept {
        if(!task||!model||!thread)return 2;
        auto* row=find(task);if(!row)row=empty(now);if(!row)return 3;
        if(row->tracked)return row->expected_model==model&&!row->poisoned?0:4;
        if(row->observed&&(now<row->observed_at||now-row->observed_at>1000||row->physical.model!=model)){row->poisoned=true;return 4;}
        row->task=task;row->expected_model=model;row->script_thread=thread;row->tracked_at=now;row->gc_group=gc_group;row->gc_domains=domains;row->tracked=true;
        return row->poisoned?4:0;
    }
    Correlation* eligible(std::uint64_t task,std::uint32_t thread,std::uint64_t now) noexcept {
        // The host moves a script instance between OS threads. The plugin owns
        // the strong pin and invokes this API only from that script's callback.
        (void)thread;
        auto* row=find(task);if(!row||!row->tracked||row->poisoned||now<row->tracked_at||now-row->tracked_at>120000)return nullptr;
        return row;
    }
    bool claim(std::uint64_t task,std::uint32_t thread,std::uint64_t now,const PhysicalStamp& physical) noexcept {
        auto* row=eligible(task,thread,now);
        if(!row||!row->observed||row->attempted||row->physical!=physical)return false;
        row->attempted=true;return true;
    }
    void forget(std::uint64_t task,std::uint32_t thread) noexcept {(void)thread;if(auto* r=find(task);r&&r->tracked)*r={};}
    template<class Visit>void each_tracked(Visit visit) noexcept {for(auto& row:rows_)if(row.tracked&&!row.poisoned)visit(row);}
private:
    std::array<Correlation,capacity> rows_{};
    Correlation* find(std::uint64_t task) noexcept {for(auto& r:rows_)if(r.task==task)return &r;return nullptr;}
    Correlation* empty(std::uint64_t now) noexcept {for(auto& r:rows_){if(!r.task||(!r.tracked&&now>=r.observed_at&&now-r.observed_at>1000)){r={};return &r;}}return nullptr;}
};
}
