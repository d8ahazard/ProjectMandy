// Original bounded inventory/vehicle controller. It never changes player appearance.
#pragma once
#include "feature_catalogue.hpp"
#include "item_thunk.hpp"
#include "script_task.hpp"
#include "measured_task.hpp"
#include "weapon_swap.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>
#include <memory>

namespace mandy {
struct FeatureResult {bool ok{};std::string message;};
struct WeaponGrantOutcome {std::uint32_t key{};bool attempted{};unsigned task_status{};std::uint32_t task_result{};std::string state{"unattempted"};};
struct WeaponAuditOutcome {std::uint32_t key{};unsigned reads{},stable_reads{};bool present{};std::string state{"unchecked"};};
struct QualifiedModelLoadout {std::uint32_t loadout{},weapon{};};
struct FeatureQualification {
    bool native_profile_verified{},vehicle_wrapper_verified{},item_wrapper_verified{},armor_index_verified{};
    std::uint64_t vehicle_task_type{},item_task_type{};
    std::uint32_t item_wrapper_offset{};int armor_index{-1};std::uint64_t armor_model{};
    bool armor_inventory_verified{},armor_parts_verified{};
    std::uint32_t vehicle_wrapper_offset{};
    bool armor_profile_verified{};std::uint64_t title_base{};
    bool navigation_profile_verified{},benchmark_native_verified{};
    bool bounded_deferred_moves_verified{};
    bool freeze_owner_context_verified{},freeze_owner_lookup_verified{};
    bool sandbox_collision_verified{},sandbox_camera_verified{},sandbox_targeting_verified{},sandbox_velocity_verified{},sandbox_world_targets_verified{},sandbox_camera_ray_verified{},sandbox_physics_targets_verified{},sandbox_rendered_view_verified{},physics_impulse_verified{},ped_physics_preparation_verified{},ped_detach_verified{},prop_activation_verified{};
    bool spawn_ped_verified{},spawn_object_verified{},spawn_cleanup_verified{};
    std::uint64_t spawn_ped_task_type{},spawn_object_task_type{};
    bool weapon_ammo_verified{},task_fault_id_verified{};
    bool vehicle_context_verified{};
    bool weapon_selection_verified{};
    bool runtime_clock_verified{},player_damage_verified{},weather_verified{},weather_type_verified{},weather_freeze_verified{};
    bool classic_body_verified{},classic_ignore_verified{},classic_wanted_verified{},classic_vehicle_verified{},classic_fuel_verified{},classic_nokey_verified{},classic_world_verified{},classic_clear_verified{},classic_precip_verified{};
    bool body_shape_verified{};
    bool wallet_verified{},wallet_pay_verified{},wallet_bank_verified{},heat_records_verified{};
    bool criminal_profile_verified{},relationship_verified{},training_levels_verified{};
    bool weapon_groups_verified{},no_reload_verified{},stamina_verified{};
    bool weapon_swap_verified{};std::map<std::uint32_t,WeaponCarryRule> weapon_carry_rules;
    bool sandbox_motion_verified{};
    bool super_jump_verified{};
    bool vehicle_hop_verified{};
    bool vehicle_repair_verified{},vehicle_upright_verified{},vehicle_boost_verified{},vehicle_clean_verified{};
    bool vehicle_mods_verified{},vehicle_presets_verified{},vehicle_nitrous_verified{};
    bool player_transform_verified{};
    bool player_observation_verified{},player_recreation_verified{},player_handoff_vm_verified{},candidate_pair_verified{};
    std::uint32_t player_handoff_vm_offset{};std::uint64_t player_handoff_vm_program{};
    bool animal_attack_verified{},power_contact_verified{},power_crime_verified{},lightning_verified{},reticle_vehicle_entry_verified{},camera_aim_verified{},nearby_doors_verified{};
    bool animal_combat_verified{},native_prompts_verified{},native_prompt_labels_verified{};
    bool flight_pose_verified{},flight_frame_verified{};
    bool conflict_reads_verified{},responder_group_verified{},police_observation_verified{},heat_transfer_reads_verified{},incident_report_verified{};
    bool animal_loadout_verified{};std::map<std::uint64_t,QualifiedModelLoadout> animal_loadouts;
};
struct FeatureHooks {
    const HostApi* api{};MemoryReader read;std::function<FeatureQualification()> qualification;std::function<FeatureResult(const CatalogueEntry&)> armor_apply;
    std::function<int(std::uint64_t,std::uint64_t)> vehicle_track;
    std::function<int(std::uint64_t,Entity*)> vehicle_reference;
    std::function<void(std::uint64_t)> vehicle_forget;
};
class CatalogueFeatures {
public:
    explicit CatalogueFeatures(NativePort& port):port_(port){}
    void configure(FeatureHooks hooks){if(active())return;hooks_=std::move(hooks);task_=std::make_unique<ScriptTask>(hooks_.api);
        swap_=std::make_unique<WeaponSwap>(port_,WeaponSwapHooks{[this](){const auto q=qualification();return WeaponSwapProfile{q.native_profile_verified&&q.weapon_swap_verified&&q.weapon_selection_verified&&q.weapon_ammo_verified&&q.armor_inventory_verified&&q.item_wrapper_verified&&hooks_.api&&(!hooks_.api->is_blocked||!hooks_.api->is_blocked()),q.weapon_carry_rules};},
            [this](auto key,auto now){if(!swap_grant_)return false;const auto rows=catalogue_.entries(CatalogueKind::Weapon);for(std::size_t i=0;i<rows.size();++i)if(rows[i]->key==key)return swap_grant_->give(i,false,now).ok;return false;},
            [this](auto now){if(swap_grant_)swap_grant_->advance(now);},[this](){return swap_grant_&&swap_grant_->active();},[this](){if(swap_grant_)swap_grant_->cancel();}});}
    bool load(const std::string& text){if(active()){message_="A catalogue operation is pending; metadata was not replaced";return false;}const bool ok=catalogue_.load(text);if(ok)catalogue_text_=text;message_=catalogue_.message();return ok;}
    const FeatureCatalogue& catalogue()const{return catalogue_;}
    FeatureQualification profile()const{return qualification();}
    Entity spawned_entity()const{return spawned_;}
    std::uint64_t ammo_request_token()const{return ammo_request_token_;}std::uint64_t ammo_confirmed_token()const{return ammo_confirmed_token_;}
    Entity bound_player()const{return player_;}std::uint64_t bound_model()const{return player_model_;}
    bool audit_guard_active()const{return audit_bound_;}
    FeatureResult audit_guard(bool enabled){if(active())return response(false,"Wait for the current inventory task before changing validation ownership");if(enabled&&(!audit_complete_||!audit_blocked().empty()||!same_audit_player()))return response(false,"A complete current-player inventory audit is required");audit_bound_=enabled;return response(true,enabled?"Weapon validation bound to the audited player":"Weapon validation ownership released");}
    std::string label(CatalogueKind kind,std::size_t index)const{const auto* row=catalogue_.at(kind,index);return row?row->label:"No private catalogue entry";}
    bool active()const{return active_||(task_&&task_->object())||(mode_==Mode::Swap&&swap_grant_&&swap_grant_->active());}bool verified()const{return stage_=="readback-confirmed";}const std::string& stage()const{return stage_;}const std::string& message()const{return message_;}
    Entity spawned_vehicle()const{return spawned_;}std::size_t confirmed()const{return confirmed_;}std::size_t skipped()const{return skipped_;}std::size_t rejected()const{return rejected_;}
    std::uint32_t item_result()const{return mode_==Mode::Swap&&swap_grant_?swap_grant_->item_result():item_result_;}std::uint64_t task_object()const{return mode_==Mode::Swap&&swap_grant_?swap_grant_->task_object():task_?task_->object():0;}
    unsigned last_task_status()const{return mode_==Mode::Swap&&swap_grant_?swap_grant_->last_task_status():last_task_status_;}
    std::uint32_t last_fault_id()const{return last_fault_id_;}bool last_fault_id_observed()const{return last_fault_observed_;}
    const std::array<std::uint64_t,3>& vehicle_result_words()const{return vehicle_result_words_;}bool vehicle_result_observed()const{return vehicle_result_observed_;}
    const std::string& vehicle_failure()const{return vehicle_failure_;}std::uint64_t vehicle_actual_model()const{return vehicle_actual_model_;}
    const std::string& vehicle_reference_source()const{return vehicle_reference_source_;}
    int vehicle_track_code()const{return vehicle_track_code_;}int vehicle_reference_code()const{return vehicle_reference_code_;}
    const std::vector<WeaponGrantOutcome>& weapon_outcomes()const{return weapon_outcomes_;}
    std::size_t weapon_attempted()const{return static_cast<std::size_t>(std::count_if(weapon_outcomes_.begin(),weapon_outcomes_.end(),[](const auto& row){return row.attempted;}));}
    std::size_t weapon_unconfirmed()const{return static_cast<std::size_t>(std::count_if(weapon_outcomes_.begin(),weapon_outcomes_.end(),[](const auto& row){return row.state=="pending-readback"||row.state=="unconfirmed";}));}
    std::size_t weapon_unattempted()const{return static_cast<std::size_t>(std::count_if(weapon_outcomes_.begin(),weapon_outcomes_.end(),[](const auto& row){return row.state=="unattempted";}));}
    const std::vector<WeaponAuditOutcome>& weapon_audit_outcomes()const{return audit_rows_;}
    std::size_t weapon_audit_owned()const{return audit_count("owned");}
    std::size_t weapon_audit_absent()const{return audit_count("absent");}
    std::size_t weapon_audit_unsettled()const{return audit_rows_.size()-weapon_audit_owned()-weapon_audit_absent();}
    Entity weapon_audit_player()const{return audit_player_;}std::uint64_t weapon_audit_model()const{return audit_model_;}
    std::uint32_t weapon_audit_persona()const{return audit_persona_;}bool weapon_audit_complete()const{return audit_complete_;}
    bool read_only()const{return active_&&mode_==Mode::Audit;}
    const WeaponSwap* weapon_swap()const{return swap_.get();}
    std::string swap_blocked()const{return "Weapon replacement unavailable: live removal did not remove the captured old item; no replacement grant is permitted";}
    FeatureResult replace_equipped(std::size_t index,std::uint64_t now){
        if(active())return response(false,"Another catalogue operation is pending");const auto* target=catalogue_.at(CatalogueKind::Weapon,index);if(!target||!swap_)return response(false,"No selected weapon or measured swap controller");
        const auto grant_why=blocked(CatalogueKind::Weapon);if(!grant_why.empty())return response(false,grant_why);
        if(!swap_blocked().empty())return response(false,swap_blocked());
        swap_grant_=std::make_unique<CatalogueFeatures>(port_);swap_grant_->configure(hooks_);if(!swap_grant_->load(catalogue_text_))return response(false,"Private grant catalogue could not be bound to replacement");
        const auto result=swap_->begin(static_cast<std::uint32_t>(target->key),now);if(result.ok){mode_=Mode::Swap;active_=true;next_poll_=now;stage_=swap_->stage();}return response(result.ok,result.message);
    }
    std::string audit_blocked()const{
        const auto q=qualification();if(!q.native_profile_verified||!q.armor_inventory_verified)return "Current inventory/player-persona native profile is not qualified";
        if(hooks_.api&&hooks_.api->is_blocked&&hooks_.api->is_blocked())return "Host is blocked; current inventory audit is unavailable";
        if(!bindings({"PLAYER_PED_ID","DOES_ENTITY_EXIST","GET_ENTITY_MODEL","GET_PLAYER_INDEX","VI_GET_PLAYER_CHARACTER_HASH","HAS_PED_GOT_WEAPON"}))return "Current inventory audit bindings unavailable";
        return catalogue_.count(CatalogueKind::Weapon)?std::string{}:"No private weapon catalogue is loaded";
    }
    FeatureResult audit(std::uint64_t now){
        if(audit_bound_)return response(false,"End the bound weapon validation before starting another inventory snapshot");
        if(active())return response(false,"Another catalogue operation is pending");const auto why=audit_blocked();if(!why.empty())return response(false,why);
        const auto rows=catalogue_.entries(CatalogueKind::Weapon);if(rows.empty()||rows.size()>4096)return response(false,"No bounded weapon catalogue is available");
        const auto actual=slot_value<Entity>(port_.call("PLAYER_PED_ID",{}));if(!valid(actual))return response(false,"Wait for the actual current player before auditing");
        const auto model=port_.call("GET_ENTITY_MODEL",{actual.lo,actual.hi})[0];const auto index=port_.call("GET_PLAYER_INDEX",{})[0];const auto persona=static_cast<std::uint32_t>(port_.call("VI_GET_PLAYER_CHARACTER_HASH",{index})[0]);
        if(!model||!persona)return response(false,"Actual player model/persona is unavailable");
        audit_player_=actual;audit_model_=model;audit_persona_=persona;if(!same_audit_player())return response(false,"Player changed during audit capture");
        audit_rows_.clear();for(const auto* row:rows)audit_rows_.push_back({static_cast<std::uint32_t>(row->key)});audit_cursor_=0;audit_complete_=false;
        active_=true;stopping_=false;mode_=Mode::Audit;stage_="auditing-current-inventory";next_poll_=now;deadline_=now+60000;
        return response(true,"Checking actual current-player inventory; three stable later reads per key; no grant requests");
    }
    FeatureResult selected_ammo(std::size_t index,int target,bool write,std::uint64_t now=0){
        if(active_)return response(false,"A catalogue operation is pending");const auto* item=catalogue_.at(CatalogueKind::Weapon,index);
        if(!item||!qualification().native_profile_verified||!qualification().weapon_ammo_verified||!bindings({"PLAYER_PED_ID","DOES_ENTITY_EXIST","IS_WEAPON_VALID","HAS_PED_GOT_WEAPON","GET_PED_AMMO_TYPE_FROM_WEAPON","GET_PED_AMMO_BY_TYPE","SET_PED_AMMO_BY_TYPE"}))return response(false,"Selected-weapon ammo profile or catalogue entry is unavailable");
        if(!capture_player()||!(port_.call("IS_WEAPON_VALID",{item->key})[0]&0xff)||!has_weapon(static_cast<std::uint32_t>(item->key)))return response(false,"Selected weapon is not available in this player's inventory");
        const auto type=static_cast<std::uint32_t>(port_.call("GET_PED_AMMO_TYPE_FROM_WEAPON",{player_.lo,player_.hi,item->key})[0]);if(!type)return response(false,"Selected weapon has no resolved supported ammo type (melee may have none)");
        const auto before=static_cast<std::int32_t>(port_.call("GET_PED_AMMO_BY_TYPE",{player_.lo,player_.hi,type})[0]);if(!write)return response(true,"Selected weapon "+hex(static_cast<std::uint32_t>(item->key))+" ammo type="+hex(type)+" count="+std::to_string(before));
        if(target<0||target>9999||before<0||!same_player())return response(false,"Ammo target, actual count or player changed; no ammo request");
        if(before==target)return response(true,"Selected ammo already equals target="+std::to_string(target)+"; no inventory mutation requested");
        // Actual absolute-target caller11FC770 uses these direction-specific
        // transaction reasons. Zero is rejected by the underlying inventory path.
        if(ammo_request_token_==UINT64_MAX)return response(false,"Ammo request sequence is exhausted; no transaction sent");++ammo_request_token_;
        ammo_reason_=target>before?0x4eb1d11au:0x518e5c1cu;ammo_type_=type;ammo_weapon_=static_cast<std::uint32_t>(item->key);ammo_before_=ammo_actual_=before;ammo_target_=target;ammo_reads_=0;confirmed_=skipped_=rejected_=0;last_task_status_=last_fault_id_=0;last_fault_observed_=false;mode_=Mode::Ammo;active_=true;stopping_=false;stage_="waiting-ammo-quantity";next_poll_=now+100;deadline_=now+5000;
        try{port_.call("SET_PED_AMMO_BY_TYPE",{player_.lo,player_.hi,type,static_cast<std::uint32_t>(target),ammo_reason_});}catch(...){return response(true,"Ammo transport uncertain; observing possible effect without another transaction");}
        return response(true,"Ammo target submitted once with measured "+std::string(target>before?"increase":"decrease")+" policy; waiting for actual quantity");
    }
    FeatureResult give(std::size_t index,bool all,std::uint64_t now){
        if(active_)return response(false,"A catalogue operation is already active");
        const auto why=blocked(CatalogueKind::Weapon);if(!why.empty())return response(false,why);
        std::vector<std::uint32_t> keys;if(all){for(const auto* row:catalogue_.entries(CatalogueKind::Weapon))keys.push_back(static_cast<std::uint32_t>(row->key));}else if(const auto* row=catalogue_.at(CatalogueKind::Weapon,index))keys.push_back(static_cast<std::uint32_t>(row->key));
        if(keys.empty()||keys.size()>4096)return response(false,"No bounded private weapon catalogue is available");
        if(!capture_player())return response(false,"Wait for a valid player before granting inventory");
        qualification_=qualification();weapon_keys_=std::move(keys);weapon_outcomes_.clear();for(auto key:weapon_keys_)weapon_outcomes_.push_back({key});weapon_index_=confirmed_=skipped_=rejected_=0;weapon_sweep_cursor_=0;weapon_sweep_deadline_=0;mode_=Mode::Weapons;active_=true;stopping_=false;deadline_=now+(all?600000:60000);next_poll_=now;stage_="next-weapon";message_="Weapon grant started; one Task at a time, deferred inventory verification without repeated grants";return {true,message_};
    }
    FeatureResult read_equipped(){
        if(active())return response(false,"Wait for the current inventory operation; no read/write was submitted");
        const auto q=qualification();
        if(!q.native_profile_verified||!q.weapon_selection_verified||!bindings({"PLAYER_PED_ID","DOES_ENTITY_EXIST","GET_ENTITY_MODEL","GET_PLAYER_INDEX","VI_GET_PLAYER_CHARACTER_HASH","GET_CURRENT_PED_WEAPON"}))
            return response(false,"Current/requested weapon readback is not qualified");
        if(!capture_player())return response(false,"Wait for the actual player");
        std::uint32_t actual{},requested{};
        // Final cell0 reads current/default weapon; cell1 reads requested weapon
        // and returns whether its GUID agrees with the current selection.
        const bool actual_returned=(port_.call("GET_CURRENT_PED_WEAPON",{player_.lo,player_.hi,reinterpret_cast<std::uintptr_t>(&actual),0,0})[0]&0xff)!=0;
        const bool requested_agrees=(port_.call("GET_CURRENT_PED_WEAPON",{player_.lo,player_.hi,reinterpret_cast<std::uintptr_t>(&requested),0,1})[0]&0xff)!=0;
        if(!same_player())return response(false,"Player changed during weapon readback; paired sample discarded");
        auto name=[this](std::uint32_t key){for(const auto* entry:catalogue_.entries(CatalogueKind::Weapon))if(entry->key==key)return entry->label+" ("+hex(key)+")";return key?"Unresolved "+hex(key):std::string{"none reported"};};
        return response(actual_returned,"Current/default: "+name(actual)+"; current read="+(actual_returned?"returned":"unavailable")+
            "; requested: "+name(requested)+"; current/requested agreement="+(requested_agrees?"yes":"no")+
            ". Model defaults may exist without an inventory item. No item was granted/equipped; attack capability is unverified.");
    }
    FeatureResult identify_equipped(std::size_t& index){
        if(active())return response(false,"Wait for the current inventory operation");
        if(!qualification().native_profile_verified||!qualification().weapon_selection_verified||
            !bindings({"PLAYER_PED_ID","DOES_ENTITY_EXIST","GET_ENTITY_MODEL","GET_PLAYER_INDEX","VI_GET_PLAYER_CHARACTER_HASH","GET_CURRENT_PED_WEAPON"}))
            return response(false,"Current-weapon readback is not qualified");
        if(!capture_player())return response(false,"Wait for the actual player");
        std::uint32_t key{};
        const auto result=port_.call("GET_CURRENT_PED_WEAPON",{player_.lo,player_.hi,reinterpret_cast<std::uintptr_t>(&key),0,1});
        if(!(result[0]&0xff)||!key||!same_player())return response(false,"Current/requested selection is unsettled; select one weapon and try again");
        const auto rows=catalogue_.entries(CatalogueKind::Weapon);
        for(std::size_t i=0;i<rows.size();++i)if(rows[i]->key==key){index=i;return response(true,"Holding: "+rows[i]->label+"; "+rows[i]->label_basis+". No item was granted or equipped");}
        return response(false,"Held weapon is outside the loaded catalogue; no guessed name or grant");
    }

