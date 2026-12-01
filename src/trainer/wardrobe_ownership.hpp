// Original read-only ownership summary, independent of the last UI operation.
#pragma once
#include <cstddef>

namespace mandy {
struct WardrobeOwnershipSummary {
    std::size_t targeted{},actual_player{},composition{};
    bool targeted_baseline{},actual_player_baseline{},composition_baseline{};
    std::size_t claims()const{return targeted+actual_player+composition;}
    bool captured()const{return targeted_baseline||actual_player_baseline||composition_baseline;}
};
}
