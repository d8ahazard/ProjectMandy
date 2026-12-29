// Invented in-memory fixtures only; no game bytes beyond the reviewed signatures.
#include "../src/trainer/story_stats.hpp"
#include "../src/trainer/timed_weather.hpp"
#include "../src/trainer/mission_scripts.hpp"
#include <iostream>
#include <map>
#include <set>
#include <stdexcept>
#include <vector>
using namespace mandy;
unsigned checks{};void check(bool value,const char* message){++checks;if(!value)throw std::runtime_error(message);}
constexpr std::uint64_t kTitle=0x140000000ull,kObject=0x300000000ull,kArena=0x200000000ull,kArenaBytes=0x20000;

struct Space {
    std::map<std::uint64_t,std::vector<std::uint8_t>> regions;std::set<std::uint64_t> fixed;unsigned writes{};bool refuse{};
    std::uint8_t* at(std::uint64_t address,std::size_t size){
        auto it=regions.upper_bound(address);if(it==regions.begin())return nullptr;--it;
        if(address<it->first||address-it->first+size>it->second.size())return nullptr;return it->second.data()+(address-it->first);
    }
    void region(std::uint64_t base,std::size_t size,bool writable=true){regions[base].assign(size,0);if(!writable)fixed.insert(base);}
    template<class T> void put(std::uint64_t address,const T& value){std::memcpy(at(address,sizeof(T)),&value,sizeof(T));}
    template<class T> T get(std::uint64_t address){T value{};std::memcpy(&value,at(address,sizeof(T)),sizeof(T));return value;}
    template<std::size_t N> void sig(std::uint32_t rva,const std::array<std::uint8_t,N>& bytes){region(kTitle+rva,N,false);std::memcpy(at(kTitle+rva,N),bytes.data(),N);}
    StoryMemory memory(){
        StoryMemory m;m.title=kTitle;
        m.read=[this](std::uint64_t a,void* out,std::size_t n){auto* p=at(a,n);if(!p)return false;std::memcpy(out,p,n);return true;};
        m.exchange=[this](std::uint64_t a,const void* expected,const void* desired,std::size_t n){auto* p=at(a,n);if(!p||refuse||std::memcmp(p,expected,n))return false;std::memcpy(p,desired,n);++writes;return true;};
        m.writable=[this](std::uint64_t a,std::size_t n){if(!at(a,n))return false;return !fixed.contains(std::prev(regions.upper_bound(a))->first);};
        return m;
    }
    Space(){
        region(kTitle,0x1000,false);put<std::uint32_t>(kTitle+0x3c,0x100);put<std::uint32_t>(kTitle+0x108,kStoryImageStamp);put<std::uint32_t>(kTitle+0x100+0x50,kStoryImageSize);
        sig(Relationship::kSetterSigRva,Relationship::kSetterSig);sig(Relationship::kGradeSigRva,Relationship::kGradeSig);
        sig(TrainingLevels::kArenaSetupSigRva,TrainingLevels::kArenaSetupSig);sig(TrainingLevels::kMapTypeSigRva,TrainingLevels::kMapTypeSig);
        region(kTitle+Relationship::kObjectRva,8,false);put(kTitle+Relationship::kObjectRva,kObject);
        region(kObject,0x200);put<std::int32_t>(kObject+Relationship::kHigh,69);put<std::int32_t>(kObject+Relationship::kLow,22);put<std::int32_t>(kObject+Relationship::kGradeField,1);
        region(kTitle+TrainingLevels::kArenaBaseRva,8,false);region(kTitle+TrainingLevels::kArenaSizeRva,8,false);
        put(kTitle+TrainingLevels::kArenaBaseRva,kArena);put<std::uint64_t>(kTitle+TrainingLevels::kArenaSizeRva,kArenaBytes);region(kArena,kArenaBytes);
    }
    // One character map with both leads; record = {character, body, weight, ..., strength, cardio, focus}.
    void map(std::uint64_t at,std::uint64_t owner_base){
        put<std::uint64_t>(at,kTitle+TrainingLevels::kMapTypeRva);put<std::uint32_t>(at+8,2);put<std::uint32_t>(at+12,4);put<std::uint64_t>(at+16,24);
        for(int who=0;who<2;++who){
            const auto entry=at+40+who*24,owner=owner_base+who*0x1000,physique=owner+0x200,record=physique+8;
            put<std::uint64_t>(entry+8,TrainingLevels::kCharacters[who]);put<std::uint64_t>(entry+16,owner);
            put<std::uint32_t>(owner+12,TrainingLevels::kCharacters[who]);put<std::uint32_t>(owner+16,static_cast<std::uint32_t>(who));put<std::uint32_t>(owner+20,TrainingLevels::kScopes[who]);put<std::uint64_t>(owner+0x50,physique);
            put<std::uint32_t>(record,TrainingLevels::kCharacters[who]);put<std::int32_t>(record+4,4*1+1);put<std::int32_t>(record+8,1);
            put(record+20,TrainingLevels::Value{1,30,2});put(record+32,TrainingLevels::Value{0,5,1});put<std::int32_t>(record+44,2);put<std::int32_t>(record+48,10);
        }
    }
    std::uint64_t record(std::uint64_t owner_base,int who){return owner_base+who*0x1000+0x208;}
};

