// SPDX-License-Identifier: GPL-3.0-or-later
// Story stats: criminal profile, Jason and Lucia's relationship and training
// levels, read from the game and set with read-back. Natives, fields and
// values follow Kerosene (MIT, (c) 2026 ACDevkit and the Kerosene
// contributors), src/criminal.cpp (lixiangwuxian #35, Gamen0ut #55; profile
// scores from oakboat/gta6master, MIT) and src/relationship.cpp (Gamen0ut #57;
// range method from oakboat/gta6master, MIT). Original implementation.
#pragma once
#include "host_abi.hpp"
#include "story_memory.hpp"
#include "training_levels.hpp"
#include <array>
#include <cmath>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace mandy {
constexpr std::uint32_t story_joaat(std::string_view text){
    std::uint32_t value=0;for(const char c:text){value+=static_cast<unsigned char>(c);value+=value<<10;value^=value>>6;}
    value+=value<<3;value^=value>>11;return value+(value<<15);
}
struct StoryQualification {bool criminal{},relationship{},training{};};
struct StoryOutcome {bool ok{};std::string message;};

// Criminal profile ("temperament"): a score per character from -100 to +10
// whose band is the profile, and a separate Irredeemable condition.
class CriminalProfile {
public:
    static constexpr std::uint64_t kGetScore=engine_hash("_0xDBC5FD94E329B1B7"),kSetScore=engine_hash("_0x4FA3A918D3A62600"),kGetProfile=engine_hash("_0x6FD083FFCF8D1155"),
        kGetCondition=engine_hash("_0x8E7E5529D775CC9F"),kSetCondition=engine_hash("_0xB99BA0E3611EFFBB");
    static constexpr std::uint32_t kKeys[2]{story_joaat("jason"),story_joaat("lucia")};
    static_assert(kKeys[0]==0x257E5BACu&&kKeys[1]==0x2FE5AF54u);
    static constexpr std::array<std::string_view,5> kNames{"Professional","Hardened","Violent","Psycho","Irredeemable"};
    static constexpr float kScores[4]{0.f,-26.f,-56.f,-85.f},kMinScore=-100.f,kMaxScore=10.f;
    static constexpr int kProfileValues[4]{7,5,4,2},kIrredeemable=4,kIrredeemableCondition=3;
    struct Reading {float score{};int condition{},pick{-1};bool valid{};};
    explicit CriminalProfile(NativePort& port):port_(port){}
    void qualify(bool value){qualified_=value;}
    std::string refusal()const{
        if(!qualified_)return "Current process criminal-profile natives are not qualified";
        for(const auto hash:{kGetScore,kSetScore,kGetProfile,kGetCondition,kSetCondition})if(!port_.available_hash(hash))return "Missing criminal-profile native";
        return {};
    }
    static int band(float score){return score>-11.f?0:score>-41.f?1:score>-71.f?2:3;}
    Reading read(int who){
        Reading r;if(who<0||who>1||!refusal().empty())return r;
        r.score=float_value(call(kGetScore,{kKeys[who]})[0]);r.condition=static_cast<std::int32_t>(call(kGetCondition,{kKeys[who]})[0]);
        if(!std::isfinite(r.score))return r;
        r.valid=true;
        if(r.condition==kIrredeemableCondition){r.pick=kIrredeemable;return r;}
        const auto profile=static_cast<std::int32_t>(call(kGetProfile,{kKeys[who]})[0]);
        for(int i=0;i<4;++i)if(kProfileValues[i]==profile){r.pick=i;return r;}
        r.pick=band(r.score);return r;
    }
    StoryOutcome set_profile(int who,int index){
        if(const auto why=refusal();!why.empty())return {false,why};
        if(index<0||index>kIrredeemable)return {false,"Unknown profile"};
        const auto before=read(who);if(!before.valid)return {false,"The criminal profile cannot be read right now"};
        if(before.pick==index)return {true,std::string(kNames[static_cast<std::size_t>(index)])+" already"};
        if(index==kIrredeemable)call(kSetCondition,{kKeys[who],static_cast<std::uint64_t>(kIrredeemableCondition)});
        else{
            if(before.condition!=0)call(kSetCondition,{kKeys[who],0});
            if(std::fabs(before.score-kScores[index])>=.5f)call(kSetScore,{kKeys[who],fslot(kScores[index])});
        }
        const auto after=read(who);
        if(after.valid&&after.pick==index)return {true,std::string(name(who))+" is now "+std::string(kNames[static_cast<std::size_t>(index)])};
        return {false,std::string(name(who))+"'s profile did not change (the game reports "+(after.valid&&after.pick>=0?std::string(kNames[static_cast<std::size_t>(after.pick)]):std::string("nothing readable"))+")"};
    }
    StoryOutcome set_score(int who,double requested){
        if(const auto why=refusal();!why.empty())return {false,why};
        if(!std::isfinite(requested))return {false,"Invalid score"};
        const float score=std::clamp(static_cast<float>(std::round(requested)),kMinScore,kMaxScore);
        const auto before=read(who);if(!before.valid)return {false,"The criminal profile cannot be read right now"};
        if(before.condition==kIrredeemableCondition)call(kSetCondition,{kKeys[who],0});
        if(std::fabs(before.score-score)>=.5f)call(kSetScore,{kKeys[who],fslot(score)});
        const auto after=read(who);
        if(after.valid&&std::fabs(after.score-score)<.5f&&after.condition!=kIrredeemableCondition)return {true,std::string(name(who))+"'s score is "+std::to_string(static_cast<int>(score))+" ("+std::string(kNames[static_cast<std::size_t>(after.pick)])+")"};
        return {false,std::string(name(who))+"'s score did not read back"};
    }
    static std::string_view name(int who){return who?"Lucia":"Jason";}
private:
    NativePort& port_;bool qualified_{};
    Slots call(std::uint64_t hash,std::initializer_list<std::uint64_t> args){return port_.call_hash(hash,std::span<const std::uint64_t>(args.begin(),args.size()));}
};

