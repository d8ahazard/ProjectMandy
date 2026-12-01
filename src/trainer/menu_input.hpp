// Original keyboard routing and frame-scoped input capture for the addon.
#pragma once
#include "host_abi.hpp"
#include <array>
#include <atomic>
#include <cstdint>

namespace mandy {
enum MenuKey : unsigned { MenuToggle=1,MenuUp=2,MenuDown=4,MenuLeft=8,MenuRight=16,MenuSelect=32,MenuBack=64 };
constexpr unsigned menu_key(std::uint32_t key) {
    switch(key){case 0x73:return MenuToggle;case 0x26:case 0x68:return MenuUp;
    case 0x28:case 0x62:return MenuDown;case 0x25:case 0x64:return MenuLeft;
    case 0x27:case 0x66:return MenuRight;case 0x0d:case 0x65:return MenuSelect;
    case 0x08:case 0x1b:case 0x60:return MenuBack;default:return 0;}
}
class MenuInput {
public:
    void keyboard(std::uint32_t key,bool pressed,std::uint64_t now=0) {
        if(key>=held_.size())return;
        const auto action=menu_key(key);if(!action)return;
        const bool previous=held_[key].exchange(pressed);
        if(!pressed){captured_[key]=false;return;}
        if(previous)return;
        if(action==MenuToggle){pending_.fetch_or(action);captured_[key]=true;}
        else if(open_){repeat_at_[key]=now+300;captured_[key]=true;pending_.fetch_or(action);}
    }
    unsigned take(std::uint64_t now=0){
        unsigned result=pending_.exchange(0);
        if(open_&&now)for(std::uint32_t key=0;key<held_.size();++key){
            const auto action=menu_key(key);
            if(!(action&(MenuUp|MenuDown|MenuLeft|MenuRight))||!held_[key]||!captured_[key])continue;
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
    void reset(){open_=false;pending_=0;release_at_=0;for(auto& key:held_)key=false;for(auto& key:captured_)key=false;}
private:
    std::array<std::atomic<bool>,256> held_{},captured_{};
    std::array<std::atomic<std::uint64_t>,256> repeat_at_{};
    std::atomic<unsigned> pending_{};std::atomic<bool> open_{};
    std::uint64_t release_at_{};
};
inline void capture_menu_controls(NativePort& port) {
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
    for(std::uint64_t group=0;group<3;++group)for(const auto* name:names)
        port.call("DISABLE_CONTROL_ACTION",{group,static_cast<std::uint32_t>(engine_hash(name)),1});
}
}