struct Port:NativePort {
    Space& space;float score[2]{-30.f,-90.f};int condition[2]{};bool ignore_score{};float relationship{40};bool move_range{};
    int attributes[2][40]{};std::int64_t stat{-1};unsigned stat_sets{},calls{};
    explicit Port(Space& s):space(s){for(auto& who:attributes){who[TrainingLevels::kAttrMaxHealth]=100;who[TrainingLevels::kAttrMaxStamina]=100;who[TrainingLevels::kAttrMuscle]=60;}}
    bool available(std::string_view)const override{return true;}
    bool available_hash(std::uint64_t)const override{return true;}
    static int who_of(std::uint64_t key){return key==CriminalProfile::kKeys[1]||key==TrainingLevels::kCharacters[1]?1:0;}
    Slots call(std::string_view name,std::initializer_list<std::uint64_t> values)override{
        ++calls;std::vector<std::uint64_t> a(values);Slots out{};
        if(name=="STAT_ID_IS_VALID")out[0]=1;
        else if(name=="STAT_ID_GET_INT"){std::memcpy(reinterpret_cast<void*>(a[1]),&stat,sizeof(stat));out[0]=1;}
        else if(name=="STAT_ID_SET_INT"){stat=static_cast<std::int64_t>(a[1]);++stat_sets;out[0]=1;}
        return out;
    }
    Slots call_hash(std::uint64_t hash,std::span<const std::uint64_t> a)override{
        ++calls;Slots out{};
        if(hash==CriminalProfile::kGetScore)out[0]=fslot(score[who_of(a[0])]);
        else if(hash==CriminalProfile::kSetScore){if(!ignore_score)score[who_of(a[0])]=float_value(a[1]);}
        else if(hash==CriminalProfile::kGetProfile){const int b=CriminalProfile::band(score[who_of(a[0])]);out[0]=static_cast<std::uint64_t>(CriminalProfile::kProfileValues[b]);}
        else if(hash==CriminalProfile::kGetCondition)out[0]=static_cast<std::uint64_t>(condition[who_of(a[0])]);
        else if(hash==CriminalProfile::kSetCondition)condition[who_of(a[0])]=static_cast<int>(a[1]);
        else if(hash==Relationship::kGet)out[0]=fslot(relationship);
        else if(hash==Relationship::kSet){
            check(a.size()==2&&a[1]==0,"relationship setter takes points and zero");
            if(space.get<std::uint8_t>(kObject+Relationship::kHeld)||space.get<std::uint8_t>(kObject+Relationship::kBlocked))return out;
            const int low=space.get<std::int32_t>(kObject+Relationship::kLow),high=space.get<std::int32_t>(kObject+Relationship::kHigh);
            relationship=static_cast<float>(std::min(100,std::min(high,std::max(low,static_cast<int>(a[0])))));
            if(move_range)space.put<std::int32_t>(kObject+Relationship::kHigh,95);
        }
        else if(hash==Relationship::kGrade){
            if(!space.get<std::uint8_t>(kObject+Relationship::kHeld)&&!space.get<std::uint8_t>(kObject+Relationship::kBlocked))space.put<std::int32_t>(kObject+Relationship::kGradeField,static_cast<std::int32_t>(a[0]));
        }
        else if(hash==TrainingLevels::kCharacterId)out[0]=static_cast<std::uint64_t>(who_of(a[0])+10);
        else if(hash==TrainingLevels::kAttributeGet)out[0]=static_cast<std::uint64_t>(attributes[a[0]-10][a[1]]);
        else if(hash==TrainingLevels::kAttributeSet)attributes[a[0]-10][a[1]]=static_cast<int>(a[2]);
        return out;
    }
};

