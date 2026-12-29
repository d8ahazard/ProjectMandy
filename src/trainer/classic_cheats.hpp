// SPDX-License-Identifier: GPL-3.0-or-later
// Classic single-player cheats: each toggle is re-applied on a cadence while on
// and handed back (captured value or the game default) when it is turned off,
// when the player or vehicle changes, and on stop. Native choices and values
// follow Kerosene (MIT) and PengVIn cheat-menu (GPL-3.0-or-later); see NOTICE.
#pragma once
#include "host_abi.hpp"
#include "weather_types.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <optional>
#include <string>

namespace mandy {
struct ClassicCheatProfile {bool body{},ignore{},wanted{},vehicle{},fuel{},nokey{},world{},clear{},precip{};};
struct ClassicCheatResult {bool ok{};std::string message;};
enum class ClassicToggle:std::size_t {NoRagdoll,Invisible,PoliceIgnore,EveryoneIgnore,WantedLock,VehicleGod,InfiniteFuel,FreezeTime,KeepClear,NoCops,NeverWanted,Count};
struct ClassicRain {const char* label;const char* module;};
// Falling rain comes only from each weather's timecycle precipitation module;
// SET_RAIN stores a value nothing reads.
inline constexpr ClassicRain kClassicRain[]{{"Weather decides",nullptr},{"No rain","w_mod_precip_0"},{"Drizzle","w_mod_precip_100_drizzle"},
    {"Light rain","w_mod_precip_40_rain"},{"Rain","w_mod_precip_100_rain"},{"Heavy rain","w_mod_precip_100_heavyrain"}};
// Snow is the hail module's white drops on a precipitating weather. The ground
// snow level has no native, so it is not touched.
struct ClassicSnow {const char* label;const char* weather;float hail,wind;};
inline constexpr ClassicSnow kClassicSnow[]{{"Off",nullptr,0.f,-1.f},{"Flurries","am_drizzle",.6f,-1.f},{"Light","am_drizzle",1.f,-1.f},
    {"Medium","am_rain",1.f,-1.f},{"Heavy","am_heavyrain",1.f,-1.f},{"Blizzard","am_heavyrain",1.f,12.f}};
inline constexpr const char* kClassicHailModule="w_mod_misc_hail";

class ClassicCheats {
public:
    static constexpr float clear_radius=300.f,max_run_rate=1.15f,max_vehicle_multiplier=5.f,max_wind=12.f;
    // The ambient-population and projectile flag set both reference trainers pass.
    static constexpr std::uint64_t clear_flags=0x0B5C0583;
    static constexpr std::uint64_t slow_ms=500,wanted_ms=1000,keep_clear_ms=1500,modifier_ms=2000,reassert_ms=5000;
    static constexpr int show_attempts=20;
    explicit ClassicCheats(NativePort& port):port_(port){}
    void update(ClassicCheatProfile value){profile_=value;}
    const ClassicCheatProfile& profile()const{return profile_;}
    bool on(ClassicToggle t)const{return on_[slot(t)];}
    bool qualified(ClassicToggle t)const{
        switch(t){
        case ClassicToggle::NoRagdoll:case ClassicToggle::Invisible:return profile_.body;
        case ClassicToggle::PoliceIgnore:case ClassicToggle::EveryoneIgnore:return profile_.ignore;
        case ClassicToggle::WantedLock:return profile_.wanted;
        case ClassicToggle::NeverWanted:return profile_.wanted&&profile_.ignore&&port_.available("SET_POLICE_IGNORE_PLAYER")&&
            port_.available("_SET_DISABLE_PLAYER_WANTED_LEVEL")&&port_.available("GET_PLAYER_WANTED_LEVEL")&&
            port_.available("CLEAR_PLAYER_WANTED_LEVEL");
        case ClassicToggle::VehicleGod:return profile_.vehicle;
        case ClassicToggle::InfiniteFuel:return profile_.fuel;
        case ClassicToggle::FreezeTime:case ClassicToggle::NoCops:return profile_.world;
        case ClassicToggle::KeepClear:return profile_.clear;
        default:return false;
        }
    }
    int rain()const{return rain_;}
    int snow()const{return snow_;}
    float wind()const{return wind_;}
    std::optional<int> locked_wanted()const{return on(ClassicToggle::WantedLock)?std::optional<int>{locked_}:std::nullopt;}
    bool show_pending()const{return show_.has_value();}
    const std::string& message()const{return message_;}

