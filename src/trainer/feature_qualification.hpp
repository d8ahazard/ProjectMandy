// Original process-identity gate. Metadata catalogues cannot authorize native actions.
#pragma once
#include "catalogue_features.hpp"
#include <set>
#include <filesystem>
#include <fstream>
namespace mandy {
inline constexpr std::size_t kFeatureReceiptMaxBytes=1u<<20;
inline std::string read_feature_receipt(const std::filesystem::path& path){
    std::error_code ec;const auto size=std::filesystem::file_size(path,ec);
    if(ec||size>kFeatureReceiptMaxBytes)return {};
    std::ifstream file(path,std::ios::binary);if(!file)return {};
    std::string bytes(static_cast<std::size_t>(size),'\0');file.read(bytes.data(),static_cast<std::streamsize>(size));
    return file?bytes:std::string{};
}
inline constexpr const char* kFeatureCoreSha="af96e9fea6fe99875c76970d2ccc79d5cc05e87efb9ea95edf9bc6abb0f1624a";
// Explicit source-built candidate, ScriptHook VI bfb9a3e. This gate never
// substitutes for the current-process native/VM proofs below.
inline constexpr const char* kCandidateFeatureCoreSha="87e1abe32e89222aacce7343b3e6f565eac00742593dc4b579c39c66debde323";
// ABI1.11 append-only status candidate, reviewed with its external source.
inline constexpr const char* kCheckedStatusFeatureCoreSha="1c5dc934812ec48f8cea85bb2052429bfa30a2eb202001a2ce637276baab71ba";
inline bool reviewed_feature_core(std::string_view sha){return sha==kFeatureCoreSha||sha==kCandidateFeatureCoreSha||sha==kCheckedStatusFeatureCoreSha;}
struct FeatureProcessReceipt {FeatureQualification features;std::uint64_t program{};bool valid{};};
inline FeatureProcessReceipt feature_process_receipt(const std::string& text,std::uint32_t pid,std::uint64_t created,std::uint32_t build){
    FeatureProcessReceipt result;
    if(!pid||!created)return result;
    try{const auto root=json::parse(text,kFeatureReceiptMaxBytes);auto string=[&](const char* key){const auto* value=root.get(key);return value?value->text():std::string{};};auto boolean=[&](const char* key){const auto* value=root.get(key);return value&&value->boolean();};auto decimal=[&](const char* key){const auto value=string(key);std::uint64_t out{};const auto parsed=std::from_chars(value.data(),value.data()+value.size(),out,10);return !value.empty()&&parsed.ec==std::errc{}&&parsed.ptr==value.data()+value.size()?out:0;};
        if(!boolean("qualified")||!boolean("native_profile_verified")||build!=1794606036||!root.get("pid")||root.get("pid")->number(-1)!=pid||!root.get("game_build")||root.get("game_build")->number()!=build||decimal("creation_filetime")!=created||!reviewed_feature_core(string("core_sha256"))||string("title_sha256")!="e95020b2fa4a721db3df59fdecf75621730ac559d8835252f6c3b658d5a08993")return result;
        constexpr std::array<const char*,24> required{"PLAYER_PED_ID","DOES_ENTITY_EXIST","GET_ENTITY_MODEL","GET_ENTITY_COORDS","GET_ENTITY_HEADING","IS_ENTITY_A_VEHICLE","REQUEST_MODEL","HAS_MODEL_LOADED","IS_MODEL_VALID","IS_MODEL_A_VEHICLE","SET_MODEL_AS_NO_LONGER_NEEDED","IS_WEAPON_VALID","HAS_PED_GOT_WEAPON","SET_CURRENT_PED_WEAPON","GET_CURRENT_PED_WEAPON","SET_PED_INTO_VEHICLE","GET_VEHICLE_PED_IS_USING","VI_GET_PED_VITAL","VI_GET_PED_VITAL_MAX","VI_SET_PED_VITAL","VI_GIVE_ITEM_TO_PED_ASYNC","VI_CREATE_VEHICLE_ASYNC","weapon-registry","item-int-writer"};
        const auto* spans=root.get("verified_spans");const auto* rows=spans?std::get_if<json::Value::Array>(&spans->data):nullptr;if(!rows||rows->size()!=required.size())return result;std::set<std::string> present;for(const auto& row:*rows)present.insert(row.text());for(auto name:required)if(!present.contains(name))return result;
        result.program=decimal("native_program_address");result.features.item_task_type=decimal("item_task_type_address");result.features.vehicle_task_type=decimal("vehicle_task_type_address");for(auto pointer:{result.program,result.features.item_task_type,result.features.vehicle_task_type})if(pointer<0x10000||pointer>=0x800000000000ull)return {};
        result.features.native_profile_verified=true;result.features.item_wrapper_verified=boolean("item_candidate");result.features.vehicle_wrapper_verified=boolean("vehicle_candidate");
        auto exact_spans=[&](const char* key,std::initializer_list<const char*> names){const auto* value=root.get(key);const auto* array=value?std::get_if<json::Value::Array>(&value->data):nullptr;if(!array||array->size()!=names.size())return false;std::set<std::string> actual;for(const auto& entry:*array)actual.insert(entry.text());for(auto name:names)if(!actual.contains(name))return false;return true;};
        result.features.armor_inventory_verified=boolean("armor_inventory_candidate")&&exact_spans("armor_inventory_spans",{"GET_PLAYER_INDEX","VI_GET_PLAYER_CHARACTER_HASH","_INVENTORY_GET_INVENTORY_ID_FROM_PED","INVENTORY_GET_GUID_FROM_ITEMID","INVENTORY_GET_INVENTORY_ITEM","_INVENTORY_EQUIP_ITEM_WITH_GUID"})&&exact_spans("armor_inventory_policy_spans",{"armor-equip-reason-policy"});
        result.features.armor_parts_verified=boolean("armor_parts_verified")&&exact_spans("armor_parts_spans",{"armor-reflection-registration","armor-placement-constructor","armor-part-initializer","armor-part-getter","armor-part-setter","armor-reflection-type"});
        result.features.title_base=decimal("title_base");result.features.armor_profile_verified=result.features.armor_parts_verified&&boolean("armor_profile_candidate")&&result.features.title_base>=0x10000&&result.features.title_base<0x800000000000ull&&exact_spans("armor_profile_spans",{"armor-condition-wrapper","armor-condition-engine","armor-profile-wrapper","armor-profile-engine","armor-profile-accessor","armor-profile-recipe"});
        result.features.navigation_profile_verified=boolean("navigation_profile_verified")&&exact_spans("navigation_spans",{"IS_WAYPOINT_ACTIVE","_GET_WAYPOINT_COORDS","PLAYER_PED_ID","GET_ENTITY_COORDS","GET_ENTITY_MODEL","DOES_ENTITY_EXIST","SET_ENTITY_COORDS","SET_FOCUS_POS_AND_VEL","CLEAR_FOCUS","REQUEST_COLLISION_AT_COORD","GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD","FREEZE_ENTITY_POSITION","_IS_ENTITY_FROZEN","HAS_COLLISION_LOADED_AROUND_ENTITY","teleport-dispatch","teleport-ped-dispatch","teleport-ped-virtual","teleport-ped-implementation","teleport-task-cleanup","teleport-task-channels","teleport-task-cleanup-all"});
        // Only this reviewed host has the fixed three-second MoveGuard queue
        // expiry. ABI/version metadata or a true receipt flag is insufficient.
        result.features.bounded_deferred_moves_verified=string("core_sha256")==kCheckedStatusFeatureCoreSha
            &&result.features.native_profile_verified&&result.features.navigation_profile_verified;
        result.features.benchmark_native_verified=boolean("benchmark_native_verified")&&exact_spans("benchmark_spans",{"GET_ENTITY_HEADING","SET_ENTITY_HEADING","GET_GAMEPLAY_CAM_COORD","GET_GAMEPLAY_CAM_FOV","GET_GAMEPLAY_CAM_RELATIVE_HEADING","GET_GAMEPLAY_CAM_RELATIVE_PITCH","GET_GAMEPLAY_CAM_ROT","GET_FINAL_RENDERED_CAM_ROT","GET_FINAL_RENDERED_CAM_FOV"});
        result.features.freeze_owner_context_verified=boolean("freeze_owner_context_verified")&&exact_spans("freeze_owner_context_spans",{"GET_ID_OF_THIS_THREAD","GET_HASH_OF_THIS_SCRIPT_NAME","freeze-ped-setter","freeze-owner-acquire","freeze-owner-release","freeze-current-owner","freeze-owner-id"});
        result.features.freeze_owner_lookup_verified=boolean("freeze_owner_lookup_verified")&&exact_spans("freeze_owner_lookup_spans",{"freeze-owner-uid-map","freeze-owner-program-field"});
        result.features.flight_frame_verified=boolean("flight_frame_verified")&&exact_spans("flight_frame_spans",{"GET_FRAME_COUNT","flight-frame-counter"});
        result.features.flight_pose_verified=boolean("flight_pose_verified")&&exact_spans("flight_pose_spans",{"SET_IK_TARGET","flight-hand-target","SET_ENTITY_ROTATION","GET_ENTITY_ROTATION","flight-rotation-write","flight-rotation-read","flight-angle-read","flight-angle-decompose","flight-angle-compose"});
        result.features.super_jump_verified=boolean("super_jump_verified")&&exact_spans("super_jump_spans",{"IS_ENTITY_IN_AIR","IS_PED_JUMPING","IS_PED_FALLING","GET_ENTITY_SPEED_VECTOR","IS_ENTITY_DEAD","IS_PED_RAGDOLL","GET_VEHICLE_PED_IS_USING","_IS_ENTITY_FROZEN","jump-air-state","jump-task-state","jump-task-predicate","jump-falling-state","jump-world-velocity-read","SET_ENTITY_VELOCITY","entity-velocity-dispatch","physical-velocity-setter"});
        result.features.vehicle_hop_verified=boolean("vehicle_hop_verified")&&exact_spans("vehicle_hop_spans",{"PLAYER_PED_ID","GET_ENTITY_MODEL","DOES_ENTITY_EXIST","_IS_ENTITY_FROZEN","HAS_COLLISION_LOADED_AROUND_ENTITY","IS_ENTITY_IN_AIR","GET_ENTITY_SPEED_VECTOR","IS_ENTITY_DEAD","GET_VEHICLE_PED_IS_USING","jump-air-state","jump-world-velocity-read","SET_ENTITY_VELOCITY","entity-velocity-dispatch","physical-velocity-setter","IS_ENTITY_A_VEHICLE","IS_ENTITY_ATTACHED","NETWORK_GET_ENTITY_IS_NETWORKED","GET_ENTITY_COLLISION_DISABLED","GET_DRIVER_OF_VEHICLE","vehicle-driver-query","vehicle-driver-component","vehicle-seat-component","vehicle-driver-seat"});
        result.features.vehicle_repair_verified=result.features.vehicle_hop_verified&&boolean("vehicle_repair_verified")&&exact_spans("vehicle_repair_spans",{"SET_VEHICLE_FIXED","vehicle-repair-dispatch","vehicle-repair-components","vehicle-repair-refresh","GET_VEHICLE_ENGINE_HEALTH","vehicle-engine-health","vehicle-health-property"});
        result.features.vehicle_upright_verified=result.features.vehicle_hop_verified&&boolean("vehicle_upright_verified")&&exact_spans("vehicle_upright_spans",{"SET_VEHICLE_ON_GROUND_PROPERLY","vehicle-ground-request","vehicle-ground-dispatch","GET_ENTITY_UPRIGHT_VALUE","vehicle-up-axis"});
        result.features.vehicle_boost_verified=result.features.vehicle_hop_verified&&boolean("vehicle_boost_verified")&&exact_spans("vehicle_boost_spans",{"GET_ENTITY_FORWARD_VECTOR","vehicle-forward-vector"});
        result.features.vehicle_clean_verified=result.features.vehicle_hop_verified&&boolean("vehicle_clean_verified")&&exact_spans("vehicle_clean_spans",{"SET_VEHICLE_DIRT_LEVEL","vehicle-dirt-dispatch","vehicle-dirt-setter"});
        result.features.player_transform_verified=boolean("player_transform_verified")&&exact_spans("player_transform_spans",{"SET_PLAYER_MODEL","player-model-enqueue","PLAYER_PED_ID","GET_PLAYER_INDEX","IS_MODEL_A_PED"});
        result.features.player_observation_verified=boolean("player_observation_verified")&&exact_spans("player_observation_spans",{"PLAYER_PED_ID","GET_PLAYER_INDEX","IS_MODEL_A_PED","VI_GET_PLAYER_CHARACTER_HASH","DOES_ENTITY_EXIST","GET_ENTITY_MODEL","GET_ENTITY_COORDS","GET_ENTITY_HEADING","GET_ENTITY_HEALTH","GET_VEHICLE_PED_IS_USING"});
        result.features.player_recreation_verified=result.features.player_observation_verified&&boolean("player_recreation_verified")&&exact_spans("player_recreation_spans",{"_CHANGE_PLAYER_TO_PED","player-actor-guid-replacement","player-actor-transfer-manager","player-actor-transfer-boundary","player-actor-transfer","player-kind-transfer","player-kind-assignment","player-actor-register","player-actor-install","player-actor-camera-rebind","actor-control-component","actor-control-ensure","replacement-old-kind-retire","replacement-old-kind-retire-callback","replacement-old-kind-retire-dispatch","replacement-old-body-retire-adapter","replacement-old-body-retire-queue","replacement-old-body-retire-prepare"});
        result.features.player_handoff_vm_verified=boolean("player_handoff_vm_verified")&&exact_spans("player_handoff_vm_spans",{"player-vm-native-handler","player-vm-thread-scope","player-vm-entry","player-vm-dispatch","player-vm-exit","player-vm-heap-read","player-vm-heap-release","player-vm-thunk","player-vm-heap-enter","player-vm-heap-leave"});
        result.features.candidate_pair_verified=boolean("candidate_pair_verified")&&exact_spans("candidate_pair_spans",{"SET_ENTITY_NO_COLLISION_ENTITY","candidate-pair-guid-forwarding","candidate-pair-temporary-flag-producer","candidate-pair-refresh-expiry-consumer","candidate-pair-expiry-flag-dispatch"});
        result.features.sandbox_motion_verified=boolean("sandbox_motion_verified")&&exact_spans("sandbox_motion_spans",{"SET_ENTITY_COORDS_NO_OFFSET","no-offset-forward","no-offset-dispatch","no-offset-ped-dispatch","no-offset-ped-virtual","no-offset-ped-implementation","no-offset-entity-write"});
        result.features.sandbox_collision_verified=boolean("sandbox_collision_verified")&&exact_spans("sandbox_collision_spans",{"GET_ENTITY_COLLISION_DISABLED","SET_ENTITY_COLLISION","collision-owner-ped","collision-physical-body"});
        result.features.sandbox_camera_verified=boolean("sandbox_camera_verified")&&exact_spans("sandbox_camera_spans",{"CREATE_CAMERA","DESTROY_CAM","DOES_CAM_EXIST","GET_CAM_COORD","GET_CAM_ROT","GET_CAM_FOV","IS_CAM_RENDERING","IS_GAMEPLAY_CAM_RENDERING","SET_CAM_ACTIVE","SET_CAM_COORD","SET_CAM_ROT","SET_CAM_FOV","RENDER_SCRIPT_CAMS"});
        result.features.sandbox_targeting_verified=boolean("sandbox_targeting_verified")&&exact_spans("sandbox_targeting_spans",{"GET_PLAYER_INDEX","GET_PLAYER_TARGET_ENTITY","IS_ENTITY_AN_OBJECT","IS_ENTITY_A_VEHICLE"});
        result.features.sandbox_world_targets_verified=boolean("sandbox_world_targets_verified")&&exact_spans("sandbox_world_targets_spans",{"IS_ENTITY_A_PED","IS_PED_A_PLAYER","NETWORK_GET_ENTITY_IS_NETWORKED","IS_ENTITY_A_MISSION_ENTITY","GET_VEHICLE_PED_IS_USING"});
        result.features.sandbox_rendered_view_verified=boolean("sandbox_rendered_view_verified")&&exact_spans("sandbox_rendered_view_spans",{"GET_FINAL_RENDERED_CAM_COORD","GET_FINAL_RENDERED_CAM_ROT","GET_FINAL_RENDERED_CAM_FOV"});
        result.features.sandbox_camera_ray_verified=boolean("sandbox_camera_ray_verified")&&exact_spans("sandbox_camera_ray_spans",{"START_SHAPE_TEST_LOS_PROBE","GET_SHAPE_TEST_RESULT","camera-ray-start","camera-ray-result","camera-ray-poll","camera-ray-handle","camera-ray-submit","GET_FINAL_RENDERED_CAM_COORD","GET_FINAL_RENDERED_CAM_ROT","GET_FINAL_RENDERED_CAM_FOV"});
        result.features.sandbox_physics_targets_verified=boolean("sandbox_physics_targets_verified")&&exact_spans("sandbox_physics_targets_spans",{"IS_ENTITY_AN_OBJECT","IS_ENTITY_A_VEHICLE","IS_ENTITY_STATIC","IS_ENTITY_ATTACHED","IS_ENTITY_WAITING_FOR_WORLD_COLLISION","target-static-state","target-attachment-state","target-collision-streaming","no-offset-object-implementation","no-offset-vehicle-implementation"});
        result.features.sandbox_velocity_verified=boolean("sandbox_velocity_verified")&&exact_spans("sandbox_velocity_spans",{"SET_ENTITY_VELOCITY","entity-velocity-dispatch","physical-velocity-setter"});
        result.features.physics_impulse_verified=boolean("physics_impulse_verified")&&exact_spans("physics_impulse_spans",{"ACTIVATE_PHYSICS","APPLY_FORCE_TO_ENTITY_CENTER_OF_MASS","DOES_ENTITY_HAVE_PHYSICS","physics-body-presence","physics-wake-forward","physics-wake-body","physics-wake-instance","physics-center-forward","physics-center-dispatch","physics-center-types","physics-linear-impulse-forward","physics-linear-impulse-body"});
        result.features.ped_physics_preparation_verified=boolean("ped_physics_preparation_verified")&&exact_spans("ped_physics_preparation_spans",{"TASK_KNOCKED_OUT","npc-knockout-task","npc-knockout-duration-adjust","npc-knockout-timer-read","npc-knockout-timer-write","npc-knockout-seconds-conversion","npc-knockout-constructor","npc-knockout-mode-write","npc-knockout-actor-state-read","npc-knockout-actor-state-write","npc-knockout-completion","npc-knockout-completion-conditions","npc-knockout-timer-remaining","npc-knockout-timer-expired","IS_PED_RAGDOLL","npc-ragdoll-state-read"});
        result.features.ped_detach_verified=boolean("ped_detach_verified")&&exact_spans("ped_detach_spans",{"DETACH_ENTITY","ped-detach-forward","ped-detach-operation-thunk","ped-detach-operation","ped-detach-preclear-thunk","ped-detach-preclear","ped-detach-attachment-gate","ped-detach-ped-gate","IS_ENTITY_ATTACHED","target-attachment-state","GET_VEHICLE_PED_IS_USING"});
        result.features.animal_attack_verified=boolean("animal_attack_verified")&&exact_spans("animal_attack_spans",{"SET_CONTROL_VALUE_NEXT_FRAME","animal-player-input","HAS_ENTITY_CLEAR_LOS_TO_ENTITY","animal-entity-visibility","SET_ALL_NEUTRAL_RANDOM_PEDS_FLEE_THIS_FRAME","animal-neutral-flee-flag","animal-flee-component","TASK_COMBAT_ANIMAL_CHARGE_PED","GET_SCRIPT_TASK_STATUS","CLEAR_PED_TASKS","IS_PED_IN_MELEE_COMBAT","IS_PED_FLEEING","IS_PED_RESPONDING_TO_THREAT","IS_ENTITY_A_PED","IS_PED_A_PLAYER","GET_ENTITY_HEALTH","NETWORK_GET_ENTITY_IS_NETWORKED","animal-charge-implementation","animal-script-task-status","animal-task-id-normalizer","script-task-terminal-mask","script-task-null-observation","script-task-null-terminal","script-task-status-lookup","script-task-status-publish","script-task-status-normalize","script-task-status-return","script-task-registration-pending","script-task-lifecycle-publish"});
        result.features.animal_combat_verified=boolean("animal_combat_verified")&&exact_spans("animal_combat_spans",{"TASK_COMBAT_PED","generic-combat-guid-adapter","generic-combat-factory","generic-combat-root","generic-combat-state-dispatch","generic-combat-animal-state-entry","generic-combat-animal-child-entry","generic-combat-child","generic-combat-native-duration","IS_CONTROL_JUST_PRESSED","animal-control-just-pressed","animal-input-rising-edge","animal-input-current-threshold","animal-input-previous-threshold","animal-input-edge-now-sample","animal-input-edge-prior-sample","animal-input-threshold","script-task-terminal-mask","script-task-null-observation","script-task-null-terminal","script-task-status-lookup","script-task-status-publish","script-task-status-normalize","script-task-status-return","script-task-registration-pending","script-task-lifecycle-publish","TASK_MELEE","animal-melee-script-forward","animal-melee-request-copy","animal-melee-request-resolve","animal-melee-default-options","animal-melee-factory","animal-melee-player-route","animal-melee-player-replacement","animal-melee-task137","GET_MELEE_TARGET_FOR_PED","animal-melee-target-read","animal-player-melee-predicate","GET_IS_TASK_ACTIVE","animal-active-task-query"});
        result.features.native_prompts_verified=result.features.freeze_owner_context_verified&&result.features.freeze_owner_lookup_verified&&boolean("native_prompts_verified")&&exact_spans("native_prompts_spans",{"prompt-resource-owner","prompt-owner-register","prompt-factory-owner-call","_UI_PROMPT_SET_TYPE","prompt-gameplay-category","prompt-category-filter","prompt-category-rejection","_0xD1E3705136AD7FE8","prompt-identity","_UI_PROMPT_REGISTER_BEGIN","_UI_PROMPT_REGISTER_END","_UI_PROMPT_IS_VALID","_UI_PROMPT_SET_CONTROL_ACTION","_UI_PROMPT_SET_STANDARD_MODE","_UI_PROMPT_SET_ENABLED","_UI_PROMPT_SET_VISIBLE","_UI_PROMPT_DELETE","_0x62CFE87AB90C8339","prompt-display-text","prompt-display-resolve","prompt-entry-reference","prompt-display-copy","prompt-owned-string-assignment","prompt-text-lookup-call","prompt-glyph-binding","_UI_PROMPT_SET_ATTRIBUTE","prompt-attribute-dispatch","prompt-attribute-bit-operation","prompt-contextual-selection","prompt-arbitration-reason","prompt-arbitration-selection"});
        result.features.native_prompt_labels_verified=result.features.native_prompts_verified&&boolean("native_prompt_labels_verified");
        result.features.power_contact_verified=boolean("power_contact_verified")&&exact_spans("power_contact_spans",{"APPLY_DAMAGE_TO_PED","power-damage-implementation","IS_ENTITY_A_PED","IS_PED_A_PLAYER","NETWORK_GET_ENTITY_IS_NETWORKED","GET_ENTITY_HEALTH"});
        result.features.conflict_reads_verified=boolean("conflict_reads_verified")&&exact_spans("conflict_reads_spans",{
            "HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY","police-pair-damage","IS_PED_SHOOTING","police-shot-bit","police-shot-component",
            "GET_PED_RELATIONSHIP_GROUP_HASH","combat-current-ped","combat-current-component",
            "combat-current-key","SET_PED_RELATIONSHIP_GROUP_HASH","combat-set-ped",
            "combat-set-group","combat-group-lookup","combat-set-current",
            "combat-set-index","GET_RELATIONSHIP_BETWEEN_PEDS","combat-pair-value",
            "combat-pair-source","combat-pair-target","combat-pair-index",
            "SET_PED_RELATIONSHIP_GROUP_DEFAULT_HASH","combat-default-write","combat-default-key",
            "_0xCC532654BF7AE433","combat-law-check","combat-law-slot",
            "combat-law-bit","combat-law-mask","SET_BLOCKING_OF_NON_TEMPORARY_EVENTS",
            "combat-block-ped","combat-block-component","combat-block-route",
            "combat-block-update","_GET_BLOCKING_OF_NON_TEMPORARY_EVENTS","combat-block-read",
            "combat-block-test","combat-block-fallback","_CLEAR_PED_COMBAT_TARGETS",
            "combat-target-component","combat-target-clear","IS_PED_IN_COMBAT",
            "combat-state-ped","combat-state-query","combat-state-npc",
            "REGISTER_HATED_TARGETS_AROUND_PED","combat-register-origin","combat-register-area",
            "TASK_COMBAT_HATED_TARGETS","combat-hated-adapter","combat-hated-submit",
            "combat-hated-task"});
        result.features.responder_group_verified=boolean("responder_group_verified")&&exact_spans("responder_group_spans",{
            "GET_PED_RELATIONSHIP_GROUP_DEFAULT_HASH","police-group-read","police-group-ped",
            "police-group-entity","police-group-default","police-group-component",
            "police-group-key","police-group-fallback","police-group-config",
            "police-group-variants","police-group-profile"});
        result.features.incident_report_verified=boolean("incident_report_verified")&&exact_spans("incident_report_spans",{
            "report-pool-allocator","REPORT_CRIME","report-actor-dispatch","report-description",
            "report-suspect-guid","report-actor-type","report-actor-reference",
            "report-ensure-police","report-ensure-response","report-route",
            "report-type-registry","report-type-map","report-default",
            "report-classification","GET_WANTED_LEVEL_THRESHOLD","report-threshold-forward",
            "report-threshold"});
        result.features.heat_transfer_reads_verified=boolean("heat_transfer_reads_verified")&&exact_spans("heat_transfer_reads_spans",{
            "_0x85BB783A449A3082","police-pair-query","_0xCCDE4ED762A365A5",
            "police-awareness-query","police-awareness-list","_0x6CD3654A4EA32D06",
            "police-count-byte","_0xC6083B9EAAA46238","police-incident-query",
            "police-component-read","police-component-map","police-incident-slot",
            "police-slot-index","police-slot-key","police-incident-resolve",
            "GET_ENTITY_HEALTH"});
        result.features.police_observation_verified=boolean("police_observation_verified")&&exact_spans("police_observation_spans",{
            "GET_MELEE_TARGET_FOR_PED","police-melee-target","HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY","police-pair-damage",
            "IS_PED_SHOOTING","police-shot-bit","police-shot-component","_0x85BB783A449A3082",
            "police-pair-query","_0xCCDE4ED762A365A5","police-awareness-query","police-awareness-list",
            "_0x6CD3654A4EA32D06","police-count-byte","_0xC6083B9EAAA46238","police-incident-query",
            "police-component-read","police-component-map","police-incident-slot","police-slot-index",
            "police-slot-key","police-incident-resolve","IS_ENTITY_A_PED","IS_PED_A_PLAYER",
            "NETWORK_GET_ENTITY_IS_NETWORKED","IS_ENTITY_A_MISSION_ENTITY","GET_VEHICLE_PED_IS_USING","GET_DRIVER_OF_VEHICLE",
            "vehicle-driver-query","vehicle-driver-component","vehicle-seat-component","vehicle-driver-seat",
            "GET_PLAYER_WANTED_LEVEL","power-wanted-level-read","GET_ENTITY_HEALTH"});
        result.features.power_crime_verified=boolean("power_crime_verified")&&exact_spans("power_crime_spans",{"VI_RAISE_PLAYER_WANTED_LEVEL","power-wanted-forward","power-wanted-incident","GET_PLAYER_WANTED_LEVEL","power-wanted-level-read","GET_MAX_WANTED_LEVEL","power-wanted-cap-forward","power-wanted-cap-read","power-wanted-cap-bounds"});
        result.features.reticle_vehicle_entry_verified=boolean("reticle_vehicle_entry_verified")&&exact_spans("reticle_vehicle_entry_spans",{"IS_PED_HUMAN","seat-player-human-query","seat-player-species-predicate","PLAYER_PED_ID","DOES_ENTITY_EXIST","GET_ENTITY_MODEL","IS_ENTITY_A_VEHICLE","IS_ENTITY_DEAD","NETWORK_GET_ENTITY_IS_NETWORKED","GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS","IS_VEHICLE_SEAT_FREE","GET_PED_IN_VEHICLE_SEAT","SET_PED_INTO_VEHICLE","GET_VEHICLE_PED_IS_USING","vehicle-seat-free-query","vehicle-seat-occupant-query","vehicle-seat-count","vehicle-seat-entry-forward","vehicle-seat-entry-guard","vehicle-seat-component","vehicle-seat-occupant","vehicle-seat-type-valid","vehicle-seat-layout-count"});
        result.features.lightning_verified=boolean("lightning_verified")&&exact_spans("lightning_spans",{"PLAYER_PED_ID","DOES_ENTITY_EXIST","GET_ENTITY_MODEL","_FORCE_LIGHTNING_FLASH_AT_COORDS","lightning-coordinate-forward","lightning-weather-forward","lightning-weather-request","lightning-weather-consumer"});
        result.features.camera_aim_verified=boolean("camera_aim_verified")&&exact_spans("camera_aim_spans",{"PLAYER_PED_ID","DOES_ENTITY_EXIST","GET_ENTITY_MODEL","GET_ENTITY_COORDS","GET_FINAL_RENDERED_CAM_COORD","GET_FINAL_RENDERED_CAM_ROT","GET_GAMEPLAY_CAM_RELATIVE_HEADING","GET_GAMEPLAY_CAM_RELATIVE_PITCH","_CUT_GAMEPLAY_CAM_TO_RELATIVE_HEADING_AND_PITCH","camera-aim-combined-forward","camera-aim-yaw-request","camera-aim-yaw-radian-wrap","camera-aim-pitch-request","camera-aim-pitch-radian-copy","camera-aim-yaw-observation-forward","camera-aim-pitch-observation-forward","camera-aim-yaw-radian-observation","camera-aim-pitch-radian-observation","camera-aim-radian-periods","SET_CONTROL_VALUE_NEXT_FRAME","animal-player-input","GET_CONTROL_NORMAL","IS_GAMEPLAY_CAM_RENDERING","camera-wake-control-read","camera-wake-control-context","camera-wake-input-write","camera-wake-input-sample","camera-wake-move-key","camera-wake-move-observer","IS_CINEMATIC_IDLE_CAM_RENDERING","camera-wake-idle-state-read"});
        result.features.nearby_doors_verified=boolean("nearby_doors_verified")&&exact_spans("nearby_doors_spans",{"CREATE_ITEMSET","DESTROY_ITEMSET","IS_ITEMSET_VALID","_CLEAR_ITEMSET","GET_ITEMSET_SIZE","GET_INDEXED_ITEM_IN_ITEMSET","_GET_ENTITIES_NEAR_POINT","_GET_ENTITY_FROM_ITEM","_0x00D31BCE46639701","_0xB462B7D1CCF5FD3E","_0x1DE879FD25AF2169","_0xD86113579EC79365","_GET_CONTROL_TARGET_RATIO_E4","door-from-entity","door-prop-predicate","door-lock-request","door-open-request","door-open-read","IS_ENTITY_AN_OBJECT","NETWORK_GET_ENTITY_IS_NETWORKED"});
        result.features.prop_activation_verified=boolean("prop_activation_verified")&&exact_spans("prop_activation_spans",{"SET_ENTITY_DYNAMIC","prop-dynamic-dispatch","prop-dynamic-instance-forward","prop-dynamic-instance-flags","prop-wake-counter","prop-wake-alternate-forward","prop-wake-alternate-body","prop-collision-disabled-state","GET_ENTITY_COLLISION_DISABLED","SET_ENTITY_COLLISION","collision-owner-ped","collision-physical-body","IS_ENTITY_AN_OBJECT","IS_ENTITY_A_VEHICLE","IS_ENTITY_STATIC","IS_ENTITY_ATTACHED","IS_ENTITY_WAITING_FOR_WORLD_COLLISION","target-static-state","target-attachment-state","target-collision-streaming","no-offset-object-implementation","no-offset-vehicle-implementation","ACTIVATE_PHYSICS","DOES_ENTITY_HAVE_PHYSICS","physics-body-presence","physics-wake-forward","physics-wake-body","physics-wake-instance"});
        result.features.spawn_ped_verified=boolean("spawn_ped_verified")&&exact_spans("spawn_ped_spans",{"VI_CREATE_PED_ASYNC","ped-script-wrapper"});
        result.features.spawn_object_verified=boolean("spawn_object_verified")&&exact_spans("spawn_object_spans",{"VI_CREATE_OBJECT_ASYNC","object-script-wrapper"});
        result.features.spawn_ped_task_type=decimal("spawn_ped_task_type_address");
        result.features.spawn_object_task_type=decimal("spawn_object_task_type_address");
        if(result.features.spawn_ped_task_type<0x10000||result.features.spawn_ped_task_type>=0x800000000000ull)result.features.spawn_ped_verified=false;
        if(result.features.spawn_object_task_type<0x10000||result.features.spawn_object_task_type>=0x800000000000ull)result.features.spawn_object_verified=false;
        result.features.spawn_cleanup_verified=boolean("spawn_cleanup_verified")&&exact_spans("spawn_cleanup_spans",{"SET_ENTITY_AS_MISSION_ENTITY","DELETE_PED","DELETE_OBJECT"});
        result.features.weapon_ammo_verified=boolean("weapon_ammo_verified")&&exact_spans("weapon_ammo_spans",{"GET_PED_AMMO_TYPE_FROM_WEAPON","GET_PED_AMMO_BY_TYPE","SET_PED_AMMO_BY_TYPE","ammo-absolute-target-policy"});
        result.features.player_damage_verified=boolean("player_damage_verified")&&exact_spans("player_damage_spans",{"GET_ENTITY_CAN_BE_DAMAGED","SET_ENTITY_CAN_BE_DAMAGED","CLEAR_PED_BLOOD_DAMAGE"});
        result.features.weather_verified=boolean("weather_verified")&&exact_spans("weather_spans",{"SET_RANDOM_WEATHER_TYPE","CLEAR_OVERRIDE_WEATHER","CLEAR_WEATHER_TYPE_PERSIST"});
        result.features.weather_type_verified=boolean("weather_type_verified")&&exact_spans("weather_type_spans",{"SET_WEATHER_TYPE","GET_PREV_WEATHER_TYPE_HASH_NAME","GET_NEXT_WEATHER_TYPE_HASH_NAME"});
        result.features.vehicle_mods_verified=boolean("vehicle_mods_verified")&&exact_spans("vehicle_mods_spans",{"_0x5F92584040AFFA8B","_0xF8D9720AB9633C40","_0xBAF45734DD937C4E"});
        result.features.vehicle_presets_verified=boolean("vehicle_presets_verified")&&exact_spans("vehicle_presets_spans",{"_0xC16C62D9131B10A7","_0x6641A3E95C5A9BCF"});
        result.features.vehicle_nitrous_verified=boolean("vehicle_nitrous_verified")&&exact_spans("vehicle_nitrous_spans",{"_0xCAC43A3DF62352DD","SET_NEXT_DESIRED_MOVE_STATE"});
        result.features.weather_freeze_verified=boolean("weather_freeze_verified")&&exact_spans("weather_freeze_spans",{"_SET_WEATHER_TYPE_FROZEN"});
        result.features.classic_body_verified=boolean("classic_body_verified")&&exact_spans("classic_body_spans",{"SET_PED_CAN_RAGDOLL","SET_ENTITY_VISIBLE","IS_ENTITY_VISIBLE","SET_PED_MOVE_RATE_OVERRIDE"});
        result.features.classic_ignore_verified=boolean("classic_ignore_verified")&&exact_spans("classic_ignore_spans",{"SET_POLICE_IGNORE_PLAYER","SET_EVERYONE_IGNORE_PLAYER"});
        result.features.classic_wanted_verified=boolean("classic_wanted_verified")&&exact_spans("classic_wanted_spans",{"_SET_DISABLE_PLAYER_WANTED_LEVEL","GET_PLAYER_WANTED_LEVEL","CLEAR_PLAYER_WANTED_LEVEL","VI_RAISE_PLAYER_WANTED_LEVEL"});
        result.features.classic_vehicle_verified=boolean("classic_vehicle_verified")&&exact_spans("classic_vehicle_spans",{"SET_ENTITY_INVINCIBLE","SET_VEHICLE_CHEAT_POWER_INCREASE","MODIFY_VEHICLE_TOP_SPEED"});
        result.features.classic_fuel_verified=boolean("classic_fuel_verified")&&exact_spans("classic_fuel_spans",{"_0x27AF2B2CB362AC7B","_0x6B5AE56CDDA2D72A"});
        result.features.classic_nokey_verified=boolean("classic_nokey_verified")&&exact_spans("classic_nokey_spans",{"SET_VEHICLE_DOORS_LOCKED","_0xE0EF4FFB6A7C23C7","_0xEF7185CF3B34C7C6"});
        result.features.classic_world_verified=boolean("classic_world_verified")&&exact_spans("classic_world_spans",{"SET_TIME_SCALE","SET_WIND_SPEED","SET_CREATE_RANDOM_COPS"});
        result.features.classic_clear_verified=boolean("classic_clear_verified")&&exact_spans("classic_clear_spans",{"CLEAR_AREA"});
        result.features.classic_precip_verified=boolean("classic_precip_verified")&&exact_spans("classic_precip_spans",{"SET_TRANSITION_TIMECYCLE_MODIFIER","SET_TIMECYCLE_MODIFIER_STRENGTH","GET_TIMECYCLE_MODIFIER_INDEX","CLEAR_TIMECYCLE_MODIFIER"});
        result.features.body_shape_verified=boolean("body_shape_verified")&&exact_spans("body_shape_spans",{"body-entity-lookup","body-entity-resolve","body-control-setter"});
        result.features.wallet_verified=boolean("wallet_verified")&&exact_spans("wallet_spans",{"wallet-hud","wallet-bank","wallet-stash","wallet-cash","wallet-total","wallet-ready","wallet-currency","wallet-foreach","wallet-item-lookup","wallet-copy16","wallet-noop","wallet-entity-from-handle"});
        result.features.wallet_pay_verified=result.features.wallet_verified&&boolean("wallet_pay_verified")&&exact_spans("wallet_pay_spans",{"wallet-inventory-cash","wallet-pay"});
        result.features.wallet_bank_verified=result.features.wallet_pay_verified&&boolean("wallet_bank_verified")&&exact_spans("wallet_bank_spans",{"wallet-new-transaction","wallet-find-slots","wallet-make-change","wallet-add-change","wallet-free-change","wallet-commit","wallet-free"});
        // Heat touches no game code: the records are found by content. The
        // process receipt above (live title SHA-256) is its build proof.
        result.features.heat_records_verified=boolean("heat_records_verified");
        const bool story_title=result.features.title_base>=0x10000&&result.features.title_base<0x800000000000ull;
        result.features.criminal_profile_verified=boolean("criminal_profile_verified")&&exact_spans("criminal_profile_spans",{"_0xDBC5FD94E329B1B7","_0x4FA3A918D3A62600","_0x6FD083FFCF8D1155","_0x8E7E5529D775CC9F","_0xB99BA0E3611EFFBB"});
        result.features.relationship_verified=story_title&&boolean("relationship_verified")&&exact_spans("relationship_spans",{"_0x90E741FD01D39097","_0xE511D254B392363D","_0x3F29BC097139E9E0","relationship-setter","relationship-grade"});
        result.features.training_levels_verified=story_title&&boolean("training_levels_verified")&&exact_spans("training_levels_spans",{"STAT_ID_IS_VALID","STAT_ID_GET_INT","STAT_ID_SET_INT","_0x0CDE8ACB5D22736D","_0x5BEA2E0B99571F5A","_0xC9441974E6FA0BD7","training-arena-setup","training-map-type"});
        if(boolean("animal_loadout_verified")&&exact_spans("animal_loadout_spans",{"_GIVE_WEAPON_COLLECTION_TO_PED","loadout-native-submit","loadout-apply","loadout-dispatch","loadout-install","loadout-registry","loadout-reason-caller","loadout-creation-reason","model-loadout-initializer","model-loadout-consumer"})){
            const auto* value=root.get("animal_loadout_models");const auto* model_rows=value?std::get_if<json::Value::Array>(&value->data):nullptr;
            bool valid=model_rows&&!model_rows->empty()&&model_rows->size()<=4096;
            if(valid)for(const auto& row:*model_rows){
                const auto* model=row.get("model_key");const auto key=model?catalogue_key(model->text()):0;
                const auto* l=row.get("loadout_key");const auto* w=row.get("weapon_key");const auto* proof=row.get("mapping_verified");const auto* registry=row.get("registry");const auto* registered=registry?registry->get("registered"):nullptr;
                const auto* species=row.get("animal_species_key");const auto species_key=species?catalogue_key(species->text()):0;
                const double loadout=l?l->number(0):0,weapon=w?w->number(0):0;
                if(!key||loadout<1||loadout>UINT32_MAX||weapon<1||weapon>UINT32_MAX||std::trunc(loadout)!=loadout||std::trunc(weapon)!=weapon||!proof||!proof->boolean()||!registered||!registered->boolean()||!species_key||species_key==0xf6a70676u||!result.features.animal_loadouts.emplace(key,QualifiedModelLoadout{static_cast<std::uint32_t>(loadout),static_cast<std::uint32_t>(weapon)}).second){valid=false;break;}
            }
            result.features.animal_loadout_verified=valid;if(!valid)result.features.animal_loadouts.clear();
        }
        result.features.weapon_selection_verified=boolean("weapon_selection_verified")&&exact_spans("weapon_selection_spans",{"weapon-selection-query","weapon-selection-command"});
        result.features.weapon_groups_verified=boolean("weapon_groups_verified")&&exact_spans("weapon_groups_spans",{"GET_WEAPONTYPE_GROUP","weapon-group-info","weapon-group-definition"});
        result.features.no_reload_verified=boolean("no_reload_verified")&&exact_spans("no_reload_spans",{"SET_PED_INFINITE_AMMO_CLIP","no-reload-engine"});
        result.features.stamina_verified=boolean("stamina_verified")&&exact_spans("stamina_spans",{"_GET_PED_STAMINA","_GET_PED_MAX_STAMINA","_GET_STAMINA_DEPLETION_MULTIPLIER","_GET_STAMINA_RECHARGE_MULTIPLIER","_SET_STAMINA_DEPLETION_MULTIPLIER","_SET_STAMINA_RECHARGE_MULTIPLIER","_RESTORE_PED_STAMINA","stamina-depletion-getter","stamina-depletion-setter","stamina-recharge-getter","stamina-recharge-setter","stamina-current-engine","stamina-restore-fraction"});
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
