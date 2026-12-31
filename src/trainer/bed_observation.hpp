// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "host_abi.hpp"
#include "player_handoff_schedule.hpp"
#include "json.hpp"
#include <array>
#include <cstddef>

namespace mandy {
// Explicit script-thread sample only. A scenario type is evidence of use,
// never an assumption that the activity is sleep, or that a slot is free.
class BedObservation {
    NativePort& port;
    using Object=json::Value::Object;
    Slots read(std::string_view name,std::initializer_list<std::uint64_t> args) {
        if(!port.available(name))throw std::runtime_error(std::string(name)+" unavailable");
        const auto r=port.checked_call(name,args);
        if(r.state!=NativeCallState::Returned)throw std::runtime_error(std::string(name)+" failed");
        return r.values;
    }
    static bool same(Entity a,Entity b){return a.lo==b.lo&&a.hi==b.hi;}
    Entity player(){return slot_value<Entity>(read("PLAYER_PED_ID",{}));}
    std::uint32_t persona(){
        auto id=static_cast<std::uint32_t>(read("GET_PLAYER_INDEX",{})[0]);
        return static_cast<std::uint32_t>(read("VI_GET_PLAYER_CHARACTER_HASH",{id})[0]);
    }
    Entity partner(std::uint32_t id){
        auto r=slot_value<Entity>(read("VI_GET_PERSISTENT_CHARACTER",{id}));
        if(!r||!(read("_IS_PERSISTENT_CHARACTER_VALID",{r.lo,r.hi})[0]&255))return {};
        if(static_cast<std::uint32_t>(read("VI_GET_PERSCHAR_CHARACTER_HASH",{r.lo,r.hi})[0])!=id)
            throw std::runtime_error("Persistent identity changed");
        return slot_value<Entity>(read("_GET_PERSCHAR_PED_INDEX",{r.lo,r.hi}));
    }
    static json::Value coords(const Slots& slots){
        auto v=slot_value<Vec3>(slots);
        if(!std::isfinite(v.x)||!std::isfinite(v.y)||!std::isfinite(v.z))throw std::runtime_error("Nonfinite coordinates");
        return json::Value::Array{double(v.x),double(v.y),double(v.z)};
    }
    json::Value sample(Entity actor){
        if(!actor||!(read("DOES_ENTITY_EXIST",{actor.lo,actor.hi})[0]&255)
          ||!(read("IS_ENTITY_A_PED",{actor.lo,actor.hi})[0]&255))return Object{{"loaded",false}};
        Object v{{"loaded",true},{"model",std::to_string(read("GET_ENTITY_MODEL",{actor.lo,actor.hi})[0])},
                 {"position",coords(read("GET_ENTITY_COORDS",{actor.lo,actor.hi,1}))}};
        try {
            v["interior"]=std::to_string(static_cast<std::uint32_t>(read("GET_INTERIOR_FROM_ENTITY",{actor.lo,actor.hi})[0]));
            auto using_scenario=[&]{return bool(read("IS_PED_USING_ANY_SCENARIO",{actor.lo,actor.hi,0})[0]&255);};
            const bool in_use=using_scenario();
            v["using_scenario"]=in_use;
            v["heading"]=double(float_value(read("GET_ENTITY_HEADING",{actor.lo,actor.hi})[0]));
            if(in_use){
                auto kind=[&]{return static_cast<std::uint32_t>(read("_GET_SCENARIO_POINT_TYPE_PED_IS_USING",{actor.lo,actor.hi})[0]);};
                auto point=[&]{return slot_value<Entity>(read("_GET_SCENARIO_POINT_PED_IS_USING",{actor.lo,actor.hi,0}));};
                const auto type=kind();
                const auto pt=point();
                const bool exists=pt&&(read("DOES_SCENARIO_POINT_EXIST",{pt.lo,pt.hi})[0]&255);
                json::Value pos;
                if(exists)pos=coords(read("_GET_SCENARIO_POINT_COORDS",{pt.lo,pt.hi,1}));
                if(!using_scenario()||kind()!=type||!same(point(),pt))throw std::runtime_error("Interaction changed");
                v["point_exists"]=exists;
                v["type"]=std::to_string(type);
                if(exists)v["point_position"]=pos;
            }
        }catch(const std::exception& e){v["unavailable"]=e.what();}
        return v;
    }
public:
    struct Seat { Entity actor{},point{};std::uint32_t role{},type{},room{};Vec3 pos{};std::uint64_t until{}; };
    json::Value test(Seat& seat,bool remember,std::uint64_t now) {
        const Seat saved=seat;
        seat={};
        try {
            const auto a=player();
            const auto id=persona();
            if(!a||(id!=0xd058819fu&&id!=0x072b3ff4u))throw std::runtime_error("No story player");
            auto room=[&](Entity e){return static_cast<std::uint32_t>(read("GET_INTERIOR_FROM_ENTITY",{e.lo,e.hi})[0]);};
            auto pos=[&](Entity e){return slot_value<Vec3>(read("GET_ENTITY_COORDS",{e.lo,e.hi,1}));};
            auto point_pos=[&](Entity e){return slot_value<Vec3>(read("_GET_SCENARIO_POINT_COORDS",{e.lo,e.hi,1}));};
            auto close=[](Vec3 v,Vec3 w,float distance){return std::hypot(v.x-w.x,v.y-w.y,v.z-w.z)<=distance;};
            auto using_point=[&](Entity ped,Entity pt){return bool(read("IS_PED_USING_THIS_SCENARIO",{ped.lo,ped.hi,pt.lo,pt.hi})[0]&255);};
            auto valid=[&](Entity pt){return pt&&(read("DOES_SCENARIO_POINT_EXIST",{pt.lo,pt.hi})[0]&255);};
            const auto interior=room(a);
            if(remember){
                if(!(read("IS_PED_USING_ANY_SCENARIO",{a.lo,a.hi,0})[0]&255))throw std::runtime_error("Player is not using a scenario");
                const auto pt=slot_value<Entity>(read("_GET_SCENARIO_POINT_PED_IS_USING",{a.lo,a.hi,0}));
                if(!valid(pt)||!using_point(a,pt))throw std::runtime_error("No confirmed player-used point");
                const auto type=static_cast<std::uint32_t>(read("_GET_SCENARIO_POINT_TYPE_PED_IS_USING",{a.lo,a.hi})[0]);
                auto v=point_pos(pt);
                if(!type||!close(pos(a),v,3.0f)||!same(player(),a)||persona()!=id||!using_point(a,pt))
                    throw std::runtime_error("Player or scenario changed");
                seat={a,pt,id,type,interior,v,now+180000};
                return Object{{"captured",true},{"type",std::to_string(type)}};
            }
            auto pt=saved.point;
            if(!pt||now>=saved.until||!same(a,saved.actor)||id!=saved.role||interior!=saved.room)
                throw std::runtime_error("Capture the active player's interaction again");
            if(!valid(pt)||!close(point_pos(pt),saved.pos,0.15f)||!close(pos(a),saved.pos,8.f))
                throw std::runtime_error("Point moved or player left");
            const auto other=id==0xd058819fu?0x072b3ff4u:0xd058819fu;
            auto b=partner(other);
            if(!b||same(a,b)||!(read("DOES_ENTITY_EXIST",{b.lo,b.hi})[0]&255)||!(read("IS_ENTITY_A_PED",{b.lo,b.hi})[0]&255))
                throw std::runtime_error("Inactive story actor is not present");
            if(room(b)!=interior||!close(pos(b),saved.pos,25.f))throw std::runtime_error("Partner is outside this interior or too far away");
            if(using_point(b,pt))return Object{{"already_using",true}};
            if(using_point(a,pt)||slot_value<Entity>(read("_GET_PED_USING_SCENARIO_POINT",{pt.lo,pt.hi})))
                throw std::runtime_error("Point still occupied");
            if(!same(player(),a)||persona()!=id||!same(partner(other),b)||!valid(pt))throw std::runtime_error("Actor or point changed");
            // Experimental duration and defaults. No retries and no force/warp fallback.
            read("TASK_USE_SCENARIO_POINT",{b.lo,b.hi,pt.lo,pt.hi,0,15000,0,0,0,0,fslot(0.f),0,0});
            return Object{{"submitted",true},{"type",std::to_string(saved.type)}};
        }catch(const std::exception& e){return Object{{"error",e.what()}};}
    }
    // Private test only. Some scripted seats expose no scenario point while occupied.
    // Use the recorded seated transform, without changing ownership or teleporting either ped.
    json::Value position_test(const json::Value& request){
        try{
            const auto number=[&](const char* key){
                const auto* field=request.get(key);
                const double n=field?field->number(1e20):1e20;
                if(!std::isfinite(n)||std::abs(n)>100000.0)throw std::runtime_error("Invalid seat transform");
                return static_cast<float>(n);
            };
            const Vec3 spot{number("x"),number("y"),number("z")};
            const float heading=number("heading");
            if(heading<0||heading>=360)throw std::runtime_error("Invalid heading");
            auto a=player();const auto id=persona();
            if(!a||(id!=0xd058819fu&&id!=0x072b3ff4u))throw std::runtime_error("No player");
            const auto other=id==0xd058819fu?0x072b3ff4u:0xd058819fu;
            if(!request.get("target")||request.get("target")->text()!=std::to_string(other))throw std::runtime_error("Partner changed");
            auto b=partner(other);
            if(!b||same(a,b)||!(read("DOES_ENTITY_EXIST",{b.lo,b.hi})[0]&255)||!(read("IS_ENTITY_A_PED",{b.lo,b.hi})[0]&255))
                throw std::runtime_error("Partner missing");
            auto interior=[&](Entity e){return static_cast<std::uint32_t>(read("GET_INTERIOR_FROM_ENTITY",{e.lo,e.hi})[0]);};
            const auto room=interior(a);
            if(!room||room!=interior(b)||!request.get("room")||request.get("room")->text()!=std::to_string(room))
                throw std::runtime_error("Both characters must be home");
            auto distance=[&](Entity e){
                auto v=slot_value<Vec3>(read("GET_ENTITY_COORDS",{e.lo,e.hi,1}));
                return std::hypot(v.x-spot.x,v.y-spot.y,v.z-spot.z);
            };
            auto da=distance(a),db=distance(b);
            if(!(da>1.f&&da<=20.f&&db>.65f&&db<=20.f))throw std::runtime_error("Bed occupied or out of range");
            if(!same(a,player())||id!=persona()||!same(b,partner(other)))throw std::runtime_error("Character changed");
            auto style=request.get("pose");
            if(!style)throw std::runtime_error("Missing seat mode");
            if(style->text()=="nearest"){
                read("TASK_USE_NEAREST_SCENARIO_TO_COORD",{b.lo,b.hi,xy_slot(spot),fslot(spot.z),fslot(.85f),15000,0,0,0,0});
            }else{
                // Only reproduce an observed seated activity from this interior.
                const auto hash=static_cast<std::uint32_t>(read("_GET_SCENARIO_POINT_TYPE_PED_IS_USING",{b.lo,b.hi})[0]);
                if(!hash||style->text()!=std::to_string(hash)||!(read("IS_PED_USING_ANY_SCENARIO",{b.lo,b.hi,0})[0]&255))
                    throw std::runtime_error("Partner no longer using the sampled seat");
                read("TASK_START_SCENARIO_AT_POSITION",{b.lo,b.hi,hash,xy_slot(spot),fslot(spot.z),fslot(heading),15000,1,0,0,fslot(0.f),0});
            }
            return Object{{"submitted",true},{"target",std::to_string(other)}};
        }catch(const std::exception& e){return Object{{"error",e.what()}};}
    }
    // Handoff is a read-only preparation. The host validates both persistent
    // registrations again on the actual player-update thread.
    PlayerHandoffScheduleRequest handoff(std::uint32_t destination,std::uint64_t process,std::uint64_t correlation){
        const auto from=persona();
        if(!((from==0xd058819fu&&destination==0x072b3ff4u)||(from==0x072b3ff4u&&destination==0xd058819fu)))
            throw std::runtime_error("Story player changed");
        const auto source=player(),target=partner(destination);
        if(!source||!target||same(source,target)||!same(source,partner(from)))
            throw std::runtime_error("Both story characters need to be present");
        PlayerHandoffScheduleRequest request{};
        request.process_token=process;request.correlation=correlation;
        request.expected_index=static_cast<std::uint32_t>(read("GET_PLAYER_INDEX",{})[0]);
        request.expected_actor=source;request.expected_persona=from;
        request.expected_model=read("GET_ENTITY_MODEL",{source.lo,source.hi})[0];
        request.target=target;request.target_persona=destination;
        request.target_model=read("GET_ENTITY_MODEL",{target.lo,target.hi})[0];
        if(!request.expected_model||!request.target_model||!same(player(),source)||!same(partner(destination),target)||persona()!=from)
            throw std::runtime_error("Story characters changed");
        return request; // all three flags remain zero, including retire_previous
    }
    static bool measured_seat(Vec3 p,std::uint32_t room){
        if(room!=126465)return false;
        auto at=[&](float x,float y,float z){
            return (p.x-x)*(p.x-x)+(p.y-y)*(p.y-y)+(p.z-z)*(p.z-z)<.12f*.12f;
        };
        return at(1998.438f,1595.533f,25.413f)||at(1998.747f,1596.103f,25.404f);
    }
    bool at_bed(Entity ped){
        const auto room=static_cast<std::uint32_t>(read("GET_INTERIOR_FROM_ENTITY",{ped.lo,ped.hi})[0]);
        if(room!=126465)return false;
        auto p=slot_value<Vec3>(read("GET_ENTITY_COORDS",{ped.lo,ped.hi,1}));
        return measured_seat(p,room);
    }
    bool confirm_bed(const PlayerHandoffScheduleRequest& request,bool returning){
        if(persona()!=request.target_persona||!same(player(),request.target))return false;
        const auto other=partner(request.expected_persona);
        if(!same(other,request.expected_actor))return false;
        const auto seated=returning?request.target:other;
        const auto standing=returning?other:request.target;
        if(!at_bed(seated))return false;
        if(static_cast<std::uint32_t>(read("GET_INTERIOR_FROM_ENTITY",{standing.lo,standing.hi})[0])!=126465)return false;
        auto pos=slot_value<Vec3>(read("GET_ENTITY_COORDS",{standing.lo,standing.hi,1}));
        if(!(pos.z>25.62f&&pos.z<26.1f))return false;
        return same(player(),request.target)&&persona()==request.target_persona;
    }
    Entity live_actor(bool other){
        const auto id=persona();
        if(id!=0xd058819fu&&id!=0x072b3ff4u)throw std::runtime_error("No story player");
        const auto ped=other?partner(id==0xd058819fu?0x072b3ff4u:0xd058819fu):player();
        if(!ped||!bool(read("DOES_ENTITY_EXIST",{ped.lo,ped.hi})[0]&255)||
           !bool(read("IS_ENTITY_A_PED",{ped.lo,ped.hi})[0]&255)||(other&&same(ped,player())))
            throw std::runtime_error("Story actor not loaded");
        return ped;
    }
    explicit BedObservation(NativePort& p):port(p){}
    json::Value capture(bool qualified){
        try{
            if(!qualified||!port.checked_calls_available())throw std::runtime_error("Unqualified session");
            const auto actor=player();
            const auto id=persona();
            constexpr std::uint32_t lucia=0xd058819fu,jason=0x072b3ff4u;
            if(!actor||(id!=lucia&&id!=jason))throw std::runtime_error("No active story player");
            const auto other=id==lucia?jason:lucia;
            Object out{{"persona",std::to_string(id)},{"player",sample(actor)},{"partner_persona",std::to_string(other)}};
            if(port.available("_IS_OTHER_PROTAGONIST_AVAILABLE")){
                auto reported=port.checked_call("_IS_OTHER_PROTAGONIST_AVAILABLE",{});
                if(reported.state==NativeCallState::Returned)out["other_available"]=bool(reported.values[0]&255);
            }
            try{
                auto target=partner(other);
                if(same(actor,target))throw std::runtime_error("Partner resolved to player");
                auto observation=sample(target);
                if(!same(target,partner(other)))throw std::runtime_error("Partner changed");
                out["partner"]=observation;
            }catch(const std::exception& e){out["partner_error"]=e.what();}
            if(!same(actor,player())||persona()!=id)throw std::runtime_error("Player changed");
            return out;
        }catch(const std::exception& e){return Object{{"error",e.what()}};}
    }
};

// The house script keeps its interaction group alive across a player swap.
// Resolve its script handle for the native close. Slot numbers and handles can change or be reused.
struct BedPrompt {
    using Address=std::uint64_t;
    using Code=std::uint32_t;
    Address object{},pool{},actions{};
    Code slot{},generation{};
    Code handle()const{return (slot<<8)|((generation>>24)&127);}
    std::array<Code,4> handles{};
    struct Pool {
        Address data;
        Code stride,capacity;
        std::uint8_t unused[24];
        Address flags;
        Code mask;
    };
    static_assert(offsetof(Pool,flags)==0x28);
    static bool valid(Address a){return a>=0x10000&&a<0x7fffff000000ull;}
    // A high ASLR placement is normal on x64. Check space for the complete
    // title range used below, rather than rejecting the last 4 GiB outright.
    static bool valid_title(Address base){
        constexpr Address span=0xc000000;
        return valid(base)&&valid(base+span-1);
    }

