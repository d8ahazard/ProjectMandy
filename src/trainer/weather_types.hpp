// SPDX-License-Identifier: GPL-3.0-or-later
// Weather type names of GTA VI 1.0.2.1 (the main list of its <WeatherTypes>),
// as listed by Kerosene (MIT, (c) 2026 ACDevkit and the Kerosene contributors,
// src/weather_types.inc). Names only; SET_WEATHER_TYPE takes their joaat.
#pragma once
#include <cstdint>
#include <string_view>

namespace mandy {
constexpr std::uint32_t weather_joaat(std::string_view text){
    std::uint32_t value=0;for(const char c:text){value+=static_cast<unsigned char>(c);value+=value<<10;value^=value>>6;}
    value+=value<<3;value^=value>>11;return value+(value<<15);
}
struct WeatherType {std::string_view id,label;};
// Every one of these sits outside the story's weather cycle, so it only takes
// when forced now and persistent.
inline constexpr WeatherType kWeatherTypes[]{
    {"am_highpressure","High pressure"},{"am_highpressure_cool","High pressure, cool"},{"am_clear","Clear"},{"am_clear_cool","Clear, cool"},
    {"am_sunny","Sunny"},{"am_scattered_clouds","Scattered clouds"},{"am_clouds","Cloudy"},{"am_mixed","Mixed clouds"},
    {"am_mixed_heavy","Heavy clouds"},{"am_overcast_light","Light overcast"},{"am_overcast_bright","Bright overcast"},{"am_overcast","Overcast"},
    {"am_haze","Haze"},{"am_haze_cool","Haze, cool"},{"am_veryhaze","Heavy haze"},{"am_misty","Misty"},
    {"am_patchymist","Patchy mist"},{"am_fog","Fog"},{"am_veryfoggy","Thick fog"},{"am_seafog","Sea fog"},
    {"am_drizzle","Drizzle"},{"am_shower","Showers"},{"am_heavyshowera","Heavy showers"},{"am_heavyshowerb","Heavy showers 2"},
    {"am_rain","Rain"},{"am_heavyrain","Heavy rain"},{"am_convection","Storm clouds building"},{"am_thunder","Thunder"},
    {"am_thunder_lightning","Thunder and lightning"},{"am_thunder_storm","Thunderstorm"},{"am_tropical_storm","Tropical storm"},{"am_hurricane","Hurricane"},
    {"sandstorm","Sandstorm"}};
}
