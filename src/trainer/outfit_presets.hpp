// Ready-made game costumes worn piece by piece through the normal clothing leaf.
// Garment and state identifiers come from Save Garage's published outfit research
// (NotHGM, https://github.com/NotHGM/save-garage, GPL-3.0); no code is copied.
#pragma once
#include <array>
#include <cstdint>
#include <span>
#include <string_view>

namespace mandy {
struct OutfitPiece {std::uint32_t key{},state{};};
struct OutfitPreset {std::string_view id,name;bool male{};std::span<const OutfitPiece> pieces;};
inline constexpr std::uint32_t kOutfitBaseState=0x44e21c90;
// The saved-outfit record dresses Lucia in Jason's male-cut bodysuit 8175868d,
// which her body clips through; c620dae0 is the game's female-cut costume suit.
// The cape, belt and cowl exist only in male cuts and fit her.
inline constexpr std::array<OutfitPiece,7> kColossusPieces{{{0xc620dae0,kOutfitBaseState},{0xbdfb6b05,kOutfitBaseState},{0xbb95c020,kOutfitBaseState},
    {0xb01fda7c,kOutfitBaseState},{0x72909e34,kOutfitBaseState},{0x5fbc5b9f,kOutfitBaseState},{0xe91b96f1,kOutfitBaseState}}};
inline constexpr std::array<OutfitPiece,7> kCostumePartyPieces{{{0x72909e34,kOutfitBaseState},{0xfc317d49,kOutfitBaseState},{0xbdfb6b05,kOutfitBaseState},
    {0xb01fda7c,kOutfitBaseState},{0xbb95c020,kOutfitBaseState},{0x8175868d,0x9a169951},{0xe8b80b13,kOutfitBaseState}}};
inline constexpr std::array<OutfitPreset,2> kOutfitPresets{{{"colossus","Colossus",false,kColossusPieces},{"costume_party","Costume Party",true,kCostumePartyPieces}}};
inline const OutfitPreset* find_outfit_preset(std::string_view id){
    for(const auto& preset:kOutfitPresets)if(preset.id==id)return &preset;
    return nullptr;
}
}
