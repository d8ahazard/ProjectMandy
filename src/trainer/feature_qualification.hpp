// Original process-identity gate. Metadata catalogues cannot authorize native actions.
#pragma once
#include "catalogue_features.hpp"
#include <set>
namespace mandy {
inline constexpr const char* kFeatureCoreSha="af96e9fea6fe99875c76970d2ccc79d5cc05e87efb9ea95edf9bc6abb0f1624a";
struct FeatureProcessReceipt {FeatureQualification features;std::uint64_t program{};bool valid{};};
inline FeatureProcessReceipt feature_process_receipt(const std::string& text,std::uint32_t pid,std::uint64_t created,std::uint32_t build){
    FeatureProcessReceipt result;
    if(!pid||!created)return result;
    try{const auto root=json::parse(text);auto string=[&](const char* key){const auto* value=root.get(key);return value?value->text():std::string{};};auto boolean=[&](const char* key){const auto* value=root.get(key);return value&&value->boolean();};auto decimal=[&](const char* key){const auto value=string(key);std::uint64_t out{};const auto parsed=std::from_chars(value.data(),value.data()+value.size(),out,10);return !value.empty()&&parsed.ec==std::errc{}&&parsed.ptr==value.data()+value.size()?out:0;};
        if(!boolean("qualified")||!boolean("native_profile_verified")||build!=1794606036||!root.get("pid")||root.get("pid")->number(-1)!=pid||!root.get("game_build")||root.get("game_build")->number()!=build||decimal("creation_filetime")!=created||string("core_sha256")!=kFeatureCoreSha||string("title_sha256")!="e95020b2fa4a721db3df59fdecf75621730ac559d8835252f6c3b658d5a08993")return result;
        constexpr std::array<const char*,24> required{"PLAYER_PED_ID","DOES_ENTITY_EXIST","GET_ENTITY_MODEL","GET_ENTITY_COORDS","GET_ENTITY_HEADING","IS_ENTITY_A_VEHICLE","REQUEST_MODEL","HAS_MODEL_LOADED","IS_MODEL_VALID","IS_MODEL_A_VEHICLE","SET_MODEL_AS_NO_LONGER_NEEDED","IS_WEAPON_VALID","HAS_PED_GOT_WEAPON","SET_CURRENT_PED_WEAPON","GET_CURRENT_PED_WEAPON","SET_PED_INTO_VEHICLE","GET_VEHICLE_PED_IS_USING","VI_GET_PED_VITAL","VI_GET_PED_VITAL_MAX","VI_SET_PED_VITAL","VI_GIVE_ITEM_TO_PED_ASYNC","VI_CREATE_VEHICLE_ASYNC","weapon-registry","item-int-writer"};
        const auto* spans=root.get("verified_spans");const auto* rows=spans?std::get_if<json::Value::Array>(&spans->data):nullptr;if(!rows||rows->size()!=required.size())return result;std::set<std::string> present;for(const auto& row:*rows)present.insert(row.text());for(auto name:required)if(!present.contains(name))return result;
        result.program=decimal("native_program_address");result.features.item_task_type=decimal("item_task_type_address");result.features.vehicle_task_type=decimal("vehicle_task_type_address");for(auto pointer:{result.program,result.features.item_task_type,result.features.vehicle_task_type})if(pointer<0x10000||pointer>=0x800000000000ull)return {};
        result.features.native_profile_verified=true;result.features.item_wrapper_verified=boolean("item_candidate");result.features.vehicle_wrapper_verified=boolean("vehicle_candidate");
        auto exact_spans=[&](const char* key,std::initializer_list<const char*> names){const auto* value=root.get(key);const auto* array=value?std::get_if<json::Value::Array>(&value->data):nullptr;if(!array||array->size()!=names.size())return false;std::set<std::string> actual;for(const auto& entry:*array)actual.insert(entry.text());for(auto name:names)if(!actual.contains(name))return false;return true;};
        result.features.armor_inventory_verified=boolean("armor_inventory_candidate")&&exact_spans("armor_inventory_spans",{"GET_PLAYER_INDEX","VI_GET_PLAYER_CHARACTER_HASH","_INVENTORY_GET_INVENTORY_ID_FROM_PED","INVENTORY_GET_GUID_FROM_ITEMID","INVENTORY_GET_INVENTORY_ITEM","_INVENTORY_EQUIP_ITEM_WITH_GUID"})&&exact_spans("armor_inventory_policy_spans",{"armor-equip-reason-policy"});
        result.features.armor_parts_verified=boolean("armor_parts_verified")&&exact_spans("armor_parts_spans",{"armor-reflection-registration","armor-placement-constructor","armor-part-initializer","armor-part-getter","armor-part-setter","armor-reflection-type"});
        result.features.title_base=decimal("title_base");result.features.armor_profile_verified=result.features.armor_parts_verified&&boolean("armor_profile_candidate")&&result.features.title_base>=0x10000&&result.features.title_base<0x800000000000ull&&exact_spans("armor_profile_spans",{"armor-condition-wrapper","armor-condition-engine","armor-profile-wrapper","armor-profile-engine","armor-profile-accessor","armor-profile-recipe"});
        result.features.navigation_profile_verified=boolean("navigation_profile_verified")&&exact_spans("navigation_spans",{"IS_WAYPOINT_ACTIVE","_GET_WAYPOINT_COORDS","PLAYER_PED_ID","GET_ENTITY_COORDS","GET_ENTITY_MODEL","DOES_ENTITY_EXIST","SET_ENTITY_COORDS","SET_FOCUS_POS_AND_VEL","CLEAR_FOCUS","REQUEST_COLLISION_AT_COORD","GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD","FREEZE_ENTITY_POSITION","_IS_ENTITY_FROZEN","HAS_COLLISION_LOADED_AROUND_ENTITY"});
        result.features.weapon_ammo_verified=boolean("weapon_ammo_verified")&&exact_spans("weapon_ammo_spans",{"GET_PED_AMMO_TYPE_FROM_WEAPON","GET_PED_AMMO_BY_TYPE","SET_PED_AMMO_BY_TYPE","ammo-absolute-target-policy"});
        result.features.weapon_selection_verified=boolean("weapon_selection_verified")&&exact_spans("weapon_selection_spans",{"weapon-selection-query","weapon-selection-command"});
        if(boolean("weapon_swap_candidate")&&exact_spans("weapon_swap_spans",{"weapon-guid-wrapper","weapon-remove-wrapper","weapon-guid-current-requested","weapon-attach-bounds","weapon-remove-engine","weapon-remove-reason-policy","weapon-remove-quantity-one","weapon-carry-class-policy","weapon-class-one-exemption","weapon-definition-flag"})){
            const auto* value=root.get("weapon_carry_rules");const auto* rules=value?std::get_if<json::Value::Array>(&value->data):nullptr;bool valid=rules&&!rules->empty()&&rules->size()<=4096;
            if(valid)for(const auto& row:*rules){const auto* k=row.get("key");const auto* kind=row.get("kind");const auto* free=row.get("unrestricted");const auto key=k?catalogue_key(k->text()):0;const auto number=kind?kind->number(-1):-1;
                if(!key||key>UINT32_MAX||number<0||number>4||std::trunc(number)!=number||!free||!std::holds_alternative<bool>(free->data)||!result.features.weapon_carry_rules.emplace(static_cast<std::uint32_t>(key),WeaponCarryRule{static_cast<std::uint32_t>(number),free->boolean()}).second){valid=false;break;}}
            // Source25 processed a removal transaction without removing its
            // captured old GUID. Static ABI proof is not runtime eligibility.
            result.features.weapon_swap_verified=false;
            if(!valid)result.features.weapon_carry_rules.clear();
        }
        result.features.runtime_clock_verified=boolean("runtime_clock_verified")&&exact_spans("runtime_clock_spans",{"GET_GAME_TIMER","GET_CLOCK_HOURS","GET_CLOCK_MINUTES","runtime-timer-read"});
        result.features.task_fault_id_verified=boolean("task_fault_id_verified")&&exact_spans("task_fault_spans",{"task-fault-id"});
        // This candidate uses the measured owner-independent branch, never a fabricated owner.
        result.features.vehicle_context_verified=boolean("vehicle_context_verified")&&exact_spans("vehicle_context_spans",{"vehicle-creation-command","vehicle-owner-callback"});
        if(boolean("armor_index_verified")&&root.get("armor_index")){const auto index=root.get("armor_index")->number(-1);const auto model=decimal("armor_model");if(index>=0&&index<=5&&std::trunc(index)==index&&model){result.features.armor_index_verified=true;result.features.armor_index=static_cast<int>(index);result.features.armor_model=model;}}
        result.valid=true;return result;
    }catch(...){return {};}
}
}
