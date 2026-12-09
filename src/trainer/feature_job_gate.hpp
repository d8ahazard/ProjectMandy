// A UI operation cannot adopt unrelated automatic background feature work.
#pragma once
#include <string_view>
namespace mandy {
inline bool vehicle_control_action(std::string_view id){return id=="vehicle.fix"||id=="vehicle.clean"||id=="vehicle.controls.stop"||id=="vehicle.controls.boost"||id=="vehicle.controls.upright";}
inline bool feature_action(std::string_view id){
    return id.starts_with("weapons.select.")||id.starts_with("vehicle.select.")||
        id=="weapons.give"||id=="weapons.giveall"||id=="weapons.audit"||
        id=="weapons.replace"||id=="weapons.equip"||id=="weapons.setselectedammo"||
        id=="vehicle.spawn"||vehicle_control_action(id)||id=="armor.equip"||id=="armor.profile";
}
inline bool new_feature_job(std::string_view id,bool activate,bool accepted,bool was_busy,bool is_busy,bool existing_job){
    return activate&&accepted&&!was_busy&&is_busy&&!existing_job&&feature_action(id);
}
}
