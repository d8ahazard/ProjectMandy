// SPDX-License-Identifier: GPL-3.0-or-later
// Original labels/actions only. Device glyphs and placement belong to the game.
// Which hints show, and when, lives in control_hints.hpp.
#pragma once
#include "control_hints.hpp"
namespace mandy {
// Display capability does not grant physical keyboard/controller ownership.
struct NativeAnimalAvailability {bool hud{},physical_input{};};
inline constexpr NativeAnimalAvailability native_animal_availability(bool actor_capable,bool gameplay_allowed,bool foreground){
 return {actor_capable&&gameplay_allowed,actor_capable&&gameplay_allowed&&foreground};
}
}
