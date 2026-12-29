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
// Shared cape and cowl sit high on Vicki. State checks do not prove fit.
inline constexpr std::array<OutfitPiece,7> kColossusPieces{{{0xc620dae0,kOutfitBaseState},{0xbdfb6b05,kOutfitBaseState},{0xbb95c020,kOutfitBaseState},
    {0xb01fda7c,kOutfitBaseState},{0x72909e34,kOutfitBaseState},{0x5fbc5b9f,kOutfitBaseState},{0xe91b96f1,kOutfitBaseState}}};
inline constexpr std::array<OutfitPiece,7> kCostumePartyPieces{{{0x72909e34,kOutfitBaseState},{0xfc317d49,kOutfitBaseState},{0xbdfb6b05,kOutfitBaseState},
    {0xb01fda7c,kOutfitBaseState},{0xbb95c020,kOutfitBaseState},{0x8175868d,0x9a169951},{0xe8b80b13,kOutfitBaseState}}};
inline constexpr std::array<OutfitPiece,5> kColossusLight{{kColossusPieces[0],kColossusPieces[2],kColossusPieces[3],kColossusPieces[5],kColossusPieces[6]}};
inline constexpr std::array<OutfitPreset,3> kOutfitPresets{{{"colossus","Colossus",false,kColossusPieces},{"colossus_light","Colossus (no cape or cowl)",false,kColossusLight},{"costume_party","Costume Party",true,kCostumePartyPieces}}};
// A partial outfit is never enough evidence to replace it with the full preset.
template<class Parts> bool wearing_colossus(const Parts& parts,const OutfitPreset& preset=kOutfitPresets[0]){
    if(preset.id=="colossus_light"){
        for(const auto& part:parts)if(part.key==0xbdfb6b05||part.key==0x72909e34)return false;
    }else if(preset.id!="colossus")return false;
    for(const auto& piece:preset.pieces){
        unsigned found=0;
        for(const auto& part:parts)if(part.key==piece.key){
            if(part.state!=piece.state)return false;
            ++found;
        }
        if(found!=1)return false;
    }
    return true;
}
inline const OutfitPreset* find_outfit_preset(std::string_view id){
    for(const auto& preset:kOutfitPresets)if(preset.id==id)return &preset;
    return nullptr;
}
}
