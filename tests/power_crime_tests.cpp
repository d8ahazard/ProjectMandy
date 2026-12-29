// Invented actors, models and response observations only; no game calls.
#include "../src/trainer/power_crime.hpp"
#include <iostream>
#include <stdexcept>
#include <vector>
using namespace mandy;
namespace {
unsigned checks{};void check(bool ok,const char* text){++checks;if(!ok)throw std::runtime_error(text);}
struct Port final:NativePort {
    Entity actor{1,2};std::uint64_t model=3;unsigned wanted{},cap=6,requests{},clears{},target{};
    unsigned wanted_reads{};bool raise_during_preflight{};
    bool applies=true,getters=true;NativeCallState setter=NativeCallState::Returned;
    bool available(std::string_view)const override{return true;}
    Slots call(std::string_view name,std::initializer_list<std::uint64_t> raw)override{
        const std::vector<std::uint64_t> a(raw);
        if(name=="PLAYER_PED_ID")return {actor.lo,actor.hi};
        if(name=="DOES_ENTITY_EXIST")return {1};
        if(name=="GET_ENTITY_MODEL")return {model};
        if(name=="GET_MAX_WANTED_LEVEL")return {cap};
        if(name=="GET_PLAYER_WANTED_LEVEL"){if(++wanted_reads==2&&raise_during_preflight)wanted=5;return {wanted};}
        if(name=="VI_RAISE_PLAYER_WANTED_LEVEL"){
            check(a.size()==3&&a[0]==actor.lo&&a[1]==actor.hi,"wanted setter receives full current actor GUID and one bounded level");
            ++requests;target=static_cast<unsigned>(a[2]);if(applies)wanted=target;return {};
        }
        if(name=="CLEAR_PLAYER_WANTED_LEVEL"){check(a.size()==2&&a[0]==actor.lo&&a[1]==actor.hi,"clear uses the existing exact full-GUID path");++clears;if(applies)wanted=0;return {};}
        throw std::runtime_error("unexpected native");
    }
    NativeCallResult checked_call(std::string_view name,std::initializer_list<std::uint64_t> a)override{
        if(name=="VI_RAISE_PLAYER_WANTED_LEVEL"||name=="CLEAR_PLAYER_WANTED_LEVEL"){
            if(setter==NativeCallState::NotSubmitted)return {{},setter};
            return {call(name,a),setter};
        }
        return getters?NativeCallResult{call(name,a),NativeCallState::Returned}:NativeCallResult{{},NativeCallState::NotSubmitted};
    }
};
void policy_and_readback(){
    {
        Port p;PowerCrime c(p,[]{return PowerCrimeProfile{7,true,false};});
        check(!c.effect(1,0)&&!c.effect(1,500)&&!p.requests,"single use and duplicate do not add stars");
        check(c.effect(2,1100)&&p.target==1,"second independent use adds one");
        for(auto t:{1200,1300,1400})c.advance(t);
        check(!c.effect(3,2000)&&!c.effect(4,13099)&&!c.effect(5,13100),"cooldown does not bank uses");
        check(c.effect(6,13500)&&p.target==2,"next pair adds just one");
        for(auto t:{13600,13700,13800})c.advance(t);
        check(!c.effect(7,26000)&&!c.effect(8,56001),"unpaired use fades");
        ++p.actor.hi;check(!c.effect(9,56100),"actor swap resets");
        check(c.request_level(1,0,56500),"explicit clear");
        for(auto t:{56600,56700,56800})c.advance(t);
        check(!c.effect(10,57000)&&!p.wanted,"clear resets stored suspicion");
    }
    for(auto count:{1u,4u,10u,1000000u}){
        Port p;PowerCrimeProfile q{7,true,false};PowerCrime c(p,[&]{return q;});
        check(c.submit(1,count,0)&&c.active()&&!c.verified(),"pulse submits once and awaits later readback");
        check(p.target==1,"crowd size cannot increase severity");
        c.advance(100);c.advance(200);check(!c.verified(),"two readings cannot claim confirmation");c.advance(300);
        check(c.verified()&&!c.active()&&p.requests==1,"three agreeing readings confirm engine wanted, one mutation");
        check(!c.submit(1,count,400)&&p.requests==1,"same pulse never repeats request");
    }
    Port p;p.wanted=5;PowerCrime c(p,[]{return PowerCrimeProfile{7,true,false};});
    check(!c.submit(1,10,0)&&p.requests==0&&p.wanted==5,"higher existing wanted level is never reduced");
    p.wanted=0;p.cap=1;check(c.submit(2,10,10)&&p.target==1&&p.cap==1,"existing wanted cap limits escalation without cap mutation");
    Port raced;raced.raise_during_preflight=true;PowerCrime fresh(raced,[]{return PowerCrimeProfile{7,true,false};});
    check(!fresh.submit(1,10,0)&&raced.requests==0&&raced.wanted==5,"fresh wanted read prevents lowering a level raised during preflight");
}
void refusal_and_identity(){
    Port p;PowerCrimeProfile q{7,false,false};PowerCrime c(p,[&]{return q;});
    check(!c.submit(1,10,0)&&p.requests==0,"unqualified profile refuses");
    q.verified=true;q.never_wanted=true;check(!c.submit(2,10,0)&&p.requests==0,"Never wanted wins over powers");
    q.never_wanted=false;p.cap=0;check(!c.submit(3,10,0)&&p.requests==0,"cap zero never gets raised");
    p.cap=6;check(!c.submit(4,0,0)&&p.requests==0,"zero affected subjects generate no crime request");
    p.getters=false;check(!c.submit(5,10,0)&&p.requests==0,"refused getters cannot masquerade as zero wanted");p.getters=true;
    check(c.submit(6,10,0),"qualified request begins");p.actor.hi=99;c.advance(100);
    check(!c.active()&&!c.verified()&&p.requests==1,"actor handoff abandons observation without another mutation");
    p.wanted=0;check(c.submit(7,10,200),"next independent pulse targets current actor");++q.process;c.advance(300);
    check(!c.active()&&!c.verified()&&p.requests==2,"process change invalidates observation");
}
void uncertain_and_bounded(){
    Port p;p.applies=false;PowerCrime c(p,[]{return PowerCrimeProfile{7,true,false};});
    check(c.submit(1,10,0),"nonapplying setter is observed");
    check(!c.submit(2,10,1)&&p.requests==1,"outstanding wanted request blocks another pulse");
    for(unsigned now=100;now<=3000;now+=100)c.advance(now);
    check(!c.active()&&!c.verified()&&p.requests==1,"timeout does not fabricate success or retry");
    check(!c.submit(1,10,3100)&&p.requests==1,"timed-out pulse cannot be resubmitted");
    Port fault;fault.setter=NativeCallState::Failed;PowerCrime f(fault,[]{return PowerCrimeProfile{7,true,false};});
    check(f.submit(1,4,0)&&f.active(),"uncertain setter retains possible effect for observation");f.advance(100);f.advance(200);f.advance(300);
    check(f.verified()&&fault.requests==1,"actual agreeing readback can resolve uncertain transport without resend");
    Port refused;refused.setter=NativeCallState::NotSubmitted;PowerCrime r(refused,[]{return PowerCrimeProfile{7,true,false};});
    check(!r.submit(1,10,0)&&!r.active()&&refused.requests==0,"not-submitted setter is not claimed as an effect");
    check(!r.submit(1,10,100)&&refused.requests==0,"not-submitted pulse is still not blindly retried");
}
}
void explicit_levels(){
    Port p;PowerCrimeProfile q{7,true,false};PowerCrime c(p,[&]{return q;});
    check(!c.request_level(1,7,0)&&p.requests==0,"out-of-contract level cannot dispatch");
    check(c.request_level(1,6,0)&&p.target==6&&c.request_id()==1&&c.explicit_level_request(),"explicit six-star request uses its own real level and correlation");
    check(!c.request_level(2,5,1)&&!c.submit(1,10,1)&&p.requests==1,"manual and pulse requests share one outstanding-operation guard");
    c.advance(100);c.advance(200);check(!c.verified(),"explicit request cannot complete from two reads");c.advance(300);
    check(c.verified()&&c.observed_level()==6&&p.cap==6&&!c.request_level(1,6,400)&&p.requests==1,"three real six-star reads confirm without changing cap or repeating ID");
    check(!c.request_level(2,3,500)&&p.wanted==6&&p.requests==1,"explicit positive selection never lowers an existing higher level");
    p.wanted=0;p.cap=3;check(c.request_level(3,6,600)&&p.target==3&&p.cap==3,"explicit target respects actual cap without manufacturing affected-count severity");
    c.advance(700);c.advance(800);c.advance(900);
    q.never_wanted=true;check(!c.request_level(4,6,1000)&&p.requests==2,"Never wanted still refuses explicit escalation");
    check(c.request_level(5,0,1100)&&p.clears==1&&p.requests==2,"zero uses original clear rather than raise and may honor Never wanted");c.advance(1200);c.advance(1300);c.advance(1400);
    check(c.verified()&&c.observed_level()==0&&p.clears==1,"zero clear completes only after three zero readbacks");
    Port miss;miss.wanted=5;miss.applies=false;PowerCrime unsupported(miss,[]{return PowerCrimeProfile{7,true,false};});check(unsupported.request_level(1,6,0),"engine refusal still awaits honest level readback");
    for(unsigned now=100;now<=3000;now+=100)unsupported.advance(now);
    check(!unsupported.active()&&!unsupported.verified()&&unsupported.observed_level()==5&&miss.requests==1,"five actual stars cannot qualify a six-star request or trigger retry");
    Port changing;PowerCrime agreement(changing,[]{return PowerCrimeProfile{7,true,false};});agreement.request_level(1,4,0);agreement.advance(100);changing.wanted=5;agreement.advance(200);changing.wanted=6;agreement.advance(300);
    check(!agreement.verified(),"different qualifying values do not count as three agreeing readings");agreement.advance(400);agreement.advance(500);check(agreement.verified(),"three identical real readings eventually confirm the effective wanted level");
    Port display;PowerCrime observed(display,[]{return PowerCrimeProfile{7,true,false};});display.wanted=2;observed.refresh_current(0);check(observed.current_level()==2u&&display.requests==0,"current wanted display is a qualified read-only cache");
    display.wanted=4;observed.refresh_current(1);check(observed.current_level()==2u,"UI cache does not call game getters on every rendering access");observed.refresh_current(250);check(observed.current_level()==4u,"bounded gameplay-thread refresh updates cached display");
}
int main(){try{policy_and_readback();refusal_and_identity();uncertain_and_bounded();explicit_levels();std::cout<<checks<<" power crime CPU checks passed\n";return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
