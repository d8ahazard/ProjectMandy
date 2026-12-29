// SPDX-License-Identifier: GPL-3.0-or-later
// Post-chase police heat and the identification icons (GTA VI 1.0.2.1).
// The record layout, the in-place search and the compare-and-swap design
// follow Kerosene (MIT, (c) 2026 ACDevkit and the Kerosene contributors),
// src/heat.cpp, from Gamen0ut's research (Kerosene pull request #62). The six
// heat tier hashes are the criminal-status values worldsmith by worldsmithh
// (GPL-3.0-or-later, core/src/wanted.rs) lists; only those values are used.
// This file is original; the memory primitives are supplied by the host.
#pragma once
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

namespace mandy {
inline constexpr std::array<std::uint32_t,6> kHeatTiers{0xDCE6E966u,0xB846A9F9u,0x79899614u,0x622EEB4Eu,0x5D81EFFBu,0x9326A70Cu};
inline constexpr std::uint32_t kHeatTierTag=0x6B1418B5u;
inline constexpr std::size_t kHeatPairOffset=0xC0,kHeatTierOffset=0xD0,kHeatRecordBytes=0xD8;
inline constexpr std::uintptr_t kHeatScanFrom=0x10000,kHeatScanTo=1ull<<40;  // includes high virtual title heaps. Skip gaps by region.
inline constexpr std::size_t kHeatChunk=0x10000;
inline constexpr int kHeatMaxRecords=32,kHeatMaxHits=64;
inline constexpr std::uint64_t kHeatScanLimitUs=60'000'000;  // a search that has not finished in 60 s gives up
inline constexpr std::uint32_t kHeatHideClothing=1,kHeatHideAppearance=2,kHeatHideVehicle=4,kHeatHideAll=7;
enum class HeatOp:int {Clear=1,Icons=2,Observe=3};
enum class HeatOutcome:std::uint32_t {None=0,Cleared,NothingToClear,IconsApplied,NoHeat,GaveUp,Faulted,Observed};
struct HeatStatus {
    std::uint32_t size{sizeof(HeatStatus)},version{1},scanning{},level{},records{},cleared{},top{},mask{},faulted{};
    HeatOutcome outcome{};std::uint64_t scanned{},serial{};
};
inline int heat_tier(std::uint32_t value){for(std::size_t i=0;i<kHeatTiers.size();++i)if(kHeatTiers[i]==value)return static_cast<int>(i)+1;return 0;}

// Memory contract (host: SEH-guarded, in place; tests: a fake buffer).
//   bool region(std::uintptr_t at,std::uintptr_t& end,bool& searchable)   false past the last region
//   int  scan(std::uintptr_t at,std::size_t bytes,std::uint32_t* hits,int max)   offsets of tier+tag pairs at 8-byte steps; -1 on fault
//   bool peek(std::uintptr_t at,void* out,std::size_t bytes)
//   int  swap32(std::uintptr_t at,std::uint32_t want,std::uint32_t put)   0 swapped, 1 value differed, 2 fault
//   std::uint64_t now_us()
template<class Memory> class HeatRecords {
public:
    // The range searched; the host keeps the default. Tests hand in their buffer.
    explicit HeatRecords(Memory& memory,std::uintptr_t from=kHeatScanFrom,std::uintptr_t to=kHeatScanTo):memory_(memory),from_(std::max(from,kHeatScanFrom)),to_(std::max(to,from_)){}
    // 0 applied or search started, 1 queued behind a running search, 2 off after a fault.
    int request(HeatOp op,std::uint32_t mask=0){
        if(faulted_)return 2;
        if(op==HeatOp::Observe){
            if(scanning_)return 1;
            forget_gone(false);cleared_=top_=0;start(false,false);return 0;
        }
        if(op==HeatOp::Icons)mask_=mask&kHeatHideAll;
        if(scanning_){(op==HeatOp::Clear?pending_clear_:pending_icons_)=true;return 1;}
        forget_gone(false);
        if(op==HeatOp::Clear){cleared_=top_=0;for(auto& record:records_)clear(record.at);start(true,false);return 0;}
        if(!records_.empty()){apply_icons();finish(HeatOutcome::IconsApplied);return 0;}
        start(false,true);return 0;
    }
    // Continues a search for at most budget_us; when idle, drops records whose heat ended.
    void step(std::uint64_t budget_us){
        if(faulted_)return;
        if(!scanning_){forget_gone(true);return;}
        const auto begin=memory_.now_us();
        std::uint32_t hits[kHeatMaxHits];
        while(scanning_&&cursor_<to_){
            if(found_.size()>=static_cast<std::size_t>(kHeatMaxRecords))break;
            if(cursor_>=region_end_){
                std::uintptr_t end{};bool searchable{};
                if(!memory_.region(cursor_,end,searchable)||end<=cursor_){cursor_=to_;break;}
                region_end_=std::min(end,to_);
                if(!searchable){cursor_=region_end_;continue;}
            }
            const auto bytes=static_cast<std::size_t>(std::min<std::uintptr_t>(kHeatChunk,region_end_-cursor_));
            const int n=memory_.scan(cursor_,bytes,hits,kHeatMaxHits);scanned_+=bytes;
            if(n<0)cursor_=region_end_;
            else{
                for(int k=0;k<n;++k){
                    if(cursor_+hits[k]<from_+kHeatTierOffset)continue;
                    const auto at=cursor_+hits[k]-kHeatTierOffset;
                    if(record(at)&&std::find(found_.begin(),found_.end(),at)==found_.end()&&found_.size()<static_cast<std::size_t>(kHeatMaxRecords))found_.push_back(at);
                }
                cursor_+=bytes;
            }
            if(memory_.now_us()-begin>=budget_us)break;
        }
        if(cursor_>=to_||found_.size()>=static_cast<std::size_t>(kHeatMaxRecords))complete();
        else if(memory_.now_us()-started_>=kHeatScanLimitUs){scanning_=false;pending_clear_=pending_icons_=false;finish(HeatOutcome::GaveUp);}
    }
    HeatStatus status(){
        HeatStatus out;out.scanning=scanning_;out.records=static_cast<std::uint32_t>(records_.size());out.cleared=cleared_;out.top=top_;
        out.mask=mask_;out.faulted=faulted_;out.outcome=outcome_;out.scanned=scanned_;out.serial=serial_;
        for(const auto& r:records_)out.level=std::max<std::uint32_t>(out.level,static_cast<std::uint32_t>(level(r.at)));
        return out;
    }
private:
    struct Part {std::size_t from,to;std::array<std::uint32_t,8> saved{};bool hidden{};};
    struct Record {std::uintptr_t at;Part face{0x10,0x30},outfit{0x30,0x3C},car{0x70,0x78};};
    bool record(std::uintptr_t at,std::uint32_t* tier=nullptr){
        if(at<kHeatScanFrom)return false;
        std::array<std::uint8_t,kHeatRecordBytes> b{};if(!memory_.peek(at,b.data(),b.size()))return false;
        std::uint32_t head[2],pair[2],t{},tag{};
        std::memcpy(head,b.data(),8);std::memcpy(pair,b.data()+kHeatPairOffset,8);std::memcpy(&t,b.data()+kHeatTierOffset,4);std::memcpy(&tag,b.data()+kHeatTierOffset+4,4);
        if(head[1]!=1||head[0]==0||head[0]>255||pair[1]==0||pair[1]>pair[0]||pair[0]>255||tag!=kHeatTierTag||!heat_tier(t))return false;
        if(tier)*tier=t;return true;
    }
    int level(std::uintptr_t at){std::uint32_t t{};return record(at,&t)?heat_tier(t):0;}
    bool swap(std::uintptr_t at,std::uint32_t want,std::uint32_t put){
        const int r=memory_.swap32(at,want,put);
        if(r==2){faulted_=true;scanning_=false;pending_clear_=pending_icons_=false;finish(HeatOutcome::Faulted);}
        return r==0;
    }
    void clear(std::uintptr_t at){
        std::uint32_t tier{};
        if(!faulted_&&record(at,&tier)&&swap(at+kHeatTierOffset,tier,0)){
            std::uint32_t after{};if(!memory_.peek(at+kHeatTierOffset,&after,sizeof(after))||after!=0)return;
            ++cleared_;top_=std::max<std::uint32_t>(top_,static_cast<std::uint32_t>(heat_tier(tier)));}
    }
    void hide(std::uintptr_t at,Part& p){
        if(p.hidden||faulted_)return;
        const auto n=(p.to-p.from)/4;std::array<std::uint32_t,8> now{};
        if(!memory_.peek(at+p.from,now.data(),n*4))return;
        for(std::size_t k=0;k<n&&!faulted_;++k)p.saved[k]=now[k]&&swap(at+p.from+4*k,now[k],0)?now[k]:0;
        p.hidden=true;
    }
    void show(std::uintptr_t at,Part& p){
        if(!p.hidden)return;
        for(std::size_t k=0;k<(p.to-p.from)/4&&!faulted_;++k)if(p.saved[k])swap(at+p.from+4*k,0,p.saved[k]);  // only where it is still erased
        p.hidden=false;
    }
    void apply_icons(){
        forget_gone(false);
        for(auto& r:records_){
            if(!record(r.at))continue;
            (mask_&kHeatHideAppearance)?hide(r.at,r.face):show(r.at,r.face);
            (mask_&kHeatHideClothing)?hide(r.at,r.outfit):show(r.at,r.outfit);
            (mask_&kHeatHideVehicle)?hide(r.at,r.car):show(r.at,r.car);
        }
    }
    // A record whose heat ended is dropped and never written again: the game
    // may have reused its memory. When every record is gone the icons are the
    // game's again for the next heat.
    void forget_gone(bool heat_ended){
        if(records_.empty())return;
        std::erase_if(records_,[&](const Record& r){return level(r.at)==0;});
        if(records_.empty()&&heat_ended)mask_=0;
    }
    void start(bool clear,bool icons){
        scanning_=true;pending_clear_=clear;pending_icons_=icons;cursor_=from_;region_end_=from_;found_.clear();scanned_=0;started_=memory_.now_us();
    }
    void complete(){
        scanning_=false;
        for(const auto at:found_)if(std::none_of(records_.begin(),records_.end(),[&](const Record& r){return r.at==at;})&&records_.size()<static_cast<std::size_t>(kHeatMaxRecords))records_.push_back(Record{at});
        found_.clear();
        // A cleared heat has no icons left to switch.
        if(!pending_clear_&&!pending_icons_){forget_gone(false);finish(HeatOutcome::Observed);return;}
        if(pending_clear_){pending_clear_=pending_icons_=false;for(auto& r:records_)clear(r.at);if(faulted_)return;forget_gone(true);finish(cleared_?HeatOutcome::Cleared:HeatOutcome::NothingToClear);}
        if(pending_icons_){
            pending_icons_=false;
            if(records_.empty()){mask_=0;finish(HeatOutcome::NoHeat);return;}
            apply_icons();if(!faulted_)finish(HeatOutcome::IconsApplied);
        }
    }
    void finish(HeatOutcome outcome){outcome_=outcome;++serial_;}
    Memory& memory_;std::uintptr_t from_,to_;std::vector<Record> records_;std::vector<std::uintptr_t> found_;
    bool scanning_{},pending_clear_{},pending_icons_{},faulted_{};std::uint32_t mask_{},cleared_{},top_{};
    std::uintptr_t cursor_{},region_end_{};std::uint64_t scanned_{},started_{},serial_{};HeatOutcome outcome_{};
};

// Host exports, resolved by the plugin.
struct LiveHeatPort {
    std::function<std::uint32_t()> capability;
    std::function<int(HeatOp,std::uint32_t)> request;
    std::function<void(std::uint64_t)> step;
    std::function<bool(HeatStatus&)> status;
};
struct LiveHeatResult {bool ok{};std::string message;};

// Menu side of the heat rows on the Wanted page; all start "wanted.heat.".
class LiveHeat {
public:
    void configure(LiveHeatPort port){port_=std::move(port);}
    void qualify(bool verified){qualified_=verified;}
    static bool owns(const std::string& id){return id.rfind("wanted.heat.",0)==0;}
    bool available()const{return qualified_&&port_.capability&&port_.request&&port_.step&&port_.status&&port_.capability()==1;}
    bool toggled(const std::string& id)const{const auto bit=mask_bit(id);return bit&&(status_.mask&bit);}
    std::string blocked(const std::string& id)const{
        if(status_.faulted)return "Heat switched off after a game fault; restart the game to use it again";
        if(!qualified_)return "Heat is not qualified for this process";
        if(!available())return "Heat is not available in this session (game build check)";
        (void)id;return {};
    }
    std::string suffix(const std::string& id)const{
        if(id=="wanted.heat.level")return status_.scanning?"searching":status_.level?std::to_string(status_.level):std::string("-");
        if(mask_bit(id))return toggled(id)?"HIDDEN":"shown";
        return {};
    }
    static std::string description(const std::string& id){
        if(id=="wanted.heat.level")return "The police search level after the stars are gone (red heat stars under the map), press Enter to check the current records.";
        if(id=="wanted.heat.clear")return "Ends the police search where the crime happened: finds the police records in memory (bounded search, a few ms per frame) and sets their heat to zero, as the game does when it says Heat cleared.";
        if(id=="wanted.heat.identity")return "The police forget your clothing, appearance and vehicle for this heat; the icons go while the search continues. The weapon icon is not stored.";
        if(id=="wanted.heat.clothing")return "Hidden: the police forget your shirt and trousers. Shown again: the saved values are written back. This heat only.";
        if(id=="wanted.heat.appearance")return "Hidden: the police forget your hair, face, hat and glasses. This heat only.";
        if(id=="wanted.heat.vehicle")return "Hidden: the police forget the vehicle they saw you in. This heat only.";
        return {};
    }
    LiveHeatResult activate(const std::string& id){
        if(const auto why=blocked(id);!why.empty())return {false,why};

        int r=2;
        if(id=="wanted.heat.level")r=port_.request(HeatOp::Observe,0);
        else if(id=="wanted.heat.clear")r=port_.request(HeatOp::Clear,0);
        else if(id=="wanted.heat.identity")r=port_.request(HeatOp::Icons,kHeatHideAll);
        else if(const auto bit=mask_bit(id))r=port_.request(HeatOp::Icons,status_.mask^bit);
        else return {false,"Unknown heat action"};
        seen_=status_.serial;refresh();
        if(r==2)return {false,"Heat switched off after a game fault"};
        if(!status_.scanning&&status_.serial!=seen_){seen_=status_.serial;return {status_.outcome!=HeatOutcome::Faulted,outcome_text()};}
        return {true,r==1?"Queued: still searching for the police records":"Searching for the police records..."};
    }
    // Drives the host search (about 4 ms per frame) and reports its outcome once.
    std::string advance(std::uint64_t now){
        if(!available())return {};
        if(status_.scanning)port_.step(4000);
        else if(now>=tick_at_){tick_at_=now+1000;if(!status_.records)return {};port_.step(0);}
        else return {};
        refresh();
        if(!status_.scanning&&status_.serial!=seen_){seen_=status_.serial;return outcome_text();}
        return {};
    }
    const HeatStatus& status()const{return status_;}
private:
    static std::uint32_t mask_bit(const std::string& id){return id=="wanted.heat.clothing"?kHeatHideClothing:id=="wanted.heat.appearance"?kHeatHideAppearance:id=="wanted.heat.vehicle"?kHeatHideVehicle:0u;}
    void refresh(){HeatStatus value{};if(port_.status&&port_.status(value))status_=value;}
    std::string outcome_text()const{
        const auto records=std::to_string(status_.records)+(status_.records==1?" police record":" police records");
        switch(status_.outcome){
            case HeatOutcome::Cleared:return "Heat cleared ("+std::to_string(status_.cleared)+" record(s), heat level "+std::to_string(status_.top)+")";
            case HeatOutcome::Observed:return status_.level?"Search heat "+std::to_string(status_.level)+" detected":"No matching heat record found";
            case HeatOutcome::NothingToClear:return "No matching heat record found. Red stars unconfirmed";
            case HeatOutcome::IconsApplied:return std::string("Clothing ")+(status_.mask&kHeatHideClothing?"hidden":"shown")+", appearance "+(status_.mask&kHeatHideAppearance?"hidden":"shown")+", vehicle "+(status_.mask&kHeatHideVehicle?"hidden":"shown")+" ("+records+")";
            case HeatOutcome::NoHeat:return "No heat: the icons only exist while the police are searching";
            case HeatOutcome::GaveUp:return "The search for police records did not finish in time; nothing was changed";
            case HeatOutcome::Faulted:return "Heat switched off after a game fault";
            case HeatOutcome::None:break;
        }
        return {};
    }
    LiveHeatPort port_;HeatStatus status_;bool qualified_{};std::uint64_t seen_{},tick_at_{};
};
}