    template<class Read>
    static bool identify(Address title,Read read,BedPrompt& result,const BedPrompt* previous=nullptr){
        if(!valid_title(title))return false;
        auto get=[&](Address a,auto& v){return valid(a)&&read(a,&v,sizeof(v));};
        Address groups{},entries{};
        Pool g{},e{};
        if(!get(title+0x98f84a0,groups)||!get(title+0xa9b3f48,entries)||
           !get(groups,g)||!get(entries,e)||!valid(g.data)||!valid(g.flags)||!valid(e.data)||!valid(e.flags)||
           g.stride!=32||g.capacity!=1850||g.mask!=0xffffff||
           e.stride!=3872||e.capacity!=320||e.mask!=0x1ffff)return false;
        if(previous&&(groups!=previous->pool||entries!=previous->actions||previous->slot>=g.capacity))return false;
        constexpr Code keys[]{0xe3f63a64,0xa313f24d,0x4c059837,0x7576ae41};
        auto match=[&](Code i,BedPrompt& found){
            Code generationNow{},count{};
            Address obj{},vt{},fn{},list{};
            if(!get(g.flags+i*4,generationNow)||(g.mask&~generationNow)||
               !get(g.data+i*g.stride+0x18,obj)||!valid(obj)||
               (previous&&(generationNow!=previous->generation||obj!=previous->object))||
               !get(obj,vt)||vt<title||vt>=title+0xc000000||!get(vt+8,fn)||fn!=title+0x369ab60||
               !get(obj+0xfc,count)||count!=4||!get(obj+0x100,list)||!get(list,found.handles))return false;
            if(previous&&found.handles!=previous->handles)return false;
            for(unsigned j=0;j<4;++j){
                const Code code=found.handles[j],idx=code&e.mask;
                Code stamp{},key{},script{};
                if(idx>=e.capacity||!get(e.flags+4*idx,stamp)||(e.mask&~stamp)||((stamp^code)&~e.mask))return false;
                const auto action=e.data+idx*e.stride;
                if(!get(action+0x24,key)||key!=keys[j]||!get(action+0x24c,script)||script!=0x5b5eeffe)return false;
            }
            found.object=obj;found.pool=groups;found.actions=entries;found.slot=i;found.generation=generationNow;
            Code registered{};
            return get(obj+0x150,registered)&&registered==found.handle()&&registered>1;
        };
        if(previous)return match(previous->slot,result);
        bool matched=false;
        for(Code i=0;i<g.capacity;++i){
            BedPrompt candidate{};
            if(!match(i,candidate))continue;
            if(matched)return false;
            result=candidate;matched=true;
        }
        return matched;
    }
    template<class Read,class Remove>
    static bool close(Address title,Read read,Remove remove){
        BedPrompt match{},verified{};
        if(!identify(title,read,match)||!identify(title,read,verified,&match))return false;
        return remove(verified.handle());
    }
};

// Bed input belongs to the seated actor. The manager derives both the action
// flags and the physical bindings from the context stack on its next refresh.
// Leave the entry in its inline storage, so it can be returned to the same
// occupant only if the game has not replaced or reused it.
class BedInput {
    using Address=std::uint64_t;
    using Word=std::uint32_t;
    using Entry=std::array<Word,4>;
    struct Layer {
        Entry primary,secondary;
        Word capacity,count;
        Address data;
        Entry entry;
        Word type,key,mode,reserved,priority,serial;
    };
    static_assert(offsetof(Layer,entry)==48&&offsetof(Layer,count)==36&&sizeof(Layer)==88);
    static constexpr Word bed=30;
    static constexpr Address layer_offset=0xf48+96*bed;
    static constexpr Entry empty{0xffff,0,0,0};
public:
    struct Ticket {
        Address table{};
        std::array<Layer,3> layers{};
    };
    enum class Result { Retry, Refresh, Verified };
private:
    PlayerHandoffScheduleRequest request_{};
    Ticket owned_{};
    std::uint64_t deadline_{},earliest_{};
    Entity occupant_{};
    bool returning_{},close_attempted_{},movement_checked_{},refreshing_{};

