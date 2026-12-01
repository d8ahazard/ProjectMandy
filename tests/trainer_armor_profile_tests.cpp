#include "../src/trainer/armor_profile.hpp"
#include "../src/trainer/trainer_model.hpp"
#include "../src/trainer/armor_runtime.hpp"
#include <iostream>
#include <limits>
#include <map>
#include <stdexcept>
namespace {
using namespace mandy;unsigned checks{};
void check(bool value,const char* why){++checks;if(!value)throw std::runtime_error(why);}
struct Fixture:NativePort {
    Entity player{0x1234567812345678,0x8000000000000011};std::uint64_t model{0x6b13b6b43f959856ull};
    std::uint32_t persona{0xd058819f},override_value{},capacity{150};bool qualified{true},condition{true},identity{true},readable{true},attach{true},bad_fill{},throw_after_set{};
    unsigned sets{},fills{};std::array<float,6> maximum{-1,-1,-1,-1,-1,-1},current{};
    ArmorProfileHooks hooks(){return{[this](){return qualified;},[this](Entity)->std::optional<std::uint32_t>{return readable?std::optional<std::uint32_t>(override_value):std::nullopt;},[this](Entity,bool){return identity;}};}
    bool available(std::string_view)const override{return true;}
    Slots call(std::string_view name,std::initializer_list<std::uint64_t> input)override {
        const std::vector<std::uint64_t> args(input);Slots out{};
        if(name=="PLAYER_PED_ID")std::memcpy(out.data(),&player,sizeof(player));
        else if(name=="DOES_ENTITY_EXIST")out[0]=1;
        else if(name=="GET_ENTITY_MODEL")out[0]=model;
        else if(name=="GET_PLAYER_INDEX")out[0]=0;
        else if(name=="VI_GET_PLAYER_CHARACTER_HASH")out[0]=persona;
        else if(name=="_0xEF6490AA6C162BBA"){
            check(args.size()==3&&args[0]==player.lo&&args[1]==player.hi&&args[2]==0x1868c65d,"condition uses exact current actor and registered query hash");out[0]=condition;
        }else if(name=="_0x3A50383585BB93AA"){
            check(args.size()==3&&args[0]==player.lo&&args[1]==player.hi,"profile setter exact three-cell ABI");++sets;override_value=static_cast<std::uint32_t>(args[2]);
            maximum.fill(-1);if(override_value==0xa15c4005&&attach)maximum[1]=static_cast<float>(capacity);
            if(throw_after_set&&override_value==0xa15c4005)throw std::runtime_error("transport failed after submission");
        }else if(name=="VI_GET_PED_VITAL_MAX")out[0]=fslot(maximum.at(static_cast<std::size_t>(args.at(2))));
        else if(name=="VI_GET_PED_VITAL")out[0]=fslot(current.at(static_cast<std::size_t>(args.at(2))));
        else if(name=="VI_SET_PED_VITAL"){
            check(args.size()==4&&args[3]<6,"actual armor index is fourth setter cell");++fills;
            if(!bad_fill)current.at(static_cast<std::size_t>(args[3]))=float_value(args[2]);
        }else throw std::runtime_error("Unexpected armor native");return out;
    }
};
void successful_and_restore(){
    Fixture f;f.override_value=0x1061fa45;ArmorProfile a(f,f.hooks());
    check(a.apply(0).ok&&a.active()&&a.held()&&f.sets==1,"only a request is accepted before readback");
    check(!a.protective_verified()&&a.prior_override()==0x1061fa45,"actual nonzero prior override captured without assuming default");
    check(!a.apply(1).ok&&f.sets==1,"no repeated profile request while receipt held");
    a.advance(100);check(!a.active()&&a.protective_verified()&&a.held()&&f.fills==1,"actual measured definition and refill readback required");
    check(f.current[1]==150&&f.maximum[1]==150&&f.current[0]==0,"capacity is retained and undefined parts untouched");
    check(a.restore().ok&&!a.held()&&f.override_value==0x1061fa45&&f.sets==2,"only captured prior override restored");
    check(a.restore().ok&&f.sets==2,"second restore submits nothing");
}
void refuses_without_mutation(){
    Fixture false_condition;false_condition.condition=false;ArmorProfile a(false_condition,false_condition.hooks());check(!a.apply(0).ok&&false_condition.sets==0,"tank top or absent actual armor condition cannot bypass engine gate");
    Fixture unqualified;unqualified.qualified=false;ArmorProfile b(unqualified,unqualified.hooks());check(!b.apply(0).ok&&unqualified.sets==0,"static profile number alone never authorizes mutation");
    Fixture unreadable;unreadable.readable=false;ArmorProfile c(unreadable,unreadable.hooks());check(!c.apply(0).ok&&unreadable.sets==0,"prior override must be readable before setter");
    Fixture identity;identity.identity=false;ArmorProfile d(identity,identity.hooks());check(!d.apply(0).ok&&identity.sets==0,"actual identity snapshot required");
}
void failures_and_receipts(){
    Fixture empty;empty.attach=false;ArmorProfile a(empty,empty.hooks());a.apply(0);a.advance(100);check(a.active()&&empty.fills==0,"undefined armor never invents capacity");a.advance(10000);
    check(!a.active()&&!a.held()&&!a.protective_verified()&&empty.sets==2&&empty.override_value==0,"timeout restores actual previous override");
    Fixture changed;ArmorProfile b(changed,changed.hooks());b.apply(0);changed.override_value=0x3456b5a8;b.advance(100);
    check(b.held()&&b.stage()=="restoration-required"&&changed.sets==1&&changed.override_value==0x3456b5a8,"external override change is never overwritten");
    Fixture actor;ArmorProfile c(actor,actor.hooks());c.apply(0);actor.model^=1;c.advance(100);
    check(c.held()&&actor.sets==1&&!c.active(),"model change retains receipt without wrong-subject restoration");actor.model^=1;check(c.restore().ok&&!c.held(),"restoration resumes only when original subject is available");
    Fixture throwing;throwing.throw_after_set=true;ArmorProfile d(throwing,throwing.hooks());check(!d.apply(0).ok&&!d.held()&&throwing.override_value==0&&throwing.sets==2,"throw after native submission cannot discard cleanup receipt");
    Fixture mismatch;mismatch.bad_fill=true;ArmorProfile e(mismatch,mismatch.hooks());e.apply(0);e.advance(100);check(!e.protective_verified()&&!e.held()&&mismatch.override_value==0,"failed current-value readback cannot become success");
}
void existing_override_and_restore_conflict(){
    Fixture existing;existing.override_value=0xa15c4005;existing.maximum[1]=150;ArmorProfile a(existing,existing.hooks());a.apply(0);a.advance(100);
    check(a.protective_verified()&&!a.held()&&existing.sets==0,"preexisting profile never becomes addon-owned");check(a.restore().ok&&existing.sets==0,"preexisting profile is not removed on reset");
    Fixture disappeared;ArmorProfile b(disappeared,disappeared.hooks());b.apply(0);disappeared.condition=false;b.advance(100);check(!b.held()&&disappeared.override_value==0&&disappeared.fills==0,"lost appearance condition restores without refill");
}
struct Memory {
    std::map<std::uint64_t,unsigned char> data;bool unstable{};unsigned override_reads{};
    template<class T>void put(std::uint64_t at,T value){const auto* p=reinterpret_cast<const unsigned char*>(&value);for(std::size_t i=0;i<sizeof(value);++i)data[at+i]=p[i];}
    bool read(std::uint64_t at,void* out,std::size_t size){auto* p=static_cast<unsigned char*>(out);for(std::size_t i=0;i<size;++i){auto it=data.find(at+i);if(it==data.end())return false;p[i]=it->second;}if(at==0x50025c&&unstable&&++override_reads==2)p[0]^=1;return true;}
    Memory(){
        constexpr std::uint64_t title=0x140000000,ped=0x200000;constexpr std::uint32_t handle=0x60009;
        put(ped+0x9c,handle);const auto descriptor=title+0xabbf3b0+((handle>>17)&31)*0x238;
        for(unsigned i=0;i<80;++i)data[descriptor+i]=0;put(descriptor+0x14,std::uint32_t(32));data[descriptor+0x4d]=5;
        put(descriptor+0x20,std::uint64_t(0x300000));put(descriptor+0x30,std::uint64_t(0x400000));
        put(0x300000+((handle&0x1ffff)*32+5)*2,std::uint16_t(2));put(0x400000+5*16,std::uint64_t(0x4fe000));put(0x400008+5*16,std::uint64_t(0x1000));put(0x50025c,std::uint32_t(0x1061fa45));
    }
};
void trainer_cleanup(){
    Fixture pending;Trainer p(pending);p.configure_armor_profile(pending.hooks());p.activate("settings.experimental");check(p.activate("armor.profile").ok&&p.armor_profile().active(),"trainer starts condition-gated profile");p.activate("settings.experimental");check(!p.armor_profile().active()&&!p.armor_profile().held()&&pending.override_value==0&&pending.sets==2,"experimental OFF restores active profile once");p.advance(100);check(pending.sets==2&&pending.fills==0,"disabled request never resumes refill or repeats restoration");
    Fixture ready;Trainer r(ready);r.configure_armor_profile(ready.hooks());r.activate("settings.experimental");r.activate("armor.profile");r.advance(100);check(r.armor_profile().protective_verified()&&r.armor_profile().held(),"completed profile retains restoration receipt");r.activate("settings.experimental");check(!r.armor_profile().held()&&ready.override_value==0&&ready.sets==2,"experimental OFF also restores completed owned override");
    Fixture stopped;Trainer t(stopped);t.configure_armor_profile(stopped.hooks());t.activate("settings.experimental");t.activate("armor.profile");t.cancel_features();check(stopped.override_value==0&&!t.armor_profile().held()&&!t.armor_profile().active(),"shutdown cleanup restores owned override");
    Fixture changed;Trainer c(changed);c.configure_armor_profile(changed.hooks());c.activate("settings.experimental");c.activate("armor.profile");changed.model^=1;c.cancel_features();check(c.armor_profile().held()&&changed.sets==1,"shutdown preserves receipt on actor conflict rather than writing another actor");
}
void runtime_readback(){
    Memory m;MemoryReader reader=[&](std::uint64_t at,void* out,std::size_t bytes){return m.read(at,out,bytes);};
    check(armor_profile_override(reader,0x140000000,0x200000)==std::optional<std::uint32_t>(0x1061fa45),"override is component+25C, not data pointer+25C");
    m.unstable=true;check(!armor_profile_override(reader,0x140000000,0x200000),"second-pass override change refuses unstable read");
    m.unstable=false;m.put(0x20009c,std::uint32_t(0));check(!armor_profile_override(reader,0x140000000,0x200000),"actual CPed class required");
    check(!armor_profile_override(reader,std::numeric_limits<std::uint64_t>::max(),0x200000),"title arithmetic overflow refused");
    check(!armor_profile_override(reader,0x140000000,std::numeric_limits<std::uint64_t>::max()),"ped arithmetic overflow refused");
}
}
int main(){try{successful_and_restore();refuses_without_mutation();failures_and_receipts();existing_override_and_restore_conflict();trainer_cleanup();runtime_readback();std::cout<<checks<<" armor profile checks passed\n";return 0;}catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<'\n';return 1;}}
