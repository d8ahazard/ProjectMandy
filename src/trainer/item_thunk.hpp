// Original VM adapter assembled from independently measured instruction contracts.
// No donor bytecode or external SDK implementation is embedded here.
#pragma once
#include <array>
#include <cstdint>
#include <span>
#include <vector>
namespace mandy {
inline constexpr std::uint32_t kItemProgram=0x48391b87,kItemTaskToken=0x8c4,kItemTaskName=0xf5e9331b,kItemTaskLayout=0x04030018;
inline constexpr std::uint32_t kItemNativeRva=0x4a87f20;
inline constexpr std::uint32_t kVehicleTaskToken=0xafa,kVehicleTaskName=0xdc358b8f,kVehicleTaskLayout=0x00030020,kVehicleNativeRva=0x4a80260;
inline std::vector<std::uint8_t> creation_thunk(bool encoded,bool vehicle){
    std::vector<std::uint8_t> out;out.reserve(23);
    auto instruction=[&](std::uint16_t kind,std::initializer_list<std::uint8_t> operand){
        // Compute the inverse of the measured odd opcode multiplier mod65536.
        std::uint16_t inverse=1;for(unsigned i=0;i<16;++i)inverse=static_cast<std::uint16_t>(inverse*(2u-0x3315u*inverse));
        const auto opcode=encoded?static_cast<std::uint16_t>(kind*inverse):kind;out.push_back(static_cast<std::uint8_t>(opcode));out.push_back(static_cast<std::uint8_t>(opcode>>8));
        constexpr std::array<std::uint8_t,8> keys{0x85,0x94,0xa7,0xb6,0xc1,0xd0,0xe3,0xf2};unsigned i=0;
        for(auto byte:operand){out.push_back(encoded?static_cast<std::uint8_t>(static_cast<std::uint8_t>(byte*0x65u)^keys[i]):byte);++i;}
    };
    const auto cells=static_cast<std::uint8_t>(vehicle?13:9);
    instruction(131,{static_cast<std::uint8_t>(cells<<4)}); // caller cells, no locals
    instruction(7,{0,cells});                   // copy every complete argument cell unchanged
    if(vehicle){instruction(47,{0xfa,0x0a,0,0});instruction(139,{0x60,0x02,0xa8,0x04,14,1});}
    else{instruction(47,{0xc4,0x08,0,0});instruction(139,{0x20,0x7f,0xa8,0x04,10,1});}
    instruction(145,{});                        // return the managed Task reference
    return out;
}
inline std::vector<std::uint8_t> item_thunk(bool encoded){return creation_thunk(encoded,false);}
inline std::vector<std::uint8_t> vehicle_thunk(bool encoded){return creation_thunk(encoded,true);}
}
