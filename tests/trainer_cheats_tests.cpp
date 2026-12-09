#include "../src/trainer/trainer_cheats.hpp"
#include <iostream>
#include <map>
#include <stdexcept>
using namespace mandy;
namespace {
unsigned checks{};void check(bool yes,const char* why){++checks;if(!yes)throw std::runtime_error(why);}
struct Port:NativePort {
    Entity ped{11,22};std::uint64_t model{33};float depletion{.75f},stamina{20},maximum{100};bool clip{},defer_restore{},throw_restore{},change_actor_on_restore{},ignore_depletion{};int quantity{3};std::map<std::string,unsigned> calls;
    bool available(std::string_view)const override{return true;}
    Slots call(std::string_view name,std::initializer_list<std::uint64_t> args)override{
        ++calls[std::string(name)];std::vector<std::uint64_t> a(args);Slots out{};
        if(name=="PLAYER_PED_ID")std::memcpy(out.data(),&ped,sizeof(ped));
        if(name=="GET_ENTITY_MODEL")out[0]=model;
        if(name=="DOES_ENTITY_EXIST")out[0]=1;
        if(name=="_GET_STAMINA_DEPLETION_MULTIPLIER")out[0]=fslot(depletion);
        if(name=="_GET_PED_STAMINA")out[0]=fslot(stamina);
        if(name=="_GET_PED_MAX_STAMINA")out[0]=fslot(maximum);
        if(name=="_SET_STAMINA_DEPLETION_MULTIPLIER"){check(a.size()==3,"depletion setter carries Entity16 and one float cell");if(!ignore_depletion)depletion=float_value(a[2]);}
        if(name=="_RESTORE_PED_STAMINA"){check(a.size()==3&&float_value(a[2])==1.f,"stamina restore uses measured normalized fraction, not absolute max");if(!defer_restore)stamina=maximum;if(change_actor_on_restore)++ped.lo;if(throw_restore)throw std::runtime_error("restore entry fault");}
        if(name=="SET_PED_INFINITE_AMMO_CLIP"){check(a.size()==3,"no reload uses exactly three measured cells");clip=a[2]!=0;}
        if(name=="GET_CURRENT_PED_WEAPON"){*reinterpret_cast<std::uint32_t*>(a[2])=123;out[0]=1;}
        if(name=="GET_PED_AMMO_TYPE_FROM_WEAPON")out[0]=456;
        if(name=="GET_PED_AMMO_BY_TYPE")out[0]=static_cast<std::uint64_t>(quantity);
        return out;
    }
};
}
int main(){try{
    Port p;TrainerCheats cheats(p);TrainerCheatProfile profile;unsigned transactions{},profile_calls{};std::uint64_t confirmed{};
    cheats.configure([&]{++profile_calls;return profile;},[&](auto key,int amount,auto){check(key==123&&amount==999,"ammo refill is exact current weapon and bounded target");++transactions;return TrainerCheatResult{true,"pending",transactions};},[&]{return confirmed;});
    check(!cheats.set_clip(true,0).ok&&!cheats.set_stamina(true,0).ok&&!cheats.set_ammo(true,0).ok&&p.calls.empty(),"unqualified toggles never read or mutate a native");
    profile={true,true,true};check(cheats.set_clip(true,100).ok&&p.clip,"qualified no reload enabled");
    for(unsigned now=101;now<500;now++)cheats.advance(now,false);
    check(p.calls["SET_PED_INFINITE_AMMO_CLIP"]==1,"no per-frame no-reload setter spam");
    check(cheats.set_clip(false,500).ok&&!p.clip&&p.calls["SET_PED_INFINITE_AMMO_CLIP"]==2,"turning off clears the trainer-owned flag once");
    check(cheats.set_stamina(true,600).ok&&p.depletion==0&&p.stamina==p.maximum,"stamina captures original depletion then prevents draining and fills via fraction");
    check(cheats.set_stamina(false,700).ok&&p.depletion==.75f,"stamina off restores the actual captured original multiplier");
    check(cheats.set_ammo(true,1000).ok,"qualified ammo controller enabled");cheats.advance(1000,false);check(transactions==1,"one replenishment transaction submitted");
    for(unsigned now=1500;now<20000;now+=500)cheats.advance(now,false);
    check(transactions==1,"unconfirmed absolute transaction is never automatically resent, even beyond timeout");
    confirmed=1;cheats.advance(20000,false);check(transactions==2,"a confirmed transaction permits a later refill after ammunition is consumed");
    cheats.stop(21000);check(!cheats.clip()&&!cheats.stamina()&&!cheats.ammo(),"stop disables all desired cheats");
    const auto before=p.calls;cheats.advance(22000,false);check(p.calls==before,"all-off controller makes no player-native reads or writes");
    const auto idle_profiles=profile_calls;cheats.advance(23000,false);cheats.advance(24000,false);
    check(profile_calls==idle_profiles,"all-off ticks do not fetch or copy qualification profiles");
    cheats.update_capabilities({true,false,true});check(cheats.capabilities().clip&&!cheats.capabilities().stamina,"qualification generation can publish small readiness snapshot without idle polling");
    p.stamina=12;p.maximum=100;p.depletion=.75f;auto refill=cheats.refill_stamina(25000);
    check(refill.ok&&!refill.pending&&!cheats.stamina_refill_pending()&&p.stamina==100,"one-shot stamina refill verifies actual current maximum");
    check(p.depletion==.75f&&!cheats.stamina(),"one-shot stamina refill never changes depletion settings or enables an upkeep cheat");
    const auto fills=p.calls["_RESTORE_PED_STAMINA"];check(cheats.refill_stamina(25100).ok&&p.calls["_RESTORE_PED_STAMINA"]==fills,"already-full refill is a no-op");
    p.stamina=9;p.defer_restore=true;refill=cheats.refill_stamina(26000);
    check(refill.ok&&refill.pending&&refill.token&&cheats.stamina_refill_pending(),"delayed stamina readback retains a correlated pending request");
    const auto pending_fills=p.calls["_RESTORE_PED_STAMINA"];auto duplicate=cheats.refill_stamina(26001);
    check(!duplicate.ok&&duplicate.pending&&duplicate.token==refill.token&&p.calls["_RESTORE_PED_STAMINA"]==pending_fills,"pending stamina refill cannot be resubmitted");
    cheats.advance(26050,false);check(cheats.stamina_refill_pending()&&p.calls["_RESTORE_PED_STAMINA"]==pending_fills,"pending readback never repeats restore native");
    p.stamina=100;cheats.advance(26100,false);check(!cheats.stamina_refill_pending()&&cheats.stamina_refill_result().ok&&!cheats.stamina_refill_result().pending,"delayed full readback completes original request");
    p.stamina=5;p.throw_restore=true;refill=cheats.refill_stamina(27000);const auto unknown_fills=p.calls["_RESTORE_PED_STAMINA"];
    check(refill.pending,"post-entry exception remains observable rather than an automatic resend");
    cheats.advance(29000,false);check(!cheats.stamina_refill_pending()&&!cheats.stamina_refill_result().ok&&p.calls["_RESTORE_PED_STAMINA"]==unknown_fills,"uncertain refill ends bounded with explicit unconfirmed result and no resend");
    check(!cheats.refill_stamina(29001).ok&&p.calls["_RESTORE_PED_STAMINA"]==unknown_fills,"timed-out request cannot authorize another restore");
    p.stamina=100;cheats.advance(29500,false);check(cheats.stamina_refill_result().ok,"late full readback reconciles old uncertainty without a repeat");p.stamina=5;
    p.throw_restore=false;p.change_actor_on_restore=true;refill=cheats.refill_stamina(30000);
    check(!refill.ok&&!refill.pending&&refill.message.find("Player changed")!=std::string::npos,"actor handoff cannot retarget the original refill");
    p.change_actor_on_restore=false;p.maximum=NAN;const auto before_bad=p.calls["_RESTORE_PED_STAMINA"];
    check(!cheats.refill_stamina(31000).ok&&p.calls["_RESTORE_PED_STAMINA"]==before_bad,"invalid maximum cannot be used for refill");
    {
        Port n;TrainerCheats c(n);c.configure([]{return TrainerCheatProfile{true,true,true};},[](auto,int,auto){return TrainerCheatResult{true,"missing correlation",0};},[]{return 0;});
        c.set_ammo(true,0);c.advance(0,false);check(c.ammo_outcome_unknown(),"accepted transaction without a token is latched uncertain");
        for(unsigned now=500;now<5000;now+=500)c.advance(now,false);
        check(c.ammo_pending(),"uncorrelated accepted grant never silently becomes retryable");
    }
    {
        Port n;TrainerCheats c(n);unsigned grants{};c.configure([]{return TrainerCheatProfile{true,true,true};},[&](auto,int,auto)->TrainerCheatResult{++grants;throw std::runtime_error("transaction entry");},[]{return 0;});
        c.set_ammo(true,0);c.advance(0,false);for(unsigned now=500;now<5000;now+=500)c.advance(now,false);
        check(grants==1&&c.ammo_outcome_unknown(),"exception after ammo adapter entry never resends a grant");
    }
    {
        Port n;TrainerCheats c(n);TrainerCheatProfile q{true,true,true};c.configure([&]{return q;},{});
        n.ignore_depletion=true;check(!c.set_stamina(true,0).ok&&!c.stamina_depletion_confirmed()&&c.original_stamina_depletion()==.75f,"ignored depletion setter is not successful-looking and retains original");
        n.ignore_depletion=false;c.advance(500,false);check(!c.stamina_depletion_confirmed(),"unconfirmed enable is not repeatedly forced every upkeep tick");
        check(c.set_stamina(false,600).ok&&!c.original_stamina_depletion(),"unconfirmed enable still restores original setting safely");
        n.stamina=100;check(c.set_stamina(true,1000).ok&&c.stamina_depletion_confirmed(),"getter confirms actual zero depletion setting");
        q.stamina=false;check(!c.set_stamina(false,1100).ok&&c.cleanup_pending(),"lost qualification retains cleanup ownership");q.stamina=true;
        c.advance(1600,false);check(!c.cleanup_pending()&&n.depletion==.75f,"restored qualification permits exact original setting cleanup");
    }
    std::cout<<checks<<" trainer cheat checks passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
