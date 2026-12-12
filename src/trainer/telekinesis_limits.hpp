// SPDX-License-Identifier: GPL-3.0-or-later
// Shared acquisition, holding and presentation limits. No entity enumeration.
#pragma once
namespace mandy {
// Numerical envelope only: exceeds the diagonal of the existing supported
// world-coordinate box. Acquisition rays clip to that box, never IEEE infinity.
inline constexpr float telekinesis_range_metres=300000.f;
inline constexpr float telekinesis_world_xy=99999.f;
inline constexpr float telekinesis_world_z=9999.f;
inline constexpr float telekinesis_min_distance_metres=2.f;
}
