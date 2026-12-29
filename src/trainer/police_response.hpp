// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "police_observation.hpp"
#include "script_task_status.hpp"

namespace mandy {
// Private, supervised experiment. A witness identifies both roles in a live
// scene. Neither an incident ID nor an aim signal establishes a police role.
class PoliceResponse {
    using Study=PoliceObservation;
    using Actor=Study::Actor;
    using Value=json::Value;
    using Array=Value::Array;
    Actor player_{},officer_{},suspect_{};
    std::uint64_t start_{},last_{},first_shot_{};
    bool active_{},consumed_{};
    std::string message_="Inactive";
    bool stop(std::string why){active_=false;message_=std::move(why);return false;}
    static bool within_range(const Actor& a,const Actor& b){
        const auto x=a.at.x-b.at.x,y=a.at.y-b.at.y,z=a.at.z-b.at.z;
        return x*x+y*y+z*z<=35.f*35.f&&std::abs(z)<5.f;
    }
    static const Actor* find(const Study& s,const std::string& key){
        for(const auto& a:s.actors_)if(Study::key(a.ref)==key)return &a;
        return nullptr;
    }
    static const Value& row(const Study& s,const Actor& actor){
        return std::get<Array>(s.snapshot_.get("actors")->data).at(&actor-s.actors_.data());
    }
    static bool shooting(const Value& v){return v.get("shooting_signal")->boolean();}
    static bool ineligible(const Value& v){
        return v.get("mission")->boolean()||!std::holds_alternative<std::nullptr_t>(v.get("vehicle")->data);
    }
    static bool aimed_at(const Value& v,const Actor& target){
        const auto& candidates=std::get<Array>(v.get("aim_candidates")->data);
        return candidates.size()==1&&candidates.front().text()==Study::key(target.ref);
    }
public:
    bool active()const{return active_;}
    bool due(std::uint64_t now)const{return active_&&now-last_>=250;}
    const std::string& message()const{return message_;}
    Value status()const{
        return Value::Object{{"active",active_},{"dispatch_consumed",consumed_},{"message",message_},
            {"officer",Study::key(officer_.ref)},{"suspect",Study::key(suspect_.ref)},{"behavior_verified",false}};
    }
    // Private experiment. One level-one request for the operator's exact
    // ambient subject. Never fall back to the player or force a combat task.
    template<class Toggle>
    bool probe(Study& s,NativePort& port,const HostApi* api,const FeatureQualification& q,
               std::uint64_t now,bool allowed,const std::string& id,Toggle enabled){
        if(active_||consumed_)return false;
        const auto* previous=find(s,id);
        if(!allowed||!q.power_crime_verified||!previous||previous==&s.actors_.front()||
           now-s.last_>2000||ineligible(row(s,*previous))||shooting(row(s,*previous))||
           !port.available("VI_RAISE_PLAYER_WANTED_LEVEL"))
            return stop("Need a qualified private observation of one ambient NPC");
        const auto target=*previous,player=s.actors_.front();
        if(!s.capture(port,api,q,now,true,enabled))return stop(s.message());
        const auto* t=find(s,id);
        const auto& p=s.actors_.front();
        if(!t||t==&p||!Study::same(player.ref,p.ref)||p.model!=player.model||target.model!=t->model||
           !within_range(p,*t)||ineligible(row(s,*t))||shooting(row(s,*t))||shooting(row(s,p))||
           s.snapshot_.get("wanted")->number()!=0||row(s,*t).get("pursuers_raw")->number()!=0)
            return stop("Need a quiet baseline and the same nearby pedestrian");
        try{
            const Study::Reader reader{port};
            const auto e=t->ref;
            const auto cap=reader.read("GET_MAX_WANTED_LEVEL",{})[0];
            reader.validate(*t);
            if(!cap||cap>6||reader.flag("IS_PED_A_PLAYER",e)||reader.flag("IS_ENTITY_A_MISSION_ENTITY",e)||
               reader.vehicle(e)||reader.scalar("GET_PLAYER_WANTED_LEVEL",e)!=0||
               !Study::same(reader.player(),p.ref)||api->is_blocked())
                return stop("NPC or wanted baseline changed");
            consumed_=true;player_=p;suspect_=*t;
            const auto reply=port.checked_call("VI_RAISE_PLAYER_WANTED_LEVEL",{e.lo,e.hi,1});
            if(reply.state!=NativeCallState::Returned)return stop("NPC request did not return normally. No retry");
            message_="NPC level one requested once. Compare subsequent observations and HUD";
            return true;
        }catch(...){return stop(consumed_?"NPC request uncertain. No retry":"NPC preflight unavailable");}
    }
    bool cancel(){return stop("Witness window closed. No task cancellation or resend");}
    bool arm(const Study& s,std::uint64_t now,bool allowed,const std::string& pair){
        if(consumed_||active_)return false;
        const auto sep=pair.find('.');
        if(!allowed||s.actors_.empty()||now-s.last_>2000||sep==std::string::npos)
            return stop("Requires a fresh private observation and witnessed officer and suspect");
        const auto* o=find(s,pair.substr(0,sep));
        const auto* t=find(s,pair.substr(sep+1));
        auto& p=s.actors_.front();
        if(!o||!t||o==t||o==&p||t==&p||o->model==t->model||!within_range(*o,*t)||!within_range(*t,p)||!within_range(*o,p)||
           s.snapshot_.get("wanted")->number()!=0||ineligible(row(s,*o))||ineligible(row(s,*t))||
           shooting(row(s,p))||shooting(row(s,*o))||shooting(row(s,*t)))
            return stop("Need distinct nearby ambient participants at rest and zero stars");
        player_=p;officer_=*o;suspect_=*t;start_=last_=now;first_shot_=0;active_=true;
        message_="Witness window armed for 15 seconds";return true;
    }
    template<class Toggle>
    void advance(Study& s,NativePort& port,const HostApi* host,const FeatureQualification& q,
                 std::uint64_t now,bool allowed,Toggle enabled){
        if(!due(now))return;
        if(!allowed||!q.animal_combat_verified||now-start_>15000||now-last_>1250||
           !port.available("TASK_COMBAT_PED")||!port.available("GET_SCRIPT_TASK_STATUS")||
           !port.available("IS_PED_A_PLAYER")||!s.capture(port,host,q,now,allowed,enabled)){
            stop("Witness window expired or qualification lost");return;
        }
        last_=now;
        const auto* o=find(s,Study::key(officer_.ref));
        const auto* t=find(s,Study::key(suspect_.ref));
        const auto& p=s.actors_.front();
        if(!o||!t||!Study::same(player_.ref,p.ref)||player_.model!=p.model||
           o->model!=officer_.model||t->model!=suspect_.model||
           !within_range(*o,*t)||!within_range(*o,p)||!within_range(*t,p)||ineligible(row(s,*o))||ineligible(row(s,*t))||
           shooting(row(s,*o))||s.snapshot_.get("wanted")->number()!=0){
            stop("Witness, participant, seat or wanted status changed");return;
        }
        const auto& victim=row(s,p);
        const auto& attacker=row(s,*t);
        // Never infer innocence from a wanted level. Only accept return fire
        // after a distinct observed attack, exclusively toward this attacker.
        if(shooting(victim)&&(!first_shot_||!aimed_at(victim,*t))){
            stop("Player fired first or target ambiguous");return;
        }
        if(first_shot_&&now-first_shot_>1250){stop("Threat no longer continuous");return;}
        if(!shooting(attacker))return;
        if(!aimed_at(attacker,p)){stop("Ambiguous gunfire");return;}
        if(!first_shot_){first_shot_=now;return;}
        try{
            const Study::Reader reader{port};
            const auto cop=o->ref,bad=t->ref;
            for(const auto* a:{o,t}){
                reader.validate(*a);
                if(reader.flag("IS_PED_A_PLAYER",a->ref)||reader.flag("IS_ENTITY_A_MISSION_ENTITY",a->ref)||reader.vehicle(a->ref)){
                    stop("Final actor check refused");return;
                }
            }
            reader.validate(p);
            const auto task=reader.read("GET_SCRIPT_TASK_STATUS",{cop.lo,cop.hi,21,0})[0];
            if(task>10||!script_task_terminal(static_cast<int>(task))||!Study::same(reader.player(),p.ref)||
               reader.scalar("GET_PLAYER_WANTED_LEVEL",p.ref)||!reader.flag("IS_PED_SHOOTING",bad)||
               !reader.read("_0x85BB783A449A3082",{bad.lo,bad.hi,p.ref.lo,p.ref.hi,0})[0]||host->is_blocked()){
                stop("Officer busy or threat changed");return;
            }
            active_=false;consumed_=true;
            const auto result=port.checked_call("TASK_COMBAT_PED",{cop.lo,cop.hi,bad.lo,bad.hi,0,0,2500,0});
            message_=result.state==NativeCallState::Returned?"Officer task returned. Observe actual response":"Officer task uncertain. No resend";
        }catch(...){stop("Witness check or dispatch failed. No automatic retry");}
    }
};
}