// Jason and Lucia's relationship, 0 to 100. The setter only moves it inside
// the range the story allows (+0x18C low, +0x188 high) and refuses while
// +0x190 or +0x191 is set. Outside that range the range is widened around the
// one call and put back at once; the value stays.
class Relationship {
public:
    static constexpr std::uint64_t kGet=engine_hash("_0x90E741FD01D39097"),kSet=engine_hash("_0xE511D254B392363D"),kGrade=engine_hash("_0x3F29BC097139E9E0");
    static constexpr std::uint32_t kObjectRva=0x0A94B7A8u,kHigh=0x188,kLow=0x18C,kHeld=0x190,kBlocked=0x191,kGradeField=0x194;
    // The setter's and the grade setter's reads of the object and its fields.
    static constexpr std::uint32_t kSetterSigRva=0x02851BDEu,kGradeSigRva=0x02853590u;
    static constexpr std::array<std::uint8_t,66> kSetterSig{0x48,0x8b,0x0d,0xc3,0x9b,0x0f,0x08,0x48,0x85,0xc9,0x0f,0x84,0x95,0x00,0x00,0x00,0x80,0xb9,0x90,0x01,0x00,0x00,0x00,0x0f,0x85,0x88,0x00,0x00,0x00,
        0x80,0xb9,0x91,0x01,0x00,0x00,0x00,0x75,0x7f,0x44,0x8b,0x81,0x8c,0x01,0x00,0x00,0x85,0xd2,0xbe,0xa5,0xb1,0x01,0xc4,0xbf,0x64,0x00,0x00,0x00,0x0f,0x45,0xf2,0x8b,0x91,0x88,0x01,0x00,0x00};
    static constexpr std::array<std::uint8_t,44> kGradeSig{0x48,0x8b,0x05,0x11,0x82,0x0f,0x08,0x48,0x85,0xc0,0x74,0x2b,0x80,0xb8,0x90,0x01,0x00,0x00,0x00,0x75,0x22,0x80,0xb8,0x91,0x01,0x00,0x00,0x00,0x75,0x19,
        0x39,0x88,0x94,0x01,0x00,0x00,0x74,0x11,0x89,0x88,0x94,0x01,0x00,0x00};
    static constexpr std::uint64_t kCheckAfterMs=250;
    struct Fields {std::uint64_t object{};std::int32_t high{},low{},grade{};std::uint8_t held{},blocked{};};
    explicit Relationship(NativePort& port):port_(port){}
    void configure(StoryMemory memory){memory_=std::move(memory);checked_=false;pending_.reset();}
    void qualify(bool value){if(qualified_!=value){qualified_=value;checked_=false;pending_.reset();}}
    static int grade_of(int points){return points<21?0:points<61?1:points<86?2:3;}
    std::string refusal()const{
        if(!qualified_)return "Current process relationship contracts are not qualified";
        if(faulted_)return "A relationship write could not be undone; it is off until restart";
        if(!checked_){refusal_=story_image_refusal(memory_);
            if(refusal_.empty()&&(!story_signature(memory_,kSetterSigRva,kSetterSig)||!story_signature(memory_,kGradeSigRva,kGradeSig)))refusal_="The game's relationship code is not the expected one";
            if(refusal_.empty())for(const auto hash:{kGet,kSet,kGrade})if(!port_.available_hash(hash)){refusal_="Missing relationship native";break;}
            checked_=true;}
        return refusal_;
    }
    std::optional<Fields> fields()const{
        if(!refusal().empty())return {};
        Fields f;if(!memory_.load(memory_.title+kObjectRva,f.object)||f.object<0x10000||f.object>=0x800000000000ull)return {};
        if(!memory_.load(f.object+kHigh,f.high)||!memory_.load(f.object+kLow,f.low)||!memory_.load(f.object+kHeld,f.held)||!memory_.load(f.object+kBlocked,f.blocked)||!memory_.load(f.object+kGradeField,f.grade))return {};
        if(f.low<0||f.high>100||f.low>f.high||f.held>1||f.blocked>1||f.grade<0||f.grade>3)return {};
        return f;
    }
    std::optional<float> value(){if(!refusal().empty())return {};const auto v=float_value(port_.call_hash(kGet,{})[0]);if(!std::isfinite(v))return {};return v;}
    bool pending()const{return pending_.has_value();}
    bool correction_due(std::uint64_t now)const{return pending_&&pending_->locked&&now>=pending_->due;}
    void cancel_correction(){if(pending_&&pending_->locked)pending_.reset();}
    StoryOutcome set(double requested,std::uint64_t now,std::uint64_t lock_owner=0){
        if(const auto why=refusal();!why.empty())return {false,why};
        if(pending_)return {false,"The last relationship change is still being checked"};
        if(!std::isfinite(requested))return {false,"Invalid relationship value"};
        const int points=std::clamp(static_cast<int>(std::lround(requested)),0,100);
        const auto f=fields();if(!f)return {false,"The relationship is not loaded right now"};
        if(f->held)return {false,"The story is holding the relationship right now; try again later"};
        const bool widen=points<f->low||points>f->high||f->blocked;
        if(lock_owner&&(widen||lock_owner!=f->object))return {false,"The story now controls the relationship"};
        if(widen&&!memory_.writable(f->object+kHigh,kBlocked+1-kHigh))return {false,"The relationship object is not plain writable memory; nothing was written"};
        const Fields open{f->object,std::max(points,f->high),std::min(points,f->low),f->grade,0,0};
        if(widen&&!apply(*f,open)){restore(open,*f);return {false,"The game changed the relationship range; nothing was set"};}
        try{port_.call_hash(kSet,std::array<std::uint64_t,2>{static_cast<std::uint64_t>(points),0});}catch(...){}
        if(widen&&!restore(open,*f)){faulted_=true;return {false,"The relationship range could not be put back; relationship edits are off until restart"};}
        pending_=Pending{points,f->object,now+kCheckAfterMs,lock_owner!=0};
        return {true,"Relationship "+std::to_string(points)+" submitted; checking"};
    }
    // Sets the matching grade once the value has settled, then reads both back.
    std::optional<StoryOutcome> advance(std::uint64_t now){
        if(!pending_||now<pending_->due)return {};
        const auto p=*pending_;pending_.reset();
        const auto f=fields();if(!f||f->object!=p.object)return StoryOutcome{false,"The relationship changed owner before it could be checked"};
        if(p.locked){
            const auto observed=value();
            if(f->held||f->blocked||p.points<f->low||p.points>f->high||!observed||std::fabs(*observed-p.points)>=.5f)
                return StoryOutcome{false,"The relationship changed while confirming the correction"};
        }
        const int grade=grade_of(p.points);
        if(f->grade!=grade&&!f->held){
            if(f->blocked&&!memory_.swap<std::uint8_t>(f->object+kBlocked,f->blocked,0))return StoryOutcome{false,"The relationship grade could not be set"};
            try{port_.call_hash(kGrade,std::array<std::uint64_t,1>{static_cast<std::uint64_t>(grade)});}catch(...){}
            if(f->blocked&&!memory_.swap<std::uint8_t>(f->object+kBlocked,0,f->blocked)){faulted_=true;return StoryOutcome{false,"The relationship block could not be put back; relationship edits are off until restart"};}
        }
        const auto now_value=value();const auto after=fields();
        if(now_value&&std::fabs(*now_value-static_cast<float>(p.points))<.5f&&after&&after->grade==grade)return StoryOutcome{true,"Relationship set to "+std::to_string(p.points)};
        return StoryOutcome{false,"The relationship did not change (it reads "+(now_value?std::to_string(static_cast<int>(std::lround(*now_value))):std::string("nothing"))+")"};
    }
private:
    struct Pending {int points{};std::uint64_t object{},due{};bool locked{};};
    NativePort& port_;StoryMemory memory_;bool qualified_{},faulted_{};mutable bool checked_{};mutable std::string refusal_;std::optional<Pending> pending_;
    bool apply(const Fields& from,const Fields& to){
        return (from.high==to.high||memory_.swap(from.object+kHigh,from.high,to.high))&&(from.low==to.low||memory_.swap(from.object+kLow,from.low,to.low))&&(from.blocked==to.blocked||memory_.swap(from.object+kBlocked,from.blocked,to.blocked));
    }
    // Puts back every field that still holds the widened value; true when all original values read back.
    bool restore(const Fields& widened,const Fields& original){
        std::int32_t high{},low{};std::uint8_t blocked{};const auto o=original.object;
        if(memory_.load(o+kHigh,high)&&high==widened.high&&high!=original.high)memory_.swap(o+kHigh,high,original.high);
        if(memory_.load(o+kLow,low)&&low==widened.low&&low!=original.low)memory_.swap(o+kLow,low,original.low);
        if(memory_.load(o+kBlocked,blocked)&&blocked==widened.blocked&&blocked!=original.blocked)memory_.swap(o+kBlocked,blocked,original.blocked);
        return memory_.load(o+kHigh,high)&&memory_.load(o+kLow,low)&&memory_.load(o+kBlocked,blocked)&&high==original.high&&low==original.low&&blocked==original.blocked;
    }
};

