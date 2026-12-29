// SPDX-License-Identifier: GPL-3.0-or-later
// Pure presentation from cached state: no input capture or native queries.
#pragma once
#include <array>
#include <span>
#include <string>
#include <string_view>
#include <vector>
namespace mandy {
struct ReticleDot {float x,y,width,height;};
inline constexpr ReticleDot reticle_dot(float width,float height){
 return {.5f-width*.5f,.5f-height*.5f,width,height};
}
enum class PowersReticleState {Neutral,Pending,Valid,Held};
struct PowersReticleColor {float r,g,b,a;};
inline PowersReticleColor powers_reticle_color(PowersReticleState state){switch(state){case PowersReticleState::Pending:return {1.f,.75f,.2f,1.f};case PowersReticleState::Valid:return {.15f,1.f,.9f,1.f};case PowersReticleState::Held:return {.8f,.4f,1.f,1.f};default:return {.85f,.85f,.85f,.85f};}}
struct GameplayControlsHud {bool equipped{},held{},pending{},gamepad{},animal{},animal_attack_verified{},animal_attack_ready{};};
// Original keycap fallback. These are the actual addon bindings, not stock
// action glyphs: stock keyboard prompts currently picture different keys.
struct GameplayControlHint {std::string_view key,label;};
struct GameplayControlHints {
 std::array<GameplayControlHint,5> entries{};
 std::size_t count{};
 std::string_view status;
 bool gamepad{};
 std::span<const GameplayControlHint> controls()const{return {entries.data(),count};}
 void append(GameplayControlHint hint){if(count<entries.size())entries[count++]=hint;}
};
inline GameplayControlHints gameplay_control_hints(const GameplayControlsHud& state){
 GameplayControlHints out;out.gamepad=state.gamepad;
 if(!state.equipped&&state.animal_attack_ready){out.append({state.gamepad?"RB + B":"F12","Animal charge"});out.append({"F4","Trainer / cancel"});out.append({state.gamepad?"LS + RS":"F2","Equip powers"});return out;}
 if(!state.equipped){out.append({state.gamepad?"LS + RS":"F2","Equip powers"});out.append({"F4","Trainer"});return out;}
 out.append({state.gamepad?"A":"O",state.held?"Drop":"Grab"});
 out.append({state.gamepad?"X":"U",state.held?"Throw":"Force blast"});
 if(!state.held)out.append({state.gamepad?"LB + Y":"F11","Teleport to reticle"});
 if(state.held){
  out.append({state.gamepad?"Y":"N","Pull closer"});
  out.append({state.gamepad?"LB / RB":"PgUp / PgDn","Distance"});
 }
 out.append({state.gamepad?"B":"F2","Unequip"});
 if(state.pending)out.status="Preparing target...";
 // Weapon/loadout presence does not establish an attack or flight input.
 // Animal-specific controls require a separate verified mapping, not a species
 // guess or an AI animation context. None is asserted by this presentation.
 return out;
}
struct GameplayControlPlacement {float x{},y{},key_width{};};
inline GameplayControlPlacement gameplay_control_placement(const GameplayControlHint& hint,std::size_t index,std::size_t count){
 // Right-aligned, bounded rows in the normal contextual-hint area. Keep the
 // bottom margin and scale independent of display pixels/aspect ratio.
 const float key_width=.024f+.007f*static_cast<float>(hint.key.size());
 const float label_width=.007f*static_cast<float>(hint.label.size());
 return {.968f-key_width-.010f-label_width,.943f-.030f*static_cast<float>(count-1-index),key_width};
}
inline std::vector<std::string> gameplay_controls_hud(const GameplayControlsHud& state){
 std::vector<std::string> lines;
 if(!state.equipped)lines.push_back(state.gamepad?"LS + RS  Equip powers | F4  Trainer":"F2  Equip powers | F4  Trainer");
 else {
  lines.push_back(state.gamepad?(state.held?"A  Drop | X  Throw | Y  Pull closer":"A  Grab | X  Force blast"):(state.held?"O  Drop | U  Throw | N  Pull closer":"O  Grab | U  Force blast"));
  lines.push_back(state.gamepad?"LB / RB  Distance | B  Unequip":"PgUp / PgDn  Distance | F2  Unequip");
  if(state.pending)lines.push_back("Preparing target...");
 }
 if(state.animal&&state.animal_attack_verified)lines.push_back("Animal attack loadout verified; use the game's attack controls");
 return lines;
}
}
