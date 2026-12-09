// SPDX-License-Identifier: GPL-3.0-or-later
// Adapted from ScriptHook VI contributors' unchanged-address task-tail recovery
// contract, commit 24ec5efba1aa851570850d976cf1e25def8ac0df (see NOTICE.txt).
// ProjectMandy additionally requires two identical full-page observations.
#pragma once
#include <algorithm>
#include <span>

namespace pm::features {
enum class ThunkArenaState { Unchanged, ClearedTail, Refused };
inline ThunkArenaState classify_thunk_arena(std::span<const unsigned char> first,
    std::span<const unsigned char> second,std::span<const unsigned char> expected,bool owns_allocation) {
    if(first.empty()||first.size()!=second.size()||first.size()!=expected.size()||
        !std::equal(first.begin(),first.end(),second.begin()))return ThunkArenaState::Refused;
    if(std::equal(first.begin(),first.end(),expected.begin()))return ThunkArenaState::Unchanged;
    // An allocation we own cannot legitimately be reset by reloading a title
    // program. A nonzero mismatch is never interpreted as an empty new tail.
    if(!owns_allocation&&std::all_of(first.begin(),first.end(),[](auto value){return value==0;}))
        return ThunkArenaState::ClearedTail;
    return ThunkArenaState::Refused;
}
}