enum class TestKind {Page,Action,Toggle,Number,Info};
struct TestRow {std::string id,label;TestKind kind{TestKind::Action};std::vector<std::string> natives;bool experimental{};std::string unavailable;double minimum{},maximum{},step{1};};

void criminal(){
    Space space;Port port(space);CriminalProfile profile(port);
    check(!profile.refusal().empty()&&!profile.set_profile(0,0).ok&&port.calls==0,"unqualified criminal profile makes no native call");
    profile.qualify(true);
    check(profile.read(0).pick==1&&profile.read(1).pick==3,"profiles follow the game's own profile value");
    auto done=profile.set_profile(0,0);check(done.ok&&port.score[0]==0.f&&profile.read(0).pick==0,"Professional sets score 0 and reads back");
    done=profile.set_profile(1,4);check(done.ok&&port.condition[1]==3&&profile.read(1).pick==4,"Irredeemable is the condition");
    done=profile.set_profile(1,2);check(done.ok&&port.condition[1]==0&&port.score[1]==-56.f,"another profile removes Irredeemable and sets its score");
    done=profile.set_score(0,25);check(done.ok&&port.score[0]==10.f,"score is capped at +10");
    done=profile.set_score(0,-250);check(done.ok&&port.score[0]==-100.f,"score is capped at -100");
    port.ignore_score=true;done=profile.set_profile(0,1);check(!done.ok&&done.message.find("did not change")!=std::string::npos,"a refused change is reported from read-back");
}

void relationship(){
    Space space;Port port(space);Relationship rel(port);rel.configure(space.memory());
    check(!rel.refusal().empty()&&!rel.set(50,0).ok,"unqualified relationship refuses");
    rel.qualify(true);check(rel.refusal().empty(),"qualified relationship with matching image and code");
    auto done=rel.set(50,0);check(done.ok&&space.writes==0&&port.relationship==50.f,"in-range value uses the native without memory writes");
    check(!rel.advance(100),"read-back waits for the value to settle");
    auto checked=rel.advance(300);check(checked&&checked->ok,"in-range value and grade read back");
    done=rel.set(90,1000);check(done.ok&&port.relationship==90.f,"out-of-range value is set through a widened range");
    check(space.get<std::int32_t>(kObject+Relationship::kHigh)==69&&space.get<std::int32_t>(kObject+Relationship::kLow)==22,"story range is put back at once");
    checked=rel.advance(1300);check(checked&&checked->ok&&space.get<std::int32_t>(kObject+Relationship::kGradeField)==3,"grade follows the value");
    space.put<std::uint8_t>(kObject+Relationship::kBlocked,1);const auto writes=space.writes;
    done=rel.set(30,2000);check(done.ok&&port.relationship==30.f&&space.get<std::uint8_t>(kObject+Relationship::kBlocked)==1&&space.writes>writes,"block byte is cleared around the call and restored");
    checked=rel.advance(2300);check(checked&&checked->ok&&space.get<std::int32_t>(kObject+Relationship::kGradeField)==1&&space.get<std::uint8_t>(kObject+Relationship::kBlocked)==1,"grade under a block restores the block");
    space.put<std::uint8_t>(kObject+Relationship::kBlocked,0);space.put<std::uint8_t>(kObject+Relationship::kHeld,1);
    done=rel.set(60,3000);check(!done.ok&&port.relationship==30.f,"held relationship is left alone");
    space.put<std::uint8_t>(kObject+Relationship::kHeld,0);space.put<std::int32_t>(kObject+Relationship::kLow,200);
    check(!rel.fields()&&!rel.set(60,3100).ok,"insane fields are never written");
    space.put<std::int32_t>(kObject+Relationship::kLow,22);space.refuse=true;
    done=rel.set(95,3200);check(!done.ok&&space.get<std::int32_t>(kObject+Relationship::kHigh)==69,"failed compare leaves the range");
    space.refuse=false;port.move_range=true;
    done=rel.set(99,3300);check(!done.ok&&!rel.refusal().empty()&&rel.refusal().find("restart")!=std::string::npos,"a range the game moved during the call faults the feature off");
    {Space bad;bad.at(kTitle+Relationship::kSetterSigRva,1)[0]^=1;Port p(bad);Relationship r(p);r.configure(bad.memory());r.qualify(true);check(!r.refusal().empty()&&!r.set(50,0).ok,"changed setter code refuses");}
    {Space bad;bad.put<std::uint32_t>(kTitle+0x108,1);Port p(bad);Relationship r(p);r.configure(bad.memory());r.qualify(true);check(r.refusal().find("build")!=std::string::npos,"different image stamp refuses");}
}

