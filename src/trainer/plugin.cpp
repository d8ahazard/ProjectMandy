// Project Mandy - original offline trainer plugin. No renderer or game assets are bundled.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "trainer_model.hpp"
#include "sandbox_native.hpp"
#include "sandbox_observation.hpp"
#include "gameplay_controls_hud.hpp"
#include "sandbox_test_target.hpp"
#include "super_jump.hpp"
#include "power_session.hpp"
#include "air_dash.hpp"
#include "diagnostic_action_lease.hpp"
#include "air_steering.hpp"
#include "vehicle_hop.hpp"
#include "player_transform.hpp"
#include "animal_loadout.hpp"
#include "force_blast_native.hpp"
#include "../features/spawn_host_adapter.hpp"
#include "json.hpp"
#include "appearance_qualification.hpp"
#include "outfit_preview.hpp"
#include "appearance_watch.hpp"
#include "appearance_persistence.hpp"
#include "appearance_context.hpp"
#include "scene_actor_census.hpp"
#include "selective_preview.hpp"
#include "reply_outbox.hpp"
#include "garment_catalog.hpp"
#include "body_detail.hpp"
#include "native_subject_profile.hpp"
#include "wardrobe_flow.hpp"
#include "wardrobe_recovery.hpp"
#include "wardrobe_ownership.hpp"
#include "targeted_clothing.hpp"
#include "npc_wardrobe.hpp"
#include "player_wardrobe.hpp"
#include "actor_target.hpp"
#include "menu_input.hpp"
#include "input_capture_lease.hpp"
#include "menu_layout.hpp"
#include "trainer_stats.hpp"
#include "native_menu_view.hpp"
#include "native_menu_command.hpp"
#include "native_trainer_input.hpp"
#include "prepared_wardrobe_input.hpp"
#include "trainer_native_requests.hpp"
#include "feature_job_gate.hpp"
#include "menu_presentation.hpp"
#include "composition_port.hpp"
#include "composition_assets.hpp"
#include "wardrobe_source_preflight.hpp"
#include "mandy_composition.hpp"
#include "replacement_composition.hpp"
#include "composition_session.hpp"
#include "clothing_leaf_port.hpp"
#include "feature_qualification.hpp"
#include "armor_runtime.hpp"
#include "runtime_status.hpp"
#include "startup_catalog_gate.hpp"
#include "../features/vehicle_reference_status.hpp"
#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <memory>
#include <set>

namespace {
using namespace mandy;
const HostApi* host{};
char module_anchor;
MenuInput menu_input;InputCapturePublisher input_capture;
MenuLayout menu_layout;std::uint64_t layout_save_due{};
TrainerStats trainer_stats;NativeTrainerRequests native_menu_requests;MenuTextInput menu_search;bool details_open{};
NativeMenuView native_menu_view;bool native_menu_view_error_logged{};
NativeMenuCommands native_menu_commands;
NativeMenuTree native_menu_tree;NativeTrainerInput native_menu_input;
bool native_trainer_enabled{};std::atomic<unsigned> native_input_mode{};
std::atomic<std::uint64_t> native_script_clock{};
std::atomic<std::uint64_t> native_published_terminal{};
std::uint64_t native_observed_command{};std::uint32_t native_observed_state{},native_observed_flags{};
std::uint64_t native_menu_generation{1},native_context_poll{};bool native_tree_dirty{true};
std::uint64_t native_actor_epoch{1};bool prepared_wardrobe_installed{};std::uint32_t native_context_caps{UINT32_MAX};
Entity native_context_actor{};std::uint64_t native_context_model{};std::string native_context_catalog,native_context_replacement;
void native_menu_changed(){native_tree_dirty=true;++native_menu_generation;}
struct NativeOperationOwner {NativeCommandOwner owner{NativeCommandOwner::None};std::uint64_t id{};std::string token,action;bool desired{};};
std::optional<NativeOperationOwner> native_operation_owner;
std::uint64_t native_menu_inflight{},native_menu_deadline{};
bool native_menu_failed{};
std::uint32_t catalog_phase{},catalog_items{},stats_revision{};std::string catalog_epoch;
WardrobePublicationGate wardrobe_publication;
std::filesystem::path home;
std::unique_ptr<HostPort> native;
std::unique_ptr<Trainer> trainer;
std::atomic<bool> trainer_input_ready{};
bool launch_catalog_required{},launch_catalog_install_attempted{},launch_catalog_install_failed{};
bool launch_catalog_ack_written{},launch_catalog_released{};
StartupCatalogInputGate launch_catalog_inputs;
StartupCatalogGate launch_catalog_state{StartupCatalogGate::Ready};
std::filesystem::path launch_catalog_directory;std::string launch_catalog_nonce,launch_catalog_message;
bool catalog_display_authorized(){return (!launch_catalog_required||launch_catalog_state==StartupCatalogGate::Ready)&&!launch_catalog_install_failed;}
std::unique_ptr<NativeSandboxPort> sandbox_port;
std::unique_ptr<SandboxController> sandbox_controller;
std::unique_ptr<NativeSandboxObservationPort> sandbox_observation_port;std::unique_ptr<SandboxObserver> sandbox_observer;
std::unique_ptr<NativeSuperJumpPort> super_jump_port;std::unique_ptr<SuperJumpController> super_jump_controller;
std::unique_ptr<NativeAirSteeringPort> air_steering_port;std::unique_ptr<AirSteeringController> air_steering_controller;
std::unique_ptr<NativeAirDashPort> air_dash_port;std::unique_ptr<AirDashController> air_dash_controller;
std::unique_ptr<NativeVehicleHopPort> vehicle_hop_port;std::unique_ptr<VehicleHopController> vehicle_hop_controller;
std::unique_ptr<NativePlayerRecreationPort> player_transform_port;std::unique_ptr<PlayerTransformController> player_transform_controller;
std::unique_ptr<NativeAnimalLoadout> animal_loadout;
AnimalLoadoutStatus animal_loadout_archived;
std::set<std::pair<std::uint64_t,std::uint64_t>> animal_loadout_attempted;
Entity animal_loadout_queued_actor{};std::uint64_t animal_loadout_queued_model{},animal_loadout_queued_correlation{},animal_loadout_resume_at{},animal_loadout_seen_transform{};
bool animal_loadout_queued{};std::string animal_loadout_notice{"No compatible loadout requested"};

std::uint64_t player_transform_original_model{},vehicle_hop_resume_at{},player_transform_resume_at{},force_blast_resume_at{},sandbox_resume_at{};
DiagnosticActionLease diagnostic_action_lease;
bool diagnostic_hold_dispatch{};
std::unique_ptr<NativeForceBlastPort> force_blast_port;std::unique_ptr<ForceBlastController> force_blast_controller;
bool force_blast_requires_equipped{};
SandboxKeyboard sandbox_keyboard;SandboxHotkeys sandbox_hotkeys;std::atomic<bool> sandbox_hotkeys_enabled{};SandboxQualification sandbox_qualification_cache;SpawnHostQualification spawn_qualification_cache;
// Gameplay-thread target qualification is published as a tiny HUD snapshot.
// The renderer never queries collision, entities or mutable probe state.
std::atomic<unsigned> sandbox_target_preview{};
std::atomic<std::uint64_t> sandbox_target_preview_until{};
std::atomic<std::uint64_t> sandbox_pad_deadline{};std::atomic<bool> sandbox_last_pad{};
std::string sandbox_notice;std::uint64_t sandbox_notice_until{};
PowerSession power_session;
std::unique_ptr<HostSpawnAdapter> sandbox_spawn_adapter;std::unique_ptr<SpawnController> sandbox_spawner;
std::set<std::pair<std::uint64_t,std::uint64_t>> sandbox_owned_entities;
std::atomic<bool> sandbox_input_capture{};std::uint64_t sandbox_process_token{},sandbox_spawn_sequence{};
std::unique_ptr<OutfitPreview> preview;
ReplacementProfile selected_replacement=default_mandy_profile();
bool replacement_redirect{},replacement_startup_pending{},replacement_startup_redirect{},replacement_startup_dispatch{};
std::uint64_t replacement_startup_until{},replacement_startup_poll{},replacement_startup_stable{};
bool keep_selected_look{}; // Requested policy, distinct from qualified native readback.
CompositionSession replacement_outfit_baseline; // First actual wardrobe before this subject's replacement.
Entity replacement_startup_player{};
std::filesystem::path replacement_profile_file;
std::unique_ptr<SelectivePreview> selective;
std::unique_ptr<GarmentController> garments;GarmentCatalog garment_catalog;
std::unique_ptr<GarmentController> body_detail;std::uint32_t body_detail_actual{};bool body_detail_observed{};std::string body_detail_requested{"none"};
std::unique_ptr<WardrobeFlow> wardrobe_flow;bool wardrobe_flow_job{},flow_body_phase{};
std::unique_ptr<TargetedClothingBatch> targeted_clothing;
struct ClothingRemoveFunctions {std::uint32_t(*capability)();int(*begin)(std::uint64_t,std::uint32_t,std::uint32_t);std::uint32_t(*observe)();int(*finish)(std::uint32_t);};
ClothingRemoveFunctions remove_api{};
std::unique_ptr<CompositionPort> composition_port;
PhysicalJasonBodyLane physical_male_lane;
std::optional<ActorTargetSnapshot> npc_actor_binding;
std::unique_ptr<CompositionPort> npc_port;std::unique_ptr<CompositionController> npc_recovery;
std::unique_ptr<ClothingLeafController> npc_leaf;std::unique_ptr<GarmentController> npc_body;
std::unique_ptr<TargetedClothingBatch> npc_clothing;std::unique_ptr<NpcWardrobeSession> npc_wardrobe;
std::unique_ptr<NpcWardrobeSession> player_jason_wardrobe;bool player_jason_job{};
std::unique_ptr<OriginalWardrobe> npc_original,player_original;
bool npc_body_phase{};std::optional<CompositionSubject> npc_leaf_before;
std::unique_ptr<CompositionController> composition_controller;
std::unique_ptr<ClothingLeafController> clothing_leaf;
ClothingLeafFunctions leaf_api;bool wardrobe_leaf_job{};std::optional<CompositionSubject> leaf_before;
std::shared_ptr<CompositionCatalogueAssets> composition_assets;
std::vector<CompositionPart> replacement_source_parts;
std::optional<ReplacementProfile> pending_replacement_profile;
bool mandy_clothes_job{},mandy_clothes_verified{},mandy_preflight_active{},mandy_preflight_cancel{};std::optional<CompositionSubject> mandy_preflight_before;std::string mandy_clothes_message{"Mandy-with-clothes candidate not started"};
CompositionSession composition_session;std::optional<CompositionPlan> wardrobe_plan;
std::unique_ptr<ReplyOutbox> reply_outbox;std::array<bool,4> deferred_commit_logged{};bool request_claim_logged{};
FeatureQualification feature_qualification;std::string feature_receipt_text,feature_catalogue_text,feature_job_id,feature_job_action;bool feature_job_pending{};
std::optional<CompositionSubject> armor_identity_before;
std::optional<CompositionSubject> armor_profile_identity_before;
AppearanceWatch appearance_watch;
std::unique_ptr<SceneActorCensus> scene_census;bool scene_census_callback{},scene_census_enabled{};std::uint64_t scene_census_due{};
std::unique_ptr<AppearancePersistence> persistence;AppearanceContextObservation persistence_context;std::uint64_t persistence_context_due{};
std::uint64_t user_intent_epoch{},preview_intent_epoch{},keep_intent_epoch{},wardrobe_intent_epoch{},body_intent_epoch{},armor_intent_epoch{};
bool record_appearance_intent(std::uint64_t epoch,bool enable);
json::Value status();
struct DeferredTravel {CompositionSubject subject;Vec3 target;bool ground{};int lower_mode{};};std::optional<DeferredTravel> deferred_travel;std::string deferred_travel_message;
bool explicit_appearance_action(const std::string& id){return id=="replacement.preserve.vicki"||id=="replacement.restoreoutfit"||id=="replacement.vicki"||id=="mandy.apply"||id=="mandy.skin"||id=="mandy.skinrestore"||id=="mandy.skinjason"||id=="mandy.preset"||id=="mandy.restore"||id=="mandy.preview"||id=="mandy.keepclothes"||id=="mandy.bodyon"||id=="mandy.bodyoff"||id=="mandy.identity"||id=="wardrobe.preview"||id=="wardrobe.apply"||id=="wardrobe.clear"||id=="wardrobe.reset"||id=="wardrobe.restore"||id=="armor.apply"||id=="armor.equip";}

bool watch_attempt_active{};
std::array<std::uint32_t,4> watched_identity_states{};
std::string research_id,last_reply_id,last_ui_id;
std::string wardrobe_id,last_wardrobe_reply_id;std::uint64_t wardrobe_revision{};
WardrobeRequest wardrobe_query;bool wardrobe_gameplay_pending{},wardrobe_model_job{};std::string wardrobe_job_id;WardrobeRequest wardrobe_job;
std::unique_ptr<WardrobeSourcePreflight> wardrobe_provider;
std::vector<CompositionChoice> wardrobe_frozen_choices;
bool wardrobe_provider_wrapped{},wardrobe_provider_dispatched{},wardrobe_provider_job_finished{},wardrobe_provider_job_verified{},wardrobe_provider_intent_recorded{};

struct IdentityApplyAttempt {std::uint64_t sequence{},low{};std::uint32_t high{},before{},after{};int code{-1};bool called{},selector_checked{};std::string phase{"No identity apply attempted"};};
IdentityApplyAttempt identity_attempt;
struct CapsRefreshTiming {std::uint64_t count{},last_us{},total_us{},max_us{};};
CapsRefreshTiming caps_refresh_timing;
struct ReceiptPhaseTiming {PhaseTiming identity,read,parse;} wardrobe_receipt_timing;
RuntimeClockProbe runtime_clock_probe;
std::uint64_t sequence{};
constexpr unsigned Toggle=1,Up=2,Down=4,Left=8,Right=16,Select=32,Back=64;

std::string read_file(const std::filesystem::path& p,std::uintmax_t limit=65536) {
    std::error_code ec;auto n=std::filesystem::file_size(p,ec);if(ec||n>limit)return {};
    std::ifstream f(p,std::ios::binary);if(!f)return {};std::string text(static_cast<std::size_t>(n),'\0');f.read(text.data(),static_cast<std::streamsize>(n));return f?text:std::string{};
}
void write_blob(const std::filesystem::path& p,const std::string& text) {
    auto tmp=p;tmp+=L".part";
    std::ofstream f(tmp,std::ios::binary|std::ios::trunc);if(!f)throw std::runtime_error("Cannot write private transport file");
    f.write(text.data(),static_cast<std::streamsize>(text.size()));f.close();if(!f)throw std::runtime_error("Cannot flush private transport file");
    if(!MoveFileExW(tmp.c_str(),p.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))throw std::runtime_error("Cannot commit private transport file: Win32 "+std::to_string(GetLastError()));
}
void write_file(const std::filesystem::path& p,const json::Value& value) {write_blob(p,json::dump(value)+'\n');}
std::string field(const json::Value& v,const char* name) { auto* x=v.get(name);return x?x->text():std::string{}; }
std::uint64_t process_creation_token(){FILETIME created{},exited{},kernel{},user{};if(!GetProcessTimes(GetCurrentProcess(),&created,&exited,&kernel,&user))return 0;return(static_cast<std::uint64_t>(created.dwHighDateTime)<<32)|created.dwLowDateTime;}
CompositionFunctions composition_functions(){
    CompositionFunctions out{};const auto module=GetModuleHandleW(L"ProjectMandyHost.dll");if(!module)return out;
    out.capability=reinterpret_cast<decltype(out.capability)>(GetProcAddress(module,"pm_composition_capability"));
    out.replacement_rows=reinterpret_cast<decltype(out.replacement_rows)>(GetProcAddress(module,"pm_composition_replacement_rows_v3"));
    out.prepare_replacement=reinterpret_cast<decltype(out.prepare_replacement)>(GetProcAddress(module,"pm_prepare_replacement_identity_v3"));
    out.lookup=reinterpret_cast<decltype(out.lookup)>(GetProcAddress(module,"pm_composition_lookup"));
    out.lookup_batch=reinterpret_cast<decltype(out.lookup_batch)>(GetProcAddress(module,"pm_composition_lookup_batch"));
    out.selected_capture=reinterpret_cast<decltype(out.selected_capture)>(GetProcAddress(module,"pm_capture_selected_appearance"));
    out.owned_observe=reinterpret_cast<decltype(out.owned_observe)>(GetProcAddress(module,"pm_observe_owned_appearance"));
    out.targeted_capture=reinterpret_cast<decltype(out.targeted_capture)>(GetProcAddress(module,"pm_capture_targeted_sources"));
    out.capture=reinterpret_cast<decltype(out.capture)>(GetProcAddress(module,"pm_composition_capture_v2"));
    out.prepare=reinterpret_cast<decltype(out.prepare)>(GetProcAddress(module,"pm_prepare_composition_v2"));
    out.matches=reinterpret_cast<decltype(out.matches)>(GetProcAddress(module,"pm_composition_matches_v2"));
    out.definitions=reinterpret_cast<decltype(out.definitions)>(GetProcAddress(module,"pm_composition_definitions"));
    out.replace=reinterpret_cast<decltype(out.replace)>(GetProcAddress(module,"pm_replace_composition"));
    out.release=reinterpret_cast<decltype(out.release)>(GetProcAddress(module,"pm_release_composition"));
    out.prepare_body=reinterpret_cast<decltype(out.prepare_body)>(GetProcAddress(module,"pm_prepare_composition_body_v2"));
    out.attached=reinterpret_cast<decltype(out.attached)>(GetProcAddress(module,"pm_composition_attached"));
    out.abandon_attached=reinterpret_cast<decltype(out.abandon_attached)>(GetProcAddress(module,"pm_abandon_attached_composition"));
    out.prepare_restore=reinterpret_cast<decltype(out.prepare_restore)>(GetProcAddress(module,"pm_prepare_composition_restore"));
    out.recovery_matches=reinterpret_cast<decltype(out.recovery_matches)>(GetProcAddress(module,"pm_composition_recovery_matches"));
    out.mandy_capability=reinterpret_cast<decltype(out.mandy_capability)>(GetProcAddress(module,"pm_mandy_composition_capability"));
    out.prepare_mandy=reinterpret_cast<decltype(out.prepare_mandy)>(GetProcAddress(module,"pm_prepare_composition_mandy_v2"));
    out.source_bytes=reinterpret_cast<decltype(out.source_bytes)>(GetProcAddress(module,"pm_composition_source_bytes_v2"));
    out.profile_epoch=reinterpret_cast<decltype(out.profile_epoch)>(GetProcAddress(module,"pm_composition_profile_epoch_v3"));
    out.observe_metadata_batch=reinterpret_cast<decltype(out.observe_metadata_batch)>(GetProcAddress(module,"pm_composition_metadata_observe_v3"));
    out.source_lookup=reinterpret_cast<decltype(out.source_lookup)>(GetProcAddress(module,"pm_composition_source_lookup_v2"));
    out.source_diagnostic=reinterpret_cast<decltype(out.source_diagnostic)>(GetProcAddress(module,"pm_composition_source_diagnostic_v2"));
    out.template_capability=reinterpret_cast<decltype(out.template_capability)>(GetProcAddress(module,"pm_composition_template_capability_v2"));
    out.template_resolve=reinterpret_cast<decltype(out.template_resolve)>(GetProcAddress(module,"pm_composition_template_resolve_v2"));return out;
}
ClothingLeafFunctions clothing_leaf_functions(){
    ClothingLeafFunctions out{};const auto module=GetModuleHandleW(L"ProjectMandyHost.dll");if(!module)return out;
    out.capability=reinterpret_cast<decltype(out.capability)>(GetProcAddress(module,"pm_clothing_leaf_capability"));
    out.prepare=reinterpret_cast<decltype(out.prepare)>(GetProcAddress(module,"pm_prepare_clothing_leaf"));
    out.owned=reinterpret_cast<decltype(out.owned)>(GetProcAddress(module,"pm_clothing_leaf_owned"));
    out.definitions=reinterpret_cast<decltype(out.definitions)>(GetProcAddress(module,"pm_clothing_leaf_definitions"));
    out.merge=reinterpret_cast<decltype(out.merge)>(GetProcAddress(module,"pm_merge_clothing_leaf"));
    out.verified=reinterpret_cast<decltype(out.verified)>(GetProcAddress(module,"pm_clothing_leaf_verified"));
    out.attached=reinterpret_cast<decltype(out.attached)>(GetProcAddress(module,"pm_clothing_leaf_attached"));
    out.release=reinterpret_cast<decltype(out.release)>(GetProcAddress(module,"pm_release_clothing_leaf"));
    out.abandon=reinterpret_cast<decltype(out.abandon)>(GetProcAddress(module,"pm_abandon_clothing_leaf"));return out;
}
bool identity_apply_available();
void log(std::string text);
std::uint64_t appearance_qualification_type_current(bool require_selective=false) {
    if(!host||!host->game_build)return 0;
    FILETIME created{},exited{},kernel{},user{};
    if(!GetProcessTimes(GetCurrentProcess(),&created,&exited,&kernel,&user))return 0;
    const auto timestamp=(static_cast<std::uint64_t>(created.dwHighDateTime)<<32)|created.dwLowDateTime;
    const auto receipt=read_file(home/L"appearance_qualification.json");
    if(require_selective&&!appearance_selective_qualified(receipt,GetCurrentProcessId(),timestamp,host->game_build())){
        wchar_t experimental[4]{};
        if(!appearance_selective_candidate(receipt,GetCurrentProcessId(),timestamp,host->game_build())||
           GetEnvironmentVariableW(L"PROJECT_MANDY_EXPERIMENTAL",experimental,4)!=1||experimental[0]!=L'1'||!identity_apply_available())return 0;
    }
    return appearance_qualified_type(receipt,GetCurrentProcessId(),timestamp,host->game_build());
}
bool wardrobe_candidate_current(){
    if(!host||!host->game_build)return false;FILETIME created{},exited{},kernel{},user{};
    std::uint32_t build{},pid{};
    {ScopedPhaseTiming timing(wardrobe_receipt_timing.identity);
        if(!GetProcessTimes(GetCurrentProcess(),&created,&exited,&kernel,&user))return false;
        build=host->game_build();pid=GetCurrentProcessId();}
    const auto timestamp=(static_cast<std::uint64_t>(created.dwHighDateTime)<<32)|created.dwLowDateTime;
    std::string receipt;{ScopedPhaseTiming timing(wardrobe_receipt_timing.read);receipt=read_file(home/L"appearance_qualification.json");}
    ScopedPhaseTiming timing(wardrobe_receipt_timing.parse);
    return appearance_wardrobe_candidate(receipt,pid,timestamp,build);
}
void poll_feature_files(){
    if(!trainer||trainer->features().active()||trainer->owned_armor().active())return;
    // The initial read-only snapshot may arrive while F4 is already open.
    // Subsequent replacements keep the existing closed-menu boundary.
    if(catalog_display_authorized()&&(!launch_catalog_required||launch_catalog_install_attempted)&&(feature_catalogue_text.empty()||!trainer->open())){
        const auto catalog=read_file(home/L"feature_catalogue.json",1048576);if(!catalog.empty()&&catalog!=feature_catalogue_text&&!trainer->features().active()&&!trainer->weapon_selection_pending()&&!trainer->owned_armor().active()&&!trainer->armor_profile().active()){
            struct Selection{CatalogueKind kind;const char* id;std::uint64_t key;std::uint32_t state;};std::array<Selection,3> selections{{{CatalogueKind::Weapon,"weapons.item",0,0},{CatalogueKind::Vehicle,"vehicle.item",0,0},{CatalogueKind::Armor,"armor.item",0,0}}};
            for(auto& selection:selections)if(const auto* entry=trainer->features().catalogue().at(selection.kind,static_cast<std::size_t>(trainer->number(selection.id)))){selection.key=entry->key;selection.state=entry->state;}
            feature_catalogue_text=catalog;const bool loaded=trainer->load_feature_catalogue(catalog);
            if(loaded)for(const auto& selection:selections){const auto entries=trainer->features().catalogue().entries(selection.kind);for(std::size_t index=0;index<entries.size();++index)if(entries[index]->key==selection.key&&entries[index]->state==selection.state){trainer->set_number(selection.id,static_cast<double>(index));break;}}
            log(std::string("Feature catalogue ")+(loaded?"loaded: ":"refused: ")+trainer->features().message());
        }
    }
    const auto receipt=read_feature_receipt(home/L"feature_qualification.json");if(receipt==feature_receipt_text)return;feature_receipt_text=receipt;feature_qualification={};trainer->update_control_qualification(false,false);trainer->update_cheat_capabilities({});
    if(!host||!host->game_build)return;const auto parsed=feature_process_receipt(receipt,GetCurrentProcessId(),process_creation_token(),host->game_build());if(!parsed.valid){log("Feature process qualification absent/refused; no thunk prepared");return;}
    feature_qualification=parsed.features;trainer->update_control_qualification(parsed.features.player_damage_verified,parsed.features.weather_verified);feature_qualification.item_wrapper_verified=false;feature_qualification.vehicle_wrapper_verified=false;
    trainer->update_cheat_capabilities({parsed.features.native_profile_verified&&parsed.features.no_reload_verified,parsed.features.native_profile_verified&&parsed.features.stamina_verified,parsed.features.native_profile_verified&&parsed.features.weapon_ammo_verified&&parsed.features.weapon_selection_verified});
    wchar_t value[4]{};const bool vehicle=GetEnvironmentVariableW(L"SHVI_EXPERIMENTAL_VEHICLE",value,4)==1&&value[0]==L'1';
    value[0]=0;const bool experimental=GetEnvironmentVariableW(L"PROJECT_MANDY_EXPERIMENTAL",value,4)==1&&value[0]==L'1';
    if(parsed.features.item_wrapper_verified&&experimental){auto module=GetModuleHandleW(L"ProjectMandyHost.dll");using Capability=std::uint32_t(*)();using Prepare=std::uint32_t(*)(std::uint64_t);auto capability=module?reinterpret_cast<Capability>(GetProcAddress(module,"pm_item_thunk_capability")):nullptr;auto prepare=module?reinterpret_cast<Prepare>(GetProcAddress(module,"pm_item_thunk_prepare")):nullptr;
        if(capability&&prepare&&capability()==1){feature_qualification.item_wrapper_offset=prepare(parsed.program);feature_qualification.item_wrapper_verified=feature_qualification.item_wrapper_offset!=0;}
    }
    if(parsed.features.vehicle_wrapper_verified&&vehicle&&experimental){auto module=GetModuleHandleW(L"ProjectMandyHost.dll");using Capability=std::uint32_t(*)();using Prepare=std::uint32_t(*)(std::uint64_t);auto capability=module?reinterpret_cast<Capability>(GetProcAddress(module,"pm_vehicle_thunk_capability")):nullptr;auto prepare=module?reinterpret_cast<Prepare>(GetProcAddress(module,"pm_vehicle_thunk_prepare")):nullptr;
        if(capability&&prepare&&capability()==1){feature_qualification.vehicle_wrapper_offset=prepare(parsed.program);feature_qualification.vehicle_wrapper_verified=feature_qualification.vehicle_wrapper_offset!=0;}}
    log("Feature profile loaded; item_adapter="+std::to_string(feature_qualification.item_wrapper_verified)+" offset="+std::to_string(feature_qualification.item_wrapper_offset)+" vehicle="+std::to_string(feature_qualification.vehicle_wrapper_verified));
}
bool feature_work_active(){return trainer->vehicle_control_pending()||trainer->features().active()||trainer->weapon_selection_pending()||trainer->owned_armor().active()||trainer->armor_profile().active();}
void begin_feature_job(const std::string& action,bool activated,bool accepted,bool was_busy){
    if(activated&&accepted&&(action=="sandbox.hold"||action=="sandbox.noclip"||action=="sandbox.free_camera")){trainer->show(false);sandbox_resume_at=GetTickCount64()+250;}
    if(!new_feature_job(action,activated,accepted,was_busy,feature_work_active(),feature_job_pending))return;
    feature_job_id=std::to_string(GetCurrentProcessId())+"-feature-"+std::to_string(++sequence);feature_job_action=action;feature_job_pending=true;
}
json::Value weapon_grant_status(bool detailed){
    const auto& feature=trainer->features();json::Value::Array rows;
    if(detailed)for(const auto& row:feature.weapon_outcomes())rows.emplace_back(json::Value::Object{{"key",std::to_string(row.key)},{"attempted",row.attempted},{"state",row.state},{"task_status",static_cast<int>(row.task_status)},{"task_result",std::to_string(row.task_result)}});
    return json::Value::Object{{"attempted",static_cast<int>(feature.weapon_attempted())},{"unconfirmed",static_cast<int>(feature.weapon_unconfirmed())},{"unattempted",static_cast<int>(feature.weapon_unattempted())},{"outcomes",rows},{"scope","Last weapon grant traversal; inventory-filter readback only, not carry/use or save persistence proof"}};
}
json::Value weapon_audit_status(bool detailed){
    const auto& feature=trainer->features();json::Value::Array rows;
    if(detailed)for(const auto& row:feature.weapon_audit_outcomes())rows.emplace_back(json::Value::Object{
        {"key",std::to_string(row.key)},{"reads",static_cast<int>(row.reads)},{"stable_reads",static_cast<int>(row.stable_reads)},{"present",row.present},{"state",row.state}});
    const auto player=feature.weapon_audit_player();
    return json::Value::Object{{"complete",feature.weapon_audit_complete()},{"owned",static_cast<int>(feature.weapon_audit_owned())},
        {"absent",static_cast<int>(feature.weapon_audit_absent())},{"unsettled",static_cast<int>(feature.weapon_audit_unsettled())},
        {"player_lo",std::to_string(player.lo)},{"player_hi",std::to_string(player.hi)},
        {"model",std::to_string(feature.weapon_audit_model())},{"persona",std::to_string(feature.weapon_audit_persona())},{"outcomes",rows},
        {"scope","Read-only current-player inventory; three agreeing reads per key; no grants or creation Tasks; absence is not grant eligibility"}};
}
json::Value weapon_swap_status(){
    const auto* swap=trainer->features().weapon_swap();
    if(!swap)return json::Value::Object{{"available",false}};
    json::Value::Array guid;for(const auto word:swap->guid())guid.emplace_back(std::to_string(word));const auto player=swap->player();
    return json::Value::Object{{"active",swap->active()},{"verified",swap->verified()},{"stage",swap->stage()},{"message",swap->message()},
        {"player_lo",std::to_string(player.lo)},{"player_hi",std::to_string(player.hi)},{"model",std::to_string(swap->model())},
        {"persona",std::to_string(swap->persona())},{"inventory_id",std::to_string(swap->inventory())},
        {"old_key",std::to_string(swap->old_key())},{"selected_key",std::to_string(swap->selected_key())},{"guid",guid},{"transaction",swap->transaction()},
        {"removal_submitted",swap->removal_submitted()},{"new_inventory_verified",swap->new_inventory_verified()},
        {"old_inventory_restored",swap->old_inventory_restored()},{"old_ammo_restored",swap->old_ammo_restored()},
        {"old_selection_restored",swap->old_selection_restored()},{"recovery_pending",swap->recovery_pending()},
        {"scope","Last explicit same-class replacement; exact runtime GUID, one removal and independent inventory/equip readback; best-effort recovery is reported separately"}};
}
json::Value vehicle_reference_status(){
    const auto& feature=trainer->features();const auto entity=feature.spawned_vehicle();json::Value::Object diagnostics;
    using Stats=pm::features::vehicle::ReferenceStats;using Read=std::uint32_t(*)(Stats*,std::uint32_t);
    const auto module=GetModuleHandleW(L"ProjectMandyHost.dll");const auto read=module?reinterpret_cast<Read>(GetProcAddress(module,"pm_vehicle_reference_stats")):nullptr;Stats stats{};
    if(read&&read(&stats,sizeof(stats))==sizeof(stats)&&stats.version==1){
        diagnostics={{"callbacks",std::to_string(stats.callbacks)},{"callbacks_with_tracked",std::to_string(stats.callbacks_with_tracked)},{"entry_matches",std::to_string(stats.entry_matches)},{"entry_map_refused",std::to_string(stats.entry_map_refused)},{"entry_task_mismatch",std::to_string(stats.entry_task_mismatch)},{"entry_type_refused",std::to_string(stats.entry_type_refused)},{"stamp_refused",std::to_string(stats.stamp_refused)},{"observations",std::to_string(stats.observations)},{"copier_calls",std::to_string(stats.copier_calls)},{"copier_scope_matches",std::to_string(stats.copier_scope_matches)},{"copier_callsite_matches",std::to_string(stats.copier_callsite_matches)},{"copier_type_matches",std::to_string(stats.copier_type_matches)},{"track_calls",std::to_string(stats.track_calls)},{"tls_refused",std::to_string(stats.tls_refused)},
            {"last_creation",std::to_string(stats.last_creation)},{"last_physical",std::to_string(stats.last_physical)},{"last_map_code",std::to_string(stats.last_map_code)},{"last_map_handle",std::to_string(stats.last_map_handle)},{"last_mapped_task",std::to_string(stats.last_mapped_task)},{"last_tracked_task",std::to_string(stats.last_tracked_task)},{"last_gc_group",std::to_string(stats.last_gc_group)},{"last_copier_return_rva",std::to_string(stats.last_copier_return)},{"last_copier_bytes",std::to_string(stats.last_copier_bytes)},
            {"domain_refused",std::to_string(stats.domain_refused)},{"ambiguous_domains",std::to_string(stats.ambiguous_domains)},{"last_domain_code",std::to_string(stats.last_domain_code)},{"last_domain_mask",std::to_string(stats.last_domain_mask)},{"last_selected_gc",std::to_string(stats.last_selected_gc)}};
    }
    return json::Value::Object{{"source",feature.vehicle_reference_source()},{"track_code",feature.vehicle_track_code()},{"reference_code",feature.vehicle_reference_code()},{"entity_low",std::to_string(entity.lo)},{"entity_high",std::to_string(entity.hi)},{"diagnostics",diagnostics},{"scope","Exact managed Task callback correlation only; raw Task result is retained separately"}};
}
void finish_feature_job(){
    if(!feature_job_pending||trainer->vehicle_control_pending()||trainer->features().active()||trainer->weapon_selection_pending()||trainer->owned_armor().active()||trainer->armor_profile().active())return;
    if(vehicle_control_action(feature_job_action)){
        const auto& reply=trainer->vehicle_control_result();native_menu_commands.complete_owned(NativeCommandOwner::Feature,feature_job_id,reply.verified,true,reply.message);reply_outbox->publish_feature_result(json::dump(json::Value::Object{{"id",feature_job_id},{"ok",reply.ok},{"completed",true},{"operation",feature_job_action},{"message",reply.message},{"submitted",reply.submitted},{"verified",reply.verified},{"token",std::to_string(reply.token)},{"resources_released",true}})+'\n');feature_job_pending=false;trainer->set_feature_transport_busy(reply_outbox->feature_pending());return;
    }
    if(feature_job_action=="armor.profile"){const auto& armor=trainer->armor_profile();native_menu_commands.complete_owned(NativeCommandOwner::Feature,feature_job_id,armor.protective_verified(),true,armor.message());reply_outbox->publish_feature_result(json::dump(json::Value::Object{{"id",feature_job_id},{"ok",armor.protective_verified()},{"completed",true},{"operation",feature_job_action},{"stage",armor.stage()},{"message",armor.message()},{"protective_verified",armor.protective_verified()},{"prior_override",std::to_string(armor.prior_override())},{"current_override",std::to_string(armor.current_override())},{"restoration_receipt_held",armor.held()},{"resources_released",true}})+'\n');feature_job_pending=false;trainer->set_feature_transport_busy(reply_outbox->feature_pending());return;}
    if(feature_job_action=="armor.equip"){const auto& armor=trainer->owned_armor();native_menu_commands.complete_owned(NativeCommandOwner::Feature,feature_job_id,armor.protective_verified(),true,armor.message());if(armor.equipped_verified())record_appearance_intent(armor_intent_epoch,false);reply_outbox->publish_feature_result(json::dump(json::Value::Object{{"id",feature_job_id},{"ok",armor.protective_verified()},{"completed",true},{"operation",feature_job_action},{"stage",armor.stage()},{"message",armor.message()},{"equipped_verified",armor.equipped_verified()},{"protective_verified",armor.protective_verified()},{"transaction",armor.transaction()},{"resources_released",true}})+'\n');feature_job_pending=false;trainer->set_feature_transport_busy(reply_outbox->feature_pending());return;}
    const auto& feature=trainer->features();const bool selection=feature_job_action.starts_with("weapons.select.");const auto okay=selection?trainer->weapon_selection_verified():feature.verified();
    native_menu_commands.complete_owned(NativeCommandOwner::Feature,feature_job_id,okay,feature.task_object()==0,selection?trainer->weapon_selection_message():feature.message());
    const auto confirmed=feature_job_action=="weapons.audit"?feature.weapon_audit_owned():feature_job_action=="weapons.replace"?static_cast<std::size_t>(okay):feature.confirmed();
    reply_outbox->publish_feature_result(json::dump(json::Value::Object{
        {"id",feature_job_id},{"ok",okay},{"completed",true},{"operation",feature_job_action},{"message",selection?trainer->weapon_selection_message():feature.message()},
        {"confirmed",static_cast<int>(confirmed)},{"skipped",static_cast<int>(feature.skipped())},{"rejected",static_cast<int>(feature.rejected())},
        {"last_task_status",static_cast<int>(feature.last_task_status())},{"fault_id_observed",feature.last_fault_id_observed()},{"published_fault_id",std::to_string(feature.last_fault_id())},
        {"vehicle_result_observed",feature.vehicle_result_observed()},{"vehicle_word20",std::to_string(feature.vehicle_result_words()[0])},
        {"vehicle_word28",std::to_string(feature.vehicle_result_words()[1])},{"vehicle_word30",std::to_string(feature.vehicle_result_words()[2])},
        {"vehicle_failure",feature.vehicle_failure()},{"vehicle_actual_model",std::to_string(feature.vehicle_actual_model())},{"vehicle_reference",vehicle_reference_status()},
        {"weapon_grants",weapon_grant_status(true)},{"weapon_audit",weapon_audit_status(true)},{"weapon_swap",weapon_swap_status()},
        {"resources_released",feature.task_object()==0}})+'\n');
    feature_job_pending=false;trainer->set_feature_transport_busy(reply_outbox->feature_pending());
}
void log(std::string text) { if(host&&host->log)host->log(("Project Mandy: "+text).c_str()); }
void archive_animal_loadout(Entity current){
    if(animal_loadout&&(!current||!sandbox_same(animal_loadout->status().actor,current))){
        animal_loadout_archived=animal_loadout->status();animal_loadout_archived.active=false;
        animal_loadout_archived.message+="; archived after actor handoff; no owned Task/resources and no repeated installer";
        animal_loadout.reset();
    }
    if(animal_loadout_queued&&!sandbox_same(animal_loadout_queued_actor,current)){animal_loadout_queued=false;animal_loadout_notice="Unsubmitted attack-loadout request cancelled after actor handoff";}
}
ActionResult queue_animal_loadout(std::uint64_t now,std::uint64_t correlation){
    if(!native||!trainer||!feature_qualification.native_profile_verified||!feature_qualification.animal_loadout_verified)return {false,"No exact current-process animal model/loadout mapping is qualified"};
    if(player_transform_controller&&player_transform_controller->active())return {false,"Wait for player-model cleanup before restoring attacks"};
    const auto actor=slot_value<Entity>(native->call("PLAYER_PED_ID",{}));
    if(!actor)return {false,"Current player is unavailable"};
    const auto model=native->call("GET_ENTITY_MODEL",{actor.lo,actor.hi})[0];archive_animal_loadout(actor);
    if(!feature_qualification.animal_loadouts.contains(model))return {false,"This model has no exact installed and registered animal attack-loadout mapping"};
    if(animal_loadout_queued||(animal_loadout&&animal_loadout->status().submitted&&!animal_loadout->status().verified)||animal_loadout_attempted.contains({actor.lo,actor.hi}))return {false,"The captured actor already has one loadout intent; uncertain or completed installation is not repeated"};
    animal_loadout_queued_actor=actor;animal_loadout_queued_model=model;animal_loadout_queued_correlation=correlation;
    animal_loadout_resume_at=now+250;animal_loadout_queued=true;animal_loadout_notice="Compatible model attack loadout queued once after menu release";trainer->show(false);
    return {true,animal_loadout_notice};
}

void publish_ui(UiCommit kind,const json::Value& value) {
    auto data=json::dump(value)+'\n';if(kind==UiCommit::Status)reply_outbox->publish_status(std::move(data));
    else if(!reply_outbox->publish_reply(std::move(data)))log("Previous action reply remains queued; it was not overwritten or reexecuted");
}
struct PMStatus { std::uint32_t size,version,mode,installed,wardrobe_verified,coverage_verified;std::uint64_t lucia_requests,mandy_requests,remapped,fallback; };
json::Value appearance_status() {
    auto module=GetModuleHandleW(L"ProjectMandyHost.dll");
    using Get=std::uint32_t(*)(PMStatus*,std::uint32_t);
    auto fn=module?reinterpret_cast<Get>(GetProcAddress(module,"pm_get_appearance_status")):nullptr;
    PMStatus s{};s.size=sizeof(s);
    if(!fn||!fn(&s,sizeof(s)))return json::Value::Object{{"installed",false},{"summary","Appearance host adapter not installed"}};
    return json::Value::Object{{"installed",s.installed!=0},{"mode",static_cast<int>(s.mode)},
        {"visual_replacement_verified",false},
        {"wardrobe_verified",s.wardrobe_verified!=0},{"coverage_verified",s.coverage_verified!=0},
        {"lucia_requests",std::to_string(s.lucia_requests)},{"mandy_requests",std::to_string(s.mandy_requests)},
        {"remapped",std::to_string(s.remapped)},{"fallback",std::to_string(s.fallback)}};
}
ActionResult appearance_mode(int mode) {
    auto module=GetModuleHandleW(L"ProjectMandyHost.dll");
    using Set=int(*)(std::uint32_t);
    auto fn=module?reinterpret_cast<Set>(GetProcAddress(module,"pm_set_appearance_mode")):nullptr;
    if(!fn)return {false,"Appearance host adapter not installed"};
    int code=fn(static_cast<std::uint32_t>(mode));
    if(code!=0)return {false,"Appearance mode refused by host: "+std::to_string(code)};
    return {true,mode==2?"Experimental model alias requested; Mandy face/body/hair are not verified":"Appearance mode requested: "+std::to_string(mode)};
}
bool identity_apply_available() {
    if(!host||!host->entity_ptr)return false;
    auto module=GetModuleHandleW(L"ProjectMandyHost.dll");using Capability=std::uint32_t(*)();
    auto merge=module?reinterpret_cast<Capability>(GetProcAddress(module,"pm_identity_merge_capability")):nullptr;
    return merge&&GetProcAddress(module,"pm_merge_identity_kit")&&merge()==1;
}
std::string identity_apply_text(){
    if(!identity_attempt.sequence)return identity_attempt.phase;
    char text[320];std::snprintf(text,sizeof(text),"Identity apply #%llu key=0x%08X state=0x%08X desc=0x%016llX:0x%08X code=%d called=%u selector=0x%08X->0x%08X; %s",
        static_cast<unsigned long long>(identity_attempt.sequence),static_cast<std::uint32_t>(identity_attempt.low),static_cast<std::uint32_t>(identity_attempt.low>>32),
        static_cast<unsigned long long>(identity_attempt.low),identity_attempt.high,identity_attempt.code,identity_attempt.called?1u:0u,identity_attempt.before,identity_attempt.after,identity_attempt.phase.c_str());return text;
}
bool identity_apply_refused(const char* reason){identity_attempt.phase=reason;log(identity_apply_text());return false;}
bool apply_identity(Entity ped,OutfitDescriptor descriptor) {
    const auto attempt_sequence=identity_attempt.sequence+1;identity_attempt={};identity_attempt.sequence=attempt_sequence;identity_attempt.low=descriptor.low;identity_attempt.high=descriptor.high;
    if(!identity_apply_available()||!native->available("_GET_PERSCHAR_OUTFIT"))return identity_apply_refused("Host capability or outfit getter unavailable");
    const auto player=native->call("GET_PLAYER_INDEX",{})[0];
    if(static_cast<std::uint32_t>(native->call("VI_GET_PLAYER_CHARACTER_HASH",{player})[0])!=0xd058819f)return identity_apply_refused("Current logical character is not Lucia");
    const auto current=slot_value<Entity>(native->call("PLAYER_PED_ID",{}));
    if(current.lo!=ped.lo||current.hi!=ped.hi||!(native->call("DOES_ENTITY_EXIST",{ped.lo,ped.hi})[0]&0xff)||!(native->call("IS_ENTITY_A_PED",{ped.lo,ped.hi})[0]&0xff))return identity_apply_refused("Current player entity changed or is invalid");
    const auto before=static_cast<std::uint32_t>(native->call("_GET_PERSCHAR_OUTFIT",{0xd058819f})[0]);
    identity_attempt.before=before;auto* object=host->entity_ptr(&ped);if(!object)return identity_apply_refused("CPed resolution failed");
    using Apply=int(*)(std::uint64_t,std::uint64_t,std::uint32_t);
    auto module=GetModuleHandleW(L"ProjectMandyHost.dll");auto apply=module?reinterpret_cast<Apply>(GetProcAddress(module,"pm_merge_identity_kit")):nullptr;
    if(!apply)return identity_apply_refused("Merge export is unavailable");
    const int code=apply(reinterpret_cast<std::uintptr_t>(object),descriptor.low,descriptor.high);
    identity_attempt.called=true;identity_attempt.code=code;
    const auto after=static_cast<std::uint32_t>(native->call("_GET_PERSCHAR_OUTFIT",{0xd058819f})[0]);
    identity_attempt.after=after;identity_attempt.selector_checked=true;
    if(before!=after)return identity_apply_refused("Logical outfit selector changed; no guessed restoration attempted");
    identity_attempt.phase=code==0?"Host accepted merge; selected-state/visual confirmation still required":"Host refused merge";log(identity_apply_text());
    return code==0;
}
std::optional<GarmentSubjectProfile> physical_male_profile(const CompositionSubject* selected=nullptr){
    const bool enabled=trainer&&trainer->toggled("mandy.physicalmale");
    if(!enabled)return physical_male_lane.capture(false,false,nullptr);
    const bool qualified=wardrobe_candidate_current()&&composition_port&&composition_port->passive_qualified();
    if(!qualified)return physical_male_lane.capture(true,false,nullptr);
    if(selected)return physical_male_lane.capture(true,true,selected);
    const auto current=composition_port->capture_selected();return physical_male_lane.capture(true,true,current?&*current:nullptr);
}
std::optional<CompositionSubject> player_wardrobe_capture(){
    if(!composition_port)return {};
    return mandy::capture_player_wardrobe([](){return composition_port->capture_selected();},[](){return composition_port->capture_targeted();},[](){return composition_port->capture_owned_sources();});
}
BodySubjectKind current_body_kind(){
    if(!native||!native->available("GET_ENTITY_MODEL"))return BodySubjectKind::Unsupported;
    const auto ped=slot_value<Entity>(native->call("PLAYER_PED_ID",{}));if(!ped)return BodySubjectKind::Unsupported;
    const auto player=native->call("GET_PLAYER_INDEX",{})[0];const auto model=native->call("GET_ENTITY_MODEL",{ped.lo,ped.hi})[0];const auto canonical=body_subject_kind(static_cast<std::uint32_t>(native->call("VI_GET_PLAYER_CHARACTER_HASH",{player})[0]),model);
    if(model==default_vicki_profile().model){
        const auto selected=composition_port?composition_port->observe_selected():std::nullopt;
        return selected_replacement.id=="vicki"&&persistence&&selected&&selected->persona==0xd058819f&&selected->model==model&&persistence->matches_selected_core(*selected)?BodySubjectKind::Female:BodySubjectKind::Unsupported;
    }
    if(!trainer||!trainer->toggled("mandy.physicalmale")){physical_male_lane.capture(false,false,nullptr);return canonical;}
    if(model==0xfbf1dae41545b75dull)return physical_male_profile()?BodySubjectKind::Male:BodySubjectKind::Unsupported;
    return canonical;
}
WardrobeBodyTag current_wardrobe_body(){
    const auto body=current_body_kind();return body==BodySubjectKind::Female?WardrobeBodyTag::Female:body==BodySubjectKind::Male?WardrobeBodyTag::Male:WardrobeBodyTag::Unknown;
}
GarmentSubjectProfile current_profile(bool body){
    if(body){const auto physical=physical_male_profile();if(physical)return *physical;}
    const auto kind=current_body_kind();const auto ped=slot_value<Entity>(native->call("PLAYER_PED_ID",{}));if(!ped||kind==BodySubjectKind::Unsupported)return {};
    if(kind==BodySubjectKind::Male){auto profile=jason_subject_profile(true);if(body)profile.allowed_changes={{kJasonBodyDetailKey,kJasonBodyDetailState}};return profile;}
    auto profile=female_body_detail_profile(native->call("GET_ENTITY_MODEL",{ped.lo,ped.hi})[0],true);
    if(body&&composition_port){const auto current=composition_port->capture_selected();if(!current||current->model!=profile.model||current->persona!=profile.persona)return {};
        auto marker=[&](std::uint32_t key){return std::any_of(current->parts.begin(),current->parts.end(),[&](const auto& part){return part.key==key&&part.state==0x44e21c90;});};
        if(!((marker(0xda41b1ae)&&marker(0x806b7d17)&&marker(0x2d338191))||(marker(0x144e6ee3)&&marker(0x492eee75)&&marker(0x07d27af3))))return {};
        profile.protected_parts.clear();for(const auto& part:current->parts)if(part.kind!=CompositionKind::Clothing&&part.key!=kBodyDetailKey)profile.protected_parts.push_back({part.key,part.state});
    }
    if(!body){profile.provider_model=0x95460bfdb3907738ull;profile.provider_selector=0xefe7506b;profile.provider_model_name=0xd7c0cdff;profile.allowed_changes.clear();for(auto part:GarmentCatalog::known)profile.allowed_changes.push_back({part.key,part.state});}return profile;
}
std::uint32_t clothing_policy(std::uint32_t key,std::uint32_t state){const auto kind=current_body_kind();bool allowed=false;if(kind==BodySubjectKind::Female)for(auto pair:GarmentCatalog::known)allowed|=pair.key==key&&pair.state==state;if(kind==BodySubjectKind::Male)for(auto pair:GarmentCatalog::male)allowed|=pair.key==key&&pair.state==state;if(!allowed)return 0;using Policy=std::uint32_t(*)(std::uint32_t,std::uint32_t);auto module=GetModuleHandleW(L"ProjectMandyHost.dll");auto policy=module?reinterpret_cast<Policy>(GetProcAddress(module,"pm_clothing_policy")):nullptr;return policy?policy(key,state):0;}
std::uint32_t current_body_policy(std::uint32_t key,std::uint32_t state){const auto kind=current_body_kind();if(!((kind==BodySubjectKind::Female&&key==kBodyDetailKey&&state==kBodyDetailState)||(kind==BodySubjectKind::Male&&key==kJasonBodyDetailKey&&state==kJasonBodyDetailState)))return 0;using Policy=std::uint32_t(*)(std::uint32_t,std::uint32_t);auto module=GetModuleHandleW(L"ProjectMandyHost.dll");auto fn=module?reinterpret_cast<Policy>(GetProcAddress(module,"pm_body_detail_policy")):nullptr;return fn?fn(key,state):0;}
bool clothing_ready(){
    wchar_t consent[4]{};if(GetEnvironmentVariableW(L"PROJECT_MANDY_EXPERIMENTAL",consent,4)!=1||consent[0]!=L'1'||!host->entity_ptr||!wardrobe_candidate_current())return false;auto module=GetModuleHandleW(L"ProjectMandyHost.dll");using Cap=std::uint32_t(*)();
    auto merge=module?reinterpret_cast<Cap>(GetProcAddress(module,"pm_clothing_merge_capability")):nullptr;auto remove=module?reinterpret_cast<Cap>(GetProcAddress(module,"pm_clothing_remove_capability")):nullptr;
    return merge&&remove&&merge()==1&&remove()==1&&GetProcAddress(module,"pm_clothing_policy")&&GetProcAddress(module,"pm_merge_clothing_kit")&&GetProcAddress(module,"pm_remove_clothing_kit");
}
void* garment_ped(Entity target){
    if(current_body_kind()==BodySubjectKind::Unsupported)return nullptr;
    const auto current=slot_value<Entity>(native->call("PLAYER_PED_ID",{}));if(!current||current.lo!=target.lo||current.hi!=target.hi||!native->call("DOES_ENTITY_EXIST",{target.lo,target.hi})[0])return nullptr;return host->entity_ptr(&target);
}
GarmentSubmission clothing_submit(Entity target,std::uint64_t low,std::uint32_t high,bool remove){
    if(!clothing_ready())return GarmentSubmission::Refused;void* ped=garment_ped(target);if(!ped)return GarmentSubmission::Refused;auto module=GetModuleHandleW(L"ProjectMandyHost.dll");int result=1;
    if(remove){using Remove=int(*)(std::uint64_t,std::uint32_t,std::uint32_t);auto fn=reinterpret_cast<Remove>(GetProcAddress(module,"pm_remove_clothing_kit"));result=fn(reinterpret_cast<std::uintptr_t>(ped),static_cast<std::uint32_t>(low),static_cast<std::uint32_t>(low>>32));}
    else{using Merge=int(*)(std::uint64_t,std::uint64_t,std::uint32_t);auto fn=reinterpret_cast<Merge>(GetProcAddress(module,"pm_merge_clothing_kit"));result=fn(reinterpret_cast<std::uintptr_t>(ped),low,high);}
    return result==0?GarmentSubmission::Accepted:result==6?GarmentSubmission::Uncertain:GarmentSubmission::Refused;
}
bool body_detail_ready(){
    wchar_t consent[4]{};if(GetEnvironmentVariableW(L"PROJECT_MANDY_EXPERIMENTAL",consent,4)!=1||consent[0]!=L'1'||!host->entity_ptr||!wardrobe_candidate_current())return false;
    auto module=GetModuleHandleW(L"ProjectMandyHost.dll");using Cap=std::uint32_t(*)();auto capability=module?reinterpret_cast<Cap>(GetProcAddress(module,"pm_body_detail_capability")):nullptr;
    if(!capability||capability()!=1||!GetProcAddress(module,"pm_merge_body_detail")||!GetProcAddress(module,"pm_remove_body_detail")||!native->available("GET_ENTITY_MODEL"))return false;
    const auto explicit_cap=reinterpret_cast<Cap>(GetProcAddress(module,"pm_body_recipe_capability"));
    const auto ped=slot_value<Entity>(native->call("PLAYER_PED_ID",{}));return ped&&current_body_kind()!=BodySubjectKind::Unsupported&&
        explicit_cap&&explicit_cap()==1&&GetProcAddress(module,"pm_prepare_body_recipe")&&GetProcAddress(module,"pm_body_recipe_matches")&&
        GetProcAddress(module,"pm_body_recipe_definition_present")&&GetProcAddress(module,"pm_merge_body_recipe")&&GetProcAddress(module,"pm_release_body_recipe");
}
void observe_body_detail(){
    body_detail_observed=false;if(!native->available_hash(kSelectedKitStateNative))return;const auto ped=slot_value<Entity>(native->call("PLAYER_PED_ID",{}));
    if(!ped||!(native->call("DOES_ENTITY_EXIST",{ped.lo,ped.hi})[0]&0xff)||!(native->call("IS_ENTITY_A_PED",{ped.lo,ped.hi})[0]&0xff))return;
    body_detail_actual=selected_kit_state(*native,ped,current_body_kind()==BodySubjectKind::Male?kJasonBodyDetailKey:kBodyDetailKey);body_detail_observed=true;
}
GarmentSubmission body_detail_submit(Entity target,std::uint64_t low,std::uint32_t high,bool remove){
    if(!body_detail_ready())return GarmentSubmission::Refused;auto* ped=garment_ped(target);if(!ped)return GarmentSubmission::Refused;auto module=GetModuleHandleW(L"ProjectMandyHost.dll");int code=1;
    if(remove){using Remove=int(*)(std::uint64_t,std::uint32_t,std::uint32_t);auto fn=reinterpret_cast<Remove>(GetProcAddress(module,"pm_remove_body_detail"));code=fn(reinterpret_cast<std::uintptr_t>(ped),static_cast<std::uint32_t>(low),static_cast<std::uint32_t>(low>>32));}
    else{using Merge=int(*)(std::uint64_t,std::uint64_t,std::uint32_t);auto fn=reinterpret_cast<Merge>(GetProcAddress(module,"pm_merge_body_recipe"));code=fn(reinterpret_cast<std::uintptr_t>(ped),low,high);}
    return code==0?GarmentSubmission::Accepted:code==6?GarmentSubmission::Uncertain:GarmentSubmission::Refused;
}
bool appearance_busy_without_persistence() {return (wardrobe_provider&&(wardrobe_provider->active()||wardrobe_provider->held()))||(player_jason_wardrobe&&player_jason_wardrobe->blocks_other_actions())||(npc_wardrobe&&npc_wardrobe->session())||(clothing_leaf&&(clothing_leaf->active()||clothing_leaf->held()))||mandy_preflight_active||preview->active()||selective->active()||(garments&&garments->active())||(body_detail&&body_detail->active())||(wardrobe_flow&&wardrobe_flow->active())||(composition_controller&&(composition_controller->active()||composition_controller->lease_held()));}
bool appearance_busy(){return (sandbox_controller&&sandbox_controller->active())||appearance_busy_without_persistence()||(persistence&&persistence->held());}
AppearanceIntentFunctions intent_functions(){
    AppearanceIntentFunctions out;const auto module=GetModuleHandleW(L"ProjectMandyHost.dll");if(!module)return out;
    out.capability=reinterpret_cast<decltype(out.capability)>(GetProcAddress(module,"pm_appearance_intent_capability"));
    out.capture=reinterpret_cast<decltype(out.capture)>(GetProcAddress(module,"pm_capture_appearance_intent"));
    out.original=reinterpret_cast<decltype(out.original)>(GetProcAddress(module,"pm_appearance_intent_original"));
    out.prepare=reinterpret_cast<decltype(out.prepare)>(GetProcAddress(module,"pm_prepare_appearance_intent"));
    out.matches=reinterpret_cast<decltype(out.matches)>(GetProcAddress(module,"pm_appearance_intent_matches"));
    out.discard=reinterpret_cast<decltype(out.discard)>(GetProcAddress(module,"pm_release_appearance_intent"));return out;
}
json::Value scene_census_status(){
    if(!scene_census||!scene_census_enabled)return json::Value::Object{{"coverage","diagnostic-off"},{"message","Set PROJECT_MANDY_SCENE_CENSUS=1 on the next launch for passive discovery; clone writes remain unqualified"},{"mutation_authorized",false}};
    const auto& observed=scene_census->status();const auto coverage=observed.coverage==SceneCensusCoverage::Complete?"complete-sample":observed.coverage==SceneCensusCoverage::Truncated?"truncated":observed.coverage==SceneCensusCoverage::Changed?"changing":"unavailable";
    return json::Value::Object{{"coverage",coverage},{"total",observed.total},{"observed",static_cast<int>(observed.observed)},{"ready_candidates",static_cast<int>(observed.ready)},
        {"refused",static_cast<int>(observed.refused)},{"queue_overflow",static_cast<int>(observed.overflow)},{"sample",std::to_string(observed.sample)},{"message",observed.reason},
        {"mutation_authorized",false},{"scope","Passive SDK pool sample, at most256 peds/32 qualified candidates; not camera ownership, lifetime pin, or global cutscene coverage"}};
}
void initialize_scene_census(){
    wchar_t enabled[4]{};scene_census_enabled=GetEnvironmentVariableW(L"PROJECT_MANDY_SCENE_CENSUS",enabled,4)==1&&enabled[0]==L'1';
    auto callbacks=scene_sdk_census_adapter(host,[]{return scene_census_callback&&persistence&&persistence->enabled()&&!persistence->held();},process_creation_token,{},
        [](std::span<const SceneActorRequest> requests,std::span<SceneActorObservation> observations){
            if(requests.size()!=observations.size()||requests.size()>32||!native->available("GET_ENTITY_MODEL"))return false;
            std::array<std::uint64_t,32> peds{};std::array<std::uint32_t,32> handles{},indices{};std::uint32_t count=0;
            for(std::size_t i=0;i<requests.size();++i){observations[i]={};const auto& request=requests[i];auto entity=request.entity;
                if(request.process!=process_creation_token()||reinterpret_cast<std::uintptr_t>(host->entity_ptr(&entity))!=request.ped)continue;
                // Model is only a cheap discovery filter. It never issues a ticket.
                const auto model=native->call("GET_ENTITY_MODEL",{entity.lo,entity.hi})[0];if(model!=0x6b13b6b43f959856ull&&model!=0x95460bfdb3907738ull)continue;
                indices[count]=static_cast<std::uint32_t>(i);peds[count]=request.ped;handles[count]=static_cast<std::uint32_t>(entity.lo);++count;
            }
            if(!count)return true;
            using Observe=int(*)(const void*,const void*,std::uint32_t,void*);const auto fn=reinterpret_cast<Observe>(GetProcAddress(GetModuleHandleW(L"ProjectMandyHost.dll"),"pm_observe_appearance_actors"));
            std::array<pm::appearance::composition::ActorObservation,32> values{};if(!fn||fn(peds.data(),handles.data(),count,values.data()))return false;
            for(std::uint32_t i=0;i<count;++i){const auto& value=values[i];const auto& request=requests[indices[i]];auto entity=request.entity;
                if(!value.ticket||!value.markers||!value.qualification_epoch||value.handle!=handles[i]||reinterpret_cast<std::uintptr_t>(host->entity_ptr(&entity))!=request.ped)continue;
                observations[indices[i]]={{request.process,entity,value.handle},request.ped,value.model,value.ticket,value.qualification_epoch,value.persona,value.selector,true};
            }return true;
        });
    scene_census=std::make_unique<SceneActorCensus>(std::move(callbacks));
}
json::Value persistence_status(){
    if(!persistence)return json::Value::Object{{"enabled",false},{"stage","unavailable"}};
    const auto observation=composition_port?composition_port->observation_diagnostic():CompositionPort::ObservationDiagnostic{};
    json::Value::Array parts;for(const auto& p:persistence->desired().parts)parts.emplace_back(json::Value::Object{
        {"key",std::to_string(p.key)},{"requested_state",std::to_string(p.requested_state)},{"selected_state",std::to_string(p.state)},{"category",std::to_string(p.category)}});
    return json::Value::Object{{"enabled",persistence->enabled()},{"suspended",persistence->suspended()},{"current_selection_verified",persistence->verified()},{"observed_at_host_ms",std::to_string(persistence->observed_at())},
        {"resources_held",persistence->held()},{"provider_pending",persistence->provider_pending()},{"provider_resources_held",persistence->provider_resources_held()},{"revision",std::to_string(persistence->revision())},{"user_epoch",std::to_string(persistence->epoch())},
        {"observation",json::Value::Object{{"stage",static_cast<int>(observation.stage)},{"native_code",observation.native_code},{"source_code",observation.source_code},{"source_fallback",observation.source_fallback},{"basis",observation.basis},{"nonresident_parts",static_cast<int>(observation.nonresident)},{"source_read_us",std::to_string(observation.source_read.last_us)},{"metadata_read_us",std::to_string(observation.metadata_read.last_us)},{"count",static_cast<int>(observation.count)},{"invalid_key",std::to_string(observation.key)},{"process_matches_desired",observation.process_token==persistence->desired().process_token},{"model",std::to_string(observation.model)},{"persona",std::to_string(observation.persona)},{"selector",std::to_string(observation.selector)},{"reason",observation.reason}}},
        {"attempts",static_cast<int>(persistence->attempts())},{"stage",persistence->stage()},{"message",persistence->message()},
        {"desired_model",std::to_string(persistence->desired().model)},{"desired_persona",std::to_string(persistence->desired().persona)},{"desired_parts",parts},
        {"scope","Actual logical Lucia PLAYER_PED_ID, same registered base model and captured Mandy32 key/category set; actual variants retained. New active-player generations requalify; cutscene clones/custom models/story switches unqualified"},
        {"scene_actor_census",scene_census_status()},
        {"scene_actor_discovery",json::Value::Object{{"available",persistence_context.available},{"same_active_player",persistence_context.same_active_player},{"different_existing_actor",persistence_context.other_existing_actor},{"message",persistence_context.message},{"mutation_authorized",false}}},
        {"disk_resume_supported",false},{"visual_coverage_verified",false}};
}
bool record_appearance_intent(std::uint64_t epoch,bool enable){
    if((selected_replacement.id!="mandy"&&selected_replacement.id!="vicki")||!persistence||!epoch||(!enable&&!persistence->enabled()))return false;
    const auto current=composition_port?composition_port->observe_selected():std::nullopt;
    const bool accepted=current&&persistence->selected(*current,epoch,enable,GetTickCount64());
    trainer->set_auto_reapply(keep_selected_look);log(std::string("Desired appearance: ")+(accepted?"explicit selection captured; ":"not updated; ")+persistence->message());
    if(accepted){try{write_blob(home/L"appearance_intent.json",json::dump(persistence_status()));}catch(const std::exception& error){log(std::string("Intent metadata write failed; runtime authority retained: ")+error.what());}}
    return accepted;
}
std::optional<ActionResult> user_appearance_request(const std::string& id){
    // Recovery joins the old transaction; it is not a new appearance intent.
    if(id=="wardrobe.reset"&&wardrobe_gameplay_pending)return {};
    if(id=="teleport.unfreeze"&&deferred_travel){deferred_travel.reset();deferred_travel_message="Queued destination cancelled for player-release recovery";}
    if(id=="teleport.cancel"&&deferred_travel){deferred_travel.reset();deferred_travel_message="Queued travel cancelled; no relocation sent";return ActionResult{true,deferred_travel_message};}
    if(((persistence&&persistence->held())||(wardrobe_provider&&(wardrobe_provider->active()||wardrobe_provider->held())))&&(id=="teleport.waypoint"||id=="teleport.apply"||id=="teleport.applyground"||id=="teleport.restore"||id=="teleport.casino.approach"||id=="teleport.casino.inside"||id=="teleport.casino.roof")){
        if(!trainer->toggled("settings.experimental")||!feature_qualification.navigation_profile_verified)return ActionResult{false,"Queued travel is not qualified; no relocation sent"};
        const auto subject=composition_port->observe_selected();if(!subject)return ActionResult{false,"Actual player cannot be bound for queued travel"};
        Vec3 target{};const bool ground=id=="teleport.waypoint";
        if(ground){if(!native->available("IS_WAYPOINT_ACTIVE")||!native->available("_GET_WAYPOINT_COORDS")||!(native->call("IS_WAYPOINT_ACTIVE",{})[0]&0xff))return ActionResult{false,"Place a waypoint before queueing travel"};target=slot_value<Vec3>(native->call("_GET_WAYPOINT_COORDS",{}));}
        else if(id=="teleport.restore"){const auto saved=trainer->remembered_position();if(!saved)return ActionResult{false,"Remember a location first"};target=*saved;}
        else if(id.starts_with("teleport.casino.")){const auto roof=trainer->casino_roof();if(!roof)return ActionResult{false,"Set the casino roof marker first"};target=*roof;}
        else target={static_cast<float>(trainer->number("teleport.x")),static_cast<float>(trainer->number("teleport.y")),static_cast<float>(trainer->number("teleport.z"))};
        if(!std::isfinite(target.x)||!std::isfinite(target.y)||!std::isfinite(target.z))return ActionResult{false,"Queued destination is invalid"};
        deferred_travel=DeferredTravel{*subject,target,ground,id=="teleport.casino.inside"?1:id=="teleport.casino.approach"?2:0};if(persistence)persistence->yield_to_travel(GetTickCount64());
        if(wardrobe_provider&&(wardrobe_provider->active()||wardrobe_provider->held())){wardrobe_provider->cancel(GetTickCount64());if(wardrobe_provider_dispatched&&!wardrobe_provider_job_finished){if(wardrobe_flow_job&&wardrobe_flow)wardrobe_flow->cancel();else if(wardrobe_leaf_job&&clothing_leaf)clothing_leaf->cancel();else composition_controller->cancel();}}deferred_travel_message="Travel queued with this actual player and immutable destination; appearance ownership drains before relocation";return ActionResult{true,deferred_travel_message};
    }
    if(explicit_appearance_action(id)&&!replacement_startup_dispatch){replacement_startup_pending=false;replacement_startup_redirect=false;}
    if(!persistence||!explicit_appearance_action(id))return {};
    deferred_travel.reset();user_intent_epoch=persistence->user_requested();if(id=="armor.apply"||id=="armor.equip")armor_intent_epoch=user_intent_epoch;
    if(wardrobe_provider&&(wardrobe_provider->active()||wardrobe_provider->held())){
        wardrobe_provider->cancel(GetTickCount64());
        if(wardrobe_provider_dispatched&&!wardrobe_provider_job_finished){if(wardrobe_flow_job&&wardrobe_flow)wardrobe_flow->cancel();else if(wardrobe_leaf_job&&clothing_leaf)clothing_leaf->cancel();else if(composition_controller)composition_controller->cancel();}
        return ActionResult{false,"Your newer selection cancelled the previous wardrobe request; it was not queued or applied while source/gameplay cleanup drains. Select again when idle"};
    }
    if(persistence->held())return ActionResult{false,"Your selection cancelled stale restoration; it was not queued or applied while ownership drains. Recorded intent resumes after cleanup; select again to change it"};
    return {};
}
bool queued_appearance_request(){
    const auto raw=read_file(home/L"ui_request.json",32768);if(raw.empty())return false;
    try{const auto q=json::parse(raw,32768);return field(q,"action")=="activate"&&explicit_appearance_action(field(q,"value"));}catch(...){return false;}
}
void advance_deferred_travel(){
    if(!deferred_travel)return;
    if(!trainer->toggled("settings.experimental")){deferred_travel.reset();deferred_travel_message="Queued travel cancelled after experimental actions were disabled";return;}
    if((persistence&&persistence->held())||appearance_busy_without_persistence()||wardrobe_gameplay_pending||trainer->appearance_diagnostic_pending()||trainer->travel().active())return;
    const auto actual=composition_port->observe_selected();
    if(!actual||!same_subject(*actual,deferred_travel->subject)){deferred_travel.reset();deferred_travel_message="Queued travel's actual player changed; destination not applied to another actor";return;}
    const auto request=*deferred_travel;deferred_travel.reset();trainer->set_appearance_busy(appearance_busy());
    const auto result=trainer->start_queued_travel(request.target,request.ground,request.lower_mode);deferred_travel_message=result.message;log("Queued travel: "+result.message);
}
void advance_persistence(std::uint64_t now){
    if(!persistence)return;
    static std::uint64_t service_due{};
    if(!trainer->toggled("settings.experimental")&&persistence->enabled())persistence->disable();
    trainer->set_auto_reapply(keep_selected_look);
    if(!persistence->due(now)||now<service_due)return;service_due=now+500;
    const auto before=persistence->stage()+persistence->message();
    const bool busy=appearance_busy_without_persistence()||wardrobe_gameplay_pending||trainer->appearance_diagnostic_pending()||trainer->travel().active()||
        feature_job_pending||reply_outbox->feature_pending()||queued_appearance_request()||(deferred_travel&&!persistence->held());
    persistence->advance(now,busy);
    if(scene_census_enabled&&scene_census&&persistence->enabled()&&!busy&&!persistence->held()&&now>=scene_census_due){scene_census_due=now+2000;scene_census_callback=true;
        try{scene_census->poll(now,process_creation_token());}catch(...){log("Passive scene census refused; no actor mutation");}scene_census_callback=false;}
    trainer->set_auto_reapply(keep_selected_look);trainer->set_appearance_busy(appearance_busy());
    if(before!=persistence->stage()+persistence->message()){log("Appearance persistence: "+persistence->stage()+"; "+persistence->message());publish_ui(UiCommit::Status,status());}
}

std::optional<CompositionSubject> npc_identity(){
    if(!npc_actor_binding||!native||!wardrobe_candidate_current())return {};
    const auto actual=resolve_existing_jason(host,*native,process_creation_token());if(!actual||!same_actor_target(*actual,*npc_actor_binding))return {};
    const auto player=slot_value<Entity>(native->call("PLAYER_PED_ID",{}));if(player.lo==actual->entity.lo&&player.hi==actual->entity.hi)return {};
    CompositionSubject result;result.ped=actual->entity;result.model=actual->model;result.process_token=actual->process_token;result.persona=actual->persona;result.selector=actual->selector;return result;
}
bool npc_ready(){
    wchar_t consent[4]{};return GetEnvironmentVariableW(L"PROJECT_MANDY_EXPERIMENTAL",consent,4)==1&&consent[0]==L'1'&&
        wardrobe_candidate_current()&&npc_port&&npc_port->qualified()&&npc_identity().has_value();
}
std::uint64_t npc_ped(Entity target){
    const auto actual=npc_wardrobe?npc_wardrobe->capture():std::nullopt;
    if(!actual||actual->ped.lo!=target.lo||actual->ped.hi!=target.hi||!npc_actor_binding)return 0;
    const auto pointer=reinterpret_cast<std::uintptr_t>(host->entity_ptr(&target));return pointer==npc_actor_binding->ped?pointer:0;
}
GarmentBackend npc_body_backend(){
    GarmentBackend result;
    result.qualified=npc_ready;
    result.policy=[](auto key,auto state){return key==kJasonBodyDetailKey&&state==kJasonBodyDetailState?kJasonBodyDetailCategory:0u;};
    result.subject=[](){return npc_wardrobe?npc_wardrobe->body_profile():GarmentSubjectProfile{};};
    result.target_capture=[](){return npc_wardrobe?npc_wardrobe->target():std::nullopt;};
    result.merge=[](Entity target,OutfitDescriptor descriptor){
        const auto ped=npc_ped(target);if(!npc_ready()||!ped)return GarmentSubmission::Refused;
        using Fn=int(*)(std::uint64_t,std::uint64_t,std::uint32_t);const auto module=GetModuleHandleW(L"ProjectMandyHost.dll");const auto fn=module?reinterpret_cast<Fn>(GetProcAddress(module,"pm_merge_body_recipe")):nullptr;
        const int code=fn?fn(ped,descriptor.low,descriptor.high):1;return code==0?GarmentSubmission::Accepted:code==6?GarmentSubmission::Uncertain:GarmentSubmission::Refused;};
    result.remove=[](Entity target,auto key,auto state){
        const auto ped=npc_ped(target);if(!npc_ready()||!ped||key!=kJasonBodyDetailKey||state!=kJasonBodyDetailState)return GarmentSubmission::Refused;
        using Fn=int(*)(std::uint64_t,std::uint32_t,std::uint32_t);const auto module=GetModuleHandleW(L"ProjectMandyHost.dll");const auto fn=module?reinterpret_cast<Fn>(GetProcAddress(module,"pm_remove_body_detail")):nullptr;
        const int code=fn?fn(ped,key,state):1;return code==0?GarmentSubmission::Accepted:code==6?GarmentSubmission::Uncertain:GarmentSubmission::Refused;};
    result.prepare_direct=[](Entity target,const GarmentChange& change){
        const auto ped=npc_ped(target);if(!npc_ready()||!ped||change.key!=kJasonBodyDetailKey||change.state!=kJasonBodyDetailState)return GarmentDirectPreparation{};
        using Fn=int(*)(std::uint64_t,std::uint32_t,std::uint32_t,OutfitDescriptor*);const auto module=GetModuleHandleW(L"ProjectMandyHost.dll");const auto fn=module?reinterpret_cast<Fn>(GetProcAddress(module,"pm_prepare_body_recipe")):nullptr;
        OutfitDescriptor descriptor{};const int code=fn?fn(ped,change.key,change.state,&descriptor):1;
        return GarmentDirectPreparation{code==0?GarmentSubmission::Accepted:code==6?GarmentSubmission::Uncertain:GarmentSubmission::Refused,code==0?descriptor:OutfitDescriptor{}};};
    result.direct_descriptor_flags=0xff0f0002;
    result.direct_descriptor_valid=[](OutfitDescriptor descriptor,const GarmentChange& change){using Fn=std::uint32_t(*)(std::uint64_t,std::uint32_t,std::uint32_t,std::uint32_t);const auto module=GetModuleHandleW(L"ProjectMandyHost.dll");const auto fn=module?reinterpret_cast<Fn>(GetProcAddress(module,"pm_body_recipe_matches")):nullptr;return fn&&fn(descriptor.low,descriptor.high,change.key,change.state)==1;};
    result.preflight=[](OutfitDescriptor descriptor){using Fn=std::uint32_t(*)(std::uint64_t,std::uint32_t);const auto module=GetModuleHandleW(L"ProjectMandyHost.dll");const auto fn=module?reinterpret_cast<Fn>(GetProcAddress(module,"pm_body_recipe_definition_present")):nullptr;return fn&&fn(descriptor.low,descriptor.high)==1?std::string{}:std::string("Exact NPC body definition is unavailable; no merge");};
    result.release_direct=[](OutfitDescriptor descriptor){using Fn=int(*)(std::uint64_t,std::uint32_t);const auto module=GetModuleHandleW(L"ProjectMandyHost.dll");const auto fn=module?reinterpret_cast<Fn>(GetProcAddress(module,"pm_release_body_recipe")):nullptr;const int code=fn?fn(descriptor.low,descriptor.high):1;return code==0?GarmentSubmission::Accepted:code==6?GarmentSubmission::Uncertain:GarmentSubmission::Refused;};
    return result;
}
ActionResult npc_action(const std::string& action){
    if(!npc_wardrobe)return {false,"Existing-Jason NPC diagnostic is unavailable"};
    if(action=="jason.npc.status")return {true,std::string(npc_wardrobe->session()?"NPC target reserved; ":"NPC target idle; ")+npc_wardrobe->stage()+": "+npc_wardrobe->message()};
    if(action=="jason.npc.exit"){const bool accepted=npc_wardrobe->exit();if(accepted)npc_actor_binding.reset();trainer->set_appearance_busy(appearance_busy());return {accepted,npc_wardrobe->message()};}
    if(action=="jason.npc.reset"){const bool accepted=npc_wardrobe->reset(GetTickCount64(),[](){
        if(npc_leaf->recovery_pending()&&!npc_leaf->active()&&!npc_leaf->held())return npc_leaf->recover();
        return npc_recovery->recovery_pending()&&!npc_recovery->active()&&!npc_recovery->lease_held()&&npc_recovery->recover(GetTickCount64());
    });trainer->set_appearance_busy(appearance_busy());return {accepted,npc_wardrobe->message()};}
    if(action!="jason.npc.clear")return {false,"Unknown NPC diagnostic action"};
    if(!trainer->npc_wardrobe_lab()||appearance_busy()||wardrobe_gameplay_pending||trainer->appearance_diagnostic_pending()||trainer->features().active()||trainer->owned_armor().active()||trainer->armor_profile().active()||trainer->armor_profile().held()||trainer->travel().active())return {false,"NPC lab requires an idle, explicitly enabled diagnostic session"};
    if(!wardrobe_candidate_current()||!npc_port->qualified())return {false,"Current native/process qualification is unavailable"};
    std::string why;const auto actual=resolve_existing_jason(host,*native,process_creation_token(),&why);if(!actual)return {false,why};
    const auto player=slot_value<Entity>(native->call("PLAYER_PED_ID",{}));
    if(!player)return {false,"Wait for the active player before starting NPC research"};
    if(player.lo==actual->entity.lo&&player.hi==actual->entity.hi)return {false,"Jason is the active player; use Wardrobe for player clothing"};
    const auto module=GetModuleHandleW(L"ProjectMandyHost.dll");if(!module)return {false,"Native wardrobe host is unavailable"};
    remove_api={reinterpret_cast<decltype(remove_api.capability)>(GetProcAddress(module,"pm_clothing_remove_registered_capability")),reinterpret_cast<decltype(remove_api.begin)>(GetProcAddress(module,"pm_begin_clothing_remove")),reinterpret_cast<decltype(remove_api.observe)>(GetProcAddress(module,"pm_observe_clothing_remove")),reinterpret_cast<decltype(remove_api.finish)>(GetProcAddress(module,"pm_finish_clothing_remove"))};
    if(!remove_api.capability||!remove_api.begin||!remove_api.observe||!remove_api.finish||remove_api.capability()!=1||!leaf_api.capability||leaf_api.capability()!=1)return {false,"Targeted clothing capabilities are unavailable"};
    npc_actor_binding=*actual;const bool accepted=npc_wardrobe->clear(GetTickCount64());if(!npc_wardrobe->session())npc_actor_binding.reset();
    appearance_watch.enable(false);trainer->set_auto_reapply(keep_selected_look);watch_attempt_active=false;trainer->set_appearance_busy(appearance_busy());return {accepted,npc_wardrobe->message()};
}
ActionResult start_full_preview(std::uint64_t type,std::uint64_t now,const ReplacementProfile& profile=default_mandy_profile()) {
    if(trainer->appearance_diagnostic_pending())return {false,"Another appearance diagnostic is pending"};
    if(appearance_busy()||preview->lease_held()||selective->lease_held())return {false,"Appearance preparation or unresolved lease is already active"};
    if(!type)return {false,"Live wrapper/Task qualification is required for this exact process"};
    auto off=appearance_mode(0);if(!off.ok)return off;replacement_redirect=false;mandy_clothes_verified=false;
    trainer->set_number("mandy.mode",0);
    const bool okay=preview->begin_target(profile,type,now,false);if(okay){preview_intent_epoch=user_intent_epoch;selected_replacement=profile;replacement_redirect=false;}trainer->set_appearance_busy(appearance_busy());
    return {okay,preview->message()};
}
void advance_mandy_preflight(std::uint64_t now){
    if(!mandy_preflight_active)return;
    if(mandy_preflight_cancel){if(composition_assets->release(now)){mandy_preflight_active=false;mandy_preflight_cancel=false;mandy_clothes_job=false;mandy_clothes_verified=false;mandy_clothes_message+="; prepared provider released without appearance apply";pending_replacement_profile.reset();trainer->set_number("replacement.model",selected_replacement.id=="vicki"?1:0);if(persistence)persistence->user_failed(keep_intent_epoch,now);}return;}
    const auto state=composition_assets->poll(now);
    if(state==CompositionAssetState::Pending)return;
    if(state!=CompositionAssetState::Ready){mandy_preflight_cancel=true;mandy_clothes_message="Selected character provider failed readiness; draining owned resources";return;}
    const auto current=composition_port->capture();
    if(!current||!mandy_preflight_before||!same_subject(*current,*mandy_preflight_before)||!same_parts(current->parts,mandy_preflight_before->parts)){mandy_preflight_cancel=true;mandy_clothes_message="Current player appearance changed during character preparation; nothing applied";return;}
    CompositionPlan recipe;std::string why;const auto& profile=pending_replacement_profile?*pending_replacement_profile:selected_replacement;
    const auto source=composition_port->replacement_source();
    if(!source||!plan_replacement_preserving_clothes(*current,profile,*source,recipe,why)){
        mandy_preflight_cancel=true;mandy_clothes_message=source?why:"Selected character source rows are not registered and ready yet";return;}
    replacement_source_parts=*source;
    const bool accepted=composition_controller->begin(std::move(recipe),now);
    if(accepted||composition_controller->active()||composition_controller->lease_held()){mandy_preflight_active=false;mandy_clothes_job=true;mandy_clothes_message=composition_controller->message();}
    else{mandy_preflight_cancel=true;mandy_clothes_message=composition_controller->message();}
}
ActionResult start_mandy_preserving_clothes(const ReplacementProfile& profile=default_mandy_profile()){
    if(appearance_busy()||trainer->appearance_diagnostic_pending()||wardrobe_gameplay_pending)return {false,"Another appearance operation or retained lease is pending"};
    wchar_t consent[4]{};if(GetEnvironmentVariableW(L"PROJECT_MANDY_EXPERIMENTAL",consent,4)!=1||consent[0]!=L'1'||!wardrobe_candidate_current()||!composition_port||!composition_port->replacement_qualified()||!appearance_qualification_type_current(false))return {false,"Character replacement requires exact process, native and full-provider qualification"};
    const auto current=composition_port->capture();if(!current)return {false,"Current actual player appearance cannot be captured"};
    std::vector<CompositionRow> before;for(const auto& part:current->parts)before.push_back(composition_row(part));
    if(current->persona!=0xd058819f||!pm::appearance::replacement_identity::player_model(current->model))return {false,"Choose logical Lucia with a supported female model first"};
    if(!replacement_outfit_baseline.remember(*current))return {false,"Original outfit capture belongs to another unresolved subject; no appearance changed"};
    appearance_watch.enable(false);trainer->set_auto_reapply(keep_selected_look);watch_attempt_active=false;const auto off=appearance_mode(0);if(!off.ok)return off;replacement_redirect=false;
    CompositionPlan provider;provider.before=*current;provider.rows=before;provider.replacement_model=profile.model;provider.replacement_provider={profile.expected_descriptor(),0xff030404};
    const auto state=composition_assets->begin(provider,GetTickCount64());if(state==CompositionAssetState::Refused)return {false,"Selected character provider could not start"};
    pending_replacement_profile=profile;trainer->set_number("replacement.model",profile.id=="vicki"?1:0);keep_selected_look=true;trainer->set_auto_reapply(true);
    mandy_preflight_before=*current;mandy_clothes_verified=false;mandy_preflight_active=true;mandy_preflight_cancel=state==CompositionAssetState::Uncertain;mandy_clothes_job=true;
    keep_intent_epoch=user_intent_epoch;mandy_clothes_message="Preparing "+profile.label+" face, body and hair while retaining current clothes";trainer->set_appearance_busy(true);return {true,mandy_clothes_message};
}
ActionResult keep_look_policy(bool enable,bool capture_current){
    if(enable&&player_transform_controller&&player_transform_controller->active())return {false,"Wait for the generic player transformation before preserving an appearance"};
    if(enable&&capture_current&&appearance_busy())return {false,"Wait for appearance preparation and cleanup before preserving a new look"};
    keep_selected_look=enable;trainer->set_auto_reapply(enable);appearance_watch.enable(false);
    if(!enable){
        if(persistence)persistence->disable();
        const auto result=appearance_mode(0);if(result.ok)replacement_redirect=false;
        return {result.ok,result.ok?"Preserve Look off; current appearance stays, future requests use their original model":result.message};
    }
    if(capture_current&&persistence){user_intent_epoch=persistence->user_requested();record_appearance_intent(user_intent_epoch,true);}
    using Select=int(*)(std::uint64_t);const auto module=GetModuleHandleW(L"ProjectMandyHost.dll");
    const auto select=module?reinterpret_cast<Select>(GetProcAddress(module,"pm_select_replacement_model")):nullptr;
    if(!select||select(selected_replacement.model))return {false,"Preserve Look requested; model routing is unavailable"};
    const auto routed=appearance_mode(2);replacement_redirect=routed.ok;
    if(!routed.ok)return routed;
    return {true,persistence&&persistence->enabled()&&!persistence->suspended()?"Keeping "+selected_replacement.label+" and the chosen clothes; future Lucia requests redirected":"Preserve Look requested; future Lucia requests redirected; clothing capture pending"};
}
ActionResult appearance_experiment(const std::string& action) {
    if(action=="replacement.preserve.vicki"){
        const auto profile=resolve_replacement_profile(read_file(replacement_profile_file.empty()?home/L"replacement_profiles.private.json":replacement_profile_file),"vicki",kAppearanceBuild);
        return profile?start_mandy_preserving_clothes(*profile):ActionResult{false,"Vicki replacement profile is invalid; nothing changed"};
    }
    if(action=="replacement.vicki"){
        const auto profile=resolve_replacement_profile(read_file(replacement_profile_file.empty()?home/L"replacement_profiles.private.json":replacement_profile_file),"vicki",kAppearanceBuild);
        if(!profile)return {false,"Vicki profile is unavailable; nothing changed"};
        if(appearance_busy())return {false,"Wait for the current appearance operation and cleanup"};
        if(persistence)persistence->disable();appearance_watch.enable(false);trainer->set_auto_reapply(keep_selected_look);
        return start_full_preview(appearance_qualification_type_current(),GetTickCount64(),*profile);
    }
    if(action=="replacement.restoreoutfit"){
        if(appearance_busy()||wardrobe_gameplay_pending)return {false,"Wait for the current appearance operation and cleanup"};
        if(!replacement_outfit_baseline.has_baseline())return {false,"No original outfit captured yet; replace Mandy with current clothes first"};
        const auto current=composition_port?composition_port->capture():std::nullopt;
        if(!current)return {false,"Current player wardrobe cannot be captured; nothing changed"};
        CompositionPlan plan;std::string why;
        if(!replacement_outfit_baseline.restore(*current,composition_port->planner_lookup(*current),true,{},plan,why))return {false,"Original outfit unavailable: "+why};
        wardrobe_flow_job=false;wardrobe_leaf_job=false;wardrobe_provider_wrapped=false;wardrobe_plan=plan;
        const bool accepted=composition_controller->begin(std::move(plan),GetTickCount64());
        if(!accepted&&!composition_controller->active()){wardrobe_plan.reset();return {false,composition_controller->message()};}
        wardrobe_intent_epoch=user_intent_epoch;wardrobe_gameplay_pending=true;wardrobe_model_job=false;wardrobe_job={};wardrobe_job.operation=WardrobeOperation::Reset;
        wardrobe_job_id=std::to_string(GetCurrentProcessId())+"-original-outfit-"+std::to_string(++sequence);trainer->set_appearance_busy(true);
        return {true,"Restoring captured original clothes while keeping the current face, body and hair"};
    }
    if(action=="replacement.off"){
        replacement_startup_pending=false;replacement_startup_redirect=false;
        return keep_look_policy(false,false);
    }
    if(action=="replacement.resolve"){
        if(appearance_busy()||preview->lease_held())return {false,"Wait for appearance preparation and cleanup before changing model routing"};
        return keep_look_policy(true,true);
    }

    if(action=="mandy.persiststatus")return {true,selected_replacement.label+"; Preserve Look "+(keep_selected_look?"requested":"off")+"; "+(selected_replacement.id=="mandy"&&persistence?persistence->stage()+": "+persistence->message():"preserving custom clothes is unqualified for this replacement")};
    if(action=="mandy.persistrecover")return {persistence&&persistence->recover(GetTickCount64()),persistence?persistence->message():"Appearance cleanup is unavailable"};
    if(action=="mandy.autoreapply"||action=="mandy.watchreset")return keep_look_policy(!keep_selected_look,true);
    if(action.rfind("jason.npc.",0)==0)return npc_action(action);
    if(action=="mandy.keepclothes")return start_mandy_preserving_clothes();
    if(action=="mandy.keepclothesstatus")return {true,"Mandy-with-clothes candidate: "+mandy_clothes_message};
    if(action=="mandy.keepclothescancel"){if(mandy_preflight_active){mandy_preflight_cancel=true;mandy_clothes_message="Mandy-with-clothes preparation canceled; draining provider without apply";}else composition_controller->cancel();trainer->set_appearance_busy(appearance_busy());return {true,composition_controller->message()};}

    if(action=="mandy.bodystatus"){observe_body_detail();const auto expected=current_body_kind()==BodySubjectKind::Male?kJasonBodyDetailState:kBodyDetailState;return {true,"Native body-detail "+std::string(body_detail_observed?(body_detail_actual==expected?"selected":body_detail_actual==0?"absent":"unexpected state"):"unavailable")+"; "+body_detail->stage()+"; "+body_detail->message()+"; visual fit unverified"};}
    if(action=="mandy.bodycancel"){body_detail->cancel(GetTickCount64());trainer->set_appearance_busy(appearance_busy());return {true,body_detail->message()};}
    if(action=="mandy.bodyon"||action=="mandy.bodyoff"){
        if(appearance_busy()||trainer->appearance_diagnostic_pending())return {false,"Another appearance operation is pending"};
        if(!body_detail_ready())return {false,"Body-detail candidate requires reviewed profile and the supported female Lucia/Mandy model"};
        const bool male=current_body_kind()==BodySubjectKind::Male;const bool on=action=="mandy.bodyon";const bool accepted=body_detail->begin(appearance_qualification_type_current(false),GetTickCount64(),{{male?kJasonBodyDetailKey:kBodyDetailKey,male?kJasonBodyDetailState:kBodyDetailState,on?GarmentAction::Merge:GarmentAction::Remove}});
        if(accepted){body_detail_requested=on?"on":"off";body_intent_epoch=user_intent_epoch;}trainer->set_appearance_busy(appearance_busy());return {accepted,body_detail->message()+"; request queued is not visual acceptance"};
    }
    if(action=="mandy.identitystatus")return {true,(identity_apply_available()?std::string("Selective identity "):std::string("Selective merge unsupported; replacement-only adapter disabled; "))+selective->stage()+": "+selective->message()+"; "+identity_apply_text()};
    if(action=="mandy.identitycancel"){
        appearance_watch.enable(false);trainer->set_auto_reapply(keep_selected_look);watch_attempt_active=false;selective->cancel(GetTickCount64());
        trainer->set_appearance_busy(appearance_busy());return {true,selective->message()+"; automatic full outfit scheduling OFF"};
    }
    if(action=="mandy.identity"){
        return {false,"Independent identity leaves exceed the verified engine request-owner budget; use full Mandy appearance until a composite route is qualified"};
    }
    if(action=="mandy.previewstatus")return {true,"Full-outfit experiment "+preview->stage()+": "+preview->message()+"; "+appearance_watch.message()};
    if(action=="mandy.previewcancel"){
        appearance_watch.enable(false);trainer->set_auto_reapply(keep_selected_look);watch_attempt_active=false;
        preview->cancel(GetTickCount64());trainer->set_appearance_busy(appearance_busy());return {true,preview->message()+"; automatic reapplication OFF"};
    }
    if(action=="mandy.preview")return start_full_preview(appearance_qualification_type_current(),GetTickCount64());
    return {false,"Unknown appearance experiment"};
}
std::wstring replacement_setting(const wchar_t* name){
    const auto count=GetEnvironmentVariableW(name,nullptr,0);if(!count||count>32768)return {};
    std::wstring value(count,L'\0');const auto size=GetEnvironmentVariableW(name,value.data(),count);
    if(!size||size>=count)return {};value.resize(size);return value;
}
void configure_replacement_startup(){
    const auto file=replacement_setting(L"PROJECT_MANDY_REPLACEMENT_PROFILE");
    if(!file.empty()){
        const std::filesystem::path path(file);
        if(!path.is_absolute()){log("Replacement profile override refused: absolute private path required");return;}
        replacement_profile_file=path;
    }
    const auto id=replacement_setting(L"PROJECT_MANDY_REPLACEMENT_TARGET");
    if(id.empty())return; // Preserve the existing default behavior, with no auto apply.
    if(id==L"off"){appearance_mode(0);replacement_redirect=false;return;}
    if(id==L"mandy")selected_replacement=default_mandy_profile();
    else if(id==L"vicki"){
        const auto profile=resolve_replacement_profile(read_file(replacement_profile_file.empty()?home/L"replacement_profiles.private.json":replacement_profile_file),"vicki",kAppearanceBuild);
        if(!profile){log("Vicki startup selection unavailable: invalid or missing private profile");return;}
        selected_replacement=*profile;
    }else{log("Unknown startup replacement target; no appearance request armed");return;}
    replacement_startup_redirect=replacement_setting(L"PROJECT_MANDY_REPLACEMENT_REDIRECT")==L"1";
    replacement_startup_pending=replacement_setting(L"PROJECT_MANDY_REPLACEMENT_AUTOSTART")==L"1"&&replacement_setting(L"PROJECT_MANDY_EXPERIMENTAL")==L"1";
    if(!replacement_startup_pending)replacement_startup_redirect=false;
    replacement_startup_until=GetTickCount64()+120000;
    log("Startup replacement selected: "+selected_replacement.label+(replacement_startup_pending?"; one explicit preparation armed":"; no automatic application authorized"));
}
void advance_replacement_startup(std::uint64_t now){
    if(!replacement_startup_pending||now<replacement_startup_poll)return;replacement_startup_poll=now+500;
    if(now>=replacement_startup_until){replacement_startup_pending=false;log("Startup replacement expired before qualified gameplay; no automatic resend");return;}
    if(appearance_busy()||trainer->appearance_diagnostic_pending()||!appearance_qualification_type_current())return;
    for(const auto name:{"GET_PLAYER_INDEX","VI_GET_PLAYER_CHARACTER_HASH","PLAYER_PED_ID"})if(!native->available(name))return;
    const auto index=native->call("GET_PLAYER_INDEX",{})[0];
    if(static_cast<std::uint32_t>(native->call("VI_GET_PLAYER_CHARACTER_HASH",{index})[0])!=0xd058819f)return;
    const auto player=slot_value<Entity>(native->call("PLAYER_PED_ID",{}));if(!player)return;
    if(player.lo!=replacement_startup_player.lo||player.hi!=replacement_startup_player.hi){replacement_startup_player=player;replacement_startup_stable=now;return;}
    if(now-replacement_startup_stable<1000)return;
    // Consume before invoking the typed action. Even a refused/uncertain native
    // preparation is never automatically resent or assumed cancelled.
    replacement_startup_pending=false;
    replacement_startup_dispatch=true;
    const auto result=trainer->activate(selected_replacement.id=="vicki"?"replacement.preserve.vicki":"mandy.keepclothes");
    replacement_startup_dispatch=false;
    log("Startup replacement one-shot: "+result.message);
    if(!result.ok)replacement_startup_redirect=false;
}
void advance_watch(std::uint64_t) {
    // Automatic whole-outfit reapplication would overwrite the chosen clothes.
    // Only the source-bound desired-selection controller may restore a look.
    appearance_watch.enable(false);
}
ActionResult research(const std::string& op,int value) {
    if(!research_id.empty())return {false,"A save-worker request is still pending"};
    const auto request=home/L"research_request.json";
    if(std::filesystem::exists(request))return {false,"Save request file is busy"};
    research_id=std::to_string(GetCurrentProcessId())+"-"+std::to_string(GetTickCount64())+"-"+std::to_string(++sequence);
    json::Value::Object body{{"id",research_id},{"op",op},{"value",value}};
    if(op=="edit_money"||op=="edit_ammo"){
        body.emplace("owner",trainer->number("save.owner")==1?"jason":"lucia");
        if(op=="edit_money"){const char* names[]={"cash","bank","savings"};body.emplace("account",names[static_cast<int>(trainer->number("save.account"))]);}
        else body.emplace("ammo_index",static_cast<int>(trainer->number("save.ammo_index")));
    }
    try{write_file(request,body);}catch(const std::exception& e){research_id.clear();return {false,e.what()};}
    return {true,"Save request queued: "+op+" (original data remains untouched)"};
}
WardrobeFlowSnapshot capture_flow(){
    WardrobeFlowSnapshot result;result.reason="Actual body recipe, protected markers or process candidate is unavailable";
    if(!composition_port||!composition_port->qualified()||!body_detail_ready())return result;
    const auto current=composition_port->capture_selected();const auto profile=current_profile(true);if(!current||!profile.qualified||profile.model!=current->model||profile.persona!=current->persona)return result;
    for(const auto& required:profile.protected_parts)if(std::none_of(current->parts.begin(),current->parts.end(),[&](const auto& p){return p.key==required.key&&p.state==required.state;}))return result;
    const bool male=current_body_kind()==BodySubjectKind::Male;const auto key=male?kJasonBodyDetailKey:kBodyDetailKey;
    if(male){result.reason="Male-player Clear/Reset has not been qualified with a genuine active-player Source24 workflow; existing-Jason NPC lab is separate";return result;}
    const auto category=male?kJasonBodyDetailCategory:kBodyDetailCategory;
    if(male&&std::none_of(current->parts.begin(),current->parts.end(),[&](const auto& part){return part.key==key;})){result.reason="Missing male native body preparation has no verified requested/resolved-state contract";return result;}
    const auto required=selected_native_body(*current,key,category,[](auto body_key,auto body_state){return composition_port->lookup(body_key,body_state);});
    if(!required||!required->registered||required->kind!=CompositionKind::BodyDetail||required->key!=key||required->category!=category)return result;
    const bool physical=male&&physical_male_profile(&*current).has_value();
    result.subject={current->ped,current->model,current->persona,male?NativeBodyType::Male:NativeBodyType::Female,physical?"actual-physical-jason-"+std::to_string(current->process_token):male?"actual-jason-native":"actual-female-native"};result.selector=current->selector;
    result.required_parts.push_back({key,required->state,category});result.complete_clothing_coverage=true;
    for(const auto& part:current->parts){
        if(part.key==key){if(part.state!=required->state||part.category!=category)return {};result.native_parts.push_back({part.key,part.state,part.category});}
        else if(part.kind==CompositionKind::Clothing)result.clothing.push_back({part.key,part.state,part.category});
        else{result.identity.push_back({part.key,part.state,part.category});if(part.kind==CompositionKind::Unknown)result.complete_clothing_coverage=false;}
    }
    result.supported=!result.identity.empty();result.reason.clear();return result;
}
bool composition_ready(bool passive=false){
    wchar_t consent[4]{};return composition_port&&GetEnvironmentVariableW(L"PROJECT_MANDY_EXPERIMENTAL",consent,4)==1&&consent[0]==L'1'&&wardrobe_candidate_current()&&(passive?composition_port->passive_qualified():composition_port->qualified());
}
std::uint32_t registered_clothing_policy(std::uint32_t key,std::uint32_t state){
    if(!composition_port)return 0;const auto part=composition_port->lookup(key,state);return part&&part->kind==CompositionKind::Clothing?part->category:0;
}
std::string category_hex(std::uint32_t value){char text[11];std::snprintf(text,sizeof(text),"0x%08x",value);return text;}
std::string scene_category_label(std::uint32_t category,bool clothing){
    struct Label{std::uint32_t key;const char* text;};
    static constexpr Label labels[]{
        {0x1d4c528a,"Pants"},
        {0xa997270c,"Bras"},
        {0x917311a8,"Shorts"},
        {0x1b3e549c,"Shirts"},
        {0xd49a5421,"Sunglasses"},
        {0x3f50f104,"Tank tops"},
        {0xa0e3ab7f,"Skirts"},
        {0xb7174333,"T-shirts"},
        {0x7b420f92,"Socks"},
        {0x9925c067,"Hats"},
        {0x768bc00a,"Underwear"},
        {0x690ffee0,"Sweatshirts"},
        {0xd7c6badd,"Shoes"},
        {0x7fe84e9e,"Watches"},
        {0xb82d0dba,"Jackets"},
        {0x1b2ae76c,"Piercings"},
        {0x192e2c0b,"Left bracelets"},
        {0xe42fa6f7,"Bracelets"},
        {0xe067789f,"Dresses"},
        {0x284f1925,"Necklaces"},
        {0x777ec6ef,"Boots"},
        {0x7939aa29,"Rings"},
        {0x70d4be6a,"Hoodies"},
        {0x4e347dc1,"Bottoms"},
        {0xf8bb65be,"Body armor"},
        {0xeabe0032,"Gloves"},
        {0x864b03ae,"Hair"},
        {0x83bc550a,"Hair color"},
        {0xea24b45e,"Eyes"},
        {0x378ad10c,"Head"},
        {0x96edae5c,"Teeth"},
        {0xf87ba513,"Eye details"},
        {0xb7f3eca1,"Fingernails"},
        {0xc9469a2b,"Toenails"},
        {0x7c50ad43,"Eyebrows"},
        {0xbc5d1108,"Eyebrow color"},
        {0x775184b7,"Chest hair"},
        {0xc551e613,"Chest hair color"},
        {0x44d2709f,"Beard"},
        {0xa228cc57,"Body hair"},
        {0x8cbffd53,"Eye makeup"},
        {0x9f7ce58f,"Lip makeup"},
        {0x83973cba,"Blush"},
        {0x2b7f9bc8,"Skin tone"},
        {0x560bfb65,"Nipple detail"},
        {0x2a7a13a4,"Genital detail"},
    };
    for(const auto& label:labels)if(label.key==category)return std::string(label.text)+(clothing?"":" (protected)");
    return (clothing?std::string("Clothing "):std::string("Protected "))+category_hex(category);
}
std::optional<CompositionPart> native_body_for(const CompositionSubject& current){
    if(selected_replacement.id=="vicki"||current.model==default_vicki_profile().model)return {}; // No Mandy-specific anatomy is assumed for Vicki.
    const bool candidate=trainer&&trainer->toggled("mandy.physicalmale")&&current.model==0xfbf1dae41545b75dull;
    const auto body=candidate?(physical_male_profile(&current)?BodySubjectKind::Male:BodySubjectKind::Unsupported):body_subject_kind(current.persona,current.model);if(body==BodySubjectKind::Unsupported)return {};
    const auto key=body==BodySubjectKind::Male?kJasonBodyDetailKey:kBodyDetailKey,state=body==BodySubjectKind::Male?kJasonBodyDetailState:kBodyDetailState;
    const auto part=composition_port->lookup(key,state);return part&&known_body_part(*part)?part:std::nullopt;
}
WardrobeCaps current_wardrobe_caps(WardrobeSource source){
    const auto started=std::chrono::steady_clock::now();
    const bool ready=composition_ready(true);
    auto caps=garment_catalog.capabilities(source,ready);caps.restore_scene=ready&&composition_session.has_scene();caps.reset_captured=ready&&(composition_session.has_baseline()||(wardrobe_flow&&wardrobe_flow->has_baseline())||(player_jason_wardrobe&&player_jason_wardrobe->session())||(composition_controller&&composition_controller->recovery_pending()));
    if(composition_controller&&composition_controller->recovery_pending()){caps.preview=caps.apply=caps.remove=caps.clear_known=caps.restore_scene=false;}
    const auto elapsed=static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-started).count());
    ++caps_refresh_timing.count;caps_refresh_timing.last_us=elapsed;caps_refresh_timing.total_us+=elapsed;caps_refresh_timing.max_us=std::max(caps_refresh_timing.max_us,elapsed);
    return caps;
}
void refresh_native_menu_context(std::uint64_t now,bool force=false){
    if(!trainer||!native||(!force&&now<native_context_poll))return;
    // The removed Settings prototype has no idle consumer. A standalone F4
    // open, explicit action or active appearance workflow refreshes live state.
    if(!native_trainer_enabled&&!force&&!trainer->open()&&!appearance_busy()&&!wardrobe_gameplay_pending&&!trainer->appearance_diagnostic_pending())return;
    native_context_poll=now+500;
    Entity actor{};std::uint64_t model{};
    if(native->available("PLAYER_PED_ID")&&native->available("GET_ENTITY_MODEL")){
        actor=slot_value<Entity>(native->call("PLAYER_PED_ID",{}));
        if(actor)model=native->call("GET_ENTITY_MODEL",{actor.lo,actor.hi})[0];
    }
    const bool changed=actor.lo!=native_context_actor.lo||actor.hi!=native_context_actor.hi||model!=native_context_model||
        native_context_catalog!=catalog_epoch||native_context_replacement!=selected_replacement.id;
    if(changed){native_context_actor=actor;native_context_model=model;native_context_catalog=catalog_epoch;native_context_replacement=selected_replacement.id;++native_actor_epoch;native_menu_changed();}
    if(prepared_wardrobe_installed){
        const bool qualified=composition_ready(true);const auto body=qualified?current_wardrobe_body():WardrobeBodyTag::Unknown;
        const bool garments_changed=garment_catalog.qualify_prepared_scope(WardrobeSource::FullCompatibleCatalog,qualified,body,native_actor_epoch);
        const bool model_changed=trainer->set_wardrobe_binding_scope(qualified,body,native_actor_epoch);
        if(garments_changed||model_changed)native_menu_changed();
        const auto caps=current_wardrobe_caps(WardrobeSource::FullCompatibleCatalog);
        const std::uint32_t bits=unsigned(caps.browse)|(unsigned(caps.preview)<<1)|(unsigned(caps.apply)<<2)|(unsigned(caps.restore_scene)<<3)|
            (unsigned(caps.remove)<<4)|(unsigned(caps.preserve_identity)<<5)|(unsigned(caps.clear_known)<<6)|(unsigned(caps.reset_captured)<<7);
        if(bits!=native_context_caps){native_context_caps=bits;trainer->update_wardrobe_caps(caps);native_menu_changed();}
    }
}
void install_prepared_wardrobe_from_launch(WardrobeReply reply,GarmentCatalog staged){
    trainer->wardrobe().automatic_catalog(false);
    const auto installed=trainer->install_prepared_wardrobe(std::move(reply));
    if(!installed.ok)throw std::runtime_error(installed.message);
    garment_catalog=std::move(staged);
    prepared_wardrobe_installed=true;native_context_caps=UINT32_MAX;native_menu_changed();
    log("Prepared wardrobe generation installed; no broker warmup or game-file scans required");
}
void configure_launch_catalog_readiness(){
    launch_catalog_required=replacement_setting(L"PROJECTMANDY_PREPARE_CONTINUE")==L"1";
    launch_catalog_inputs.prepare(launch_catalog_required);
    if(!launch_catalog_required)return;
    launch_catalog_state=StartupCatalogGate::Pending;
    launch_catalog_directory=std::filesystem::path(replacement_setting(L"PROJECTMANDY_METADATA_PREPARE_DIR"));
    const auto nonce=replacement_setting(L"PROJECTMANDY_METADATA_PREPARE_NONCE");
    if(nonce.size()==32&&std::all_of(nonce.begin(),nonce.end(),[](wchar_t c){return (c>=L'0'&&c<=L'9')||(c>=L'a'&&c<=L'f');}))
        for(const auto c:nonce)launch_catalog_nonce.push_back(static_cast<char>(c));
    if(!launch_catalog_directory.is_absolute()||!startup_catalog_nonce(launch_catalog_nonce)){
        launch_catalog_state=StartupCatalogGate::Failed;
        launch_catalog_message="Item catalogs unavailable: invalid preparation identity";
    }else launch_catalog_message="Preparing item catalogs before gameplay";
    log(launch_catalog_message);
}
void refresh_prepared_model_metadata(std::vector<UserModel> models){
    auto playable=models;playable.insert(playable.begin(),{{"ped","Lucia",0x6b13b6b43f959856ull},{"ped","Jason",0xfbf1dae41545b75dull}});
    trainer->refresh_player_model_metadata(playable);trainer->refresh_user_model_metadata(std::move(models));
}
void publish_catalog_installation(bool installed){
    if(!launch_catalog_required||launch_catalog_ack_written||!startup_catalog_nonce(launch_catalog_nonce)||!launch_catalog_directory.is_absolute())return;
    json::Value::Object receipt{{"schema","ProjectMandy.MetadataPreparation"},{"version",1},{"pid",static_cast<double>(GetCurrentProcessId())},{"nonce",launch_catalog_nonce},{"state",installed?"installed":"failed"}};
    if(installed)receipt.emplace("counts",json::Value::Object{
        {"wardrobe",static_cast<int>(trainer->wardrobe().browse_items())},{"models",static_cast<int>(trainer->model_catalog_count())},
        {"weapons",static_cast<int>(trainer->features().catalogue().count(CatalogueKind::Weapon))},
        {"vehicles",static_cast<int>(trainer->features().catalogue().count(CatalogueKind::Vehicle))},
        {"armor",static_cast<int>(trainer->features().catalogue().count(CatalogueKind::Armor))}});
    else receipt.emplace("reason",launch_catalog_message.substr(0,512));
    const auto target=launch_catalog_directory/L"installed.json";const auto encoded=json::dump(receipt)+'\n';
    std::error_code error;const bool exists=std::filesystem::exists(target,error);
    if(error)throw std::runtime_error("Cannot inspect catalog installation acknowledgement");
    if(exists){if(read_file(target,4096)!=encoded)throw std::runtime_error("Catalog installation acknowledgement already differs; start a fresh launch");}
    else{
        // Atomic create-once publication: never replace an existing ACK, even
        // if another writer appeared after the existence check above.
        auto pending=target;pending+=L".native-part";
        std::ofstream file(pending,std::ios::binary|std::ios::trunc);
        if(!file)throw std::runtime_error("Cannot stage catalog installation acknowledgement");
        file.write(encoded.data(),static_cast<std::streamsize>(encoded.size()));file.close();
        if(!file)throw std::runtime_error("Cannot flush catalog installation acknowledgement");
        if(!MoveFileExW(pending.c_str(),target.c_str(),MOVEFILE_WRITE_THROUGH)){
            std::error_code ignored;std::filesystem::remove(pending,ignored);
            if(read_file(target,4096)!=encoded)throw std::runtime_error("Cannot publish immutable catalog installation acknowledgement");
        }
    }
    launch_catalog_ack_written=true;
}
void poll_catalog_release(){
    if(!launch_catalog_required||launch_catalog_released||!launch_catalog_install_attempted||launch_catalog_install_failed||!launch_catalog_ack_written)return;
    const auto release=startup_catalog_gate(read_file(launch_catalog_directory/L"release.json",4096),GetCurrentProcessId(),launch_catalog_nonce,"released");
    if(release==StartupCatalogGate::Pending)return;
    if(release==StartupCatalogGate::Failed){launch_catalog_install_failed=true;launch_catalog_message="Catalog loading release failed or its launch identity differs";log(launch_catalog_message);return;}
    launch_catalog_released=true;menu_input.reset();sandbox_hotkeys.clear();sandbox_keyboard.clear();
    const bool open=launch_catalog_inputs.release();
    if(open){details_open=false;menu_search.end();trainer->show(true);menu_input.show(true,GetTickCount64());}
    log("Catalog installation acknowledged; gameplay and trainer input released");
}
void poll_launch_catalogs(){
    if(!trainer)return;
    if(launch_catalog_install_attempted){poll_catalog_release();return;}
    if(launch_catalog_required&&!launch_catalog_nonce.empty()&&launch_catalog_directory.is_absolute()){
        const auto state=startup_catalog_gate(read_file(launch_catalog_directory/L"continue.json",4096),GetCurrentProcessId(),launch_catalog_nonce);
        if(state!=launch_catalog_state||launch_catalog_message.empty()){
            launch_catalog_state=state;
            launch_catalog_message=state==StartupCatalogGate::Pending?"Preparing item catalogs before gameplay":
                state==StartupCatalogGate::Ready?"Item metadata ready; waiting for current operation to finish":
                "Item catalogs unavailable: preparation failed or its identity differs";
            if(state==StartupCatalogGate::Failed){
                try{const auto error=json::parse(read_file(launch_catalog_directory/L"failure.private.json",4096),4096);if(const auto* reason=error.get("reason");reason&&!reason->text().empty())launch_catalog_message="Item catalogs unavailable: "+reason->text();}catch(...){}
            }
            log(launch_catalog_message);
        }
    }
    if(!catalog_display_authorized()){
        catalog_phase=launch_catalog_state==StartupCatalogGate::Pending?1u:4u;
        trainer->wardrobe().automatic_catalog(false);
        trainer->wardrobe().set_preparation("startup",false,launch_catalog_message,false);
        trainer->set_catalog_preparation_message(launch_catalog_message);
        if(launch_catalog_state==StartupCatalogGate::Failed){
            launch_catalog_install_failed=true;
            try{publish_catalog_installation(false);}catch(const std::exception& error){log(std::string("Catalog failure acknowledgement: ")+error.what());}
        }
        return;
    }
    if(launch_catalog_install_attempted)return;
    if(appearance_busy()||wardrobe_gameplay_pending||trainer->wardrobe().pending()||trainer->travel().active()||feature_work_active()||
       (player_transform_controller&&player_transform_controller->active())||(sandbox_spawner&&sandbox_spawner->busy())||
       (sandbox_controller&&sandbox_controller->active())||(vehicle_hop_controller&&vehicle_hop_controller->active()))return;
    try{
        // Capture immutable input strings and validate every domain before any
        // menu publication. No native work, yielding, archive scans or pointers
        // into these temporary parsers cross the script-thread boundary.
        const auto mode=replacement_setting(L"PROJECTMANDY_CATALOG_MODE");
        const bool prepared=!mode.empty()&&mode!=L"legacy";
        const auto feature_raw=read_file(home/L"feature_catalogue.json",1048576);
        auto model_path=home/L"user_models.json";const auto configured=replacement_setting(L"PROJECTMANDY_USER_MODELS");
        if(!configured.empty())model_path=std::filesystem::path(configured);
        const auto model_raw=read_file(model_path,1048576);
        const auto wardrobe_raw=prepared?read_file(home/L"wardrobe-prepared.json",64u<<20):std::string{};
        FeatureCatalogue feature_check;
        if((prepared||launch_catalog_required)&&feature_raw.empty())throw std::runtime_error("Prepared feature catalogue is missing after catalog readiness");
        if(!feature_raw.empty()&&!feature_check.load(feature_raw))throw std::runtime_error(feature_check.message());
        if((prepared||launch_catalog_required)&&model_raw.empty())throw std::runtime_error("Prepared model catalogue is missing after catalog readiness; an empty catalogue must be explicit");
        auto models=model_raw.empty()?std::vector<UserModel>{}:parse_user_models(json::parse(model_raw,1048576));
        WardrobeReply wardrobe_reply;auto staged_garments=garment_catalog;
        if(prepared){
            if(wardrobe_raw.empty())throw std::runtime_error("Prepared wardrobe file is missing after catalog readiness");
            wardrobe_reply=parse_prepared_wardrobe(wardrobe_raw,"e95020b2fa4a721db3df59fdecf75621730ac559d8835252f6c3b658d5a08993");
            if(!staged_garments.ingest_prepared(wardrobe_reply,WardrobeSource::FullCompatibleCatalog,false,WardrobeBodyTag::Unknown,native_actor_epoch))
                throw std::runtime_error(wardrobe_reply.message.empty()?"Prepared garment definitions could not be staged":wardrobe_reply.message);
            WardrobeModel wardrobe_check;const auto checked=wardrobe_check.install_prepared_catalog(wardrobe_reply);
            if(!checked.ok)throw std::runtime_error(checked.message);
        }
        // All parsers have accepted the same captured inputs. Publish once on
        // the owning script thread, including when the initial F4 is open.
        if(!feature_raw.empty()){
            if(!trainer->load_feature_catalogue(feature_raw))throw std::runtime_error(trainer->features().message());
            feature_catalogue_text=feature_raw;
        }
        if(launch_catalog_required||prepared)refresh_prepared_model_metadata(std::move(models));
        if(prepared)install_prepared_wardrobe_from_launch(std::move(wardrobe_reply),std::move(staged_garments));
        launch_catalog_install_attempted=true;
        publish_catalog_installation(true);
        trainer->set_catalog_preparation_message("No choices prepared for this category; see the catalog preparation report");
        launch_catalog_message="Prepared item metadata installed; application still requires current-player qualification";
        log(launch_catalog_message);
        poll_catalog_release();
    }catch(const std::exception& error){
        launch_catalog_install_failed=true;catalog_phase=4;
        launch_catalog_message=std::string("Item catalogs unavailable: ")+error.what();
        trainer->wardrobe().automatic_catalog(false);trainer->wardrobe().set_preparation("startup",false,launch_catalog_message,false);
        trainer->set_catalog_preparation_message(launch_catalog_message);log(launch_catalog_message);
        try{publish_catalog_installation(false);}catch(const std::exception& failure){log(std::string("Catalog failure acknowledgement: ")+failure.what());}
    }
}
WardrobeReply scene_wardrobe(const WardrobeRequest& query){
    WardrobeReply reply;auto current=composition_port?composition_port->capture():std::nullopt;
    // Scene browsing needs selected clothing metadata, not recipe authority.
    // Whole-outfit mutation still requires its separate strict source capture.
    if(!current&&composition_port)current=composition_port->observe_selected();
    if(!current){reply.message="Wait for a qualified actual player appearance before capturing Scene";return reply;}
    if(query.operation==WardrobeOperation::SceneSnapshot||!composition_session.has_scene())composition_session.scene(*current,std::to_string(GetCurrentProcessId())+"-scene-"+std::to_string(++sequence));
    const auto& snapshot=*composition_session.scene_snapshot();
    // Captured clothing remains browsable after this player's model/outfit
    // changes. Applying it still qualifies the actual target independently.
    if(!snapshot.ped||!current->ped||snapshot.ped.lo!=current->ped.lo||snapshot.ped.hi!=current->ped.hi||snapshot.persona!=current->persona||snapshot.process_token!=current->process_token){reply.message="Capture Scene clothing for the current player first";return reply;}
    std::map<std::string,WardrobeCategory> categories;std::vector<WardrobeItem> items;
    for(const auto& part:snapshot.parts){const auto id=category_hex(part.category);const bool clothing=part.kind==CompositionKind::Clothing;
        if(!clothing)continue; // Internal Scene snapshot still retains every protected part.
        categories.try_emplace(id,WardrobeCategory{id,scene_category_label(part.category,clothing),clothing?WardrobeKind::Clothing:part.kind==CompositionKind::Unknown?WardrobeKind::Unknown:WardrobeKind::Identity});
        if(!query.category.empty()&&query.category!=id)continue;
        WardrobeItem item;item.id="scene:"+category_hex(part.key)+":"+category_hex(part.state);item.category=id;item.label=category_hex(part.key)+" / "+category_hex(part.state);item.body=WardrobeBodyTag::Any;item.scene=true;item.key=part.key;item.state=part.state;items.push_back(std::move(item));
    }
    reply.ok=true;reply.status=items.empty()?WardrobeStatus::VerifiedEmpty:WardrobeStatus::Available;reply.catalog_id=composition_session.scene_token();reply.scene_snapshot_id=reply.catalog_id;reply.offset=query.offset;reply.limit=query.limit;reply.total_items=static_cast<std::uint32_t>(items.size());
    for(const auto& [id,value]:categories){(void)id;reply.categories.push_back(value);}
    if(query.offset<items.size())for(std::size_t i=query.offset;i<items.size()&&reply.items.size()<query.limit;++i)reply.items.push_back(std::move(items[i]));
    reply.has_more=query.offset+reply.items.size()<reply.total_items;reply.message="Scene clothing captured; current hair and identity stay protected";
    garment_catalog.ingest(reply,WardrobeSource::Scene,query.operation,registered_clothing_policy,composition_ready());reply.caps=current_wardrobe_caps(WardrobeSource::Scene);return reply;
}
bool leaf_ready(){return composition_ready()&&leaf_api.capability&&leaf_api.capability()==1;}
bool targeted_ready(bool require_body=true){
    if(!leaf_ready()||!targeted_clothing||!wardrobe_flow||(require_body&&!body_detail_ready()))return false;
    auto module=GetModuleHandleW(L"ProjectMandyHost.dll");if(!module)return false;
    remove_api={reinterpret_cast<decltype(remove_api.capability)>(GetProcAddress(module,"pm_clothing_remove_registered_capability")),reinterpret_cast<decltype(remove_api.begin)>(GetProcAddress(module,"pm_begin_clothing_remove")),reinterpret_cast<decltype(remove_api.observe)>(GetProcAddress(module,"pm_observe_clothing_remove")),reinterpret_cast<decltype(remove_api.finish)>(GetProcAddress(module,"pm_finish_clothing_remove"))};
    return remove_api.capability&&remove_api.begin&&remove_api.observe&&remove_api.finish&&remove_api.capability()==1;
}
WardrobeRecoveryRoute current_wardrobe_recovery(){
    if(wardrobe_provider_wrapped&&!wardrobe_provider_dispatched)return WardrobeRecoveryRoute::None;
    return wardrobe_recovery_route({wardrobe_gameplay_pending,
        wardrobe_leaf_job||(wardrobe_flow_job&&targeted_clothing&&targeted_clothing->active()),
        clothing_leaf&&clothing_leaf->active(),clothing_leaf&&clothing_leaf->held(),clothing_leaf&&clothing_leaf->recovery_pending(),
        composition_controller&&composition_controller->active(),composition_controller&&composition_controller->recovery_pending()});
}
void refresh_wardrobe_recovery_readiness(){
    trainer->wardrobe().set_gameplay_recovery_available(current_wardrobe_recovery()!=WardrobeRecoveryRoute::None);
    trainer->wardrobe().set_gameplay_recovery_pending(wardrobe_gameplay_pending&&wardrobe_model_job&&
        ((clothing_leaf&&clothing_leaf->recovery_pending())||(composition_controller&&composition_controller->recovery_pending())));
}
std::string wardrobe_recovery_blocker(){
    if(wardrobe_provider_wrapped&&!wardrobe_provider_dispatched)return "Another source provider has not submitted its captured request; no retained recovery was retargeted";
    if(composition_controller&&composition_controller->active())return "Existing exact recovery still owns work: "+composition_controller->stage()+": "+composition_controller->message();
    if(clothing_leaf&&clothing_leaf->held())return "Clothing caller ownership is unresolved; "+clothing_leaf->message();
    if(clothing_leaf&&clothing_leaf->active())return "Clothing cleanup is still running: "+clothing_leaf->message();
    return "No safely retryable exact restoration is available; retained resources were not released";
}
bool wardrobe_runtime_active(){return wardrobe_flow_job&&player_jason_job?player_jason_wardrobe->active():wardrobe_flow_job&&wardrobe_flow?wardrobe_flow->active():wardrobe_leaf_job&&clothing_leaf?clothing_leaf->active():composition_controller->active();}
bool wardrobe_runtime_held(){return wardrobe_flow_job?(targeted_clothing&&targeted_clothing->held())||body_detail->lease_held()||body_detail->task_object()||composition_controller->lease_held()||(player_jason_job&&player_original&&player_original->held()):wardrobe_leaf_job&&clothing_leaf?clothing_leaf->held()||composition_controller->lease_held():composition_controller->lease_held();}
bool wardrobe_runtime_verified(){return wardrobe_flow_job&&player_jason_job?player_jason_wardrobe->verified():wardrobe_flow_job&&wardrobe_flow?wardrobe_flow->verified():wardrobe_leaf_job&&clothing_leaf?clothing_leaf->verified():composition_controller->states_verified();}
const std::string& wardrobe_runtime_stage(){return wardrobe_flow_job&&player_jason_job?player_jason_wardrobe->stage():wardrobe_flow_job&&wardrobe_flow?wardrobe_flow->stage():wardrobe_leaf_job&&clothing_leaf?clothing_leaf->stage():composition_controller->stage();}
const std::string& wardrobe_runtime_message(){return wardrobe_flow_job&&player_jason_job?player_jason_wardrobe->message():wardrobe_flow_job&&wardrobe_flow?wardrobe_flow->message():wardrobe_leaf_job&&clothing_leaf?clothing_leaf->message():composition_controller->message();}
WardrobeOwnershipSummary wardrobe_ownership_summary(){return {
    wardrobe_flow?wardrobe_flow->addon_parts():0u,player_jason_wardrobe?player_jason_wardrobe->addon_parts():0u,composition_session.addon_parts(),
    wardrobe_flow&&wardrobe_flow->has_baseline(),player_jason_wardrobe&&player_jason_wardrobe->session(),composition_session.has_baseline()};}
std::size_t wardrobe_runtime_addon_parts(){return wardrobe_ownership_summary().claims();}
bool wardrobe_runtime_captured(){return wardrobe_ownership_summary().captured();}
std::size_t wardrobe_runtime_confirmed(){return wardrobe_flow_job&&targeted_clothing?targeted_clothing->confirmed():wardrobe_leaf_job&&clothing_leaf?(clothing_leaf->verified()?1u:0u):composition_controller->confirmed_components();}
ActionResult start_clothing_leaf(const CompositionSubject& current,std::uint32_t key,std::uint32_t state){
    if(!leaf_ready()||!clothing_leaf||!host->entity_ptr)return {false,"Dynamic clothing leaf backend is not qualified"};
    if(current.persona==0x072b3ff4||current.model==0xfbf1dae41545b75dull){
        if(!qualified_jason_player_source(current)||!player_jason_wardrobe||!player_jason_wardrobe->remember())return {false,"Actual Jason source-backed wardrobe baseline is unavailable or belongs to another actor"};
        const auto bound=player_jason_wardrobe->capture();if(!bound||!same_subject(*bound,current)||!same_parts(bound->parts,current.parts))return {false,"Actual Jason appearance changed before clothing preparation"};
    }
    const auto sourced=sourced_leaf_before(current,composition_port->capture_targeted());
    if(!sourced)return {false,"Actual actor-owned source rows changed or are unavailable; clothing was not prepared"};
    if(!composition_session.remember(*sourced))return {false,"Reset the previous subject's addon body ownership before switching targets"};
    auto target=current.ped;const auto pointer=reinterpret_cast<std::uintptr_t>(host->entity_ptr(&target));if(!pointer)return {false,"Actual native player pointer is unavailable"};
    appearance_watch.enable(false);trainer->set_auto_reapply(keep_selected_look);watch_attempt_active=false;leaf_before=*sourced;wardrobe_flow_job=false;wardrobe_leaf_job=true;wardrobe_plan.reset();
    const auto accepted=clothing_leaf->begin(pointer,key,state,GetTickCount64());if(accepted)wardrobe_intent_epoch=user_intent_epoch;return {accepted||clothing_leaf->active()||clothing_leaf->held(),clothing_leaf->message()};
}
ActionResult start_composition(const WardrobeRequest& query,const std::vector<CompositionChoice>* frozen=nullptr){
    if(!composition_ready())return {false,"Complete wardrobe recipes require this process's qualified runtime host"};
    const auto choices_for=[&](std::vector<CompositionChoice>& result,std::string& why){
        if(!frozen)return garment_catalog.composition_choices(query,registered_clothing_policy,result,why,false,current_wardrobe_body());
        result=*frozen;for(const auto& choice:result)if(choice.enabled&&registered_clothing_policy(choice.key,choice.state)!=choice.category){why="Captured garment state/category no longer qualifies";return false;}return !result.empty();
    };
    if(query.operation==WardrobeOperation::Reset&&clothing_leaf&&clothing_leaf->recovery_pending()){
        wardrobe_flow_job=false;wardrobe_leaf_job=true;const auto accepted=clothing_leaf->recover();return {accepted||clothing_leaf->active(),clothing_leaf->message()};
    }
    if(query.operation==WardrobeOperation::Reset&&composition_controller->recovery_pending()){
        wardrobe_flow_job=false;wardrobe_leaf_job=false;
        const auto accepted=composition_controller->recover(GetTickCount64());return {accepted||composition_controller->active(),composition_controller->message()};
    }
    const auto detected=composition_port->capture_selected();const bool jason_hint=detected&&(detected->persona==0x072b3ff4||detected->model==0xfbf1dae41545b75dull);
    const auto actual_jason=jason_hint?player_wardrobe_capture():std::nullopt;
    if(jason_hint&&!actual_jason)return {false,"Actual canonical Jason and complete registered Source24 body/wardrobe proof are required before editing"};
    if(query.operation==WardrobeOperation::ClearKnown||query.operation==WardrobeOperation::Reset){
        if(actual_jason){
            if(!player_jason_wardrobe||!targeted_ready(false))return {false,"Actual canonical Jason wardrobe backend is unavailable"};
            appearance_watch.enable(false);trainer->set_auto_reapply(keep_selected_look);watch_attempt_active=false;wardrobe_leaf_job=false;wardrobe_flow_job=player_jason_job=true;wardrobe_plan.reset();
            const bool accepted=query.operation==WardrobeOperation::ClearKnown?player_jason_wardrobe->clear(GetTickCount64()):player_jason_wardrobe->reset(GetTickCount64());
            return {accepted||player_jason_wardrobe->active(),player_jason_wardrobe->message()};
        }
    }
    if((query.operation==WardrobeOperation::ClearKnown||(query.operation==WardrobeOperation::Reset&&wardrobe_flow&&wardrobe_flow->has_baseline()))&&targeted_ready()){
        appearance_watch.enable(false);trainer->set_auto_reapply(keep_selected_look);watch_attempt_active=false;wardrobe_leaf_job=false;wardrobe_flow_job=true;player_jason_job=false;wardrobe_plan.reset();
        const bool accepted=query.operation==WardrobeOperation::ClearKnown?wardrobe_flow->clear(GetTickCount64()):wardrobe_flow->reset(GetTickCount64());
        // A previous successful Clear cannot turn this refused request into a
        // success. Synchronous completion already returns accepted=true.
        return {accepted||wardrobe_flow->active(),wardrobe_flow->message()};
    }
    wardrobe_flow_job=false;
    if((query.operation==WardrobeOperation::Apply||query.operation==WardrobeOperation::Preview)&&leaf_ready()){
        std::vector<CompositionChoice> single;std::string why;
        if(!choices_for(single,why))return {false,why};
        if(single.size()==1&&single[0].enabled){const auto selected=player_wardrobe_capture();if(!selected)return {false,"Actual selected player appearance or canonical Jason source proof is unavailable"};return start_clothing_leaf(*selected,single[0].key,single[0].state);}
    }
    const auto current=composition_port->capture();if(!current)return {false,"Actual player/model/appearance capture is unavailable"};
    CompositionPlan plan;std::string why;const auto lookup=composition_port->planner_lookup(*current);
    if(query.operation==WardrobeOperation::ClearKnown){
        if(!composition_session.clear(*current,lookup,native_body_for(*current),plan,why))return {false,why};
    }else if(query.operation==WardrobeOperation::Reset||query.operation==WardrobeOperation::RestoreScene){
        if(!composition_session.restore(*current,lookup,query.operation==WardrobeOperation::Reset,query.scene_snapshot_id,plan,why))return {false,why};
    }else{
        std::vector<CompositionChoice> choices;if(!choices_for(choices,why))return {false,why};
        if(choices.size()==1&&choices[0].enabled&&leaf_ready())return start_clothing_leaf(*current,choices[0].key,choices[0].state);
        if(!plan_composition(*current,choices,false,lookup,plan,why))return {false,why};
        if(!composition_session.remember(*current))return {false,"Reset the previous subject's addon body ownership before switching targets"};
    }
    appearance_watch.enable(false);trainer->set_auto_reapply(keep_selected_look);watch_attempt_active=false;
    wardrobe_leaf_job=false;wardrobe_plan=plan;const bool accepted=composition_controller->begin(std::move(plan),GetTickCount64());
    if(!accepted&&!composition_controller->active()){wardrobe_plan.reset();return {false,composition_controller->message()};}
    return {true,composition_controller->message()};
}
[[maybe_unused]] FeatureResult apply_catalogue_armor(const CatalogueEntry& entry){
    if(entry.kind!=CatalogueKind::Armor||entry.key>UINT32_MAX||!entry.state)return {false,"Armor metadata does not identify a complete registered garment state"};
    if(wardrobe_gameplay_pending||appearance_busy()||trainer->appearance_diagnostic_pending()||!composition_ready())return {false,"Wait for the qualified wardrobe backend to be idle"};
    const auto current=player_wardrobe_capture();const auto part=composition_port->lookup(static_cast<std::uint32_t>(entry.key),entry.state);
    if(!current||!part||part->kind!=CompositionKind::Clothing||part->category!=0xf8bb65be)return {false,"Selected entry is not a live registered armor-torso garment"};
    if(leaf_ready()){
        const auto started=start_clothing_leaf(*current,part->key,part->state);
        if(!started.ok)return {false,started.message};
    }else{
        const std::array choice{CompositionChoice{part->category,part->key,part->state,true}};CompositionPlan plan;std::string why;
        if(!plan_composition(*current,choice,false,composition_port->planner_lookup(*current),plan,why)||!composition_session.remember(*current))return {false,why.empty()?"Reset previous subject ownership first":why};
        appearance_watch.enable(false);trainer->set_auto_reapply(keep_selected_look);watch_attempt_active=false;wardrobe_flow_job=false;wardrobe_leaf_job=false;wardrobe_plan=plan;
        if(!composition_controller->begin(std::move(plan),GetTickCount64())&&!composition_controller->active()){wardrobe_plan.reset();return {false,composition_controller->message()};}
    }
    wardrobe_job={};wardrobe_job.operation=WardrobeOperation::Apply;wardrobe_job.source=WardrobeSource::FullCompatibleCatalog;wardrobe_job.revision=trainer->wardrobe().revision();wardrobe_model_job=false;
    wardrobe_intent_epoch=armor_intent_epoch;wardrobe_job_id=std::to_string(GetCurrentProcessId())+"-armor-"+std::to_string(++sequence);wardrobe_gameplay_pending=true;trainer->set_appearance_busy(true);
    return {true,"Armor garment recipe queued with current identity retained; armor vital/protection values are not claimed"};
}
WardrobeReply wardrobe_backend(const WardrobeRequest& query) {
    WardrobeReply reply;
    if(query.operation==WardrobeOperation::Capabilities){reply.ok=true;reply.status=WardrobeStatus::Available;reply.caps=current_wardrobe_caps(query.source);reply.message="Runtime clothing capabilities refreshed for the actual player model";return reply;}
    if(query.operation==WardrobeOperation::Cancel){reply.ok=wardrobe_gameplay_pending;if(reply.ok){if(wardrobe_provider_wrapped&&wardrobe_provider)wardrobe_provider->cancel(GetTickCount64());if(wardrobe_flow_job&&player_jason_job)player_jason_wardrobe->cancel();else if(wardrobe_flow_job&&wardrobe_flow)wardrobe_flow->cancel();else if(wardrobe_leaf_job&&clothing_leaf)clothing_leaf->cancel();else composition_controller->cancel();reply.status=WardrobeStatus::Pending;reply.message="Whole-recipe stop requested; accepted queue/resource cleanup must finish";}else reply.message="No live clothing operation is pending";return reply;}
    if(query.operation==WardrobeOperation::Reset&&wardrobe_gameplay_pending){
        if(!wardrobe_model_job||wardrobe_job_id.empty()||query.revision!=wardrobe_job.revision){reply.message="Retained recovery belongs to a different appearance request; its ownership was not changed";return reply;}
        // Explicit recovery joins the existing job/revision. Neither the model
        // selection, provider transaction, baseline nor caller lease is replaced.
        const auto route=current_wardrobe_recovery();bool accepted=false;
        if(route==WardrobeRecoveryRoute::Leaf)accepted=clothing_leaf->recover();
        else if(route==WardrobeRecoveryRoute::Composition)accepted=composition_controller->recover(GetTickCount64());
        const bool owns_progress=route==WardrobeRecoveryRoute::Leaf?(clothing_leaf->active()||composition_controller->active()):route==WardrobeRecoveryRoute::Composition&&composition_controller->active();
        reply.ok=accepted||owns_progress;reply.status=reply.ok?WardrobeStatus::Pending:WardrobeStatus::Failed;
        reply.message=accepted?"Retrying exact retained outfit recovery for the current clothing job; resources still drain before travel":
            owns_progress?"Recovery ownership remains pending or uncertain; the current job is retained and will not be resubmitted":
            route==WardrobeRecoveryRoute::None?wardrobe_recovery_blocker():
            route==WardrobeRecoveryRoute::Leaf?clothing_leaf->message():composition_controller->message();
        refresh_wardrobe_recovery_readiness();
        return reply;
    }
    if(query.operation==WardrobeOperation::Preview||query.operation==WardrobeOperation::Apply||query.operation==WardrobeOperation::RestoreScene||query.operation==WardrobeOperation::ClearKnown||query.operation==WardrobeOperation::Reset){
        if(wardrobe_gameplay_pending||!wardrobe_id.empty()||appearance_busy()||trainer->appearance_diagnostic_pending()||reply_outbox->wardrobe_pending()){reply.message="Another appearance operation or final reply is still pending";return reply;}
        wardrobe_provider_wrapped=wardrobe_provider_dispatched=wardrobe_provider_job_finished=wardrobe_provider_job_verified=false;wardrobe_provider_intent_recorded=false;wardrobe_frozen_choices.clear();
        std::optional<ActionResult> selected_leaf;
        if(persistence&&persistence->enabled()){
            const auto observed=composition_port->observe_selected();
            const bool exact_recovery=query.operation==WardrobeOperation::Reset&&((clothing_leaf&&clothing_leaf->recovery_pending())||(composition_controller&&composition_controller->recovery_pending()));
            if(!observed||!persistence->selected_role(*observed)||(!exact_recovery&&!persistence->matches_selected_core(*observed))){reply.message="Wait for the qualified selected character before editing clothes";return reply;}
            if(query.operation==WardrobeOperation::Apply||query.operation==WardrobeOperation::Preview){std::string why;if(!garment_catalog.composition_choices(query,registered_clothing_policy,wardrobe_frozen_choices,why,false,current_wardrobe_body())){reply.message=why;return reply;}}
            // The selected-leaf backend requests and verifies this garment's
            // actual resources. A fixed Mandy provider is unrelated to that
            // request and must not replace or delay the chosen clothing.
            if(wardrobe_frozen_choices.size()==1&&wardrobe_frozen_choices.front().enabled&&leaf_ready())
                selected_leaf=start_composition(query,&wardrobe_frozen_choices);
            else{
            if(!wardrobe_provider){reply.message="Source-backed outfit preparation is unavailable";return reply;}
            wardrobe_provider_wrapped=true;wardrobe_intent_epoch=user_intent_epoch;wardrobe_gameplay_pending=true;wardrobe_model_job=true;wardrobe_job=query;wardrobe_job_id=std::to_string(GetCurrentProcessId())+"-clothing-"+std::to_string(++sequence);
            const bool pending=wardrobe_provider->begin(*observed,wardrobe_intent_epoch,GetTickCount64(),wardrobe_frozen_choices,exact_recovery,selected_replacement.model,selected_replacement.expected_descriptor());
            if(!pending&&!wardrobe_provider->held()){wardrobe_gameplay_pending=wardrobe_provider_wrapped=false;reply.message=wardrobe_provider->message();return reply;}
            trainer->set_appearance_busy(true);reply.ok=true;reply.status=WardrobeStatus::Pending;reply.message="Captured exact clothing choice queued for a transient Mandy source preflight";return reply;
            }
        }
        const auto started=selected_leaf?*selected_leaf:start_composition(query);if(!started.ok){reply.message=started.message;return reply;}
        wardrobe_intent_epoch=user_intent_epoch;wardrobe_gameplay_pending=true;wardrobe_model_job=true;wardrobe_job=query;wardrobe_job_id=std::to_string(GetCurrentProcessId())+"-clothing-"+std::to_string(++sequence);trainer->set_appearance_busy(true);
        reply.ok=true;reply.status=WardrobeStatus::Pending;reply.message="Complete appearance recipe queued; all current identity/hair and requested clothing must coexist after release";return reply;
    }
    if(query.source==WardrobeSource::Scene&&(query.operation==WardrobeOperation::Catalog||query.operation==WardrobeOperation::SceneSnapshot))return scene_wardrobe(query);
    if(!wardrobe_id.empty()||std::filesystem::exists(home/L"wardrobe_request.json")){reply.message="Wardrobe backend request file is busy";return reply;}
    std::string inventory_owner;
    if(query.source==WardrobeSource::Owned){
        const auto current=composition_port?composition_port->capture_selected():std::nullopt;
        if(!current||(current->persona!=0xd058819f&&current->persona!=0x072b3ff4)){reply.message="Wait for a qualified Lucia or Jason inventory before loading Owned clothing";return reply;}
        inventory_owner=current->persona==0x072b3ff4?"jason":"lucia";
    }
    wardrobe_id=std::to_string(GetCurrentProcessId())+"-wardrobe-"+std::to_string(GetTickCount64())+"-"+std::to_string(++sequence);wardrobe_revision=query.revision;wardrobe_query=query;
    json::Value::Array plan;for(const auto& selection:query.selections)plan.push_back(json::Value::Object{{"category",selection.category},{"item",selection.item},{"enabled",selection.enabled}});
    json::Value::Object body{{"id",wardrobe_id},{"op",wardrobe_operation(query.operation)},
        {"source",wardrobe_source(query.source)},{"body",wardrobe_body(query.body)},
        {"revision",std::to_string(query.revision)},{"offset",static_cast<int>(query.offset)},{"limit",static_cast<int>(query.limit)},
        {"preserve_mandy_identity",query.preserve_mandy_identity},{"selections",plan}};
    if(!inventory_owner.empty())body.emplace("owner",inventory_owner);
    if(!query.category.empty())body.emplace("category",garment_catalog.metadata_category(query.source,query.category));if(!query.item.empty())body.emplace("item",query.item);
    if(!query.scene_snapshot_id.empty())body.emplace("scene_snapshot_id",query.scene_snapshot_id);
    try{write_file(home/L"wardrobe_request.json",body);}catch(const std::exception& error){wardrobe_id.clear();reply.message=error.what();return reply;}
    reply.ok=true;reply.status=WardrobeStatus::Pending;reply.dispatched_at_ms=GetTickCount64();reply.message="Wardrobe metadata request queued; no game mutation confirmed";return reply;
}
json::Value phase_timing_json(const PhaseTiming& timing){return json::Value::Object{{"count",std::to_string(timing.count)},{"last_us",std::to_string(timing.last_us)},{"total_us",std::to_string(timing.total_us)},{"max_us",std::to_string(timing.max_us)}};}
json::Value benchmark_status(){
    const auto& state=trainer->benchmark();const auto& captured=state.snapshot();
    const auto vec=[](Vec3 p){return json::Value::Object{{"x",p.x},{"y",p.y},{"z",p.z}};};
    return json::Value::Object{{"captured",state.captured()},{"active",state.active()},{"message",state.message()},
        {"reference_imported",state.reference_imported()},{"reference_saved",state.reference_saved()},{"reference_file","benchmark_scene.json"},
        {"native_profile_verified",feature_qualification.benchmark_native_verified},{"pose_verified",state.pose_verified()},{"view_readbacks_match",state.view_matches()},
        {"camera_restore_supported",false},{"deterministic_traffic",false},{"capture_sequence",std::to_string(state.capture_sequence())},{"return_sequence",std::to_string(state.return_sequence())},{"rotation_order",0},{"captured_ms",std::to_string(captured.captured_ms)},
        {"player_low",std::to_string(captured.player.lo)},{"player_high",std::to_string(captured.player.hi)},{"model",std::to_string(captured.model)},
        {"position",vec(captured.position)},{"heading_raw",captured.heading},{"camera_position",vec(captured.view.position)},
        {"camera_rotation_raw",vec(captured.view.rotation)},{"final_camera_rotation_raw",vec(captured.view.final_rotation)},
        {"fov_raw",captured.view.fov},{"final_fov_raw",captured.view.final_fov},{"relative_yaw_raw",captured.view.relative_yaw},{"relative_pitch_raw",captured.view.relative_pitch}};
}
json::Value status() {
    json::Value::Array rows;
    const auto& visible_rows=trainer->rows();const std::size_t rows_offset=trainer->cursor()>24?trainer->cursor()-24:0;
    const auto rows_end=std::min(visible_rows.size(),rows_offset+64);
    for(std::size_t index=rows_offset;index<rows_end;++index){const auto& row=visible_rows[index];rows.push_back(json::Value::Object{{"id",row.id},{"label",row.label},{"value",trainer->suffix(row)},
        {"blocked",trainer->blocked(row)},{"experimental",row.experimental}});}
    json::Value::Array summary;for(const auto& line:trainer->summary())summary.emplace_back(line);
    json::Value::Array model_checks;for(const auto& c:trainer->model_checks())model_checks.push_back(json::Value::Object{{"key",std::to_string(c.key)},
        {"valid",std::to_string(c.valid)},{"direct_ped",std::to_string(c.ped)},{"loaded",std::to_string(c.loaded)}});
    json::Value::Array watched_states;for(auto value:watched_identity_states)watched_states.emplace_back(std::to_string(value));
    const auto qualification_timing=composition_port?composition_port->qualification_timing():CompositionPort::QualificationTiming{};
    const auto runtime_clock=runtime_clock_probe.sample(*native,feature_qualification.native_profile_verified&&feature_qualification.runtime_clock_verified,GetTickCount64());
    const auto spawned=sandbox_spawner?sandbox_spawner->result():SpawnResult{};
    const auto recreation=player_transform_port?player_transform_port->status():PlayerRecreationStatus{};
    const auto loadout=animal_loadout?animal_loadout->status():AnimalLoadoutStatus{};

    const auto invocation=player_transform_port?player_transform_port->invocation_status():NativePlayerRecreationPort::InvocationStatus{};
    const auto held_subject=sandbox_controller?sandbox_controller->held_subject():std::nullopt;
    const auto throw_submission=sandbox_controller?sandbox_controller->throw_submission():std::nullopt;
    const auto throw_state=!throw_submission?"none":*throw_submission==SandboxSubmission::Submitted?"submitted":*throw_submission==SandboxSubmission::NotSubmitted?"not-submitted":"unknown";
    const auto jump_submission=super_jump_controller?super_jump_controller->last_submission():std::nullopt;
    const auto jump_state=!jump_submission?"none":*jump_submission==SuperJumpSubmission::Submitted?"submitted":*jump_submission==SuperJumpSubmission::NotSubmitted?"not-submitted":"unknown";
    json::Value::Array blast_outcomes;if(force_blast_controller)for(const auto& outcome:force_blast_controller->result().outcomes)blast_outcomes.emplace_back(json::Value::Object{
        {"entity_lo",std::to_string(outcome.entity.lo)},{"entity_hi",std::to_string(outcome.entity.hi)},{"model",std::to_string(outcome.model)},{"state",outcome.state},{"reason",outcome.reason},{"position_before_observed",outcome.position_before_observed},{"position_before",json::Value::Array{outcome.position_before.x,outcome.position_before.y,outcome.position_before.z}}});
    const auto probe=sandbox_port?sandbox_port->target_probe_result():CameraProbeSnapshot{};
    const auto impulse=sandbox_port?sandbox_port->impulse_result():PhysicsImpulseResult{};
    auto finite_value=[](float value)->json::Value{return std::isfinite(value)?json::Value(static_cast<double>(value)):json::Value{};};
    return json::Value::Object{{"name","Project Mandy"},{"version","0.1.0-local"},{"open",trainer->open()},
        {"diagnostic_action_lease",json::Value::Object{{"enabled",diagnostic_action_lease.enabled()},{"remaining_ms",static_cast<double>(diagnostic_action_lease.remaining(GetTickCount64()))}}},
        {"sandbox_observation",sandbox_observer?sandbox_observer->json_snapshot():json::Value{}},
        {"target_probe",json::Value::Object{{"observed",probe.observed},{"guarded",probe.guarded},{"status",static_cast<int>(probe.status)},{"hit",static_cast<int>(probe.hit)},{"entity_lo",std::to_string(probe.entity.lo)},{"entity_hi",std::to_string(probe.entity.hi)},{"point",json::Value::Array{finite_value(probe.point.x),finite_value(probe.point.y),finite_value(probe.point.z)}},{"rejection",probe.rejection},
            {"rays_started",std::to_string(sandbox_port?sandbox_port->target_rays_started():0)},
            {"results_polled",std::to_string(sandbox_port?sandbox_port->target_results_polled():0)},
            {"cache_hits",std::to_string(sandbox_port?sandbox_port->target_cache_hits():0)},
            {"keepalive_polls",std::to_string(sandbox_port?sandbox_port->target_keepalive_polls():0)},
            {"invalid_handles",std::to_string(sandbox_port?sandbox_port->target_invalid_handles():0)},
            {"range_metres",static_cast<double>(telekinesis_range_metres)},
            {"collision_mask",std::to_string(CameraTargetProbe::collision_mask())},
            {"origin",json::Value::Array{finite_value(probe.origin.x),finite_value(probe.origin.y),finite_value(probe.origin.z)}},
            {"direction",json::Value::Array{finite_value(probe.direction.x),finite_value(probe.direction.y),finite_value(probe.direction.z)}},
            {"normal",json::Value::Array{finite_value(probe.normal.x),finite_value(probe.normal.y),finite_value(probe.normal.z)}}}},
        {"physics_impulse",json::Value::Object{{"qualified",feature_qualification.physics_impulse_verified},{"wake_attempted",impulse.wake_attempted},{"impulse_attempted",impulse.impulse_attempted},{"submission",static_cast<int>(impulse.submission)},{"motion_verified",impulse.motion_verified},{"message",impulse.message}}},
        {"sandbox_controls",json::Value::Object{{"active",sandbox_controller&&sandbox_controller->active()},{"verified",sandbox_controller&&sandbox_controller->verified()},
            {"cleanup_pending",sandbox_controller&&sandbox_controller->cleanup_pending()},{"target_waiting",sandbox_controller&&sandbox_controller->target_waiting()},{"mode",sandbox_controller?static_cast<int>(sandbox_controller->mode()):0},
            {"message",sandbox_controller?sandbox_controller->message():"Unavailable"},{"stop_reason",sandbox_controller?sandbox_controller->stop_reason():""},{"target_reason",sandbox_port?sandbox_port->target_reason():""},{"physics_impulse_qualified",feature_qualification.physics_impulse_verified},{"ped_physics_preparation_qualified",feature_qualification.ped_physics_preparation_verified},{"ped_detach_qualified",feature_qualification.ped_detach_verified},{"prop_activation_qualified",feature_qualification.prop_activation_verified},{"collision_qualified",feature_qualification.sandbox_collision_verified},
            {"exact_motion_qualified",feature_qualification.sandbox_motion_verified},{"camera_ray_qualified",feature_qualification.sandbox_camera_ray_verified},{"physics_targets_qualified",feature_qualification.sandbox_physics_targets_verified},{"rendered_view_qualified",feature_qualification.sandbox_rendered_view_verified},
            {"hold_distance",sandbox_controller?static_cast<double>(sandbox_controller->hold_distance()):8.0},{"shortcuts_enabled",trainer->toggled("sandbox.shortcuts")},{"controls_armed",sandbox_hotkeys.armed()},
            {"target_entity_lo",held_subject?std::to_string(held_subject->entity.lo):"0"},{"target_entity_hi",held_subject?std::to_string(held_subject->entity.hi):"0"},
            {"target_model",held_subject?std::to_string(held_subject->model):"0"},
            {"throw_submission",throw_state},
            {"camera_qualified",feature_qualification.sandbox_camera_verified},{"targeting_qualified",feature_qualification.sandbox_targeting_verified},{"world_targets_qualified",feature_qualification.sandbox_world_targets_verified}}},
        {"super_jump",json::Value::Object{{"enabled",super_jump_controller&&super_jump_controller->enabled()},{"qualified",feature_qualification.super_jump_verified},{"message",super_jump_controller?super_jump_controller->message():"Unavailable"},{"last_submission",jump_state}}},
        {"air_steering",json::Value::Object{{"enabled",air_steering_controller&&air_steering_controller->enabled()},{"active",air_steering_controller&&air_steering_controller->active()},{"message",air_steering_controller?air_steering_controller->message():"Unavailable"},{"qualified",feature_qualification.super_jump_verified&&feature_qualification.sandbox_rendered_view_verified},{"input","Keyboard WASD / Q E; controller axes are not transported"}}},
        {"vehicle_controls",json::Value::Object{{"pending",trainer->vehicle_control_pending()},{"submitted",trainer->vehicle_control_result().submitted},{"verified",trainer->vehicle_control_result().verified},{"token",std::to_string(trainer->vehicle_control_result().token)},{"message",trainer->vehicle_control_result().message}}},
        {"damage_restore_pending",trainer->damage_restore_pending()},
        {"air_dash",json::Value::Object{{"enabled",air_dash_controller&&air_dash_controller->enabled()},{"message",air_dash_controller?air_dash_controller->message():"Unavailable"},{"qualified",feature_qualification.super_jump_verified&&feature_qualification.sandbox_rendered_view_verified}}},
        {"vehicle_hop",json::Value::Object{{"pending",vehicle_hop_controller&&vehicle_hop_controller->active()},{"verified",vehicle_hop_controller&&vehicle_hop_controller->result().verified},{"phase",vehicle_hop_controller?vehicle_hop_controller->result().phase:"unavailable"},{"message",vehicle_hop_controller?vehicle_hop_controller->result().message:"Unavailable"}}},
        {"animal_loadout",json::Value::Object{{"qualified",feature_qualification.animal_loadout_verified},{"queued",animal_loadout_queued},{"readback_pending",loadout.active},{"submitted",loadout.submitted},{"unknown",loadout.unknown},{"weapon_verified",loadout.verified},{"attack_verified",false},{"correlation",std::to_string(loadout.correlation)},{"actor_lo",std::to_string(loadout.actor.lo)},{"actor_hi",std::to_string(loadout.actor.hi)},{"model",std::to_string(loadout.model)},{"loadout",static_cast<double>(loadout.loadout)},{"expected_weapon",static_cast<double>(loadout.expected_weapon)},{"current",static_cast<double>(loadout.actual)},{"requested",static_cast<double>(loadout.requested)},{"current_returned",loadout.actual_returned},{"requested_agrees",loadout.requested_agrees},{"agreeing_reads",static_cast<int>(loadout.agreeing_reads)},{"inventory_known",loadout.inventory_known},{"inventory_present",loadout.inventory_present},{"inventory_agreeing_reads",static_cast<int>(loadout.inventory_agreeing_reads)},{"equip_submitted",loadout.equip_submitted},{"equip_unknown",loadout.equip_unknown},{"equip_blocker",loadout.equip_blocker},{"attempted_actors",static_cast<int>(animal_loadout_attempted.size())},{"message",animal_loadout_queued?animal_loadout_notice:animal_loadout?loadout.message:animal_loadout_notice},{"archived_unknown",animal_loadout_archived.unknown},{"archived_message",animal_loadout_archived.message}}},
        {"player_transform",json::Value::Object{{"pending",player_transform_controller&&player_transform_controller->active()},{"submitted",player_transform_controller&&player_transform_controller->result().submitted},{"model_changed",player_transform_controller&&player_transform_controller->result().model_changed},{"correlation",std::to_string(player_transform_controller?player_transform_controller->result().correlation:0)},{"model",std::to_string(player_transform_controller?player_transform_controller->result().confirmed_model:0)},{"physical_controls_verified",false},{"persona_changed",player_transform_controller&&player_transform_controller->result().persona_changed},{"story_identity_preserved",player_transform_controller&&player_transform_controller->result().story_identity_preserved},{"recreation_qualified",feature_qualification.player_recreation_verified},{"observation_qualified",feature_qualification.player_observation_verified},{"legacy_queue_qualified",feature_qualification.player_transform_verified},
            {"owned_player_confirmed",player_transform_controller&&player_transform_controller->result().owned_player_confirmed},{"camera_matches_before",player_transform_controller&&player_transform_controller->result().camera_matches_before},{"camera_confirmation_observed",player_transform_controller&&player_transform_controller->result().camera_confirmation_observed},{"agreeing_reads",static_cast<int>(player_transform_controller?player_transform_controller->result().agreeing_reads:0)},{"original_model",std::to_string(player_transform_controller?player_transform_controller->result().original_model:0)},{"requested_model",std::to_string(player_transform_controller?player_transform_controller->result().requested_model:0)},
            {"observed_model",std::to_string(player_transform_controller?player_transform_controller->result().after.model:0)},{"current_actor_lo",std::to_string(player_transform_controller?player_transform_controller->result().current_actor.lo:0)},{"current_actor_hi",std::to_string(player_transform_controller?player_transform_controller->result().current_actor.hi:0)},
            {"before_persona",std::to_string(player_transform_controller?player_transform_controller->result().before.persona:0)},{"after_persona",std::to_string(player_transform_controller?player_transform_controller->result().after.persona:0)},
            {"player_index",static_cast<double>(player_transform_controller?player_transform_controller->result().before.player_index:0)},
            {"creation_phase",recreation.creation_phase},{"creation_message",recreation.creation_message},{"creation_busy",recreation.creation_busy},{"creation_submitted",recreation.creation_submitted},
            {"creation_resources_released",recreation.creation_resources_released},{"candidate_lo",std::to_string(recreation.candidate.lo)},{"candidate_hi",std::to_string(recreation.candidate.hi)},
            {"pose_drift_squared",recreation.pose_drift_squared},{"handoff_stage",recreation.handoff_stage},{"handoff_message",recreation.handoff_message},{"preparation_failure",recreation.preparation_failure},
            {"invocation_attempted",invocation.attempted},{"invocation_returned",invocation.returned},{"invocation_result",std::to_string(invocation.result)},{"player_predicate_observed",invocation.player_predicate_observed},{"player_predicate_value",invocation.player_predicate_value},{"candidate_kind_observed",invocation.candidate_kind_observed},{"candidate_is_ped",invocation.candidate_is_ped},{"invocation_stage",invocation.stage},{"invocation_message",invocation.message},
            {"message",player_transform_controller?player_transform_controller->result().message:"Unavailable"}}},
        {"stamina_refill",json::Value::Object{{"pending",trainer->cheats().stamina_refill_pending()},{"token",std::to_string(trainer->cheats().stamina_refill_result().token)},{"ok",trainer->cheats().stamina_refill_result().ok},{"message",trainer->cheats().stamina_refill_result().message}}},
        {"force_blast",json::Value::Object{{"active",force_blast_controller&&force_blast_controller->active()},{"message",force_blast_controller?force_blast_controller->result().message:"Unavailable"},
            {"sampled",static_cast<int>(force_blast_controller?force_blast_controller->result().sampled:0)},{"considered",static_cast<int>(force_blast_controller?force_blast_controller->result().considered:0)},
            {"coarse_observed",static_cast<int>(force_blast_controller?force_blast_controller->result().coarse_observed:0)},{"coarse_rejected",static_cast<int>(force_blast_controller?force_blast_controller->result().coarse_rejected:0)},
            {"fully_inspected",static_cast<int>(force_blast_controller?force_blast_controller->result().fully_inspected:0)},{"budget_yields",static_cast<int>(force_blast_controller?force_blast_controller->result().budget_yields:0)},
            {"submitted",static_cast<int>(force_blast_controller?force_blast_controller->result().submitted:0)},{"unknown",static_cast<int>(force_blast_controller?force_blast_controller->result().unknown:0)},
            {"truncated",force_blast_controller&&force_blast_controller->result().truncated},{"target_limit",force_blast_controller&&force_blast_controller->result().target_limit},{"outcomes",blast_outcomes}}},
        {"entity_spawn",json::Value::Object{{"busy",sandbox_spawner&&sandbox_spawner->busy()},{"pending",spawned.pending},{"ok",spawned.ok},
            {"phase",spawned.phase},{"message",spawned.message},{"request_id",std::to_string(spawned.correlation)},
            {"entity_lo",std::to_string(spawned.entity.lo)},{"entity_hi",std::to_string(spawned.entity.hi)},{"entity_quarantined",spawned.entity_quarantined},{"resources_released",spawned.resources_released},{"ped_wrapper_qualified",feature_qualification.spawn_ped_verified},
            {"object_wrapper_qualified",feature_qualification.spawn_object_verified},{"cleanup_qualified",feature_qualification.spawn_cleanup_verified}}},
        {"replacement",json::Value::Object{{"selected",selected_replacement.id},{"label",selected_replacement.label},{"resolver_enabled",replacement_redirect},{"keep_selected_look_requested",keep_selected_look},{"vicki_preserve_clothes_qualified",composition_port&&composition_port->passive_replacement_qualified()},{"vicki_preserve_clothes_states_verified",selected_replacement.id=="vicki"&&mandy_clothes_verified},{"vicki_visual_verified",false},{"original_outfit_available",replacement_outfit_baseline.has_baseline()},{"startup_pending",replacement_startup_pending},{"wardrobe_persistence_verified",persistence&&persistence->verified()},{"cinematic_coverage_verified",false}}},
        {"page",trainer->page()},{"cursor",static_cast<int>(trainer->cursor())},{"last",trainer->last()},
        {"sdk_health",json::Value::Object{{"available",trainer->health_snapshot().available},
            {"actor_guard_version",1},
            {"profile_qualified",feature_qualification.native_profile_verified},
            {"current",static_cast<int>(trainer->health_snapshot().current)},
            {"maximum",static_cast<int>(trainer->health_snapshot().maximum)},
            {"maximum_available",trainer->health_snapshot().maximum_available},
            {"actor_low",std::to_string(trainer->health_snapshot().actor.lo)},
            {"actor_high",std::to_string(trainer->health_snapshot().actor.hi)},
            {"observed_ms",std::to_string(trainer->health_snapshot().observed_ms)},
            {"revision",std::to_string(trainer->health_snapshot().revision)},
            {"scope","On-demand shared trainer observation; no new idle polling"}}},
        {"benchmark_scene",benchmark_status()},
        {"original_outfit_restores",json::Value::Object{{"player_token",player_original?std::to_string(player_original->token()):"0"},{"npc_token",npc_original?std::to_string(npc_original->token()):"0"},{"player_held",player_original&&player_original->held()},{"npc_held",npc_original&&npc_original->held()},{"player_message",player_original?player_original->message():"unavailable"},{"npc_message",npc_original?npc_original->message():"unavailable"}}},
        {"jason_player_wardrobe",json::Value::Object{{"captured",player_jason_wardrobe&&player_jason_wardrobe->session()},{"active",player_jason_wardrobe&&player_jason_wardrobe->active()},{"held",player_jason_wardrobe&&player_jason_wardrobe->held()},{"blocks_gameplay_actions",player_jason_wardrobe&&player_jason_wardrobe->blocks_other_actions()},{"verified",player_jason_wardrobe&&player_jason_wardrobe->verified()},{"stage",player_jason_wardrobe?player_jason_wardrobe->stage():"unavailable"},{"message",player_jason_wardrobe?player_jason_wardrobe->message():"unavailable"},{"scope","Actual canonical Jason PLAYER_PED_ID only; source-backed pre-existing body resolution, separate player baseline; live qualification pending"}}},
        {"jason_npc_wardrobe",json::Value::Object{{"lab",trainer->npc_wardrobe_lab()},{"session",npc_wardrobe&&npc_wardrobe->session()},{"active",npc_wardrobe&&npc_wardrobe->active()},{"held",npc_wardrobe&&npc_wardrobe->held()},{"resources_held",npc_wardrobe&&npc_wardrobe->held()},{"stage",npc_wardrobe?npc_wardrobe->stage():"unavailable"},{"message",npc_wardrobe?npc_wardrobe->message():"unavailable"},{"verified",npc_wardrobe&&npc_wardrobe->verified()},{"addon_parts",static_cast<int>(npc_wardrobe?npc_wardrobe->addon_parts():0)},
            {"captured_target",json::Value::Object{{"reference_lo",npc_actor_binding?std::to_string(npc_actor_binding->reference.lo):"0"},{"reference_hi",npc_actor_binding?std::to_string(npc_actor_binding->reference.hi):"0"},{"entity_lo",npc_actor_binding?std::to_string(npc_actor_binding->entity.lo):"0"},{"entity_hi",npc_actor_binding?std::to_string(npc_actor_binding->entity.hi):"0"},{"ped",npc_actor_binding?std::to_string(npc_actor_binding->ped):"0"},{"model",npc_actor_binding?std::to_string(npc_actor_binding->model):"0"},{"persona",npc_actor_binding?std::to_string(npc_actor_binding->persona):"0"},{"selector",npc_actor_binding?std::to_string(npc_actor_binding->selector):"0"},{"process_token",npc_actor_binding?std::to_string(npc_actor_binding->process_token):"0"}}},
            {"scope","Explicit genuine existing Jason actor; captured target revalidated before operations; player wardrobe and story identity are separate"}}},
        {"selected",trainer->cursor()<visible_rows.size()?visible_rows[trainer->cursor()].id:std::string{}},{"rows_offset",static_cast<int>(rows_offset)},{"rows_total",static_cast<int>(visible_rows.size())},{"rows_truncated",visible_rows.size()>rows.size()},{"rows",rows},{"summary",summary},
        {"input_capture",json::Value::Object{{"open",trainer->open()},{"blocking_game",menu_input.blocks_game(GetTickCount64())},
            {"keyboard_prompts",true},{"control_native_available",native->available("DISABLE_CONTROL_ACTION")}}},
        {"caps_refresh_timing",json::Value::Object{{"count",std::to_string(caps_refresh_timing.count)},
            {"last_us",std::to_string(caps_refresh_timing.last_us)},{"total_us",std::to_string(caps_refresh_timing.total_us)},
            {"max_us",std::to_string(caps_refresh_timing.max_us)},{"scope","Wardrobe capability refresh only; includes fresh proof and receipt checks"}}},
        {"qualification_timing",json::Value::Object{{"source_bytes",phase_timing_json(qualification_timing.source_bytes)},
            {"capability",phase_timing_json(qualification_timing.capability)},{"native_bindings",phase_timing_json(qualification_timing.native_bindings)},{"host_capture",phase_timing_json(qualification_timing.host_capture)},
            {"receipt_identity",phase_timing_json(wardrobe_receipt_timing.identity)},{"receipt_read",phase_timing_json(wardrobe_receipt_timing.read)},
            {"receipt_parse",phase_timing_json(wardrobe_receipt_timing.parse)}}},
        {"runtime_clock",json::Value::Object{{"profile_verified",feature_qualification.runtime_clock_verified},{"timer_available",runtime_clock.timer_available},
            {"game_ms",std::to_string(runtime_clock.timer_ms)},{"host_ms",std::to_string(runtime_clock.host_ms)},
            {"comparison_available",runtime_clock.comparison_available},{"host_delta_ms",std::to_string(runtime_clock.host_delta_ms)},
            {"game_delta_ms",std::to_string(runtime_clock.game_delta_ms)},{"advancing",runtime_clock.advancing},
            {"time_of_day_available",runtime_clock.clock_available},{"hours",runtime_clock.hours},{"minutes",runtime_clock.minutes},
            {"pause_status","unavailable: no verified binding"},{"cutscene_status","unavailable: no verified binding"},
            {"interpretation","A non-advancing sample does not establish pause or cutscene state"}}},
        {"waypoint_travel",json::Value::Object{{"queued",deferred_travel.has_value()},{"queue_message",deferred_travel_message},{"active",trainer->travel().active()||deferred_travel.has_value()},{"verified",!deferred_travel&&trainer->travel().verified()},{"message",trainer->travel().message()},
            {"phase",trainer->travel().phase()},{"pending_reason",trainer->travel().pending_reason()},{"freeze_owned",trainer->travel().freeze_owned()},{"freeze_owner_uid",std::to_string(trainer->travel().freeze_owner_uid())},{"freeze_owner_program",std::to_string(trainer->travel().freeze_owner_program())},
            {"focus_owned",trainer->travel().focus_owned()},{"move_submitted",trainer->travel().move_submitted()},{"moved",trainer->travel().moved()},{"owned_cleanup_recoverable",trainer->travel().owned_cleanup_recoverable()},
            {"recovery_confirmed",trainer->travel().recovery_confirmed()},{"recovery_timed_out",trainer->travel().recovery_timed_out()},
            {"release_attempts",static_cast<int>(trainer->travel().release_attempts())},{"release_retry_ready",trainer->travel().release_retry_ready()}}},
        {"vehicle_reference",vehicle_reference_status()},
        {"weapon_grants",weapon_grant_status(false)},
        {"weapon_audit",weapon_audit_status(false)},
        {"weapon_swap",weapon_swap_status()},
        {"catalog_display",json::Value::Object{{"ready",catalog_display_authorized()&&launch_catalog_install_attempted&&!launch_catalog_install_failed},{"pending",launch_catalog_required&&launch_catalog_state==StartupCatalogGate::Pending},{"message",launch_catalog_message},{"input_blocked",launch_catalog_inputs.blocked()},{"installation_acknowledged",launch_catalog_ack_written},{"released",!launch_catalog_required||launch_catalog_released},
            {"wardrobe",static_cast<int>(trainer->wardrobe().browse_items())},{"models",static_cast<int>(trainer->model_catalog_count())},
            {"weapons",static_cast<int>(trainer->features().catalogue().count(CatalogueKind::Weapon))},{"vehicles",static_cast<int>(trainer->features().catalogue().count(CatalogueKind::Vehicle))},{"armor",static_cast<int>(trainer->features().catalogue().count(CatalogueKind::Armor))}}},
        {"catalogue_features",json::Value::Object{{"active",trainer->features().active()},{"stage",trainer->features().stage()},{"message",trainer->features().message()},
            {"fault_id_observed",trainer->features().last_fault_id_observed()},{"published_fault_id",std::to_string(trainer->features().last_fault_id())},{ "vehicle_result_observed",trainer->features().vehicle_result_observed()},{"vehicle_word20",std::to_string(trainer->features().vehicle_result_words()[0])},{"vehicle_word28",std::to_string(trainer->features().vehicle_result_words()[1])},{"vehicle_word30",std::to_string(trainer->features().vehicle_result_words()[2])},{ "vehicle_failure",trainer->features().vehicle_failure()},{"vehicle_actual_model",std::to_string(trainer->features().vehicle_actual_model())},{"weapon_ammo_verified",feature_qualification.weapon_ammo_verified},{"navigation_profile_verified",feature_qualification.navigation_profile_verified},
            {"weapons",static_cast<int>(trainer->features().catalogue().count(CatalogueKind::Weapon))},{"vehicles",static_cast<int>(trainer->features().catalogue().count(CatalogueKind::Vehicle))},{"armor",static_cast<int>(trainer->features().catalogue().count(CatalogueKind::Armor))},
            {"models",static_cast<int>(trainer->model_catalog_count())},{"model_candidates",static_cast<int>(trainer->model_candidate_count())},
            {"native_profile_verified",feature_qualification.native_profile_verified},{"item_wrapper_verified",feature_qualification.item_wrapper_verified},{"vehicle_wrapper_verified",feature_qualification.vehicle_wrapper_verified},{ "vehicle_context_verified",feature_qualification.vehicle_context_verified},{"armor_index_verified",feature_qualification.armor_index_verified},
            {"task_object",std::to_string(trainer->features().task_object())},{"confirmed",static_cast<int>(trainer->features().confirmed())},{"skipped",static_cast<int>(trainer->features().skipped())},{"rejected",static_cast<int>(trainer->features().rejected())},{"item_result",std::to_string(trainer->features().item_result())},{"last_task_status",static_cast<int>(trainer->features().last_task_status())},{"vehicle_wrapper_offset",std::to_string(feature_qualification.vehicle_wrapper_offset)},{"verified",trainer->features().verified()}}},
        {"weapon_selection",json::Value::Object{{"key",std::to_string(trainer->selected_weapon_key())},{"index",static_cast<int>(trainer->selected_weapon_index())},{"pending",trainer->weapon_selection_pending()},{"verified",trainer->weapon_selection_verified()},{"message",trainer->weapon_selection_message()}}},
        {"feature_gameplay",json::Value::Object{{"id",feature_job_id},{"pending",feature_job_pending},{"operation",feature_job_action},{"stage",vehicle_control_action(feature_job_action)?(trainer->vehicle_control_pending()?"pending-vehicle-action":trainer->vehicle_control_result().verified?"states-confirmed":trainer->vehicle_control_result().submitted?"submitted-unverified":"not-submitted"):feature_job_action=="armor.equip"?trainer->owned_armor().stage():trainer->features().stage()},{"message",vehicle_control_action(feature_job_action)?trainer->vehicle_control_result().message:feature_job_action=="armor.equip"?trainer->owned_armor().message():trainer->features().message()}}},
        {"owned_armor",json::Value::Object{{"active",trainer->owned_armor().active()},{"stage",trainer->owned_armor().stage()},{"message",trainer->owned_armor().message()},{"inventory_id",std::to_string(trainer->owned_armor().inventory_id())},{"item",std::to_string(trainer->owned_armor().item())},{"transaction",trainer->owned_armor().transaction()},{"equipped_verified",trainer->owned_armor().equipped_verified()},{"protective_verified",trainer->owned_armor().protective_verified()},{"inventory_profile_verified",feature_qualification.armor_inventory_verified},{"parts_profile_verified",feature_qualification.armor_parts_verified},{"reason","Measured clothing-equip reason C2BB4AFA; native equipped bit and actual ArmorParts protection remain separate"}}},
        {"armor_profile",json::Value::Object{{"active",trainer->armor_profile().active()},{"restoration_receipt_held",trainer->armor_profile().held()},{"stage",trainer->armor_profile().stage()},{"message",trainer->armor_profile().message()},{"protective_verified",trainer->armor_profile().protective_verified()},{"prior_override",std::to_string(trainer->armor_profile().prior_override())},{"current_override",std::to_string(trainer->armor_profile().current_override())},{"profile_verified",feature_qualification.armor_profile_verified}}},
        {"research_pending",research_id},{"appearance",appearance_status()},{"skin_state",trainer->skin_state()},
        {"model_checks",model_checks},{"reference_state",trainer->reference_state()},{"reference_report",trainer->reference_report()},
        {"visual_replacement_verified",false},
        {"script_bridge",json::Value::Object{{"call_available",host_script_call_available(host)},
            {"strong_pins_available",host_strong_pins_available(host)},{"appearance_wrapper_enabled",true},
            {"process_qualified",appearance_qualification_type_current()!=0},
            {"stage",preview->stage()},{"message",preview->message()},{"task_object",std::to_string(preview->task_object())},
            {"resource_lease_held",preview->lease_held()},{"descriptor_low",std::to_string(preview->descriptor().low)},
            {"descriptor_high",std::to_string(preview->descriptor().high)},
            {"reason","Process qualification required; experimental full outfit, not wardrobe retention or visual proof"}}},
        {"mandy_with_clothes",json::Value::Object{{"candidate_available",composition_port&&composition_port->passive_mandy_qualified()},{"active",mandy_preflight_active||(mandy_clothes_job&&composition_controller->active())},{"message",mandy_clothes_message},{"states_verified",mandy_clothes_verified},{"visual_verified",false},{"resources_held",(mandy_clothes_job||mandy_preflight_active)&&((composition_assets&&composition_assets->held())||composition_controller->lease_held())},{"scope","Active logical Lucia only; fixed Mandy32 core plus exact retained current clothes/unknown/body details; scene coverage unverified"}}},
        {"appearance_persistence",persistence_status()},
        {"appearance_watch",json::Value::Object{{"enabled",appearance_watch.enabled()},{"attempts",static_cast<int>(appearance_watch.attempts())},
            {"generation",std::to_string(appearance_watch.generation())},{"message",appearance_watch.message()},
            {"identity_readback_available",native->available_hash(kSelectedKitStateNative)},{"head_hair_body_states",watched_states},
            {"scope","Active Lucia player only; full outfit changes clothes; clones/cutscenes unqualified"}}},
        {"selective_identity",json::Value::Object{{"merge_adapter_available",identity_apply_available()},
            {"last_apply",json::Value::Object{{"sequence",std::to_string(identity_attempt.sequence)},{"descriptor_low",std::to_string(identity_attempt.low)},
                {"descriptor_high",std::to_string(identity_attempt.high)},{"key",std::to_string(static_cast<std::uint32_t>(identity_attempt.low))},
                {"state",std::to_string(static_cast<std::uint32_t>(identity_attempt.low>>32))},{"host_code",identity_attempt.code},{"host_called",identity_attempt.called},
                {"selector_before",std::to_string(identity_attempt.before)},{"selector_after",std::to_string(identity_attempt.after)},
                {"selector_checked",identity_attempt.selector_checked},{"summary",identity_apply_text()}}},
            {"merge_status","Unverified candidate only; final coexistence and clothing checks required"},
            {"stage",selective->stage()},{"message",selective->message()},{"lease_held",selective->lease_held()},
            {"task_object",std::to_string(selective->task_object())},{"confirmed_leaves",static_cast<int>(selective->confirmed_leaves())},
            {"wardrobe_verified",false},{"global_coverage_verified",false}}},
        {"wardrobe",json::Value::Object{{"source",wardrobe_source(trainer->wardrobe().source())},{"body",wardrobe_body(trainer->wardrobe().body())},
            {"pending",trainer->wardrobe().pending()},{"catalog_ready",trainer->wardrobe().catalog_ready()},
            {"staged_categories",static_cast<int>(trainer->wardrobe().staged_count())},{"message",trainer->wardrobe().message()},
            {"category",trainer->wardrobe().category()?trainer->wardrobe().category()->label:""},
            {"item",trainer->wardrobe().item()?trainer->wardrobe().item()->label:""},
            {"offset",static_cast<int>(trainer->wardrobe().page_offset())},{"total_items",static_cast<int>(trainer->wardrobe().total_items())},
            {"has_more",trainer->wardrobe().has_more()},{"mandy_identity_protected",true},
            {"preview_available",trainer->wardrobe().capabilities().preview},{"apply_available",trainer->wardrobe().capabilities().apply},
            {"remove_available",trainer->wardrobe().capabilities().remove},{"restore_scene_available",trainer->wardrobe().capabilities().restore_scene},{"reset_captured_available",trainer->wardrobe().capabilities().reset_captured}}},
        {"composition_source",json::Value::Object{{"abi_bytes",composition_port&&composition_port->passive_qualified()?24:0},{"provider_message",composition_assets?composition_assets->message():"unavailable"},{"provider_status",composition_assets?static_cast<int>(composition_assets->last_status()):0},{"provider_task",composition_assets?std::to_string(composition_assets->task_object()):"0"},{"provider_low",composition_assets?std::to_string(composition_assets->descriptor().low):"0"},{"provider_high",composition_assets?std::to_string(composition_assets->descriptor().high):"0"}}},
        {"wardrobe_retained_ownership",json::Value::Object{{"targeted_parts",static_cast<int>(wardrobe_flow?wardrobe_flow->addon_parts():0u)},{"actual_player_parts",static_cast<int>(player_jason_wardrobe?player_jason_wardrobe->addon_parts():0u)},{"composition_parts",static_cast<int>(composition_session.addon_parts())},{"targeted_baseline",wardrobe_flow&&wardrobe_flow->has_baseline()},{"targeted_stage",wardrobe_flow?wardrobe_flow->stage():"unavailable"},{"targeted_message",wardrobe_flow?wardrobe_flow->message():"unavailable"},{"scope","Retained per-controller ownership claims; independent of last operation; a captured baseline does not establish that the current identity still permits Reset"}}},
        {"wardrobe_flow",json::Value::Object{{"active",wardrobe_runtime_active()||(wardrobe_provider_wrapped&&wardrobe_provider&&wardrobe_provider->active())},{"stage",wardrobe_provider_wrapped&&wardrobe_provider&&!wardrobe_provider->dispatched()?wardrobe_provider->stage():wardrobe_runtime_stage()},{"message",wardrobe_provider_wrapped&&wardrobe_provider&&!wardrobe_provider->dispatched()?wardrobe_provider->message():wardrobe_runtime_message()},{"verified",wardrobe_provider_wrapped?wardrobe_provider->verified()&&wardrobe_provider_job_verified&&wardrobe_provider_intent_recorded:wardrobe_runtime_verified()},{"captured",wardrobe_runtime_captured()},{"addon_parts",static_cast<int>(wardrobe_runtime_addon_parts())},{"actor_acknowledged",composition_controller->actor_acknowledged()},{"recovery_pending",composition_controller->recovery_pending()},{"rollback_verified",composition_controller->rollback_verified()}}},
        {"body_detail",json::Value::Object{{"requested",body_detail_requested},{"stage",body_detail->stage()},{"message",body_detail->message()},
            {"active",body_detail->active()},{"resources_held",body_detail->lease_held()},{"selected_state_observed",body_detail_observed},{"selected_state",std::to_string(body_detail_actual)},
            {"provider_lease_held",body_detail->provider_lease_held()},{"child_lease_held",body_detail->child_lease_held()},
            {"state_verified",body_detail->states_verified()},{"identity_preserved",body_detail->identity_preserved()},{"visual_fit_verified",false},{"separate_from_clothing",true}}},
        {"wardrobe_recovery",json::Value::Object{{"retry_available",current_wardrobe_recovery()!=WardrobeRecoveryRoute::None},{"join_available",trainer->wardrobe().gameplay_recovery_pending()},
            {"model_job",wardrobe_model_job},{"model_pending",trainer->wardrobe().pending()},{"job_revision",std::to_string(wardrobe_job.revision)},
            {"intent_epoch",std::to_string(wardrobe_intent_epoch)},{"current_epoch",std::to_string(user_intent_epoch)},
            {"leaf_job",wardrobe_leaf_job},{"leaf_active",clothing_leaf&&clothing_leaf->active()},{"leaf_held",clothing_leaf&&clothing_leaf->held()},{"leaf_recovery",clothing_leaf&&clothing_leaf->recovery_pending()},
            {"leaf_stage",clothing_leaf?clothing_leaf->stage():"unavailable"},{"leaf_message",clothing_leaf?clothing_leaf->message():"unavailable"},
            {"composition_active",composition_controller&&composition_controller->active()},{"composition_held",composition_controller&&composition_controller->lease_held()},{"composition_recovery",composition_controller&&composition_controller->recovery_pending()},
            {"composition_stage",composition_controller?composition_controller->stage():"unavailable"},{"composition_message",composition_controller?composition_controller->message():"unavailable"},
            {"provider_wrapped",wardrobe_provider_wrapped},{"provider_dispatched",wardrobe_provider_dispatched},{"provider_active",wardrobe_provider&&wardrobe_provider->active()},{"provider_held",wardrobe_provider&&wardrobe_provider->held()},
            {"blocker",current_wardrobe_recovery()==WardrobeRecoveryRoute::None?wardrobe_recovery_blocker():""}}},
        {"wardrobe_gameplay",json::Value::Object{{"id",wardrobe_job_id},{"pending",wardrobe_gameplay_pending},{"stage",wardrobe_provider_wrapped&&wardrobe_provider&&!wardrobe_provider->dispatched()?wardrobe_provider->stage():wardrobe_runtime_stage()},
            {"message",wardrobe_provider_wrapped&&wardrobe_provider&&!wardrobe_provider->dispatched()?wardrobe_provider->message():wardrobe_runtime_message()},{"confirmed",static_cast<int>(wardrobe_provider_wrapped&&!wardrobe_provider->verified()?0:wardrobe_runtime_confirmed())},{"verified",wardrobe_provider_wrapped?wardrobe_provider->verified()&&wardrobe_provider_job_verified&&wardrobe_provider_intent_recorded:wardrobe_runtime_verified()},
            {"resources_held",wardrobe_runtime_held()||(wardrobe_provider_wrapped&&wardrobe_provider->held())},{"provider_pending",wardrobe_provider_wrapped&&wardrobe_provider->active()},{"scope","Complete current identity/hair retained with registered clothing; cross-model fit remains unverified; inventory is not deleted"}}}};
}
void advance_clothing(std::uint64_t now){
    static std::string previous_provider;
    if(composition_assets&&composition_assets->message()!=previous_provider){previous_provider=composition_assets->message();log("Source provider: "+previous_provider);}
    const auto prior_mandy=mandy_clothes_message;advance_mandy_preflight(now);
    if(wardrobe_provider_wrapped&&wardrobe_provider){
        wardrobe_provider->advance(now,user_intent_epoch);
        if(wardrobe_provider->ready()&&!wardrobe_provider_dispatched){
            bool same=true;if(wardrobe_job.operation==WardrobeOperation::Apply||wardrobe_job.operation==WardrobeOperation::Preview){std::vector<CompositionChoice> fresh;std::string why;same=garment_catalog.composition_choices(wardrobe_job,registered_clothing_policy,fresh,why,false,current_wardrobe_body())&&fresh.size()==wardrobe_provider->choices().size();
                if(same)for(std::size_t i=0;i<fresh.size();++i){const auto& a=fresh[i];const auto& b=wardrobe_provider->choices()[i];same&=a.key==b.key&&a.state==b.state&&a.category==b.category&&a.enabled==b.enabled;}}
            const auto started=same?start_composition(wardrobe_job,&wardrobe_provider->choices()):ActionResult{false,"Captured clothing metadata/ownership changed during source preparation"};
            wardrobe_provider_dispatched=started.ok;wardrobe_provider->dispatched(started.ok,now);
        }
    }
    refresh_wardrobe_recovery_readiness();
    garments->advance(now);const auto previous=wardrobe_runtime_message();composition_controller->advance(now);if(clothing_leaf&&!(wardrobe_flow_job&&targeted_clothing&&targeted_clothing->active()))clothing_leaf->advance(now);if(targeted_clothing)targeted_clothing->advance(now);if(wardrobe_flow)wardrobe_flow->advance(now);if(player_jason_wardrobe)player_jason_wardrobe->advance(now);trainer->set_appearance_busy(appearance_busy());
    if(mandy_clothes_job&&!mandy_preflight_active){mandy_clothes_message=composition_controller->message();if(!composition_controller->active()){mandy_clothes_verified=composition_controller->states_verified()&&!composition_controller->lease_held();mandy_clothes_job=false;if(mandy_clothes_verified){if(pending_replacement_profile)selected_replacement=*pending_replacement_profile;pending_replacement_profile.reset();if(persistence)persistence->replacement_profile(selected_replacement.model,selected_replacement.expected_descriptor(),replacement_source_parts);record_appearance_intent(keep_intent_epoch,keep_selected_look);if(keep_selected_look){const auto kept=keep_look_policy(true,false);trainer->set_message(kept.message);log(kept.message);}replacement_startup_redirect=false;}else{pending_replacement_profile.reset();trainer->set_number("replacement.model",selected_replacement.id=="vicki"?1:0);if(persistence)persistence->user_failed(keep_intent_epoch,now);}}}
    if(prior_mandy!=mandy_clothes_message){trainer->set_message(mandy_clothes_message);log(mandy_clothes_message);publish_ui(UiCommit::Status,status());}
    if(previous!=wardrobe_runtime_message()){trainer->set_message(wardrobe_runtime_message());log(wardrobe_runtime_message());publish_ui(UiCommit::Status,status());}
    if(wardrobe_gameplay_pending&&!wardrobe_runtime_active()&&!composition_controller->active()){
        if(wardrobe_provider_wrapped){
            if(!wardrobe_provider_dispatched){if(wardrobe_provider->active()||wardrobe_provider->held())return;}
            else if(!wardrobe_provider_job_finished){
                if(wardrobe_runtime_held())return;
                const bool reset_recovered=wardrobe_job.operation==WardrobeOperation::Reset&&wardrobe_runtime_stage()=="rolled-back";
                wardrobe_provider_job_verified=wardrobe_runtime_verified()||reset_recovered;
                // Snapshot the successful explicit choice while metadata is held;
                // failure leaves old intent suspended, never silently adopted.
                if(wardrobe_provider_job_verified)wardrobe_provider_intent_recorded=record_appearance_intent(wardrobe_intent_epoch,false);
                wardrobe_provider->job_finished(wardrobe_provider_job_verified,now);wardrobe_provider_job_finished=true;
            }
            if(wardrobe_provider->active()||wardrobe_provider->held())return;
        }
        const auto message=wardrobe_provider_wrapped&&wardrobe_provider_job_verified&&!wardrobe_provider_intent_recorded?std::string("Clothing applied, but chosen-intent capture failed; automatic preservation remains suspended"):wardrobe_provider_wrapped?wardrobe_provider->message():wardrobe_runtime_message();const auto current=wardrobe_provider_wrapped?composition_port->observe_selected():composition_port->capture();
        const bool recovered_reset=wardrobe_job.operation==WardrobeOperation::Reset&&wardrobe_runtime_stage()=="rolled-back";
        const bool verified=wardrobe_provider_wrapped?wardrobe_provider_job_verified&&wardrobe_provider_intent_recorded&&wardrobe_provider->verified():(wardrobe_runtime_verified()||recovered_reset)&&!wardrobe_runtime_held();
        if(!wardrobe_flow_job&&!wardrobe_leaf_job&&wardrobe_plan&&current)composition_session.completed(*wardrobe_plan,*current,verified);
        WardrobeReply reply;reply.ok=verified;reply.status=reply.ok?WardrobeStatus::Available:WardrobeStatus::Failed;reply.message=message;reply.caps=current_wardrobe_caps(wardrobe_job.source);reply.summary={reply.message,"All nonclothing identity/unknown parts are retained; only qualified addon-added native body parts can be removed by Reset; visual garment fit remains unverified."};
        if(wardrobe_model_job)trainer->receive_wardrobe(std::move(reply),wardrobe_job.revision);wardrobe_gameplay_pending=false;
        if(!wardrobe_provider_wrapped){if(verified)record_appearance_intent(wardrobe_intent_epoch,false);else if(persistence)persistence->user_failed(wardrobe_intent_epoch,now);}
        else if(!wardrobe_provider_job_verified&&persistence)persistence->user_failed(wardrobe_intent_epoch,now);
        reply_outbox->publish_wardrobe_result(json::dump(json::Value::Object{{"id",wardrobe_job_id},{"ok",verified},{"completed",true},{"operation",wardrobe_operation(wardrobe_job.operation)},
            {"message",message},{"source_resources_held",wardrobe_provider_wrapped&&wardrobe_provider->held()},{"applied_verified",wardrobe_provider_wrapped?wardrobe_provider_job_verified:verified},{"confirmed",verified?static_cast<int>(wardrobe_runtime_confirmed()):0},{"identity_preserved",verified},{"workflow",true},{"addon_parts",static_cast<int>(wardrobe_runtime_addon_parts())}})+'\n');
        native_menu_commands.complete_owned(NativeCommandOwner::Wardrobe,wardrobe_job_id,verified,!wardrobe_runtime_held()&&!(wardrobe_provider_wrapped&&wardrobe_provider->held()),message);
        wardrobe_provider_wrapped=false;publish_ui(UiCommit::Status,status());
    }
}
void advance_body_detail(std::uint64_t now){const auto previous=body_detail->message();const bool was_active=body_detail->active();body_detail->advance(now);trainer->set_appearance_busy(appearance_busy());if(previous!=body_detail->message()||(was_active&&!body_detail->active())){observe_body_detail();if(was_active&&!body_detail->active()&&body_detail->states_verified()&&!wardrobe_gameplay_pending)record_appearance_intent(body_intent_epoch,false);trainer->set_message(body_detail->message());log("Body detail: "+body_detail->message());publish_ui(UiCommit::Status,status());}}
void poll_wardrobe() {
    if(wardrobe_id.empty())return;
    const auto raw=read_file(home/L"wardrobe_reply.json",1048576);if(raw.empty())return;
    try {
        const auto envelope=json::parse(raw,1048576);const auto id=field(envelope,"id");if(id!=wardrobe_id||id==last_wardrobe_reply_id)return;
        WardrobeReply reply;const auto* okay=envelope.get("ok");reply.ok=okay&&okay->boolean();reply.message=field(envelope,"error");if(reply.message.empty())if(const auto* error=envelope.get("error"))reply.message=field(*error,"message");
        using MetadataKey=std::pair<std::uint32_t,std::uint32_t>;
        struct Candidate{std::size_t index;std::uint32_t key,state,category;};
        std::vector<pm::appearance::composition::MetadataQuery> metadata_queries;
        std::vector<Candidate> candidates;
        std::map<MetadataKey,std::uint32_t> metadata_categories;
        if(const auto* result=envelope.get("result")){
            const auto state=field(*result,"status");
            reply.status=state=="available"?WardrobeStatus::Available:state=="partial"?WardrobeStatus::Partial:state=="verified_empty"?WardrobeStatus::VerifiedEmpty:state=="unavailable"?WardrobeStatus::Unavailable:WardrobeStatus::Failed;
            if(reply.message.empty())reply.message=field(*result,"message");reply.scene_snapshot_id=field(*result,"scene_snapshot_id");reply.catalog_id=field(*result,"catalog_id");
            auto boolean=[](const json::Value& object,const char* key){const auto* value=object.get(key);return value&&value->boolean();};
            if(const auto* caps=result->get("caps"))reply.caps={boolean(*caps,"browse"),boolean(*caps,"preview"),boolean(*caps,"apply"),boolean(*caps,"restore_scene"),boolean(*caps,"remove"),boolean(*caps,"preserve_identity")};
            auto integer=[](const json::Value& object,const char* key,std::uint32_t fallback){const auto* value=object.get(key);if(!value)return fallback;const auto number=value->number(-1);if(number<0||number>1000000||number!=std::trunc(number))throw std::runtime_error("Invalid wardrobe pagination");return static_cast<std::uint32_t>(number);};
            const auto* pagination=result->get("pagination");if(!pagination)pagination=result;
            reply.offset=integer(*pagination,"offset",0);reply.limit=integer(*pagination,"limit",50);reply.total_items=integer(*pagination,"total_items",0);reply.has_more=boolean(*pagination,"has_more");
            if(const auto* values=result->get("summary"))if(const auto* array=std::get_if<json::Value::Array>(&values->data)){if(array->size()>64)throw std::runtime_error("Wardrobe summary exceeds bound");for(const auto& line:*array)reply.summary.push_back(line.text());}
            if(const auto* values=result->get("categories"))if(const auto* array=std::get_if<json::Value::Array>(&values->data)){if(array->size()>1024)throw std::runtime_error("Wardrobe category count exceeds bound");for(const auto& entry:*array){const auto kind=field(entry,"kind");reply.categories.push_back({field(entry,"id"),field(entry,"label"),kind=="clothing"?WardrobeKind::Clothing:kind=="identity"?WardrobeKind::Identity:WardrobeKind::Unknown});}}
            auto key=[](const json::Value& object,const char* name){const auto* value=object.get(name);if(!value)return std::uint32_t{};auto text=value->text();if(text.empty())return std::uint32_t{};if(text.starts_with("0x"))text.erase(0,2);std::uint32_t parsed_key{};const auto parsed=std::from_chars(text.data(),text.data()+text.size(),parsed_key,16);return parsed.ec==std::errc{}&&parsed.ptr==text.data()+text.size()?parsed_key:0u;};
            if(const auto* values=result->get("items"))if(const auto* array=std::get_if<json::Value::Array>(&values->data)){if(array->size()>50)throw std::runtime_error("Wardrobe page exceeds50items");for(const auto& entry:*array){const auto body=field(entry,"body");WardrobeItem item{field(entry,"id"),field(entry,"category"),field(entry,"label"),body=="current"?WardrobeBodyTag::Current:body=="female"?WardrobeBodyTag::Female:body=="male"?WardrobeBodyTag::Male:body=="any"?WardrobeBodyTag::Any:WardrobeBodyTag::Unknown,boolean(entry,"compatible"),boolean(entry,"ownership_known"),boolean(entry,"owned"),boolean(entry,"scene")};item.key=key(entry,"key");if(!item.key)item.key=key(entry,"kit");item.state=key(entry,"state");const auto runtime=key(entry,"runtime_key"),runtime_state=key(entry,"runtime_state");if(runtime&&runtime_state){item.key=runtime;item.state=runtime_state;item.runtime_mapping_verified=field(entry,"runtime_mapping_creation")==std::to_string(process_creation_token())&&entry.get("runtime_mapping_pid")&&entry.get("runtime_mapping_pid")->number(-1)==static_cast<double>(GetCurrentProcessId());}if(!item.runtime_mapping_verified&&wardrobe_query.source==WardrobeSource::Owned&&boolean(entry,"runtime_candidate_available")&&field(entry,"runtime_candidate_basis")=="experimental_same_key_catalog"&&field(entry,"runtime_candidate_creation")==std::to_string(process_creation_token())&&entry.get("runtime_candidate_pid")&&entry.get("runtime_candidate_pid")->number(-1)==static_cast<double>(GetCurrentProcessId())){const auto candidate=key(entry,"runtime_candidate_key"),candidate_state=key(entry,"runtime_candidate_state"),category=key(entry,"runtime_candidate_category");if(candidate&&candidate_state&&category&&item.ownership_known&&item.owned){candidates.push_back({reply.items.size(),candidate,candidate_state,category});metadata_queries.push_back({candidate,candidate_state});}}set_verified_wardrobe_variant(item,field(entry,"variant_group"),boolean(entry,"variant_group_verified"));set_prepared_wardrobe_metadata(item,boolean(entry,"application_mapped"),field(entry,"application_blocker"),field(entry,"family_id"),field(entry,"variant_id"),field(entry,"variant_label"),field(entry,"style_id"),boolean(entry,"family_verified"),boolean(entry,"variant_verified"),boolean(entry,"style_verified"),field(entry,"style_label"));metadata_queries.push_back({item.key,item.state});reply.items.push_back(std::move(item));}}
        }
        if(reply.message.empty()&&!reply.summary.empty())reply.message=reply.summary.front();
        if(reply.ok){
            if(metadata_queries.size()>128)throw std::runtime_error("Wardrobe metadata batch exceeds bound");
            const auto metadata=composition_port?composition_port->observe_metadata(metadata_queries):std::nullopt;
            if(metadata&&metadata->size()==metadata_queries.size())for(const auto& part:*metadata)
                if(part.registered&&part.kind==CompositionKind::Clothing)metadata_categories[{part.key,part.state}]=part.category;
            const GarmentCatalog::Policy page_policy=[&](auto key,auto state){const auto found=metadata_categories.find({key,state});return found==metadata_categories.end()?0u:found->second;};
            for(const auto& candidate:candidates)if(candidate.index<reply.items.size()&&page_policy(candidate.key,candidate.state)==candidate.category){
                auto& item=reply.items[candidate.index];item.key=candidate.key;item.state=candidate.state;item.runtime_catalog_candidate=true;
            }
            const bool ready=composition_ready(true);
            garment_catalog.ingest(reply,wardrobe_query.source,wardrobe_query.operation,page_policy,ready,current_wardrobe_body(),ready);reply.caps=current_wardrobe_caps(wardrobe_query.source);
            for(auto& item:reply.items)set_verified_wardrobe_variant(item,std::move(item.variant_group),item.variant_group_verified);
        }
        const bool background=trainer->wardrobe().background_catalog_pending();
        last_wardrobe_reply_id=id;wardrobe_id.clear();const auto result=trainer->receive_wardrobe(std::move(reply),wardrobe_revision);native_menu_changed();
        const auto& model=trainer->wardrobe();
        if(wardrobe_publication.allow(GetTickCount64(),model.publication_generation(),background,model.browse_preparing(),result.ok,trainer->open())){
            if(background&&result.ok)log("Wardrobe: "+std::to_string(model.browse_items())+" indexed choices resident"+(model.browse_preparing()?"; preparing remaining categories":"; supplied catalog ready"));
            else log(result.message);
            publish_ui(UiCommit::Status,status());
        }
    }catch(const std::exception& error){wardrobe_id.clear();WardrobeReply reply;reply.message=std::string("Wardrobe reply refused: ")+error.what();trainer->receive_wardrobe(std::move(reply),wardrobe_revision);native_menu_changed();log(trainer->last());publish_ui(UiCommit::Status,status());}
}
void poll_research() {
    const auto text=read_file(home/L"research_reply.json");if(text.empty())return;
    try{
        auto reply=json::parse(text);auto id=field(reply,"id");if(id.empty()||id==last_reply_id||id!=research_id)return;
        last_reply_id=id;research_id.clear();
        auto* okay=reply.get("ok");bool ok=okay&&okay->boolean();std::vector<std::string> lines;
        if(auto* result=reply.get("result"))if(auto* summary=result->get("summary"))if(auto* array=std::get_if<json::Value::Array>(&summary->data))for(const auto& line:*array)if(auto* s=std::get_if<std::string>(&line.data))lines.push_back(*s);
        if(!ok){auto message=field(reply,"error");lines.insert(lines.begin(),message.empty()?"Save worker refused request":message);}
        if(lines.empty())lines.emplace_back(ok?"Save-worker operation completed; reload acceptance not implied":"Save-worker operation failed");
        trainer->set_summary(std::move(lines));trainer->set_message(trainer->summary().front());
        publish_ui(UiCommit::Status,status());log("save reply "+id+": "+trainer->last());
    }catch(const std::exception& e){log(std::string("Ignored malformed research reply: ")+e.what());}
}
ActionResult ui_action(const json::Value& q) {
    const auto action=field(q,"action"),value=field(q,"value");
    if(const auto* expected=q.get("expected_actor")){
        if(action!="activate"||value!="player.heal"||!feature_qualification.native_profile_verified||!native->available("PLAYER_PED_ID"))return {false,"Actor precondition is unavailable for this action"};
        const auto actor=slot_value<Entity>(native->call("PLAYER_PED_ID",{}));
        if(!trainer->health_observation_matches(actor,field(*expected,"low"),field(*expected,"high"),field(*expected,"revision")))
            return {false,"Player changed since SDK observation; no health mutation was submitted"};
    }
    refresh_wardrobe_recovery_readiness();
    // Capability display work belongs to an actual UI request, not idle gameplay.
    // Backend actions still perform their own fresh process/native checks.
    if(!wardrobe_gameplay_pending)trainer->update_wardrobe_caps(current_wardrobe_caps(trainer->wardrobe().source()));
    if(action=="open"){trainer->show(true);return {true,"Menu opened"};}
    if(action=="close"){trainer->show(false);return {true,"Menu closed"};}
    if(action=="page")return {trainer->set_page(value),"Page selection: "+value};
    if(action=="select")return {trainer->select(value),"Row selection: "+value};
    if(action=="set"){auto* n=q.get("number");return {n&&trainer->set_number(value,n->number(-1e300)),"Numeric selection: "+value};}
    if(action=="up"){trainer->move(-1);return {true,"Moved up"};}
    if(action=="down"){trainer->move(1);return {true,"Moved down"};}
    if(action=="left")return trainer->adjust(-1);
    if(action=="right")return trainer->adjust(1);
    if(action=="back"){trainer->back();return {true,"Back"};}
    if(action=="activate"){const auto result=trainer->activate(value.empty()?trainer->rows()[trainer->cursor()].id:value);native_menu_changed();return result;}
    if(action=="status")return {true,"Status captured"};
    return {false,"Unknown UI action"};
}
// The ABI producer never touches Trainer. Resolve its stable identifiers only
// here, on the same script thread as ordinary F4/file-transport actions.
void finish_native_operation_owner(){
    if(!native_operation_owner||!trainer)return;
    const auto operation=*native_operation_owner;bool terminal=false,verified=false;
    if(operation.owner==NativeCommandOwner::Travel){
        terminal=!trainer->travel().active()&&!deferred_travel&&!trainer->benchmark().active();
        verified=terminal&&trainer->travel().verified();
    }else if(operation.owner==NativeCommandOwner::Appearance){
        terminal=!appearance_busy()&&!wardrobe_gameplay_pending;
        verified=terminal&&mandy_clothes_verified&&(operation.action=="mandy.keepclothes"||operation.action=="replacement.preserve.vicki"||operation.action=="replacement.apply"||operation.action.starts_with("replacement.choose."));
        if(operation.action=="mandy.bodyon"||operation.action=="mandy.bodyoff")verified=terminal&&body_detail&&body_detail->states_verified();
    }else if(operation.owner==NativeCommandOwner::Cheat){
        terminal=!trainer->cheats().cleanup_pending();
        verified=terminal&&operation.action=="player.stamina"&&trainer->cheats().stamina()==operation.desired;
    }
    if(!terminal)return;
    const auto message=verified?"Action readback confirmed; owned cleanup completed":"Action owner completed and released resources; independent effect verification unavailable";
    native_menu_commands.complete_owned(operation.owner,operation.token,verified,true,message);
    native_operation_owner.reset();trainer->set_message(message);native_menu_changed();
}
// The gameplay script owns all model drafts and native/backend invocation.
// Paused frontend browsing only reads the immutable tree and queues IDs.
void advance_native_menu_commands(){
    NativeMenuCommandV1 command;std::uint64_t expected_generation{};std::vector<NativeMenuDraftV2> drafts;
    if(!native_menu_commands.take(command,&expected_generation,&drafts))return;
    if(launch_catalog_inputs.blocked()){
        native_menu_commands.dispatched(command.id,{false,false,"Catalog preparation must finish before trainer actions; no action was submitted"});
        return;
    }
    try{
        refresh_native_menu_context(GetTickCount64(),true);
        refresh_wardrobe_recovery_readiness();
        if(!wardrobe_gameplay_pending)trainer->update_wardrobe_caps(current_wardrobe_caps(trainer->wardrobe().source()));
        const auto old_feature=feature_job_id,old_wardrobe=wardrobe_job_id;
        const bool was_busy=feature_work_active();
        const bool was_pending=appearance_busy()||was_busy||wardrobe_gameplay_pending||trainer->cheats().cleanup_pending()||trainer->travel().active()||deferred_travel.has_value()||trainer->benchmark().active();
        const auto result=expected_generation?apply_native_menu_command_v2(*trainer,command,expected_generation,native_menu_generation,drafts):apply_native_menu_command(*trainer,command);
        const std::string action=command.row_id.data();
        const bool activated=command.operation==static_cast<std::uint32_t>(NativeMenuOp::Activate);
        begin_feature_job(action,activated,result.accepted,was_busy);
        const bool pending=appearance_busy()||feature_work_active()||wardrobe_gameplay_pending||trainer->cheats().cleanup_pending()||trainer->travel().active()||deferred_travel.has_value()||trainer->benchmark().active();
        if(feature_job_pending&&(feature_job_id!=old_feature||action=="weapons.cancel"||action=="vehicle.cancel"))
            native_menu_commands.dispatched(command.id,result,true,NativeCommandOwner::Feature,feature_job_id);
        else if(wardrobe_gameplay_pending&&(wardrobe_job_id!=old_wardrobe||action=="wardrobe.cancel"||action=="wardrobe.reset"))
            native_menu_commands.dispatched(command.id,result,true,NativeCommandOwner::Wardrobe,wardrobe_job_id);
        else if(result.accepted&&activated&&(action.starts_with("teleport.")||action.starts_with("benchmark."))&&(trainer->travel().active()||deferred_travel||trainer->benchmark().active())){
            native_operation_owner=NativeOperationOwner{NativeCommandOwner::Travel,command.id,"native:"+std::to_string(command.id),action,false};
            native_menu_commands.dispatched(command.id,result,true,NativeCommandOwner::Travel,native_operation_owner->token);
        }else if(result.accepted&&activated&&appearance_busy()&&!was_pending){
            native_operation_owner=NativeOperationOwner{NativeCommandOwner::Appearance,command.id,"native:"+std::to_string(command.id),action,false};
            native_menu_commands.dispatched(command.id,result,true,NativeCommandOwner::Appearance,native_operation_owner->token);
        }else if(result.accepted&&activated&&trainer->cheats().cleanup_pending()){
            native_operation_owner=NativeOperationOwner{NativeCommandOwner::Cheat,command.id,"native:"+std::to_string(command.id),action,trainer->toggled(action)};
            native_menu_commands.dispatched(command.id,result,true,NativeCommandOwner::Cheat,native_operation_owner->token);
        }else native_menu_commands.dispatched(command.id,result,pending&&!was_pending);
        // A returned synchronous setter is terminal, not proof of its physical
        // effect. AcceptedOnly remains distinct from an owned/readback result.
        trainer->set_message(result.message);native_menu_changed();
    }catch(const std::exception&){
        native_menu_commands.interrupted(command.id);
    }
}

void poll_ui() {
    if(reply_outbox->reply_pending())return;
    const auto path=home/L"ui_request.json";const auto text=read_file(path);if(text.empty())return;
    std::string id;
    try{
        auto q=json::parse(text);id=field(q,"id");if(id.empty()||id.size()>160)throw std::runtime_error("Request id is required and bounded");
        std::error_code claim_error;const auto claimed=std::filesystem::remove(path,claim_error);
        if(claim_error){if(!request_claim_logged){log("UI request claim deferred; no action executed: "+claim_error.message());request_claim_logged=true;}return;}
        if(!claimed)return;request_claim_logged=false;
        if(id==last_ui_id){publish_ui(UiCommit::Reply,json::Value::Object{{"id",id},{"ok",false},{"error","Duplicate request id; action was not repeated"}});return;}
        last_ui_id=id;
        if(launch_catalog_inputs.blocked()&&field(q,"action")!="status"){
            publish_ui(UiCommit::Reply,json::Value::Object{{"id",id},{"ok",false},{"pending",false},{"completed",true},{"message","Catalog preparation must finish before trainer actions; no action was submitted"},{"result",status()}});
            publish_ui(UiCommit::Status,status());return;
        }
        // The explicit diagnostic transport may dispatch one semantic grab
        // without arming any OS input. Normal UI/hotkeys retain foreground rules.
        struct HoldDispatchGuard {bool previous{diagnostic_hold_dispatch};~HoldDispatchGuard(){diagnostic_hold_dispatch=previous;}} hold_dispatch_guard;
        diagnostic_hold_dispatch=diagnostic_action_lease.direct_hold_dispatch(field(q,"action"),field(q,"value"));
        const auto previous_job=wardrobe_job_id;const bool feature_was_busy=feature_work_active();auto out=ui_action(q);trainer->set_message(out.message);const auto feature=field(q,"value");begin_feature_job(feature,field(q,"action")=="activate",out.ok,feature_was_busy);bool pending_action=(trainer->benchmark().active()&&feature=="benchmark.return")||(wardrobe_gameplay_pending&&(previous_job!=wardrobe_job_id||feature=="wardrobe.cancel"||feature=="wardrobe.reset"))||(body_detail->active()&&(feature=="mandy.bodyon"||feature=="mandy.bodyoff"||feature=="mandy.bodycancel"))||(trainer->owned_armor().active()&&feature=="armor.equip")||(trainer->armor_profile().active()&&feature=="armor.profile")||(trainer->weapon_selection_pending()&&feature.starts_with("weapons.select."))||(trainer->features().active()&&feature.starts_with("vehicle.select."))||(trainer->features().active()&&(feature=="weapons.give"||feature=="weapons.giveall"||feature=="weapons.audit"||feature=="weapons.replace"||feature=="weapons.equip"||feature=="weapons.setselectedammo"||feature=="weapons.cancel"||feature=="vehicle.spawn"||feature=="vehicle.cancel"));
        pending_action=pending_action||trainer->vehicle_control_pending()||(feature=="vehicle.hop"&&vehicle_hop_controller&&vehicle_hop_controller->active())||(feature=="player.refill_stamina"&&trainer->cheats().stamina_refill_pending())||(feature.starts_with("player.model.")&&feature!="player.model.status"&&feature!="player.model.recover"&&player_transform_controller&&player_transform_controller->active());
        pending_action=pending_action||((feature=="tests.spawn.target"||feature.starts_with("world.spawn."))&&sandbox_spawner&&sandbox_spawner->busy());
        if(!out.ok||feature=="sandbox.observe")pending_action=false;
        diagnostic_action_lease.grant(feature,out.ok&&field(q,"action")=="activate",GetTickCount64());
        publish_ui(UiCommit::Reply,json::Value::Object{{"id",id},{"ok",out.ok},{"pending",pending_action},{"completed",!pending_action},{"message",out.message},{"result",status()}});
        publish_ui(UiCommit::Status,status());
        log("UI request "+id+": "+out.message);
    }catch(const std::exception& e){publish_ui(UiCommit::Reply,json::Value::Object{{"id",id},{"ok",false},{"error",e.what()}});std::error_code ignored;std::filesystem::remove(path,ignored);}
}
void poll_catalog_preparation(){
    if(!catalog_display_authorized()||(launch_catalog_required&&!launch_catalog_install_attempted))return;
    const auto raw=read_file(home/L"catalog_status.json",16384);if(raw.empty())return;
    try{
        const auto report=json::parse(raw,16384);const auto* pid=report.get("pid");
        if(!pid||pid->number()!=GetCurrentProcessId()||field(report,"creation_filetime")!=std::to_string(process_creation_token()))return;
        catalog_epoch=field(report,"epoch");const auto phase=field(report,"phase");catalog_phase=phase=="ready"?3u:phase=="partial"?2u:phase=="preparing"?1u:phase=="error"||phase=="failed"?4u:0u;
        const auto* count=report.get("item_count");const auto number=count?count->number():0;
        catalog_items=number>=0&&number<=1000000?static_cast<std::uint32_t>(number):0;
        const auto* available=report.get("available");
        const auto* broker=report.get("broker");const auto* restarts=broker?broker->get("restarts"):nullptr;
        trainer->wardrobe().set_preparation(field(report,"epoch"),available&&available->boolean(),field(report,"detail"),restarts&&restarts->number(-1)==0);
    }catch(const std::exception&){catalog_phase=4;}
}
void finish_read_only_wardrobe_timeout(){
    if(!trainer->wardrobe().take_read_only_timeout())return;
    const bool recover=trainer->wardrobe().take_read_only_recovery();
    if(wardrobe_id.empty())return;
    if(wardrobe_query.operation!=WardrobeOperation::Catalog&&wardrobe_query.operation!=WardrobeOperation::Capabilities&&wardrobe_query.operation!=WardrobeOperation::SceneSnapshot)return;
    const auto expired=wardrobe_id;last_wardrobe_reply_id=expired;wardrobe_id.clear();
    try{const auto path=home/L"wardrobe_request.json";const auto raw=read_file(path,65536);if(!raw.empty()){
        const auto request=json::parse(raw,65536);const auto op=field(request,"op");
        if(field(request,"id")==expired&&(op=="catalog"||op=="capabilities"||op=="scene_snapshot")){std::error_code ignored;std::filesystem::remove(path,ignored);}
    }}catch(const std::exception&){}
    if(recover){
        try{write_file(home/L"catalog_recovery_request.json",json::Value::Object{{"id",expired},{"pid",static_cast<double>(GetCurrentProcessId())},{"creation_filetime",std::to_string(process_creation_token())},{"epoch",catalog_epoch},{"operation","catalog"},{"action","restart_readonly_broker"}});}
        catch(const std::exception& error){log(std::string("Read-only catalog recovery handshake could not be queued: ")+error.what());}
    }
    trainer->set_message(recover?"Recovering wardrobe metadata once; cached choices remain available":"Wardrobe metadata unavailable; cached choices remain available");
}
void publish_trainer_stats(){
    if(!trainer)return;
    try{write_file(home/L"wardrobe_browse_status.json",json::Value::Object{{"pid",static_cast<double>(GetCurrentProcessId())},{"creation_filetime",std::to_string(process_creation_token())},{"epoch",catalog_epoch},{"browse_ready",trainer->wardrobe().browse_ready()},{"item_count",static_cast<int>(trainer->wardrobe().browse_items())}});}catch(const std::exception&){}
    const auto& cheats=trainer->cheats();
    const std::uint32_t flags=(trainer->open()?1u:0u)|(appearance_busy()?2u:0u)|(feature_qualification.native_profile_verified?4u:0u)|
        (cheats.clip()?8u:0u)|(cheats.ammo()?16u:0u)|(cheats.stamina()?32u:0u)|
        (feature_qualification.no_reload_verified?64u:0u)|(feature_qualification.native_profile_verified&&feature_qualification.weapon_selection_verified&&feature_qualification.weapon_ammo_verified?128u:0u)|
        (feature_qualification.stamina_verified?256u:0u)|(feature_qualification.native_profile_verified?512u:0u)|(trainer->toggled("player.god")?1024u:0u)|(native_menu_failed?2048u:0u)|(cheats.cleanup_pending()?4096u:0u);
    trainer_stats.publish({1,12,flags,selected_replacement.id=="mandy"?1u:selected_replacement.id=="vicki"?2u:0u,catalog_items,
        static_cast<std::uint32_t>(trainer->features().catalogue().count(CatalogueKind::Weapon)),
        static_cast<std::uint32_t>(trainer->features().catalogue().count(CatalogueKind::Vehicle)),
        static_cast<std::uint32_t>(trainer->features().catalogue().count(CatalogueKind::Armor)),catalog_phase,
        (appearance_busy()||feature_job_pending||trainer->travel().active())?1u:0u,++stats_revision,native_menu_requests.completed_id()});
}

void publish_native_menu_view(std::uint64_t now){
    if(!trainer)return;
    try{
        if(native_trainer_enabled){
            refresh_native_menu_context(now);
            NativeMenuCommandReplyV1 command;const bool command_present=native_menu_commands.read(0,command)==1;
            const bool model_changed=command_present&&command.state>=static_cast<std::uint32_t>(NativeCommandState::OwnedPending)&&
                (command.id!=native_observed_command||command.state!=native_observed_state||command.flags!=native_observed_flags);
            if(model_changed){native_observed_command=command.id;native_observed_state=command.state;native_observed_flags=command.flags;native_menu_changed();}
            if(native_tree_dirty){trainer->prepare_menu_snapshot();native_menu_tree.publish(*trainer,native_menu_generation);native_tree_dirty=false;}
            // Do not report Terminal to the frontend before it can read the
            // matching post-action menu state. Otherwise reopening can pause
            // this writer before the new values have been published.
            if(command_present&&command.state==static_cast<std::uint32_t>(NativeCommandState::Terminal)&&native_menu_tree.generation()==native_menu_generation)
                native_published_terminal.store(command.id,std::memory_order_release);
        }
        if(native_menu_view.advance(now,trainer->open(),[](auto& view,auto revision){build_native_menu_view(view,*trainer,revision);}))native_menu_view_error_logged=false;
    }catch(const std::exception& error){
        if(!native_menu_view_error_logged){native_menu_view_error_logged=true;log(std::string("Cached native menu view not refreshed: ")+error.what());}
    }
}

void advance_native_menu_requests(std::uint64_t now){
    if(!native_menu_inflight){
        native_menu_inflight=native_menu_requests.take();if(!native_menu_inflight)return;native_menu_failed=false;
        const auto action=static_cast<unsigned>((native_menu_inflight>>8)&255);const bool wanted=(native_menu_inflight&255)!=0;
        const char* id=action==1?"player.god":action==2?"weapons.clip":action==3?"weapons.unlimitedammo":"player.stamina";
        native_menu_deadline=now+5000;
        if(trainer->toggled(id)!=wanted){const auto result=trainer->activate(id);trainer->set_message(result.message);log("Native menu: "+result.message);
            if(!result.ok){native_menu_failed=true;native_menu_requests.complete(native_menu_inflight);native_menu_inflight=0;publish_trainer_stats();return;}}
    }
    const auto action=static_cast<unsigned>((native_menu_inflight>>8)&255);const bool wanted=(native_menu_inflight&255)!=0;
    const auto& cheats=trainer->cheats();
    const bool actual=action==1?trainer->toggled("player.god"):action==2?cheats.clip():action==3?cheats.ammo():cheats.stamina();
    if((actual==wanted&&(!cheats.cleanup_pending()||wanted))||now>=native_menu_deadline){
        native_menu_failed=actual!=wanted||(!wanted&&cheats.cleanup_pending());
        if(actual!=wanted)trainer->set_message("Native menu request remains unconfirmed; it was not repeated");
        native_menu_requests.complete(native_menu_inflight);native_menu_inflight=0;publish_trainer_stats();
    }
}

std::optional<std::uint32_t> current_owner_program(std::uint32_t uid){
    if(!feature_qualification.native_profile_verified||!feature_qualification.freeze_owner_lookup_verified)return {};
    return read_script_owner_program([](std::uint64_t address,void* out,std::size_t size){SIZE_T read{};return ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<const void*>(address),out,size,&read)!=0&&read==size;},feature_qualification.title_base,uid);
}
bool host_settings_open(){
    const auto window=GetForegroundWindow();DWORD pid{};
    if(!window||!GetWindowThreadProcessId(window,&pid)||pid!=GetCurrentProcessId())return false;
    return GetPropW(window,L"ProjectMandy.SettingsOpen")!=nullptr;
}
void keyboard(std::uint32_t key,int is_down,void*) {
    if(!trainer_input_ready.load(std::memory_order_acquire))return;
    if(launch_catalog_inputs.keyboard(key,is_down!=0))return;
    // The native settings pane owns foreground input; releases still drain.
    const auto now=GetTickCount64();
    sandbox_keyboard.keyboard(key,is_down!=0);
    if(sandbox_hotkeys.keyboard(key,is_down!=0,sandbox_hotkeys_enabled.load()&&!host_settings_open())){
        sandbox_last_pad=false;
        return;
    }
    if(native_trainer_enabled){
        native_menu_input.keyboard(key,is_down!=0,now);
        input_capture.publish(sandbox_input_capture.load()||native_input_mode.load()==2||native_menu_input.blocks_game(now),now,false,native_input_mode.load()==1&&native_menu_input.selective_capture());
        return;
    }
    if(is_down&&host_settings_open()){input_capture.publish(menu_input.blocks_game(now),now,false);return;}
    if(key==0x73&&is_down)menu_search.end();
    if(menu_search.active()&&menu_search.keyboard(key,is_down!=0)){if(!is_down)menu_input.keyboard(key,false,now);input_capture.publish(true,now,false);return;}
    menu_input.keyboard(key,is_down!=0,now);
    input_capture.publish(sandbox_input_capture.load()||menu_input.blocks_game(now),now,false);
}
void rect(float x,float y,float w,float h,std::uint32_t rgba) { native->call("UI_DRAW_RECT",{fslot(x),fslot(y),fslot(w),fslot(h),rgba}); }
void text(std::string_view line,float x,float y,float scale,std::uint32_t color=0xf3efffff) {
    std::string copy(line);native->call("UI_DRAW_TEXT",{reinterpret_cast<std::uintptr_t>(copy.c_str()),fslot(x),fslot(y),fslot(scale),0,color,0});
}
std::string clipped(std::string_view s,std::size_t n=65) { return menu_clip(s,n); }
void draw() {
    if(!native->available("UI_DRAW_RECT")||!native->available("UI_DRAW_TEXT"))return;
    static const bool capture_label=[](){char value[2]{};return GetEnvironmentVariableA("PROJECT_MANDY_CAPTURE_LABEL",value,2)==1&&value[0]=='1';}();
    if(capture_label&&!trainer->open()){
        rect(.731f,.937f,.246f,.039f,0x11121bbd);
        text("ProjectMandy  /  Make it yours",.741f,.944f,.25f,0xe4dff5ee);
    }
    if(!trainer->open()&&sandbox_hotkeys_enabled.load()&&sandbox_hotkeys.armed()&&feature_qualification.sandbox_rendered_view_verified&&feature_qualification.sandbox_camera_ray_verified){
        const auto now=GetTickCount64();
        const bool holding=sandbox_controller&&sandbox_controller->mode()==SandboxController::Mode::Telekinesis;
        const auto state=now<sandbox_target_preview_until.load()?sandbox_target_preview.load():0u;
        const std::uint32_t color=holding?0xb793ffff:state==2?0x73e6a0ff:state==1?0xf1ce79ee:state==3?0xe7a0a0dd:0xe6eef0dd;
        // Contrast-backed aiming cue. Eligibility comes from the same bounded
        // visibility proof consumed by Grab, never from renderer-side queries.
        constexpr float rx=.008f,ry=.014f,th=.0013f,lx=.004f,ly=.007f;
        const auto tick=[&](float x,float y,float w,float h){rect(x-.0005f,y-.0008f,w+.001f,h+.0016f,0x080b13d0);rect(x,y,w,h,color);};
        for(float x:{.5f-rx,.5f+rx-lx})for(float y:{.5f-ry,.5f+ry-th})tick(x,y,lx,th);
        for(float x:{.5f-rx,.5f+rx-th})for(float y:{.5f-ry,.5f+ry-ly})tick(x,y,th,ly);
        tick(.4994f,.4989f,.0012f,.0022f);
    }
    if(!trainer->open()&&sandbox_hotkeys_enabled.load()&&(sandbox_hotkeys.armed()||(sandbox_controller&&sandbox_controller->mode()==SandboxController::Mode::Telekinesis))){
        const bool held=sandbox_controller&&sandbox_controller->mode()==SandboxController::Mode::Telekinesis;
        const bool pending=held&&!sandbox_controller->verified();
        // Honest original keycap fallback, positioned beside the game's usual
        // contextual prompts. Stock native action glyphs would show incorrect
        // keyboard bindings here. Native registration remains qualification-only.
        const auto hints=gameplay_control_hints({true,held,pending,sandbox_last_pad.load(),false,false});
        const auto controls=hints.controls();
        for(std::size_t i=0;i<controls.size();++i){
            const auto& hint=controls[i];const auto p=gameplay_control_placement(hint,i,controls.size());
            std::uint32_t accent=0xeeeef4ff;
            if(hints.gamepad){if(hint.key=="A")accent=0x8fe2a3ff;else if(hint.key=="X")accent=0x83baffff;else if(hint.key=="Y")accent=0xf5d47bff;else if(hint.key=="B")accent=0xf099a1ff;}
            rect(p.x,p.y,p.key_width,.025f,0x0a0e15c8);
            rect(p.x,p.y+.023f,p.key_width,.0013f,0x9aa8b7b0);
            text(hint.key,p.x+.008f,p.y+.001f,.23f,accent);
            text(hint.label,p.x+p.key_width+.010f,p.y+.001f,.23f,0xf3f2efff);
        }
        const float heading_y=.943f-.030f*static_cast<float>(controls.size())-.005f;
        char label[64]{};std::snprintf(label,sizeof(label),held?"Telekinesis  %.1f m":"Telekinesis",held?sandbox_controller->hold_distance():0.f);
        text(hints.status.empty()?std::string_view(label):hints.status,.794f,heading_y,.22f,0x9de1e6ff);
    }else if(!trainer->open()&&!sandbox_notice.empty()&&GetTickCount64()<sandbox_notice_until){
        rect(.60f,.88f,.38f,.06f,0x10121bba);
        text(clipped(sandbox_notice,68),.612f,.895f,.23f,0xf3efffff);
    }
    if(!trainer->open())return;
    const float x=menu_layout.x,y=menu_layout.y;
    constexpr float w=MenuLayout::width,row=.034f;
    const auto& rows=trainer->rows();if(rows.empty())return;
    const auto at=std::min(trainer->cursor(),rows.size()-1);const auto first=at>=11?at-10:0;
    const auto count=std::min<std::size_t>(11,rows.size()-first);
    const float foot=y+.105f+row*static_cast<float>(count);
    rect(x,y,w,.281f+row*static_cast<float>(count),0x10121bf4);
    rect(x,y,w,.057f,0x35234efb);
    rect(x,y,w,.003f,0x9b75eaff);rect(x+w-.12f,y,.12f,.003f,0x5bcad5ff);
    text("PROJECTMANDY",x+.016f,y+.009f,.46f);
    text(clipped(trainer->page_title(),48),x+.016f,y+.064f,.30f,0xc7bfd8ff);
    text(std::to_string(at+1)+" / "+std::to_string(rows.size()),x+w-.072f,y+.064f,.26f,0x6bd2dbff);
    for(std::size_t j=0;j<count;++j){const auto i=first+j;const auto& r=rows[i];const float ry=y+.102f+row*static_cast<float>(j);
        if(i==at){rect(x+.006f,ry-.002f,w-.012f,row,0x443656ff);rect(x+.006f,ry-.002f,.003f,row,0x6bd2dbff);}
        const auto why=trainer->blocked(r);const auto color=!why.empty()?0x998fa8ff:0xf3efffff;
        auto label=r.label;auto suffix=trainer->suffix(r);
        if(r.id=="weapons.item"||r.id=="vehicle.item"||r.id=="armor.item"){
            const auto split=suffix.find(' ');if(split!=std::string::npos){label=suffix.substr(split+1);suffix.resize(split);}
        }
        if(r.kind==Kind::Action)suffix="";
        text(clipped(label,52),x+.016f,ry,.30f,color);
        text(clipped(suffix,16),x+w-.106f,ry,.26f,color);
    }
    rect(x+.014f,foot-.004f,w-.028f,.001f,0x4e456aff);
    const auto why=trainer->blocked(rows[at]);
    const auto help=why.empty()?trainer->row_description(rows[at]):why;
    const auto explanation=menu_lines(help,74,2);
    for(std::size_t i=0;i<explanation.size();++i)text(explanation[i],x+.016f,foot+.009f+.026f*static_cast<float>(i),.25f,why.empty()?0xb5cdd4ff:0xe9b3aaff);
    const auto result=menu_lines(menu_search.active()?"Search: "+trainer->search_query():trainer->last(),74,2);
    for(std::size_t i=0;i<result.size();++i)text(result[i],x+.016f,foot+.066f+.025f*static_cast<float>(i),.25f,0xe0d9eeff);
    text(menu_search.active()?"TYPE to filter   ENTER Done   ESC Clear":"ARROWS Navigate / adjust   ENTER Select   Y Details",x+.016f,foot+.122f,.24f,0xc3b8d9ff);
    text(trainer->search_supported()?"/ Search   BACK Return   F4 Close   SHIFT+ARROWS Move":"BACK Return   F4 Close   SHIFT+ARROWS Move",x+.016f,foot+.149f,.23f,0xa8a0b8ff);
    const auto variants=trainer->variant_options();
    if(details_open||variants.size()>1){
        const float room_right=.99f-(x+w),room_left=x-.01f;
        const bool right=room_right>=room_left;const float sw=std::min(.30f,std::max(room_right,room_left)-.012f);
        const float sx=right?x+w+.008f:x-sw-.008f;
        const auto columns=static_cast<std::size_t>(std::max(22.f,sw*145.f));
        std::vector<std::string> body;
        if(details_open)for(const auto& line:trainer->details_lines()){const auto wrapped=menu_lines(line,columns,3);body.insert(body.end(),wrapped.begin(),wrapped.end());}
        else{for(std::size_t i=0;i<variants.size();++i)body.push_back((i==trainer->variant_index()?"> ":"  ")+variants[i]);body.push_back("LEFT / RIGHT Choose variant");body.push_back("ENTER Apply");}
        const auto visible=std::min<std::size_t>(body.size(),17);
        rect(sx,y+.057f,sw,.075f+.028f*static_cast<float>(visible),0x151421fc);rect(sx,y+.057f,sw,.003f,0x6bd2dbff);
        text(details_open?"DETAILS":"VARIANTS",sx+.012f,y+.071f,.29f,0x6bd2dbff);
        for(std::size_t i=0;i<visible;++i)text(clipped(body[i],columns),sx+.012f,y+.112f+.028f*static_cast<float>(i),.25f,0xe0d9eeff);
    }
}

OriginalWardrobeFunctions original_functions(){
    OriginalWardrobeFunctions out;const auto module=GetModuleHandleW(L"ProjectMandyHost.dll");if(!module)return out;
    out.capability=reinterpret_cast<decltype(out.capability)>(GetProcAddress(module,"pm_appearance_baseline_capability"));
    out.capture=reinterpret_cast<decltype(out.capture)>(GetProcAddress(module,"pm_capture_appearance_baseline"));
    out.recapture=reinterpret_cast<decltype(out.recapture)>(GetProcAddress(module,"pm_recapture_appearance_baseline"));
    out.original=reinterpret_cast<decltype(out.original)>(GetProcAddress(module,"pm_appearance_baseline_original"));
    out.prepare=reinterpret_cast<decltype(out.prepare)>(GetProcAddress(module,"pm_prepare_appearance_baseline_restore"));
    out.matches=reinterpret_cast<decltype(out.matches)>(GetProcAddress(module,"pm_appearance_baseline_matches"));
    out.verified=reinterpret_cast<decltype(out.verified)>(GetProcAddress(module,"pm_appearance_baseline_verified"));
    out.release=reinterpret_cast<decltype(out.release)>(GetProcAddress(module,"pm_release_appearance_baseline"));return out;
}
OriginalWardrobeHooks original_hooks(OriginalWardrobe* owner){
    return {[owner](const CompositionSubject& before){return owner->capture(before);},[owner](){return owner->restore(GetTickCount64());},[owner](){return owner->poll(GetTickCount64());},[owner](){owner->cancel();},
        [owner](){return owner->held();},[owner](){return owner->verified();},[owner](bool exact){return owner->discard(exact);},[owner](){return owner->valid();},[owner](){return owner->snapshot();},[owner](){return owner->message();}};
}
void initialize_npc_wardrobe(){
    npc_port=std::make_unique<CompositionPort>(host,*native,composition_functions(),process_creation_token(),std::shared_ptr<CompositionAssets>{},npc_identity);
    auto recovery_backend=npc_port->backend();recovery_backend.capture=[](){return npc_port->capture_targeted();};
    npc_original=std::make_unique<OriginalWardrobe>(recovery_backend,original_functions(),[](Entity entity){return host->entity_ptr?reinterpret_cast<std::uintptr_t>(host->entity_ptr(&entity)):0ull;},process_creation_token()^0x4e50435f57415244ull);
    npc_recovery=std::make_unique<CompositionController>(std::move(recovery_backend));
    npc_leaf=std::make_unique<ClothingLeafController>(clothing_leaf_backend(leaf_api,npc_ready,
        [](){if(!npc_leaf_before)return false;return npc_recovery->recovery_pending()?npc_recovery->recover(GetTickCount64()):npc_recovery->recover_external(*npc_leaf_before,GetTickCount64());},
        [](){return npc_recovery->active()?LeafRecoveryState::Pending:npc_recovery->rollback_verified()?LeafRecoveryState::Restored:npc_recovery->recovery_pending()?LeafRecoveryState::Refused:LeafRecoveryState::Uncertain;}));
    npc_body=std::make_unique<GarmentController>(host,*native,[](std::uint64_t address,void* data,std::size_t size){SIZE_T count{};return ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<const void*>(address),data,size,&count)!=0&&count==size;},npc_body_backend());
    npc_clothing=std::make_unique<TargetedClothingBatch>(TargetedClothingBackend{
        [](){return npc_port->capture_targeted();},[](auto key,auto state){return npc_port->lookup(key,state);},
        [](Entity target,auto key,auto state){const auto ped=npc_ped(target);return npc_ready()&&ped&&remove_api.begin?remove_api.begin(ped,key,state):4;},
        [](){return remove_api.observe?remove_api.observe():UINT32_MAX;},[](bool recovery){return remove_api.finish?remove_api.finish(recovery?1u:0u):2;},
        [](Entity target,auto key,auto state,auto now){const auto actual=npc_wardrobe->capture();const auto ped=npc_ped(target);if(!actual||!ped||!npc_ready())return false;npc_leaf_before=*actual;const bool accepted=npc_leaf->begin(ped,key,state,now);return accepted||npc_leaf->active()||npc_leaf->held();},
        [](auto now){npc_leaf->advance(now);return WardrobeFlowJobResult{npc_leaf->active()?WardrobeFlowJobState::Pending:npc_leaf->verified()?WardrobeFlowJobState::Succeeded:WardrobeFlowJobState::Failed,!npc_leaf->active()&&!npc_leaf->held(),npc_leaf->message()};},
        [](){npc_leaf->cancel();},[](const CompositionSubject& before,auto now){return npc_recovery->recover_external(before,now)||npc_recovery->active();},
        [](){return WardrobeFlowJobResult{npc_recovery->active()?WardrobeFlowJobState::Pending:npc_recovery->rollback_verified()?WardrobeFlowJobState::Succeeded:WardrobeFlowJobState::Failed,!npc_recovery->active()&&!npc_recovery->lease_held(),npc_recovery->message()};},measured_jason_resolution});
    npc_wardrobe=std::make_unique<NpcWardrobeSession>([](){return npc_ready()?npc_port->capture_targeted():std::nullopt;},[](auto key,auto state){return npc_port->lookup(key,state);},WardrobeFlowBackend{
        {},[](const WardrobeFlowSubject& subject,WardrobeFlowPhase phase,const std::vector<WardrobeFlowChange>& input){
            npc_body_phase=phase==WardrobeFlowPhase::EnableNativeParts||phase==WardrobeFlowPhase::RemoveAddedParts;
            if(!npc_body_phase){const bool accepted=npc_clothing->begin(subject,input,GetTickCount64());return WardrobeFlowStart{accepted,npc_clothing->message()};}
            std::vector<GarmentChange> changes;for(const auto& value:input)changes.push_back({value.part.key,value.part.state,value.kind==WardrobeFlowChangeKind::Merge?GarmentAction::Merge:GarmentAction::Remove});
            const bool accepted=npc_body->begin(appearance_qualification_type_current(false),GetTickCount64(),std::move(changes));return WardrobeFlowStart{accepted,npc_body->message()};},
        [](){if(!npc_body_phase){npc_clothing->advance(GetTickCount64());return WardrobeFlowJobResult{npc_clothing->active()?WardrobeFlowJobState::Pending:npc_clothing->verified()?WardrobeFlowJobState::Succeeded:WardrobeFlowJobState::Failed,!npc_clothing->active()&&!npc_clothing->held(),npc_clothing->message()};}
            npc_body->advance(GetTickCount64());return WardrobeFlowJobResult{npc_body->active()?WardrobeFlowJobState::Pending:npc_body->states_verified()?WardrobeFlowJobState::Succeeded:WardrobeFlowJobState::Failed,!npc_body->active()&&!npc_body->lease_held()&&!npc_body->task_object(),npc_body->message()};},
        [](){if(npc_body_phase)npc_body->cancel(GetTickCount64());else npc_clothing->cancel();}},
        [](){return npc_clothing->active()||npc_clothing->held()||npc_leaf->active()||npc_leaf->held()||npc_leaf->recovery_pending()||npc_body->active()||npc_body->lease_held()||npc_body->task_object()||npc_recovery->active()||npc_recovery->lease_held()||npc_recovery->recovery_pending()||npc_original->held();},JasonWardrobeScope::NpcDiagnostic,original_hooks(npc_original.get()));
}
void script(void*) {
    configure_launch_catalog_readiness();
    reply_outbox=std::make_unique<ReplyOutbox>([](UiCommit kind,const std::string& payload){
        const auto index=static_cast<unsigned>(kind);
        try{write_blob(home/(kind==UiCommit::Reply?L"ui_reply.json":kind==UiCommit::WardrobeResult?L"wardrobe_gameplay_reply.json":kind==UiCommit::FeatureResult?L"feature_gameplay_reply.json":L"ui_status.json"),payload);if(deferred_commit_logged[index])log("Deferred UI commit completed; action was not repeated");deferred_commit_logged[index]=false;return true;}
        catch(const std::exception& error){if(!deferred_commit_logged[index])log(std::string("UI commit queued for retry; action will not repeat: ")+error.what());deferred_commit_logged[index]=true;return false;}
    });
    native=std::make_unique<HostPort>(host);
    preview=std::make_unique<OutfitPreview>(host,*native,[](std::uint64_t address,void* data,std::size_t size){
        SIZE_T count{};return ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<const void*>(address),data,size,&count)!=0&&count==size;
    });
    selective=std::make_unique<SelectivePreview>(host,*native,[](std::uint64_t address,void* data,std::size_t size){
        SIZE_T count{};return ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<const void*>(address),data,size,&count)!=0&&count==size;
    },apply_identity);
    composition_assets=std::make_shared<CompositionCatalogueAssets>(host,*native,[](std::uint64_t address,void* data,std::size_t size){SIZE_T count{};return ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<const void*>(address),data,size,&count)!=0&&count==size;},[]{return appearance_qualification_type_current(false);});
    composition_port=std::make_unique<CompositionPort>(host,*native,composition_functions(),process_creation_token(),composition_assets);
    auto player_backend=composition_port->backend();player_backend.capture=[](){const auto selected=composition_port->capture_selected();return selected&&selected->persona==0x072b3ff4&&selected->model==0xfbf1dae41545b75dull?composition_port->capture_targeted():composition_port->capture();};
    composition_controller=std::make_unique<CompositionController>(std::move(player_backend),[](const CompositionPlan& plan){if(plan.replacement_model){const auto source=composition_port->replacement_source();CompositionPlan expected;std::string why;return source&&plan_replacement_preserving_clothes(plan.before,plan.replacement_model==default_vicki_profile().model?default_vicki_profile():default_mandy_profile(),*source,expected,why)&&expected.rows==plan.rows&&expected.replacement_model==plan.replacement_model;}return plan.mandy_identity?valid_mandy_composition_plan(plan,composition_port->planner_lookup()):valid_composition_plan(plan);});
    leaf_api=clothing_leaf_functions();
    clothing_leaf=std::make_unique<ClothingLeafController>(clothing_leaf_backend(leaf_api,[]{return composition_ready();},
        []{if(!leaf_before)return false;return composition_controller->recovery_pending()?composition_controller->recover(GetTickCount64()):composition_controller->recover_external(*leaf_before,GetTickCount64());},
        []{return composition_controller->active()?LeafRecoveryState::Pending:composition_controller->rollback_verified()?LeafRecoveryState::Restored:composition_controller->recovery_pending()?LeafRecoveryState::Refused:LeafRecoveryState::Uncertain;}));
    garments=std::make_unique<GarmentController>(host,*native,[](std::uint64_t address,void* data,std::size_t size){SIZE_T count{};return ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<const void*>(address),data,size,&count)!=0&&count==size;},
        GarmentBackend{clothing_ready,clothing_policy,[](Entity target,OutfitDescriptor descriptor){return clothing_submit(target,descriptor.low,descriptor.high,false);},[](Entity target,std::uint32_t key,std::uint32_t state){return clothing_submit(target,(static_cast<std::uint64_t>(state)<<32)|key,0xff030401,true);},[]{return current_profile(false);}});
    body_detail=std::make_unique<GarmentController>(host,*native,[](std::uint64_t address,void* data,std::size_t size){SIZE_T count{};return ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<const void*>(address),data,size,&count)!=0&&count==size;},
        GarmentBackend{body_detail_ready,current_body_policy,[](Entity target,OutfitDescriptor descriptor){return body_detail_submit(target,descriptor.low,descriptor.high,false);},[](Entity target,std::uint32_t key,std::uint32_t state){return body_detail_submit(target,(static_cast<std::uint64_t>(state)<<32)|key,0xff0f0401,true);},[]{return current_profile(true);},
            [](Entity,const GarmentChange& change){GarmentPrepareSpec spec;spec.wrapper={kAppearanceBuild,kAppearanceProgram,kSelectiveEntry,5,true,true};spec.arguments={0,change.key,change.state,1,0};spec.key_cell=1;spec.state_cell=2;spec.descriptor_flags=0xff0f0401;return spec;},
            [](OutfitDescriptor descriptor){using Present=std::uint32_t(*)(std::uint64_t,std::uint32_t);auto module=GetModuleHandleW(L"ProjectMandyHost.dll");auto present=module?reinterpret_cast<Present>(GetProcAddress(module,"pm_body_recipe_definition_present")):nullptr;const auto value=present?present(descriptor.low,descriptor.high):0xffffffffu;log("Body recipe preflight exact_part="+std::to_string(value)+" descriptor_high="+std::to_string(descriptor.high));return value==1?std::string{}:std::string("Prepared body recipe lacks the exact qualified part; no merge submitted");},
            [](Entity target,const GarmentChange& change){
                if(!body_detail_ready())return GarmentDirectPreparation{};auto* ped=garment_ped(target);if(!ped)return GarmentDirectPreparation{};
                using Prepare=int(*)(std::uint64_t,std::uint32_t,std::uint32_t,OutfitDescriptor*);const auto module=GetModuleHandleW(L"ProjectMandyHost.dll");
                const auto prepare=module?reinterpret_cast<Prepare>(GetProcAddress(module,"pm_prepare_body_recipe")):nullptr;
                if(!prepare)return GarmentDirectPreparation{};OutfitDescriptor descriptor{};const int code=prepare(reinterpret_cast<std::uintptr_t>(ped),change.key,change.state,&descriptor);
                log("Body recipe preparation result="+std::to_string(code));
                return GarmentDirectPreparation{code==0?GarmentSubmission::Accepted:code==6?GarmentSubmission::Uncertain:GarmentSubmission::Refused,
                    code==0?descriptor:OutfitDescriptor{}};},0xff0f0002,
            [](OutfitDescriptor descriptor,const GarmentChange& change){using Matches=std::uint32_t(*)(std::uint64_t,std::uint32_t,std::uint32_t,std::uint32_t);const auto module=GetModuleHandleW(L"ProjectMandyHost.dll");const auto matches=module?reinterpret_cast<Matches>(GetProcAddress(module,"pm_body_recipe_matches")):nullptr;return matches&&matches(descriptor.low,descriptor.high,change.key,change.state)==1;},
            [](OutfitDescriptor descriptor){using Release=int(*)(std::uint64_t,std::uint32_t);const auto module=GetModuleHandleW(L"ProjectMandyHost.dll");const auto release=module?reinterpret_cast<Release>(GetProcAddress(module,"pm_release_body_recipe")):nullptr;if(!release)return GarmentSubmission::Refused;const int code=release(descriptor.low,descriptor.high);return code==0?GarmentSubmission::Accepted:code==6?GarmentSubmission::Uncertain:GarmentSubmission::Refused;}});
    targeted_clothing=std::make_unique<TargetedClothingBatch>(TargetedClothingBackend{
        []{return player_wardrobe_capture();},[](auto key,auto state){return composition_port->lookup(key,state);},
        [](Entity entity,auto key,auto state){if(!remove_api.begin||!host->entity_ptr)return 2;const auto ped=reinterpret_cast<std::uintptr_t>(host->entity_ptr(&entity));return ped?remove_api.begin(ped,key,state):4;},
        []{return remove_api.observe?remove_api.observe():UINT32_MAX;},[](bool recovery){return remove_api.finish?remove_api.finish(recovery?1u:0u):2;},
        [](Entity entity,auto key,auto state,auto now){if(!host->entity_ptr)return false;const auto before=player_wardrobe_capture();if(!before||before->ped.lo!=entity.lo||before->ped.hi!=entity.hi)return false;const auto ped=reinterpret_cast<std::uintptr_t>(host->entity_ptr(&entity));if(!ped)return false;const auto sourced=sourced_leaf_before(*before,composition_port->capture_targeted());if(!sourced)return false;leaf_before=*sourced;const auto accepted=clothing_leaf->begin(ped,key,state,now);return accepted||clothing_leaf->active()||clothing_leaf->held();},
        [](auto now){clothing_leaf->advance(now);return WardrobeFlowJobResult{clothing_leaf->active()?WardrobeFlowJobState::Pending:clothing_leaf->verified()?WardrobeFlowJobState::Succeeded:WardrobeFlowJobState::Failed,!clothing_leaf->active()&&!clothing_leaf->held(),clothing_leaf->message()};},
        []{clothing_leaf->cancel();},[](const CompositionSubject& before,auto now){return composition_controller->recover_external(before,now)||composition_controller->active();},
        []{return WardrobeFlowJobResult{composition_controller->active()?WardrobeFlowJobState::Pending:composition_controller->rollback_verified()?WardrobeFlowJobState::Succeeded:WardrobeFlowJobState::Failed,!composition_controller->active()&&!composition_controller->lease_held(),composition_controller->message()};},measured_jason_resolution});
    wardrobe_flow=std::make_unique<WardrobeFlow>(WardrobeFlowBackend{capture_flow,
        [](const WardrobeFlowSubject& subject,WardrobeFlowPhase phase,const std::vector<WardrobeFlowChange>& input){
            flow_body_phase=phase==WardrobeFlowPhase::EnableNativeParts||phase==WardrobeFlowPhase::RemoveAddedParts;
            if(!flow_body_phase){const bool accepted=targeted_clothing->begin(subject,input,GetTickCount64());return WardrobeFlowStart{accepted,targeted_clothing->message()};}
            std::vector<GarmentChange> changes;for(const auto& value:input)changes.push_back({value.part.key,value.part.state,value.kind==WardrobeFlowChangeKind::Merge?GarmentAction::Merge:GarmentAction::Remove});
            const bool accepted=body_detail->begin(appearance_qualification_type_current(false),GetTickCount64(),std::move(changes));return WardrobeFlowStart{accepted,body_detail->message()};},
        []{if(!flow_body_phase)return WardrobeFlowJobResult{targeted_clothing->active()?WardrobeFlowJobState::Pending:targeted_clothing->verified()?WardrobeFlowJobState::Succeeded:WardrobeFlowJobState::Failed,!targeted_clothing->active()&&!targeted_clothing->held(),targeted_clothing->message()};return WardrobeFlowJobResult{body_detail->active()?WardrobeFlowJobState::Pending:body_detail->states_verified()?WardrobeFlowJobState::Succeeded:WardrobeFlowJobState::Failed,!body_detail->active()&&!body_detail->lease_held()&&!body_detail->task_object(),body_detail->message()};},
        []{if(flow_body_phase)body_detail->cancel(GetTickCount64());else targeted_clothing->cancel();}});
    auto original_player_backend=composition_port->backend();original_player_backend.capture=[](){return composition_port->capture_targeted();};
    player_original=std::make_unique<OriginalWardrobe>(std::move(original_player_backend),original_functions(),[](Entity entity){return host->entity_ptr?reinterpret_cast<std::uintptr_t>(host->entity_ptr(&entity)):0ull;},process_creation_token()^0x504c595f57415244ull);
    player_jason_wardrobe=std::make_unique<NpcWardrobeSession>(player_wardrobe_capture,[](auto key,auto state){return composition_port->lookup(key,state);},WardrobeFlowBackend{
        {},[](const WardrobeFlowSubject& subject,WardrobeFlowPhase phase,const std::vector<WardrobeFlowChange>& input){
            if(phase!=WardrobeFlowPhase::ClearClothing&&phase!=WardrobeFlowPhase::RestoreClothing)return WardrobeFlowStart{false,"Pre-existing Jason native parts are preserved; no body mutation is qualified"};
            const bool accepted=targeted_clothing->begin(subject,input,GetTickCount64());return WardrobeFlowStart{accepted,targeted_clothing->message()};},
        [](){return WardrobeFlowJobResult{targeted_clothing->active()?WardrobeFlowJobState::Pending:targeted_clothing->verified()?WardrobeFlowJobState::Succeeded:WardrobeFlowJobState::Failed,!targeted_clothing->active()&&!targeted_clothing->held(),targeted_clothing->message()};},
        [](){targeted_clothing->cancel();}},
        [](){return targeted_clothing->active()||targeted_clothing->held()||clothing_leaf->active()||clothing_leaf->held()||body_detail->active()||body_detail->lease_held()||body_detail->task_object()||composition_controller->active()||composition_controller->lease_held()||player_original->held();},JasonWardrobeScope::ActualPlayer,original_hooks(player_original.get()));
    wardrobe_provider=std::make_unique<WardrobeSourcePreflight>(std::make_shared<CompositionCatalogueAssets>(host,*native,[](std::uint64_t address,void* data,std::size_t size){SIZE_T count{};return ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<const void*>(address),data,size,&count)!=0&&count==size;},[]{return appearance_qualification_type_current(false);}),
        [](){return composition_port->observe_selected();},[](){return composition_port->capture_targeted();},[](){const auto identity=composition_port->backend().identity;return identity?identity():std::nullopt;});
    auto persistence_backend=composition_port->backend();persistence_backend.capture=[](){return composition_port->capture_targeted();};
    // Independent off-actor provider ownership: it must not appear as a busy
    // manual composition job and thereby pause/cancel its own persistence job.
    persistence_backend.assets=std::make_shared<CompositionCatalogueAssets>(host,*native,[](std::uint64_t address,void* data,std::size_t size){SIZE_T count{};return ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<const void*>(address),data,size,&count)!=0&&count==size;},[]{return appearance_qualification_type_current(false);});
    persistence=std::make_unique<AppearancePersistence>(std::move(persistence_backend),intent_functions(),[](Entity entity){return host->entity_ptr?reinterpret_cast<std::uintptr_t>(host->entity_ptr(&entity)):0ull;},process_creation_token()^0x494e54454e545f31ull,[]{auto current=composition_port->observe_selected();const auto now=GetTickCount64();if(current&&now>=persistence_context_due){persistence_context_due=now+2000;persistence_context=observe_lucia_scene_actor(*native,current->ped);}return current;});
    trainer=std::make_unique<Trainer>(*native,research,appearance_mode,appearance_experiment,wardrobe_backend);
    initialize_scene_census();
    trainer->configure_user_appearance(user_appearance_request,[](const std::string& id,bool accepted){if(persistence&&explicit_appearance_action(id)&&!(id=="wardrobe.reset"&&wardrobe_gameplay_pending))persistence->user_result(user_intent_epoch,accepted,GetTickCount64());});
    wchar_t npc_lab[4]{},model_lab[4]{};
    trainer->set_npc_wardrobe_lab(GetEnvironmentVariableW(L"PROJECT_MANDY_NPC_WARDROBE_LAB",npc_lab,4)==1&&npc_lab[0]==L'1');
    trainer->set_model_rebuild_lab(GetEnvironmentVariableW(L"PROJECT_MANDY_MODEL_REBUILD_LAB",model_lab,4)==1&&model_lab[0]==L'1');
    initialize_npc_wardrobe();
    trainer->configure_navigation([]{return feature_qualification.native_profile_verified&&feature_qualification.navigation_profile_verified;});
    trainer->configure_navigation_owner([](std::uint32_t program){return host_script_context_available(host)&&host->script_context_enter(program)==0;},
        []{if(host_script_context_available(host))host->script_context_leave();},
        []{return feature_qualification.native_profile_verified&&feature_qualification.freeze_owner_context_verified&&feature_qualification.freeze_owner_lookup_verified;},current_owner_program,[]{if(host_owner_tick_available(host))host->script_owner_tick();});
    const auto save_casino=[](Vec3 roof){write_file(home/L"casino_roof.json",json::Value::Object{{"schema","ProjectMandy.CasinoRoof"},{"build",1794606036},{"roof",json::Value::Array{roof.x,roof.y,roof.z}}});};
    std::optional<Vec3> casino_roof;
    try{
        const auto text=read_file(home/L"casino_roof.json",4096);
        if(!text.empty()){
            const auto value=json::parse(text,4096);const auto* coordinates=value.get("roof");
            const auto* roof=coordinates?std::get_if<json::Value::Array>(&coordinates->data):nullptr;
            if(field(value,"schema")=="ProjectMandy.CasinoRoof"&&value.get("build")&&value.get("build")->number()==1794606036&&roof&&roof->size()==3)
                casino_roof=Vec3{static_cast<float>((*roof)[0].number(NAN)),static_cast<float>((*roof)[1].number(NAN)),static_cast<float>((*roof)[2].number(NAN))};
        }
    }catch(const std::exception& error){log(std::string("Casino marker ignored: ")+error.what());}
    trainer->configure_casino(save_casino,casino_roof);
    trainer->configure_benchmark([]{return feature_qualification.native_profile_verified&&feature_qualification.navigation_profile_verified&&feature_qualification.benchmark_native_verified;});
    trainer->configure_benchmark_storage([](const json::Value& reference){write_file(home/L"benchmark_scene.json",reference);},[]{
        const auto text=read_file(home/L"benchmark_scene.json",8192);
        if(text.empty())throw std::runtime_error("Private benchmark reference is missing, empty or exceeds 8192 bytes");
        return json::parse(text,8192);
    });
    trainer->configure_bookmarks([](const json::Value& value){write_file(home/L"saved_places.json",value);});
    const auto places=read_file(home/L"saved_places.json",16384);
    if(!places.empty())try{if(!trainer->load_bookmarks(json::parse(places,16384)))log(trainer->bookmarks().message());}
    catch(const std::exception& error){log(std::string("Saved places ignored: ")+error.what());}
    std::error_code benchmark_file_error;
    if(std::filesystem::exists(home/L"benchmark_scene.json",benchmark_file_error)){
        trainer->load_benchmark_reference();log(trainer->benchmark().message());
    }else if(benchmark_file_error)log("Benchmark reference was not inspected: "+benchmark_file_error.message());
    trainer->configure_features(FeatureHooks{host,[](std::uint64_t address,void* data,std::size_t size){SIZE_T count{};return ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<const void*>(address),data,size,&count)!=0&&count==size;},[]{return feature_qualification;},apply_catalogue_armor,
        [](std::uint64_t task,std::uint64_t model){using Track=int(*)(std::uint64_t,std::uint64_t);const auto module=GetModuleHandleW(L"ProjectMandyHost.dll");const auto track=module?reinterpret_cast<Track>(GetProcAddress(module,"pm_vehicle_track")):nullptr;return track?track(task,model):-1;},
        [](std::uint64_t task,Entity* result){using Reference=int(*)(std::uint64_t,void*);const auto module=GetModuleHandleW(L"ProjectMandyHost.dll");const auto reference=module?reinterpret_cast<Reference>(GetProcAddress(module,"pm_vehicle_reference")):nullptr;return reference?reference(task,result):-1;},
        [](std::uint64_t task){using Forget=void(*)(std::uint64_t);const auto module=GetModuleHandleW(L"ProjectMandyHost.dll");const auto forget=module?reinterpret_cast<Forget>(GetProcAddress(module,"pm_vehicle_forget")):nullptr;if(forget)forget(task);}});
    sandbox_process_token=process_creation_token();
    diagnostic_action_lease.enable(replacement_setting(L"PROJECTMANDY_DIAGNOSTIC_ACTION_LEASE")==L"1");
    trainer->configure_world_profile([]{return feature_qualification.native_profile_verified;});
    sandbox_port=std::make_unique<NativeSandboxPort>(*native,host,[]{return sandbox_qualification_cache;},[](Entity entity){
        if(sandbox_owned_entities.contains({entity.lo,entity.hi}))return true;
        const auto vehicle=trainer->features().spawned_entity();return entity&&entity.lo==vehicle.lo&&entity.hi==vehicle.hi;
    },current_owner_program);
    sandbox_controller=std::make_unique<SandboxController>(*sandbox_port,250);trainer->configure_sandbox(sandbox_controller.get());
    sandbox_observation_port=std::make_unique<NativeSandboxObservationPort>(*sandbox_port,*native,
        []{return feature_qualification.native_profile_verified&&feature_qualification.navigation_profile_verified&&feature_qualification.benchmark_native_verified&&host&&host->is_blocked&&!host->is_blocked();},
        []{return feature_qualification.native_profile_verified&&feature_qualification.super_jump_verified;},
        []{return feature_qualification.native_profile_verified&&feature_qualification.sandbox_world_targets_verified&&feature_qualification.player_observation_verified&&feature_qualification.ped_physics_preparation_verified;});
    sandbox_observer=std::make_unique<SandboxObserver>(*sandbox_observation_port);
    trainer->configure_sandbox_observer([]()->ActionResult{if(!sandbox_observer)return {false,"Physics observer is unavailable"};const bool okay=sandbox_observer->capture(GetTickCount64(),sandbox_controller?sandbox_controller->held_subject():std::nullopt);return {okay,sandbox_observer->snapshot().message};});
    trainer->configure_sandbox_controls([]{return sandbox_hotkeys.armed();},[](bool on){return on&&diagnostic_hold_dispatch?true:sandbox_hotkeys.set_armed(on);});
    super_jump_port=std::make_unique<NativeSuperJumpPort>(*native,[]{return SuperJumpQualification{sandbox_process_token,feature_qualification.native_profile_verified&&feature_qualification.super_jump_verified,host&&host->is_blocked&&!host->is_blocked()};});
    super_jump_controller=std::make_unique<SuperJumpController>(*super_jump_port);
    air_dash_port=std::make_unique<NativeAirDashPort>(*native,[]{return AirDashQualification{sandbox_process_token,feature_qualification.native_profile_verified&&feature_qualification.super_jump_verified,feature_qualification.sandbox_rendered_view_verified,host&&host->is_blocked&&!host->is_blocked()};});
    air_dash_controller=std::make_unique<AirDashController>(*air_dash_port);
    trainer->configure_air_dash([]{return air_dash_controller&&air_dash_controller->enabled();},[](bool on)->ActionResult{
        if(!air_dash_controller||!air_dash_port)return {false,"Air dash is unavailable"};
        if(on){const auto why=air_dash_port->blocked();if(!why.empty())return {false,why};}
        air_dash_controller->set_enabled(on);return {true,air_dash_controller->message()};
    },[]{return air_dash_port?air_dash_port->blocked():std::string("Air dash is unavailable");});
    air_steering_port=std::make_unique<NativeAirSteeringPort>(*native,[]{return AirSteeringQualification{sandbox_process_token,feature_qualification.native_profile_verified&&feature_qualification.super_jump_verified,feature_qualification.sandbox_rendered_view_verified,host&&host->is_blocked&&!host->is_blocked()};});
    air_steering_controller=std::make_unique<AirSteeringController>(*air_steering_port);
    trainer->configure_air_steering([]{return air_steering_controller&&air_steering_controller->enabled();},[](bool on)->ActionResult{
        if(!air_steering_controller||!air_steering_port)return {false,"Air steering is unavailable"};
        if(on){const auto why=air_steering_port->blocked();if(!why.empty())return {false,why};if(appearance_busy()||wardrobe_gameplay_pending||trainer->travel().active()||trainer->features().active()||trainer->vehicle_control_pending()||sandbox_controller->active()||(vehicle_hop_controller&&vehicle_hop_controller->active())||(player_transform_controller&&player_transform_controller->active())||(force_blast_controller&&force_blast_controller->active()))return {false,"Finish the current movement/player operation first"};if(super_jump_controller)super_jump_controller->set_enabled(false);if(air_dash_controller)air_dash_controller->set_enabled(false);}
        air_steering_controller->set_enabled(on);return {true,air_steering_controller->message()};
    },[]{return air_steering_port?air_steering_port->blocked():std::string("Air steering is unavailable");});
    trainer->configure_vehicle_controls([]{return VehicleControlQualification{sandbox_process_token,feature_qualification.native_profile_verified&&feature_qualification.vehicle_hop_verified,host&&host->is_blocked&&!host->is_blocked(),feature_qualification.vehicle_repair_verified,feature_qualification.vehicle_upright_verified,feature_qualification.vehicle_boost_verified,feature_qualification.vehicle_clean_verified};});
    trainer->configure_motion_guard([](const std::string& id)->std::string{
        const bool motion=id.starts_with("teleport.")||id=="benchmark.return"||id.starts_with("replacement.")||id.starts_with("mandy.")||id.starts_with("player.model.")||id.starts_with("vehicle.")||id=="sandbox.hold"||id=="sandbox.blast"||id=="sandbox.noclip"||id=="sandbox.free_camera"||id=="player.super_jump"||id=="player.air_dash";
        if((id=="player.super_jump"||id=="player.air_dash"||id=="sandbox.noclip"||id=="sandbox.free_camera")&&trainer->toggled(id))return {};
        if((id=="weapons.give"||id=="weapons.giveall"||id=="weapons.equip"||id.starts_with("weapons.select.")||id.starts_with("weapons.set"))&&(animal_loadout_queued||(animal_loadout&&animal_loadout->status().submitted&&!animal_loadout->status().verified&&native&&sandbox_same(slot_value<Entity>(native->call("PLAYER_PED_ID",{})),animal_loadout->status().actor))))return "Wait for the bounded model attack-loadout inventory request; it will not be repeated";
        if(player_transform_controller&&player_transform_controller->active()&&(id.starts_with("replacement.")||id.starts_with("mandy.")||id.starts_with("wardrobe.")))return "Wait for player recreation and owned cleanup before changing appearance";
        if(!motion||id=="vehicle.read"||id=="teleport.read"||id=="teleport.save"||id=="teleport.unfreeze"||id=="player.model.status"||id=="player.model.recover"||id=="player.model.continue")return {};
        if(trainer->vehicle_control_pending())return "Wait for the pending vehicle action; it will not be repeated";
        if(air_steering_controller&&air_steering_controller->enabled())return "Turn off Air steering before starting another movement action";
        if((id=="vehicle.fix"||id=="vehicle.clean"||id.starts_with("vehicle.controls."))&&(appearance_busy()||wardrobe_gameplay_pending||trainer->travel().active()||trainer->features().active()||sandbox_controller->active()||(vehicle_hop_controller&&vehicle_hop_controller->active())||(player_transform_controller&&player_transform_controller->active())||(force_blast_controller&&force_blast_controller->active())))return "Finish the current movement/player operation before changing the vehicle";
        return {};
    });
    vehicle_hop_port=std::make_unique<NativeVehicleHopPort>(*native,[]{return VehicleHopQualification{sandbox_process_token,feature_qualification.native_profile_verified&&feature_qualification.vehicle_hop_verified,host&&host->is_blocked&&!host->is_blocked()};});
    vehicle_hop_controller=std::make_unique<VehicleHopController>(*vehicle_hop_port);
    trainer->configure_vehicle_hop([]()->ActionResult{
        if(!vehicle_hop_controller)return {false,"Vehicle jump is unavailable"};
        if(appearance_busy()||wardrobe_gameplay_pending||trainer->travel().active()||trainer->features().active()||(sandbox_controller&&sandbox_controller->active())||(player_transform_controller&&player_transform_controller->active()))return {false,"Wait for the current player operation"};
        const auto now=GetTickCount64();const auto action=vehicle_hop_controller->request(now);
        if(action.ok&&action.pending){vehicle_hop_resume_at=now+250;trainer->show(false);}
        return {action.ok,action.message};
    },[]{return vehicle_hop_port?vehicle_hop_port->blocked():std::string("Vehicle jump is unavailable");});
    player_transform_port=std::make_unique<NativePlayerRecreationPort>(host,*native,
        [](std::uint64_t at,void* out,std::size_t bytes){SIZE_T read{};return ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<const void*>(at),out,bytes,&read)&&read==bytes;},
        []{return GetTickCount64();},
        []{return PlayerTransformQualification{feature_qualification.native_profile_verified,false,feature_qualification.player_observation_verified,feature_qualification.sandbox_camera_verified,sandbox_process_token,feature_qualification.player_recreation_verified,feature_qualification.sandbox_world_targets_verified,feature_qualification.sandbox_world_targets_verified,feature_qualification.sandbox_motion_verified};},
        []{return SpawnHostQualification{feature_qualification.native_profile_verified,feature_qualification.spawn_ped_verified,feature_qualification.spawn_cleanup_verified,sandbox_process_token,0,feature_qualification.spawn_ped_task_type,0};});
    player_transform_controller=std::make_unique<PlayerTransformController>(player_transform_port->hooks());
    trainer->configure_model_attacks([]{return queue_animal_loadout(GetTickCount64(),++sequence);});

    force_blast_port=std::make_unique<NativeForceBlastPort>(*sandbox_port,host,native.get());
    force_blast_controller=std::make_unique<ForceBlastController>(*force_blast_port);
    trainer->configure_powers([]()->ActionResult{
        if(!force_blast_controller)return {false,"Force blast is unavailable"};
        if(appearance_busy()||wardrobe_gameplay_pending||trainer->travel().active()||trainer->features().active()||sandbox_controller->active())return {false,"Wait for the current player operation"};
        force_blast_requires_equipped=sandbox_hotkeys.armed();
        const auto now=GetTickCount64();const auto result=force_blast_controller->begin(now);
        if(result.ok){force_blast_resume_at=now+250;trainer->show(false);}return {result.ok,result.message};
    },[]{return !force_blast_port?std::string("Force blast is unavailable"):force_blast_controller->active()?std::string("Wait for the current force blast"):force_blast_port->blocked();},
    []{return super_jump_controller&&super_jump_controller->enabled();},[](bool on)->ActionResult{
        if(!super_jump_controller||!super_jump_port)return {false,"Super jump is unavailable"};
        if(on){const auto why=super_jump_port->blocked();if(!why.empty())return {false,why};}
        super_jump_controller->set_enabled(on);return {true,super_jump_controller->message()};
    },[]{return super_jump_port?super_jump_port->blocked():std::string("Super jump is unavailable");});
    sandbox_spawn_adapter=std::make_unique<HostSpawnAdapter>(host,*native,[](std::uint64_t at,void* out,std::size_t bytes){SIZE_T read{};return ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<const void*>(at),out,bytes,&read)&&read==bytes;},[]{return spawn_qualification_cache;});
    auto ambient_spawn_hooks=sandbox_spawn_adapter->hooks();
    const auto destroy_spawned=ambient_spawn_hooks.destroy_owned;
    ambient_spawn_hooks.destroy_owned=[destroy_spawned](Entity entity){
        const auto held=sandbox_controller?sandbox_controller->held_subject():std::nullopt;
        if(held&&sandbox_same(held->entity,entity))return false;
        return destroy_spawned(entity);
    };
    sandbox_spawner=std::make_unique<SpawnController>(std::move(ambient_spawn_hooks));
    std::vector<UserModel> user_models;
    auto model_path=home/L"user_models.json";const auto configured_models=replacement_setting(L"PROJECTMANDY_USER_MODELS");if(!configured_models.empty())model_path=std::filesystem::path(configured_models);
    const auto model_input=catalog_display_authorized()?read_file(model_path,1048576):std::string{};
    if(!model_input.empty())try{user_models=parse_user_models(json::parse(model_input,1048576));}catch(const std::exception& error){log(std::string("Private user model list refused: ")+error.what());}
    auto playable_models=user_models;
    playable_models.insert(playable_models.begin(),{{"ped","Lucia",0x6b13b6b43f959856ull},{"ped","Jason",0xfbf1dae41545b75dull}});
    auto transform=[](std::uint64_t key)->ActionResult{
        if(!player_transform_controller||!player_transform_port)return {false,"Player-model switching is unavailable"};
        if(player_transform_controller->active())return {false,player_transform_controller->result().message};
        if(appearance_busy()||(sandbox_spawner&&sandbox_spawner->busy())||wardrobe_gameplay_pending||trainer->travel().active()||trainer->features().active()||(sandbox_controller&&sandbox_controller->active())||(vehicle_hop_controller&&vehicle_hop_controller->active()))return {false,"Finish the current player/held-target operation before changing models"};
        {const auto disabled=keep_look_policy(false,false);if(!disabled.ok)return disabled;}
        replacement_startup_pending=replacement_startup_redirect=false;sandbox_hotkeys.clear();if(super_jump_controller)super_jump_controller->set_enabled(false);if(air_dash_controller)air_dash_controller->set_enabled(false);if(air_steering_controller)air_steering_controller->set_enabled(false);
        const auto now=GetTickCount64();const auto accepted=player_transform_controller->begin({key,++sequence},now);
        if(accepted){if(!player_transform_original_model)player_transform_original_model=player_transform_controller->result().original_model;player_transform_resume_at=now+250;trainer->show(false);}
        return {accepted,player_transform_controller->result().message};
    };
    trainer->configure_player_models(playable_models,transform,[transform]()->ActionResult{return player_transform_original_model?transform(player_transform_original_model):ActionResult{false,"No original player model has been captured yet"};},[]()->ActionResult{
        if(!player_transform_controller)return {false,"Player-model switching is unavailable"};player_transform_controller->recover(GetTickCount64());return {true,player_transform_controller->result().message};
    },[]{return player_transform_controller?player_transform_controller->result().message:std::string("Unavailable");},[]{return player_transform_port?player_transform_port->blocker():std::string("Unavailable");},[]{return player_transform_controller&&player_transform_controller->active();});
    // Preferences contain model keys only; they are not session authority.
    const auto favorite_root=replacement_setting(L"PROJECTMANDY_USER_SETTINGS_DIR");
    const auto local_root=replacement_setting(L"LOCALAPPDATA");
    const auto favorite_path=(favorite_root.empty()?std::filesystem::path(local_root)/L"ProjectMandy"/L"trainer-settings":std::filesystem::path(favorite_root))/L"model_favorites.json";
    std::vector<std::uint64_t> favorite_keys;
    for(const auto& model:playable_models)if(suggested_model_favorite(model))favorite_keys.push_back(model.key);
    const auto favorite_text=read_file(favorite_path,16384);
    if(!favorite_text.empty())try{
        const auto saved=json::parse(favorite_text,16384);const auto* values=saved.get("keys");
        const auto* keys=values?std::get_if<json::Value::Array>(&values->data):nullptr;
        if(!keys||keys->size()>128)throw std::runtime_error("Favorite key list is invalid");
        std::vector<std::uint64_t> loaded;
        for(const auto& key:*keys){const auto value=key.text();std::uint64_t decoded{};const auto parsed=std::from_chars(value.data(),value.data()+value.size(),decoded);if(parsed.ec!=std::errc{}||parsed.ptr!=value.data()+value.size()||!decoded)throw std::runtime_error("Invalid favorite model identity");loaded.push_back(decoded);}
        favorite_keys=std::move(loaded);
    }catch(const std::exception& error){log(std::string("Favorite preferences refused: ")+error.what());}
    trainer->configure_model_favorites(std::move(favorite_keys),[favorite_path](const std::vector<std::uint64_t>& keys){
        std::filesystem::create_directories(favorite_path.parent_path());json::Value::Array values;for(const auto key:keys)values.emplace_back(std::to_string(key));
        write_file(favorite_path,json::Value::Object{{"schema","ProjectMandy.ModelFavorites"},{"version",1},{"keys",std::move(values)}});
    });
    const auto spawn_model=[](const UserModel& choice,std::uint64_t now,bool in_view)->ActionResult{
        if(choice.kind=="vehicle")return {false,"Use the prepared Vehicles catalogue for qualified vehicle creation"};
        if(!sandbox_spawner||sandbox_spawner->busy()||(sandbox_controller&&sandbox_controller->active())||appearance_busy()||trainer->travel().active()||trainer->features().active())return {false,"Wait for current spawn/player cleanup"};
        const auto kind=choice.kind=="ped"?SpawnKind::Ped:SpawnKind::Object;const auto why=sandbox_spawn_adapter->blocker(kind);if(!why.empty())return {false,why};
        for(const auto* name:{"PLAYER_PED_ID","GET_ENTITY_COORDS","GET_ENTITY_FORWARD_VECTOR","GET_ENTITY_HEADING"})if(!native->available(name))return {false,std::string("Spawn position native unavailable: ")+name};
        const auto ped=slot_value<Entity>(native->call("PLAYER_PED_ID",{}));if(!ped)return {false,"Player is unavailable"};
        auto at=slot_value<Vec3>(native->call("GET_ENTITY_COORDS",{ped.lo,ped.hi,1}));const auto direction=slot_value<Vec3>(native->call("GET_ENTITY_FORWARD_VECTOR",{ped.lo,ped.hi}));
        if(!sandbox_position(at)||!sandbox_finite(direction))return {false,"Spawn position is not finite"};
        at.x+=direction.x*5;at.y+=direction.y*5;at.z+=direction.z*5;
        auto heading=float_value(native->call("GET_ENTITY_HEADING",{ped.lo,ped.hi})[0]);
        if(in_view){
            if(!feature_qualification.sandbox_rendered_view_verified||!feature_qualification.sandbox_camera_ray_verified||!sandbox_port)return {false,"The displayed-camera ray is not qualified"};
            const auto player_at=slot_value<Vec3>(native->call("GET_ENTITY_COORDS",{ped.lo,ped.hi,1}));
            const auto view=sandbox_port->gameplay_view();if(!view)return {false,"Final rendered camera is unavailable"};
            const auto pose=sandbox_test_target_position(player_at,*view);if(!pose)return {false,"Test target needs a normal nearby gameplay view; aim at open level ground"};
            at=pose->position;heading=pose->heading;
        }
        const auto again=slot_value<Entity>(native->call("PLAYER_PED_ID",{}));if(!sandbox_same(ped,again))return {false,"Player changed before spawn"};
        const bool accepted=sandbox_spawner->begin({kind,choice.key,++sandbox_spawn_sequence,at,heading},now);
        const auto& message=sandbox_spawner->result().message;
        return {accepted,message.empty()&&accepted?"Spawn queued; waiting for model and task completion":message};
    };
    trainer->configure_user_models(std::move(user_models),[spawn_model](const auto& choice,auto now){return spawn_model(choice,now,false);});
    trainer->configure_live_tests([spawn_model]()->ActionResult{
        if(!native||!feature_qualification.native_profile_verified||(player_transform_controller&&player_transform_controller->active()))return {false,"Finish the player change and obtain fresh native qualification first"};
        const auto actor=slot_value<Entity>(native->call("PLAYER_PED_ID",{}));if(!actor)return {false,"Player unavailable"};
        const auto model=native->call("GET_ENTITY_MODEL",{actor.lo,actor.hi})[0];if(!model)return {false,"Current model unavailable"};
        trainer->show(false);return spawn_model(UserModel{"ped","Live-test target",model},GetTickCount64(),true);
    },[]()->ActionResult{
        if(!player_transform_controller||!player_transform_controller->request_continuation(GetTickCount64()))return {false,"No unexpired model change can be continued; check its recorded result"};
        trainer->show(false);player_transform_resume_at=GetTickCount64()+250;
        return {true,"Continuing the same accepted model change after the menu closes; no new request or deadline"};
    });
    trainer->configure_owned_armor(OwnedArmorHooks{
        []{return feature_qualification.native_profile_verified&&feature_qualification.armor_inventory_verified;},
        [](Entity player){ArmorProtectionReadback out{};out.qualified=feature_qualification.armor_parts_verified;if(!out.qualified)return out;for(unsigned index=0;index<6;++index){const auto maximum=float_value(native->call("VI_GET_PED_VITAL_MAX",{player.lo,player.hi,index})[0]);const auto current=float_value(native->call("VI_GET_PED_VITAL",{player.lo,player.hi,index})[0]);if(!std::isfinite(maximum)||!std::isfinite(current)||maximum>10000){out.qualified=false;return out;}if(maximum>0){if(current<0||current>maximum+0.01f){out.qualified=false;return out;}out.capacity+=maximum;out.current+=current;}}return out;},
        []{return feature_qualification.native_profile_verified&&feature_qualification.armor_parts_verified;},
        [](Entity player,bool capture){const auto current=composition_port?composition_port->capture_selected():std::nullopt;if(!current||current->ped.lo!=player.lo||current->ped.hi!=player.hi)return false;if(capture){armor_identity_before=current;return true;}if(!armor_identity_before||!same_subject(*current,*armor_identity_before))return false;for(const auto& part:armor_identity_before->parts)if(part.kind!=CompositionKind::Clothing){const auto found=std::find_if(current->parts.begin(),current->parts.end(),[&](const auto& value){return value.key==part.key&&value.state==part.state;});if(found==current->parts.end())return false;}return true;}});
    trainer->configure_armor_profile(ArmorProfileHooks{
        []{return feature_qualification.native_profile_verified&&feature_qualification.armor_parts_verified&&feature_qualification.armor_profile_verified;},
        [](Entity player)->std::optional<std::uint32_t>{if(!host||!host->entity_ptr||!feature_qualification.armor_profile_verified)return {};auto entity=player;const auto ped=reinterpret_cast<std::uintptr_t>(host->entity_ptr(&entity));return armor_profile_override([](std::uint64_t address,void* data,std::size_t size){SIZE_T count{};return ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<const void*>(address),data,size,&count)!=0&&count==size;},feature_qualification.title_base,ped);},
        [](Entity player,bool capture){const auto current=composition_port?composition_port->capture_selected():std::nullopt;if(!current||current->ped.lo!=player.lo||current->ped.hi!=player.hi)return false;if(capture){armor_profile_identity_before=current;return true;}if(!armor_profile_identity_before||!same_subject(*current,*armor_profile_identity_before))return false;for(const auto& part:armor_profile_identity_before->parts)if(part.kind!=CompositionKind::Clothing){const auto found=std::find_if(current->parts.begin(),current->parts.end(),[&](const auto& value){return value.key==part.key&&value.state==part.state;});if(found==current->parts.end())return false;}return true;}});
    trainer->wardrobe().set_preparation("startup",false,"Preparing the item index");
    poll_launch_catalogs();poll_feature_files();poll_catalog_preparation();
    wchar_t auto_setting[4]{};
    const bool auto_enabled=GetEnvironmentVariableW(L"PROJECT_MANDY_AUTO_FULL_OUTFIT",auto_setting,4)==1&&auto_setting[0]==L'1';
    wchar_t experimental_setting[4]{};
    if(auto_enabled||(GetEnvironmentVariableW(L"PROJECT_MANDY_EXPERIMENTAL",experimental_setting,4)==1&&experimental_setting[0]==L'1'))trainer->activate("settings.experimental");
    appearance_watch.enable(false);trainer->set_auto_reapply(keep_selected_look);
    if(auto_enabled)log("Automatic full-outfit environment request suppressed; current wardrobe is preserved");
    configure_replacement_startup();
    if(replacement_setting(L"PROJECTMANDY_PUBLIC_RELEASE")==L"1")trainer->hide_developer_controls();
    menu_input.reset();sandbox_hotkeys.clear();trainer_input_ready.store(true,std::memory_order_release);
    log("trainer started; F4 opens Project Mandy");
    publish_ui(UiCommit::Status,status());
    native_menu_commands.ready();
    std::uint64_t poll_at{},hold_at{},wardrobe_poll_at{};
    while(!host->is_blocked()){
        if(host_settings_open()){menu_input.reset();menu_input.show(trainer->open(),GetTickCount64());}
        const auto search_update=menu_search.take();
        if(search_update.changed)trainer->search_items(search_update.text);
        if(search_update.cancelled){trainer->search_items("");menu_search.end();}
        if(search_update.submitted)menu_search.end();
        auto keys=menu_input.take(GetTickCount64());if(menu_search.active())keys&=Toggle;
        if(!native_trainer_enabled&&(keys&Toggle)){details_open=false;menu_search.end();trainer->show(!trainer->open());if(trainer->open()&&!wardrobe_gameplay_pending)trainer->update_wardrobe_caps(current_wardrobe_caps(trainer->wardrobe().source()));}
        if(trainer->open()){
            const auto moving=keys&(MenuMoveUp|MenuMoveDown|MenuMoveLeft|MenuMoveRight|MenuLayoutReset);
            if(moving){
                if(keys&MenuLayoutReset)menu_layout.reset();
                else menu_layout.move((keys&MenuMoveRight?1:0)-(keys&MenuMoveLeft?1:0),(keys&MenuMoveDown?1:0)-(keys&MenuMoveUp?1:0));
                layout_save_due=GetTickCount64()+400;
                trainer->set_message("Menu position adjusted; Shift+Home resets layout");
            }
            if(keys&MenuSearch&&trainer->search_supported()){details_open=false;trainer->set_page(trainer->search_page());menu_input.reset();menu_input.show(true,GetTickCount64());menu_search.begin(trainer->search_query());keys&=Toggle;}
            if(keys&Up){details_open=false;trainer->move(-1);}if(keys&Down){details_open=false;trainer->move(1);}
            if(keys&Left)trainer->adjust(-1);if(keys&Right)trainer->adjust(1);
            if(keys&Select){const auto id=trainer->rows()[trainer->cursor()].id;const bool was_busy=feature_work_active();auto action=trainer->activate(id);begin_feature_job(id,true,action.ok,was_busy);log(action.message);}
            if(keys&MenuDetails){details_open=!details_open;if(details_open){const auto result=trainer->details_selected();log(result.message);}}
            if(keys&Back){if(details_open)details_open=false;else trainer->back();}
        }
        auto now=GetTickCount64();
        if(layout_save_due&&now>=layout_save_due){
            layout_save_due=0;
            try{write_file(home/L"menu_layout.json",menu_layout.save());}
            catch(const std::exception& error){log(std::string("Menu position was not saved: ")+error.what());}
        }
        if(now>=wardrobe_poll_at){wardrobe_poll_at=now+(trainer->wardrobe().browse_preparing()?25:250);poll_wardrobe();}
        if(prepared_wardrobe_installed)refresh_native_menu_context(now);
        menu_input.show(trainer->open(),now);
        const auto& sq=feature_qualification;
        sandbox_qualification_cache={sq.native_profile_verified?sandbox_process_token:0,sq.native_profile_verified,sq.navigation_profile_verified&&sq.benchmark_native_verified,sq.sandbox_collision_verified,sq.sandbox_camera_verified,sq.sandbox_targeting_verified,sq.sandbox_velocity_verified,sq.native_profile_verified&&host_owner_tick_available(host),sq.sandbox_world_targets_verified,sq.freeze_owner_context_verified,sq.freeze_owner_lookup_verified,sq.sandbox_motion_verified,sq.sandbox_camera_ray_verified,sq.sandbox_physics_targets_verified,sq.sandbox_rendered_view_verified,sq.physics_impulse_verified,sq.ped_physics_preparation_verified,sq.ped_detach_verified,sq.prop_activation_verified};
        spawn_qualification_cache={sq.native_profile_verified,sq.spawn_ped_verified&&sq.spawn_object_verified,sq.spawn_cleanup_verified,sandbox_process_token,0,sq.spawn_ped_task_type,sq.spawn_object_task_type};
        const bool power_session_active=(air_steering_controller&&air_steering_controller->enabled())||sandbox_hotkeys.armed()||(sandbox_controller&&sandbox_controller->active())||(super_jump_controller&&super_jump_controller->enabled())||(air_dash_controller&&air_dash_controller->enabled())||(force_blast_controller&&force_blast_controller->active());
        if(power_session_active){
            std::optional<PowerIdentity> current;
            try{
                if(sq.native_profile_verified&&native->available("PLAYER_PED_ID")&&native->available("GET_ENTITY_MODEL")&&native->available("GET_ENTITY_HEALTH")){
                    const auto ped=slot_value<Entity>(native->call("PLAYER_PED_ID",{}));
                    if(ped)current=PowerIdentity{ped,native->call("GET_ENTITY_MODEL",{ped.lo,ped.hi})[0],sandbox_process_token,static_cast<std::int64_t>(native->call("GET_ENTITY_HEALTH",{ped.lo,ped.hi})[0])>0};
                }
            }catch(...){current.reset();}
            if(power_session.interrupted(current)){
                sandbox_hotkeys.clear();sandbox_keyboard.clear();if(sandbox_controller)sandbox_controller->stop(now,"Player, model or life-state changed");
                if(super_jump_controller)super_jump_controller->set_enabled(false);if(air_dash_controller)air_dash_controller->set_enabled(false);if(air_steering_controller)air_steering_controller->set_enabled(false);if(force_blast_controller)force_blast_controller->cancel();
                const std::string reason="Powers stopped after player, model or life-state change; owned cleanup retained";
                if(sandbox_notice!=reason){sandbox_notice=reason;sandbox_notice_until=now+5000;trainer->set_message(reason);log(reason);}
            }
        }else power_session.clear();
        static std::string sandbox_message,spawn_message,sandbox_stop_reason;
        if(sandbox_controller){
            const bool active=sandbox_controller->active();const bool was_holding=sandbox_controller->mode()==SandboxController::Mode::Telekinesis;DWORD foreground_pid{};
            if(const auto window=GetForegroundWindow())GetWindowThreadProcessId(window,&foreground_pid);
            const bool background=foreground_pid!=GetCurrentProcessId();
            const bool semantic_hold=sandbox_controller->mode()==SandboxController::Mode::Telekinesis&&diagnostic_action_lease.allows(DiagnosticActionLease::Hold,now);
            if(background&&active&&!semantic_hold)sandbox_controller->stop(now,"Game lost focus and no diagnostic action lease remains");
            if(active&&!trainer->toggled("settings.experimental"))sandbox_controller->stop(now,"Experimental powers disabled");
            const bool settings_open=host_settings_open();
            const bool input_owned=launch_catalog_inputs.blocked()||(background&&!semantic_hold)||trainer->open()||settings_open||menu_input.blocks_game(now)||(native_trainer_enabled&&native_input_mode.load()!=0);
            if(input_owned||background)sandbox_keyboard.clear();
            const bool controls_enabled=!launch_catalog_inputs.blocked()&&!background&&trainer->toggled("settings.experimental")&&trainer->toggled("sandbox.shortcuts");
            const bool shortcuts=!input_owned&&controls_enabled;
            sandbox_hotkeys.configure(controls_enabled,shortcuts);
            if(background)sandbox_hotkeys.clear();
            sandbox_pad_deadline=controls_enabled?now+2000:0;
            sandbox_hotkeys_enabled=shortcuts;
            // Pause/Map can drain the queued disarm while owning input. The
            // authoritative router state still requires physical restoration.
            if(was_holding&&!sandbox_hotkeys.armed()&&!semantic_hold)sandbox_controller->stop(now,"Telekinesis holstered");
            const auto command=sandbox_hotkeys.take(shortcuts);
            if(command==SandboxHotkeys::ArmToggle||command==SandboxHotkeys::Disarm){
                if(!sandbox_hotkeys.armed()){
                    if(sandbox_controller->mode()==SandboxController::Mode::Telekinesis)sandbox_controller->stop(now);
                    sandbox_notice="Telekinesis off; normal game controls restored";
                }else if(sandbox_controller->active()&&sandbox_controller->mode()!=SandboxController::Mode::Telekinesis){
                    sandbox_hotkeys.set_armed(false);sandbox_notice="Stop no-clip or free camera before using telekinesis";
                }else sandbox_notice="Telekinesis equipped: O/A grab, U/X blast or throw, N/Y pull";
                sandbox_notice_until=now+4000;trainer->set_message(sandbox_notice);
            }else if(command==SandboxHotkeys::Dash){
                const bool allowed=!appearance_busy()&&!wardrobe_gameplay_pending&&!trainer->travel().active()&&!trainer->features().active()&&!trainer->vehicle_control_pending()&&(!air_steering_controller||!air_steering_controller->enabled())&&(!player_transform_controller||!player_transform_controller->active())&&(!vehicle_hop_controller||!vehicle_hop_controller->active())&&(!sandbox_controller->active()||sandbox_controller->mode()==SandboxController::Mode::Telekinesis);
                const auto dash=air_dash_controller?air_dash_controller->request(now,allowed):AirDashResult{false,"Air dash is unavailable",{}};
                sandbox_notice=dash.message;sandbox_notice_until=now+4000;trainer->set_message(dash.message);log("Air dash: "+dash.message);
            }else if(command){
                const auto action=command==SandboxHotkeys::Throw?(sandbox_controller->mode()==SandboxController::Mode::Telekinesis?"sandbox.throw":"sandbox.blast"):command==SandboxHotkeys::PullNear?"sandbox.pull":sandbox_controller->mode()==SandboxController::Mode::Telekinesis?"sandbox.release":"sandbox.hold";
                const bool starting=command==SandboxHotkeys::HoldRelease&&!sandbox_controller->active();
                if(starting&&(trainer->vehicle_control_pending()||(air_steering_controller&&air_steering_controller->enabled())||appearance_busy()||wardrobe_gameplay_pending||trainer->travel().active()||trainer->features().active()||(force_blast_controller&&force_blast_controller->active()))){sandbox_notice="Wait for current player cleanup before holding a target";trainer->set_message(sandbox_notice);}
                else{const auto result=trainer->activate(action);sandbox_notice=result.message;trainer->set_message(result.message);log(std::string("Gameplay shortcut: ")+result.message);}
                sandbox_notice_until=now+4000;
            }
            sandbox_controller->speed(static_cast<float>(trainer->number("sandbox.speed")));sandbox_controller->fov(static_cast<float>(trainer->number("sandbox.fov")));
            const bool holding=sandbox_controller->mode()==SandboxController::Mode::Telekinesis;
            if(shortcuts&&sandbox_hotkeys.armed()&&!sandbox_controller->active()&&(!force_blast_controller||!force_blast_controller->active())&&sandbox_port){
                sandbox_target_preview=sandbox_port->preview_target(now);
                sandbox_target_preview_until=now+350;
            }else{sandbox_target_preview=0;sandbox_target_preview_until=0;if(sandbox_port&&!sandbox_controller->active())sandbox_port->cancel_preview();}
            auto motion_input=sandbox_keyboard.input(holding);motion_input.distance=holding?sandbox_hotkeys.distance_axis():0;
            if(now>=sandbox_resume_at)sandbox_controller->advance(now,motion_input,input_owned,background&&!semantic_hold);
            sandbox_input_capture=sandbox_controller->verified()&&sandbox_controller->mode()==SandboxController::Mode::FreeCamera;
            if(sandbox_controller->stop_reason()!=sandbox_stop_reason){sandbox_stop_reason=sandbox_controller->stop_reason();if(!sandbox_stop_reason.empty())log("Sandbox cleanup cause: "+sandbox_stop_reason);}
            if((active||sandbox_controller->active())&&sandbox_controller->message()!=sandbox_message){
                sandbox_message=sandbox_controller->message();trainer->set_message(sandbox_message);
                const auto target=sandbox_controller->held_subject();
                log("Sandbox phase: "+sandbox_message+(target?"; target="+std::to_string(target->entity.lo)+":"+std::to_string(target->entity.hi)+" model="+std::to_string(target->model):""));
                if(was_holding||holding){sandbox_notice=sandbox_message;sandbox_notice_until=now+4000;}
            }
        }
        if(sandbox_spawner){const bool busy=sandbox_spawner->busy();if(busy&&!trainer->toggled("settings.experimental"))sandbox_spawner->cancel();
            sandbox_spawner->advance(now);const auto& spawned=sandbox_spawner->result();if(spawned.ok&&spawned.resources_released&&spawned.entity)sandbox_owned_entities.emplace(spawned.entity.lo,spawned.entity.hi);
            if((busy||sandbox_spawner->busy())&&!spawned.message.empty()&&spawned.message!=spawn_message){spawn_message=spawned.message;trainer->set_message(spawn_message);}}
        if(trainer->vehicle_control_pending()){
            DWORD foreground_pid{};if(const auto window=GetForegroundWindow())GetWindowThreadProcessId(window,&foreground_pid);
            trainer->advance_vehicle_controls(now,(foreground_pid==GetCurrentProcessId()||diagnostic_action_lease.allows(DiagnosticActionLease::Vehicle,now))&&!trainer->open()&&!host_settings_open()&&!menu_input.blocks_game(now)&&!appearance_busy()&&!wardrobe_gameplay_pending&&!trainer->travel().active()&&!trainer->features().active()&&!sandbox_controller->active()&&(!vehicle_hop_controller||!vehicle_hop_controller->active())&&(!player_transform_controller||!player_transform_controller->active())&&(!force_blast_controller||!force_blast_controller->active())&&(!air_steering_controller||!air_steering_controller->enabled())&&trainer->toggled("settings.experimental"));
        }
        if(air_steering_controller&&air_steering_controller->enabled()){
            DWORD foreground_pid{};if(const auto window=GetForegroundWindow())GetWindowThreadProcessId(window,&foreground_pid);
            const bool allowed=foreground_pid==GetCurrentProcessId()&&!trainer->open()&&!host_settings_open()&&!menu_input.blocks_game(now)&&!appearance_busy()&&!wardrobe_gameplay_pending&&!trainer->travel().active()&&!trainer->features().active()&&!trainer->vehicle_control_pending()&&!sandbox_controller->active()&&(!vehicle_hop_controller||!vehicle_hop_controller->active())&&(!player_transform_controller||!player_transform_controller->active())&&(!force_blast_controller||!force_blast_controller->active())&&trainer->toggled("settings.experimental");
            const auto input=sandbox_keyboard.input();air_steering_controller->advance(now,{input.forward,input.right,input.up},allowed);
        }
        if(super_jump_controller&&super_jump_controller->enabled()){
            if(!trainer->toggled("settings.experimental"))super_jump_controller->set_enabled(false);
            DWORD foreground_pid{};if(const auto window=GetForegroundWindow())GetWindowThreadProcessId(window,&foreground_pid);
            const bool allowed=foreground_pid==GetCurrentProcessId()&&!trainer->open()&&!host_settings_open()&&!menu_input.blocks_game(now)&&!appearance_busy()&&!wardrobe_gameplay_pending&&!trainer->travel().active()&&!trainer->features().active()&&!trainer->vehicle_control_pending()&&(!air_steering_controller||!air_steering_controller->enabled())&&(!player_transform_controller||!player_transform_controller->active())&&(!vehicle_hop_controller||!vehicle_hop_controller->active())&&(!sandbox_controller->active()||sandbox_controller->mode()==SandboxController::Mode::Telekinesis);
            super_jump_controller->advance(now,allowed);
        }
        if(air_dash_controller&&air_dash_controller->enabled()){
            if(!trainer->toggled("settings.experimental"))air_dash_controller->set_enabled(false);
            DWORD foreground_pid{};if(const auto window=GetForegroundWindow())GetWindowThreadProcessId(window,&foreground_pid);
            const bool allowed=foreground_pid==GetCurrentProcessId()&&!trainer->open()&&!host_settings_open()&&!menu_input.blocks_game(now)&&!appearance_busy()&&!wardrobe_gameplay_pending&&!trainer->travel().active()&&!trainer->features().active()&&!trainer->vehicle_control_pending()&&(!air_steering_controller||!air_steering_controller->enabled())&&(!player_transform_controller||!player_transform_controller->active())&&(!vehicle_hop_controller||!vehicle_hop_controller->active())&&(!sandbox_controller->active()||sandbox_controller->mode()==SandboxController::Mode::Telekinesis);
            air_dash_controller->advance(now,allowed);
        }
        if(vehicle_hop_controller&&vehicle_hop_controller->active()&&now>=vehicle_hop_resume_at){
            DWORD foreground_pid{};if(const auto window=GetForegroundWindow())GetWindowThreadProcessId(window,&foreground_pid);
            vehicle_hop_controller->advance(now,(foreground_pid==GetCurrentProcessId()||diagnostic_action_lease.allows(DiagnosticActionLease::Vehicle,now))&&!trainer->open()&&!host_settings_open()&&!appearance_busy()&&!wardrobe_gameplay_pending&&!trainer->travel().active()&&!trainer->features().active()&&!trainer->vehicle_control_pending()&&(!air_steering_controller||!air_steering_controller->enabled())&&trainer->toggled("settings.experimental"));
        }
        if(player_transform_controller&&player_transform_controller->active()&&now>=player_transform_resume_at){
            DWORD foreground_pid{};if(const auto window=GetForegroundWindow())GetWindowThreadProcessId(window,&foreground_pid);
            player_transform_controller->advance(now,(foreground_pid==GetCurrentProcessId()||diagnostic_action_lease.allows(DiagnosticActionLease::Model,now))&&!trainer->open()&&!host_settings_open()&&!appearance_busy()&&!wardrobe_gameplay_pending&&!trainer->travel().active()&&!trainer->features().active()&&!trainer->vehicle_control_pending()&&(!air_steering_controller||!air_steering_controller->enabled())&&trainer->toggled("settings.experimental"));
        }
        if(player_transform_controller&&!player_transform_controller->active()){
            const auto& transformed=player_transform_controller->result();
            if(transformed.correlation&&transformed.correlation!=animal_loadout_seen_transform&&transformed.model_changed&&transformed.resources_released&&transformed.owned_player_confirmed){
                animal_loadout_seen_transform=transformed.correlation;archive_animal_loadout(transformed.current_actor);
                if(trainer->toggled("settings.experimental")&&feature_qualification.animal_loadouts.contains(transformed.confirmed_model)){
                    const auto queued=queue_animal_loadout(now,transformed.correlation);log("Model attack loadout: "+queued.message);
                }
            }
        }
        if(animal_loadout_queued&&(!trainer->toggled("settings.experimental")||now>=animal_loadout_resume_at+5000)){
            animal_loadout_queued=false;animal_loadout_notice="Unsubmitted attack-loadout intent cancelled after disable or preparation deadline; no installer dispatched";
        }
        if(animal_loadout_queued&&now>=animal_loadout_resume_at&&!trainer->open()&&!host_settings_open()&&!appearance_busy()&&!wardrobe_gameplay_pending&&!trainer->features().active()&&(!player_transform_controller||!player_transform_controller->active())){
            animal_loadout_queued=false;
            const auto actor=slot_value<Entity>(native->call("PLAYER_PED_ID",{}));
            if(!sandbox_same(actor,animal_loadout_queued_actor)||native->call("GET_ENTITY_MODEL",{actor.lo,actor.hi})[0]!=animal_loadout_queued_model){animal_loadout_notice="Attack-loadout actor changed before submission; nothing installed";}
            else{
                const auto expected_model=animal_loadout_queued_model;
                animal_loadout=std::make_unique<NativeAnimalLoadout>(*native,[expected_model]{
                    const auto found=feature_qualification.animal_loadouts.find(expected_model);
                    if(found==feature_qualification.animal_loadouts.end())return AnimalLoadoutQualification{};
                    return AnimalLoadoutQualification{sandbox_process_token,expected_model,found->second.loadout,found->second.weapon,
                        feature_qualification.native_profile_verified&&feature_qualification.animal_loadout_verified&&feature_qualification.weapon_selection_verified&&host&&host->is_blocked&&!host->is_blocked(),true,feature_qualification.native_profile_verified&&feature_qualification.weapon_selection_verified};
                });
                animal_loadout->begin(animal_loadout_queued_correlation,now);
                if(animal_loadout->status().submitted)animal_loadout_attempted.emplace(actor.lo,actor.hi);
                animal_loadout_notice=animal_loadout->status().message;log("Model attack loadout: "+animal_loadout_notice);
            }
        }
        if(animal_loadout&&animal_loadout->active())animal_loadout->advance(now);
        if(animal_loadout&&animal_loadout->status().verified)animal_loadout_attempted.erase({animal_loadout->status().actor.lo,animal_loadout->status().actor.hi});
        if(force_blast_controller&&force_blast_controller->active()&&now>=force_blast_resume_at){
            DWORD foreground_pid{};if(const auto window=GetForegroundWindow())GetWindowThreadProcessId(window,&foreground_pid);
            const bool semantic_blast=diagnostic_action_lease.allows(DiagnosticActionLease::Blast,now);
            const bool blocked=trainer->vehicle_control_pending()||(air_steering_controller&&air_steering_controller->enabled())||(foreground_pid!=GetCurrentProcessId()&&!semantic_blast)||trainer->open()||!trainer->toggled("settings.experimental")||(force_blast_requires_equipped&&!sandbox_hotkeys.armed()&&!semantic_blast)||host_settings_open()||appearance_busy()||wardrobe_gameplay_pending||trainer->travel().active()||trainer->features().active()||sandbox_controller->active()||(player_transform_controller&&player_transform_controller->active());
            if(blocked)force_blast_controller->cancel();else force_blast_controller->advance(now);
            if(!force_blast_controller->active()){
                const auto& result=force_blast_controller->result();
                if(sandbox_observer&&sandbox_port)try{for(const auto& outcome:result.outcomes)if(outcome.state=="submitted"){
                    const auto subject=sandbox_port->inspect(outcome.entity);
                    if(subject&&subject->model==outcome.model)sandbox_observer->capture_observed(now,*subject);
                    break; // A bounded representative exact target; later explicit readback reuses it.
                }}catch(...){log("Blast effect readback unavailable; no physics operation repeated");}
                sandbox_notice="Force blast: "+std::to_string(result.submitted)+" impulse requests"+(result.truncated?" (limited sample)":"")+(result.unknown?"; uncertain request was not retried":"");
                sandbox_notice_until=now+5000;trainer->set_message(sandbox_notice);log(result.message+"; "+sandbox_notice);
            }
        }
        const auto capture=sandbox_input_capture.load()||(native_trainer_enabled?(native_input_mode.load()==2||native_menu_input.blocks_game(now)):menu_input.blocks_game(now));
        const bool native_selective_capture=native_trainer_enabled&&native_input_mode.load()==1&&native_menu_input.selective_capture();
        input_capture.publish(capture,now,true,native_selective_capture);
        if(capture&&!native_selective_capture)capture_menu_controls(*native);
        advance_replacement_startup(now);
        const auto previous_preview=preview->message();const bool was_active=preview->active();preview->advance(now);trainer->set_appearance_busy(appearance_busy());
        if(was_active&&!preview->active()){
            if(preview->stage()=="apply-accepted"){
                if(selected_replacement.id=="mandy"){appearance_watch.applied(preview->target_player(),now);record_appearance_intent(preview_intent_epoch,keep_selected_look);}
                const auto message=keep_selected_look?keep_look_policy(true,false).message:selected_replacement.label+" appearance ready; Preserve Look is off";
                trainer->set_message(message);log(message);publish_ui(UiCommit::Status,status());
            }
            else{if(persistence)persistence->user_failed(preview_intent_epoch,now);if(watch_attempt_active)appearance_watch.completed(false);}
            if(replacement_startup_redirect){
                replacement_startup_redirect=false;
                // Successful completion above applies the requested routing policy.
            }
            watch_attempt_active=false;
        }
        if(previous_preview!=preview->message()){trainer->set_message(preview->message());log(preview->message());publish_ui(UiCommit::Status,status());}
        const auto previous_selective=selective->message();const bool selective_was_active=selective->active();selective->advance(now);trainer->set_appearance_busy(appearance_busy());
        if(selective_was_active&&!selective->active()&&selective->stage()=="states-confirmed")appearance_watch.applied(selective->target_player(),now);
        if(previous_selective!=selective->message()){trainer->set_message(selective->message());log(selective->message());publish_ui(UiCommit::Status,status());}
        advance_clothing(now);
        advance_body_detail(now);
        if(npc_wardrobe&&npc_wardrobe->session()){
            const auto previous_npc=npc_wardrobe->message();npc_recovery->advance(now);if(npc_leaf->active()&&!npc_clothing->active())npc_leaf->advance(now);npc_wardrobe->advance(now);trainer->set_appearance_busy(appearance_busy());
            if(previous_npc!=npc_wardrobe->message()){trainer->set_message(npc_wardrobe->message());log("Jason NPC: "+npc_wardrobe->message());publish_ui(UiCommit::Status,status());}
        }
        advance_watch(now);
        advance_persistence(now);
        advance_deferred_travel();
        const auto previous=trainer->last();trainer->advance(now);advance_native_menu_requests(now);advance_native_menu_commands();finish_read_only_wardrobe_timeout();finish_feature_job();finish_native_operation_owner();
        if(previous!=trainer->last()){log(trainer->last());publish_ui(UiCommit::Status,status());}
        if(now>=poll_at){poll_at=now+500;reply_outbox->flush();trainer->set_feature_transport_busy(reply_outbox->feature_pending());poll_launch_catalogs();poll_feature_files();poll_catalog_preparation();publish_trainer_stats();trainer->set_selective_capability(false);if(trainer->open()&&!wardrobe_gameplay_pending)trainer->update_wardrobe_caps(current_wardrobe_caps(trainer->wardrobe().source()));poll_research();poll_ui();}
        if(now>=hold_at){hold_at=now+250;trainer->held_tick();}
        publish_native_menu_view(now);if(!native_trainer_enabled)draw();native_script_clock.store(GetTickCount64(),std::memory_order_release);host->script_wait(0);
    }
    sandbox_pad_deadline=0;sandbox_hotkeys_enabled=false;sandbox_hotkeys.clear();
    if(super_jump_controller)super_jump_controller->set_enabled(false);
    if(air_dash_controller)air_dash_controller->set_enabled(false);if(air_steering_controller)air_steering_controller->set_enabled(false);if(vehicle_hop_controller)vehicle_hop_controller->cancel();if(player_transform_controller)player_transform_controller->cancel(GetTickCount64());
    if(force_blast_controller)force_blast_controller->cancel();if(trainer)trainer->cancel_vehicle_controls();
    native_menu_commands.stop();native_menu_view.invalidate();native_menu_tree.invalidate();native_menu_input.stop();trainer_stats.invalidate();menu_input.reset();input_capture.stop();
    if(persistence)persistence->disable();
    trainer->stop_cheats(GetTickCount64());
    trainer->cancel_travel();
    trainer->cancel_features();
    preview->cancel(GetTickCount64());
    selective->cancel(GetTickCount64());
    garments->cancel(GetTickCount64());
    body_detail->cancel(GetTickCount64());
    composition_controller->cancel();
    log("host blocked; trainer stopped");
}
}
extern "C" __declspec(dllexport) int pm_trainer_enqueue_v1(std::uint32_t id,std::uint32_t action,std::uint32_t value){
    std::array<std::uint32_t,12> snapshot{};if(!trainer_stats.read(snapshot.data(),12))return 0;
    if(action<1||action>4||value>1)return -1;
    constexpr std::array<unsigned,4> bits{9,6,7,8};
    constexpr std::array<unsigned,4> desired_bits{10,3,4,5};
    const bool disabling_owned=value==0&&((snapshot[2]&(1u<<desired_bits[action-1]))!=0||(snapshot[2]&4096u)!=0);
    if((snapshot[2]&(1u<<bits[action-1]))==0&&!disabling_owned)return -1;
    return native_menu_requests.submit(id,action,value);
}

extern "C" __declspec(dllexport) int pm_trainer_stats_v1(std::uint32_t* words,std::uint32_t count) { return trainer_stats.read(words,count)?1:0; }
// Host input-poll thread: pure input state only. Never call a title native,
// Trainer, file transport or entity controller here. Gameplay owns the lease.
extern "C" __declspec(dllexport) int pm_trainer_gamepad_input_v1(std::uint32_t count,const std::uint32_t* raw,std::uint32_t* masks,std::uint32_t flags) noexcept {
    if(!masks)return -1;
    if(count!=4)return -1;
    for(std::size_t i=0;i<4;++i)masks[i]=0;
    if(!raw||(flags&~1u))return -1;
    try{
        std::array<std::uint32_t,4> preparation_buttons{};std::copy_n(raw,4,preparation_buttons.begin());
        if(launch_catalog_inputs.pads(preparation_buttons)){
            // These masks REMOVE physical buttons before the runtime's own
            // loading filter. While preparing, leave them untouched so the
            // runtime can allow account/player confirmation before world load.
            // After release, drain buttons held through loading to neutral.
            if(!launch_catalog_inputs.blocked())std::copy_n(raw,4,masks);
            sandbox_hotkeys.clear();return 0;
        }
        const auto now=GetTickCount64(),deadline=sandbox_pad_deadline.load();
        if(!deadline||deadline<=now||deadline-now>2000){sandbox_hotkeys.clear();return -1;}
        SandboxHotkeys::PadButtons buttons{};for(std::size_t i=0;i<4;++i)buttons[i]=raw[i];
        const bool allowed=sandbox_hotkeys_enabled.load()&&!(flags&1u);
        const auto consumed=sandbox_hotkeys.pads(buttons,allowed);
        bool any{};if(allowed)for(std::size_t i=0;i<4;++i){masks[i]=consumed[i];any=any||masks[i]!=0;}
        if(any)sandbox_last_pad=true;
        return 0;
    }catch(...){for(std::size_t i=0;i<4;++i)masks[i]=0;return -1;}
}
extern "C" __declspec(dllexport) std::uint32_t pm_trainer_menu_view_size_v1(){return mandy::NativeMenuView::bytes;}
extern "C" __declspec(dllexport) int pm_trainer_menu_view_v1(std::uint32_t version,void* destination,std::uint32_t capacity){return native_menu_view.read(destination,capacity,version);}
extern "C" __declspec(dllexport) int pm_trainer_menu_page_v2(const char* page,std::uint32_t page_length,std::uint32_t first,std::uint32_t selected,
    std::uint64_t expected_generation,const char* search,std::uint32_t search_length,void* destination,std::uint32_t capacity){
    return native_menu_tree.read(page,page_length,first,selected,expected_generation,search,search_length,destination,capacity);
}
extern "C" __declspec(dllexport) int pm_trainer_native_toggle_v2(){return native_trainer_enabled&&native_menu_input.take_toggle()?1:0;}
extern "C" __declspec(dllexport) std::uint64_t pm_trainer_script_clock_v2(){return native_script_clock.load(std::memory_order_acquire);}
extern "C" __declspec(dllexport) int pm_trainer_native_input_v2(std::uint32_t mode,std::uint32_t* keys,char* text,std::uint32_t capacity){
    if(!native_trainer_enabled||mode>2||!keys||!text||!capacity||capacity>129)return -1;
    const auto end=std::find(text,text+capacity,'\0');if(end==text+capacity)return -1;
    std::string search(text,end);unsigned input{};const auto now=GetTickCount64();
    native_input_mode.store(mode);const auto flags=native_menu_input.poll(mode==1,now,input,search);
    if(search.size()>=capacity)return -1;
    *keys=input;std::memcpy(text,search.c_str(),search.size()+1);
    input_capture.publish(sandbox_input_capture.load()||mode==2||native_menu_input.blocks_game(now),now,true,mode==1&&native_menu_input.selective_capture());
    return static_cast<int>(flags);
}
extern "C" __declspec(dllexport) std::uint32_t pm_trainer_request_size_v1(){return sizeof(mandy::NativeMenuCommandV1);}
extern "C" __declspec(dllexport) std::uint32_t pm_trainer_request_reply_size_v1(){return sizeof(mandy::NativeMenuCommandReplyV1);}
extern "C" __declspec(dllexport) int pm_trainer_request_v1(std::uint32_t version,const void* request,std::uint32_t bytes){
    if(version!=1||!request||bytes!=sizeof(mandy::NativeMenuCommandV1))return -1;
    mandy::NativeMenuCommandV1 copy;std::memcpy(&copy,request,sizeof(copy));return native_menu_commands.submit(copy);
}
extern "C" __declspec(dllexport) int pm_trainer_request_v2(std::uint32_t version,const void* request,std::uint32_t bytes,
    std::uint64_t expected_generation,const mandy::NativeMenuDraftV2* drafts,std::uint32_t draft_count){
    if(version!=2||!native_trainer_enabled||!request||bytes!=sizeof(mandy::NativeMenuCommandV1)||draft_count>16||(!drafts&&draft_count))return -1;
    mandy::NativeMenuCommandV1 copy;std::memcpy(&copy,request,sizeof(copy));
    return native_menu_commands.submit_v2(copy,expected_generation,drafts,draft_count);
}
extern "C" __declspec(dllexport) int pm_trainer_request_status_v1(std::uint32_t version,std::uint64_t id,void* destination,std::uint32_t capacity){
    if(version!=1||!destination||capacity<sizeof(mandy::NativeMenuCommandReplyV1))return -1;
    mandy::NativeMenuCommandReplyV1 copy;const auto result=native_menu_commands.read(id,copy);
    if(result==1&&native_trainer_enabled&&copy.state==static_cast<std::uint32_t>(NativeCommandState::Terminal)&&native_published_terminal.load(std::memory_order_acquire)!=copy.id)return 0;
    if(result==1)std::memcpy(destination,&copy,sizeof(copy));return result;
}
extern "C" __declspec(dllexport) int shvi_plugin_load(const mandy::HostApi* api) {
    if(!api||api->major!=1||api->size<mandy::kBaseHostApiSize||!api->log||!api->is_blocked||!api->native_exists||!api->native_init||!api->native_push64||!api->native_call||!api->script_register||!api->keyboard_register||!api->module_unregister||!api->script_wait)return -5;
    host=api;
    wchar_t path[32768]{};auto n=GetEnvironmentVariableW(L"SHVI_HOME",path,32768);
    if(!n||n>=32768)return -1;
    home=std::filesystem::path(path);if(!home.is_absolute()||!std::filesystem::is_directory(home))return -1;
    // Only the standalone F4 presentation is supported. Retired native-page
    // environment values must not suppress the working trainer renderer.
    native_trainer_enabled=false;
    try{const auto layout=read_file(home/L"menu_layout.json",4096);if(!layout.empty())menu_layout.load(json::parse(layout,4096));}catch(...){menu_layout.reset();}
    if(api->is_blocked())return -3;
    input_capture.resume();input_capture.publish(false,GetTickCount64());
    if(api->keyboard_register(keyboard,nullptr)!=0){input_capture.stop();return -1;}
    if(api->script_register(&module_anchor,script,nullptr)!=0){input_capture.stop();api->module_unregister(&module_anchor);return -1;}
    log("plugin loaded; independent original addon, waiting for game-ready gate");return 0;
}
extern "C" __declspec(dllexport) void shvi_plugin_unload() { trainer_input_ready.store(false,std::memory_order_release);sandbox_pad_deadline=0;sandbox_hotkeys_enabled=false;sandbox_hotkeys.clear();native_menu_commands.stop();native_menu_tree.invalidate();native_menu_input.stop();input_capture.stop();menu_input.reset();if(host&&host->module_unregister)host->module_unregister(&module_anchor); }