    ClassicCheatResult set(ClassicToggle t,bool value,std::uint64_t now){
        const auto i=slot(t);
        if(!value){
            if(!on_[i])return reply(true,std::string(label(t))+" is already off");
            on_[i]=false;
            if(t==ClassicToggle::PoliceIgnore&&on(ClassicToggle::NeverWanted))
                return reply(true,"Police will still ignore you while Never wanted is on");
            release(t,now);
            if(t==ClassicToggle::NeverWanted&&!on(ClassicToggle::PoliceIgnore))release(ClassicToggle::PoliceIgnore,now);
            return reply(true,std::string(label(t))+" off; "+handed_back(t));
        }
        if(on_[i])return reply(true,std::string(label(t))+" is already on");
        if(!qualified(t))return reply(false,std::string(label(t))+" is not qualified for this game session");
        if(t==ClassicToggle::NeverWanted){
            const auto ped=player();
            if(!ped||!model_of(ped))return reply(false,"Wait for the current player");
            on_[i]=true;
            keep_unwanted(ped,true);
            return reply(true,"Never wanted ON. Police ignore you");
        }
        if(t==ClassicToggle::WantedLock){
            const auto ped=player();if(!ped)return reply(false,"Wait for the current player");
            const auto level=wanted_level(ped);if(!level)return reply(false,"The current wanted level could not be read");
            wanted_owner_=ped;locked_=*level;wanted_at_=now+wanted_ms;
        }
        if(t==ClassicToggle::Invisible)show_.reset();
        if(t==ClassicToggle::KeepClear)clear_at_=0;
        on_[i]=true;pass(now,false);
        if(t==ClassicToggle::WantedLock)return reply(true,"Wanted level locked at "+std::to_string(locked_));
        return reply(true,std::string(label(t))+" on; kept while on");
    }
    // Called every script tick. Run rate and vehicle multiplier are live values
    // (1 = off).
    void advance(std::uint64_t now,bool busy,float run_rate,float vehicle_multiplier){
        run_rate_=std::isfinite(run_rate)?std::clamp(run_rate,1.f,max_run_rate):1.f;
        vehicle_multiplier_=std::isfinite(vehicle_multiplier)?std::clamp(vehicle_multiplier,1.f,max_vehicle_multiplier):1.f;
        // Do not wait for the 250 ms held-controls or 500 ms refresh tick.
        if(on(ClassicToggle::NeverWanted))keep_unwanted(player(),now>=slow_at_);
        frame(busy);
        if(now>=slow_at_)pass(now,busy);
    }
    void stop(std::uint64_t now){
        for(std::size_t i=0;i<on_.size();++i)if(on_[i]){on_[i]=false;release(static_cast<ClassicToggle>(i),now);}
        run_rate_=vehicle_multiplier_=1.f;
        if(ped_owner_&&ped_owner_->rate){restore_rate(*ped_owner_);ped_owner_->rate=false;}
        release_vehicle_speed();release_ped();
        snow_=rain_=0;snow_wind_=false;clear_modifier();
        if(wind_>=0.f)set_wind_value(-1.f,now);
    }
    ClassicCheatResult refuel(){
        if(!profile_.fuel)return reply(false,"Refuel is not qualified for this game session");
        const auto car=current_vehicle();if(!car)return reply(false,"Get in a vehicle first");
        call("_0x27AF2B2CB362AC7B",{car.lo,car.hi,fslot(1.f)});return reply(true,"Fuel tank filled");
    }
    ClassicCheatResult unlock(){
        if(!profile_.nokey)return reply(false,"Unlocking is not qualified for this game session");
        const auto car=current_vehicle();if(!car)return reply(false,"Get in or start entering a vehicle first");
        call("SET_VEHICLE_DOORS_LOCKED",{car.lo,car.hi,1});
        call("_0xE0EF4FFB6A7C23C7",{car.lo,car.hi,0});call("_0xEF7185CF3B34C7C6",{car.lo,car.hi,0});
        return reply(true,"Vehicle unlocked and its immobilizer cleared; it starts without a key");
    }
    ClassicCheatResult clear_area(){
        if(!profile_.clear)return reply(false,"Clear area is not qualified for this game session");
        const auto ped=player();if(!ped)return reply(false,"Wait for the current player");
        if(!clear_around(ped))return reply(false,"Player position could not be read");
        return reply(true,"Area within 300 m cleared; new traffic and people keep arriving");
    }
    // Negative hands the wind back to the weather.
    ClassicCheatResult set_wind(float speed,std::uint64_t now){
        if(!std::isfinite(speed))return reply(false,"Invalid wind speed");
        if(speed>=0.f&&!profile_.world)return reply(false,"Wind control is not qualified for this game session");
        snow_wind_=false;set_wind_value(speed<0.f?-1.f:std::min(speed,max_wind),now);
        return reply(true,wind_<0.f?"Wind handed back to the weather":"Wind held at "+std::to_string(static_cast<int>(wind_))+" m/s");
    }
    ClassicCheatResult set_rain(int level,std::uint64_t now){
        if(level<0||level>=static_cast<int>(std::size(kClassicRain)))return reply(false,"Unknown rain level");
        if(level&&!profile_.precip)return reply(false,"Rain modules are not qualified for this game session");
        end_snow(now);rain_=level;
        if(!kClassicRain[level].module){clear_modifier();return reply(true,"Rain handed back to the weather");}
        apply_modifier(weather_joaat(kClassicRain[level].module),1.f,1.f,now);
        return reply(true,std::string(kClassicRain[level].label)+" over the current weather");
    }
    // The caller forces kClassicSnow[level].weather first.
    ClassicCheatResult set_snow(int level,std::uint64_t now){
        if(level<0||level>=static_cast<int>(std::size(kClassicSnow)))return reply(false,"Unknown snow level");
        if(!level){const bool had=snow_!=0;end_snow(now);if(had)clear_modifier();return reply(true,"Snow off");}
        if(!profile_.precip)return reply(false,"Snow is not qualified for this game session");
        const auto& s=kClassicSnow[level];rain_=0;snow_=level;
        apply_modifier(weather_joaat(kClassicHailModule),s.hail,1.f,now);
        if(s.wind>=0.f&&profile_.world){set_wind_value(s.wind,now);snow_wind_=true;}
        else if(snow_wind_){snow_wind_=false;set_wind_value(-1.f,now);}
        return reply(true,std::string(s.label)+" snow falling");
    }
private:
    struct PedOwner {Entity ped;std::uint64_t model{};bool ragdoll{},hidden{},was_visible{true},police{},everyone{},rate{},suppressed{};};
    struct ShowRetry {Entity ped;std::uint64_t model{};int left{};};
    NativePort& port_;ClassicCheatProfile profile_{};std::array<bool,static_cast<std::size_t>(ClassicToggle::Count)> on_{};
    std::optional<PedOwner> ped_owner_;std::optional<ShowRetry> show_;std::optional<Entity> god_car_,speed_car_,fuel_car_;Entity wanted_owner_{};
    float run_rate_{1.f},vehicle_multiplier_{1.f},wind_{-1.f},modifier_strength_{1.f};int locked_{},rain_{},snow_{};std::int32_t modifier_index_{-1};std::uint32_t modifier_{};
    bool time_frozen_{},cops_off_{},snow_wind_{};std::uint64_t slow_at_{},wanted_at_{},clear_at_{},fuel_at_{},wind_at_{},modifier_at_{};std::string message_{"Classic cheats are off"};
    static constexpr std::size_t slot(ClassicToggle t){return static_cast<std::size_t>(t);}
    static const char* label(ClassicToggle t){
        constexpr std::array<const char*,static_cast<std::size_t>(ClassicToggle::Count)> names{"No ragdoll","Invisible","Police ignore you","Everyone ignores you","Lock wanted level","Vehicle invincible","Infinite fuel","Freeze time","Keep area clear","No random police","Never wanted"};
        return names[slot(t)];
    }
    static std::string handed_back(ClassicToggle t){
        switch(t){
        case ClassicToggle::Invisible:return "showing the player again";
        case ClassicToggle::WantedLock:return "the wanted level can change again";
        case ClassicToggle::VehicleGod:return "the vehicle can be damaged again";
        case ClassicToggle::InfiniteFuel:return "the vehicle burns fuel again";
        case ClassicToggle::FreezeTime:return "normal game speed restored";
        case ClassicToggle::KeepClear:return "people and traffic return over time";
        case ClassicToggle::NoCops:return "random police are created again";
        default:return "game default restored";
        }
    }
    static bool same(Entity a,Entity b){return a&&b&&a.lo==b.lo&&a.hi==b.hi;}
    ClassicCheatResult reply(bool ok,std::string text){message_=std::move(text);return {ok,message_};}
    Slots call(std::string_view name,std::initializer_list<std::uint64_t> args){return port_.available(name)?port_.call(name,args):Slots{};}
    Entity player(){return port_.available("PLAYER_PED_ID")?slot_value<Entity>(port_.call("PLAYER_PED_ID",{})):Entity{};}
    std::uint64_t model_of(Entity e){return port_.available("GET_ENTITY_MODEL")?port_.call("GET_ENTITY_MODEL",{e.lo,e.hi})[0]:0;}
    bool exists(Entity e){return e&&port_.available("DOES_ENTITY_EXIST")&&(port_.call("DOES_ENTITY_EXIST",{e.lo,e.hi})[0]&0xff)!=0;}
    bool alive(Entity e,std::uint64_t model){return exists(e)&&model_of(e)==model;}
    Entity vehicle_of(Entity ped){return ped&&port_.available("GET_VEHICLE_PED_IS_USING")?slot_value<Entity>(port_.call("GET_VEHICLE_PED_IS_USING",{ped.lo,ped.hi,0})):Entity{};}
    Entity current_vehicle(){return vehicle_of(player());}
    std::optional<int> wanted_level(Entity ped){
        if(!port_.available("GET_PLAYER_WANTED_LEVEL"))return std::nullopt;
        const auto value=static_cast<std::int64_t>(port_.call("GET_PLAYER_WANTED_LEVEL",{ped.lo,ped.hi})[0]);
        if(value<0||value>6)return std::nullopt;return static_cast<int>(value);
    }
    bool clear_around(Entity ped){
        if(!port_.available("GET_ENTITY_COORDS"))return false;
        const auto p=slot_value<Vec3>(port_.call("GET_ENTITY_COORDS",{ped.lo,ped.hi,1}));
        if(!std::isfinite(p.x)||!std::isfinite(p.y)||!std::isfinite(p.z)||std::abs(p.x)>20000||std::abs(p.y)>20000)return false;
        call("CLEAR_AREA",{xy_slot(p),fslot(p.z),fslot(clear_radius),clear_flags});return true;
    }
    void set_wind_value(float speed,std::uint64_t now){wind_=speed;call("SET_WIND_SPEED",{fslot(speed)});wind_at_=now+reassert_ms;}
    void end_snow(std::uint64_t now){if(snow_wind_){snow_wind_=false;set_wind_value(-1.f,now);}snow_=0;}
    void apply_modifier(std::uint32_t hash,float strength,float seconds,std::uint64_t now){
        call("SET_TRANSITION_TIMECYCLE_MODIFIER",{hash,fslot(seconds)});call("SET_TIMECYCLE_MODIFIER_STRENGTH",{fslot(strength)});
        modifier_=hash;modifier_strength_=strength;modifier_index_=static_cast<std::int32_t>(call("GET_TIMECYCLE_MODIFIER_INDEX",{})[0]);modifier_at_=now+modifier_ms;
    }
    // Only our own modifier is cleared; a mission's is left alone.
    void clear_modifier(){
        if(!modifier_)return;
        if(static_cast<std::int32_t>(call("GET_TIMECYCLE_MODIFIER_INDEX",{})[0])==modifier_index_)call("CLEAR_TIMECYCLE_MODIFIER",{});
        modifier_=0;modifier_index_=-1;
    }
    void restore_rate(const PedOwner& owner){if(alive(owner.ped,owner.model))call("SET_PED_MOVE_RATE_OVERRIDE",{owner.ped.lo,owner.ped.hi,fslot(1.f)});}
    void show(Entity ped,std::uint64_t model){call("SET_ENTITY_VISIBLE",{ped.lo,ped.hi,1});show_=ShowRetry{ped,model,show_attempts};}
    void release(ClassicToggle t,std::uint64_t now){
        auto ped_flag=[&](bool PedOwner::*flag,auto restore){if(!ped_owner_||!((*ped_owner_).*flag))return;(*ped_owner_).*flag=false;if(alive(ped_owner_->ped,ped_owner_->model))restore(ped_owner_->ped);};
        switch(t){
        case ClassicToggle::NoRagdoll:ped_flag(&PedOwner::ragdoll,[&](Entity p){call("SET_PED_CAN_RAGDOLL",{p.lo,p.hi,1});});break;
        case ClassicToggle::Invisible:if(ped_owner_&&ped_owner_->hidden){ped_owner_->hidden=false;if(ped_owner_->was_visible&&alive(ped_owner_->ped,ped_owner_->model))show(ped_owner_->ped,ped_owner_->model);}break;
        case ClassicToggle::PoliceIgnore:ped_flag(&PedOwner::police,[&](Entity p){call("SET_POLICE_IGNORE_PLAYER",{p.lo,p.hi,0});});break;
        case ClassicToggle::EveryoneIgnore:ped_flag(&PedOwner::everyone,[&](Entity p){call("SET_EVERYONE_IGNORE_PLAYER",{p.lo,p.hi,0});});break;
        case ClassicToggle::NeverWanted:ped_flag(&PedOwner::suppressed,[&](Entity p){call("_SET_DISABLE_PLAYER_WANTED_LEVEL",{p.lo,p.hi,0});});break;
        case ClassicToggle::WantedLock:wanted_owner_={};break;
        case ClassicToggle::VehicleGod:if(god_car_){if(exists(*god_car_))call("SET_ENTITY_INVINCIBLE",{god_car_->lo,god_car_->hi,0});god_car_.reset();}break;
        case ClassicToggle::InfiniteFuel:if(fuel_car_){if(exists(*fuel_car_))call("_0x6B5AE56CDDA2D72A",{fuel_car_->lo,fuel_car_->hi,fslot(0.f)});fuel_car_.reset();}break;
        case ClassicToggle::FreezeTime:if(time_frozen_){time_frozen_=false;call("SET_TIME_SCALE",{fslot(1.f)});}break;
        case ClassicToggle::NoCops:if(cops_off_){cops_off_=false;call("SET_CREATE_RANDOM_COPS",{1});}break;
        default:break;
        }
        (void)now;
    }
    void release_ped(){
        if(!ped_owner_)return;
        for(const auto t:{ClassicToggle::NoRagdoll,ClassicToggle::Invisible,ClassicToggle::NeverWanted,ClassicToggle::PoliceIgnore,ClassicToggle::EveryoneIgnore})release(t,0);
        if(ped_owner_->rate)restore_rate(*ped_owner_);
        ped_owner_.reset();
    }
    void release_vehicle_speed(){
        if(!speed_car_)return;
        if(exists(*speed_car_)){call("SET_VEHICLE_CHEAT_POWER_INCREASE",{speed_car_->lo,speed_car_->hi,fslot(1.f)});call("MODIFY_VEHICLE_TOP_SPEED",{speed_car_->lo,speed_car_->hi,fslot(0.f)});}
        speed_car_.reset();
    }
    // A lost qualification turns the feature off and hands its state back.
    void drop_unqualified(std::uint64_t now){for(std::size_t i=0;i<on_.size();++i){const auto t=static_cast<ClassicToggle>(i);if(on_[i]&&!qualified(t)){on_[i]=false;release(t,now);message_=std::string(label(t))+" stopped: no longer qualified";}}}
    void frame(bool busy){
        if(on(ClassicToggle::FreezeTime)&&profile_.world){call("SET_TIME_SCALE",{fslot(0.f)});time_frozen_=true;}
        if(busy||!profile_.body||!ped_owner_||(!on(ClassicToggle::NoRagdoll)&&run_rate_<=1.f))return;
        const auto ped=player();if(!same(ped,ped_owner_->ped))return;
        if(on(ClassicToggle::NoRagdoll)){call("SET_PED_CAN_RAGDOLL",{ped.lo,ped.hi,0});ped_owner_->ragdoll=true;}
        if(run_rate_>1.f){call("SET_PED_MOVE_RATE_OVERRIDE",{ped.lo,ped.hi,fslot(run_rate_)});ped_owner_->rate=true;}
    }
    void pass(std::uint64_t now,bool busy){
        slow_at_=now+slow_ms;drop_unqualified(now);
        if(show_){
            if(!alive(show_->ped,show_->model)||(call("IS_ENTITY_VISIBLE",{show_->ped.lo,show_->ped.hi})[0]&0xff))show_.reset();
            else if(--show_->left<=0){show_.reset();message_="The player could not be shown again; a game script may be hiding her";}
            else call("SET_ENTITY_VISIBLE",{show_->ped.lo,show_->ped.hi,1});
        }
        if(on(ClassicToggle::NoCops)){call("SET_CREATE_RANDOM_COPS",{0});cops_off_=true;}
        if(wind_>=0.f&&now>=wind_at_&&profile_.world)set_wind_value(wind_,now);
        if(modifier_&&now>=modifier_at_&&profile_.precip){
            modifier_at_=now+modifier_ms;
            if(static_cast<std::int32_t>(call("GET_TIMECYCLE_MODIFIER_INDEX",{})[0])!=modifier_index_)apply_modifier(modifier_,modifier_strength_,.5f,now);
        }
        const bool ped_work=on(ClassicToggle::NoRagdoll)||on(ClassicToggle::Invisible)||on(ClassicToggle::PoliceIgnore)||on(ClassicToggle::EveryoneIgnore)||run_rate_>1.f||ped_owner_;
        const bool car_work=on(ClassicToggle::VehicleGod)||on(ClassicToggle::InfiniteFuel)||vehicle_multiplier_>1.f||god_car_||speed_car_||fuel_car_;
        if(!ped_work&&!car_work&&!on(ClassicToggle::WantedLock)&&!on(ClassicToggle::KeepClear))return;
        const auto ped=player();const auto model=ped?model_of(ped):0;
        if(ped_owner_&&(!same(ped_owner_->ped,ped)||ped_owner_->model!=model))release_ped();
        if(ped_owner_&&ped_owner_->rate&&run_rate_<=1.f){restore_rate(*ped_owner_);ped_owner_->rate=false;}
        if(ped&&model&&!busy)apply_ped(ped,model);
        if(on(ClassicToggle::WantedLock)&&ped&&now>=wanted_at_){
            wanted_at_=now+wanted_ms;
            if(!same(wanted_owner_,ped)){const auto level=wanted_level(ped);if(level){wanted_owner_=ped;locked_=*level;}}
            else if(const auto level=wanted_level(ped);level&&*level!=locked_){
                call("CLEAR_PLAYER_WANTED_LEVEL",{ped.lo,ped.hi});
                if(locked_>0)call("VI_RAISE_PLAYER_WANTED_LEVEL",{ped.lo,ped.hi,static_cast<std::uint64_t>(locked_)});
            }
        }
        if(car_work)apply_vehicle(ped&&model?vehicle_of(ped):Entity{},now,busy);
        if(on(ClassicToggle::KeepClear)&&ped&&now>=clear_at_){clear_at_=now+keep_clear_ms;clear_around(ped);}
    }
    // Both switches belong to this full player handle. Independent Police
    // ignore preference survives disabling Never wanted. Neither touches
    // the global wanted cap, NPC incidents, or the ambient dispatch pool.
    void keep_unwanted(Entity ped,bool refresh){
        if(!ped||!qualified(ClassicToggle::NeverWanted))return;
        const auto model=model_of(ped);
        if(!model)return;
        if(ped_owner_&&(!same(ped_owner_->ped,ped)||ped_owner_->model!=model))release_ped();
        if(!ped_owner_)ped_owner_=PedOwner{ped,model};
        auto& owner=*ped_owner_;
        const bool incident=wanted_level(ped).value_or(0)>0;
        const bool first=!owner.suppressed;
        if(first||refresh||incident){
            call("SET_POLICE_IGNORE_PLAYER",{ped.lo,ped.hi,1});owner.police=true;
        }
        if(first||incident)call("CLEAR_PLAYER_WANTED_LEVEL",{ped.lo,ped.hi});
        // The title consumes the suppression bit between script ticks.
        // Reassert it after any clear, including during character handoffs.
        call("_SET_DISABLE_PLAYER_WANTED_LEVEL",{ped.lo,ped.hi,1});
        owner.suppressed=true;
    }
    void apply_ped(Entity ped,std::uint64_t model){
        const bool wanted=on(ClassicToggle::NoRagdoll)||on(ClassicToggle::Invisible)||on(ClassicToggle::PoliceIgnore)||on(ClassicToggle::EveryoneIgnore)||run_rate_>1.f;
        if(!wanted)return;
        if(!ped_owner_)ped_owner_=PedOwner{ped,model};
        auto& owner=*ped_owner_;
        if(on(ClassicToggle::NoRagdoll)){call("SET_PED_CAN_RAGDOLL",{ped.lo,ped.hi,0});owner.ragdoll=true;}
        if(on(ClassicToggle::Invisible)){
            const bool visible=(call("IS_ENTITY_VISIBLE",{ped.lo,ped.hi})[0]&0xff)!=0;
            if(!owner.hidden){owner.was_visible=visible;owner.hidden=true;if(show_&&same(show_->ped,ped))show_.reset();}
            if(visible)call("SET_ENTITY_VISIBLE",{ped.lo,ped.hi,0});
        }
        if(on(ClassicToggle::PoliceIgnore)){call("SET_POLICE_IGNORE_PLAYER",{ped.lo,ped.hi,1});owner.police=true;}
        if(on(ClassicToggle::EveryoneIgnore)){call("SET_EVERYONE_IGNORE_PLAYER",{ped.lo,ped.hi,1});owner.everyone=true;}
    }
    void apply_vehicle(Entity car,std::uint64_t now,bool busy){
        if(god_car_&&(!on(ClassicToggle::VehicleGod)||!same(*god_car_,car)))release(ClassicToggle::VehicleGod,now);
        if(speed_car_&&(vehicle_multiplier_<=1.f||!same(*speed_car_,car)||!profile_.vehicle))release_vehicle_speed();
        if(fuel_car_&&(!on(ClassicToggle::InfiniteFuel)||!same(*fuel_car_,car)))release(ClassicToggle::InfiniteFuel,now);
        if(!car||busy)return;
        if(on(ClassicToggle::VehicleGod)){call("SET_ENTITY_INVINCIBLE",{car.lo,car.hi,1});god_car_=car;}
        if(vehicle_multiplier_>1.f&&profile_.vehicle){
            call("SET_VEHICLE_CHEAT_POWER_INCREASE",{car.lo,car.hi,fslot(vehicle_multiplier_)});
            call("MODIFY_VEHICLE_TOP_SPEED",{car.lo,car.hi,fslot((vehicle_multiplier_-1.f)*100.f)});speed_car_=car;
        }
        if(on(ClassicToggle::InfiniteFuel)&&(!fuel_car_||now>=fuel_at_)){call("_0x6B5AE56CDDA2D72A",{car.lo,car.hi,fslot(1.f)});fuel_car_=car;fuel_at_=now+reassert_ms;}
    }
};
}
