// Original keyboard routing and frame-scoped input capture for the addon.
#pragma once
#include "host_abi.hpp"
#include <array>
#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>

namespace mandy {
enum MenuKey : unsigned { MenuToggle=1,MenuUp=2,MenuDown=4,MenuLeft=8,MenuRight=16,MenuSelect=32,MenuBack=64,MenuMoveUp=128,MenuMoveDown=256,MenuMoveLeft=512,MenuMoveRight=1024,MenuLayoutReset=2048,MenuDetails=4096,MenuSearch=8192 };
constexpr unsigned menu_key(std::uint32_t key) {
    switch(key){case 0x73:return MenuToggle;case 0x26:case 0x68:return MenuUp;
    case 0x28:case 0x62:return MenuDown;case 0x25:case 0x64:return MenuLeft;
    case 0x27:case 0x66:return MenuRight;case 0x0d:case 0x20:case 0x65:return MenuSelect;
    case 0x59:return MenuDetails;
    case 0xbf:return MenuSearch;
    case 0x08:case 0x1b:case 0x11:case 0xa2:case 0xa3:case 0x60:return MenuBack;default:return 0;}
}
class MenuInput {
public:
    void keyboard(std::uint32_t key,bool pressed,std::uint64_t now=0) {
        if(key>=held_.size())return;
        if(key==0x10||key==0xa0||key==0xa1){held_[key]=pressed;captured_[key]=pressed&&open_;return;}
        // Releases must drain even when Shift was released before Home: the
        // key's unmodified mapping may be empty now.
        if(!pressed){held_[key]=false;captured_[key]=false;return;}
        const auto action=route(key);if(!action)return;
        const bool previous=held_[key].exchange(true);
        if(previous)return;
        if(action==MenuToggle){pending_.fetch_or(action);captured_[key]=true;}
        else if(open_){repeat_at_[key]=now+300;captured_[key]=true;pending_.fetch_or(action);}
    }
    unsigned take(std::uint64_t now=0){
        unsigned result=pending_.exchange(0);
        if(open_&&now)for(std::uint32_t key=0;key<held_.size();++key){
            const auto action=route(key);
            if(!(action&(MenuUp|MenuDown|MenuLeft|MenuRight|MenuMoveUp|MenuMoveDown|MenuMoveLeft|MenuMoveRight))||!held_[key]||!captured_[key])continue;
            if(now>=repeat_at_[key]){result|=action;repeat_at_[key]=now+70;}
        }
        return result;
    }
    void show(bool value,std::uint64_t now) {
        if(open_.exchange(value)!=value){
            pending_.fetch_and(MenuToggle);
            if(!value)release_at_=now+150;
        }
    }
    bool blocks_game(std::uint64_t now)const {
        if(open_||now<release_at_)return true;
        for(const auto& key:captured_)if(key.load())return true;
        return false;
    }
    // A settings overlay or a focus change can consume key-up while F4
    // is closing. Keep physical holds and the normal release grace intact.
    template<class IsDown>
    void reconcile_closed(std::uint64_t now,IsDown down){
        if(open_||now<release_at_||pending_.load())return;
        for(unsigned key=0;key<captured_.size();++key){
            if(captured_[key]&&!down(key))keyboard(key,false,now);
        }
    }
    void reset(){open_=false;pending_=0;release_at_=0;for(auto& key:held_)key=false;for(auto& key:captured_)key=false;}
private:
    unsigned route(std::uint32_t key)const {
        if(open_&&(held_[0x10]||held_[0xa0]||held_[0xa1])){
            if(key==0x24)return MenuLayoutReset;
            switch(menu_key(key)){case MenuUp:return MenuMoveUp;case MenuDown:return MenuMoveDown;case MenuLeft:return MenuMoveLeft;case MenuRight:return MenuMoveRight;default:break;}
        }
        return menu_key(key);
    }
    std::array<std::atomic<bool>,256> held_{},captured_{};
    std::array<std::atomic<std::uint64_t>,256> repeat_at_{};
    std::atomic<unsigned> pending_{};std::atomic<bool> open_{};
    std::atomic<std::uint64_t> release_at_{};
};
// ASCII search is intentional: no keyboard-layout/native text-input claim.
// Root's keyboard callback routes here first while editing and suppresses all
// menu shortcuts until submit/cancel. Copy/drain happens on the script thread.
class MenuTextInput {
public:
    struct Update{bool changed{},submitted{},cancelled{};std::string text;};
    void begin(std::string text={}){std::lock_guard lock(mutex_);text_=text.substr(0,64);amount_=false;active_=true;changed_=true;submitted_=cancelled_=false;held_.fill(false);}
    void begin_amount(bool enter_held=false){
        std::lock_guard lock(mutex_);
        text_.clear();amount_=active_=changed_=true;submitted_=cancelled_=false;
        held_.fill(false);held_[0x0d]=enter_held;
    }
    void end(){std::lock_guard lock(mutex_);amount_=active_=false;submitted_=cancelled_=changed_=false;held_.fill(false);}
    bool active()const{std::lock_guard lock(mutex_);return active_;}
    bool keyboard(std::uint32_t key,bool pressed){
        std::lock_guard lock(mutex_);if(!active_)return false;if(key>=held_.size())return true;
        if(!pressed){held_[key]=false;return true;}if(held_[key])return true;held_[key]=true;
        if(key==0x1b){cancelled_=true;return true;}if(key==0x0d){submitted_=true;return true;}
        if(key==0x08){if(!text_.empty()){text_.pop_back();changed_=true;}return true;}
        if(key==0x2e){text_.clear();changed_=true;return true;}
        if(amount_){
            // Never turn a malformed amount such as 1.2 or -1 into a valid payment.
            if(key==0x10||key==0x11||key==0x12||(key>=0xa0&&key<=0xa5))return true;
            char digit=key>='0'&&key<='9'?static_cast<char>(key):
                key>=0x60&&key<=0x69?static_cast<char>('0'+key-0x60):'?';
            if(text_.size()<64)text_.push_back(digit);else text_.back()='?';
            changed_=true;return true;
        }
        char value{};if(key>='A'&&key<='Z')value=static_cast<char>(key-'A'+'a');else if(key>='0'&&key<='9')value=static_cast<char>(key);else if(key==0x20)value=' ';else if(key==0xbd)value='-';
        if(value&&text_.size()<64){text_.push_back(value);changed_=true;}return true;
    }
    Update take(){std::lock_guard lock(mutex_);Update value{changed_,submitted_,cancelled_,text_};changed_=submitted_=cancelled_=false;return value;}
private:
    mutable std::mutex mutex_;std::array<bool,256> held_{};bool active_{},amount_{},changed_{},submitted_{},cancelled_{};std::string text_;
};
// Read only on ScriptMain with current-process seat qualification. The poll
// thread separately checks the live driving context before forwarding any axis.
inline bool confirmed_menu_driver(NativePort& port,bool qualified) noexcept {
    if(!qualified||!port.checked_calls_available()||!port.available("DISABLE_CONTROL_ACTION"))return false;
    try{
        const auto read=[&](const char* name,std::initializer_list<std::uint64_t> args){
            const auto result=port.checked_call(name,args);
            return result.state==NativeCallState::Returned?slot_value<Entity>(result.values):Entity{};
        };
        const auto actor=read("PLAYER_PED_ID",{});if(!actor)return false;
        const auto vehicle=read("GET_VEHICLE_PED_IS_USING",{actor.lo,actor.hi,0});if(!vehicle)return false;
        const auto driver=read("GET_PED_IN_VEHICLE_SEAT",{vehicle.lo,vehicle.hi,UINT64_MAX});
        return actor.lo==driver.lo&&actor.hi==driver.hi;
    }catch(...){return false;}
}
inline void capture_menu_controls(NativePort& port,bool driving=false) {
    // These action-name hashes are small interoperability identifiers. The
    // game's own action map resolves them; unknown actions have no effect.
    constexpr std::array names{"INPUT_FRONTEND_UP","INPUT_FRONTEND_DOWN","INPUT_FRONTEND_LEFT","INPUT_FRONTEND_RIGHT",
        "INPUT_FRONTEND_ACCEPT","INPUT_FRONTEND_CANCEL","INPUT_FRONTEND_RDOWN","INPUT_FRONTEND_RRIGHT",
        "INPUT_FRONTEND_PAUSE","INPUT_FRONTEND_PAUSE_ALTERNATE","INPUT_PHONE","INPUT_CHARACTER_WHEEL",
        "INPUT_SELECT_WEAPON_UNARMED","INPUT_ATTACK","INPUT_AIM","INPUT_MELEE_ATTACK",
        "INPUT_MOVE_LR","INPUT_MOVE_UD","INPUT_LOOK_LR","INPUT_LOOK_UD","INPUT_JUMP","INPUT_SPRINT",
        "INPUT_ENTER","INPUT_VEH_EXIT","INPUT_VEH_ACCELERATE","INPUT_VEH_BRAKE","INPUT_VEH_MOVE_LR",
        // Present in this build's actual B1B050 action registry, not inferred
        // from the names used by another GTA or RDR build.
        "INPUT_OPEN_WHEEL_MENU","INPUT_RELOAD","INPUT_PICKUP","INPUT_LOOK_BEHIND",
        "INPUT_NEXT_CAMERA","INPUT_CINEMATIC_CAM","INPUT_CONTEXT","INPUT_SELECT_NEXT_WEAPON","INPUT_SELECT_PREV_WEAPON",
        // Independently registered directional and script axes; the combined
        // LR/UD actions above do not prove these aliases were captured.
        "INPUT_LOOK_LEFT_ONLY","INPUT_LOOK_RIGHT_ONLY","INPUT_LOOK_UP_ONLY","INPUT_LOOK_DOWN_ONLY",
        "INPUT_SCRIPT_RIGHT_AXIS_X","INPUT_SCRIPT_RIGHT_AXIS_Y"};
    if(!port.available("DISABLE_CONTROL_ACTION")){
        if(port.available("UI_DISABLE_MENU_CONTROLS"))port.call("UI_DISABLE_MENU_CONTROLS",{});
        return;
    }
    for(std::uint64_t group=0;group<3;++group)for(const auto* name:names){
        const std::string_view action=name;
        if(driving&&(action=="INPUT_VEH_ACCELERATE"||action=="INPUT_VEH_BRAKE"||action=="INPUT_VEH_MOVE_LR"))continue;
        port.call("DISABLE_CONTROL_ACTION",{group,static_cast<std::uint32_t>(engine_hash(name)),1});
    }
}
}