void training(){
    Space space;space.map(kArena+0x1000,kArena+0x4000);Port port(space);TrainingLevels levels(port);levels.configure(space.memory());
    check(levels.advance(0,3)==0&&!levels.set_level(0,TrainingLevels::Strength,3).ok,"unqualified training never searches");
    levels.qualify(true);check(levels.advance(0,3)==3,"bounded search finds both leads");
    TrainingLevels::Value v;check(levels.read(0,TrainingLevels::Strength,v)&&v==TrainingLevels::Value{1,30,2},"strength reads back");
    check(levels.read(1,TrainingLevels::Focus,v)&&v==TrainingLevels::Value{2,10,0},"focus reads back");
    auto done=levels.set_level(0,TrainingLevels::Strength,3);
    const auto jason=space.record(kArena+0x4000,0);
    check(done.ok&&space.get<TrainingLevels::Value>(jason+20)==TrainingLevels::Value{3,0,0}&&space.get<std::int32_t>(jason+4)==13,"strength level and body type are written");
    check(port.stat==3&&port.stat_sets==1,"Fitness stat follows the level");
    check(port.attributes[0][TrainingLevels::kAttrMuscle]==100&&port.attributes[0][TrainingLevels::kAttrMaxHealth]==120,"muscle and the skipped reward items follow");
    done=levels.set_level(1,TrainingLevels::Cardio,2);check(done.ok&&port.attributes[1][TrainingLevels::kAttrMaxStamina]==120,"cardio reward goes to max stamina");
    check(!levels.set_level(1,TrainingLevels::Cardio,4).ok,"levels beyond the game's range are refused");
    space.refuse=true;done=levels.set_level(1,TrainingLevels::Focus,0);check(!done.ok&&space.get<std::int32_t>(space.record(kArena+0x4000,1)+44)==2,"failed compare writes nothing");
    space.refuse=false;
    TrainingLevels::Fitness fit;check(levels.fitness(0,fit)&&fit.max_health==120,"fitness attributes read");
    {Space twin;twin.map(kArena+0x1000,kArena+0x4000);twin.map(kArena+0x8000,kArena+0xA000);Port p(twin);TrainingLevels t(p);t.configure(twin.memory());t.qualify(true);
     check(t.advance(0,3)==0,"two different records for a lead are ambiguous and never bound");}
    {Space bad;bad.map(kArena+0x1000,kArena+0x4000);bad.at(kTitle+TrainingLevels::kArenaSetupSigRva,1)[0]^=1;Port p(bad);TrainingLevels t(p);t.configure(bad.memory());t.qualify(true);
     check(!t.refusal().empty()&&t.advance(0,3)==0,"changed arena code refuses");}
}

