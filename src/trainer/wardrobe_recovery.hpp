#pragma once
namespace mandy {
enum class WardrobeRecoveryRoute {None,Leaf,Composition};
struct WardrobeRecoveryState {
    bool pending{},leaf_job{},leaf_active{},leaf_held{},leaf_recovery{},composition_active{},composition_recovery{};
};
inline WardrobeRecoveryRoute wardrobe_recovery_route(WardrobeRecoveryState state){
    if(!state.pending||state.leaf_held||state.composition_active)return WardrobeRecoveryRoute::None;
    if(state.leaf_job&&state.leaf_recovery&&!state.leaf_active)return WardrobeRecoveryRoute::Leaf;
    if(state.composition_recovery&&!state.leaf_active)return WardrobeRecoveryRoute::Composition;
    return WardrobeRecoveryRoute::None;
}
}
