// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "../trainer/player_handoff_schedule.hpp"
namespace pm::features::handoff {
// Install only for the exact original registered scheduler node. Experimental:
// matching code does not establish recurrence or universal worker exclusion.
bool configure(void* title,std::uint64_t image_bytes,bool experimental) noexcept;
bool shutdown() noexcept;
}
extern "C" {
__declspec(dllexport) std::uint32_t pm_player_handoff_schedule_capability() noexcept;
__declspec(dllexport) std::uint32_t pm_player_handoff_schedule(const mandy::PlayerHandoffScheduleRequest*,mandy::PlayerHandoffScheduleReceipt*) noexcept;
__declspec(dllexport) std::uint32_t pm_player_handoff_schedule_status(std::uint64_t process,std::uint64_t correlation,mandy::PlayerHandoffScheduleReceipt*) noexcept;
// Explicit quiescent host shutdown only, never call while holding loader lock.
__declspec(dllexport) std::uint32_t pm_player_handoff_schedule_shutdown() noexcept;
}