    template<class Read>
    static bool binding(Address table,unsigned code,bool active,Read read){
        const auto row=table+code*0x160ull;
        Word identity{},count{},mapped{};
        Address list{},binding{};
        std::uint8_t flags{},enabled{};
        if(!read(row+0x12c,&identity,4)||identity!=(code|(2u<<16))||
           !read(row+0x158,&flags,1)||(flags&0x1eu)!=(active?10u:8u)||
           !read(row+4,&count,4)||count!=1||
           !read(row+8,&list,8)||!BedPrompt::valid(list)||!read(list,&binding,8)||!BedPrompt::valid(binding)||
           !read(binding+0x18,&mapped,4)||mapped!=identity||
           !read(binding+0x41,&enabled,1)||enabled!=static_cast<unsigned>(active))return false;
        return true;
    }
    template<class Read>
    static bool bindings(Address table,bool active,Read read){
        // A logical action may be enabled without any physical input route.
        for(unsigned code:{541u,581u,249u,31u,28u,410u})
            if(!binding(table,code,active,read))return false;
        return true;
    }
public:
    static bool matches(Entity a,Entity b){return a.lo==b.lo&&a.hi==b.hi;}
    bool pending()const{return deadline_!=0;}
    void submitted(const PlayerHandoffScheduleRequest& request,bool from_bed,std::uint64_t now){
        request_=request;close_attempted_=movement_checked_=refreshing_=false;
        returning_=owned_.table&&matches(request.target,occupant_);
        deadline_=(from_bed||returning_)?now+8000:0;
        earliest_=now+200;
        if(!returning_)owned_={};
    }
    template<class Read,class Writable,class Exchange>
    static Result change(Address title,Ticket& owned,bool undo,bool verifying,Read read,Writable writable,Exchange exchange){
        if(!BedPrompt::valid_title(title))return Result::Retry;
        const auto manager=title+0xab778d0,slot=manager+layer_offset;
        // Check the qualified manager reference and both uses of its refresh byte.
        const auto match=[&](Address at,const std::array<std::uint8_t,7>& expected){
            std::array<std::uint8_t,7> observed{};
            return read(title+at,observed.data(),observed.size())&&observed==expected;
        };
        if(!match(0x50718f9,{0x48,0x8d,0x3d,0xd0,0x5f,0xb0,0x05})||
           !match(0x41cb481,{0x80,0x3d,0x8f,0xee,0x9a,0x06,1})||
           !match(0x41cb4b9,{0xc6,0x05,0x57,0xee,0x9a,0x06,0}))return Result::Retry;
        Address table{};
        Word floor{};
        std::uint8_t generation{},dirty{};
        const bool seated=undo==verifying,acquiring=!undo&&!verifying;
        if(!read(manager+0x2a45,&generation,1)||generation!=2||
           !read(manager+0x308,&table,8)||!BedPrompt::valid(table)||
           !read(manager+0x2a40,&floor,4)||!read(manager+0x2a47,&dirty,1)||dirty||
           (acquiring?owned.table!=0:owned.table!=table)||floor!=(seated?bed:0u)||
           !bindings(table,!seated,read))return Result::Retry;

        // The seated context can have two secondary input sets. Both compete
        // for the physical context button even after walking is restored.
        constexpr Word keys[]{0xdd9db122u,0x2bb53f1eu,0x908ce3b8u};
        constexpr Word tags[]{0x1e020074,0x21020098,0x2002009b};
        const Address slots[]{slot,slot+3*96,slot+2*96};
        const Word before=seated?1u:0u,after=1u-before;
        Ticket snapshot{table};
        for(unsigned i=0;i<3;++i){
            auto& current=snapshot.layers[i];
            const auto& saved=owned.layers[i];
            if(!acquiring&&!saved.data)continue;
            if(!read(slots[i],&current,sizeof(current)))return Result::Retry;
            if(i&&acquiring&&!current.count){current={};continue;}
            // A new interaction can cycle the focus slot while the original
            // occupant stays seated. Never revive a retired focus entry.
            if(i==2&&undo&&!verifying&&!current.count&&current.primary==empty&&current.secondary==empty&&
               current.key==keys[i]&&current.serial!=saved.serial){
                current={};
                continue;
            }
            const auto& expected=seated?current.entry:empty;
            if(current.capacity!=1||current.data!=slots[i]+offsetof(Layer,entry)||
               current.type!=13||current.key!=keys[i]||current.entry[0]!=tags[i]||
               current.entry[2]!=(i?2u:0u)||current.entry[3]!=2||
               (current.serial&0xffff)!=(tags[i]>>16)||current.count!=before||
               current.primary!=expected||current.secondary!=expected)return Result::Retry;
            if(i==1&&current.entry[1]!=snapshot.layers[0].entry[1])return Result::Retry;
            if(i==2){
                // Only detach this secondary set if it is actually competing
                // for the context button in the measured bed configuration.
                if(current.mode!=2||current.reserved!=2||current.priority!=2||
                   !snapshot.layers[1].data)return Result::Retry;
                if(acquiring){
                    Word shared{},context{},identity{};
                    std::uint64_t mask{};
                    const auto competing=table+475*0x160ull;
                    if(!read(competing+0x128,&identity,4)||identity!=0x65f9ec5b||
                       !read(competing+0x130,&mask,8)||mask!=0x100000001ull||
                       !read(competing+0x28,&shared,4)||!read(table+109*0x160ull+0x28,&context,4)||
                       !shared||shared!=context)return Result::Retry;
                }
            }
            if(!acquiring&&(saved.entry!=current.entry||saved.serial!=current.serial||
                            saved.mode!=current.mode||saved.priority!=current.priority))return Result::Retry;
        }
        if(verifying){
            if(!undo&&!binding(table,109,true,read))return Result::Retry;
            if(undo)owned={};
            return Result::Verified;
        }

        const auto refresh=manager+0x2a47;
        const std::uint8_t request=1;
        Address current{};
        if(!writable(refresh,1)||!read(manager+0x308,&current,8)||current!=table)return Result::Retry;
        unsigned i=0;
        for(;i<3;++i){
            const auto& original=snapshot.layers[i];
            if(!original.data)continue;
            Layer second{};
            const auto count=slots[i]+offsetof(Layer,count);
            if(!writable(count,4)||!read(slots[i],&second,sizeof(second))||
               std::memcmp(&original,&second,sizeof(second))||!exchange(count,&before,&after,4))break;
        }
        if(i!=3||!exchange(refresh,&dirty,&request,1)){
            while(i){
                --i;
                if(snapshot.layers[i].data)exchange(slots[i]+offsetof(Layer,count),&after,&before,4);
            }
            return Result::Retry;
        }
        if(!undo)owned=snapshot;
        else if(!snapshot.layers[2].data)owned.layers[2]={};
        return Result::Refresh;
    }
    template<class Apply,class Close>
    int advance(NativePort& port,std::uint64_t now,bool ready,Apply apply,Close close){
        if(!pending()||now<earliest_)return 0;
        if(now>=deadline_){deadline_=0;return refreshing_?-3:movement_checked_?-1:-2;}
        if(!ready)return 0;
        earliest_=now+100;
        try{
            BedObservation sample(port);
            if(!sample.confirm_bed(request_,returning_))return 0;
            if(!returning_&&!close_attempted_){
                close_attempted_=true;
                close();
                return 0; // let the game release its interaction before checking walking
            }
            movement_checked_=true;
            const auto result=apply(owned_,returning_,refreshing_);
            if(result==Result::Refresh){
                refreshing_=true;
                if(!returning_)occupant_=request_.expected_actor;
                return 0;
            }
            if(result!=Result::Verified)return 0;
            deadline_=0;occupant_=returning_?Entity{}:request_.expected_actor;
            return returning_?2:1;
        }catch(...){return 0;}
    }
};
}