    FeatureResult equip(std::size_t index,std::uint64_t now=0){
        const auto* item=catalogue_.at(CatalogueKind::Weapon,index);if(!item)return response(false,"No weapon selected");if(active_)return response(false,"Another catalogue operation is pending");
        if(!qualification().native_profile_verified||!qualification().weapon_selection_verified||!bindings({"PLAYER_PED_ID","DOES_ENTITY_EXIST","IS_WEAPON_VALID","HAS_PED_GOT_WEAPON","SET_CURRENT_PED_WEAPON","GET_CURRENT_PED_WEAPON"}))return response(false,"Weapon selection native/return-semantics profile is unavailable");
        if(!capture_player()||!(port_.call("IS_WEAPON_VALID",{item->key})[0]&0xff)||!has_weapon(static_cast<std::uint32_t>(item->key)))return response(false,"Selected weapon is unavailable or absent from current inventory");
        equip_key_=static_cast<std::uint32_t>(item->key);equip_actual_=equip_reads_=0;equip_agrees_=false;mode_=Mode::Equip;active_=true;stopping_=false;confirmed_=skipped_=rejected_=0;last_task_status_=last_fault_id_=0;last_fault_observed_=false;deadline_=now+5000;next_poll_=now+100;stage_="waiting-weapon-selection";
        try{port_.call("SET_CURRENT_PED_WEAPON",{player_.lo,player_.hi,item->key,1,0,0,0,0});}catch(...){return response(true,"Equip transport uncertain; observing possible effect without another setter");}
        return response(true,"Equip submitted once; awaiting stable current/requested selection agreement");
    }
    FeatureResult spawn(std::size_t index,std::uint64_t now){
        if(active_)return response(false,"A catalogue operation is already active");const auto why=blocked(CatalogueKind::Vehicle);if(!why.empty())return response(false,why);const auto* model=catalogue_.at(CatalogueKind::Vehicle,index);if(!model)return response(false,"No vehicle model selected");
        if(!capture_player())return response(false,"Wait for a valid player before spawning");qualification_=qualification();model_=model->key;spawned_={};model_requested_=false;stopping_=false;confirmed_=skipped_=rejected_=0;
        const auto p=slot_value<Vec3>(port_.call("GET_ENTITY_COORDS",{player_.lo,player_.hi,1}));heading_=float_value(port_.call("GET_ENTITY_HEADING",{player_.lo,player_.hi})[0]);
        if(!finite(p)||!std::isfinite(heading_))return response(false,"Player position/heading is invalid");target_={p.x-std::sin(heading_)*10.f,p.y+std::cos(heading_)*10.f,p.z};
        port_.call("REQUEST_MODEL",{model_,0});model_requested_=true;active_=true;mode_=Mode::Vehicle;stage_="loading-model";deadline_=now+30000;next_poll_=now;message_="Requested full64 vehicle model; loading is nonblocking; spawning 10m ahead";return {true,message_};
    }
    FeatureResult enter_spawned(){if(active_)return response(false,"Vehicle creation is still pending");if(!spawned_||!qualification().native_profile_verified||!bindings({"PLAYER_PED_ID","DOES_ENTITY_EXIST","IS_ENTITY_A_VEHICLE","SET_PED_INTO_VEHICLE","GET_VEHICLE_PED_IS_USING"}))return response(false,"No qualified spawned vehicle/seat native is available");if(!capture_player()||!valid(spawned_)||!(port_.call("IS_ENTITY_A_VEHICLE",{spawned_.lo,spawned_.hi})[0]&0xff))return response(false,"Spawned vehicle no longer exists");port_.call("SET_PED_INTO_VEHICLE",{player_.lo,player_.hi,spawned_.lo,spawned_.hi,UINT64_MAX});const auto actual=slot_value<Entity>(port_.call("GET_VEHICLE_PED_IS_USING",{player_.lo,player_.hi,0}));return response(same(actual,spawned_),"Driver-seat request; current vehicle readback "+std::string(same(actual,spawned_)?"matched":"pending/unmatched"));}
    FeatureResult armor_read(){
        if(!qualification().native_profile_verified||!bindings({"PLAYER_PED_ID","DOES_ENTITY_EXIST","VI_GET_PED_VITAL","VI_GET_PED_VITAL_MAX"})||!capture_player())return response(false,"Measured armor/vital getters or valid player unavailable");
        const auto q=qualification();std::string line=q.armor_parts_verified?"Six actual CArmourPart values":q.armor_index_verified?"Qualified armor pool "+std::to_string(q.armor_index):"Armor profile not correlated; raw six pools";
        for(unsigned i=0;i<6;++i){const auto current=float_value(port_.call("VI_GET_PED_VITAL",{player_.lo,player_.hi,i})[0]),maximum=float_value(port_.call("VI_GET_PED_VITAL_MAX",{player_.lo,player_.hi,i})[0]);char text[64];std::snprintf(text,sizeof(text),"; %u %.2f/%.2f",i,current,maximum);line+=text;}return response(true,line);
    }
    FeatureResult armor_fill(){
        const auto q=qualification();if(active_)return response(false,"Another catalogue operation is pending");if(!q.native_profile_verified||!q.armor_index_verified||q.armor_index<0||q.armor_index>5||!bindings({"PLAYER_PED_ID","DOES_ENTITY_EXIST","VI_GET_PED_VITAL","VI_GET_PED_VITAL_MAX","VI_SET_PED_VITAL"})||!capture_player())return response(false,"Armor pool is not independently correlated for this process; no arbitrary vital was changed");
        if(!q.armor_model||q.armor_model!=player_model_)return response(false,"Armor calibration belongs to another or unspecified player model");
        const auto index=static_cast<std::uint64_t>(q.armor_index);const auto maximum=float_value(port_.call("VI_GET_PED_VITAL_MAX",{player_.lo,player_.hi,index})[0]);if(!std::isfinite(maximum)||maximum<=0||maximum>10000)return response(false,"No equipped armor capacity; equip an actual supported vest first");port_.call("VI_SET_PED_VITAL",{player_.lo,player_.hi,fslot(maximum),index});const auto actual=float_value(port_.call("VI_GET_PED_VITAL",{player_.lo,player_.hi,index})[0]);return response(std::isfinite(actual)&&std::abs(actual-maximum)<0.01f,"Armor refill readback "+std::to_string(actual)+"/"+std::to_string(maximum));
    }
    FeatureResult armor_apply(std::size_t index){if(active_)return response(false,"Another catalogue operation is pending");const auto* entry=catalogue_.at(CatalogueKind::Armor,index);if(!entry)return response(false,"No private armor catalogue entry selected");if(!hooks_.armor_apply)return response(false,"Armor garment application requires a qualified identity-preserving wardrobe backend");const auto result=hooks_.armor_apply(*entry);return response(result.ok,result.message);}
    std::string blocked(CatalogueKind kind)const{
        const auto q=qualification();if(!q.native_profile_verified)return "Feature native profile has not been qualified for this exact process";
        if(!hooks_.api||!host_strong_pins_available(hooks_.api)||!host_script_call_available(hooks_.api)||!hooks_.read||!task_)return "Host script calls, strong pins and measured Task reader are required";
        if(kind==CatalogueKind::Weapon){if(!q.item_wrapper_verified||!q.item_wrapper_offset||!q.item_task_type)return "Original item thunk/Task<int> has not been qualified";if(!bindings({"PLAYER_PED_ID","DOES_ENTITY_EXIST","GET_ENTITY_MODEL","IS_WEAPON_VALID","HAS_PED_GOT_WEAPON"}))return "Weapon inventory native bindings unavailable";}
        else if(kind==CatalogueKind::Vehicle){if(!q.vehicle_wrapper_verified||!q.vehicle_task_type||!q.vehicle_wrapper_offset)return "Original vehicle thunk/Task<Entity> has not been qualified";if(!q.vehicle_context_verified)return "Owner-independent vehicle context has not been qualified for this process";if(!bindings({"PLAYER_PED_ID","DOES_ENTITY_EXIST","GET_ENTITY_MODEL","GET_ENTITY_COORDS","GET_ENTITY_HEADING","REQUEST_MODEL","HAS_MODEL_LOADED","IS_MODEL_VALID","IS_MODEL_A_VEHICLE","SET_MODEL_AS_NO_LONGER_NEEDED","IS_ENTITY_A_VEHICLE"}))return "Vehicle streaming/creation native bindings unavailable";}
        return {};
    }
    void advance(std::uint64_t now){
        if(now<next_poll_)return;
        if(!active_){if(task_&&task_->object()){next_poll_=now+500;shutdown_task();}return;}
        next_poll_=now+100;
        try{
            if(mode_==Mode::Swap){swap_->advance(now);active_=swap_->active();stage_=swap_->stage();message_=swap_->message();return;}
            if(mode_==Mode::Audit){advance_audit(now);return;}
            if(mode_==Mode::Ammo){
                if(!qualification().native_profile_verified||!qualification().weapon_ammo_verified||!same_player()||static_cast<std::uint32_t>(port_.call("GET_PED_AMMO_TYPE_FROM_WEAPON",{player_.lo,player_.hi,ammo_weapon_})[0])!=ammo_type_){finish(false,"Player, ammo definition or measured policy changed; no further transaction");return;}
                ammo_actual_=static_cast<std::int32_t>(port_.call("GET_PED_AMMO_BY_TYPE",{player_.lo,player_.hi,ammo_type_})[0]);if(ammo_actual_==ammo_target_)++ammo_reads_;else ammo_reads_=0;
                if(ammo_reads_>=3){confirmed_=1;ammo_confirmed_token_=ammo_request_token_;finish(true,"Ammo type="+hex(ammo_type_)+" changed from "+std::to_string(ammo_before_)+" to "+std::to_string(ammo_actual_)+" on three later reads; one transaction");return;}
                if(now>=deadline_){finish(false,"Ammo quantity did not settle at target; actual="+std::to_string(ammo_actual_)+", target="+std::to_string(ammo_target_)+", reason="+hex(ammo_reason_)+"; no repeated transaction");return;}
                message_="Ammo pending: actual="+std::to_string(ammo_actual_)+", target="+std::to_string(ammo_target_);return;
            }
            if(mode_==Mode::Equip){
                if(!qualification().native_profile_verified||!qualification().weapon_selection_verified||!same_player()){finish(false,"Player or weapon selection profile changed; no further setter");return;}
                std::uint32_t actual{};const auto agrees=port_.call("GET_CURRENT_PED_WEAPON",{player_.lo,player_.hi,reinterpret_cast<std::uintptr_t>(&actual),0,1})[0];equip_actual_=actual;equip_agrees_=(agrees&0xff)!=0;
                // With flag1 the hash is the requested selection; BOOL means its
                // GUID agrees with the current selection, not 'valid firearm'.
                if(equip_agrees_&&actual==equip_key_)++equip_reads_;else equip_reads_=0;
                if(equip_reads_>=3){confirmed_=1;finish(true,"Weapon "+hex(actual)+" current/requested selections agree on three later reads; visible draw still requires inspection");return;}
                if(now>=deadline_){finish(false,"Weapon selection did not settle here; actual="+hex(actual)+", requested="+hex(equip_key_)+", current/requested agree="+std::to_string(equip_agrees_)+"; scene restrictions or a pending transition may apply");return;}
                message_="Selection pending: requested="+hex(equip_key_)+", reported="+hex(actual)+", current/requested agree="+std::to_string(equip_agrees_);return;
            }
            if(task_&&task_->active()){task_->poll(now,true);if(task_->expired()){stopping_=true;message_="Creation deadline passed; unresolved Task pin retained until terminal; no duplicate request";}
                if(task_->active()&&!task_->ready())return;if(!task_->active()){if(mode_==Mode::Weapons&&weapon_index_<weapon_outcomes_.size()){auto& result=weapon_outcomes_[weapon_index_];result.state="task-failed";result.task_status=last_task_status_;++rejected_;}finish(false,task_->message()+"; no ownership or persistence claimed");return;}
                if(task_->ready()){if(mode_==Mode::Vehicle){complete_vehicle(now);return;}
                    auto& result=weapon_outcomes_[weapon_index_];result.task_status=last_task_status_;result.task_result=item_result_;
                    if(!same_player()){result.state="pending-readback";task_->shutdown();finish(false,"Player changed while item request completed; no further grants");return;}
                    if(has_weapon(weapon_keys_[weapon_index_])){++confirmed_;result.state="confirmed";}else result.state="pending-readback";
                    task_->shutdown();++weapon_index_;stage_="next-weapon";
                    if(stopping_){finish(false,"Item request drained after stop; prior grants remain; unconfirmed results are not retried");return;}
                }
            }
            if(stopping_){finish(false,"Stopped before another request; no rollback claimed");return;}if(now>=deadline_){finish(false,"Catalogue operation deadline reached before another request");return;}if(!same_player()){finish(false,"Player entity/model changed; no further catalogue action");return;}
            if(mode_==Mode::Weapons&&stage_=="next-weapon")next_weapon(now);
            else if(mode_==Mode::Weapons&&stage_=="checking-deferred-inventory")sweep_weapons(now);
            if(mode_==Mode::Vehicle&&stage_=="loading-model"){
                if(!(port_.call("HAS_MODEL_LOADED",{model_})[0]&0xff))return;
                if(!(port_.call("IS_MODEL_VALID",{model_})[0]&0xff)||!(port_.call("IS_MODEL_A_VEHICLE",{model_})[0]&0xff)){finish(false,"Loaded catalogue model is not a valid vehicle");return;}
                const auto args=vehicle_arguments(model_,target_,heading_);if(!begin_task({1794606036,0x48391b87,qualification_.vehicle_wrapper_offset,13,true,true},args,now)){finish(false,task_->message());return;}stage_="creating-vehicle";message_="Vehicle Task strongly held; waiting for actual entity/model/position";
            }
        }catch(...){if(task_&&task_->active()){stopping_=true;message_="Feature transport failed; pending Task retained for measured drain";}else finish(false,"Feature native transport failed; no further requests");}
    }
    void cancel(){if(!active_)return;if(mode_==Mode::Swap){swap_->cancel();message_="Replacement stop requested; accepted grant Tasks must drain before any best-effort recovery";return;}stopping_=true;message_=mode_==Mode::Audit?"Read-only inventory audit canceled; no grants submitted":mode_==Mode::Ammo?"Stopped observing quantity; an already submitted ammo transaction may still settle":mode_==Mode::Equip?"Stopped observing selection; an already submitted weapon change may still settle":"Stop requested; a submitted creation cannot be assumed canceled";if(!task_||!task_->active())finish(false,message_);}
    static std::array<std::uint64_t,13> vehicle_arguments(std::uint64_t model,Vec3 position,float heading){std::array<std::uint64_t,13> cells{};auto* bytes=reinterpret_cast<unsigned char*>(cells.data());auto u32=[&](std::size_t at,std::uint32_t v){std::memcpy(bytes+at,&v,4);};cells[0]=model;u32(0x1c,UINT32_MAX);u32(0x20,static_cast<std::uint32_t>(fslot(position.x)));u32(0x24,static_cast<std::uint32_t>(fslot(position.y)));u32(0x28,static_cast<std::uint32_t>(fslot(position.z)));u32(0x30,static_cast<std::uint32_t>(fslot(heading)));bytes[0x38]=bytes[0x39]=0;bytes[0x3a]=bytes[0x48]=1;u32(0x3c,UINT32_MAX);u32(0x54,static_cast<std::uint32_t>(fslot(-1.f)));return cells;}
    static std::array<std::uint64_t,9> item_arguments(Entity ped,std::uint32_t key){std::array<std::uint64_t,9> cells{};cells[0]=ped.lo;cells[1]=ped.hi;auto* bytes=reinterpret_cast<unsigned char*>(cells.data()+2);auto put=[&](std::size_t at,std::uint32_t value){std::memcpy(bytes+at,&value,4);};put(0x10,key);put(0x18,2);put(0x1c,UINT32_MAX);put(0x24,0xe4df46d5);put(0x28,1);return cells;}
private:
    std::uint32_t last_fault_id_{};bool last_fault_observed_{};
    std::array<std::uint64_t,3> vehicle_result_words_{};bool vehicle_result_observed_{};std::string vehicle_failure_,vehicle_reference_source_{"none"};std::uint64_t vehicle_actual_model_{},vehicle_tracked_task_{},vehicle_reference_deadline_{};int vehicle_track_code_{-1},vehicle_reference_code_{-1};
    enum class Mode{Weapons,Vehicle,Equip,Ammo,Audit,Swap};NativePort& port_;FeatureCatalogue catalogue_;FeatureHooks hooks_;std::unique_ptr<ScriptTask> task_;FeatureQualification qualification_;
    std::unique_ptr<WeaponSwap> swap_;std::unique_ptr<CatalogueFeatures> swap_grant_;std::string catalogue_text_;
    std::vector<WeaponAuditOutcome> audit_rows_;std::size_t audit_cursor_{};Entity audit_player_{};std::uint64_t audit_model_{};std::uint32_t audit_persona_{};bool audit_complete_{},audit_bound_{};
    std::uint32_t ammo_type_{},ammo_weapon_{},ammo_reason_{},ammo_reads_{};std::int32_t ammo_before_{},ammo_actual_{},ammo_target_{};
    std::uint64_t ammo_request_token_{},ammo_confirmed_token_{};
    std::uint32_t equip_key_{},equip_actual_{},equip_reads_{};bool equip_agrees_{};
    std::vector<WeaponGrantOutcome> weapon_outcomes_;std::size_t weapon_sweep_cursor_{};std::uint64_t weapon_sweep_deadline_{};
    bool active_{},stopping_{},model_requested_{},success_seen_{};unsigned stable_reads_{},last_task_status_{};Mode mode_{};Entity player_{},result_entity_{},candidate_entity_{},spawned_{};std::uint64_t player_model_{},model_{},deadline_{},next_poll_{},inventory_deadline_{};Vec3 target_{};float heading_{};std::vector<std::uint32_t> weapon_keys_;std::size_t weapon_index_{},confirmed_{},skipped_{},rejected_{};std::uint32_t item_result_{},candidate_item_{};std::string stage_{"idle"},message_{"No catalogue action started"};
    static bool same(Entity a,Entity b){return a&&b&&a.lo==b.lo&&a.hi==b.hi;}static bool finite(Vec3 v){return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z);}static float distance(Vec3 a,Vec3 b){return std::sqrt((a.x-b.x)*(a.x-b.x)+(a.y-b.y)*(a.y-b.y)+(a.z-b.z)*(a.z-b.z));}static std::string hex(std::uint32_t value){char out[11];std::snprintf(out,sizeof(out),"0x%08X",value);return out;}
    FeatureQualification qualification()const{return hooks_.qualification?hooks_.qualification():FeatureQualification{};}bool bindings(std::initializer_list<const char*> names)const{for(auto name:names)if(!port_.available(name))return false;return true;}
    bool valid(Entity entity){return entity&&(port_.call("DOES_ENTITY_EXIST",{entity.lo,entity.hi})[0]&0xff);}bool capture_player(){if(audit_bound_&&!same_audit_player())return false;player_=slot_value<Entity>(port_.call("PLAYER_PED_ID",{}));if(!valid(player_))return false;player_model_=port_.available("GET_ENTITY_MODEL")?port_.call("GET_ENTITY_MODEL",{player_.lo,player_.hi})[0]:0;return !audit_bound_||(same(player_,audit_player_)&&player_model_==audit_model_&&same_audit_player());}
    bool same_player(){if(audit_bound_&&!same_audit_player())return false;const auto current=slot_value<Entity>(port_.call("PLAYER_PED_ID",{}));return same(current,player_)&&valid(current)&&(!player_model_||port_.call("GET_ENTITY_MODEL",{current.lo,current.hi})[0]==player_model_);}
    bool has_weapon(std::uint32_t key){return (port_.call("HAS_PED_GOT_WEAPON",{player_.lo,player_.hi,key,0,1})[0]&0xff)!=0;}
    std::size_t audit_count(std::string_view state)const{return static_cast<std::size_t>(std::count_if(audit_rows_.begin(),audit_rows_.end(),[&](const auto& row){return row.state==state;}));}
    bool same_audit_player(){const auto current=slot_value<Entity>(port_.call("PLAYER_PED_ID",{}));const auto index=port_.call("GET_PLAYER_INDEX",{})[0];return same(current,audit_player_)&&valid(current)&&port_.call("GET_ENTITY_MODEL",{current.lo,current.hi})[0]==audit_model_&&static_cast<std::uint32_t>(port_.call("VI_GET_PLAYER_CHARACTER_HASH",{index})[0])==audit_persona_;}
    void advance_audit(std::uint64_t now){
        if(stopping_||now>=deadline_){finish(false,"Read-only inventory audit stopped before complete stable readback");return;}
        if(!audit_blocked().empty()||!same_audit_player()){finish(false,"Current player/model/persona or qualification changed; audit remains incomplete");return;}
        unsigned reads=0;while(audit_cursor_<audit_rows_.size()&&reads<8){auto& row=audit_rows_[audit_cursor_++];++reads;
            const bool present=(port_.call("HAS_PED_GOT_WEAPON",{audit_player_.lo,audit_player_.hi,row.key,0,1})[0]&0xff)!=0;
            row.stable_reads=row.reads&&row.present==present?row.stable_reads+1:1;row.present=present;++row.reads;row.state=row.stable_reads>=3?(present?"owned":"absent"):"settling";
        }
        if(!same_audit_player()){for(auto& row:audit_rows_)if(row.state=="owned"||row.state=="absent")row.state="subject-changed";finish(false,"Player changed during audit readback; no complete inventory claim");return;}
        if(audit_cursor_>=audit_rows_.size()){
            if(!weapon_audit_unsettled()){audit_complete_=true;finish(true,"Current-player inventory audit complete: owned="+std::to_string(weapon_audit_owned())+", absent="+std::to_string(weapon_audit_absent())+"; three matching reads each; absence does not prove grant eligibility");return;}audit_cursor_=0;
        }
        message_="Current inventory audit: owned="+std::to_string(weapon_audit_owned())+", absent="+std::to_string(weapon_audit_absent())+", unsettled="+std::to_string(weapon_audit_unsettled())+"; no grants submitted";
    }
    FeatureResult response(bool okay,std::string text){message_=std::move(text);return {okay,message_};}
    void forget_vehicle_task(){if(vehicle_tracked_task_){if(hooks_.vehicle_forget)hooks_.vehicle_forget(vehicle_tracked_task_);vehicle_tracked_task_=0;}}
    void shutdown_task(){forget_vehicle_task();if(task_)task_->shutdown();}
    void reject_vehicle(std::string reason,std::string text){vehicle_failure_=std::move(reason);shutdown_task();finish(false,std::move(text));}
    void finish(bool okay,std::string text){if(mode_==Mode::Audit){active_=false;stage_=okay?"readback-confirmed":stopping_?"stopped":"failed";message_=std::move(text);return;}if(!task_||!task_->active())forget_vehicle_task();if(model_requested_){port_.call("SET_MODEL_AS_NO_LONGER_NEEDED",{model_});model_requested_=false;}if(mode_==Mode::Weapons){for(auto& row:weapon_outcomes_)if(row.state=="pending-readback"){row.state="unconfirmed";++rejected_;}text+="; attempted="+std::to_string(weapon_attempted())+", unconfirmed="+std::to_string(weapon_unconfirmed())+", unattempted="+std::to_string(weapon_unattempted());}active_=false;stage_=okay?"readback-confirmed":stopping_?"stopped":"failed";message_=std::move(text)+"; confirmed="+std::to_string(confirmed_)+", already-owned="+std::to_string(skipped_)+", rejected="+std::to_string(rejected_);}
    void complete_vehicle(std::uint64_t now){
        Entity resolved=result_entity_;
        if(resolved)vehicle_reference_source_="task-result";
        else{
            if(stopping_){reject_vehicle("stopped-null-entity-result","Creation drained after stop with a null script reference; physical creation may have occurred; no reference conversion attempted");return;}
            if(vehicle_track_code_!=0||!vehicle_tracked_task_||!hooks_.vehicle_reference){reject_vehicle("null-entity-result","Vehicle Task completed with a stable null Entity16 result; no exact Task-correlated adapter was available");return;}
            if(!vehicle_reference_deadline_)vehicle_reference_deadline_=now+5000;
            vehicle_reference_code_=hooks_.vehicle_reference(vehicle_tracked_task_,&resolved);
            if(vehicle_reference_code_==1&&now<vehicle_reference_deadline_){stage_="waiting-vehicle-reference";message_="Task result is null; waiting for the exact completion callback correlation; no repeated spawn";return;}
            if(vehicle_reference_code_!=0||!resolved){reject_vehicle(vehicle_reference_code_==1?"callback-reference-timeout":"callback-reference-refused","Exact Task-correlated vehicle reference unavailable; adapter code="+std::to_string(vehicle_reference_code_)+"; physical creation may have occurred");return;}
            vehicle_reference_source_="exact-task-callback";
        }
        if(!valid(resolved)){reject_vehicle("entity-does-not-exist","Returned vehicle reference does not resolve to an existing entity");return;}
        if(!(port_.call("IS_ENTITY_A_VEHICLE",{resolved.lo,resolved.hi})[0]&0xff)){reject_vehicle("wrong-entity-type","Returned entity exists but is not a vehicle");return;}
        vehicle_actual_model_=port_.call("GET_ENTITY_MODEL",{resolved.lo,resolved.hi})[0];if(vehicle_actual_model_!=model_){reject_vehicle("wrong-model","Returned vehicle model does not match the requested full64 key");return;}
        const auto p=slot_value<Vec3>(port_.call("GET_ENTITY_COORDS",{resolved.lo,resolved.hi,1}));
        if(!finite(p)||distance(p,target_)>15.f){reject_vehicle("position-mismatch","Created vehicle position did not match the requested area; no reposition/delete attempted");return;}
        spawned_=resolved;shutdown_task();confirmed_=1;finish(!stopping_,stopping_?"Spawn finished after stop request; vehicle retained; no cancellation claimed":"Vehicle entity/model/position readbacks matched via "+vehicle_reference_source_+"; ownership and save persistence unverified");
    }
    template<std::size_t N>bool begin_task(const ScriptWrapper& wrapper,const std::array<std::uint64_t,N>& args,std::uint64_t now){success_seen_=false;stable_reads_=last_task_status_=0;last_fault_id_=0;last_fault_observed_=false;vehicle_result_words_={};vehicle_result_observed_=false;vehicle_failure_.clear();vehicle_actual_model_=vehicle_reference_deadline_=0;vehicle_reference_source_="none";vehicle_track_code_=vehicle_reference_code_=-1;result_entity_={};candidate_entity_={};item_result_=candidate_item_=0;
        if(!task_->begin(wrapper,args,[this](std::uint64_t object){return observe(object);},now,30000,30000))return false;
        if(mode_==Mode::Vehicle&&hooks_.vehicle_track&&hooks_.vehicle_reference&&hooks_.vehicle_forget){vehicle_tracked_task_=task_->object();vehicle_track_code_=hooks_.vehicle_track(vehicle_tracked_task_,model_);}
        return true;}
    TaskObservation observe(std::uint64_t object){
        const bool vehicle=mode_==Mode::Vehicle;const auto expected=vehicle?qualification_.vehicle_task_type:qualification_.item_task_type;const auto name=vehicle?0xdc358b8fu:kItemTaskName,handle=vehicle?0xafau:kItemTaskToken,layout=vehicle?0x00030020u:kItemTaskLayout;
        std::uint64_t type{},base{};std::uint32_t actual_name{},actual_handle{},actual_layout{},closed{},base_name{},base_handle{};std::uint8_t status{};auto read=hooks_.read;
        if(!read||!read(object,&type,8)||type!=expected||!read(type+0x18,&actual_name,4)||actual_name!=name||!read(type+0x1c,&actual_handle,4)||actual_handle!=handle||!read(type+0x70,&actual_layout,4)||actual_layout!=layout||!read(type+0x34,&closed,4)||closed!=0x8000002f||!read(type+0x20,&base,8)||!read(base+0x18,&base_name,4)||base_name!=0x478e07d0||!read(base+0x1c,&base_handle,4)||base_handle!=0x8000002e||!read(object+0x12,&status,1))return {TaskObservation::State::Refused,"Task type/layout/address mismatch"};
        last_task_status_=status;if(status<=4)return {};if(status==6||status==7){if(qualification_.task_fault_id_verified)last_fault_observed_=read(object+0xc,&last_fault_id_,4);if(vehicle)forget_vehicle_task();return {TaskObservation::State::Failed,std::string(status==6?"Task status6 canceled":"Task status7 faulted")+(last_fault_observed_?"; published error identifier="+hex(last_fault_id_):"; error identifier unavailable")};}if(status!=5)return {TaskObservation::State::Refused,"Unknown Task status"};if(!success_seen_){success_seen_=true;return {};}
        if(vehicle){vehicle_result_observed_=read(object+0x20,vehicle_result_words_.data(),sizeof(vehicle_result_words_));Entity result{};if(!read(object+0x28,&result,sizeof(result)))return {TaskObservation::State::Refused,"Vehicle entity result unreadable"};if(result.lo==candidate_entity_.lo&&result.hi==candidate_entity_.hi)++stable_reads_;else{candidate_entity_=result;stable_reads_=1;}result_entity_=result;}
        else{std::uint32_t result{};if(!read(object+0x20,&result,4))return {TaskObservation::State::Refused,"Item int result unreadable"};if(result==candidate_item_)++stable_reads_;else{candidate_item_=result;stable_reads_=1;}item_result_=result;}
        return stable_reads_>=2?TaskObservation{TaskObservation::State::Complete,"Deferred stable typed result; gameplay readback still required"}:TaskObservation{};
    }
    void next_weapon(std::uint64_t now){
        if(weapon_index_>=weapon_keys_.size()){if(weapon_unconfirmed()){stage_="checking-deferred-inventory";weapon_sweep_deadline_=(std::min)(deadline_,now+5000);weapon_sweep_cursor_=0;message_="All catalogue keys visited; final read-only inventory sweep; no duplicate grant requests";}else finish(rejected_==0,"Weapon catalogue traversal finished; only actual inventory getters count as granted");return;}
        const auto key=weapon_keys_[weapon_index_];auto& result=weapon_outcomes_[weapon_index_];if(!(port_.call("IS_WEAPON_VALID",{key})[0]&0xff)){result.state="invalid";++rejected_;++weapon_index_;return;}if(has_weapon(key)){result.state="already-owned";++skipped_;++weapon_index_;return;}
        const auto args=item_arguments(player_,key);result.attempted=true;result.state="submitted";if(!begin_task({1794606036,kItemProgram,qualification_.item_wrapper_offset,9,true,true},args,now)){result.state="request-refused";++rejected_;finish(false,task_->message());return;}stage_="giving-weapon";message_="Weapon item Task pinned for "+hex(key)+"; waiting for inventory readback";
    }
    void sweep_weapons(std::uint64_t now){
        // At most eight read-only getters per callback, with a single shared
        // grace period. Completed Tasks are already unpinned; never regrant.
        if(now>=weapon_sweep_deadline_){finish(false,"Weapon catalogue traversal finished; bounded final inventory sweep expired; absent entries remain unconfirmed");return;}
        unsigned reads=0;while(weapon_sweep_cursor_<weapon_outcomes_.size()&&reads<8){auto& row=weapon_outcomes_[weapon_sweep_cursor_++];if(row.state!="pending-readback")continue;++reads;if(has_weapon(row.key)){row.state="confirmed";++confirmed_;}}
        if(weapon_sweep_cursor_<weapon_outcomes_.size())return;
        weapon_sweep_cursor_=0;if(!weapon_unconfirmed()||now>=weapon_sweep_deadline_){finish(rejected_==0&&!weapon_unconfirmed(),"Weapon catalogue traversal finished; final inventory sweep complete; absent entries remain unconfirmed, not repeated");return;}next_poll_=now+500;
    }
};
}