// Menu pages, cached readouts and value seeding for the trainer model.
class StoryStats {
public:
    struct Tick {std::string message;std::map<std::string,double> seeds;};
    explicit StoryStats(NativePort& port):criminal_(port),relationship_(port),training_(port){}
    void configure(StoryMemory memory){stop_locks();relationship_.configure(memory);training_.configure(std::move(memory));}
    void qualify(StoryQualification q){stop_locks();criminal_.qualify(q.criminal);relationship_.qualify(q.relationship);training_.qualify(q.training);next_=0;}
    template<class Pages,class Titles> void install(Pages& pages,Titles& titles){
        using R=typename Pages::mapped_type::value_type;using K=decltype(R::kind);
        auto row=[](std::string id,std::string label,K kind,bool experimental=false,double minimum=0,double maximum=0){R r{};r.id=std::move(id);r.label=std::move(label);r.kind=kind;r.experimental=experimental;r.minimum=minimum;r.maximum=maximum;r.step=1;return r;};
        pages["story"]={row("story.criminal","Criminal profile",K::Page),row("story.relationship","Relationship",K::Page),row("story.training","Training levels",K::Page)};
        titles["story"]="Story stats";titles["story.criminal"]="Criminal profile";titles["story.relationship"]="Relationship";titles["story.training"]="Training levels";
        pages["story.criminal"].clear();pages["story.training"].clear();
        for(int who=0;who<2;++who){
            const std::string w=key(who),name(CriminalProfile::name(who)),c="story.criminal."+w,t="story.training."+w;
            pages["story.criminal"].push_back(row(c,name,K::Page));titles[c]="Criminal profile / "+name;
            auto& rows=pages[c];rows={row(c+".now","Now",K::Info)};
            for(int i=0;i<5;++i)rows.push_back(row(c+".set."+std::to_string(i),"Make "+std::string(CriminalProfile::kNames[static_cast<std::size_t>(i)]),K::Action,true));
            rows.push_back(row(c+".score","Score (-100 Psycho to +10 Professional)",K::Number,false,CriminalProfile::kMinScore,CriminalProfile::kMaxScore));
            rows.push_back(row(c+".applyscore","Apply score",K::Action,true));
            rows.push_back(row(c+".lock","Lock current profile",K::Toggle,true));
            pages["story.training"].push_back(row(t,name,K::Page));titles[t]="Training levels / "+name;
            pages[t]={row(t+".now","Strength / cardio / focus",K::Info),row(t+".fitness","Max health / max stamina",K::Info),
                row(t+".strength","Strength level",K::Number,false,1,TrainingLevels::highest(who,TrainingLevels::Strength)+1),
                row(t+".cardio","Cardio level",K::Number,false,1,TrainingLevels::highest(who,TrainingLevels::Cardio)+1),
                row(t+".focus","Focus level",K::Number,false,1,TrainingLevels::highest(who,TrainingLevels::Focus)+1),
                row(t+".apply","Apply training levels",K::Action,true),row(t+".max","Max out training (level 4)",K::Action,true),
                row(t+".lock","Lock current training levels",K::Toggle,true)};
        }
        pages["story.relationship"]={row("story.relationship.now","Now",K::Info),row("story.relationship.target","Relationship (0 to 100)",K::Number,false,0,100),row("story.relationship.apply","Set relationship",K::Action,true),
            row("story.relationship.lock","Lock current relationship",K::Toggle,true)};
    }
    static std::string parent(const std::string& page){
        if(page=="story")return "character";
        if(page=="story.criminal"||page=="story.relationship"||page=="story.training")return "story";
        if(page.starts_with("story.criminal."))return "story.criminal";
        if(page.starts_with("story.training."))return "story.training";
        return {};
    }
    static bool lock_row(std::string_view id){return id.starts_with("story.")&&id.ends_with(".lock");}
    bool locked(const std::string& id)const{
        const int who=id.find(".lucia.")!=std::string::npos?1:0;
        if(id.starts_with("story.training."))return training_hold_[who].has_value();
        if(id.starts_with("story.criminal."))return profile_hold_[who].has_value();
        return id.starts_with("story.relationship.")&&relationship_hold_.has_value();
    }
    bool locks_active()const{
        return relationship_hold_||training_hold_[0]||training_hold_[1]||profile_hold_[0]||profile_hold_[1];
    }
    bool locks_due(std::uint64_t now)const{return locks_active()&&(now>=next_lock_||relationship_.correction_due(now));}
    void stop_locks(){
        profile_hold_={};training_hold_={};relationship_hold_.reset();relationship_.cancel_correction();
        next_lock_=0;paused_=relationship_paused_=false;
    }
    std::string blocked(const std::string& id)const{
        if(lock_row(id)){
            if(locked(id))return {};
            if(id.starts_with("story.criminal."))return criminal_.refusal();
            if(id.starts_with("story.relationship."))return relationship_.pending()?"Wait for the relationship change to finish":relationship_.refusal();
            if(const auto why=training_.refusal();!why.empty())return why;
            return training_.located(id.find(".lucia.")!=std::string::npos?1:0)?std::string{}:"Wait for training data";
        }
        if(locked(id)&&(id.ends_with(".apply")||id.ends_with(".applyscore")||id.ends_with(".max")||id.find(".set.")!=std::string::npos))
            return "Turn off this lock before changing its target";
        if(id.starts_with("story.criminal.")&&id.find(".set.")!=std::string::npos)return criminal_.refusal();
        if(id.ends_with(".applyscore"))return criminal_.refusal();
        if(id=="story.relationship.apply"){const auto why=relationship_.refusal();if(!why.empty())return why;return relationship_.pending()?"The last relationship change is still being checked":std::string{};}
        if(id.starts_with("story.training.")&&(id.ends_with(".apply")||id.ends_with(".max"))){
            const auto why=training_.refusal();if(!why.empty())return why;
            return training_.located(id.find(".lucia.")!=std::string::npos?1:0)?std::string{}:"Training data is not ready; wait on this page while it is found";
        }
        return {};
    }
    std::optional<std::string> suffix(const std::string& id)const{
        if(lock_row(id)){
            if(!locked(id))return "OFF";
            return paused_||(id=="story.relationship.lock"&&relationship_paused_)?"PAUSED":"ON";
        }
        const auto found=text_.find(id);if(found==text_.end())return {};return found->second;
    }
    std::string describe(const std::string& id)const{
        if(lock_row(id))return "Keep the current value between story missions. A training level correction resets that skill's workout progress. Unlock before editing. Turning off stops corrections and leaves the latest value in place.";
        if(id.ends_with(".now")&&id.starts_with("story.criminal."))return "The profile the game has for this character now, and its score.";
        if(id.find(".set.")!=std::string::npos)return "Sets this profile at once (pause menu and check-in screen follow); Irredeemable is the condition, and any other profile removes it.";
        if(id.ends_with(".applyscore"))return "Sets the exact score: above -11 Professional, -41 to -11 Hardened, -71 to -41 Violent, -100 to -71 Psycho.";
        if(id=="story.relationship.now")return "Jason and Lucia's relationship now (0 to 100) and the range the story currently allows.";
        if(id=="story.relationship.apply")return "Sets the relationship and its matching grade, even outside the story's current range; the game keeps moving it as you play.";
        if(id.ends_with(".apply")&&id.starts_with("story.training."))return "Writes the chosen levels; a changed level restarts its workout progress. Save and reload to refresh the visible body.";
        if(id.ends_with(".max"))return "Strength, cardio and focus at level 4 with progress at zero; max health and stamina go up with them.";
        if(id.starts_with("story.training.")&&id.ends_with(".now"))return "Levels as the Fitness app shows them; the record is searched for while this page is open.";
        return {};
    }
    template<class Number> std::optional<StoryOutcome> activate(const std::string& id,Number value_of,std::uint64_t now){
        if(const auto why=blocked(id);!why.empty())return StoryOutcome{false,why};
        std::optional<StoryOutcome> out;
        for(int who=0;who<2&&!out;++who){
            const std::string c="story.criminal."+key(who)+".",t="story.training."+key(who)+".";
            if(id.starts_with(c+"set."))out=criminal_.set_profile(who,id.back()-'0');
            else if(id==c+"applyscore")out=criminal_.set_score(who,value_of(c+"score"));
            else if(id==t+"apply")out=train(who,{value_of(t+"strength"),value_of(t+"cardio"),value_of(t+"focus")},false);
            else if(id==t+"max")out=train(who,{},true);
        }
        if(id=="story.relationship.apply")out=relationship_.set(value_of("story.relationship.target"),now);
        if(out)next_=0;
        return out;
    }
    StoryOutcome toggle_lock(const std::string& id,std::uint64_t now,bool safe){
        if(!lock_row(id))return {false,"Unknown lock"};
        const int who=id.find(".lucia.")!=std::string::npos?1:0;
        if(locked(id)){
            if(id.starts_with("story.criminal."))profile_hold_[who].reset();
            else if(id.starts_with("story.training."))training_hold_[who].reset();
            else{relationship_.cancel_correction();relationship_hold_.reset();}
            return {true,"Lock off. No further corrections."};
        }
        if(!safe)return {false,"Wait for free play and a verified mission check"};
        if(const auto why=blocked(id);!why.empty())return {false,why};
        if(id.starts_with("story.criminal.")){
            const auto current=criminal_.read(who);
            if(!lockable(current))return {false,"Cannot read the current profile"};
            profile_hold_[who]=current.pick;
        }else if(id.starts_with("story.training.")){
            TrainingLevels::Snapshot current;
            if(!training_.snapshot(who,current))return {false,"Cannot read the current levels"};
            training_hold_[who]=current;
        }else if(id=="story.relationship.lock"){
            const auto f=relationship_.fields();const auto value=relationship_.value();
            if(!f||f->held||f->blocked||!value||*value<f->low||*value>f->high)return {false,"Wait for the story to release the relationship"};
            relationship_paused_=false;
            relationship_hold_=RelationshipTarget{f->object,static_cast<int>(std::lround(*value))};
        }else return {false,"Unknown lock"};
        paused_=false;next_lock_=now+2000;
        return {true,"Current value locked during free play"};
    }
    Tick advance(std::uint64_t now,const std::string& page,bool safe=false){
        Tick tick;
        const bool correction=relationship_.correction_due(now);
        if(locks_due(now)){
            paused_=!safe;
            if(!safe)relationship_.cancel_correction();
            if(now>=next_lock_){
                next_lock_=now+2000;
                if(safe)tick.message=correct_locks(now);
            }
        }
        if(auto done=relationship_.advance(now)){
            if(correction&&!done->ok){relationship_hold_.reset();tick.message="Relationship lock off. "+done->message;}
            else if(!correction)tick.message=done->message;
            next_=0;
        }
        if(page!=page_){page_=page;seeded_.clear();next_=0;}
        if(!page.starts_with("story"))return tick;
        unsigned wanted=0;for(int who=0;who<2;++who)if(page=="story.training"||page=="story.training."+key(who))wanted|=1u<<who;
        const unsigned located=wanted?training_.advance(now,wanted):0;
        if(now<next_)return tick;
        next_=now+500;
        for(int who=0;who<2;++who){
            const std::string c="story.criminal."+key(who),t="story.training."+key(who);
            if(page==c){const auto r=criminal_.read(who);
                text_[c+".now"]=r.valid&&r.pick>=0?std::string(CriminalProfile::kNames[static_cast<std::size_t>(r.pick)])+" ("+std::to_string(static_cast<int>(std::lround(r.score)))+")":"unavailable";
                if(r.valid&&seed(c))tick.seeds[c+".score"]=std::clamp(static_cast<double>(std::lround(r.score)),-100.,10.);}
            if(wanted&(1u<<who)){
                TrainingLevels::Value s,k,f;const bool ready=(located&(1u<<who))&&training_.read(who,TrainingLevels::Strength,s)&&training_.read(who,TrainingLevels::Cardio,k)&&training_.read(who,TrainingLevels::Focus,f);
                text_[t+".now"]=ready?std::to_string(s.level+1)+" / "+std::to_string(k.level+1)+" / "+std::to_string(f.level+1):training_.refusal().empty()?"searching":"unavailable";
                if(ready&&seed(t)){tick.seeds[t+".strength"]=s.level+1;tick.seeds[t+".cardio"]=k.level+1;tick.seeds[t+".focus"]=f.level+1;}
                if(page==t){TrainingLevels::Fitness fit;text_[t+".fitness"]=training_.refusal().empty()&&training_.fitness(who,fit)?count_text(fit.max_health)+" / "+count_text(fit.max_stamina):"unavailable";}
            }
        }
        if(page=="story.relationship"){
            const auto v=relationship_.value();const auto f=relationship_.fields();
            text_["story.relationship.now"]=!v?"unavailable":f?std::to_string(static_cast<int>(std::lround(*v)))+" (story allows "+std::to_string(f->low)+"-"+std::to_string(f->high)+(f->held||f->blocked?", held":"")+")":std::to_string(static_cast<int>(std::lround(*v)));
            if(v&&!relationship_.pending()&&seed(page))tick.seeds["story.relationship.target"]=std::clamp(static_cast<double>(std::lround(*v)),0.,100.);
        }
        return tick;
    }
    CriminalProfile& criminal(){return criminal_;}
    Relationship& relationship(){return relationship_;}
    TrainingLevels& training(){return training_;}
private:
    struct RelationshipTarget {std::uint64_t owner;int points;};
    std::array<std::optional<int>,2> profile_hold_;
    std::array<std::optional<TrainingLevels::Snapshot>,2> training_hold_;
    std::optional<RelationshipTarget> relationship_hold_;
    std::uint64_t next_lock_{};bool paused_{},relationship_paused_{};
    static bool lockable(const CriminalProfile::Reading& r){
        return r.valid&&r.score>=CriminalProfile::kMinScore&&r.score<=CriminalProfile::kMaxScore&&
               (r.condition==0||r.condition==CriminalProfile::kIrredeemableCondition);
    }
    std::string correct_locks(std::uint64_t now){
        // At most one correction per interval. Never rebind a lock to a
        // replacement training record or widen a mission's relationship range.
        for(int who=0;who<2;++who){
            auto& profile=profile_hold_[who];
            if(profile){
                const auto current=criminal_.read(who);
                if(!lockable(current)){profile.reset();return "Profile lock off. Reading unavailable.";}
                if(current.pick!=*profile){
                    const auto result=criminal_.set_profile(who,*profile);
                    if(!result.ok){profile.reset();return "Profile lock off. "+result.message;}
                    return {};
                }
            }
            auto& training=training_hold_[who];
            if(training){
                TrainingLevels::Snapshot current;
                if(!training_.snapshot(who,current)||current.owner!=training->owner){
                    training.reset();return "Training lock off. Character record changed.";
                }
                for(std::size_t i=0;i<current.levels.size();++i)if(current.levels[i]!=training->levels[i]){
                    const auto result=training_.set_level(who,static_cast<TrainingLevels::Skill>(i),training->levels[i],training->owner);
                    if(!result.ok){training.reset();return "Training lock off. "+result.message;}
                    return {};
                }
            }
        }
        if(relationship_hold_&&!relationship_.pending()){
            const auto f=relationship_.fields();const auto value=relationship_.value();const auto target=*relationship_hold_;
            if(!f||!value||f->object!=target.owner||*value<0||*value>100){
                relationship_hold_.reset();return "Relationship lock off. Record changed.";
            }
            relationship_paused_=f->held||f->blocked||target.points<f->low||target.points>f->high;
            if(relationship_paused_)return {};
            if(std::fabs(*value-target.points)>=.5f||f->grade!=Relationship::grade_of(target.points)){
                const auto result=relationship_.set(target.points,now,target.owner);
                if(!result.ok){relationship_hold_.reset();return "Relationship lock off. "+result.message;}
            }
        }
        return {};
    }
    CriminalProfile criminal_;Relationship relationship_;TrainingLevels training_;
    std::map<std::string,std::string> text_;std::map<std::string,bool> seeded_;std::string page_;std::uint64_t next_{};
    static std::string key(int who){return who?"lucia":"jason";}
    static std::string count_text(int v){return v>=0?std::to_string(v):"-";}
    bool seed(const std::string& page){return !std::exchange(seeded_[page],true);}
    StoryOutcome train(int who,std::array<double,3> wanted,bool max_out){
        constexpr TrainingLevels::Skill skills[]{TrainingLevels::Strength,TrainingLevels::Cardio,TrainingLevels::Focus};
        int changed=0;
        for(int i=0;i<3;++i){
            TrainingLevels::Value now;if(!training_.read(who,skills[i],now))return {false,"Training data is not ready"};
            int level=max_out?std::max(now.level,TrainingLevels::kTopRegular):static_cast<int>(wanted[static_cast<std::size_t>(i)])-1;
            level=std::clamp(level,0,TrainingLevels::highest(who,skills[i]));
            if(level==now.level)continue;
            const auto done=training_.set_level(who,skills[i],level);if(!done.ok)return {false,done.message};++changed;
        }
        if(!changed)return {true,"Training already at those levels"};
        seeded_.erase("story.training."+key(who));
        return {true,std::string(CriminalProfile::name(who))+": training levels set; save and reload to refresh the visible body"};
    }
};
}
