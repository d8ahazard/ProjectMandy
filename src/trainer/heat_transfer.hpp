// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "police_observation.hpp"
#include "camera_target_probe.hpp"
#include "incident_report.hpp"
#include <functional>

namespace mandy {
// Keep the gameplay ray separate from the action. Native menu navigation may
// pause the script for seconds, so retain identity, never a position or task.
class HeatAim {
    struct Pick { Entity actor{},npc{};std::uint64_t actor_model{},model{},process{},seen{}; };
    NativePort& port_;
    CameraTargetProbe ray_;
    CameraProbeFrame frame_{};
    Pick recent_{},locked_{};
    std::uint64_t next_{},sequence_{},opened_{},closed_{},sent_{};
    bool menu_{},latched_{};
    bool fresh(std::uint64_t now)const{
        return recent_.npc&&now>=recent_.seen&&now-recent_.seen<=450;
    }
    Slots read(const char* name,std::initializer_list<std::uint64_t> args){
        const auto result=port_.checked_call(name,args);
        if(result.state!=NativeCallState::Returned)throw std::runtime_error("Target observation unavailable");
        return result.values;
    }
    void sample(std::uint64_t now,std::uint64_t process){
        if(ray_.pending()){
            if(frame_.process!=process||now-sent_>400){ray_.cancel();return;}
            const auto hit=ray_.select_surface(frame_,now);
            if(!hit||!hit->entity)return;
            const auto e=hit->entity;
            if(!(read("DOES_ENTITY_EXIST",{e.lo,e.hi})[0]&255)||
               !(read("IS_ENTITY_A_PED",{e.lo,e.hi})[0]&255))return;
            const auto model=read("GET_ENTITY_MODEL",{e.lo,e.hi})[0];
            if(model)recent_={frame_.actor,e,frame_.model,model,process,sent_};
            return;
        }
        if(now<next_||ray_.draining()||ray_.transport_uncertain())return;
        next_=now+125;
        const auto actor=slot_value<Entity>(read("PLAYER_PED_ID",{}));
        if(!actor||!(read("DOES_ENTITY_EXIST",{actor.lo,actor.hi})[0]&255))return;
        const auto model=read("GET_ENTITY_MODEL",{actor.lo,actor.hi})[0];
        const auto origin=slot_value<Vec3>(read("GET_FINAL_RENDERED_CAM_COORD",{}));
        const auto v=slot_value<Vec3>(read("GET_FINAL_RENDERED_CAM_ROT",{2}));
        frame_={actor,model,process,origin,{-std::sin(v.z)*std::cos(v.x),std::cos(v.z)*std::cos(v.x),std::sin(v.x)}};
        sent_=now;ray_.select_surface(frame_,now,120.f);
    }
public:
    explicit HeatAim(NativePort& p):port_(p),ray_(p,false,true){}
    bool locked()const{return latched_&&static_cast<bool>(locked_.npc);}
    bool preview(std::uint64_t now)const{return latched_?locked():fresh(now);}
    void advance(std::uint64_t now,std::uint64_t process,bool verified,bool wanted,bool menu,std::uint64_t opening){
        if(!verified||!process){recent_=locked_={};latched_=false;ray_.cancel();return;}
        ray_.service();
        if((opening&&opening!=sequence_)||(menu&&!menu_&&!opening)){
            // Opening time comes from input, even when the next script callback
            // runs only after the native command resumes gameplay.
            const auto at=opening?opening:now;
            sequence_=opening;opened_=at;latched_=true;closed_=0;
            locked_=fresh(at)&&recent_.process==process?recent_:Pick{};
            recent_={};ray_.cancel();
        }
        menu_=menu;
        if(menu){closed_=0;return;}
        if(latched_){
            if(!closed_)closed_=now;
            if(now-closed_<=2500)return;
            latched_=false;locked_={};
        }
        if(!wanted){recent_={};ray_.cancel();return;}
        try{sample(now,process);}catch(...){ray_.cancel();recent_={};}
    }
    struct Selection {
        Entity npc{};std::uint64_t model{};bool expired{},menu{};
    };
    Selection selection(std::uint64_t now,std::uint64_t process,Entity actor,std::uint64_t model)const{
        if(!latched_)return {};
        if(!locked())return {{},0,false,true};
        const bool invalid=now<opened_||now-opened_>60000||locked_.process!=process||
            actor.lo!=locked_.actor.lo||actor.hi!=locked_.actor.hi||model!=locked_.actor_model;
        return {locked_.npc,locked_.model,invalid,true};
    }
};

// A single explicit attempt. Only the actor-specific clear is permitted here.
// The global red-search operation cannot distinguish the two actors.
class HeatTransfer {
    using Study=PoliceObservation;
    using Reader=Study::Reader;
    using Actor=Study::Actor;
    struct Signals { int stars,incident,pursuers;bool aware; };
    NativePort& port_;
    CameraTargetProbe ray_;
    std::function<void(std::string)> log_;
    CameraProbeFrame frame_{};
    Actor target_{};
    Signals source_{};
    std::function<std::optional<std::uint32_t>()> resolve_;
    std::function<bool(Entity,bool)> set_law_;
    // Observed uniform model in this test scene. This does not identify
    // an officer's duty state or cover every uniform in the game.
    static constexpr std::uint64_t patrol_model=0xfb38739e1536b27full;
    bool mark_only_{},patrol_only_{};
    int desired_{},matches_{};
    std::uint64_t began_{},sent_{},next_{},last_match_{},clear_at_{};
    bool aiming_{},observing_{},cleared_{};
    int confirmed_{},survived_{},incident_{-1};
    std::string message_;
    static std::string fields(const Signals& s){
        return std::to_string(s.stars)+"/"+std::to_string(s.incident)+"/"+std::to_string(s.pursuers)+"/"+std::to_string(s.aware);
    }
    static Signals signals(const Reader& r,Entity e){
        const auto stars=r.scalar("GET_PLAYER_WANTED_LEVEL",e);
        const auto id=std::bit_cast<std::int64_t>(r.read("_0xC6083B9EAAA46238",{e.lo,e.hi,0,0})[0]);
        const auto count=r.scalar("_0x6CD3654A4EA32D06",e);
        if(stars>6||id<INT32_MIN||id>INT32_MAX||count>255)throw std::runtime_error("Invalid police data");
        return {static_cast<int>(stars),static_cast<int>(id),static_cast<int>(count),r.flag("_0xCCDE4ED762A365A5",e)};
    }
    bool finish(std::string msg){
        ray_.cancel();controlling_=aiming_=observing_=batch_=false;message_=std::move(msg);
        log_("end "+message_);return false;
    }
    static bool human(const Reader& r,Entity e){
        return r.ped(e)&&!r.flag("IS_PED_A_PLAYER",e)&&r.flag("IS_PED_HUMAN",e);
    }
    static bool eligible(const Reader& r,Entity e){
        return !r.flag("IS_ENTITY_A_MISSION_ENTITY",e)&&!r.vehicle(e);
    }
    static bool clean(const Signals& s){return !s.stars&&!s.pursuers&&s.incident==-1;}
    bool can_report(const Signals& s)const{
        return clean(s)||(mark_only_&&desired_==5&&s.stars>0&&s.stars<5);
    }
    static bool ready(const FeatureQualification& q,const HostApi* api){
        return q.native_profile_verified&&q.sandbox_world_targets_verified&&q.heat_transfer_reads_verified&&q.incident_report_verified&&
               q.reticle_vehicle_entry_verified&&q.power_crime_verified&&api&&api->major==1&&api->size>=kBaseHostApiSize&&
               api->game_build&&api->game_build()==1794606036&&api->is_blocked&&!api->is_blocked()&&api->world_get_all;
    }
    Actor player(const Reader& r)const{
        if(!Study::same(frame_.actor,r.player()))throw std::runtime_error("Player changed");
        r.validate({frame_.actor,frame_.model,{},0});
        return r.actor(frame_.actor,{});
    }
    // Re-enumerate on the game thread. Never trust a previous handle after despawn.
    struct Nearby {
        std::array<Entity,Study::capacity+1> refs{};
        int count{};
        explicit Nearby(const HostApi* api){
            constexpr Entity sentinel{0x71717,0x81818};
            refs.back()=sentinel;count=api->world_get_all(0,refs.data(),Study::capacity);
            if(count<0||count>Study::capacity||!Study::same(refs.back(),sentinel))throw std::runtime_error("World scan failed");
        }
        bool has(Entity e)const{
            return std::any_of(refs.begin(),refs.begin()+count,[&](Entity x){return Study::same(e,x);});
        }
    };
    // Pair reads are aim signals only. Never label a bystander an officer.
    void witnesses(const Reader& r,const Nearby& world,const Actor& p){
        std::string pairs;
        for(int i=0;i<world.count;++i){
            const auto e=world.refs[i];
            if(!e||Study::same(e,p.ref)||Study::same(e,target_.ref)||!human(r,e))continue;
            const auto aim=[&](Entity other){return r.read("_0x85BB783A449A3082",{e.lo,e.hi,other.lo,other.hi,0})[0]!=0;};
            const bool at_player=aim(p.ref),at_npc=aim(target_.ref);
            if(at_player||at_npc)pairs+=" "+Study::key(e)+"@"+std::to_string(r.scalar("GET_ENTITY_MODEL",e))+
                "="+(at_player?"P":"")+(at_npc?"N":"");
        }
        log_("aim signals"+(pairs.empty()?std::string(" none"):pairs));
    }
    // Snapshot the loaded set once. A later spawn must never inherit a report.
    struct Suspect {
        Actor actor{};
        std::uint32_t group{};
        int incident{-1};
        unsigned matches{};
        bool attempted{},gone{};
    };
    std::vector<Entity> roster_;
    std::vector<Suspect> reported_;
    std::size_t cursor_{},poll_{};
    std::uint64_t observe_until_{};
    bool batch_{};
    unsigned already_{},skipped_{};
    static std::uint32_t responder(const Reader& r,Entity e){
        if(!human(r,e)||r.flag("IS_ENTITY_A_MISSION_ENTITY",e))return 0;
        // The wrapper sign-extends its 32-bit group key. Do not use appearance.
        const auto group=static_cast<std::uint32_t>(r.scalar("GET_PED_RELATIONSHIP_GROUP_DEFAULT_HASH",e));
        switch(group){
        case 0xa49e591cu: // COP
        case 0x98787966u: // SWAT
        case 0xad7b8c13u: // MILITARY
            return group;
        default:return 0;
        }
    }
    struct Fighter {Actor actor;std::uint32_t group;};
    struct Duel {
        Fighter from,to;
        bool sent{},gone{},previous_damage{},shot{},aim{},hit{},aimed_shot{},player_aim{};
        bool engaged{},repair_attempted{},prepared{},response_shot{},response_damage{},response_hit{},response_aim{},response_player{};
        int incident{-1},pursuers{-1};
        unsigned matches{};
        bool confirmed{};
        std::uint64_t task{UINT64_MAX},ordered_at{};
        unsigned drift{},drift_samples{};
    };
    std::vector<Fighter> fighters_;
    std::vector<Duel> duels_;
    bool conflict_{},suspect_mode_{},all_nearby_{},rogue_{};
    std::uint64_t dispatch_at_{},cleanup_wait_{};
    static bool fighting_ready(const FeatureQualification& q){
        return q.responder_group_verified&&q.animal_combat_verified&&q.conflict_reads_verified;
    }
    static bool pair_damage(const Reader& r,Entity from,Entity to){
        return (r.read("HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY",{to.lo,to.hi,from.lo,from.hi,0,0})[0]&255)!=0;
    }
    bool participant(const Reader& r,const Fighter& f,Entity player,bool check_wanted)const{
        const auto e=f.actor.ref;
        if(Study::same(e,player)||!human(r,e)||r.flag("IS_ENTITY_A_MISSION_ENTITY",e)||
           r.scalar("GET_ENTITY_MODEL",e)!=f.actor.model)return false;
        if(f.group){
            if(!suspect_mode_&&owns(e))return true;
            return responder(r,e)==f.group;
        }
        if(!check_wanted)return true;
        const auto b=signals(r,e);
        return b.stars>0&&b.incident>=0;
    }
    // In this build the group is hostile to itself, friendly to the
    // player. Confirm the live relationship in both directions per pair.
    // The rogue group is antagonistic toward police and military, neutral
    // toward the observed player group. Leave the on-duty partner untouched.
    std::uint32_t rivals()const{return rogue_?0xb94fc338u:0xe3410bc9u;}
    struct Membership {
        Fighter fighter;
        std::uint32_t original;
        bool unblock{},law{},default_set{},current_set{};
        bool verify_only{},law_not_written{};
        std::uint32_t assigned{};
    };
    bool owns(Entity e)const{
        return std::any_of(changed_.begin(),changed_.end(),
            [&](const auto& change){return Study::same(change.fighter.actor.ref,e);});
    }
    static std::uint32_t default_group(const Reader& r,Entity e){
        return static_cast<std::uint32_t>(r.scalar("GET_PED_RELATIONSHIP_GROUP_DEFAULT_HASH",e));
    }
    static bool law(const Reader& r,Entity e){return r.flag("_0xCC532654BF7AE433",e);}
    static bool blocked(const Reader& r,Entity e){return r.flag("_GET_BLOCKING_OF_NON_TEMPORARY_EVENTS",e);}
    std::vector<Membership> changed_;
    static std::uint32_t current_group(const Reader& r,Entity e){
        return static_cast<std::uint32_t>(r.scalar("GET_PED_RELATIONSHIP_GROUP_HASH",e));
    }
    static auto relationship(const Reader& r,Entity a,Entity b){
        return r.read("GET_RELATIONSHIP_BETWEEN_PEDS",{a.lo,a.hi,b.lo,b.hi})[0];
    }
    bool enlist(const Reader& r,const Fighter& f,Entity player_ref){
        const auto e=f.actor.ref;
        const auto original=current_group(r,e);
        if(!original)return false;
        if(!owns(e)){
            if(original==rivals()||default_group(r,e)!=f.group)return false;
            const bool initial_law=law(r,e),initial_block=blocked(r,e);
            if(initial_law&&!set_law_)return false;
            changed_.push_back({f,original});
            auto& change=changed_.back();
            if(!initial_block){
                change.unblock=true;
                r.read("SET_BLOCKING_OF_NON_TEMPORARY_EVENTS",{e.lo,e.hi,1});
            }
            change.default_set=true;
            r.read("SET_PED_RELATIONSHIP_GROUP_DEFAULT_HASH",{e.lo,e.hi,rivals()});
            change.current_set=true;
            r.read("SET_PED_RELATIONSHIP_GROUP_HASH",{e.lo,e.hi,rivals()});
            if(initial_law&&law(r,e)){
                change.law=set_law_(e,false);
                if(!change.law)return false;
            }
            log_("combat role actor="+Study::key(e)+" law="+std::to_string(initial_law)+
                 " now="+std::to_string(law(r,e))+" blocked="+std::to_string(blocked(r,e))+
                 " on_foot="+std::to_string(!r.vehicle(e)));
        }
        return default_group(r,e)==rivals()&&current_group(r,e)==rivals()&&!law(r,e)&&
               blocked(r,e)&&relationship(r,e,player_ref)<=2;
    }
    // Log each field independently. A task status transition alone is not
    // evidence of a role change, nor does it establish an actual attack.
    struct Role {
        std::uint32_t base,current;
        bool duty,block;
    };
    static Role role(const Reader& r,Entity e){
        return {default_group(r,e),current_group(r,e),law(r,e),blocked(r,e)};
    }
    static std::string role_text(const Role& v){
        return " default="+std::to_string(v.base)+" current="+std::to_string(v.current)+
               " law="+std::to_string(v.duty)+" blocked="+std::to_string(v.block);
    }
    unsigned drift(const Role& v)const{
        return (v.duty?1u:0u)|(v.base!=rivals()?2u:0u)|(v.current!=rivals()?4u:0u)|(!v.block?8u:0u);
    }
    void check_role(const Reader& r,const HostApi* api,const Actor& player_actor,Duel& d,
                    std::uint64_t now,bool combat){
        const auto a=d.from.actor.ref,b=d.to.actor.ref;
        const auto state=role(r,a);
        const auto fields_changed=drift(state);
        if(d.task==UINT64_MAX||d.drift!=fields_changed){
            log_("combat role sample actor="+Study::key(a)+role_text(state)+
                 " after_ms="+std::to_string(now-d.ordered_at));
            d.drift_samples=0;
        }
        d.drift=fields_changed;
        // Only repair a sustained reset to the captured police role, once.
        // Do not repeat the crime report, task clear or attack order.
        if(!rogue_||!fields_changed||d.repair_attempted||++d.drift_samples<2||
           d.matches<3||combat||d.engaged||d.shot||d.hit||now<d.ordered_at||
           now-d.ordered_at>19000)return;
        const auto it=std::find_if(changed_.begin(),changed_.end(),[&](const auto& m){
            return Study::same(m.fighter.actor.ref,a);
        });
        if(it==changed_.end()||(state.base!=rivals()&&state.base!=it->fighter.group)||
           (state.current!=rivals()&&state.current!=it->original)||
           (state.duty&&!it->law)||(!state.block&&!it->unblock)){
            d.repair_attempted=true;
            log_("combat role ownership changed actor="+Study::key(a));
            return;
        }
        if(!law(r,b)||r.vehicle(a)||r.vehicle(b)||api->is_blocked()||
           !Study::same(r.player(),player_actor.ref))return;
        d.repair_attempted=true;
        if(!state.block)r.read("SET_BLOCKING_OF_NON_TEMPORARY_EVENTS",{a.lo,a.hi,1});
        if(state.base!=rivals())r.read("SET_PED_RELATIONSHIP_GROUP_DEFAULT_HASH",{a.lo,a.hi,rivals()});
        if(state.current!=rivals())r.read("SET_PED_RELATIONSHIP_GROUP_HASH",{a.lo,a.hi,rivals()});
        if(state.duty&&law(r,a))set_law_(a,false);
        const auto after=role(r,a);
        log_("combat role repair actor="+Study::key(a)+role_text(after)+
             " verified="+std::to_string(!drift(after)&&relationship(r,a,b)>=4&&
                                          relationship(r,a,player_actor.ref)<=2));
    }
    void restore_groups(const Reader& r){
        // Restore independent fields even if the engine already changed another.
        for(int budget=8;budget>0&&!changed_.empty();--budget){
            auto change=changed_.back();changed_.pop_back();
            const auto e=change.fighter.actor.ref;
            try{
                if(!same_body(r,change.fighter)||Study::same(e,r.player())){++gone_;continue;}
                if(!r.scalar("GET_ENTITY_HEALTH",e)){++dead_;continue;}
                if(r.flag("IS_ENTITY_A_MISSION_ENTITY",e)){++protected_;continue;}
                if(change.verify_only){
                    // Re-read once after a game tick. A failed compare/exchange
                    // made no write. Only that no-op may be retried, and only
                    // if both original groups still match the same responder.
                    auto v=role(r,e);
                    if(change.law_not_written&&!v.duty&&v.base==change.fighter.group&&
                       v.current==change.original){
                        set_law_(e,true);
                        v=role(r,e);
                    }
                    const bool verified=(!change.default_set||v.base==change.fighter.group)&&
                        (!change.current_set||v.current==change.original)&&(!change.law||v.duty)&&
                        (!change.unblock||!v.block);
                    log_("combat restore check actor="+Study::key(e)+role_text(v)+
                         " verified="+std::to_string(verified));
                    if(verified)++restored_;
                    else ++restore_failed_;
                    continue;
                }
                bool ok=true,changed=false;
                auto restore=[&](const char* field,auto fn){
                    try{if(fn())return;}catch(const std::exception&){}
                    ok=false;
                    log_("combat restore unconfirmed actor="+Study::key(e)+" field="+field);
                };
                if(change.default_set)restore("default",[&]{
                    const auto group=default_group(r,e);
                    if(group!=(change.assigned?change.assigned:rivals())){changed|=group!=change.fighter.group;return true;}
                    r.read("SET_PED_RELATIONSHIP_GROUP_DEFAULT_HASH",{e.lo,e.hi,change.fighter.group});
                    return default_group(r,e)==change.fighter.group;
                });
                if(change.current_set)restore("current",[&]{
                    const auto group=current_group(r,e);
                    if(group!=(change.assigned?change.assigned:rivals())){changed|=group!=change.original;return true;}
                    r.read("SET_PED_RELATIONSHIP_GROUP_HASH",{e.lo,e.hi,change.original});
                    return current_group(r,e)==change.original;
                });
                if(change.law)restore("law",[&]{
                    if(law(r,e))return true;
                    change.law_not_written=!set_law_(e,true);
                    return law(r,e);
                });
                if(change.unblock)restore("events",[&]{
                    if(blocked(r,e))r.read("SET_BLOCKING_OF_NON_TEMPORARY_EVENTS",{e.lo,e.hi,0});
                    return !blocked(r,e);
                });
                if(!ok){
                    change.verify_only=true;
                    changed_.push_back(change);
                    break;
                }
                if(changed)++skipped_;
                else ++restored_;
            }catch(const std::exception&){
                ++restore_failed_;log_("combat restore unconfirmed actor="+Study::key(e)+" field=identity");
            }
        }
        if(changed_.empty()){
            log_("combat groups restored="+std::to_string(restored_)+" changed="+std::to_string(skipped_)+
                 " gone="+std::to_string(gone_)+" dead="+std::to_string(dead_)+
                 " protected="+std::to_string(protected_)+" failed="+std::to_string(restore_failed_));
            if(restore_failed_)message_+=" | Restore unconfirmed "+std::to_string(restore_failed_);
        }
    }
    unsigned restored_{},restore_failed_{},gone_{},dead_{},protected_{};
    static bool same_body(const Reader& r,const Fighter& f){
        const auto e=f.actor.ref;
        return r.local(e)&&r.flag("IS_ENTITY_A_PED",e)&&!r.flag("IS_PED_A_PLAYER",e)&&
               r.scalar("GET_ENTITY_MODEL",e)==f.actor.model;
    }
    // Per-command snapshot. Role edits and wanted reports have different lifetimes.
    // Never use a task registration or a native return as evidence of an attack.
    struct Subject {
        Fighter body{};
        bool selected{},ready{},reported{},confirmed{},shot{},engaged{},hit{},aimed_player{};
        bool old_damage{},lost{},repaired{},handled{};
        int incident{-1},stars{-1};
        unsigned matches{},orders{};
        std::uint64_t retry{};
        Fighter target{};
    };
    struct Crowd {
        std::vector<Subject> people;
        HeatAim::Selection pick{};
        unsigned scope{},stars{},intensity{},reports{},denied{},selected{},applied{};
        bool retire{},scanned{},prepared{},full{};
        std::size_t index{};
    } crowd_;
    bool controlling_{};
    static constexpr std::uint32_t civilian=0xe884f9b9u, hostile=0x62bec64au, infighting=0xe3410bc9u;
    std::uint32_t crowd_group()const{
        if(crowd_.retire)return civilian;
        // For a single attacker use the group hostile to other local groups.
        // A crowd needs hostility *within* its own group.
        return crowd_.selected>1?infighting:hostile;
    }
    static bool present(const Reader& r,const Fighter& f,Entity user,bool foot){
        const auto e=f.actor.ref;
        return e&&!Study::same(e,user)&&human(r,e)&&!r.flag("IS_ENTITY_A_MISSION_ENTITY",e)&&
            r.scalar("GET_ENTITY_MODEL",e)==f.actor.model&&(!foot||!r.vehicle(e));
    }
    std::string crowd_status()const{
        unsigned fight=0,hit=0,shots=0,confirmed=0,active=0;
        for(const auto& s:crowd_.people)if(s.selected){
            fight+=s.engaged;hit+=s.hit;shots+=s.shot;confirmed+=s.confirmed;
            active+=s.ready&&!s.lost;
        }
        auto out=std::to_string(crowd_.applied)+"/"+std::to_string(crowd_.selected)+" applied";
        if(crowd_.retire)out+=" | Off duty "+std::to_string(active);
        if(crowd_.intensity)out+=" | Combat "+std::to_string(fight)+" | Fired "+std::to_string(shots)+" | Hit "+std::to_string(hit);
        if(crowd_.stars)out+=" | Stars confirmed "+std::to_string(confirmed)+" | Reports "+std::to_string(crowd_.reports)+
            " | Skipped "+std::to_string(crowd_.denied);
        return out;
    }
    void scan_crowd(const Reader& r,const Actor& p){
        auto& c=crowd_;
        for(int budget=12;budget&&cursor_<roster_.size();--budget){
            const auto e=roster_[cursor_++];
            if(!human(r,e)||r.flag("IS_ENTITY_A_MISSION_ENTITY",e)||(c.intensity&&r.vehicle(e)))continue;
            const auto a=r.actor(e,p.at);
            if(a.distance2>35.f*35.f)continue;
            const bool officer=responder(r,e)||law(r,e);
            const bool candidate=(!(c.retire||c.scope==2)||officer)&&
                (!c.pick.npc||(Study::same(c.pick.npc,e)&&c.pick.model==a.model));
            c.people.push_back({{a,default_group(r,e)},candidate});
        }
        if(cursor_!=roster_.size())return;
        std::stable_sort(c.people.begin(),c.people.end(),[](const auto& a,const auto& b){
            return a.body.actor.distance2<b.body.actor.distance2;
        });
        for(auto& s:c.people)if(s.selected){
            if(!c.scope&&c.selected)s.selected=false;
            else ++c.selected;
        }
        if(!c.selected){finish(c.pick.npc?"Locked NPC unavailable":"No eligible targets within 35 m");return;}
        if(c.intensity&&c.people.size()<2){finish("No other NPC on foot nearby to fight");return;}
        c.scanned=true;
        log_("npc selected="+std::to_string(c.selected)+" nearby="+std::to_string(c.people.size()));
    }
    bool change_role(const Reader& r,const Fighter& body,Entity user){
        const auto e=body.actor.ref;
        const auto prev=role(r,e);
        const auto dest=crowd_group();
        if(!prev.current||!prev.base||prev.base!=body.group||(prev.duty&&!set_law_))return false;
        changed_.push_back({body,prev.current});
        auto& saved=changed_.back();
        saved.assigned=dest;
        // Ambient scripts can own event blocking. A combat request does
        // not require canceling their task tree or rewriting that flag.
        saved.default_set=prev.base!=dest;
        saved.current_set=prev.current!=dest;
        if(saved.default_set)r.read("SET_PED_RELATIONSHIP_GROUP_DEFAULT_HASH",{e.lo,e.hi,dest});
        if(saved.current_set)r.read("SET_PED_RELATIONSHIP_GROUP_HASH",{e.lo,e.hi,dest});
        saved.law=prev.duty;
        if(prev.duty&&law(r,e)&&!set_law_(e,false))return false;
        const auto v=role(r,e);
        log_("npc role actor="+Study::key(e)+role_text(v));
        return v.base==dest&&v.current==dest&&!v.duty&&relationship(r,e,user)<=2;
    }
    void crowd_report(const Reader& r,Subject& s,std::uint64_t now){
        auto& c=crowd_;
        const auto e=s.body.actor.ref;
        const auto before=signals(r,e);
        if(before.stars>=static_cast<int>(c.stars)){++already_;return;}
        const auto cap=r.read("GET_MAX_WANTED_LEVEL",{})[0];
        const auto key=!c.full&&resolve_?resolve_():std::nullopt;
        const auto score=r.read("GET_WANTED_LEVEL_THRESHOLD",{c.stars})[0];
        if(!key||!*key||!score||score>32767||cap<c.stars||cap>6){
            c.full=true;++c.denied;return;
        }
        IncidentReport report(e,*key,static_cast<std::uint16_t>(score));
        r.read("REPORT_CRIME",{report.argument()});
        ++c.reports;s.reported=true;dispatch_at_=now+150;
        log_("npc report actor="+Study::key(e)+" requested="+std::to_string(c.stars)+" before="+fields(before));
    }
    void order(const Reader& r,Subject& s,Entity user,std::uint64_t now){
        const auto a=s.body.actor.ref;
        const auto pos=r.actor(a,{}).at;
        float best=35.f*35.f;
        bool responder_target=false;
        Fighter enemy{};
        for(const auto& other:crowd_.people){
            if(Study::same(a,other.body.actor.ref)||other.lost)continue;
            if(!present(r,other.body,user,true))continue;
            const auto distance=r.actor(other.body.actor.ref,pos).distance2;
            // Prefer another selected responder, even if a bystander is
            // closer. Keep the nearest fallback for a lone responder.
            const bool peer=crowd_.scope==2&&other.selected&&other.ready;
            if(distance>35.f*35.f||(responder_target&&!peer))continue;
            if(responder_target==peer&&distance>=best)continue;
            responder_target=peer;best=distance;enemy=other.body;
        }
        if(!enemy.actor.ref){s.retry=now+3000;return;}
        const auto b=enemy.actor.ref;
        s.target=enemy;s.old_damage=pair_damage(r,a,b);
        const auto rank=relationship(r,a,b);
        log_("npc targeting actor="+Study::key(a)+" target="+Study::key(b));
        r.read("REGISTER_HATED_TARGETS_AROUND_PED",{a.lo,a.hi,fslot(35.f),0});
        // Let the game select a threat first. Fall back to a specific opponent
        // when there is no combat, never restart an ongoing fight every tick.
        const bool seek=crowd_.intensity==2&&!(s.orders%2)&&current_group(r,a)==crowd_group();
        if(seek)r.read("TASK_COMBAT_HATED_TARGETS",{a.lo,a.hi,xy_slot(pos),fslot(pos.z),fslot(35.f),20000,0,0,0,fslot(1.f)});
        else r.read("TASK_COMBAT_PED",{a.lo,a.hi,b.lo,b.hi,0,0,20000,0});
        ++s.orders;s.retry=now+4000;
        log_("npc order actor="+Study::key(a)+" target="+Study::key(b)+" seek="+std::to_string(seek)+
             " rank="+std::to_string(rank)+" attempt="+std::to_string(s.orders));
    }
    void observe_subject(const Reader& r,Subject& s,const Actor& p,const Signals& user,std::uint64_t now){
        const auto e=s.body.actor.ref;
        if(!present(r,s.body,p.ref,crowd_.intensity!=0)){s.lost=true;return;}
        const auto state=signals(r,e);
        if(crowd_.retire||crowd_.intensity){
            auto v=role(r,e);
            const auto dest=crowd_group();
            // Reporting a crime changes the active group to the in-game
            // suspect group. The original group is still our assigned role.
            const bool suspect=crowd_.intensity&&v.base==dest&&v.current==0xb94fc338u&&
                (s.reported||state.stars>0||state.incident>=0);
            if(!s.repaired&&(v.base!=dest||(v.current!=dest&&!suspect)||v.duty)){
                const auto it=std::find_if(changed_.begin(),changed_.end(),[&](const auto& m){
                    return Study::same(m.fighter.actor.ref,e);
                });
                // Dispatch can republish the captured role during pursuit.
                // Repair that rollback once, never overwrite a third party's role.
                if(it!=changed_.end()&&(v.base==dest||v.base==it->fighter.group)&&
                   (v.current==dest||v.current==it->original)&&(!v.duty||it->law)){
                    s.repaired=true;
                    if(v.base!=dest)r.read("SET_PED_RELATIONSHIP_GROUP_DEFAULT_HASH",{e.lo,e.hi,dest});
                    if(v.current!=dest)r.read("SET_PED_RELATIONSHIP_GROUP_HASH",{e.lo,e.hi,dest});
                    if(v.duty&&law(r,e))set_law_(e,false);
                    v=role(r,e);log_("npc repair actor="+Study::key(e)+role_text(v));
                }
            }
            if(v.base!=dest||(v.current!=dest&&!suspect)||v.duty||relationship(r,e,p.ref)>2){
                log_("npc role lost actor="+Study::key(e)+role_text(v));s.lost=true;return;
            }
        }
        if(crowd_.retire)return;
        const bool match=state.stars>=static_cast<int>(crowd_.stars)&&state.stars>0&&state.incident>=0&&state.incident!=user.incident;
        s.matches=match?(s.incident==state.incident?s.matches+1:1):0;
        s.confirmed|=s.matches>=3;
        if(s.stars!=state.stars||s.incident!=state.incident||s.matches==3)
            log_("npc state actor="+Study::key(e)+" state="+fields(state)+" samples="+std::to_string(s.matches)+" player="+fields(user));
        s.incident=state.incident;s.stars=state.stars;
        if(!crowd_.intensity)return;
        const auto b=s.target.actor.ref;
        const bool target=b&&present(r,s.target,p.ref,true);
        const bool combat=target&&(r.read("IS_PED_IN_COMBAT",{e.lo,e.hi,b.lo,b.hi})[0]&255);
        const bool shot=r.flag("IS_PED_SHOOTING",e);
        const bool hit=b&&!s.old_damage&&same_body(r,s.target)&&pair_damage(r,e,b);
        const bool aimed=r.read("_0x85BB783A449A3082",{e.lo,e.hi,p.ref.lo,p.ref.hi,0})[0]!=0;
        if((combat&&!s.engaged)||(shot&&!s.shot)||(hit&&!s.hit)||(aimed&&!s.aimed_player))
            log_("npc evidence actor="+Study::key(e)+" target="+Study::key(b)+" combat="+std::to_string(combat)+
                " shot="+std::to_string(shot)+" hit="+std::to_string(hit)+" player_aim="+std::to_string(aimed));
        s.engaged|=combat;s.shot|=shot;s.hit|=hit;s.aimed_player|=aimed;
        if(combat||shot||hit)s.retry=now+4000;
        if(hit)s.old_damage=true;
        if(now>=s.retry&&(!s.orders||(crowd_.intensity==2&&s.orders<6)))order(r,s,p.ref,now);
    }
    void crowd_step(const Reader& r,const HostApi* api,std::uint64_t now){
        const auto p=player(r);
        auto& c=crowd_;
        if(now<began_||(!c.prepared&&now-began_>60000)){finish("NPC scan expired");return;}
        if(!c.scanned){scan_crowd(r,p);return;}
        if(!c.prepared){
            if(now<dispatch_at_)return;
            while(c.index<c.people.size()){
                auto& s=c.people[c.index++];
                if(!s.selected)continue;
                if(!present(r,s.body,p.ref,c.intensity!=0)||r.actor(s.body.actor.ref,p.at).distance2>35.f*35.f)continue;
                if(api->is_blocked()||!Study::same(p.ref,r.player())){finish("Session changed");return;}
                if((c.retire||c.intensity)&&!change_role(r,s.body,p.ref))continue;
                if(c.stars&&!c.intensity){
                    const auto prior=c.denied;
                    crowd_report(r,s,now);
                    if(prior!=c.denied)continue;
                }
                s.ready=true;++c.applied;
                return;
            }
            if(!c.applied){finish("No eligible targets remained. "+crowd_status());return;}
            c.prepared=true;observe_until_=now+(c.intensity==2?60000:20000);
            next_=now+150;
            log_("npc prepared "+crowd_status());
        }
        if(!c.retire&&now>=observe_until_){finish(crowd_status());return;}
        if(now<next_)return;
        const auto user=signals(r,p.ref);
        for(unsigned budget=0;budget<6&&poll_<c.people.size();){
            auto& s=c.people[poll_++];
            if(!s.ready||s.lost)continue;
            ++budget;const auto prior=s.orders;
            observe_subject(r,s,p,user,now);
            // Register enemies before reporting. Dispatch can replace
            // the active relationship immediately on accepting the report.
            if(c.intensity&&c.stars&&!s.handled&&!s.lost&&now>=dispatch_at_){
                s.handled=true;
                if(!api->is_blocked()&&Study::same(r.player(),p.ref)&&present(r,s.body,p.ref,true))
                    crowd_report(r,s,now);
                break;
            }
            if(prior!=s.orders)break; // At most one neighborhood query and new task per frame.
        }
        if(poll_==c.people.size()){
            poll_=0;next_=now+(c.retire?1500:250);
            message_=crowd_status();
            if(std::none_of(c.people.begin(),c.people.end(),[](const auto& s){return s.ready&&!s.lost;}))
                finish("Targets gone or changed. "+message_);
        }
    }
    void pair_fighters(){
        // Prefer reciprocal pairs. With odd numbers the spare fighter
        // targets the closest eligible opponent, never the player.
        if(!suspect_mode_)std::stable_sort(fighters_.begin(),fighters_.end(),
            [](const auto& a,const auto& b){return a.actor.distance2<b.actor.distance2;});
        const auto n=fighters_.size();
        changed_.reserve(n);
        std::vector<bool> assigned(n);
        for(std::size_t i=0;i<n;++i){
            if(assigned[i])continue;
            const auto& a=fighters_[i];
            std::size_t best=n;
            float distance{};
            for(std::size_t j=0;j<n;++j){
                if(i==j||(rogue_&&assigned[j]))continue;
                const auto& b=fighters_[j];
                if(suspect_mode_&&(bool(a.group)==bool(b.group)))continue;
                const auto x=a.actor.at.x-b.actor.at.x,y=a.actor.at.y-b.actor.at.y,z=a.actor.at.z-b.actor.at.z;
                const auto d=x*x+y*y+z*z;
                if(best==n||(assigned[best]&&!assigned[j])||(assigned[best]==assigned[j]&&d<distance)){
                    best=j;distance=d;
                }
            }
            if(best==n)continue;
            const auto& b=fighters_[best];
            duels_.push_back({a,b});assigned[i]=true;
            if(!assigned[best]){
                if(!rogue_)duels_.push_back({b,a});
                assigned[best]=true;
            }
        }
    }
    std::string combat_summary()const{
        unsigned sent=0,shots=0,aimed=0,hits=0,player_aim=0;
        for(const auto& duel:duels_){
            sent+=duel.sent;shots+=duel.shot;aimed+=duel.aimed_shot;hits+=duel.hit;player_aim+=duel.player_aim;
        }
        if(rogue_){
            unsigned confirmed=0,response=0;
            for(const auto& d:duels_){confirmed+=d.confirmed;response+=d.response_hit;}
            return "5 stars "+std::to_string(confirmed)+"/"+std::to_string(duels_.size())+
                " | Orders "+std::to_string(sent)+" | Hits by suspects "+std::to_string(hits)+
                " | Hits by police "+std::to_string(response);
        }
        return "Orders "+std::to_string(sent)+" | Firing "+std::to_string(shots)+
               " | On target "+std::to_string(aimed)+" | Damage "+std::to_string(hits)+" | Aimed at you "+std::to_string(player_aim);
    }
    bool prepare_rogue(const Reader& r,const HostApi* api,const Actor& p,Duel& d){
        const auto a=d.from.actor.ref,b=d.to.actor.ref;
        if(!law(r,a)||!law(r,b)||r.vehicle(a)||r.vehicle(b)||signals(r,a).stars||signals(r,b).stars||
           r.actor(a,p.at).distance2>35.f*35.f||r.actor(b,p.at).distance2>35.f*35.f){
            d.gone=true;return false;
        }
        const auto key=resolve_?resolve_():std::nullopt;
        const auto score=r.read("GET_WANTED_LEVEL_THRESHOLD",{5})[0];
        if(!key||!*key||!score||score>32767)throw std::runtime_error("Rogue report capacity unavailable");
        if(!enlist(r,d.from,p.ref)||!law(r,b)||relationship(r,a,b)<4||
           api->is_blocked()||!Study::same(r.player(),p.ref))
            throw std::runtime_error("Rogue role or police target unavailable");
        d.previous_damage=pair_damage(r,a,b);
        d.response_damage=pair_damage(r,b,a);
        // Release the patrol behavior once before reporting the former officer.
        r.read("CLEAR_PED_TASKS",{a.lo,a.hi,0,0});
        r.read("_CLEAR_PED_COMBAT_TARGETS",{a.lo,a.hi});
        IncidentReport report(a,*key,static_cast<std::uint16_t>(score));
        log_("rogue report suspect="+Study::key(a)+" officer="+Study::key(b)+
             " attitude="+std::to_string(relationship(r,a,b)));
        if(port_.checked_call("REPORT_CRIME",{report.argument()}).state!=NativeCallState::Returned)
            throw std::runtime_error("Rogue report uncertain. No retry");
        d.prepared=true;
        return true;
    }
    void observe_rogue(const Reader& r,Duel& d,Entity player_ref){
        const auto a=d.from.actor.ref,b=d.to.actor.ref;
        const auto state=signals(r,a);
        const bool match=state.stars==5&&state.incident>=0&&state.incident!=signals(r,player_ref).incident;
        d.matches=match?(state.incident==d.incident?d.matches+1:1):0;
        d.incident=state.incident;
        d.confirmed|=d.matches>=3;
        const bool shot=r.flag("IS_PED_SHOOTING",b);
        const bool aim=r.read("_0x85BB783A449A3082",{b.lo,b.hi,a.lo,a.hi,0})[0]!=0;
        const bool at_player=r.read("_0x85BB783A449A3082",{b.lo,b.hi,player_ref.lo,player_ref.hi,0})[0]!=0;
        const bool damage=pair_damage(r,b,a);
        const bool hit=damage&&!d.response_damage;
        if(d.matches==1||d.matches==3||d.pursuers!=state.pursuers||(shot&&!d.response_shot)||
           (aim&&!d.response_aim)||(at_player&&!d.response_player)||hit)
            log_("rogue read suspect="+Study::key(a)+" state="+fields(state)+" samples="+std::to_string(d.matches)+
                 " officer_shot="+std::to_string(shot)+" officer_aim="+std::to_string(aim)+
                 " officer_at_player="+std::to_string(at_player)+" officer_hit="+std::to_string(hit));
        d.pursuers=state.pursuers;d.response_shot|=shot;d.response_aim|=aim;
        d.response_player|=at_player;d.response_damage=damage;d.response_hit|=hit;
    }
    void conflict_step(const Reader& r,const HostApi* api,std::uint64_t now){
        const auto p=player(r);
        if(now<began_||now-began_>90000){finish("Combat window expired. "+combat_summary());return;}
        if(duels_.empty()){
            for(int remaining=12;cursor_<roster_.size()&&remaining>0;--remaining){
                const auto e=roster_[cursor_++];
                if(!human(r,e)||r.flag("IS_ENTITY_A_MISSION_ENTITY",e))continue;
                const auto group=responder(r,e);
                if(!group){
                    if(!suspect_mode_)continue;
                    const auto b=signals(r,e);
                    if(!b.stars||b.incident<0)continue;
                }
                const auto actor=r.actor(e,p.at);
                if(rogue_&&(actor.distance2>35.f*35.f||r.vehicle(e)||!law(r,e)||signals(r,e).stars))continue;
                fighters_.push_back({actor,group});
            }
            if(cursor_!=roster_.size())return;
            pair_fighters();cursor_=0;
            if(duels_.empty()){
                finish(suspect_mode_?"Need a wanted NPC and a responder":"Need two police or military NPCs");return;
            }
            log_("combat pairs orders="+std::to_string(duels_.size()));
        }
        if(cursor_<duels_.size()&&now>=dispatch_at_){
            auto& duel=duels_[cursor_++];
            if(!participant(r,duel.from,p.ref,true)||!participant(r,duel.to,p.ref,true)){
                duel.gone=true;
            }else{
                const auto a=duel.from.actor.ref,b=duel.to.actor.ref;
                if(!duel.prepared)duel.previous_damage=pair_damage(r,a,b);
                if(api->is_blocked()||!Study::same(r.player(),p.ref)){finish("Player changed");return;}
                // Only the manual responder clash changes active memberships.
                // The wanted-NPC mode must preserve the original police roles.
                if(rogue_){
                    if(!duel.prepared){
                        if(prepare_rogue(r,api,p,duel)){
                            --cursor_;dispatch_at_=now+350;
                        }else if(cursor_==duels_.size())observe_until_=now+20500;
                        return;
                    }
                    if(law(r,a)||!law(r,b)||current_group(r,a)!=rivals()||relationship(r,a,b)<4||
                       r.vehicle(a)||r.vehicle(b)){
                        finish("Rogue pair changed. "+combat_summary());return;
                    }
                }else if(!suspect_mode_){
                    if(!enlist(r,duel.from,p.ref)||!enlist(r,duel.to,p.ref)||
                       relationship(r,a,b)!=5||relationship(r,b,a)!=5){
                        finish("Opposing relationships unavailable. "+combat_summary());return;
                    }
                    if(api->is_blocked()||!Study::same(r.player(),p.ref)){finish("Player changed");return;}
                    // Drop the current dispatch target once. Do not clear
                    // the actor's entire task tree or reissue orders each tick.
                    r.read("_CLEAR_PED_COMBAT_TARGETS",{a.lo,a.hi});
                }
                const auto reply=port_.checked_call("TASK_COMBAT_PED",{a.lo,a.hi,b.lo,b.hi,0,0,20000,0});
                if(reply.state!=NativeCallState::Returned){finish("Combat order uncertain. No retry");return;}
                duel.sent=true;duel.ordered_at=now;dispatch_at_=now+(rogue_?150:75);
                log_("combat order from="+Study::key(a)+" to="+Study::key(b)+" groups="+
                     std::to_string(duel.from.group)+"/"+std::to_string(duel.to.group)+
                     " mutual_hostility="+std::to_string(!suspect_mode_&&!rogue_)+" rogue="+std::to_string(rogue_));
            }
            if(cursor_==duels_.size())observe_until_=now+20500;
        }
        if(cursor_&&now>=next_){
            for(std::size_t i=0;i<std::min<std::size_t>(cursor_,8);++i){
                auto& duel=duels_[poll_++%cursor_];
                if(duel.gone||!duel.sent)continue;
                if(!participant(r,duel.from,p.ref,false)||!participant(r,duel.to,p.ref,false)){
                    // A lethal hit can occur entirely between two samples.
                    // Read damage history only for the same two local bodies.
                    if(!duel.previous_damage&&same_body(r,duel.from)&&same_body(r,duel.to)&&
                       pair_damage(r,duel.from.actor.ref,duel.to.actor.ref)){
                        duel.hit=true;
                        log_("combat signal from="+Study::key(duel.from.actor.ref)+" to="+
                             Study::key(duel.to.actor.ref)+" aim=0 shot=0 new_damage=1 final_sample=1");
                    }
                    if(rogue_&&!duel.response_damage&&same_body(r,duel.from)&&same_body(r,duel.to)&&
                       pair_damage(r,duel.to.actor.ref,duel.from.actor.ref)){
                        duel.response_hit=true;
                        log_("rogue final suspect="+Study::key(duel.from.actor.ref)+" officer_hit=1");
                    }
                    duel.gone=true;continue;
                }
                const auto a=duel.from.actor.ref,b=duel.to.actor.ref;
                if(!suspect_mode_){
                    const auto task=r.read("GET_SCRIPT_TASK_STATUS",{a.lo,a.hi,21,0})[0];
                    const bool combat=(r.read("IS_PED_IN_COMBAT",{a.lo,a.hi,b.lo,b.hi})[0]&255)!=0;
                    if(rogue_)observe_rogue(r,duel,p.ref);
                    check_role(r,api,p,duel,now,combat);
                    if(duel.task!=task||(combat&&!duel.engaged))
                        log_("combat state actor="+Study::key(a)+" task="+std::to_string(task)+
                             " combat="+std::to_string(combat)+" reverted="+std::to_string(duel.drift!=0));
                    duel.task=task;duel.engaged|=combat;
                }
                const bool shot=r.flag("IS_PED_SHOOTING",a);
                const bool aim=r.read("_0x85BB783A449A3082",{a.lo,a.hi,b.lo,b.hi,0})[0]!=0;
                if(!duel.player_aim&&r.read("_0x85BB783A449A3082",{a.lo,a.hi,p.ref.lo,p.ref.hi,0})[0]){
                    duel.player_aim=true;
                    log_("combat player aim from="+Study::key(a)+" shot="+std::to_string(shot));
                }
                const bool damage=pair_damage(r,a,b);
                const bool edge=damage&&!duel.previous_damage;
                if((shot&&!duel.shot)||(aim&&!duel.aim)||(shot&&aim&&!duel.aimed_shot)||edge)
                    log_("combat signal from="+Study::key(a)+" to="+Study::key(b)+" aim="+
                         std::to_string(aim)+" shot="+std::to_string(shot)+" new_damage="+std::to_string(edge));
                duel.shot|=shot;duel.aim|=aim;duel.aimed_shot|=shot&&aim;duel.hit|=edge;duel.previous_damage=damage;
            }
            next_=now+75;
        }
        if(observe_until_&&now>=observe_until_){finish(combat_summary());return;}
        message_="Watching combat. "+combat_summary();
    }
    std::string totals()const{
        const auto confirmed=std::count_if(reported_.begin(),reported_.end(),[](const Suspect& s){return s.matches>=3;});
        return "5 stars confirmed "+std::to_string(confirmed)+"/"+std::to_string(reported_.size())+
               " | Already 5+ "+std::to_string(already_)+" | Skipped "+std::to_string(skipped_);
    }
    void batch_step(const Reader& r,const HostApi* api,std::uint64_t now){
        const auto p=player(r);
        if(now<began_||now-began_>120000){finish("Scan expired. "+totals());return;}
        // Consume a bounded number of handles, at most one submission per tick.
        for(int budget=0;cursor_<roster_.size()&&budget<12&&now>=dispatch_at_;++budget){
            const auto e=roster_[cursor_++];
            if(!human(r,e)||r.flag("IS_ENTITY_A_MISSION_ENTITY",e))continue;
            const auto group=responder(r,e);
            if(!group&&!all_nearby_)continue;
            const auto a=r.actor(e,p.at);
            if(all_nearby_&&a.distance2>35.f*35.f)continue;
            const auto before=signals(r,e);
            if(before.stars>=5){++already_;continue;}
            const auto cap=r.read("GET_MAX_WANTED_LEVEL",{})[0];
            if(cap<5||cap>6){finish("Five stars unavailable. "+totals());return;}
            const auto key=resolve_?resolve_():std::nullopt;
            const auto score=r.read("GET_WANTED_LEVEL_THRESHOLD",{5})[0];
            if(!key||!*key||!score||score>32767){
                skipped_+=static_cast<unsigned>(roster_.size()-cursor_+1);
                log_("Crime data or pool capacity unavailable. Stopping further reports");
                cursor_=roster_.size();break;
            }
            if(!Study::same(r.player(),p.ref)||api->is_blocked()){finish("Player changed. "+totals());return;}
            const auto current=signals(r,e);
            if(!human(r,e)||r.flag("IS_ENTITY_A_MISSION_ENTITY",e)||group!=responder(r,e)||r.scalar("GET_ENTITY_MODEL",e)!=a.model||
               current.stars!=before.stars||current.incident!=before.incident){++skipped_;continue;}
            IncidentReport report(e,*key,static_cast<std::uint16_t>(score));
            reported_.push_back({a,group});
            log_("responder request npc="+Study::key(e)+" group="+std::to_string(group)+
                 " before="+fields(current)+" score="+std::to_string(score));
            const auto outcome=port_.checked_call("REPORT_CRIME",{report.argument()});
            if(outcome.state!=NativeCallState::Returned){
                finish("Report uncertain. Stopped without retry. "+totals());return;
            }
            reported_.back().attempted=true;dispatch_at_=now+150;
            break;
        }
        if(cursor_==roster_.size()&&!observe_until_){
            if(reported_.empty()){
                finish(already_||skipped_?totals():all_nearby_?"No eligible NPCs within 35 m":"No eligible police or military loaded");return;
            }
            observe_until_=now+30000;
        }
        // Retain the last confirmed state if a confirmed actor subsequently unloads.
        if(!reported_.empty()&&now>=next_){
            const auto player_state=signals(r,p.ref);
            for(std::size_t i=0;i<std::min<std::size_t>(reported_.size(),12);++i){
                auto& item=reported_[poll_++%reported_.size()];
                const auto e=item.actor.ref;
                if(item.gone||!item.attempted)continue;
                if(responder(r,e)!=item.group||r.scalar("GET_ENTITY_MODEL",e)!=item.actor.model){
                    item.gone=true;log_("responder lost npc="+Study::key(e));continue;
                }
                const auto state=signals(r,e);
                const bool match=state.stars==5&&state.incident>=0&&state.incident!=player_state.incident;
                const auto old=item.matches;
                item.matches=match?(state.incident==item.incident?old+1:1):0;
                item.incident=state.incident;
                if(item.matches==1||item.matches==3||(!match&&old))
                    log_("responder read npc="+Study::key(e)+" state="+fields(state)+
                         " samples="+std::to_string(item.matches)+" player="+fields(player_state));
            }
            next_=now+(reported_.size()>240?100:250);
        }
        if(observe_until_&&now>=observe_until_){finish(totals());return;}
        message_=observe_until_?totals():all_nearby_?"Checking nearby NPCs...":"Checking police and military...";
    }
    // Short observation window across a manual clear or report, including
    // the time after the search scan finishes. This never submits a request.
    std::uint64_t track_until_{},track_next_{},track_process_{},track_model_{};
    Entity track_player_{};
    std::string last_state_;
    void submit(const Reader& r,const HostApi* api,Entity hit,std::uint64_t now){
        const auto p=player(r);
        Nearby world(api);
        if(hit&&(!r.local(hit)||Study::same(hit,p.ref))){finish("Aim at an available local NPC");return;}
        const bool aimed=hit&&r.flag("IS_ENTITY_A_PED",hit);
        if(aimed&&!world.has(hit)){finish("Aimed character is no longer in the area");return;}
        if(aimed){
            if(!human(r,hit)||!eligible(r,hit)){finish("Aimed target is protected or unavailable");return;}
            target_=r.actor(hit,p.at);
        }else{
            std::vector<Actor> candidates;
            for(int i=0;i<world.count;++i){
                const auto e=world.refs[i];
                if(!e||Study::same(e,p.ref)||!human(r,e))continue;
                const auto a=r.actor(e,p.at);
                if(a.distance2<=35.f*35.f&&(!patrol_only_||a.model==patrol_model))candidates.push_back(a);
            }
            std::stable_sort(candidates.begin(),candidates.end(),[](auto& a,auto& b){return a.distance2<b.distance2;});
            for(const auto& a:candidates)if(eligible(r,a.ref)&&can_report(signals(r,a.ref))){target_=a;break;}
            if(!target_.ref){finish(patrol_only_?"No matching patrol model on foot within 35 m":"No available person on foot within 35 m");return;}
        }
        const auto e=target_.ref;
        const auto before=signals(r,e);
        log_(std::string("select ")+(aimed?"reticle":"nearest")+" player="+Study::key(p.ref)+" npc="+Study::key(e)+
             " model="+std::to_string(target_.model)+" metres="+std::to_string(std::sqrt(target_.distance2))+
             " stars/incident/pursuers/aware player="+fields(source_)+" npc="+fields(before));
        if(!can_report(before)){finish("Target already has a police record");return;}
        const auto pos=[](Vec3 v){return std::to_string(v.x)+","+std::to_string(v.y)+","+std::to_string(v.z);};
        log_("locations player="+pos(p.at)+" npc="+pos(target_.at));
        witnesses(r,world,p);
        r.validate(target_);player(r);
        const auto cap=r.read("GET_MAX_WANTED_LEVEL",{})[0];
        const auto current=signals(r,p.ref);
        const auto checked=signals(r,e);
        if(cap>6||cap<static_cast<unsigned>(desired_)||current.stars!=source_.stars||
           current.incident!=source_.incident||!eligible(r,e)||!human(r,e)||!can_report(checked)||
           checked.incident!=before.incident||checked.stars!=before.stars||api->is_blocked()){
            finish("Wanted level or target changed before transfer");return;
        }
        // Unlike player escalation, this game route can first allocate both
        // the suspect's police component and its law response component.
        const auto key=resolve_?resolve_():std::nullopt;
        if(!key||!*key){finish("Crime data or pool capacity unavailable. No report sent");return;}
        const auto score=r.read("GET_WANTED_LEVEL_THRESHOLD",{static_cast<unsigned>(desired_)})[0];
        if(!score||score>32767){finish("Invalid crime threshold. No report sent");return;}
        IncidentReport report(e,*key,static_cast<std::uint16_t>(std::max<std::uint64_t>(score,100)));
        if(api->is_blocked()||!Study::same(r.player(),p.ref)){finish("Player changed before report");return;}
        r.validate(target_);
        aiming_=false;observing_=true;sent_=now;next_=now+200;
        log_("request stars="+std::to_string(desired_)+" patrol_model_only="+std::to_string(patrol_only_)+
             " threshold="+std::to_string(score)+" submitted_score="+std::to_string(std::max<std::uint64_t>(score,100)));
        const auto outcome=port_.checked_call("REPORT_CRIME",{report.argument()});
        log_("npc report state="+std::to_string(static_cast<int>(outcome.state))+
             " class="+std::to_string(*key)+" score="+std::to_string(score)+" mark_only="+std::to_string(mark_only_));
        if(outcome.state!=NativeCallState::Returned){finish("NPC request unconfirmed. No retry");return;}
        message_=std::string(aimed?"Aimed NPC":"Nearest NPC")+" at "+std::to_string(static_cast<int>(std::round(std::sqrt(target_.distance2))))+" m. Checking pursuit...";
    }
    void observe(const Reader& r,const HostApi* api,std::uint64_t now){
        const auto ms=now-sent_;
        const auto p=player(r);const auto e=target_.ref;
        Nearby world(api);
        if(!world.has(e)){finish("Target left the area. Transfer unconfirmed");return;}
        r.validate(target_);
        const auto a=signals(r,p.ref),b=signals(r,e);
        log_("+"+std::to_string(ms)+"ms player="+fields(a)+" npc="+fields(b));
        if(ms>=1000&&(!last_witness_||now-last_witness_>=3000)){
            witnesses(r,world,p);last_witness_=now;
        }
        if(mark_only_){
            // Independent test. Even if the player acquires a new incident,
            // this branch has no release, global heat edit or task dispatch.
            if(b.stars>=desired_&&b.incident>=0&&b.incident!=a.incident){
                matches_=incident_==b.incident?matches_+1:1;incident_=b.incident;
            }else matches_=0;
            if(matches_>=3){
                message_="NPC "+std::to_string(b.stars)+" star"+(b.stars==1?"":"s")+
                         (b.pursuers?" and pursued":". No pursuer confirmed");
            }else if(b.stars<desired_&&ms>=1000){
                message_="NPC "+std::to_string(b.stars)+" of "+std::to_string(desired_)+" stars observed";
            }
            else if(ms>=5000)message_="NPC wanted state unconfirmed";
            if(ms>=30000){finish(message_);return;}
            next_=now+(ms<2000?250:ms<6000?500:2000);
            return;
        }
        // Require repeated evidence of a distinct incident AND actual pursuers.
        const bool held=b.stars==source_.stars&&b.pursuers>0&&b.incident>=0&&b.incident!=source_.incident;
        if(!cleared_){
            if(!held||incident_!=b.incident||now-last_match_>1000)confirmed_=0;
            if(held){++confirmed_;incident_=b.incident;last_match_=now;}
            if(confirmed_>=3&&ms<=5000&&source_.incident>=0&&a.incident==source_.incident&&a.stars==source_.stars){
                player(r);r.validate(target_);
                if(!eligible(r,e)||!human(r,e)||api->is_blocked()){finish("Target changed before release");return;}
                cleared_=true;clear_at_=now;
                const auto reply=port_.checked_call("CLEAR_PLAYER_WANTED_LEVEL",{p.ref.lo,p.ref.hi});
                log_("player-only release state="+std::to_string(static_cast<int>(reply.state)));
                message_="Checking player release and NPC pursuit";
            }else if(ms>=5000)message_="No verified handoff. Player heat untouched";
        }else{
            survived_=held&&b.incident==incident_&&!a.stars&&!a.pursuers&&a.incident==-1?survived_+1:0;
            if(survived_>=3&&now-clear_at_>=1000)message_="NPC pursuit observed. Check red search stars";
            else message_="Pursuit handoff unconfirmed";
        }
        if(ms>=30000){finish(message_);return;}
        next_=now+(ms<2000?250:ms<6000?500:2000);
    }
    std::uint64_t last_witness_{};
public:
    HeatTransfer(NativePort& port,std::function<void(std::string)> sink,std::function<std::optional<std::uint32_t>()> resolve,
                 std::function<bool(Entity,bool)> set_law={})
        :port_(port),ray_(port,false,true),log_(std::move(sink)),resolve_(std::move(resolve)),set_law_(std::move(set_law)){}
    void track_player(const HostApi* api,const FeatureQualification& q,std::uint64_t now,std::uint64_t process){
        if(!process||!ready(q,api))return;
        try{
            Reader r{port_};
            const auto e=r.player();
            if(!r.ped(e))return;
            track_player_=e;track_model_=r.scalar("GET_ENTITY_MODEL",e);
            track_process_=process;track_until_=now+120000;track_next_=now+250;
            last_state_=fields(signals(r,e));
            log_("player baseline actor="+Study::key(e)+" state="+last_state_);
        }catch(const std::exception&){track_until_=0;}
    }
    bool control(const HostApi* api,const FeatureQualification& q,std::uint64_t now,std::uint64_t process,bool allowed,
                 const HeatAim* aim,std::string_view action,unsigned scope,unsigned stars,unsigned intensity){
        if(action=="npc.stop"){
            if(!batch_){message_="No active NPC group";return false;}
            finish("NPC control stopped. Restoring roles");return true;
        }
        const bool retire=action=="npc.retire";
        const bool fight=action=="npc.attack"||action=="npc.both";
        const bool report=action=="npc.report"||action=="npc.both";
        if(!retire&&!fight&&!report)return false;
        if(!allowed||scope>2||stars<1||stars>5||intensity<1||intensity>2||
           !process||!ready(q,api)||!q.responder_group_verified||!port_.checked_calls_available()){
            message_="NPC controls unavailable";return false;
        }
        if((fight||retire)&&(!fighting_ready(q)||!q.animal_attack_verified||!set_law_||
           !port_.available("SET_PED_RELATIONSHIP_GROUP_DEFAULT_HASH")||
           !port_.available("SET_PED_RELATIONSHIP_GROUP_HASH")||!port_.available("GET_RELATIONSHIP_BETWEEN_PEDS")||
           (fight&&(!port_.available("REGISTER_HATED_TARGETS_AROUND_PED")||!port_.available("TASK_COMBAT_HATED_TARGETS")||
                    !port_.available("TASK_COMBAT_PED"))))){
            message_="NPC role or combat natives unavailable";return false;
        }
        if(active()&&(!batch_||!changed_.empty()||!observe_until_)){
            message_="Stop and restore roles before starting a new action";return false;
        }
        if(active())finish("Replaced NPC observation");
        if(!begin_responders(api,q,now,process,true,false,false,true,false,true))return false;
        crowd_={};controlling_=true;
        crowd_.scope=scope;crowd_.stars=report?stars:0;crowd_.intensity=fight?intensity:0;crowd_.retire=retire;
        if(!scope&&aim){
            crowd_.pick=aim->selection(now,process,frame_.actor,frame_.model);
            if(crowd_.pick.expired)return finish("Target expired. Aim and reopen the menu");
        }
        log_("npc command action="+std::string(action)+" scope="+std::to_string(scope)+
             " stars="+std::to_string(crowd_.stars)+" aggression="+std::to_string(crowd_.intensity));
        return true;
    }
    bool npc_only()const{return batch_||((aiming_||observing_)&&mark_only_);}
    bool begin_responders(const HostApi* api,const FeatureQualification& q,std::uint64_t now,std::uint64_t process,bool allowed,bool conflict=false,bool suspects=false,bool all_nearby=false,bool rogue=false,bool manual=false){
        if(active()&&(batch_||!observing_||now-sent_<5000)&&!(conflict&&batch_&&!conflict_&&observe_until_))return false;
        if(rogue&&(!conflict||suspects||all_nearby||!port_.available("CLEAR_PED_TASKS")))
            return finish("Rogue responders unavailable");
        if(conflict&&(!fighting_ready(q)||!port_.available("TASK_COMBAT_PED")||!port_.available("IS_PED_SHOOTING")||
           !port_.available("HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY")||(!suspects&&
           (!port_.available("SET_PED_RELATIONSHIP_GROUP_HASH")||!port_.available("GET_PED_RELATIONSHIP_GROUP_HASH")||
            !port_.available("GET_RELATIONSHIP_BETWEEN_PEDS")||!q.animal_attack_verified||
            !port_.available("SET_PED_RELATIONSHIP_GROUP_DEFAULT_HASH")||!port_.available("_0xCC532654BF7AE433")||
            !port_.available("SET_BLOCKING_OF_NON_TEMPORARY_EVENTS")||!port_.available("_GET_BLOCKING_OF_NON_TEMPORARY_EVENTS")||
            !port_.available("_CLEAR_PED_COMBAT_TARGETS")||!port_.available("IS_PED_IN_COMBAT")||
            !port_.available("GET_SCRIPT_TASK_STATUS")))))return finish("Combat proof unavailable");
        if(active())finish(batch_?totals():"Observation replaced by responder request");
        if(!process||!allowed||!ready(q,api)||!q.responder_group_verified||!port_.checked_calls_available()||
           !port_.available("GET_PED_RELATIONSHIP_GROUP_DEFAULT_HASH")||ray_.draining())
            return finish("Police and military targeting unavailable");
        try{
            Reader r{port_};
            const auto e=r.player();
            if(!r.ped(e))return finish("Player unavailable");
            const auto cap=r.read("GET_MAX_WANTED_LEVEL",{})[0];
            if(!manual&&(!conflict||rogue)&&(cap<5||cap>6))return finish("Maximum wanted level is below five or invalid");
            frame_={e,r.scalar("GET_ENTITY_MODEL",e),process,{},{}};
            Nearby world(api);
            all_nearby_=all_nearby&&!conflict;fighters_.clear();duels_.clear();conflict_=conflict;suspect_mode_=suspects;rogue_=rogue;dispatch_at_=now;cleanup_wait_=0;
            roster_.clear();reported_.clear();cursor_=poll_=0;already_=skipped_=restored_=restore_failed_=gone_=dead_=protected_=0;
            for(int i=0;i<world.count;++i){
                const auto candidate=world.refs[i];
                if(!candidate||Study::same(e,candidate))continue;
                if(std::none_of(roster_.begin(),roster_.end(),[&](Entity x){return Study::same(candidate,x);}))
                    roster_.push_back(candidate);
            }
            if(roster_.empty())return finish("No other characters loaded");
            track_player(api,q,now,process);
            began_=now;next_=now+250;observe_until_=0;batch_=true;
            message_=all_nearby_?"Checking nearby NPCs...":"Checking police and military...";
            log_("responder snapshot count="+std::to_string(roster_.size())+
                 " all_nearby="+std::to_string(all_nearby_)+" combat="+std::to_string(conflict_)+" suspect_mode="+std::to_string(suspect_mode_));
            return true;
        }catch(const std::exception& ex){return finish(ex.what());}
    }
    bool active()const{return aiming_||observing_||batch_||!changed_.empty();}
    bool fighting()const{return batch_&&conflict_;}
    bool needs_tick()const{return active()||ray_.draining()||track_until_!=0;}
    const std::string& message()const{return message_;}
    bool begin(const HostApi* api,const FeatureQualification& q,std::uint64_t now,std::uint64_t process,bool allowed,const HeatAim* aim=nullptr,unsigned npc_stars=0,bool patrol_only=false){
        if(active()&&(!observing_||now-sent_<5000)){
            log_("Already checking the previous request");return false;
        }
        if(active())finish("Observation replaced by a new manual attempt");
        log_("begin tick="+std::to_string(now));
        if(!allowed)return finish("Disable wanted overrides or finish the current wanted request");
        if(!process||!ready(q,api)||!port_.checked_calls_available())return finish("Transfer Heat needs verified police reads");
        if(ray_.draining())return finish("Previous camera query is finishing");
        try{
            Reader r{port_};const auto e=r.player();
            if(!r.ped(e))return finish("Player unavailable");
            source_=signals(r,e);
            track_player(api,q,now,process);
            if((npc_stars!=0&&npc_stars!=1&&npc_stars!=5)||(patrol_only&&npc_stars!=5))
                return finish("Invalid NPC report");
            mark_only_=npc_stars!=0;patrol_only_=patrol_only;matches_=0;
            desired_=mark_only_?static_cast<int>(npc_stars):source_.stars;
            if(mark_only_&&!clean(source_))return finish("Start the NPC test without a player incident");
            if(!desired_)return finish("Get active wanted stars first");
            began_=now;target_={};confirmed_=survived_=0;cleared_=false;last_witness_=0;incident_=-1;
            frame_={e,r.scalar("GET_ENTITY_MODEL",e),process,{},{}};
            if(mark_only_){submit(r,api,{},now);return active();}
            if(aim){
                const auto pick=aim->selection(now,process,e,frame_.model);
                log_(std::string("pre-menu ")+(pick.npc?"locked "+Study::key(pick.npc):"nearest"));
                if(pick.expired)return finish("Target lock expired. Aim and reopen the menu");
                if(pick.npc){
                    if(!r.ped(pick.npc)||r.scalar("GET_ENTITY_MODEL",pick.npc)!=pick.model)
                        return finish("Locked person lost. No substitute selected");
                    submit(r,api,pick.npc,now);return active();
                }
                if(pick.menu){submit(r,api,{},now);return active();}
            }
            if(q.sandbox_camera_ray_verified&&q.sandbox_rendered_view_verified){
                frame_.origin=slot_value<Vec3>(r.read("GET_FINAL_RENDERED_CAM_COORD",{}));
                const auto v=slot_value<Vec3>(r.read("GET_FINAL_RENDERED_CAM_ROT",{2}));
                frame_.direction={-std::sin(v.z)*std::cos(v.x),std::cos(v.z)*std::cos(v.x),std::sin(v.x)};
                ray_.select_surface(frame_,now,120.f);
                if(!ray_.pending())return finish(ray_.message());
                aiming_=true;message_="Checking the person under the reticle";
            }else submit(r,api,{},now);
            return active();
        }catch(const std::exception& ex){return finish(ex.what());}
    }
    void advance(const HostApi* api,const FeatureQualification& q,std::uint64_t now,std::uint64_t process,bool allowed){
        if(track_until_&&now>=track_next_){
            track_next_=now+250;
            try{
                const Reader r{port_};
                if(now>=track_until_||process!=track_process_||!ready(q,api)||!Study::same(r.player(),track_player_)||
                   !r.ped(track_player_)||r.scalar("GET_ENTITY_MODEL",track_player_)!=track_model_)track_until_=0;
                else{
                    const auto value=fields(signals(r,track_player_));
                    if(value!=last_state_){
                        log_("player transition actor="+Study::key(track_player_)+" old="+last_state_+" new="+value);
                        last_state_=value;
                    }
                }
            }catch(const std::exception&){track_until_=0;}
        }
        if(!batch_&&!changed_.empty()){
            if(process!=frame_.process){
                log_("combat cleanup abandoned on process change");changed_.clear();
            }else if(ready(q,api)&&fighting_ready(q)){
                cleanup_wait_=0;restore_groups(Reader{port_});
            }else if(!cleanup_wait_)cleanup_wait_=now;
            else if(now<cleanup_wait_||now-cleanup_wait_>5000){
                log_("combat cleanup unavailable remaining="+std::to_string(changed_.size()));
                message_+=" | Restore unavailable";changed_.clear();
            }
            return;
        }
        if(!active()&&!ray_.draining())return;
        if(process!=frame_.process||!ready(q,api)){
            if(active())finish("Session or police availability changed");
            return;
        }
        if(q.sandbox_camera_ray_verified)ray_.service();
        if(!active())return;
        if(!allowed){finish("Wanted controls changed. Transfer stopped");return;}
        try{
            const Reader r{port_};
            if(batch_){
                if(!q.responder_group_verified){finish("Responder identity unavailable");return;}
                if(controlling_){
                    if((crowd_.intensity||crowd_.retire)&&(!fighting_ready(q)||!q.animal_attack_verified)){
                        finish("NPC control proof lost");return;
                    }
                    crowd_step(r,api,now);return;
                }
                if(conflict_){
                    if(!fighting_ready(q)){finish("Combat proof lost");return;}
                    conflict_step(r,api,now);return;
                }
                batch_step(r,api,now);return;
            }
            if(aiming_){
                if(now-began_>800||!q.sandbox_camera_ray_verified||!ray_.pending()){finish("Reticle query expired");return;}
                const auto hit=ray_.select_surface(frame_,now);
                if(ray_.pending())return;
                if(!hit&&ray_.last_result().rejection!="no-hit"){finish(ray_.message());return;}
                submit(r,api,hit?hit->entity:Entity{},now);
            }else if(now>=next_)observe(r,api,now);
        }catch(const std::exception& ex){finish(ex.what());}
    }
};
}
