// SPDX-License-Identifier: GPL-3.0-or-later
// Original bounded, once-only request ledger. The caller supplies serialization.
#pragma once
#include "../trainer/player_handoff_schedule.hpp"
#include <array>
#include <cstring>
#include <cmath>
#include <optional>
namespace pm::features::handoff {
using Request=mandy::PlayerHandoffScheduleRequest;
using Receipt=mandy::PlayerHandoffScheduleReceipt;
using State=mandy::PlayerHandoffScheduleState;
enum Reason:std::uint32_t {None=0,Malformed=1,Process=2,Busy=3,Correlation=4,Deadline=5,Identity=6,Unavailable=7,EngineFault=8,VanillaPending=9};
// The original global is in the PE's zero-filled data tail. Static title-map
// hook installation may precede native linking; mutation never may.
inline bool native_base_admitted(std::uint64_t value,std::uint64_t title,bool installing){return title>=0x10000&&title<0x800000000000ull&&(value==title||(installing&&value==0));}
inline bool canonical_persona(std::uint32_t value){return value==0xd058819f||value==0x072b3ff4;}
inline bool fresh_pose(const std::array<float,4>& a,const std::array<float,4>& b){double distance{};for(unsigned i=0;i<3;++i){if(!std::isfinite(a[i])||!std::isfinite(b[i]))return false;const double d=static_cast<double>(a[i])-b[i];distance+=d*d;}return distance<=0.25;}
inline bool same(const Request& a,const Request& b){return a.size==b.size&&a.version==b.version&&a.process_token==b.process_token&&a.correlation==b.correlation&&a.expected_actor.lo==b.expected_actor.lo&&a.expected_actor.hi==b.expected_actor.hi&&a.expected_model==b.expected_model&&a.expected_index==b.expected_index&&a.expected_persona==b.expected_persona&&a.target.lo==b.target.lo&&a.target.hi==b.target.hi&&a.target_model==b.target_model&&a.flags[0]==b.flags[0]&&a.flags[1]==b.flags[1]&&a.flags[2]==b.flags[2]&&a.target_persona==b.target_persona;}
inline bool valid(const Request& r){return r.size==sizeof(r)&&r.version==1&&r.process_token&&r.correlation&&r.expected_actor&&r.target&&(r.expected_actor.lo!=r.target.lo||r.expected_actor.hi!=r.target.hi)&&r.expected_model&&r.target_model&&r.expected_index==0&&r.flags[0]<=1&&r.flags[1]<=1&&r.flags[2]<=1&&(!r.target_persona||canonical_persona(r.target_persona));}
class Queue {
public:
    struct Row {Request request{};Receipt receipt{};std::uint64_t deadline{};};
    explicit Queue(std::uint64_t process=0):process_(process){}
    Receipt reject(const Request& r,Reason why)const{Receipt x;x.process_token=r.process_token;x.correlation=r.correlation;x.state=State::Refused;x.reason=why;return x;}
    Receipt submit(const Request& r,std::uint64_t now){
        if(!valid(r))return reject(r,Malformed);
        if(r.process_token!=process_)return reject(r,Process);
        for(const auto& row:rows_)if(row&&row->request.correlation==r.correlation)return same(row->request,r)?row->receipt:reject(r,Correlation);
        expire(now);
        if(active())return reject(r,Busy);
        if(r.correlation<=high_water_)return reject(r,Correlation);
        high_water_=r.correlation;auto& row=rows_[next_];row=Row{};row->request=r;row->receipt.process_token=r.process_token;row->receipt.correlation=r.correlation;row->receipt.state=State::Pending;row->deadline=now+15000;current_=next_;next_=(next_+1)%rows_.size();return row->receipt;
    }
    std::optional<Receipt> status(std::uint64_t process,std::uint64_t correlation,std::uint64_t now){
        if(process!=process_)return {};expire(now);
        for(const auto& row:rows_)if(row&&row->request.correlation==correlation)return row->receipt;
        return {};
    }
    bool pending(std::uint64_t now){expire(now);return current()&&current()->receipt.state==State::Pending;}
    bool active()const{const auto* row=current();return row&&(row->receipt.state==State::Pending||row->receipt.state==State::Executing||row->receipt.state==State::Unknown);}
    std::optional<Request> claim(std::uint64_t now){if(!pending(now))return {};auto& row=*current();row.receipt.state=State::Executing;return row.request;}
    void finish(std::uint64_t correlation,State state,Reason reason=None,bool value=false){auto* row=current();if(!row||row->request.correlation!=correlation||row->receipt.state!=State::Executing)return;if(state!=State::Returned&&state!=State::Refused&&state!=State::Unknown)return;row->receipt.state=state;row->receipt.reason=reason;row->receipt.value=value?1u:0u;}
    void stop(){if(auto* row=current();row&&row->receipt.state==State::Pending){row->receipt.state=State::Refused;row->receipt.reason=Unavailable;}}
private:
    std::uint64_t process_{},high_water_{};std::array<std::optional<Row>,64> rows_{};std::size_t current_{},next_{};
    Row* current(){return rows_[current_]?&*rows_[current_]:nullptr;}
    const Row* current()const{return rows_[current_]?&*rows_[current_]:nullptr;}
    void expire(std::uint64_t now){if(auto* row=current();row&&row->receipt.state==State::Pending&&now>=row->deadline){row->receipt.state=State::Refused;row->receipt.reason=Deadline;}}
};
}