void mission_checks(){
    Space s;const auto mem=s.memory();
    constexpr std::uint64_t table=0x600000000ull,thread=0x700000000ull;
    constexpr std::uint32_t scripts[]={5,8};
    check(!MissionScripts::clear_snapshot(mem,scripts),"No thread table is not free play");
    s.region(kTitle+0x09df7858,16);s.put(kTitle+0x09df7858,table);s.put<std::uint16_t>(kTitle+0x09df7860,1);
    s.region(table,16);s.put(table,thread);s.region(thread,0x400);s.put<std::uint32_t>(thread+0x348,1);
    check(!MissionScripts::clear_snapshot(mem,scripts),"Missing script ID refuses");
    s.put<std::uint32_t>(thread+0x2b8,12);
    check(MissionScripts::clear_snapshot(mem,scripts),"Running script outside exclusion list");
    s.put<std::uint32_t>(thread+0x2b8,8);
    check(!MissionScripts::clear_snapshot(mem,scripts),"Matched script suspends edits");
    s.put<std::uint32_t>(thread+0x344,5);
    check(!MissionScripts::clear_snapshot(mem,scripts),"Paused script still suspends edits");
    s.put<std::uint16_t>(kTitle+0x09df7860,1025);
    check(!MissionScripts::clear_snapshot(mem,scripts),"Thread count bounded");
    MissionScripts::Scripts entries;
    check(!MissionScripts::parse("",entries)&&!MissionScripts::parse(std::string(945,'a'),entries),"Invalid or missing mission list fails closed");
}
void weather_timer(){
    struct Clock:NativePort {
        int minute{23*60+30};std::uint32_t game_ms{};int calls{};bool missing{};
        bool available(std::string_view name)const override{return !missing||name!="GET_CLOCK_HOURS";}
        Slots call(std::string_view name,std::initializer_list<std::uint64_t>)override{
            ++calls;Slots out{};
            if(name=="GET_GAME_TIMER")out[0]=game_ms;
            if(name=="GET_CLOCK_HOURS")out[0]=static_cast<std::uint64_t>(minute/60);
            if(name=="GET_CLOCK_MINUTES")out[0]=static_cast<std::uint64_t>(minute%60);
            return out;
        }
    } clock;
    TimedWeather weather;
    check(!weather.needs_sample(0)&&!weather.start(clock,false,0,1)&&clock.calls==0,"Unqualified clock receives no calls");
    check(!weather.start(clock,true,0,0)&&!weather.start(clock,true,0,25),"Invalid intervals refused");
    check(weather.start(clock,true,0,1),"Valid clock starts timer");
    std::uint64_t host=0;
    auto step=[&](int minutes,bool safe=true){
        host+=2000;clock.game_ms+=2000;clock.minute=(clock.minute+minutes+1440)%1440;
        return weather.advance(clock,true,host,safe);
    };
    for(int i=0;i<40;++i)check(!step(0),"Host elapsed time cannot trigger a change");
    for(int i=0;i<59;++i)check(!step(1),"No early weather before or after midnight");
    check(step(1)&&clock.minute==30,"Exactly one hour across midnight triggers a change");
    check(!step(600)&&!step(-480),"Large jumps and backwards clock edits rebase without firing");
    for(int i=0;i<5;++i)check(!step(10),"Clock skips cannot replay earlier changes");
    check(!step(10,false)&&weather.paused()&&!step(10,true),"Mission and first safe sample cannot release queued weather");
    for(int i=0;i<5;++i)check(!step(10),"Full fresh interval after a mission");
    check(step(10),"Safe hour after mission triggers exactly once");
    check(weather.start(clock,true,host,24),"24-hour interval available");
    for(int i=0;i<143;++i)check(!step(10),"Daily timer waits for a full day");
    check(step(10),"24 game hours measured across midnight");
    host+=60000;check(!step(5),"Long loading gap discarded");
    clock.missing=true;check(!step(1)&&!weather.enabled(),"Missing clock stops requests");
    clock.missing=false;clock.minute=1440;check(!weather.start(clock,true,host,1),"Invalid game time refuses");
    clock.minute=0;weather.start(clock,true,host,1);
    check(!weather.advance(clock,false,host+2000,true)&&!weather.enabled(),"Revoked qualification disarms timer");
}
void locks(){
    Space space;space.map(kArena+0x1000,kArena+0x4000);Port port(space);StoryStats story(port);
    story.configure(space.memory());story.qualify({true,true,true});
    constexpr auto profile="story.criminal.jason.lock",levels="story.training.lucia.lock",relationship="story.relationship.lock";
    check(!story.locks_active()&&!story.toggle_lock(profile,0,false).ok,"No locks or cold mission bypass");
    story.advance(0,"story.training.lucia");check(story.toggle_lock(profile,0,true).ok&&story.toggle_lock(levels,0,true).ok&&story.toggle_lock(relationship,0,true).ok,"Lock all three groups");
    check(!story.blocked("story.criminal.jason.set.0").empty()&&story.blocked("story.criminal.lucia.set.0").empty(),"Locked profile only blocks its own edits");
    check(!story.blocked("story.relationship.apply").empty()&&!story.blocked("story.training.lucia.apply").empty(),"Unlock before changing held values");
    port.score[0]=0;port.relationship=36;
    const auto record=space.record(kArena+0x4000,1);space.put<std::int32_t>(record+44,1);
    story.advance(2000,"",false);
    check(port.score[0]==0&&port.relationship==36&&space.writes==0&&story.suffix(profile)=="PAUSED","Story suspension writes nothing");
    story.advance(4000,"",true);check(CriminalProfile::band(port.score[0])==1&&port.score[1]==-90&&space.writes==0,"Only the drifted Jason profile is restored on the first interval");
    story.advance(6000,"",true);check(space.get<std::int32_t>(record+44)==2&&port.relationship==36,"Lucia training restores the selected lead on the next interval");
    space.put<std::uint8_t>(kObject+Relationship::kBlocked,1);story.advance(8000,"",true);
    check(story.suffix(relationship)=="PAUSED"&&story.suffix(profile)=="ON","Relationship range suspension leaves independent lock statuses intact");
    check(port.relationship==36&&space.get<std::uint8_t>(kObject+Relationship::kBlocked)==1,"Script block never widened for a lock");
    space.put<std::uint8_t>(kObject+Relationship::kBlocked,0);space.put<std::int32_t>(kObject+Relationship::kHigh,38);
    story.advance(10000,"",true);check(port.relationship==36&&space.get<std::int32_t>(kObject+Relationship::kHigh)==38,"Out-of-range target yields to the story");
    space.put<std::int32_t>(kObject+Relationship::kHigh,69);story.advance(12000,"",true);
    check(port.relationship==40&&story.relationship().pending()&&story.locks_due(12250),"Relationship correction needs readback");
    space.put<std::int32_t>(kObject+Relationship::kGradeField,0);story.advance(12250,"",false);
    check(!story.relationship().pending()&&space.get<std::int32_t>(kObject+Relationship::kGradeField)==0,"Late mission cancels grade correction");
    story.advance(14000,"",true);story.advance(14250,"",true);
    check(space.get<std::int32_t>(kObject+Relationship::kGradeField)==1&&story.locked(relationship),"Free play restores and confirms grade");
    port.ignore_score=true;port.score[0]=0;story.advance(16000,"",true);
    check(!story.locked(profile)&&story.locked(levels),"Failed profile readback disarms only that lock");
    space.put<std::uint32_t>(record,0);story.advance(18000,"",true);
    check(!story.locked(levels),"Invalidated training record disarms its lock");
    check(story.toggle_lock(relationship,19000,false).ok&&!story.locks_active(),"Disabling always works even during mission");
    story.toggle_lock(profile,20000,true);story.qualify({});check(!story.locks_active(),"Lost qualifications release locks");
}
void pages(){
    Space space;space.map(kArena+0x1000,kArena+0x4000);Port port(space);StoryStats story(port);story.configure(space.memory());
    std::map<std::string,std::vector<TestRow>> pages;std::map<std::string,std::string> titles;story.install(pages,titles);story.install(pages,titles);
    check(pages["story"].size()==3&&pages["story.criminal"].size()==2&&pages["story.training.lucia"].size()==8&&pages["story.training.lucia"].back().id=="story.training.lucia.lock","pages install once, even when regrouped twice");
    check(StoryStats::parent("story.training.jason")=="story.training"&&StoryStats::parent("story")=="character","story pages have parents");
    check(!story.blocked("story.relationship.apply").empty()&&!story.blocked("story.criminal.jason.set.0").empty(),"unqualified rows explain why");
    story.qualify({true,true,true});
    auto tick=story.advance(0,"story.criminal.jason");check(tick.seeds.at("story.criminal.jason.score")==-30&&story.suffix("story.criminal.jason.now")==std::string("Hardened (-30)"),"criminal page reads and seeds");
    tick=story.advance(100,"story.criminal.jason");check(tick.seeds.empty(),"readouts are cached between refreshes");
    tick=story.advance(1000,"story.training.lucia");check(tick.seeds.at("story.training.lucia.strength")==2&&story.suffix("story.training.lucia.now")==std::string("2 / 1 / 3"),"training page searches and seeds");
    check(story.blocked("story.training.lucia.max").empty(),"located lead can be edited");
    std::map<std::string,double> values{{"story.relationship.target",75}};
    auto done=story.activate("story.relationship.apply",[&](const std::string& id){return values[id];},2000);check(done&&done->ok&&port.relationship==75.f,"relationship row sets the chosen value");
    tick=story.advance(2400,"story.relationship");check(tick.message=="Relationship set to 75","relationship check reports through the trainer message");
    done=story.activate("story.training.lucia.max",[&](const std::string& id){return values[id];},3000);check(done&&done->ok,"max out raises every skill below level 4");
    TrainingLevels::Value v;check(story.training().read(1,TrainingLevels::Strength,v)&&v.level==3&&story.training().read(1,TrainingLevels::Focus,v)&&v.level==3,"max out reads back");
}

int main(){try{
    check(Relationship::kGet==engine_hash("_0x90E741FD01D39097")&&CriminalProfile::kGetScore==engine_hash("_0xDBC5FD94E329B1B7")&&
        TrainingLevels::kCharacterId==engine_hash("_0x0CDE8ACB5D22736D"),"unnamed native bindings use the registered engine name");
    criminal();relationship();training();pages();locks();mission_checks();weather_timer();
    std::cout<<checks<<" story-stat checks passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
