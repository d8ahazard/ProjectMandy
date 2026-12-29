// SPDX-License-Identifier: GPL-3.0-or-later
// Jason's and Lucia's training record (the phone's Fitness app): strength,
// cardio and focus. Record layout, the story VM character map and the stat,
// muscle and reward follow-ups follow Kerosene (MIT, (c) 2026 ACDevkit and the
// Kerosene contributors), src/training_data.cpp: Daniel210191 (pull request
// #134), codeApe-7 (#160) and Syarx (#100, after worldsmith's values-only
// research). Original bounded search, compare-before-write and read-back.
#pragma once
#include "host_abi.hpp"
#include "story_memory.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <string>
#include <vector>

namespace mandy {
class TrainingLevels {
public:
    enum Skill:int {Strength,Cardio,Focus};
    struct Value {int level{},points{},sessions{};bool operator==(const Value&)const=default;};
    struct Fitness {int max_health{-1},max_stamina{-1},muscle{-1},weight{-1};};
    struct Outcome {bool ok{};std::string message;};
    static constexpr std::uint32_t kArenaBaseRva=0x0ABCE178u,kArenaSizeRva=0x0ABCE1B0u,kMapTypeRva=0x0ABC4750u;
    // The code that stores the arena base and size, and the map type's user.
    static constexpr std::uint32_t kArenaSetupSigRva=0x05B53DC5u,kMapTypeSigRva=0x0154DE0Bu;
    static constexpr std::array<std::uint8_t,44> kArenaSetupSig{0x48,0x89,0x05,0xac,0xa3,0x07,0x05,0x48,0xc1,0xee,0x10,0x48,0x8d,0x4e,0x01,0x48,0x89,0x35,0xa5,0xa3,0x07,0x05,
        0xc5,0xfc,0x11,0x05,0xa5,0xa3,0x07,0x05,0x48,0x89,0x3d,0xbe,0xa3,0x07,0x05,0x48,0x89,0x1d,0xbf,0xa3,0x07,0x05};
    static constexpr std::array<std::uint8_t,7> kMapTypeSig{0x48,0x8d,0x15,0x3e,0x69,0x67,0x09};
    static constexpr std::uint32_t kCharacters[2]{0x072b3ff4u,0xd058819fu}; // Jason, Lucia
    static constexpr std::uint32_t kScopes[2]{0x25350e5cu,0xb3634b85u};
    static constexpr std::uint64_t kCharacterId=engine_hash("_0x0CDE8ACB5D22736D"),kAttributeGet=engine_hash("_0x5BEA2E0B99571F5A"),kAttributeSet=engine_hash("_0xC9441974E6FA0BD7");
    static constexpr int kAttrWeight=14,kAttrMuscle=29,kAttrMaxHealth=30,kAttrMaxStamina=31,kAttrMax=1000;
    static constexpr int kTopRegular=3,kRewardPerLevel=10;
    static constexpr std::size_t kMaxArena=64u<<20,kChunk=64u<<10,kChunksPerAdvance=16;
    static constexpr int highest(int who,Skill skill){return who==1&&skill==Strength?4:3;}
    static constexpr bool allowed(int who,Skill skill,Value v){
        return v.level>=0&&v.level<=highest(who,skill)&&v.points>=0&&v.sessions>=0&&v.sessions<=(skill==Focus?0:3);
    }
    explicit TrainingLevels(NativePort& port):port_(port){}
    void configure(StoryMemory memory){memory_=std::move(memory);checked_=false;forget();}
    void qualify(bool value){if(qualified_!=value){qualified_=value;checked_=false;forget();}}
    std::string refusal()const{
        if(!qualified_)return "Current process training-record contracts are not qualified";
        if(faulted_)return "A training write could not be confirmed; training edits are off until restart";
        if(!checked_){refusal_=story_image_refusal(memory_);
            if(refusal_.empty()&&(!story_signature(memory_,kArenaSetupSigRva,kArenaSetupSig)||!story_signature(memory_,kMapTypeSigRva,kMapTypeSig)))refusal_="The game's story-VM code is not the expected one";
            if(refusal_.empty())for(const auto hash:{kCharacterId,kAttributeGet,kAttributeSet})if(!port_.available_hash(hash)){refusal_="Missing character-attribute native";break;}
            if(refusal_.empty())for(const auto name:{"STAT_ID_IS_VALID","STAT_ID_GET_INT","STAT_ID_SET_INT"})if(!port_.available(name)){refusal_=std::string("Missing native: ")+name;break;}
            checked_=true;}
        return refusal_;
    }
    bool located(int who)const{Record r;std::uint64_t field{};return who>=0&&who<2&&resolve(bound_[who],who,r,field);}
    // Bounded search of the story VM arena; 1 MiB per call while something is wanted.
    unsigned advance(std::uint64_t now,unsigned wanted){
        if(!refusal().empty()){forget();return 0;}
        const auto live=current_arena();
        if(live.base!=arena_.base||live.size!=arena_.size){forget();arena_=live;}
        if(!arena_.base)return 0;
        unsigned mask=0;Record r;std::uint64_t field{};
        for(int who=0;who<2;++who){if(resolve(bound_[who],who,r,field))mask|=1u<<who;else bound_[who]={};}
        if((!scan_&&!(wanted&~mask))||now<retry_at_)return mask;
        std::vector<std::uint64_t> chunk(kChunk/sizeof(std::uint64_t));
        for(std::size_t batch=0;batch<kChunksPerAdvance&&scan_<arena_.size;++batch){
            const auto bytes=std::min<std::uint64_t>(kChunk,arena_.size-scan_);const auto start=arena_.base+scan_;
            if(!memory_.read(start,chunk.data(),static_cast<std::size_t>(bytes))){forget();return 0;}
            for(std::size_t i=0;i<bytes/sizeof(std::uint64_t);++i)if(chunk[i]==arena_.map_type)inspect(start+i*sizeof(std::uint64_t));
            scan_+=bytes;
        }
        if(scan_<arena_.size)return mask;
        mask=0;
        for(int who=0;who<2;++who){bound_[who]=ambiguous_[who]?Binding{}:found_[who];if(resolve(bound_[who],who,r,field))mask|=1u<<who;found_[who]={};ambiguous_[who]=false;}
        scan_=0;missed_=(wanted&~mask)?std::min(missed_+1,5):0;
        retry_at_=now+std::min<std::uint64_t>(30000,2000ull<<std::max(0,missed_-1));
        return mask;
    }
    bool read(int who,Skill skill,Value& out)const{Record r;std::uint64_t field{};if(who<0||who>1||!resolve(bound_[who],who,r,field))return false;out=value_of(r,skill);return true;}
    struct Snapshot {std::uint64_t owner{};std::array<int,3> levels{};};
    bool snapshot(int who,Snapshot& out)const{
        if(who<0||who>1||!refusal().empty())return false;
        const auto live=current_arena();Record record;
        if(live.base!=arena_.base||live.size!=arena_.size||!resolve(bound_[who],who,record,out.owner))return false;
        out.levels={record.strength.level,record.cardio.level,record.focus_level};return true;
    }
    Outcome set_level(int who,Skill skill,int level,std::uint64_t owner=0){
        if(const auto why=refusal();!why.empty())return {false,why};
        if(level<0||level>highest(who,skill))return {false,"That level is outside the game's range"};
        Value old;if(!read(who,skill,old))return {false,"Training data is not ready; open the page and wait for the search"};
        if(old.level==level)return {true,"Already at that level"};
        return write(who,skill,{level,0,0},owner);
    }
    bool fitness(int who,Fitness& out){
        out={};const int id=character_id(who);if(id<0)return false;
        auto get=[&](int which){const int v=attribute(id,which);return v>=0&&v<=kAttrMax?v:-1;};
        out={get(kAttrMaxHealth),get(kAttrMaxStamina),get(kAttrMuscle),get(kAttrWeight)};
        return out.max_health>=0||out.max_stamina>=0||out.muscle>=0||out.weight>=0;
    }
    void forget(){arena_={};for(int who=0;who<2;++who){bound_[who]=found_[who]={};ambiguous_[who]=false;}scan_=0;retry_at_=0;missed_=0;}
private:
    struct Arena {std::uint64_t base{},size{},map_type{};bool contains(std::uint64_t p,std::uint64_t n)const{return base&&p>=base&&n<=size&&p-base<=size-n;}};
    struct Binding {std::uint64_t map{};unsigned slot{};};
    struct Record {std::uint32_t character;std::int32_t body,weight,weight_points;float weight_change;Value strength,cardio;std::int32_t focus_level,focus_points,update_stamp;};
    static_assert(sizeof(Value)==12&&sizeof(Record)==56&&offsetof(Record,strength)==20&&offsetof(Record,cardio)==32&&offsetof(Record,focus_level)==44);
    static constexpr std::size_t kHeader=40,kEntry=24,kOwner=0x58;
    NativePort& port_;StoryMemory memory_;bool qualified_{},faulted_{};mutable bool checked_{};mutable std::string refusal_;
    Arena arena_;Binding bound_[2]{},found_[2]{};bool ambiguous_[2]{};std::uint64_t scan_{},retry_at_{};int missed_{};
    template<class T> static T field_at(const std::uint8_t* bytes,std::size_t offset){T v{};std::memcpy(&v,bytes+offset,sizeof(v));return v;}
    Arena current_arena()const{
        std::uint64_t base{},size{};
        if(!memory_.load(memory_.title+kArenaBaseRva,base)||!memory_.load(memory_.title+kArenaSizeRva,size)||!base||size<4096||size>kMaxArena||base>UINT64_MAX-size||!memory_.writable(base,static_cast<std::size_t>(size)))return {};
        return {base,size,memory_.title+kMapTypeRva};
    }
    template<class T> bool load(std::uint64_t p,T& out)const{return arena_.contains(p,sizeof(T))&&memory_.read(p,&out,sizeof(T));}
    bool header(std::uint64_t p,std::uint32_t& capacity)const{
        std::uint8_t h[kHeader];if(!arena_.contains(p,kHeader)||!memory_.read(p,h,kHeader))return false;
        const auto count=field_at<std::uint32_t>(h,8);capacity=field_at<std::uint32_t>(h,12);
        return field_at<std::uint64_t>(h,0)==arena_.map_type&&field_at<std::uint64_t>(h,16)==kEntry&&count&&count<=capacity&&capacity<=256&&arena_.contains(p,kHeader+capacity*kEntry);
    }
    static Value value_of(const Record& r,Skill skill){return skill==Strength?r.strength:skill==Cardio?r.cardio:Value{r.focus_level,r.focus_points,0};}
    bool resolve(Binding b,int who,Record& r,std::uint64_t& field)const{
        std::uint32_t capacity{};std::uint8_t entry[kEntry],owner[kOwner];
        if(!b.map||!header(b.map,capacity)||b.slot>=capacity||!arena_.contains(b.map+kHeader+b.slot*kEntry,kEntry)||!memory_.read(b.map+kHeader+b.slot*kEntry,entry,kEntry))return false;
        const auto owner_at=field_at<std::uint64_t>(entry,16);
        if(field_at<std::uint64_t>(entry,8)!=kCharacters[who]||!arena_.contains(owner_at,kOwner)||!memory_.read(owner_at,owner,kOwner))return false;
        const auto physique=field_at<std::uint64_t>(owner,0x50);
        if(field_at<std::uint32_t>(owner,12)!=kCharacters[who]||field_at<std::uint32_t>(owner,16)!=static_cast<std::uint32_t>(who)||field_at<std::uint32_t>(owner,20)!=kScopes[who]||!arena_.contains(physique,8+sizeof(Record)))return false;
        field=physique+8;
        return load(field,r)&&r.character==kCharacters[who]&&allowed(who,Strength,r.strength)&&allowed(who,Cardio,r.cardio)&&r.weight>=0&&r.weight<=3&&r.body>=0&&r.body<=4*highest(who,Strength)+3&&r.focus_level>=0&&r.focus_level<=3&&r.focus_points>=0;
    }
    void inspect(std::uint64_t p){
        std::uint32_t capacity{};if(!header(p,capacity))return;
        std::vector<std::uint8_t> entries(capacity*kEntry);if(!memory_.read(p+kHeader,entries.data(),entries.size()))return;
        for(unsigned i=0;i<capacity;++i){
            const auto key=field_at<std::uint64_t>(entries.data(),i*kEntry+8);const int who=key==kCharacters[0]?0:key==kCharacters[1]?1:-1;if(who<0)continue;
            Binding candidate{p,i};Record r;std::uint64_t at{},previous{};
            if(!resolve(candidate,who,r,at))continue;
            if(found_[who].map&&(!resolve(found_[who],who,r,previous)||previous!=at))ambiguous_[who]=true;
            found_[who]=candidate;
        }
    }
    template<class T> bool replace(std::uint64_t at,const T& before,const T& after){return arena_.contains(at,sizeof(T))&&memory_.swap(at,before,after);}
    bool replace_value(std::uint64_t at,Skill skill,const Value& before,const Value& after){
        if(skill!=Focus)return replace(at,before,after);
        return replace(at,std::array<std::int32_t,2>{before.level,before.points},std::array<std::int32_t,2>{after.level,after.points});
    }
    Outcome write(int who,Skill skill,Value desired,std::uint64_t owner){
        Record r;std::uint64_t base{};const auto live=current_arena();
        if(live.base!=arena_.base||live.size!=arena_.size||!allowed(who,skill,desired)||!resolve(bound_[who],who,r,base)||(owner&&base!=owner))return {false,"Training data changed; wait for it to be found again"};
        const auto old=value_of(r,skill);
        const auto at=base+(skill==Strength?offsetof(Record,strength):skill==Cardio?offsetof(Record,cardio):offsetof(Record,focus_level));
        if(!replace_value(at,skill,old,desired))return {false,"The game changed the training record; nothing was written"};
        if(skill==Strength){
            const std::int32_t shape=std::min(16,4*desired.level+r.weight);
            if(shape!=r.body&&!replace(base+offsetof(Record,body),r.body,shape)){
                if(!replace_value(at,skill,desired,old))faulted_=true;
                return {false,"The body type could not be updated; the level was put back"};
            }
        }
        sync_stat(who,skill,desired.level);
        if(skill==Strength)sync_muscle(who,desired.level);
        sync_reward(who,skill,old.level,desired.level);
        Value verify;if(!read(who,skill,verify)||!(verify==desired)){faulted_=true;return {false,"The training level did not read back; training edits are off until restart"};}
        return {true,"Level "+std::to_string(desired.level+1)+" set"};
    }
    void sync_stat(int who,Skill skill,int level){
        alignas(16) std::uint32_t id[4]{0x29bf0deeu,skill==Strength?0xba36579au:skill==Cardio?0x151fa137u:0xe391e9e5u,kScopes[who],~0u};
        alignas(16) std::int64_t old=-1;const auto key=reinterpret_cast<std::uint64_t>(id);
        if(port_.call("STAT_ID_IS_VALID",{key})[0]&0xff&&port_.call("STAT_ID_GET_INT",{key,reinterpret_cast<std::uint64_t>(&old)})[0]&0xff&&static_cast<int>(old)!=level)
            port_.call("STAT_ID_SET_INT",{key,static_cast<std::uint64_t>(level)});
    }
    int character_id(int who){
        if(who<0||who>1||!port_.available_hash(kCharacterId)||!port_.available_hash(kAttributeGet)||!port_.available_hash(kAttributeSet))return -1;
        const auto id=static_cast<std::int32_t>(port_.call_hash(kCharacterId,std::array<std::uint64_t,1>{kCharacters[who]})[0]);return id<0?-1:id;
    }
    int attribute(int id,int which){return static_cast<std::int32_t>(port_.call_hash(kAttributeGet,std::array<std::uint64_t,2>{static_cast<std::uint64_t>(id),static_cast<std::uint64_t>(which)})[0]);}
    void set_attribute(int id,int which,int rank){if(attribute(id,which)!=rank)port_.call_hash(kAttributeSet,std::array<std::uint64_t,3>{static_cast<std::uint64_t>(id),static_cast<std::uint64_t>(which),static_cast<std::uint64_t>(rank)});}
    void sync_muscle(int who,int level){
        constexpr int look[]{40,60,80,90,100}; // Lucia's index 4 is her one special body
        const int id=character_id(who);if(id<0||level<0||level>highest(who,Strength))return;
        const int old=attribute(id,kAttrMuscle);if(old<0||old>100)return;
        set_attribute(id,kAttrMuscle,who==0&&level==kTopRegular?100:look[level]);
    }
    // A level set here skips the game's settlement and its reward item: +10 to
    // max health per regular strength level, +10 max stamina per cardio level.
    void sync_reward(int who,Skill skill,int from,int to){
        if(skill==Focus)return;const int steps=std::min(to,kTopRegular)-std::min(from,kTopRegular);if(!steps)return;
        const int id=character_id(who);if(id<0)return;const int which=skill==Strength?kAttrMaxHealth:kAttrMaxStamina;
        const int old=attribute(id,which);if(old<1||old>kAttrMax)return;
        set_attribute(id,which,std::clamp(old+steps*kRewardPerLevel,1,kAttrMax));
    }
};
}
