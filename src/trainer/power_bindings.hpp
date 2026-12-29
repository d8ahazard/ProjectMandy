// SPDX-License-Identifier: GPL-3.0-or-later
// Original shared physical bindings. Native glyphs follow the runtime's map.
#pragma once
#include "host_abi.hpp"
#include <array>
namespace mandy {
enum class PowerBindingId {GrabDrop,ThrowPush,Pull,Near,Far,Teleport,Dash,Slam,Push,Jump,Unequip,Lightning};
struct PowerBinding {
    PowerBindingId id;std::uint32_t buttons,key;std::string_view native,extra;
    std::uint32_t idle_label,held_label;
};
inline constexpr std::array power_bindings{
    PowerBinding{PowerBindingId::GrabDrop,32,'O',"INPUT_FRONTEND_Y","",0x71e00001,0x71e00002},
    PowerBinding{PowerBindingId::ThrowPush,16,'U',"INPUT_FRONTEND_X","",0x71e00004,0x71e00003},
    PowerBinding{PowerBindingId::Pull,0x820,'N',"INPUT_FRONTEND_RB","INPUT_FRONTEND_Y",0x71e00005,0x71e00005},
    PowerBinding{PowerBindingId::Near,0x400,0x22,"INPUT_FRONTEND_LB","",0x71e00006,0x71e00006},
    PowerBinding{PowerBindingId::Far,0x800,0x21,"INPUT_FRONTEND_RB","",0x71e00007,0x71e00007},
    PowerBinding{PowerBindingId::Teleport,0x420,0x7a,"INPUT_FRONTEND_LB","INPUT_FRONTEND_Y",0x71e00009,0x71e00009},
    PowerBinding{PowerBindingId::Dash,0xc00,'Y',"INPUT_FRONTEND_LB","INPUT_FRONTEND_RB",0x71e0000e,0x71e0000e},
    PowerBinding{PowerBindingId::Slam,0x810,0xba,"INPUT_FRONTEND_RB","INPUT_FRONTEND_X",0x71e0000f,0x71e0000f},
    PowerBinding{PowerBindingId::Push,0x410,0xde,"INPUT_FRONTEND_LB","INPUT_FRONTEND_X",0x71e00004,0x71e00004},
    PowerBinding{PowerBindingId::Jump,0x404,0,"INPUT_FRONTEND_LB","INPUT_FRONTEND_ACCEPT",0x71e00010,0x71e00010},
    PowerBinding{PowerBindingId::Unequip,8,0,"INPUT_FRONTEND_CANCEL","",0x71e00008,0x71e00008},
    PowerBinding{PowerBindingId::Lightning,0x408,0xdc,"INPUT_FRONTEND_LB","INPUT_FRONTEND_CANCEL",0x71e00012,0x71e00012},
};
inline constexpr const PowerBinding& power_binding(PowerBindingId id){for(const auto& binding:power_bindings)if(binding.id==id)return binding;return power_bindings[0];}
inline constexpr bool power_chord(std::uint32_t raw,PowerBindingId id){const auto buttons=power_binding(id).buttons;return (raw&buttons)==buttons;}
inline constexpr std::uint32_t power_binding_bit(PowerBindingId id){return 1u<<static_cast<unsigned>(id);}
// Keyboard aliases are the single keys the addon listens for and prints.
// Controller chords stay on the pad. F10 still remaps the game's own keys.
inline constexpr std::string_view power_control_name(PowerBindingId id,bool held){
    switch(id){
    case PowerBindingId::GrabDrop:return held?"Drop target":"Grab target";
    case PowerBindingId::ThrowPush:return held?"Throw target":"Force push";
    case PowerBindingId::Pull:return "Pull target closer";
    case PowerBindingId::Near:return "Move target closer";
    case PowerBindingId::Far:return "Move target farther";
    case PowerBindingId::Teleport:return "Teleport to reticle";
    case PowerBindingId::Dash:return "Air dash";
    case PowerBindingId::Slam:return "Force Slam";
    case PowerBindingId::Push:return "Force push";
    case PowerBindingId::Jump:return "Native jump / supported boost";
    case PowerBindingId::Unequip:return "Holster powers";
    case PowerBindingId::Lightning:return "Lightning strike";
    }return {};
}
inline constexpr std::string_view power_pad_chord(PowerBindingId id){
    switch(id){
    case PowerBindingId::GrabDrop:return "Y";case PowerBindingId::ThrowPush:return "X";
    case PowerBindingId::Pull:return "RB + Y";case PowerBindingId::Near:return "LB";
    case PowerBindingId::Far:return "RB";case PowerBindingId::Teleport:return "LB + Y";
    case PowerBindingId::Dash:return "LB + RB";case PowerBindingId::Slam:return "RB + X";
    case PowerBindingId::Push:return "LB + X";case PowerBindingId::Jump:return "LB + A";
    case PowerBindingId::Unequip:return "B";
    case PowerBindingId::Lightning:return "LB + B";
    }return {};
}
inline constexpr std::string_view power_keyboard_alias(PowerBindingId id){
    switch(id){
    case PowerBindingId::GrabDrop:return "O";case PowerBindingId::ThrowPush:return "U";
    case PowerBindingId::Pull:return "N";case PowerBindingId::Near:return "Page Down";
    case PowerBindingId::Far:return "Page Up";case PowerBindingId::Teleport:return "F11";
    case PowerBindingId::Dash:return "Y";case PowerBindingId::Slam:return ";";
    case PowerBindingId::Push:return "'";case PowerBindingId::Lightning:return "\\";default:return {};
    }
}
inline constexpr bool power_context_ready(PowerBindingId id,bool held){
    return held||(id!=PowerBindingId::Pull&&id!=PowerBindingId::Near&&id!=PowerBindingId::Far);
}
inline constexpr bool power_input_ready(PowerBindingId id,bool held,bool requested,bool physical_ready,bool qualified,bool handoff_pending){
    return requested&&physical_ready&&qualified&&!handoff_pending&&power_context_ready(id,held);
}

}
