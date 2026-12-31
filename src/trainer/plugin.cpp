// Project Mandy - original offline trainer plugin. No renderer or game assets are bundled.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "trainer_model.hpp"
#include "outfit_presets.hpp"
#include "sandbox_native.hpp"
#include "sandbox_observation.hpp"
#include "gameplay_controls_hud.hpp"
#include "sandbox_test_target.hpp"
#include "super_jump.hpp"
#include "power_session.hpp"
#include "powers_kit.hpp"
#include "protected_story_actors.hpp"
#include "air_dash.hpp"
#include "neo_flight.hpp"
#include "diagnostic_action_lease.hpp"
#include "air_steering.hpp"
#include "vehicle_hop.hpp"
#include "player_transform.hpp"
#include "animal_loadout.hpp"
#include "animal_attack.hpp"
#include "animal_combat.hpp"
#include "native_control_hints.hpp"
#include "native_prompt_readback.hpp"
#include "keyboard_bindings.hpp"
#include "native_prompt_context.hpp"
#include "reticle_travel.hpp"
#include "lightning.hpp"
#include "camera_aim.hpp"
#include "reticle_vehicle_entry.hpp"
#include "nearby_doors.hpp"
#include "body_shape_native.hpp"
#include "force_blast_native.hpp"
#include "force_slam.hpp"
#include "power_crime.hpp"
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
#include "bed_observation.hpp"
#include "live_game_test.hpp"
#include "feature_job_gate.hpp"
#include "menu_presentation.hpp"
#include "composition_port.hpp"
#include "composition_assets.hpp"
#include "wardrobe_source_preflight.hpp"
#include "mandy_composition.hpp"
#include "replacement_composition.hpp"
#include "replacement_source_reacquisition.hpp"
#include "composition_session.hpp"
#include "clothing_leaf_port.hpp"
#include "feature_qualification.hpp"
#include "police_response.hpp"
#include "heat_transfer.hpp"
#include "responder_role.hpp"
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
bool host_settings_open();
DWORD focused_process();
std::atomic<bool> runtime_settings{},runtime_in_vehicle{};
std::atomic<std::uint64_t> drive_until{};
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
LiveGameTest live_game;
std::uint64_t live_story_program{};
BedInput bed_input;
std::atomic<bool> trainer_input_ready{};
bool launch_catalog_required{},launch_catalog_install_attempted{},launch_catalog_install_failed{},launch_catalog_release_refused{};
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
std::unique_ptr<NativeNeoFlightPort> neo_flight_port;std::unique_ptr<NeoFlightController> neo_flight;std::uint64_t neo_flight_notes{};
std::unique_ptr<LandingProtection> landing_protection;std::uint64_t landing_boosts{},landing_dashes{},landing_flights{},landing_due{},flight_started{};float flight_peak{};bool landing_assisted{};FlightGesture flight_gesture;
OwnedPowerToggle powers_dash_owner,powers_jump_owner;
HumanJumpSupport powers_human_jump;
HeldPowerHandoff held_power_handoff;bool held_power_requires_equipped{};
std::optional<PowerIdentity> power_identity_snapshot;
std::unique_ptr<StoryPowerProtection> story_power_protection;
std::unique_ptr<NativeVehicleHopPort> vehicle_hop_port;std::unique_ptr<VehicleHopController> vehicle_hop_controller;
std::unique_ptr<NativePlayerRecreationPort> player_transform_port;std::unique_ptr<PlayerTransformController> player_transform_controller;
std::unique_ptr<BodyShape> body_shape;
std::unique_ptr<NativeAnimalLoadout> animal_loadout;
std::unique_ptr<AnimalAttack> animal_attack;
std::unique_ptr<AnimalCombat> animal_combat;
AnimalCombatStatus animal_combat_archived;
bool animal_combat_intent{};std::uint64_t animal_combat_intent_until{},animal_combat_intent_after{},animal_combat_intent_model{};
Entity animal_combat_intent_actor{};
std::optional<SandboxSubject> animal_combat_spawned_target;std::uint64_t animal_combat_spawned_correlation{};
std::uint32_t animal_input_probe{};std::uint64_t animal_input_probe_after{},animal_input_probe_model{};Entity animal_input_probe_actor{};std::string animal_input_probe_result{"No native input probe requested"};
std::uint64_t animal_native_attack_presses{};
std::unique_ptr<NativeGameplayPrompts> native_gameplay_prompts;
std::optional<ScriptResourceOwnerObservation> native_hints_script_owner;
std::uint64_t native_hints_due{};bool native_hints_requested{};std::string native_hints_reason{"Hints inactive"};
std::vector<NativeGameplayPromptSpec> native_hint_bindings;
HintProfile hint_profile=default_hint_profile();HintFlagFilter hint_flags;HintSelection hint_selection,hint_applied;std::uint64_t hint_changed_at{};std::uint32_t hint_structural{};
std::filesystem::path hint_profile_path;std::filesystem::file_time_type hint_profile_time{};std::uint64_t hint_profile_due{},hint_live_due{};
std::string hint_profile_status{"Built-in hint table"},hint_live_text;std::vector<std::uint32_t> hint_refused_controls;std::uint32_t hint_raw_flags{};bool hint_surface{},hint_flight{};std::uint64_t hint_still_since{};
std::vector<std::string> hint_states,hint_codes;
std::unique_ptr<NativePromptReadback> native_prompt_readback;std::map<std::uint32_t,NativePromptPresentation> hint_presentation;
KeyboardBindings keyboard_bindings{KeyboardBindings::defaults()};
std::string keyboard_rebind_row;
// The window thread supplies one key. Only the script thread edits bindings or the trainer.
std::atomic<bool> waiting_for_rebind{},keyboard_rebind_block{};
std::atomic<std::uint32_t> rebind_key{};
std::unique_ptr<AnimalIntimidation> animal_intimidation;
std::unique_ptr<AnimalAttackTarget> animal_attack_target;
std::unique_ptr<ReticleTravel> reticle_travel;
std::unique_ptr<LightningStrike> lightning;
bool lightning_requires_powers{};
std::unique_ptr<CameraAimController> diagnostic_camera_aim;
std::unique_ptr<CameraWakeController> diagnostic_camera_wake;
Vec3 diagnostic_camera_target{};
std::uint64_t reticle_focus_process{};
std::unique_ptr<ReticleVehicleEntry> reticle_vehicle_entry;
Entity reticle_vehicle_target{};std::uint64_t reticle_vehicle_generation{};std::uint64_t reticle_travel_resume_at{};bool reticle_requires_powers{};
AnimalAttackInput animal_key_input;std::array<AnimalAttackChord,4> animal_pad_inputs;
std::mutex animal_pad_mutex;std::atomic<bool> animal_attack_available{},animal_hud_available{},animal_pad_attack{};
bool animal_attack_requested{};std::uint64_t animal_attack_resume_at{},animal_availability_due{};
Entity animal_charge_actor{};std::uint64_t animal_charge_model{},animal_charge_process{};
bool animal_reaction_observing{};std::uint64_t animal_reaction_deadline{};std::string animal_reaction_notice{"No nearby reaction observation requested"};
std::unique_ptr<NearbyDoors> nearby_doors;
std::unique_ptr<PowerContact> power_contact;
std::unique_ptr<PowerCrime> power_crime;
std::uint64_t power_pulse_sequence{},force_blast_pulse{},force_slam_pulse{};
std::uint64_t next_power_pulse(){return power_pulse_sequence==UINT64_MAX?0:++power_pulse_sequence;}
AnimalLoadoutStatus animal_loadout_archived;
std::set<std::pair<std::uint64_t,std::uint64_t>> animal_loadout_attempted;
Entity animal_loadout_queued_actor{};std::uint64_t animal_loadout_queued_model{},animal_loadout_queued_correlation{},animal_loadout_resume_at{},animal_loadout_seen_transform{};
bool animal_loadout_queued{};std::string animal_loadout_notice{"No compatible loadout requested"};

std::uint64_t vehicle_hop_resume_at{},player_transform_resume_at{},force_blast_resume_at{},sandbox_resume_at{};
DiagnosticActionLease diagnostic_action_lease;
mandy::PoliceObservation police_observation;
mandy::PoliceResponse police_response;
std::unique_ptr<mandy::HeatTransfer> heat_transfer;
std::unique_ptr<mandy::HeatAim> heat_aim;
std::atomic<std::uint64_t> heat_menu_opened{};
bool diagnostic_hold_dispatch{};
bool physical_power_dispatch{},held_power_physical_dispatch{};ReticleChainIntent reticle_chain_intent;
struct PhysicalPowerDispatchScope {
    bool before;explicit PhysicalPowerDispatchScope(bool ready):before(physical_power_dispatch){physical_power_dispatch=ready;}
    ~PhysicalPowerDispatchScope(){physical_power_dispatch=before;}
};
std::uint64_t current_power_dispatch_delay(std::uint64_t now);
std::unique_ptr<NativeForceBlastPort> force_blast_port;std::unique_ptr<ForceBlastController> force_blast_controller;
std::unique_ptr<ForceSlamController> force_slam_controller;
bool force_slam_requires_equipped{};std::uint64_t force_slam_resume_at{};
bool area_power_active(){return (force_blast_controller&&force_blast_controller->active())||(force_slam_controller&&force_slam_controller->active());}
bool force_blast_requires_equipped{};
SandboxKeyboard sandbox_keyboard;SandboxHotkeys sandbox_hotkeys;std::atomic<bool> sandbox_hotkeys_enabled{};
void apply_keyboard_bindings(){sandbox_hotkeys.set_keyboard_bindings(keyboard_bindings);}
bool save_keyboard_bindings(){return !home.empty()&&keyboard_bindings.save(home/L"keyboard-bindings.txt");}SandboxQualification sandbox_qualification_cache;SpawnHostQualification spawn_qualification_cache;
std::optional<ActionResult> release_held_before_power(unsigned command,std::uint64_t now){
    if(!sandbox_controller||sandbox_controller->mode()!=SandboxController::Mode::Telekinesis)return {};
    if(held_power_handoff.pending())return ActionResult{false,held_power_handoff.status()};
    const auto actor=sandbox_port?sandbox_port->current():std::nullopt;
    if(!actor||!held_power_handoff.begin(command,{actor->entity,actor->model,actor->process,true},now))return ActionResult{false,"Held-target handoff unavailable; no power submitted"};
    held_power_requires_equipped=sandbox_hotkeys.armed();held_power_physical_dispatch=physical_power_dispatch;sandbox_controller->stop(now,"Release held target before next power");trainer->show(false);
    return ActionResult{true,held_power_handoff.status()+"; no follow-up action submitted yet"};
}
// Gameplay-thread target qualification is published as a tiny HUD snapshot.
// The renderer never queries collision, entities or mutable probe state.
std::atomic<unsigned> sandbox_target_preview{};
std::atomic<ReticleSurface> sandbox_surface_preview{};
std::atomic<std::uint64_t> sandbox_target_preview_until{};
std::atomic<std::uint64_t> sandbox_pad_deadline{};std::atomic<bool> sandbox_last_pad{};
std::string sandbox_notice;std::uint64_t sandbox_notice_until{};
PowerSession power_session;
std::unique_ptr<HostSpawnAdapter> sandbox_spawn_adapter;std::unique_ptr<SpawnController> sandbox_spawner;
std::set<std::pair<std::uint64_t,std::uint64_t>> sandbox_owned_entities;
std::atomic<bool> sandbox_input_capture{};std::uint64_t sandbox_process_token{},sandbox_spawn_sequence{};
std::unique_ptr<OutfitPreview> preview;
ReplacementProfile selected_replacement=default_mandy_profile();
bool replacement_redirect{},replacement_startup_pending{},replacement_startup_redirect{},replacement_startup_dispatch{},replacement_startup_watch{},replacement_startup_retried{};
std::uint64_t replacement_startup_until{},replacement_startup_poll{},replacement_startup_stable{};
enum class PowerCarry {None,Climb,Landing};PowerCarry power_carry{};std::uint64_t power_carry_held_at{},power_carry_until{};
bool keep_selected_look{}; // Requested policy, distinct from qualified native readback.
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
struct HairRoom {
    std::unique_ptr<ClothingLeafController> leaf;
    std::shared_ptr<CompositionCatalogueAssets> source;
    bool preparing_undo{};
    std::uint64_t undo_started{};
    studio::Highlight focus;
    std::optional<CompositionSubject> before,last;
    std::optional<HairChoice> original,pending,keep;
    std::uint64_t epoch{},started{},keep_until{};
    bool restoring{},cancelled{};
    bool busy()const{return preparing_undo||(source&&source->held())||
        (leaf&&(leaf->active()||leaf->held()||leaf->recovery_pending()));}
    void forget(){before.reset();last.reset();original.reset();pending.reset();keep.reset();restoring=cancelled=false;}
} hair_room;
ClothingLeafFunctions leaf_api;bool wardrobe_leaf_job{};std::optional<CompositionSubject> leaf_before;
std::shared_ptr<CompositionCatalogueAssets> composition_assets,outgoing_composition_assets,retained_assets;
std::map<std::uint64_t,ReplacementProfile> verified_providers;
std::unique_ptr<ReplacementSourceReacquisition> replacement_reacquisition;
std::vector<CompositionPart> replacement_verified_source_parts;
ReplacementDetails replacement_details;
std::optional<CompositionRow> confirmed_salon_hair;
std::optional<CompositionSubject> replacement_details_owner;
const ReplacementDetails* outgoing_details(const CompositionSubject& current){
    return replacement_details_owner&&same_subject(current,*replacement_details_owner)?&replacement_details:nullptr;
}
bool mandy_outgoing_wait{};
std::vector<CompositionPart> replacement_source_parts;
std::optional<ReplacementProfile> pending_replacement_profile;
std::optional<CompositionSubject> automatic_face_source;
bool mandy_clothes_job{},mandy_clothes_verified{},mandy_preflight_active{},mandy_preflight_cancel{};std::optional<CompositionSubject> mandy_preflight_before;std::string mandy_clothes_message{"Mandy-with-clothes candidate not started"};
CompositionSession composition_session;std::optional<CompositionPlan> wardrobe_plan;
std::unique_ptr<ReplyOutbox> reply_outbox;std::array<bool,4> deferred_commit_logged{};bool request_claim_logged{};
FeatureQualification feature_qualification;std::string feature_receipt_text,feature_catalogue_text,feature_job_id,feature_job_action;bool feature_job_pending{};
std::uint32_t qualified_power_bindings(){
    const auto& q=feature_qualification;std::uint32_t mask=power_binding_bit(PowerBindingId::Unequip)|power_binding_bit(PowerBindingId::Jump);
    const bool target=q.native_profile_verified&&q.sandbox_camera_ray_verified&&q.sandbox_rendered_view_verified&&q.sandbox_physics_targets_verified;
    if(target)for(const auto id:{PowerBindingId::GrabDrop,PowerBindingId::ThrowPush,PowerBindingId::Pull,PowerBindingId::Near,PowerBindingId::Far})mask|=power_binding_bit(id);
    if(q.native_profile_verified&&q.physics_impulse_verified&&q.sandbox_world_targets_verified&&q.sandbox_physics_targets_verified){mask|=power_binding_bit(PowerBindingId::Push)|power_binding_bit(PowerBindingId::Slam);if(!sandbox_controller||sandbox_controller->mode()!=SandboxController::Mode::Telekinesis)mask|=power_binding_bit(PowerBindingId::ThrowPush);}
    if(q.native_profile_verified&&q.navigation_profile_verified&&q.sandbox_camera_ray_verified&&q.sandbox_rendered_view_verified)mask|=power_binding_bit(PowerBindingId::Teleport);
    if(q.native_profile_verified&&q.sandbox_camera_ray_verified&&q.lightning_verified)mask|=power_binding_bit(PowerBindingId::Lightning);
    if(air_dash_controller&&air_dash_controller->enabled()&&q.native_profile_verified&&q.super_jump_verified&&q.sandbox_rendered_view_verified)mask|=power_binding_bit(PowerBindingId::Dash);
    return mask;
}
json::Value camera_aim_status(){
    if(!diagnostic_camera_aim)return json::Value::Object{{"qualified",false},{"pending",false},{"message","Unavailable"}};
    const auto& r=diagnostic_camera_aim->result();
    return json::Value::Object{{"qualified",feature_qualification.camera_aim_verified},{"pending",r.pending},{"submitted",r.submitted},{"verified",r.verified},
        {"alignment_dot",r.alignment_dot},{"agreeing_samples",static_cast<double>(r.agreeing_samples)},{"message",r.message},
        {"observed_before",r.observed_before},{"observed_after",r.observed_after},{"gameplay_before",r.gameplay_before},{"gameplay_after",r.gameplay_after},{"idle_before",r.idle_before},{"idle_after",r.idle_after},
        {"origin_before",json::Value::Array{r.origin_before.x,r.origin_before.y,r.origin_before.z}},{"origin_after",json::Value::Array{r.origin_after.x,r.origin_after.y,r.origin_after.z}},
        {"rotation_before",json::Value::Array{r.rotation_before.x,r.rotation_before.y,r.rotation_before.z}},{"rotation_after",json::Value::Array{r.rotation_after.x,r.rotation_after.y,r.rotation_after.z}},
        {"relative_yaw_before",r.relative_yaw_before},{"relative_yaw_after",r.relative_yaw_after},{"relative_pitch_before",r.relative_pitch_before},{"relative_pitch_after",r.relative_pitch_after},
        {"wanted_yaw",r.wanted_yaw},{"wanted_pitch",r.wanted_pitch},{"requested_yaw",r.requested_yaw},{"requested_pitch",r.requested_pitch},{"call_status",static_cast<int>(r.call_status)}};
}
json::Value camera_wake_status(){
    if(!diagnostic_camera_wake)return json::Value::Object{{"pending",false},{"message","Unavailable"}};
    const auto& r=diagnostic_camera_wake->result();
    return json::Value::Object{{"pending",r.pending},{"submitted",r.submitted},{"release_attempted",r.release_attempted},
        {"cleanup_verified",r.cleanup_verified},{"input_observed",r.input_observed},{"exit_verified",r.exit_verified},{"unknown",r.unknown},
        {"pulse_status",static_cast<int>(r.pulse_status)},{"release_status",static_cast<int>(r.release_status)},
        {"gameplay_before",r.gameplay_before},{"gameplay_after",r.gameplay_after},{"idle_before",r.idle_before},{"idle_after",r.idle_after},{"control_before",r.control_before},{"control_after",r.control_after},
        {"agreeing_samples",static_cast<double>(r.agreeing_samples)},
        {"position_before",json::Value::Array{r.position_before.x,r.position_before.y,r.position_before.z}},
        {"position_after",json::Value::Array{r.position_after.x,r.position_after.y,r.position_after.z}},{"message",r.message}};
}
bool lightning_qualified(){
    const auto& q=feature_qualification;
    return q.native_profile_verified&&q.sandbox_camera_ray_verified&&q.lightning_verified;
}
json::Value lightning_status(){
    if(!lightning)return json::Value::Object{{"qualified",false},{"pending",false},{"message","Unavailable"}};
    const auto& ray=lightning->snapshot();
    return json::Value::Object{{"qualified",lightning_qualified()},{"pending",lightning->active()},
        {"submitted",lightning->submitted()},{"message",lightning->message()},{"hit",ray.hit==1},
        {"hit_metres",ray.hit_distance_available?ray.hit_distance_metres:0.f},
        {"ray_metres",ray.query_distance_metres},
        {"entity",std::to_string(ray.entity.lo)+":"+std::to_string(ray.entity.hi)},
        {"point",ray.guarded&&ray.status==2&&ray.hit==1&&std::isfinite(ray.point.x)&&std::isfinite(ray.point.y)&&std::isfinite(ray.point.z)
            ?json::Value(json::Value::Array{ray.point.x,ray.point.y,ray.point.z}):json::Value{}},
        {"rejection",ray.rejection},{"visual_verified",false}};
}
json::Value reticle_debug_status(){
    if(!reticle_travel)return json::Value::Object{{"query_active",false},{"message","Unavailable"}};
    const auto& p=reticle_travel->probe_snapshot();
    const auto vector=[](Vec3 v)->json::Value{return json::Value::Array{v.x,v.y,v.z};};
    return json::Value::Object{{"query_active",reticle_travel->active()},{"submitted",reticle_travel->submitted()},
        {"focus_owned",reticle_travel->focus_owned()},{"phase",reticle_travel->phase()},{"preparation_stage",static_cast<double>(reticle_travel->preparation_stage())},
        {"origin",vector(p.origin)},{"endpoint",vector(p.endpoint)},{"hit_point",vector(p.point)},{"hit_normal",vector(p.normal)},
        {"query_distance_metres",p.query_distance_metres},{"hit_distance_metres",p.hit_distance_metres},{"hit_distance_available",p.hit_distance_available},
        {"query_status",static_cast<double>(p.status)},{"query_hit",static_cast<double>(p.hit)},{"rejection",p.rejection},{"message",reticle_travel->message()}};
}
json::Value powers_kit_status(){
    const bool requested=sandbox_hotkeys.armed();
    const bool input_ready=sandbox_hotkeys_enabled.load();
    const bool effective=requested&&input_ready&&!held_power_handoff.pending();
    const auto mask=qualified_power_bindings();json::Value::Array bindings;
    const bool held=sandbox_controller&&sandbox_controller->mode()==SandboxController::Mode::Telekinesis;
    for(const auto& b:power_bindings){
        const bool qualified=(mask&power_binding_bit(b.id))!=0,context=power_context_ready(b.id,held);
        const bool ready=power_input_ready(b.id,held,requested,input_ready,qualified,held_power_handoff.pending());
        const std::string reason=!requested?"Equip powers with F2":!input_ready?"Gameplay input is not owned; close menus and focus the game":held_power_handoff.pending()?"Waiting for owned target cleanup":!qualified?"Native qualification unavailable":!context?"Hold a target first":"Input ready; target and movement checks still apply";
        bindings.emplace_back(json::Value::Object{{"id",static_cast<int>(b.id)},{"label",std::string(power_control_name(b.id,held))},{"controller_chord",std::string(power_pad_chord(b.id))},{"legacy_keyboard_alias",b.id==PowerBindingId::Lightning?keyboard_bindings.caption("sandbox.key.lightning"):std::string(power_keyboard_alias(b.id))},{"pad_buttons",static_cast<double>(b.buttons)},{"legacy_key",static_cast<double>(b.id==PowerBindingId::Lightning?keyboard_bindings.get(KeyboardAction::Lightning):b.key)},{"native_action_name",std::string(b.native)},{"additional_action_name",std::string(b.extra)},{"native_action",static_cast<double>(static_cast<std::uint32_t>(engine_hash(b.native)))},{"additional_action",b.extra.empty()?0.0:static_cast<double>(static_cast<std::uint32_t>(engine_hash(b.extra)))},{"qualified",qualified},{"context_ready",context},{"input_ready",ready},{"reason",reason}});
    }
    return json::Value::Object{{"requested",requested},{"input_ready",input_ready},{"effective",json::Value::Object{{"grab",effective&&(mask&power_binding_bit(PowerBindingId::GrabDrop))!=0},{"push",effective&&(mask&power_binding_bit(PowerBindingId::Push))!=0},{"slam",effective&&(mask&power_binding_bit(PowerBindingId::Slam))!=0},{"lightning",effective&&(mask&power_binding_bit(PowerBindingId::Lightning))!=0},{"teleport",effective&&(mask&power_binding_bit(PowerBindingId::Teleport))!=0},{"dash",effective&&(mask&power_binding_bit(PowerBindingId::Dash))!=0&&air_dash_controller&&air_dash_controller->enabled()},{"super_jump",effective&&super_jump_controller&&super_jump_controller->enabled()&&powers_human_jump.supported()},{"native_jump",effective&&(mask&power_binding_bit(PowerBindingId::Jump))!=0}}},{"jump_owned",powers_jump_owner.owned()},{"dash_owned",powers_dash_owner.owned()},{"held_handoff_pending",held_power_handoff.pending()},{"status",held_power_handoff.pending()?held_power_handoff.status():requested?std::string("Powers requested; per-feature qualification and actual input ownership apply"):std::string("Powers holstered")},{"bindings",std::move(bindings)}};
}
std::optional<CompositionSubject> armor_identity_before;
std::optional<CompositionSubject> armor_profile_identity_before;
AppearanceWatch appearance_watch;
std::unique_ptr<SceneActorCensus> scene_census;bool scene_census_callback{},scene_census_enabled{};std::uint64_t scene_census_due{};
std::unique_ptr<AppearancePersistence> persistence;AppearanceContextObservation persistence_context;std::uint64_t persistence_context_due{};
std::uint64_t user_intent_epoch{},preview_intent_epoch{},keep_intent_epoch{},wardrobe_intent_epoch{},body_intent_epoch{},armor_intent_epoch{};
bool record_appearance_intent(std::uint64_t epoch,bool enable,const CompositionSubject* verified_hair=nullptr);
json::Value status();
json::Value control_hints_status();
struct DeferredTravel {CompositionSubject subject;Vec3 target;bool ground{};int lower_mode{};};std::optional<DeferredTravel> deferred_travel;std::string deferred_travel_message;
bool explicit_appearance_action(const std::string& id){return id.rfind("outfit.wear.",0)==0||id=="replacement.choose.lucia"||id=="replacement.preserve.vicki"||id=="replacement.vicki"||id=="mandy.apply"||id=="mandy.skin"||id=="mandy.skinrestore"||id=="mandy.skinjason"||id=="mandy.preset"||id=="mandy.restore"||id=="mandy.preview"||id=="mandy.keepclothes"||id=="mandy.bodyon"||id=="mandy.bodyoff"||id=="mandy.identity"||id=="wardrobe.preview"||id=="wardrobe.apply"||id=="wardrobe.clear"||id=="wardrobe.reset"||id=="wardrobe.restore"||id=="armor.apply"||id=="armor.equip";}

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
ActionResult start_preset_outfit(std::string_view id);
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
// Only for a matched local responder. Never change page protections or
// clobber a concurrent update to any other profile flag.
bool toggle_law_bit(std::uint64_t address,std::uint32_t expected){
    auto* word=reinterpret_cast<volatile LONG*>(address);
    MEMORY_BASIC_INFORMATION page{};
    if((address&3)||VirtualQuery(reinterpret_cast<void*>(address),&page,sizeof(page))!=sizeof(page)||
       page.State!=MEM_COMMIT||page.Protect!=PAGE_READWRITE)return false;
    __try{
        return static_cast<std::uint32_t>(InterlockedCompareExchange(word,
            static_cast<LONG>(expected^1u),static_cast<LONG>(expected)))==expected;
    }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
bool story_read(std::uint64_t address,void* out,std::size_t size){SIZE_T count{};return address>=0x10000&&size&&ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<const void*>(address),out,size,&count)!=0&&count==size;}
// Isolated SEH frame: no objects with destructors may live here.
bool story_exchange(std::uint64_t address,const void* expected,const void* desired,std::size_t size){
    if(address<0x10000||!size||size>16)return false;
    __try{if(std::memcmp(reinterpret_cast<const void*>(address),expected,size)!=0)return false;std::memcpy(reinterpret_cast<void*>(address),desired,size);return std::memcmp(reinterpret_cast<const void*>(address),desired,size)==0;}
    __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
bool story_writable(std::uint64_t address,std::size_t size){
    if(address<0x10000||!size||address>UINT64_MAX-size)return false;
    for(std::uint64_t at=address;at<address+size;){
        MEMORY_BASIC_INFORMATION page{};if(!VirtualQuery(reinterpret_cast<const void*>(at),&page,sizeof(page)))return false;
        if(page.State!=MEM_COMMIT||(page.Type!=MEM_PRIVATE&&page.Type!=MEM_MAPPED)||(page.Protect!=PAGE_READWRITE&&page.Protect!=PAGE_WRITECOPY))return false;
        const auto next=reinterpret_cast<std::uint64_t>(page.BaseAddress)+page.RegionSize;if(next<=at)return false;at=next;
    }
    return true;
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
    const auto receipt=read_feature_receipt(home/L"feature_qualification.json");if(receipt==feature_receipt_text)return;feature_receipt_text=receipt;feature_qualification={};trainer->update_control_qualification(false,false);
    trainer->update_clock_qualification(false);
    trainer->update_weather_type_qualification(false,false);trainer->update_classic_qualification({});trainer->update_story_qualification({});trainer->update_cheat_capabilities({});
    trainer->live_money().qualify({});trainer->live_heat().qualify(false);
    if(!host||!host->game_build)return;const auto parsed=feature_process_receipt(receipt,GetCurrentProcessId(),process_creation_token(),host->game_build());if(!parsed.valid){log("Feature process qualification absent/refused; no thunk prepared");return;}
    feature_qualification=parsed.features;
    live_story_program=parsed.program;
    trainer->configure_story_switch([](std::uint32_t destination)->ActionResult{
        if(!feature_qualification.native_profile_verified||!feature_qualification.player_observation_verified||
           !feature_qualification.player_recreation_verified||!native||!host||!host->game_build||host->game_build()!=1794606036u||
           !host->is_blocked||host->is_blocked())return {false,"Waiting for story gameplay"};
        const auto module=GetModuleHandleW(L"ProjectMandyHost.dll");
        const auto capable=module?reinterpret_cast<PlayerHandoffScheduleCapability>(GetProcAddress(module,"pm_player_handoff_schedule_capability")):nullptr;
        const auto submit=module?reinterpret_cast<PlayerHandoffScheduleSubmit>(GetProcAddress(module,"pm_player_handoff_schedule")):nullptr;
        if(!capable||!submit||capable()!=1)return {false,"Player handoff is unavailable"};
        try{
            const auto request=BedObservation(*native).handoff(destination,process_creation_token(),next_player_handoff_correlation(GetTickCount64()));
            bool seated=false;
            try{seated=BedObservation(*native).at_bed(request.expected_actor);}catch(...){}
            PlayerHandoffScheduleReceipt receipt{};
            if(!submit(&request,&receipt)||receipt.process_token!=request.process_token||receipt.correlation!=request.correlation||
               receipt.state==PlayerHandoffScheduleState::Refused)return {false,"The game declined the story handoff"};
            bed_input.submitted(request,seated,GetTickCount64());
            log(seated?"Bed handoff scheduled. Checking movement after transfer":"Story handoff scheduled without changing the outgoing task");
            return {true,"Switching characters"};
        }catch(const std::exception& e){return {false,e.what()};}
    });
    trainer->update_clock_qualification(parsed.features.native_profile_verified&&parsed.features.runtime_clock_verified);
    trainer->update_control_qualification(parsed.features.player_damage_verified,parsed.features.weather_verified);trainer->update_weather_type_qualification(parsed.features.weather_type_verified,parsed.features.weather_freeze_verified);feature_qualification.item_wrapper_verified=false;feature_qualification.vehicle_wrapper_verified=false;
    {const auto& f=parsed.features;const bool p=f.native_profile_verified;trainer->update_classic_qualification({p&&f.classic_body_verified,p&&f.classic_ignore_verified,p&&f.classic_wanted_verified,p&&f.classic_vehicle_verified,p&&f.classic_fuel_verified,p&&f.classic_nokey_verified,p&&f.classic_world_verified,p&&f.classic_clear_verified,p&&f.classic_precip_verified});}
    trainer->configure_story_memory({parsed.features.title_base,story_read,story_exchange,story_writable});trainer->update_story_qualification({parsed.features.criminal_profile_verified,parsed.features.relationship_verified,parsed.features.training_levels_verified});
    trainer->configure_mission_scripts(read_file(home/L"mission-scripts.private.txt"),[]{
        return feature_qualification.native_profile_verified&&host&&host->is_blocked&&!host->is_blocked()
            &&!host_settings_open()&&focused_process()==GetCurrentProcessId();
    });
    trainer->update_vehicle_mods_qualification({parsed.features.native_profile_verified&&parsed.features.vehicle_mods_verified,parsed.features.native_profile_verified&&parsed.features.vehicle_presets_verified,parsed.features.native_profile_verified&&parsed.features.vehicle_nitrous_verified});
    trainer->update_cheat_capabilities({parsed.features.native_profile_verified&&parsed.features.no_reload_verified,parsed.features.native_profile_verified&&parsed.features.stamina_verified,parsed.features.native_profile_verified&&parsed.features.weapon_ammo_verified&&parsed.features.weapon_selection_verified});
    wchar_t value[4]{};const bool vehicle=GetEnvironmentVariableW(L"SHVI_EXPERIMENTAL_VEHICLE",value,4)==1&&value[0]==L'1';
    value[0]=0;const bool experimental=GetEnvironmentVariableW(L"PROJECT_MANDY_EXPERIMENTAL",value,4)==1&&value[0]==L'1';
    trainer->live_money().qualify({experimental&&parsed.features.wallet_verified,experimental&&parsed.features.wallet_pay_verified,experimental&&parsed.features.wallet_bank_verified});trainer->live_heat().qualify(experimental&&parsed.features.heat_records_verified);
    if(parsed.features.item_wrapper_verified&&experimental){auto module=GetModuleHandleW(L"ProjectMandyHost.dll");using Capability=std::uint32_t(*)();using Prepare=std::uint32_t(*)(std::uint64_t);auto capability=module?reinterpret_cast<Capability>(GetProcAddress(module,"pm_item_thunk_capability")):nullptr;auto prepare=module?reinterpret_cast<Prepare>(GetProcAddress(module,"pm_item_thunk_prepare")):nullptr;
        if(capability&&prepare&&capability()==1){feature_qualification.item_wrapper_offset=prepare(parsed.program);feature_qualification.item_wrapper_verified=feature_qualification.item_wrapper_offset!=0;}
    }
    if(parsed.features.vehicle_wrapper_verified&&vehicle&&experimental){auto module=GetModuleHandleW(L"ProjectMandyHost.dll");using Capability=std::uint32_t(*)();using Prepare=std::uint32_t(*)(std::uint64_t);auto capability=module?reinterpret_cast<Capability>(GetProcAddress(module,"pm_vehicle_thunk_capability")):nullptr;auto prepare=module?reinterpret_cast<Prepare>(GetProcAddress(module,"pm_vehicle_thunk_prepare")):nullptr;
        if(capability&&prepare&&capability()==1){feature_qualification.vehicle_wrapper_offset=prepare(parsed.program);feature_qualification.vehicle_wrapper_verified=feature_qualification.vehicle_wrapper_offset!=0;}}
    feature_qualification.player_handoff_vm_verified=false;
    feature_qualification.player_handoff_vm_offset=0;feature_qualification.player_handoff_vm_program=0;
    if(parsed.features.player_handoff_vm_verified&&experimental&&host_script_call_available(host)){
        const auto module=GetModuleHandleW(L"ProjectMandyHost.dll");using Capability=std::uint32_t(*)();using Prepare=std::uint32_t(*)(std::uint64_t);
        const auto capability=module?reinterpret_cast<Capability>(GetProcAddress(module,"pm_player_handoff_thunk_capability")):nullptr;
        const auto prepare=module?reinterpret_cast<Prepare>(GetProcAddress(module,"pm_player_handoff_thunk_prepare")):nullptr;
        if(capability&&prepare&&capability()==1){const auto offset=prepare(parsed.program);
            if(offset){feature_qualification.player_handoff_vm_offset=offset;feature_qualification.player_handoff_vm_program=parsed.program;feature_qualification.player_handoff_vm_verified=true;}}
    }
    log("Heat transfer verified reads="+std::to_string(feature_qualification.heat_transfer_reads_verified)+
        " responder_group="+std::to_string(feature_qualification.responder_group_verified)+
        " report="+std::to_string(feature_qualification.incident_report_verified)+
        " world="+std::to_string(feature_qualification.sandbox_world_targets_verified)+
        " human="+std::to_string(feature_qualification.reticle_vehicle_entry_verified)+
        " wanted="+std::to_string(feature_qualification.power_crime_verified)+
        " ray="+std::to_string(feature_qualification.sandbox_camera_ray_verified&&feature_qualification.sandbox_rendered_view_verified));
    log("Feature profile loaded; item_adapter="+std::to_string(feature_qualification.item_wrapper_verified)+" offset="+std::to_string(feature_qualification.item_wrapper_offset)+" vehicle="+std::to_string(feature_qualification.vehicle_wrapper_verified));
}
// Live money and heat run in ProjectMandyHost.dll, which signature-checks and
// SEH-guards every game call; the trainer only reaches its exports.
template<class T> T live_host_export(const char* name){const auto module=GetModuleHandleW(L"ProjectMandyHost.dll");return module?reinterpret_cast<T>(GetProcAddress(module,name)):nullptr;}
void configure_live_money_heat(){
    constexpr int unsupported=static_cast<int>(WalletResult::Unsupported);
    LiveMoneyPort money;
    money.capability=[]{const auto fn=live_host_export<std::uint32_t(*)()>("pm_wallet_capability");return fn?fn():0u;};
    money.balances=[](WalletBalances& out){const auto fn=live_host_export<int(*)(std::int64_t*)>("pm_wallet_balances");if(!fn)return unsupported;std::int64_t v[4]{};const int r=fn(v);out={v[0],v[1],v[2],v[3]};return r;};
    money.cash=[](bool absolute,std::int64_t value,std::int64_t& before,std::int64_t& after){const auto fn=live_host_export<int(*)(std::uint32_t,std::int64_t,std::int64_t*,std::int64_t*)>("pm_wallet_cash");return fn?fn(absolute?1u:0u,value,&before,&after):unsupported;};
    money.pay_cash=[](std::int64_t amount,std::int64_t& before,std::int64_t& paid){const auto fn=live_host_export<int(*)(std::int64_t,std::int64_t*,std::int64_t*)>("pm_wallet_pay_cash");return fn?fn(amount,&before,&paid):unsupported;};
    money.pay_bank=[](std::int64_t amount,std::int64_t& before,std::int64_t& paid){const auto fn=live_host_export<int(*)(std::int64_t,std::int64_t*,std::int64_t*)>("pm_wallet_pay_bank");return fn?fn(amount,&before,&paid):unsupported;};
    // The host resolves the local player's inventory; while playing as another
    // body that would be someone else's wallet.
    money.blocked=[]()->std::string{
        if(!player_transform_port||!native)return {};const auto& original=player_transform_port->original_player();if(!original)return {};
        const auto player=slot_value<Entity>(native->call("PLAYER_PED_ID",{}));
        return player.lo==original->actor.lo&&player.hi==original->actor.hi?std::string{}:std::string("Live money follows your story character; return to your own body first");
    };
    trainer->live_money().configure(std::move(money));
    LiveHeatPort heat;
    heat.capability=[]{const auto fn=live_host_export<std::uint32_t(*)()>("pm_heat_capability");return fn?fn():0u;};
    heat.request=[](HeatOp op,std::uint32_t mask){const auto fn=live_host_export<int(*)(std::uint32_t,std::uint32_t)>("pm_heat_request");return fn?fn(static_cast<std::uint32_t>(op),mask):2;};
    heat.step=[](std::uint64_t budget){if(const auto fn=live_host_export<void(*)(std::uint64_t)>("pm_heat_step"))fn(budget);};
    heat.status=[](HeatStatus& out){const auto fn=live_host_export<std::uint32_t(*)(HeatStatus*,std::uint32_t)>("pm_heat_status");return fn&&fn(&out,sizeof(out))==sizeof(out);};
    trainer->live_heat().configure(std::move(heat));
}
bool feature_work_active(){return trainer->vehicle_control_pending()||trainer->features().active()||trainer->weapon_selection_pending()||trainer->owned_armor().active()||trainer->armor_profile().active();}
void begin_feature_job(const std::string& action,bool activated,bool accepted,bool was_busy){
    if(activated&&accepted&&(action=="sandbox.hold"||action=="sandbox.noclip"||action=="sandbox.free_camera")){const auto now=GetTickCount64();const auto delay=action=="sandbox.hold"?current_power_dispatch_delay(now):250;trainer->show(false);sandbox_resume_at=now+delay;}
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
        return selected_replacement.id=="vicki"&&persistence&&selected&&selected->persona==0xd058819f&&selected->model==model&&
            persistence->matches_selected_core(*selected,hair_room.original&&hair_room.before&&same_subject(*selected,*hair_room.before))?BodySubjectKind::Female:BodySubjectKind::Unsupported;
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
        // Bind the actual actor, including a verified replacement without
        // either legacy marker kit. Recheck before every body phase.
        const auto owned=composition_port->observe_selected();
        if(!persistence||!owned||!same_subject(*current,*owned)||!same_parts(current->parts,owned->parts)||!persistence->wardrobe_identity(*owned))return {};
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
struct PresetOutfitRun {
    const OutfitPreset* preset{};
    std::size_t next{},worn{},refused{};
    bool active{};
    std::vector<std::string> results;
    std::optional<CompositionSubject> subject;
    std::uint64_t epoch{};
    bool provider{},preparing{},draining{},secondary{},captured{},carry{},timed_out{};
};
PresetOutfitRun preset_outfit;
// One actor-bound layer under a completely verified Colossus. This is
// private staging for a switch, never a general reset or a disk baseline.
struct CostumeSwitch {
    std::unique_ptr<OriginalWardrobe> original;
    std::optional<CompositionSubject> worn;
    std::optional<ReplacementProfile> previous;
    const OutfitPreset* preset{};
    bool restoring{},redress{};
} costume_switch;
// The fitting room has one in-flight batch and one replaceable highlight.
// It never submits the focus history or stores native authority on disk.
struct FittingRoom {
    enum class Job { Idle, Preview, Keep, Revert, Outfit, Remove };
    Job job{Job::Idle};
    studio::Highlight focus;
    std::filesystem::path directory;
    std::optional<CompositionSubject> baseline,last,before;
    studio::Outfit wanted;
    std::optional<studio::Piece> selected_piece;
    std::string requested,shown,commit,notice;
    std::uint64_t epoch{};
    studio::PreviewLease lease;
    std::shared_ptr<CompositionCatalogueAssets> assets;
    std::unique_ptr<ReplacementSourceReacquisition> source;
    std::uint32_t slots_for{};
    std::uint64_t worn_due{};
    bool left_dock{};
    unsigned camera_updates{},camera_samples{},idle_samples{};
    std::uint64_t camera_due{};
    bool camera_stopped{};
    bool preparing{},batch{},provider{},failed{},expired{},draining{};
    bool busy()const{return job!=Job::Idle;}
} fitting;

void refresh_slots(std::uint32_t persona);
bool appearance_busy_without_persistence(bool include_npc_session=true) {return hair_room.busy()||fitting.busy()||preset_outfit.active||(retained_assets&&retained_assets->held())||(replacement_reacquisition&&replacement_reacquisition->held())||(wardrobe_provider&&(wardrobe_provider->active()||wardrobe_provider->held()))||(player_jason_wardrobe&&player_jason_wardrobe->blocks_other_actions())||(include_npc_session&&npc_wardrobe&&npc_wardrobe->session())||(clothing_leaf&&(clothing_leaf->active()||clothing_leaf->held()))||mandy_preflight_active||preview->active()||selective->active()||(garments&&garments->active())||(body_detail&&body_detail->active())||(wardrobe_flow&&wardrobe_flow->active())||(composition_controller&&(composition_controller->active()||composition_controller->lease_held()));}
bool appearance_busy(){return (sandbox_controller&&sandbox_controller->active())||appearance_busy_without_persistence()||(persistence&&persistence->held());}
// Telekinesis owns only its target, so the player's movement powers check the
// sandbox mode separately instead of through appearance_busy().
WardrobeWait wardrobe_wait;
bool movement_busy(){return !wardrobe_wait.expired()&&(appearance_busy_without_persistence()||wardrobe_gameplay_pending||(persistence&&persistence->held()));}
bool gameplay_busy(){return (sandbox_controller&&sandbox_controller->active())||movement_busy();}
void sync_appearance_gate(){
    trainer->set_appearance_busy(appearance_busy()||wardrobe_gameplay_pending,wardrobe_wait.expired()&&!(sandbox_controller&&sandbox_controller->active()));
}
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
bool record_appearance_intent(std::uint64_t epoch,bool enable,const CompositionSubject* verified_hair){
    if((selected_replacement.id!="mandy"&&selected_replacement.id!="vicki")||!persistence||!epoch||(!enable&&!persistence->enabled()))return false;
    const auto current=composition_port?composition_port->observe_selected():std::nullopt;
    const bool accepted=current&&persistence->selected(*current,epoch,enable,GetTickCount64(),verified_hair);
    trainer->set_auto_reapply(keep_selected_look);log(std::string("Desired appearance: ")+(accepted?"explicit selection captured; ":"not updated; ")+persistence->message());
    if(accepted){try{write_blob(home/L"appearance_intent.json",json::dump(persistence_status()));}catch(const std::exception& error){log(std::string("Intent metadata write failed; runtime authority retained: ")+error.what());}}
    return accepted;
}
std::optional<ActionResult> user_appearance_request(const std::string& id){
    if((id=="teleport.cancel"||id=="teleport.unfreeze")&&reticle_travel&&reticle_travel->active()){
        reticle_travel->cancel("Reticle query cancelled before travel");
        if(id=="teleport.cancel")return ActionResult{true,reticle_travel->message()};
    }
    // Recovery joins the old transaction; it is not a new appearance intent.
    if(id=="wardrobe.reset"&&wardrobe_gameplay_pending)return {};
    if(id=="teleport.unfreeze"&&deferred_travel){deferred_travel.reset();deferred_travel_message="Queued destination cancelled for player-release recovery";}
    if(id=="teleport.cancel"&&deferred_travel){deferred_travel.reset();deferred_travel_message="Queued travel cancelled; no relocation sent";return ActionResult{true,deferred_travel_message};}
    if(!wardrobe_wait.expired()&&((persistence&&persistence->held())||(wardrobe_provider&&(wardrobe_provider->active()||wardrobe_provider->held())))&&(id=="teleport.waypoint"||id=="teleport.apply"||id=="teleport.applyground"||id=="teleport.restore"||id=="teleport.casino.approach"||id=="teleport.casino.inside"||id=="teleport.casino.roof")){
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
    if(wardrobe_wait.expired()&&explicit_appearance_action(id)&&id!="wardrobe.reset")
        return ActionResult{false,"Clothing timed out. Waiting for safe cleanup before another appearance change"};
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
    if(movement_busy()||trainer->appearance_diagnostic_pending()||trainer->travel().active())return;
    const auto actual=composition_port->observe_selected();
    if(!actual||!same_subject(*actual,deferred_travel->subject)){deferred_travel.reset();deferred_travel_message="Queued travel's actual player changed; destination not applied to another actor";return;}
    const auto request=*deferred_travel;deferred_travel.reset();sync_appearance_gate();
    const auto result=trainer->start_queued_travel(request.target,request.ground,request.lower_mode);deferred_travel_message=result.message;log("Queued travel: "+result.message);
}
ActionResult start_mandy_preserving_clothes(const ReplacementProfile&,const CompositionSubject*);
void advance_persistence(std::uint64_t now){
    if(!persistence)return;
    if(!trainer->toggled("settings.experimental")&&persistence->enabled())persistence->disable();
    trainer->set_auto_reapply(keep_selected_look);
    if(!persistence->due(now))return;
    const auto before=persistence->stage()+persistence->message();
    const bool busy=hair_room.original.has_value()||hair_room.keep.has_value()||
        fitting.baseline.has_value()||appearance_busy_without_persistence()||wardrobe_gameplay_pending||trainer->appearance_diagnostic_pending()||trainer->travel().active()||
        (neo_flight&&neo_flight->flying())||(reticle_travel&&reticle_travel->active())||area_power_active()||
        feature_job_pending||reply_outbox->feature_pending()||queued_appearance_request()||(deferred_travel&&!persistence->held());
    persistence->advance(now,busy,[](const CompositionSubject& before){
        if(!keep_selected_look||selected_replacement.id!="mandy")return false;
        const auto result=start_mandy_preserving_clothes(selected_replacement,&before);
        log("Automatic Mandy repair "+result.message);
        return result.ok;
    },[](Entity actor){
        try{return native&&BedObservation(*native).at_bed(actor);}catch(...){return false;}
    });
    if(scene_census_enabled&&scene_census&&persistence->enabled()&&!busy&&!persistence->held()&&now>=scene_census_due){scene_census_due=now+2000;scene_census_callback=true;
        try{scene_census->poll(now,process_creation_token());}catch(...){log("Passive scene census refused; no actor mutation");}scene_census_callback=false;}
    trainer->set_auto_reapply(keep_selected_look);sync_appearance_gate();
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
    if(action=="jason.npc.exit"){const bool accepted=npc_wardrobe->exit();if(accepted)npc_actor_binding.reset();sync_appearance_gate();return {accepted,npc_wardrobe->message()};}
    if(action=="jason.npc.reset"){const bool accepted=npc_wardrobe->reset(GetTickCount64(),[](){
        if(npc_leaf->recovery_pending()&&!npc_leaf->active()&&!npc_leaf->held())return npc_leaf->recover();
        return npc_recovery->recovery_pending()&&!npc_recovery->active()&&!npc_recovery->lease_held()&&npc_recovery->recover(GetTickCount64());
    });sync_appearance_gate();return {accepted,npc_wardrobe->message()};}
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
    appearance_watch.enable(false);trainer->set_auto_reapply(keep_selected_look);watch_attempt_active=false;sync_appearance_gate();return {accepted,npc_wardrobe->message()};
}
ActionResult start_full_preview(std::uint64_t type,std::uint64_t now,const ReplacementProfile& profile=default_mandy_profile()) {
    if(trainer->appearance_diagnostic_pending())return {false,"Another appearance diagnostic is pending"};
    if(appearance_busy()||preview->lease_held()||selective->lease_held())return {false,"Appearance preparation or unresolved lease is already active"};
    if(!type)return {false,"Live wrapper/Task qualification is required for this exact process"};
    if(body_shape){const auto release=body_shape->prepare_swap();if(!release.ok)return {false,release.message};}
    auto off=appearance_mode(0);if(!off.ok)return off;replacement_redirect=false;mandy_clothes_verified=false;
    trainer->set_number("mandy.mode",0);
    const bool okay=preview->begin_target(profile,type,now,false);if(okay){preview_intent_epoch=user_intent_epoch;selected_replacement=profile;trainer->set_restored_lucia(false);replacement_redirect=false;}sync_appearance_gate();
    return {okay,preview->message()};
}
ActionResult start_registered_replacement_provider(const CompositionSubject& current,const ReplacementProfile& profile){
    std::vector<CompositionRow> before;for(const auto& part:current.parts)before.push_back(composition_row(part));
    if(current.persona!=0xd058819f||!pm::appearance::replacement_identity::player_model(current.model))return {false,"Choose logical Lucia with a supported female model first"};
    appearance_watch.enable(false);trainer->set_auto_reapply(keep_selected_look);watch_attempt_active=false;const auto off=appearance_mode(0);if(!off.ok)return off;replacement_redirect=false;
    CompositionPlan provider;provider.before=current;provider.rows=before;provider.replacement_model=profile.model;provider.replacement_provider={profile.expected_descriptor(),0xff030404};
    const auto state=composition_assets->begin(provider,GetTickCount64());if(state==CompositionAssetState::Refused)return {false,"Selected character provider could not start"};
    pending_replacement_profile=profile;
    if(profile.id!="lucia")trainer->set_number("replacement.model",profile.id=="vicki"?1:0);
    mandy_preflight_before=current;mandy_clothes_verified=false;mandy_preflight_active=true;mandy_preflight_cancel=state==CompositionAssetState::Uncertain;mandy_clothes_job=true;
    keep_intent_epoch=user_intent_epoch;mandy_clothes_message="Preparing "+profile.label+" face, body and hair while retaining current clothes";trainer->set_appearance_busy(true);return {true,mandy_clothes_message};
}
void advance_mandy_preflight(std::uint64_t now){
    if(!mandy_preflight_active)return;
    auto& suit=costume_switch;
    if(suit.restoring){
        const auto restored=suit.original->poll(now);
        if(restored.state==WardrobeFlowJobState::Pending||!restored.resources_released)return;
        suit.restoring=false;
        const auto original=suit.original->snapshot();
        const auto live=composition_port->capture();
        if(mandy_preflight_cancel||restored.state!=WardrobeFlowJobState::Succeeded||!suit.original->verified()||!live||!original||
           !mandy_preflight_before||!same_exact_source_snapshot(*original,*live)||
           !composition_assets->after_costume_restore(*mandy_preflight_before,*live,*original)){
            mandy_preflight_cancel=true;mandy_clothes_message="Costume staging stopped: "+restored.message;
        }else{
            mandy_preflight_before=live;suit.worn.reset();suit.redress=true;
            log("Verified clothing under Colossus before character switch");
        }
    }
    if(mandy_preflight_cancel){
        if(retained_assets->held()&&!retained_assets->release(now))return;
        if(composition_assets->release(now)&&(!replacement_reacquisition||replacement_reacquisition->release(now))){mandy_outgoing_wait=false;mandy_preflight_active=false;mandy_preflight_cancel=false;mandy_clothes_job=false;mandy_clothes_verified=false;mandy_clothes_message+="; prepared provider released without appearance apply";pending_replacement_profile.reset();trainer->set_number("replacement.model",selected_replacement.id=="vicki"?1:0);if(persistence&&!automatic_face_source)persistence->user_failed(keep_intent_epoch,now);automatic_face_source.reset();}return;}
    if(mandy_outgoing_wait){
        if(keep_intent_epoch!=user_intent_epoch){mandy_preflight_cancel=true;mandy_clothes_message="Newer appearance request took priority";return;}
        const auto state=replacement_reacquisition->stage_switch(now);mandy_clothes_message=replacement_reacquisition->message();
        if(state==CompositionAssetState::Pending)return;
        if(state!=CompositionAssetState::Ready||!pending_replacement_profile||!replacement_reacquisition->staged_subject()){mandy_preflight_cancel=true;return;}
        const auto fresh=*replacement_reacquisition->staged_subject();mandy_outgoing_wait=false;
        if(automatic_face_source&&(!same_subject(*automatic_face_source,fresh)||
           !same_parts(automatic_face_source->parts,fresh.parts))){
            mandy_preflight_cancel=true;mandy_clothes_message="Player or clothing changed during face repair";return;
        }
        const auto started=start_registered_replacement_provider(fresh,*pending_replacement_profile);
        if(!started.ok){mandy_clothes_message=started.message;mandy_preflight_cancel=true;}return;
    }
    const auto state=composition_assets->poll(now);
    if(state==CompositionAssetState::Pending)return;
    if(state!=CompositionAssetState::Ready){mandy_preflight_cancel=true;mandy_clothes_message="Selected character provider failed readiness; draining owned resources";return;}
    // A third appearance may still own a retained component (for example,
    // Vicki -> Mandy -> Lucia). Hold its verified catalogue only if strict
    // capture fails while both primary sources are ready. No rows are copied
    // from history and the exact actor snapshot must still match.
    if(retained_assets->held()){
        const auto retained=retained_assets->poll(now);
        if(retained==CompositionAssetState::Pending)return;
        if(retained!=CompositionAssetState::Ready){mandy_preflight_cancel=true;mandy_clothes_message="Retained appearance provider unavailable";return;}
    }
    const auto current=composition_port->capture();
    if(!current&&mandy_preflight_before&&pending_replacement_profile&&keep_intent_epoch==user_intent_epoch&&
       replacement_reacquisition&&replacement_reacquisition->held()&&!retained_assets->held()){
        const auto owned=composition_port->capture_owned_sources();
        if(owned&&same_exact_source_snapshot(*mandy_preflight_before,*owned)){
            for(const auto& [model,prior]:verified_providers){
                if(model==selected_replacement.model||model==pending_replacement_profile->model)continue;
                CompositionPlan retained;retained.before=*owned;retained.replacement_model=model;
                retained.replacement_provider={prior.expected_descriptor(),0xff030404};
                for(const auto& part:owned->parts)retained.rows.push_back(composition_row(part));
                const auto acquired=retained_assets->begin(retained,now);
                if(acquired==CompositionAssetState::Pending||acquired==CompositionAssetState::Ready){
                    mandy_clothes_message="Checking retained components from "+prior.label;
                    return;
                }
                break;
            }
        }
    }
    if(!current||!mandy_preflight_before||!same_exact_source_snapshot(*mandy_preflight_before,*current)||keep_intent_epoch!=user_intent_epoch){mandy_preflight_cancel=true;mandy_clothes_message="Current player appearance changed during character preparation; nothing applied";return;}
    CompositionPlan recipe;std::string why;const auto& profile=pending_replacement_profile?*pending_replacement_profile:selected_replacement;
    const auto source=composition_port->replacement_source();
    if(!source||!plan_replacement_preserving_clothes(*current,profile,*source,recipe,why,outgoing_details(*current))){
        mandy_preflight_cancel=true;mandy_clothes_message=source?why:"Selected character source rows are not registered and ready yet";return;}
    // Do not feed seven independently merged leaves to the whole-outfit
    // constructor. First restore the exact host snapshot from this same wear.
    if(!suit.redress&&suit.worn&&same_exact_source_snapshot(*current,*suit.worn)&&
       suit.preset&&wearing_colossus(current->parts,*suit.preset)&&suit.original&&suit.original->valid()){
        const auto staging=suit.original->restore(now);
        suit.restoring=staging.accepted;
        mandy_clothes_message="Preparing Colossus for the new character: "+staging.message;
        if(!staging.accepted)mandy_preflight_cancel=true;
        return;
    }
    replacement_source_parts=*source;
    const bool accepted=composition_controller->begin(std::move(recipe),now);
    // A validator refusal happens before the controller takes ownership.
    // lease_held also sees our preflight catalogue, which we must drain here.
    if(accepted||composition_controller->active()){mandy_preflight_active=false;mandy_clothes_job=true;mandy_clothes_message=composition_controller->message();}
    else{mandy_preflight_cancel=true;mandy_clothes_message=composition_controller->message();}
}
ActionResult start_mandy_preserving_clothes(const ReplacementProfile& profile=default_mandy_profile(),
                                             const CompositionSubject* repair=nullptr){
    if(appearance_busy()||trainer->appearance_diagnostic_pending()||wardrobe_gameplay_pending)return {false,"Another appearance operation or retained lease is pending"};
    wchar_t consent[4]{};if(GetEnvironmentVariableW(L"PROJECT_MANDY_EXPERIMENTAL",consent,4)!=1||consent[0]!=L'1'||!wardrobe_candidate_current()||!composition_port||!composition_port->replacement_qualified()||!appearance_qualification_type_current(false))return {false,"Character replacement requires exact process, native and full-provider qualification"};
    const auto current=composition_port->capture();
    if(repair){
        const auto live=current?current:composition_port->observe_selected();
        if(!live||!same_subject(*repair,*live)||!same_parts(repair->parts,live->parts))
            return {false,"Mandy changed during automatic repair"};
    }else if(body_shape){const auto release=body_shape->prepare_swap();if(!release.ok)return {false,release.message};}
    if(current){
        const auto result=start_registered_replacement_provider(*current,profile);
        if(result.ok&&repair)automatic_face_source=*repair;
        return result;
    }
    // No registration is synthesized from an observed actor-owned row. Hold
    // the LAST VERIFIED outgoing provider separately, then require strict
    // recapture with BOTH sources held before planning or submitting any change.
    if(!replacement_reacquisition||replacement_verified_source_parts.empty()||
       !replacement_reacquisition->begin(selected_replacement,replacement_verified_source_parts,GetTickCount64(),confirmed_salon_hair))
        return {false,replacement_reacquisition?replacement_reacquisition->message():"Current actual player appearance cannot be captured"};
    if(repair)automatic_face_source=*repair;
    keep_intent_epoch=user_intent_epoch;pending_replacement_profile=profile;mandy_preflight_active=mandy_outgoing_wait=mandy_clothes_job=true;mandy_preflight_cancel=false;
    mandy_clothes_message=replacement_reacquisition->message();trainer->set_appearance_busy(true);return {true,mandy_clothes_message};
}
ActionResult keep_look_policy(bool enable,bool capture_current){
    if(enable&&selected_replacement.id=="lucia")return {false,"Choose Mandy or Vicki before enabling Keep selected look"};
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
    if(action=="replacement.choose.lucia")return start_mandy_preserving_clothes(default_lucia_profile());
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
    if(action.rfind("outfit.wear.",0)==0)return start_preset_outfit(std::string_view(action).substr(12));
    if(action=="mandy.keepclothes")return start_mandy_preserving_clothes();
    if(action=="mandy.keepclothesstatus")return {true,"Mandy-with-clothes candidate: "+mandy_clothes_message};
    if(action=="mandy.keepclothescancel"){if(mandy_preflight_active){mandy_preflight_cancel=true;mandy_clothes_message="Mandy-with-clothes preparation canceled; draining provider without apply";}else composition_controller->cancel();sync_appearance_gate();return {true,composition_controller->message()};}

    if(action=="mandy.bodystatus"){observe_body_detail();const auto expected=current_body_kind()==BodySubjectKind::Male?kJasonBodyDetailState:kBodyDetailState;return {true,"Native body-detail "+std::string(body_detail_observed?(body_detail_actual==expected?"selected":body_detail_actual==0?"absent":"unexpected state"):"unavailable")+"; "+body_detail->stage()+"; "+body_detail->message()+"; visual fit unverified"};}
    if(action=="mandy.bodycancel"){body_detail->cancel(GetTickCount64());sync_appearance_gate();return {true,body_detail->message()};}
    if(action=="mandy.bodyon"||action=="mandy.bodyoff"){
        if(appearance_busy()||trainer->appearance_diagnostic_pending())return {false,"Another appearance operation is pending"};
        if(!body_detail_ready())return {false,"Body-detail candidate requires reviewed profile and the supported female Lucia/Mandy model"};
        const bool male=current_body_kind()==BodySubjectKind::Male;const bool on=action=="mandy.bodyon";const bool accepted=body_detail->begin(appearance_qualification_type_current(false),GetTickCount64(),{{male?kJasonBodyDetailKey:kBodyDetailKey,male?kJasonBodyDetailState:kBodyDetailState,on?GarmentAction::Merge:GarmentAction::Remove}});
        if(accepted){body_detail_requested=on?"on":"off";body_intent_epoch=user_intent_epoch;}sync_appearance_gate();return {accepted,body_detail->message()+"; request queued is not visual acceptance"};
    }
    if(action=="mandy.identitystatus")return {true,(identity_apply_available()?std::string("Selective identity "):std::string("Selective merge unsupported; replacement-only adapter disabled; "))+selective->stage()+": "+selective->message()+"; "+identity_apply_text()};
    if(action=="mandy.identitycancel"){
        appearance_watch.enable(false);trainer->set_auto_reapply(keep_selected_look);watch_attempt_active=false;selective->cancel(GetTickCount64());
        sync_appearance_gate();return {true,selective->message()+"; automatic full outfit scheduling OFF"};
    }
    if(action=="mandy.identity"){
        return {false,"Independent identity leaves exceed the verified engine request-owner budget; use full Mandy appearance until a composite route is qualified"};
    }
    if(action=="mandy.previewstatus")return {true,"Full-outfit experiment "+preview->stage()+": "+preview->message()+"; "+appearance_watch.message()};
    if(action=="mandy.previewcancel"){
        appearance_watch.enable(false);trainer->set_auto_reapply(keep_selected_look);watch_attempt_active=false;
        preview->cancel(GetTickCount64());sync_appearance_gate();return {true,preview->message()+"; automatic reapplication OFF"};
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
    // The player handle can remain constant while loading replaces the outfit.
    // Require repeated matching captures through a quiet window, not just a stable ped.
    static std::optional<CompositionSubject> sample;
    static std::uint64_t last{};
    if(now-last>2000)sample.reset();
    last=now;
    if(appearance_busy()||trainer->appearance_diagnostic_pending()||!appearance_qualification_type_current()||!composition_port){sample.reset();return;}
    const auto current=composition_port->capture();
    if(!current||!current->ped||current->persona!=0xd058819f||current->parts.empty()){sample.reset();return;}
    if(!sample||!same_subject(*current,*sample)||!same_parts(current->parts,sample->parts)){
        sample=current;replacement_startup_stable=now;return;
    }
    if(now-replacement_startup_stable<7000)return;
    sample.reset();
    // Consume before invoking the typed action. Even a refused/uncertain native
    // preparation is never automatically resent or assumed cancelled.
    replacement_startup_pending=false;
    replacement_startup_dispatch=true;
    const auto result=trainer->activate(selected_replacement.id=="vicki"?"replacement.preserve.vicki":"mandy.keepclothes");
    replacement_startup_dispatch=false;
    log("Startup replacement one-shot: "+result.message);
    replacement_startup_watch=result.ok;
    if(!result.ok)replacement_startup_redirect=false;
}
void advance_watch(std::uint64_t) {
    // Automatic whole-outfit reapplication would overwrite the chosen clothes.
    // Only the source-bound desired-selection controller may restore a look.
    appearance_watch.enable(false);
}
ActionResult research(const std::string& requested,int value) {
    if(!research_id.empty())return {false,"A save-worker request is still pending"};
    const auto request=home/L"research_request.json";
    if(std::filesystem::exists(request))return {false,"Save request file is busy"};
    const auto colon=requested.find(':');
    const auto op=requested.substr(0,colon);
    research_id=std::to_string(GetCurrentProcessId())+"-"+std::to_string(GetTickCount64())+"-"+std::to_string(++sequence);
    json::Value::Object body{{"id",research_id},{"op",op},{"value",value}};
    if(colon!=std::string::npos)body.emplace("preset",requested.substr(colon+1));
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
        if(!fitting.directory.empty()&&(body==WardrobeBodyTag::Male||body==WardrobeBodyTag::Female))
            refresh_slots(body==WardrobeBodyTag::Male?0x072b3ff4:0xd058819f);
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
// The launcher releases gameplay once catalogs are staged, without waiting for
// this install, so a failed install must still hand input back to the player.
void poll_catalog_release(){
    if(!launch_catalog_required||launch_catalog_released||launch_catalog_release_refused||!(launch_catalog_install_attempted||launch_catalog_install_failed))return;
    const auto release=startup_catalog_gate(read_file(launch_catalog_directory/L"release.json",4096),GetCurrentProcessId(),launch_catalog_nonce,"released");
    if(release==StartupCatalogGate::Pending)return;
    if(release==StartupCatalogGate::Failed){launch_catalog_release_refused=launch_catalog_install_failed=true;launch_catalog_message="Catalog loading release failed or its launch identity differs";log(launch_catalog_message);return;}
    launch_catalog_released=true;menu_input.reset();sandbox_hotkeys.clear();sandbox_keyboard.clear();
    const bool open=launch_catalog_inputs.release();
    if(open){details_open=false;menu_search.end();trainer->show(true);menu_input.show(true,GetTickCount64());}
    log(launch_catalog_install_failed?"Gameplay and trainer input released; item catalogs are unavailable this session":"Catalog installation acknowledged; gameplay and trainer input released");
}
void poll_launch_catalogs(){
    if(!trainer)return;
    if(launch_catalog_install_attempted||launch_catalog_install_failed){poll_catalog_release();return;}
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
studio::Outfit garments_on(const CompositionSubject& actor){
    studio::Outfit result;
    for(const auto& p:actor.parts)if(p.kind==CompositionKind::Clothing)result.push_back({p.key,p.state,p.category});
    return result;
}
std::filesystem::path slot_path(std::uint32_t persona,unsigned slot){
    return fitting.directory/((persona==0xd058819f?std::string("lucia-"):"jason-")+std::to_string(slot+1)+".json");
}
void refresh_slots(std::uint32_t persona){
    if(fitting.slots_for==persona)return;
    fitting.slots_for=persona;
    for(unsigned i=0;i<studio::slots;++i){
        const auto items=studio::decode(read_file(slot_path(persona,i),8192),persona);
        std::string label;
        if(items){
            label=std::to_string(items->size())+" pieces";
            for(const auto& p:*items){
                const auto* item=trainer->wardrobe().find_item("wardrobe:"+category_hex(p.key)+":"+category_hex(p.state));
                if(item){label=item->label+" + "+std::to_string(items->size()-1);break;}
            }
        }
        trainer->studio_slot(i,label);
    }
}
std::optional<studio::Piece> fitting_piece(const std::string& id,std::string& why){
    const auto& model=trainer->wardrobe();
    const auto* item=model.find_item(id);
    if(!item){why="Clothing choice is no longer indexed";return {};}
    why=model.item_blocked(id);if(!why.empty())return {};
    WardrobeRequest query;query.source=model.source();query.operation=WardrobeOperation::Preview;
    query.selections.push_back({item->category,item->id,true});
    std::vector<CompositionChoice> choices;
    if(!garment_catalog.composition_choices(query,registered_clothing_policy,choices,why,false,current_wardrobe_body())||choices.size()!=1)return {};
    const auto& piece=choices.front();return studio::Piece{piece.key,piece.state,piece.category};
}
bool fitting_subject(const CompositionSubject& actor){
    return (actor.persona==0xd058819f&&pm::appearance::replacement_identity::player_model(actor.model))||
           (actor.persona==0x072b3ff4&&qualified_jason_player_source(actor));
}
std::string removal_id(studio::Piece p){
    return "studio.remove."+category_hex(p.key)+"."+category_hex(p.state)+"."+category_hex(p.category);
}
void refresh_fitting_worn(std::uint64_t now){
    if(trainer->page()!="wardrobe.clear.menu"){fitting.worn_due=0;return;}
    if(now<fitting.worn_due||fitting.busy()||appearance_busy()||fitting.baseline)return;
    fitting.worn_due=now+2000;
    std::vector<std::pair<std::string,std::string>> rows;
    const auto current=player_wardrobe_capture();
    if(current&&fitting_subject(*current)){
        const auto& model=trainer->wardrobe();
        for(auto piece:garments_on(*current)){
            const auto* item=model.find_item("wardrobe:"+category_hex(piece.key)+":"+category_hex(piece.state));
            const auto cat=category_hex(piece.category);
            std::string label;
            for(const auto& c:model.categories())if(c.id==cat){label=c.label;break;}
            if(!item)for(const auto* candidate:model.visible_items(cat)){
                if(candidate->key!=piece.key)continue;
                item=candidate;if(candidate->state==piece.state)break;
            }
            if(item)label=item->label;
            if(label.empty())label="Garment "+category_hex(piece.key);
            rows.emplace_back(removal_id(piece),std::move(label));
        }
    }
    trainer->studio_worn(std::move(rows));
}
void fitting_notice(const std::string& message){
    fitting.notice=message;trainer->set_message(message);log("Wardrobe: "+message);
}
void fitting_forget(){
    fitting.baseline.reset();fitting.last.reset();fitting.shown.clear();
}
void fitting_finish(std::uint64_t now){
    auto& f=fitting;f.draining=true;
    // Do not race a provider that is still briefly visible after release.
    // Only an actual, ready lease can be shared with another preview.
    if(f.provider&&f.job==FittingRoom::Job::Preview&&!f.failed&&!f.expired&&
       f.source->held()&&f.epoch==user_intent_epoch){
        f.lease.arm(now,native_actor_epoch);
    }else if(f.provider){
        f.lease={};
        if(!f.source->release(now))return;
        f.provider=false;
    }
    f.draining=false;
    const auto actual=player_wardrobe_capture();
    const bool same=actual&&f.before&&same_subject(*f.before,*actual)&&f.epoch==user_intent_epoch;
    const auto observed=same?garments_on(*actual):studio::Outfit{};
    const bool exact=studio::matches(observed,f.wanted);
    const bool single=f.selected_piece&&studio::verified_selection(observed,*f.selected_piece,
        f.batch&&targeted_clothing->verified());
    const bool success=same&&!f.failed&&!f.expired&&(exact||single);
    if(same&&!exact&&f.selected_piece){
        auto note=[](const char* change,const auto& items,const auto& other){
            for(auto p:items)if(!studio::contains(other,p))
                log(std::string("Wardrobe layer ")+change+" "+removal_id(p));
        };
        note("resolved out",f.wanted,observed);note("resolved in",observed,f.wanted);
    }
    const bool previewing=f.job==FittingRoom::Job::Preview;
    const bool reverting=f.job==FittingRoom::Job::Revert;
    if(success&&previewing){
        f.shown=f.requested;f.last=actual;
        fitting_notice(exact?"Preview on character. Enter keeps it, Back undoes it":
            "Other layers adjusted. Enter keeps this look, Back undoes it");
    }else if(success){
        bool recorded=true;
        if(!reverting&&persistence&&persistence->enabled())recorded=record_appearance_intent(f.epoch,false);
        else if(persistence)persistence->user_failed(f.epoch,now);
        fitting_forget();
        f.worn_due=0;
        fitting_notice(!recorded?"Wearing it now. Automatic restore could not save this look":f.job==FittingRoom::Job::Remove?"Clothing removed and checked":reverting?"Previous clothing restored":f.job==FittingRoom::Job::Outfit?"Outfit applied and checked":"Garment kept");
    }else{
        if(persistence)persistence->user_failed(f.epoch,now);
        if(!same||reverting||f.expired)fitting_forget();
        else if(f.baseline&&f.batch){f.last=actual;f.shown.clear();}
        if(f.commit==f.requested)f.commit.clear();
        fitting_notice(f.expired?"Clothing timed out. No further items requested":!same?"Player or appearance changed. Try-on stopped":f.failed?f.notice:"Outfit did not fully match. Check the current clothing");
    }
    f.job=FittingRoom::Job::Idle;f.batch=f.preparing=false;f.before.reset();
    // Explicit terminal boundary, including when Enter or a new highlight
    // arrives before the next script tick sees an idle controller.
    if(!appearance_busy()&&!wardrobe_gameplay_pending)wardrobe_wait.update(now,false,0);
    sync_appearance_gate();
}
void fitting_stop(const std::string& why,std::uint64_t now){
    fitting.failed=true;fitting.notice=why;fitting_finish(now);
}
void fitting_apply(std::uint64_t now){
    auto& f=fitting;
    const auto actual=player_wardrobe_capture();
    if(!actual||!f.before||!same_subject(*actual,*f.before)||!same_parts(actual->parts,f.before->parts)||user_intent_epoch!=f.epoch)
        return fitting_stop("Clothing changed while loading. Try again",now);
    const auto changes=studio::changes(garments_on(*actual),f.wanted);
    if(changes.empty())return fitting_finish(now);
    for(const auto& target:f.wanted)if(registered_clothing_policy(target.key,target.state)!=target.category)
        return fitting_stop("One of these garments is unavailable for the current player",now);
    const WardrobeFlowSubject subject{actual->ped,actual->model,actual->persona};
    log("Wardrobe: "+f.requested+" changes="+std::to_string(changes.size())+(f.preparing?" loaded":f.provider?" resident":" stock"));
    if(!targeted_clothing->begin(subject,changes,now))return fitting_stop(targeted_clothing->message(),now);
    f.batch=true;f.preparing=false;
}
ActionResult fitting_start(FittingRoom::Job job,const CompositionSubject& current,studio::Outfit wanted,const std::string& id,std::optional<studio::Piece> selected_piece={}){
    auto& f=fitting;const auto now=GetTickCount64();
    if(f.busy()||appearance_busy()||wardrobe_gameplay_pending||wardrobe_wait.expired()||trainer->appearance_diagnostic_pending()||
        trainer->travel().active()||(player_transform_controller&&player_transform_controller->active()))
        return {false,"Finish the current player operation first"};
    if(!studio::valid(wanted)||!fitting_subject(current)||!composition_ready()||!targeted_ready(false)||
        !trainer->toggled("settings.experimental")||clothing_leaf->recovery_pending()||composition_controller->recovery_pending())
        return {false,"Clothing is unavailable for this character or needs recovery"};
    const auto sourced=sourced_leaf_before(current,composition_port->capture_targeted());
    if(!sourced)return {false,"Current outfit is changing. Try again"};
    if(current.persona==0x072b3ff4&&(!player_jason_wardrobe||!player_jason_wardrobe->remember()))
        return {false,"Jason's wardrobe could not be captured"};
    if(!composition_session.remember(*sourced))return {false,"Undo the previous character's clothing change first"};
    const bool needs_provider=current.persona==0xd058819f&&selected_replacement.id!="lucia"&&!replacement_verified_source_parts.empty();
    const bool warm=f.provider&&needs_provider&&f.source->held()&&
        f.lease.reusable(now,native_actor_epoch,f.last&&same_subject(*f.last,current)&&same_parts(f.last->parts,current.parts));
    if(f.provider&&!warm){
        f.lease={};
        if(!f.source->release(now))return {false,"Previous garment is finishing cleanup"};
        f.provider=false;
    }
    if(persistence){
        user_intent_epoch=persistence->user_requested();
        persistence->user_result(user_intent_epoch,true,now);
    }
    replacement_startup_pending=replacement_startup_redirect=false;
    f.epoch=user_intent_epoch;f.job=job;f.before=current;f.requested=id;f.wanted=std::move(wanted);f.selected_piece=selected_piece;
    f.failed=f.expired=f.draining=f.batch=f.preparing=false;
    if(job==FittingRoom::Job::Preview&&!f.baseline){f.baseline=current;f.last=current;}
    if(job==FittingRoom::Job::Keep&&f.last&&f.shown==id&&selected_piece&&
       studio::contains(garments_on(current),*selected_piece)&&studio::matches(garments_on(current),f.wanted)){
        log("Wardrobe: confirming displayed selection without a second clothing request");
        fitting_finish(now);
    }else if(warm){
        const auto strict=composition_port->capture_targeted();
        if(!strict||!studio::registered_snapshot(*sourced,*strict)){
            fitting_stop("Player clothing changed during preview. Try again",now);return {false,f.notice};
        }
        fitting_apply(now);
    }else if(needs_provider){
        if(!f.source->begin(selected_replacement,replacement_verified_source_parts,now,confirmed_salon_hair)){
            f.provider=f.source->held();fitting_stop(f.source->message(),now);return {false,f.notice};
        }
        f.provider=f.preparing=true;
        log("Wardrobe: holding "+selected_replacement.label+" definitions for try-on");
    }else fitting_apply(now);
    sync_appearance_gate();
    return {f.busy()||!f.failed,f.busy()?"Trying on clothing":f.notice};
}
ActionResult fitting_select(const std::string& id,bool keep){
    auto& f=fitting;
    const auto actor=player_wardrobe_capture();
    if(!actor||!fitting_subject(*actor))return {false,"Choose Lucia or Jason before trying on clothes"};
    if(f.last&&(!same_subject(*actor,*f.last)||!same_parts(actor->parts,f.last->parts))){
        fitting_forget();return {false,"Your outfit changed outside the preview. Highlight again"};
    }
    std::string why;const auto piece=fitting_piece(id,why);if(!piece)return {false,why};
    const bool displayed=keep&&f.last&&f.shown==id&&studio::contains(garments_on(*actor),*piece);
    auto wanted=displayed?garments_on(*actor):studio::replacing(garments_on(f.baseline?*f.baseline:*actor),*piece);
    return fitting_start(keep?FittingRoom::Job::Keep:FittingRoom::Job::Preview,*actor,std::move(wanted),id,*piece);
}
ActionResult fitting_action(std::string action){
    auto& f=fitting;
    if(action.starts_with("keep.")){
        const auto id=action.substr(5);
        if(id.empty())return {false,"Clothing choice unavailable"};
        if(f.busy()){
            if(f.job!=FittingRoom::Job::Preview)return {false,"Clothing change still in progress"};
            f.commit=id;return {true,"Keeping your choice after the current preview"};
        }
        f.focus.focus(id,GetTickCount64());f.focus.handled=true;
        return fitting_select(id,true);
    }
    if(f.busy()||f.baseline||appearance_busy()||wardrobe_gameplay_pending)return {false,"Finish the current try-on first"};
    const auto current=player_wardrobe_capture();
    if(!current||!fitting_subject(*current))return {false,"Choose Lucia or Jason for outfits"};
    if(action=="wardrobe.clear"||action.starts_with("studio.remove.")){
        auto remaining=garments_on(*current);
        if(remaining.empty())return {false,"No registered garments to remove"};
        if(action=="wardrobe.clear")remaining.clear();
        else if(std::erase_if(remaining,[&](auto item){return removal_id(item)==action;})!=1)
            return {false,"That piece is no longer worn. Choose a current garment"};
        return fitting_start(FittingRoom::Job::Remove,*current,std::move(remaining),action);
    }
    if(action.empty()||action.back()<'0'||action.back()>'7')return {false,"Unknown outfit slot"};
    const auto slot=unsigned(action.back()-'0');
    auto path=slot_path(current->persona,slot);
    if(action.starts_with("studio.save.")){
        const auto clothes=garments_on(*current);
        if(clothes.empty()||!studio::valid(clothes))return {false,"Wear at least one recognized garment before saving"};
        for(const auto& p:clothes)if(registered_clothing_policy(p.key,p.state)!=p.category)return {false,"Clothing data is not ready to save"};
        try{
            std::filesystem::create_directories(f.directory);
            write_file(path,studio::encode(clothes,current->persona));
            const auto check=studio::decode(read_file(path,8192),current->persona);
            if(!check||!studio::matches(*check,clothes))return {false,"Outfit did not read back from disk"};
        }catch(...){return {false,"Could not save your local outfit"};}
        f.slots_for=0;refresh_slots(current->persona);native_menu_changed();
        return {true,"Saved "+std::to_string(clothes.size())+" pieces in slot "+std::to_string(slot+1)};
    }
    studio::Outfit wanted;
    if(action.starts_with("studio.load.")){
        const auto saved=studio::decode(read_file(path,8192),current->persona);
        if(!saved)return {false,"No valid outfit for this character in this slot"};
        wanted=*saved;
        for(const auto& part:wanted){
            const auto id="wardrobe:"+category_hex(part.key)+":"+category_hex(part.state);
            if(const auto* indexed=trainer->wardrobe().find_item(id);indexed&&indexed->application_mapped&&
               indexed->body!=WardrobeBodyTag::Any&&indexed->body!=current_wardrobe_body())
                return {false,"Saved garment belongs to another body type"};
        }
    }else if(action.starts_with("studio.look.")&&slot<studio::looks.size()){
        const auto& model=trainer->wardrobe();
        for(auto label:studio::looks[slot].labels){
            bool found=false;
            for(const auto& category:model.categories()){
                if(category.kind!=WardrobeKind::Clothing)continue;
                for(auto* item:model.visible_items(category.id)){
                    if(item->label!=label||item->state!=kOutfitBaseState)continue;
                    std::string why;if(const auto p=fitting_piece(item->id,why)){wanted.push_back(*p);found=true;break;}
                }
                if(found)break;
            }
            if(!found)return {false,std::string("Missing compatible piece: ")+label};
        }
    }else return {false,"Unknown outfit"};
    return fitting_start(FittingRoom::Job::Outfit,*current,std::move(wanted),action);
}
std::optional<HairChoice> selected_hair(const CompositionSubject& actor){
    std::optional<HairChoice> result;
    for(const auto& part:actor.parts)if(part.category==0x864b03ae){
        if(result||part.kind!=CompositionKind::Identity||!part.key||!part.state)return {};
        result=HairChoice{part.key,part.state};
    }
    return result;
}
ActionResult keep_hair(HairChoice choice){
    auto& h=hair_room;
    if(!h.leaf||h.leaf->recovery_pending()||(!h.pending&&appearance_busy())||fitting.baseline)
        return {false,"Finish the current appearance change first"};
    if(!h.pending&&!h.original)h.epoch=native_actor_epoch;
    h.keep=choice;h.keep_until=GetTickCount64()+WardrobeWait::limit_ms;
    return {true,"Checking selected hairstyle"};
}
void remember_salon_source(const CompositionSubject& verified){
    if(verified.persona!=0xd058819f||!composition_port)return;
    const auto owned=composition_port->capture_owned_sources();
    if(!owned)return;
    const auto hair=verified_salon_source(verified,*owned);
    if(!hair)return;
    confirmed_salon_hair=hair;
    if(!outgoing_details(*owned))return;
    std::vector<CompositionRow> current;
    std::map<std::uint32_t,unsigned> kinds;
    for(const auto& part:replacement_verified_source_parts)kinds[part.category]=static_cast<unsigned>(part.kind);
    for(const auto& part:owned->parts){
        current.push_back(composition_row(part));
        kinds[part.category]=static_cast<unsigned>(part.kind);
    }
    replacement_details.confirm_hair(current,[&](auto category){return kinds.at(category);});
}
void commit_hair(CompositionSubject verified,std::uint64_t now){
    // This is a completed, independently observed change, never a highlight.
    // Keep Look must not replay the previous haircut over the new one.
    hair_room.forget();
    remember_salon_source(verified);
    if(verified.persona==0xd058819f&&persistence&&persistence->enabled()&&keep_selected_look){
        user_intent_epoch=persistence->user_requested();
        persistence->user_result(user_intent_epoch,true,now);
        if(!record_appearance_intent(user_intent_epoch,false,&verified)){
            fitting_notice("Hair applied. Could not update Keep Look");return;
        }
    }
    fitting_notice("Hairstyle kept");
}
void advance_hair(std::uint64_t now){
    auto& h=hair_room;
    if(!h.leaf)return;
    auto focus=menu_search.active()?std::optional<HairChoice>{}:trainer->highlighted_hair();
    h.focus.focus(focus?std::to_string(focus->key)+"."+std::to_string(focus->state):"",now);
    if(h.keep&&now>h.keep_until){h.keep.reset();fitting_notice("Hair confirmation timed out");}
    if(h.pending){
        if(h.leaf->active()){
            if(!h.cancelled&&(h.epoch!=native_actor_epoch||now-h.started>=WardrobeWait::limit_ms)){
                h.cancelled=true;h.leaf->cancel();
            }
            h.leaf->advance(now);
            if(h.leaf->active())return;
        }
        const auto desired=*h.pending;h.pending.reset();
        if(!h.leaf->verified()){
            if(h.keep==desired)h.keep.reset();
            if(h.restoring||h.busy())h.forget();
            fitting_notice("Hair change stopped. "+h.leaf->message());return;
        }
        auto actor=player_wardrobe_capture();
        if(h.epoch!=native_actor_epoch||!actor||!h.before||!same_subject(*actor,*h.before)||selected_hair(*actor)!=desired){
            h.forget();fitting_notice("Hair changed outside the preview");return;
        }
        h.last=std::move(actor);
        log(std::string(h.restoring?"Hair restored ":"Hair verified ")+std::to_string(desired.key)+" "+std::to_string(desired.state));
        if(h.restoring){remember_salon_source(*h.last);h.forget();return;}
        if(h.keep==desired)commit_hair(*h.last,now);
        return;
    }
    // A donor cut may stream out after the first preview. Hold its genuine
    // provider through the undo only, then drain it before another operation.
    bool undo_ready=false;
    if(h.preparing_undo){
        if(focus||h.keep||!h.original||h.epoch!=native_actor_epoch||now-h.undo_started>=WardrobeWait::limit_ms){
            h.preparing_undo=false;
            if(h.epoch!=native_actor_epoch||now-h.undo_started>=WardrobeWait::limit_ms){
                h.forget();fitting_notice("Original hair preparation expired");
            }
            return;
        }
        const auto state=h.source->poll(now);
        if(state==CompositionAssetState::Pending)return;
        h.preparing_undo=false;
        if(state!=CompositionAssetState::Ready){
            h.forget();fitting_notice("Original hairstyle could not be loaded");return;
        }
        undo_ready=true;
    }else if(h.source&&h.source->held()){
        h.source->release(now);return;
    }
    if(!h.keep&&!h.focus.ready(now)&&(!h.original||focus))return;
    if(h.keep&&h.epoch!=native_actor_epoch){h.keep.reset();fitting_notice("Character changed. Choose a hairstyle again");return;}
    if((!undo_ready&&appearance_busy())||wardrobe_gameplay_pending||fitting.baseline||trainer->travel().active()||
       !leaf_ready()||!host->entity_ptr||!composition_port||!composition_controller)return;
    auto actor=player_wardrobe_capture();
    if(!actor||!fitting_subject(*actor)||!selected_hair(*actor)||
       (h.last&&(h.epoch!=native_actor_epoch||!same_subject(*actor,*h.last)||!same_parts(actor->parts,h.last->parts)))){
        const std::string why=!actor?"Waiting for the active player outfit":
            !fitting_subject(*actor)?"Hair requires an active story protagonist":
            !selected_hair(*actor)?"No single hair slot on the current outfit":"Player or clothing changed during hair preview";
        h.forget();h.focus.handled=true;fitting_notice(why);return;
    }
    const bool restore=!focus&&!h.keep;
    const auto desired=h.keep?*h.keep:restore?*h.original:*focus;
    if(focus==desired)h.focus.handled=true;
    if(!restore&&!trainer->hair_for(desired,current_wardrobe_body())){
        h.keep.reset();fitting_notice("Choose a hairstyle for the current character");return;
    }
    const auto current=*selected_hair(*actor);
    if(current==desired){
        if(restore){remember_salon_source(*actor);h.forget();}else if(h.keep)commit_hair(*actor,now);
        return;
    }
    if(restore&&!undo_ready&&actor->persona==0xd058819f&&h.source&&
       std::any_of(replacement_verified_source_parts.begin(),replacement_verified_source_parts.end(),[&](const auto& part){
           return part.category==0x864b03ae&&part.key==desired.key&&part.state==desired.state&&
                  part.source_basis==CompositionSource::ExactProvider&&part.source_provenance;
       })&&!composition_port->lookup(desired.key,desired.state)){
        CompositionPlan plan;plan.before=*actor;plan.replacement_model=selected_replacement.model;
        plan.replacement_provider={selected_replacement.expected_descriptor(),0xff030404};
        for(const auto& part:actor->parts)plan.rows.push_back(composition_row(part));
        const auto state=h.source->begin(plan,now);
        if(state!=CompositionAssetState::Ready&&state!=CompositionAssetState::Pending){
            h.forget();fitting_notice("Could not prepare original hair");return;
        }
        log("Loading verified original hair provider for undo");
        h.preparing_undo=true;h.undo_started=now;return;
    }
    auto ped=actor->ped;
    auto pointer=reinterpret_cast<std::uintptr_t>(host->entity_ptr(&ped));
    h.before=sourced_leaf_before(*actor,composition_port->capture_targeted());
    const bool started=pointer&&h.before&&h.leaf->begin(pointer,desired.key,desired.state,now);
    if(!started&&!h.leaf->active()&&!h.leaf->held()){
        const auto reason=!pointer?"No player handle":!h.before?"Outfit changed before preview":h.leaf->message();
        if(h.keep==desired)h.keep.reset();
        if(restore)h.forget();
        const auto why=std::string(restore?"Hair undo failed. ":"Hair preview failed. ")+reason;
        log(why);fitting_notice(why);return;
    }
    if(!h.original)h.original=current;
    h.pending=desired;h.epoch=native_actor_epoch;h.started=now;h.restoring=restore;h.cancelled=false;
}
void advance_fitting(std::uint64_t now){
    auto& f=fitting;
    refresh_fitting_worn(now);
    const auto id=menu_search.active()?std::string{}:trainer->highlighted_garment();
    f.focus.focus(id,now);
    if(f.busy()){
        if(f.draining){fitting_finish(now);return;}
        if(f.expired||f.epoch!=user_intent_epoch){
            if(f.batch&&targeted_clothing->active()){targeted_clothing->cancel();return;}
            fitting_stop("Try-on stopped",now);return;
        }
        if(f.preparing){
            const auto ready=f.source->stage_switch(now);
            if(ready==CompositionAssetState::Pending)return;
            const auto& owned=f.source->staged_subject();
            if(ready!=CompositionAssetState::Ready||!owned){fitting_stop("Character data unavailable. Try again",now);return;}
            // This is a targeted operation. It uses the host's independently
            // qualified selected-object and owner receipts, never a rebuilt recipe.
            const auto registered=composition_port->capture_targeted();
            if(!registered||!studio::registered_snapshot(*owned,*registered)){
                fitting_stop("Current clothing changed or is still loading. Try again",now);return;
            }
            fitting_apply(now);return;
        }
        if(f.batch&&!targeted_clothing->active()&&!targeted_clothing->held()){
            if(!targeted_clothing->verified()){fitting_stop(targeted_clothing->message(),now);return;}
            fitting_finish(now);
        }
        return;
    }
    if(f.provider&&!f.lease.reusable(now,native_actor_epoch,f.baseline.has_value())){
        f.lease={};
        if(!f.source->release(now))return;
        f.provider=false;
    }
    if(!f.baseline&&f.commit.empty()&&!f.focus.ready(now))return;
    if(appearance_busy()||wardrobe_gameplay_pending||wardrobe_wait.expired())return;
    if(!f.commit.empty()){
        auto keep=std::exchange(f.commit,std::string{});if(keep==id)f.focus.handled=true;
        auto result=fitting_select(keep,true);if(!result.ok)fitting_notice(result.message);return;
    }
    if(id.empty()&&f.baseline){
        const auto current=player_wardrobe_capture();
        if(!current||!f.last||!same_subject(*current,*f.last)||!same_parts(current->parts,f.last->parts)){
            fitting_forget();fitting_notice("Outfit changed. Old preview discarded");return;
        }
        auto result=fitting_start(FittingRoom::Job::Revert,*current,garments_on(*f.baseline),"");
        if(!result.ok){fitting_forget();fitting_notice(result.message);}
        return;
    }
    if(!f.focus.ready(now))return;
    f.focus.handled=true;
    if(f.shown==id)return;
    const auto result=fitting_select(id,false);if(!result.ok)fitting_notice(result.message);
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
std::string outfit_piece_text(const OutfitPiece& piece){char text[32];std::snprintf(text,sizeof(text),"%08x/%08x",piece.key,piece.state);return text;}
json::Value preset_outfit_status(){
    json::Value::Array results;for(const auto& line:preset_outfit.results)results.push_back(line);
    return json::Value::Object{{"preset",preset_outfit.preset?std::string(preset_outfit.preset->id):std::string()},{"active",preset_outfit.active&&!preset_outfit.timed_out},{"timed_out",preset_outfit.timed_out},{"cleanup_pending",preset_outfit.active&&preset_outfit.timed_out},{"worn",static_cast<double>(preset_outfit.worn)},{"refused",static_cast<double>(preset_outfit.refused)},
        {"pieces",static_cast<double>(preset_outfit.preset?preset_outfit.preset->pieces.size():0)},{"results",std::move(results)},{"visual_verified",false}};
}
void finish_preset_outfit(){
    auto& run=preset_outfit;
    run.draining=true;
    const auto now=GetTickCount64();
    if(run.secondary&&!composition_assets->release(now))return;
    if(run.provider&&!replacement_reacquisition->release(now))return;
    run.active=false;
    const auto current=player_wardrobe_capture();
    if(!run.timed_out&&run.worn&&current&&run.subject&&same_subject(*current,*run.subject)&&run.epoch==user_intent_epoch){
        const auto exact=composition_port->capture_owned_sources();
        if(run.captured&&run.worn==run.preset->pieces.size()&&!run.refused&&exact&&
           same_subject(*current,*exact)&&wearing_colossus(exact->parts,*run.preset)){
            costume_switch.worn=exact;costume_switch.preset=run.preset;
        }
        record_appearance_intent(run.epoch,false);
    }
    else if(persistence)persistence->user_failed(run.epoch,now);
    const auto summary=std::string(run.preset->name)+": "+std::to_string(run.worn)+" of "+
        std::to_string(run.preset->pieces.size())+" pieces verified, "+std::to_string(run.refused)+" refused";
    if(run.carry){
        mandy_clothes_message=summary;
        if(!costume_switch.worn||run.refused||run.worn!=run.preset->pieces.size()){
            mandy_clothes_verified=false;mandy_clothes_message+=". Costume transfer incomplete";
        }
    }
    log(summary);trainer->set_message(summary);
}
void stop_preset_outfit(const std::string& reason){
    auto& run=preset_outfit;
    run.results.push_back(reason);
    run.refused+=run.preset->pieces.size()-run.next;
    run.next=run.preset->pieces.size();
    log(reason);finish_preset_outfit();
}
// A refused piece is rolled back by the leaf controller; the rest of the costume still goes on.
void continue_preset_outfit(){
    auto& run=preset_outfit;
    if(!run.next&&run.preset&&!run.preset->male&&costume_switch.original){
        const auto fresh=composition_port->capture();
        costume_switch.worn.reset();
        if(fresh&&run.subject&&same_subject(*fresh,*run.subject)&&same_parts(fresh->parts,run.subject->parts)&&
           !wearing_colossus(fresh->parts,*run.preset)){
            run.captured=costume_switch.original->capture(*fresh);
            log("Colossus staging: "+costume_switch.original->message());
        }
    }
    while(preset_outfit.active&&preset_outfit.next<preset_outfit.preset->pieces.size()){
        const auto& piece=preset_outfit.preset->pieces[preset_outfit.next];
        const auto selected=player_wardrobe_capture();
        if(!selected||!preset_outfit.subject||!same_subject(*selected,*preset_outfit.subject)||preset_outfit.epoch!=user_intent_epoch){
            stop_preset_outfit("Costume stopped after the character or requested look changed");return;
        }
        const auto started=start_clothing_leaf(*selected,piece.key,piece.state);
        if(started.ok)return;
        std::string registry="registry unavailable";
        if(composition_port){const auto part=composition_port->lookup(piece.key,piece.state);const auto& seen=composition_port->lookup_diagnostic();
            registry=part?"registry kind "+std::to_string(static_cast<int>(part->kind))+" category "+outfit_piece_text({part->category,part->state}):"registry code "+std::to_string(seen.metadata_code)+(seen.metadata_code==0?" with a different state, kind or registration":"");}
        preset_outfit.results.push_back(outfit_piece_text(piece)+" not started: "+started.message+"; "+registry);log("Costume piece "+preset_outfit.results.back());
        ++preset_outfit.refused;++preset_outfit.next;
    }
    if(preset_outfit.active)finish_preset_outfit();
}
void advance_preset_outfit(){
    auto& run=preset_outfit;
    if(!run.active)return;
    if(run.timed_out){
        // A queued leaf can still reference both source providers.
        if(clothing_leaf&&(clothing_leaf->active()||clothing_leaf->held()))return;
        finish_preset_outfit();return;
    }
    if(run.draining){finish_preset_outfit();return;}
    if(run.preparing){
        const auto now=GetTickCount64();
        const auto state=run.secondary?composition_assets->poll(now):replacement_reacquisition->stage_switch(now);
        if(state==CompositionAssetState::Pending)return;
        const auto& staged=replacement_reacquisition->staged_subject();
        if(state!=CompositionAssetState::Ready||!staged||!run.subject||!same_subject(*staged,*run.subject)||
           !same_parts(staged->parts,run.subject->parts)||run.epoch!=user_intent_epoch){
            stop_preset_outfit("Costume source unavailable or character changed");return;
        }
        const auto fresh=composition_port->capture();
        if(!fresh&&!run.secondary&&costume_switch.previous&&
           costume_switch.previous->model!=selected_replacement.model&&!replacement_reacquisition->missing_keys().empty()){
            // A prior verified character can still own retained unknown rows.
            const auto& prior=*costume_switch.previous;
            CompositionPlan plan;plan.before=*staged;plan.replacement_model=prior.model;
            plan.replacement_provider={prior.expected_descriptor(),0xff030404};
            for(const auto& part:staged->parts)plan.rows.push_back(composition_row(part));
            run.secondary=true;
            const auto start=composition_assets->begin(plan,now);
            if(start==CompositionAssetState::Refused||start==CompositionAssetState::Uncertain)
                stop_preset_outfit("Retained clothing provider unavailable");
            return;
        }
        if(!fresh||!same_exact_source_snapshot(*staged,*fresh)){
            stop_preset_outfit("Costume needs a registered, unchanged character");return;
        }
        run.preparing=false;
        continue_preset_outfit();return;
    }
    if(!wardrobe_leaf_job||!clothing_leaf||clothing_leaf->active()||clothing_leaf->held())return;
    const auto& piece=preset_outfit.preset->pieces[preset_outfit.next];
    const bool worn=clothing_leaf->verified();if(worn)++preset_outfit.worn;else ++preset_outfit.refused;
    preset_outfit.results.push_back(outfit_piece_text(piece)+(worn?" worn: ":" refused: ")+clothing_leaf->message());log("Costume piece "+preset_outfit.results.back());
    ++preset_outfit.next;continue_preset_outfit();
}
ActionResult start_preset_outfit(std::string_view id){
    const auto* preset=find_outfit_preset(id);if(!preset)return {false,"Unknown costume"};
    if(preset_outfit.active)return {false,"A costume is already being put on"};
    if(appearance_busy()||trainer->appearance_diagnostic_pending())return {false,"Another appearance operation is pending"};
    if((current_body_kind()==BodySubjectKind::Male)!=preset->male)return {false,std::string(preset->name)+(preset->male?" is Jason's costume":" is Lucia's costume")+"; choose the other superhero suit"};
    const auto current=player_wardrobe_capture();
    if(!current||current->persona!=(preset->male?0x072b3ff4u:0xd058819fu))
        return {false,"Wait for the correct playable character before choosing a costume"};
    if(preset->id=="colossus_light")for(const auto& part:current->parts)
        if(part.key==0xbdfb6b05||part.key==0x72909e34)return {false,"Remove the existing cape and cowl first. This preset only adds clothing"};
    preset_outfit={preset,0,0,0,true,{},current,user_intent_epoch};
    // A released replacement can still be visible while its metadata has
    // streamed out. Hold its exact provider across the whole leaf sequence.
    if(!preset->male&&!replacement_verified_source_parts.empty()&&replacement_reacquisition&&
       !composition_port->capture()){
        if(!replacement_reacquisition->begin(selected_replacement,replacement_verified_source_parts,GetTickCount64(),confirmed_salon_hair)){
            stop_preset_outfit(replacement_reacquisition->message());
            return {false,replacement_reacquisition->message()};
        }
        preset_outfit.provider=preset_outfit.preparing=true;
    }else continue_preset_outfit();
    sync_appearance_gate();
    if(!preset_outfit.active&&!preset_outfit.worn)return {false,std::string(preset->name)+": no pieces started. Check costume details"};
    return {true,"Putting on "+std::string(preset->name)+" one piece at a time ("+std::to_string(preset->pieces.size())+" pieces)"};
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
        // Clear and its matching undo operate on the current registered actor.
        // A streamed story look can differ from the last saved costume.
        const bool local_edit=query.operation==WardrobeOperation::ClearKnown||
            (query.operation==WardrobeOperation::Reset&&wardrobe_flow&&wardrobe_flow->has_baseline());
        bool direct=false;
        if(local_edit&&persistence&&persistence->enabled()){
            const auto live=composition_port->observe_selected();
            const auto current=composition_port->capture_selected();
            direct=live&&current&&persistence->selected_role(*live)&&persistence->wardrobe_identity(*live)&&
                same_subject(*live,*current)&&same_parts(live->parts,current->parts)&&
                std::all_of(current->parts.begin(),current->parts.end(),[](const auto& part){return part.registered;})&&targeted_ready();
        }
        if(!direct&&persistence&&persistence->enabled()){
            const auto observed=composition_port->observe_selected();
            const bool exact_recovery=query.operation==WardrobeOperation::Reset&&((clothing_leaf&&clothing_leaf->recovery_pending())||(composition_controller&&composition_controller->recovery_pending()));
            if(!observed||!persistence->selected_role(*observed)){reply.message="Current actor is unavailable or has changed story role";return reply;}
            if(!exact_recovery&&!persistence->matches_selected_core(*observed)){
                reply.message="Current outfit differs from the selected character and lacks a registered wardrobe snapshot";
                log("Wardrobe refused before preparation. Observed parts "+std::to_string(observed->parts.size())+", known identity "+(persistence->wardrobe_identity(*observed)?"yes":"no"));return reply;
            }
            if(query.operation==WardrobeOperation::Apply||query.operation==WardrobeOperation::Preview){std::string why;if(!garment_catalog.composition_choices(query,registered_clothing_policy,wardrobe_frozen_choices,why,false,current_wardrobe_body())){reply.message=why;return reply;}}
            // The selected-leaf backend requests and verifies this garment's
            // actual resources. A fixed Mandy provider is unrelated to that
            // request and must not replace or delay the chosen clothing.
            if(wardrobe_frozen_choices.size()==1&&wardrobe_frozen_choices.front().enabled&&leaf_ready()&&composition_port->capture())
                selected_leaf=start_composition(query,&wardrobe_frozen_choices);
            else{
            if(!wardrobe_provider){reply.message="Source-backed outfit preparation is unavailable";return reply;}
            wardrobe_provider_wrapped=true;wardrobe_intent_epoch=user_intent_epoch;wardrobe_gameplay_pending=true;wardrobe_model_job=true;wardrobe_job=query;wardrobe_job_id=std::to_string(GetCurrentProcessId())+"-clothing-"+std::to_string(++sequence);
            const bool pending=wardrobe_provider->begin(*observed,wardrobe_intent_epoch,GetTickCount64(),wardrobe_frozen_choices,exact_recovery,selected_replacement.model,selected_replacement.expected_descriptor());
            if(!pending&&!wardrobe_provider->held()){wardrobe_gameplay_pending=wardrobe_provider_wrapped=false;reply.message=wardrobe_provider->message();return reply;}
            trainer->set_appearance_busy(true);reply.ok=true;reply.status=WardrobeStatus::Pending;reply.message="Loading current character clothing metadata";return reply;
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
    const auto heat=trainer->live_heat().status();
    const auto damage=trainer->damage_allowed();
    json::Value::Array outgoing_missing;if(replacement_reacquisition)for(const auto key:replacement_reacquisition->missing_keys())outgoing_missing.emplace_back(std::to_string(key));
    json::Value::Array prompt_registrations;
    if(native_gameplay_prompts)for(const auto& prompt:native_gameplay_prompts->registrations()){
        json::Value::Array extra,slots;for(const auto action:prompt.requested.additional_actions)extra.emplace_back(static_cast<double>(action));for(const auto slot:prompt.control_slots)slots.emplace_back(slot);
        prompt_registrations.emplace_back(json::Value::Object{{"label_key",static_cast<double>(prompt.requested.label.key)},{"action",static_cast<double>(prompt.requested.action)},{"additional_actions",std::move(extra)},{"owned_handle",static_cast<double>(prompt.handle)},{"handle_owned",prompt.owned},{"registration_complete",prompt.registration_complete},{"registration_state",std::string(prompt.state)},{"contextual_coexist_requested",prompt.requested.contextual_coexist},{"contextual_attribute_submitted",prompt.contextual_attribute_submitted},{"delete_submitted",prompt.delete_submitted},{"binding_slots",std::move(slots)},{"visibility_verified",false}});
    }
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
    json::Value::Array slam_outcomes;
    if(force_slam_controller)for(const auto& outcome:force_slam_controller->result().outcomes)slam_outcomes.emplace_back(json::Value::Object{
        {"entity_lo",std::to_string(outcome.entity.lo)},{"entity_hi",std::to_string(outcome.entity.hi)},
        {"model",std::to_string(outcome.model)},{"state",outcome.state},{"reason",outcome.reason},
        {"lift_requested",outcome.lift_requested},{"lift_observed",outcome.lift_observed},
        {"slam_requested",outcome.slam_requested},{"unknown",outcome.unknown},
        {"observed_rise",std::isfinite(outcome.observed_rise)?json::Value(outcome.observed_rise):json::Value{}},
        {"position_before",json::Value::Array{outcome.position_before.x,outcome.position_before.y,outcome.position_before.z}}});
    const auto probe=sandbox_port?sandbox_port->target_probe_result():CameraProbeSnapshot{};
    const auto impulse=sandbox_port?sandbox_port->impulse_result():PhysicsImpulseResult{};
    auto finite_value=[](float value)->json::Value{return std::isfinite(value)?json::Value(static_cast<double>(value)):json::Value{};};
    return json::Value::Object{{"name","Project Mandy"},{"version","0.1.0-local"},{"open",trainer->open()},
        {"diagnostic_action_lease",json::Value::Object{{"enabled",diagnostic_action_lease.enabled()},{"remaining_ms",static_cast<double>(diagnostic_action_lease.remaining(GetTickCount64()))}}},
        {"police_observation",police_observation.snapshot()},
        {"police_response",police_response.status()},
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
        {"super_jump",json::Value::Object{{"enabled",super_jump_controller&&super_jump_controller->enabled()},{"qualified",feature_qualification.super_jump_verified},{"message",super_jump_controller?super_jump_controller->message():"Unavailable"},{"last_submission",jump_state},
            {"launch_speed",super_jump_controller?static_cast<double>(super_jump_controller->speed()):0.0},{"boosts",super_jump_controller?static_cast<double>(super_jump_controller->boosts()):0.0},
            {"landing_protection",json::Value::Object{{"active",landing_protection&&landing_protection->active()},{"message",landing_protection?landing_protection->message():std::string("Unavailable")}}}}},
        {"air_steering",json::Value::Object{{"enabled",air_steering_controller&&air_steering_controller->enabled()},{"active",air_steering_controller&&air_steering_controller->active()},{"message",air_steering_controller?air_steering_controller->message():"Unavailable"},{"qualified",feature_qualification.super_jump_verified&&feature_qualification.sandbox_rendered_view_verified},{"input","Keyboard WASD / Q E; controller axes are not transported"}}},
        {"vehicle_controls",json::Value::Object{{"pending",trainer->vehicle_control_pending()},{"submitted",trainer->vehicle_control_result().submitted},{"verified",trainer->vehicle_control_result().verified},{"token",std::to_string(trainer->vehicle_control_result().token)},{"message",trainer->vehicle_control_result().message}}},
        {"damage_restore_pending",trainer->damage_restore_pending()},
        {"reticle_vehicle_entry",json::Value::Object{{"qualified",feature_qualification.reticle_vehicle_entry_verified},{"generation",std::to_string(reticle_vehicle_generation)},{"target_low",std::to_string(reticle_vehicle_target.lo)},{"target_high",std::to_string(reticle_vehicle_target.hi)},{"pending",reticle_vehicle_entry&&reticle_vehicle_entry->active()},{"submitted",reticle_vehicle_entry&&reticle_vehicle_entry->result().submitted},{"verified",reticle_vehicle_entry&&reticle_vehicle_entry->result().verified},{"message",reticle_vehicle_entry?reticle_vehicle_entry->result().message:"Unavailable"}}},
        {"force_slam",json::Value::Object{{"active",force_slam_controller&&force_slam_controller->active()},{"lift_requested",static_cast<double>(force_slam_controller?force_slam_controller->result().lift_requested:0)},{"lift_observed",static_cast<double>(force_slam_controller?force_slam_controller->result().lift_observed:0)},{"slam_requested",static_cast<double>(force_slam_controller?force_slam_controller->result().slam_requested:0)},{"unknown",static_cast<double>(force_slam_controller?force_slam_controller->result().unknown:0)},{"message",force_slam_controller?force_slam_controller->result().message:"Unavailable"},{"outcomes",std::move(slam_outcomes)}}},
        {"body_shape",json::Value::Object{{"status",body_shape?body_shape->status():"Unavailable"},{"holding",body_shape&&body_shape->holding()},{"peak_control",body_shape?body_shape->peak_control():0.0},{"size",body_shape?body_shape->slider("size"):0.0}}},
        {"neo_flight",json::Value::Object{{"pose",neo_flight_port?neo_flight_port->pose_status():"Unavailable"},
            {"frame_qualified",feature_qualification.flight_frame_verified},
            {"script_samples",neo_flight_port?double(neo_flight_port->pose_counts().script_samples):0.0},
            {"script_resets",neo_flight_port?double(neo_flight_port->pose_counts().script_resets):0.0},
            {"script_repairs",neo_flight_port?double(neo_flight_port->pose_counts().script_repairs):0.0},
            {"script_misses",neo_flight_port?double(neo_flight_port->pose_counts().script_misses):0.0},
            {"pose_samples",neo_flight_port?double(neo_flight_port->pose_counts().samples):0.0},
            {"between_resets",neo_flight_port?double(neo_flight_port->pose_counts().between_resets):0.0},
            {"placement_resets",neo_flight_port?double(neo_flight_port->pose_counts().placement_resets):0.0},
            {"pose_write_misses",neo_flight_port?double(neo_flight_port->pose_counts().write_misses):0.0},
            {"pose_reapplied",neo_flight_port?double(neo_flight_port->pose_counts().reapplied):0.0},
            {"pose_aim_writes",neo_flight_port?double(neo_flight_port->pose_counts().aim_writes):0.0},
            {"pose_max_gap_ms",neo_flight_port?double(neo_flight_port->pose_counts().max_gap_ms):0.0},
            {"pose_writes",neo_flight_port?double(neo_flight_port->rotations()):0.0},
            {"arm_requests",neo_flight_port?double(neo_flight_port->arm_requests()):0.0},
            {"flight_dashes",neo_flight?double(neo_flight->dashes()):0.0},
            {"hovering",neo_flight&&neo_flight->hovering()},
            {"airborne_weight",neo_flight?double(neo_flight->approach_weight()):0.0},
            {"coasting",neo_flight&&neo_flight->coasting()},{"carrying",neo_flight&&neo_flight->carrying()},{"enabled",neo_flight&&neo_flight->enabled()},{"flying",neo_flight&&neo_flight->flying()},{"starts",neo_flight?static_cast<double>(neo_flight->starts()):0.0},
            {"message",neo_flight?neo_flight->message():std::string("Unavailable")},{"last_note",neo_flight?neo_flight->note():std::string()},{"blocked",neo_flight_port?neo_flight_port->blocked():std::string("Unavailable")}}},
        {"air_dash",json::Value::Object{{"enabled",air_dash_controller&&air_dash_controller->enabled()},{"message",air_dash_controller?air_dash_controller->message():"Unavailable"},{"qualified",feature_qualification.super_jump_verified&&feature_qualification.sandbox_rendered_view_verified}}},
        {"vehicle_hop",json::Value::Object{{"pending",vehicle_hop_controller&&vehicle_hop_controller->active()},{"verified",vehicle_hop_controller&&vehicle_hop_controller->result().verified},{"phase",vehicle_hop_controller?vehicle_hop_controller->result().phase:"unavailable"},{"message",vehicle_hop_controller?vehicle_hop_controller->result().message:"Unavailable"}}},
        {"animal_loadout",json::Value::Object{{"qualified",feature_qualification.animal_loadout_verified},{"queued",animal_loadout_queued},{"readback_pending",loadout.active},{"submitted",loadout.submitted},{"unknown",loadout.unknown},{"weapon_verified",loadout.verified},{"attack_verified",false},{"correlation",std::to_string(loadout.correlation)},{"actor_lo",std::to_string(loadout.actor.lo)},{"actor_hi",std::to_string(loadout.actor.hi)},{"model",std::to_string(loadout.model)},{"loadout",static_cast<double>(loadout.loadout)},{"expected_weapon",static_cast<double>(loadout.expected_weapon)},{"current",static_cast<double>(loadout.actual)},{"requested",static_cast<double>(loadout.requested)},{"current_returned",loadout.actual_returned},{"requested_agrees",loadout.requested_agrees},{"agreeing_reads",static_cast<int>(loadout.agreeing_reads)},{"inventory_known",loadout.inventory_known},{"inventory_present",loadout.inventory_present},{"inventory_agreeing_reads",static_cast<int>(loadout.inventory_agreeing_reads)},{"equip_submitted",loadout.equip_submitted},{"equip_unknown",loadout.equip_unknown},{"equip_blocker",loadout.equip_blocker},{"attempted_actors",static_cast<int>(animal_loadout_attempted.size())},{"message",animal_loadout_queued?animal_loadout_notice:animal_loadout?loadout.message:animal_loadout_notice},{"archived_unknown",animal_loadout_archived.unknown},{"archived_message",animal_loadout_archived.message}}},
        {"story_power_protection",json::Value::Object{{"configured",bool(story_power_protection)},{"last_read_failure",story_power_protection?story_power_protection->last_failure():"Not configured"},{"scope","Direct force targeting and dispatch; secondary collisions are not suppressed"}}},
        {"camera_wake",camera_wake_status()},
        {"player_handoff_vm",json::Value::Object{{"qualified",feature_qualification.player_handoff_vm_verified},{"prepared",feature_qualification.player_handoff_vm_offset!=0&&feature_qualification.player_handoff_vm_program!=0},{"scope","Original six-cell BOOL through script VM; repeated-swap stability requires live evidence"}}},
        {"player_transform",json::Value::Object{{"pending",player_transform_controller&&player_transform_controller->active()},{"submitted",player_transform_controller&&player_transform_controller->result().submitted},{"model_changed",player_transform_controller&&player_transform_controller->result().model_changed},{"correlation",std::to_string(player_transform_controller?player_transform_controller->result().correlation:0)},{"model",std::to_string(player_transform_controller?player_transform_controller->result().confirmed_model:0)},{"physical_controls_verified",false},{"persona_changed",player_transform_controller&&player_transform_controller->result().persona_changed},{"story_identity_preserved",player_transform_controller&&player_transform_controller->result().story_identity_preserved},{"recreation_qualified",feature_qualification.player_recreation_verified},{"observation_qualified",feature_qualification.player_observation_verified},{"legacy_queue_qualified",feature_qualification.player_transform_verified},
            {"original_body_captured",player_transform_port&&player_transform_port->original_player().has_value()},{"original_body_available",player_transform_port&&player_transform_port->original_available()},{"original_body_preserved",player_transform_port&&player_transform_port->original_preserved()},{"original_body_reason",player_transform_port?player_transform_port->original_reason():std::string("Unavailable")},{"returning_original_body",player_transform_controller&&player_transform_controller->returning_existing()&&player_transform_controller->active()},{"owned_player_confirmed",player_transform_controller&&player_transform_controller->result().owned_player_confirmed},{"camera_matches_before",player_transform_controller&&player_transform_controller->result().camera_matches_before},{"camera_confirmation_observed",player_transform_controller&&player_transform_controller->result().camera_confirmation_observed},{"agreeing_reads",static_cast<int>(player_transform_controller?player_transform_controller->result().agreeing_reads:0)},{"original_model",std::to_string(player_transform_controller?player_transform_controller->result().original_model:0)},{"requested_model",std::to_string(player_transform_controller?player_transform_controller->result().requested_model:0)},
            {"observed_model",std::to_string(player_transform_controller?player_transform_controller->result().after.model:0)},{"current_actor_lo",std::to_string(player_transform_controller?player_transform_controller->result().current_actor.lo:0)},{"current_actor_hi",std::to_string(player_transform_controller?player_transform_controller->result().current_actor.hi:0)},
            {"before_persona",std::to_string(player_transform_controller?player_transform_controller->result().before.persona:0)},{"after_persona",std::to_string(player_transform_controller?player_transform_controller->result().after.persona:0)},
            {"player_index",static_cast<double>(player_transform_controller?player_transform_controller->result().before.player_index:0)},
            {"creation_phase",recreation.creation_phase},{"creation_message",recreation.creation_message},{"creation_busy",recreation.creation_busy},{"creation_submitted",recreation.creation_submitted},
            {"creation_resources_released",recreation.creation_resources_released},{"candidate_lo",std::to_string(recreation.candidate.lo)},{"candidate_hi",std::to_string(recreation.candidate.hi)},
            {"pose_drift_squared",recreation.pose_drift_squared},{"handoff_stage",recreation.handoff_stage},{"handoff_message",recreation.handoff_message},{"preparation_failure",recreation.preparation_failure},
            {"schedule_submitted",invocation.schedule_submitted},{"schedule_correlation",std::to_string(invocation.schedule_correlation)},{"schedule_state",static_cast<int>(invocation.schedule_state)},{"invocation_attempted",invocation.attempted},{"invocation_returned",invocation.returned},{"invocation_result",std::to_string(invocation.result)},{"player_predicate_observed",invocation.player_predicate_observed},{"player_predicate_value",invocation.player_predicate_value},{"candidate_kind_observed",invocation.candidate_kind_observed},{"candidate_is_ped",invocation.candidate_is_ped},{"invocation_stage",invocation.stage},{"invocation_message",invocation.message},
            {"message",player_transform_controller?player_transform_controller->result().message:"Unavailable"}}},
        {"stamina_refill",json::Value::Object{{"pending",trainer->cheats().stamina_refill_pending()},{"token",std::to_string(trainer->cheats().stamina_refill_result().token)},{"ok",trainer->cheats().stamina_refill_result().ok},{"message",trainer->cheats().stamina_refill_result().message}}},
        {"powers_kit",powers_kit_status()},
        {"control_hints",control_hints_status()},
        {"native_controls",json::Value::Object{{"prompt_registrations",std::move(prompt_registrations)},{"registration_observation_scope","Addon registration calls only; no native presentation/visibility readback"},{"code_verified",feature_qualification.native_prompts_verified},{"labels_verified",feature_qualification.native_prompt_labels_verified},{"requested",native_hints_requested},{"hint_requested_count",static_cast<int>(native_hint_bindings.size())},{"hint_registered_count",static_cast<int>(native_gameplay_prompts&&native_gameplay_prompts->visible()?native_gameplay_prompts->owned_count():0)},{"hint_owned_count",static_cast<int>(native_gameplay_prompts?native_gameplay_prompts->owned_count():0)},{"capacity",static_cast<int>(NativeGameplayPrompts::capacity)},{"visibility_verified",false},{"visibility_evidence","Requires live capture of the complete current native set"},{"cleanup_pending",native_gameplay_prompts&&native_gameplay_prompts->cleanup_pending()},{"reason",native_hints_reason}}},
        {"animal_combat",json::Value::Object{{"qualified",feature_qualification.animal_combat_verified},{"intent_pending",animal_combat_intent},{"native_attack_presses",static_cast<double>(animal_native_attack_presses)},{"phase",animal_combat?animal_combat_phase_name(animal_combat->status().phase):"unavailable"},{"submitted",animal_combat&&animal_combat->status().submitted},{"pending",animal_combat&&animal_combat->status().pending},{"task_status",animal_combat?animal_combat->status().task_status:-1},{"actor_lo",std::to_string(animal_combat?animal_combat->status().actor.lo:0)},{"actor_hi",std::to_string(animal_combat?animal_combat->status().actor.hi:0)},{"target_lo",std::to_string(animal_combat?animal_combat->status().target.lo:0)},{"target_hi",std::to_string(animal_combat?animal_combat->status().target.hi:0)},{"registered_observed",animal_combat&&animal_combat->status().registered_observed},{"action_task139_observed",animal_combat&&animal_combat->status().action_task139_observed},{"action_task139_active",animal_combat&&animal_combat->status().action_task139_active},{"action_task139_readback_available",animal_combat&&animal_combat->status().action_task139_readback_available},{"action_task139_sample_ms",static_cast<double>(animal_combat?animal_combat->status().action_task139_sample_ms:0)},{"melee_observed",animal_combat&&animal_combat->status().melee_observed},{"damage_observed",animal_combat&&animal_combat->status().damage_observed},{"health_before",static_cast<double>(animal_combat?animal_combat->status().health_before:0)},{"health_after",static_cast<double>(animal_combat?animal_combat->status().health_after:0)},{"terminal_confirmed",animal_combat&&animal_combat->status().terminal_confirmed},{"message",animal_combat?animal_combat->status().message:"Unavailable"},{"archived_pending",animal_combat_archived.pending},{"archived_message",animal_combat_archived.message}}},
        {"animal_attack",json::Value::Object{{"requested",animal_attack_requested},{"pending",animal_attack_requested||(animal_attack&&animal_attack->active())},{"eligible",animal_attack_available.load()},{ "hud_eligible",animal_hud_available.load()},{"active",animal_attack&&animal_attack->active()},{"submitted",animal_attack&&animal_attack->status().submitted},{"unknown",animal_attack&&animal_attack->status().unknown},{"melee_observed",animal_attack&&animal_attack->status().melee_observed},{"damage_observed",animal_attack&&animal_attack->status().damage_observed},{"input_action",static_cast<double>(animal_attack?animal_attack->status().input_action:0)},{"method",animal_attack&&animal_attack->status().direct_task?"direct-animal-task":"player-input"},{"task_status",animal_attack?animal_attack->status().task_status:7},{"health_before",animal_attack?std::to_string(animal_attack->status().health_before):"0"},{"health_after",animal_attack?std::to_string(animal_attack->status().health_after):"0"},{"message",animal_attack?animal_attack->status().message:"Unavailable"}}},
        {"camera_aim",camera_aim_status()},
        {"reticle_travel",reticle_debug_status()},
        {"lightning",lightning_status()},
        {"animal_intimidation",json::Value::Object{{"enabled",animal_intimidation&&animal_intimidation->enabled()},{"requested",animal_intimidation&&animal_intimidation->requested()},{"message",animal_intimidation?animal_intimidation->message():"Unavailable"}}},
        {"animal_input_probe",json::Value::Object{{"queued",animal_input_probe!=0},{"message",animal_input_probe_result}}},
        {"animal_targeting",json::Value::Object{{"candidates",static_cast<int>(animal_attack_target?animal_attack_target->candidates():0)},{"visibility_checks",static_cast<int>(animal_attack_target?animal_attack_target->visibility_checks():0)}}},
        {"animal_reactions",json::Value::Object{{"pending",animal_reaction_observing},{"available",animal_attack_target&&animal_attack_target->reactions().available},{"complete",animal_attack_target&&animal_attack_target->reactions().complete},{"truncated",animal_attack_target&&animal_attack_target->reactions().truncated},{"nearby",static_cast<int>(animal_attack_target?animal_attack_target->reactions().nearby:0)},{"fleeing",static_cast<int>(animal_attack_target?animal_attack_target->reactions().fleeing:0)},{"responding",static_cast<int>(animal_attack_target?animal_attack_target->reactions().responding:0)},{"message",animal_reaction_notice}}},
        {"nearby_doors",json::Value::Object{{"enabled",nearby_doors&&nearby_doors->enabled()},{"qualified",feature_qualification.nearby_doors_verified},{"message",nearby_doors?nearby_doors->message():"Unavailable"}}},
        {"invincibility_enabled",trainer->toggled("player.god")},
        {"never_wanted_enabled",trainer->toggled("wanted.never")},
        {"police_ignore_requested",trainer->toggled("wanted.never")||trainer->toggled("player.policeignore")},
        {"damage_allowed",damage?json::Value(*damage):json::Value{}},
        {"police_heat",json::Value::Object{{"scanning",heat.scanning!=0},{"level",int(heat.level)},{"records",int(heat.records)},{"cleared",int(heat.cleared)},{"top",int(heat.top)},{"outcome",int(heat.outcome)},{"scanned",std::to_string(heat.scanned)},{"serial",std::to_string(heat.serial)}}},
        {"power_crime",json::Value::Object{{"qualified",feature_qualification.power_crime_verified},{"pending",power_crime&&power_crime->active()},{"verified",power_crime&&power_crime->verified()},{"request_id",std::to_string(power_crime?power_crime->request_id():0)},{"explicit_level",power_crime&&power_crime->explicit_level_request()},{"requested_level",static_cast<int>(power_crime?power_crime->requested_level():0)},{"observed_level",static_cast<int>(power_crime?power_crime->observed_level():0)},{"message",power_crime?power_crime->message():"Unavailable"}}},
        {"power_contact",json::Value::Object{{"qualified",feature_qualification.power_contact_verified},{"message",power_contact?power_contact->message():"Unavailable"}}},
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
        {"replacement",json::Value::Object{{"selected",selected_replacement.id},{"label",selected_replacement.label},{"resolver_enabled",replacement_redirect},{"keep_selected_look_requested",keep_selected_look},{"vicki_preserve_clothes_qualified",composition_port&&composition_port->passive_replacement_qualified()},{"vicki_preserve_clothes_states_verified",selected_replacement.id=="vicki"&&mandy_clothes_verified},{"vicki_visual_verified",false},{"startup_pending",replacement_startup_pending},{"wardrobe_persistence_verified",persistence&&persistence->verified()},{"cinematic_coverage_verified",false}}},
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
        {"fitting",json::Value::Object{{"active",fitting.busy()},{"camera_samples",int(fitting.camera_samples)},{"camera_updates",int(fitting.camera_updates)},{"idle_samples",int(fitting.idle_samples)},{"preview",fitting.shown},{"focus",fitting.focus.id},{"source_held",fitting.provider},{"message",fitting.notice},{"live",trainer->toggled("wardrobe.live")}}},
        {"costume",preset_outfit_status()},
        {"mandy_with_clothes",json::Value::Object{{"candidate_available",composition_port&&composition_port->passive_mandy_qualified()},{"active",mandy_preflight_active||(mandy_clothes_job&&composition_controller->active())||(preset_outfit.active&&preset_outfit.carry)},{"message",mandy_clothes_message},{"states_verified",mandy_clothes_verified&&!(preset_outfit.active&&preset_outfit.carry)},{"visual_verified",false},{"resources_held",(mandy_clothes_job||mandy_preflight_active)&&((composition_assets&&composition_assets->held())||composition_controller->lease_held())},{"scope","Active logical Lucia only; fixed Mandy32 core plus exact retained current clothes/unknown/body details; scene coverage unverified"}}},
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
        {"replacement_source_reacquisition",json::Value::Object{{"waiting",mandy_outgoing_wait},{"held",(retained_assets&&retained_assets->held())||(replacement_reacquisition&&replacement_reacquisition->held())},{"missing_keys",std::move(outgoing_missing)},{"provider_state",replacement_reacquisition?replacement_reacquisition->provider_state():"unavailable"},{"last_provider_message",replacement_reacquisition?replacement_reacquisition->provider_diagnostic().message:"Unavailable"},{"last_native_task_status",replacement_reacquisition?static_cast<int>(replacement_reacquisition->provider_diagnostic().native_task_status):0},{"last_task_present",replacement_reacquisition&&replacement_reacquisition->provider_diagnostic().task_present},{"last_provider_held",replacement_reacquisition&&replacement_reacquisition->provider_diagnostic().held},{"message",replacement_reacquisition?replacement_reacquisition->message():"Unavailable"}}},
        {"composition_source",json::Value::Object{{"held",composition_assets&&composition_assets->held()},{"abi_bytes",composition_port&&composition_port->passive_qualified()?24:0},{"provider_message",composition_assets?composition_assets->message():"unavailable"},{"provider_status",composition_assets?static_cast<int>(composition_assets->last_status()):0},{"provider_task",composition_assets?std::to_string(composition_assets->task_object()):"0"},{"provider_low",composition_assets?std::to_string(composition_assets->source_descriptor().low):"0"},{"provider_high",composition_assets?std::to_string(composition_assets->source_descriptor().high):"0"}}},
        {"wardrobe_retained_ownership",json::Value::Object{{"targeted_parts",static_cast<int>(wardrobe_flow?wardrobe_flow->addon_parts():0u)},{"actual_player_parts",static_cast<int>(player_jason_wardrobe?player_jason_wardrobe->addon_parts():0u)},{"composition_parts",static_cast<int>(composition_session.addon_parts())},{"targeted_baseline",wardrobe_flow&&wardrobe_flow->has_baseline()},{"targeted_stage",wardrobe_flow?wardrobe_flow->stage():"unavailable"},{"targeted_message",wardrobe_flow?wardrobe_flow->message():"unavailable"},{"scope","Retained per-controller ownership claims; independent of last operation; a captured baseline does not establish that the current identity still permits Reset"}}},
        {"wardrobe_flow",json::Value::Object{{"active",!wardrobe_wait.expired()&&(wardrobe_runtime_active()||(wardrobe_provider_wrapped&&wardrobe_provider&&wardrobe_provider->active()))},{"cleanup_only",wardrobe_wait.expired()},{"stage",wardrobe_provider_wrapped&&wardrobe_provider&&!wardrobe_provider->dispatched()?wardrobe_provider->stage():wardrobe_runtime_stage()},{"message",wardrobe_provider_wrapped&&wardrobe_provider&&!wardrobe_provider->dispatched()?wardrobe_provider->message():wardrobe_runtime_message()},{"verified",wardrobe_provider_wrapped?wardrobe_provider->verified()&&wardrobe_provider_job_verified&&wardrobe_provider_intent_recorded:wardrobe_runtime_verified()},{"captured",wardrobe_runtime_captured()},{"addon_parts",static_cast<int>(wardrobe_runtime_addon_parts())},{"actor_acknowledged",composition_controller->actor_acknowledged()},{"recovery_pending",composition_controller->recovery_pending()},{"rollback_verified",composition_controller->rollback_verified()}}},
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
        {"wardrobe_gameplay",json::Value::Object{{"id",wardrobe_job_id},{"pending",wardrobe_gameplay_pending&&!wardrobe_wait.expired()},{"timed_out",wardrobe_wait.expired()},{"stage",wardrobe_provider_wrapped&&wardrobe_provider&&!wardrobe_provider->dispatched()?wardrobe_provider->stage():wardrobe_runtime_stage()},
            {"message",wardrobe_provider_wrapped&&wardrobe_provider&&!wardrobe_provider->dispatched()?wardrobe_provider->message():wardrobe_runtime_message()},{"confirmed",static_cast<int>(wardrobe_provider_wrapped&&!wardrobe_provider->verified()?0:wardrobe_runtime_confirmed())},{"verified",wardrobe_provider_wrapped?wardrobe_provider->verified()&&wardrobe_provider_job_verified&&wardrobe_provider_intent_recorded:wardrobe_runtime_verified()},
            {"resources_held",wardrobe_runtime_held()||(wardrobe_provider_wrapped&&wardrobe_provider->held())},{"provider_pending",wardrobe_provider_wrapped&&wardrobe_provider->active()},{"scope","Complete current identity/hair retained with registered clothing; cross-model fit remains unverified; inventory is not deleted"}}}};
}
// One script-thread deadline covers acquisition, application, acknowledgement,
// recovery and source release. Session-only NPC inspection has no pending work.
void check_wardrobe_wait(std::uint64_t now){
    const bool npc_work=npc_wardrobe&&(npc_wardrobe->active()||npc_wardrobe->held());
    const bool busy=wardrobe_gameplay_pending||mandy_clothes_job||npc_work||
        (persistence&&persistence->held())||appearance_busy_without_persistence(false);
    // Finite, ordered milestones. Never renew on a stage string or a poll.
    const unsigned step=fitting.busy()?(fitting.preparing?0u:fitting.draining?260u:1u+(fitting.batch?targeted_clothing->confirmed():0u)):
        preset_outfit.active?(preset_outfit.preparing?4u:5u+static_cast<unsigned>(preset_outfit.next)):
        mandy_clothes_job?(!mandy_preflight_active?3u:costume_switch.restoring?2u:mandy_outgoing_wait?0u:1u):
        wardrobe_gameplay_pending&&wardrobe_flow_job&&wardrobe_flow&&wardrobe_flow->active()?
            (flow_body_phase?260u:2u+(targeted_clothing?targeted_clothing->confirmed():0u)):
        wardrobe_gameplay_pending&&wardrobe_provider_job_finished?261u:
        wardrobe_gameplay_pending&&wardrobe_provider_dispatched?1u:0u;
    if(!wardrobe_wait.update(now,busy,step)){sync_appearance_gate();return;}
    std::string why="Clothing timed out after 5 seconds. Gameplay unlocked. Clothing cleanup continues";
    deferred_travel.reset();costume_switch.redress=false;
    if(mandy_preflight_active)mandy_preflight_cancel=true;
    if(costume_switch.restoring&&costume_switch.original)costume_switch.original->cancel();
    if(mandy_clothes_job){mandy_clothes_verified=false;mandy_clothes_message=why;replacement_startup_retried=true;}
    if(preset_outfit.active){
        auto& run=preset_outfit;
        run.timed_out=true;run.refused+=run.preset->pieces.size()-run.next;
        why=std::string(run.preset->name)+" incomplete ("+std::to_string(run.worn)+"/"+std::to_string(run.preset->pieces.size())+"). "+why;
        run.results.push_back(why);
        if(run.carry){mandy_clothes_verified=false;mandy_clothes_message=why;}
    }
    if(wardrobe_gameplay_pending){
        if(persistence)persistence->user_failed(wardrobe_intent_epoch,now);
        if(wardrobe_provider_wrapped&&wardrobe_provider)wardrobe_provider->cancel(now);
        if(wardrobe_flow_job&&player_jason_job)player_jason_wardrobe->cancel();
        else if(wardrobe_flow_job&&wardrobe_flow)wardrobe_flow->cancel();
        if(wardrobe_model_job){
            WardrobeReply reply;reply.status=WardrobeStatus::Failed;reply.ok=false;reply.message=why;
            trainer->receive_wardrobe(std::move(reply),wardrobe_job.revision);
        }
        reply_outbox->publish_wardrobe_result(json::dump(json::Value::Object{{"id",wardrobe_job_id},{"ok",false},{"completed",true},
            {"operation",wardrobe_operation(wardrobe_job.operation)},{"message",why},{"source_resources_held",true},
            {"applied_verified",false},{"confirmed",0},{"identity_preserved",false},{"workflow",true}})+'\n');
        native_menu_commands.complete_owned(NativeCommandOwner::Wardrobe,wardrobe_job_id,false,false,why);
    }
    if(native_operation_owner&&native_operation_owner->owner==NativeCommandOwner::Appearance)
        native_menu_commands.complete_owned(NativeCommandOwner::Appearance,native_operation_owner->token,false,false,why);
    if(fitting.busy()){
        log("Wardrobe timeout at "+fitting.requested+" / "+clothing_leaf->stage()+" / "+targeted_clothing->message());
        fitting.expired=true;fitting.commit.clear();
        if(fitting.batch&&targeted_clothing->active())targeted_clothing->cancel();
    }
    if(npc_work)npc_wardrobe->cancel();
    if(clothing_leaf&&clothing_leaf->active())clothing_leaf->cancel();
    if(composition_controller&&composition_controller->active())composition_controller->cancel();
    if(garments&&garments->active())garments->cancel(now);
    if(body_detail&&body_detail->active())body_detail->cancel(now);
    if(preview->active())preview->cancel(now);
    if(selective->active())selective->cancel(now);
    if(persistence&&persistence->held())persistence->timeout(now);
    sync_appearance_gate();trainer->set_message(why);log(why);publish_ui(UiCommit::Status,status());
}
void advance_clothing(std::uint64_t now){
    static std::string previous_provider;
    if(composition_assets&&composition_assets->message()!=previous_provider){previous_provider=composition_assets->message();log("Source provider: "+previous_provider);}
    const auto prior_mandy=mandy_clothes_message;advance_mandy_preflight(now);
    if(wardrobe_provider_wrapped&&wardrobe_provider){
        wardrobe_provider->advance(now,user_intent_epoch);
        if(!wardrobe_wait.expired()&&wardrobe_provider->ready()&&!wardrobe_provider_dispatched){
            bool same=true;if(wardrobe_job.operation==WardrobeOperation::Apply||wardrobe_job.operation==WardrobeOperation::Preview){std::vector<CompositionChoice> fresh;std::string why;same=garment_catalog.composition_choices(wardrobe_job,registered_clothing_policy,fresh,why,false,current_wardrobe_body())&&fresh.size()==wardrobe_provider->choices().size();
                if(same)for(std::size_t i=0;i<fresh.size();++i){const auto& a=fresh[i];const auto& b=wardrobe_provider->choices()[i];same&=a.key==b.key&&a.state==b.state&&a.category==b.category&&a.enabled==b.enabled;}}
            const auto started=same?start_composition(wardrobe_job,&wardrobe_provider->choices()):ActionResult{false,"Captured clothing metadata/ownership changed during source preparation"};
            wardrobe_provider_dispatched=started.ok;wardrobe_provider->dispatched(started.ok,now);
        }
    }
    refresh_wardrobe_recovery_readiness();
    garments->advance(now);const auto previous=wardrobe_runtime_message();composition_controller->advance(now);if(clothing_leaf&&!(targeted_clothing&&targeted_clothing->active()))clothing_leaf->advance(now);if(targeted_clothing)targeted_clothing->advance(now);if(wardrobe_flow)wardrobe_flow->advance(now);if(player_jason_wardrobe)player_jason_wardrobe->advance(now);advance_preset_outfit();sync_appearance_gate();
    if(mandy_clothes_job&&!mandy_preflight_active){mandy_clothes_message=composition_controller->message();
        const bool recipe_done=!composition_controller->active()&&!composition_controller->lease_held()&&!composition_controller->recovery_pending();
        if(recipe_done&&retained_assets->held()&&!retained_assets->release(now))return;
        bool outgoing_done=!replacement_reacquisition||!replacement_reacquisition->held();
        if(recipe_done&&!outgoing_done){outgoing_done=replacement_reacquisition->release(now);if(!outgoing_done)mandy_clothes_message="Appearance recipe finished; draining the separately owned outgoing provider";}
        if(recipe_done&&outgoing_done){mandy_clothes_verified=!wardrobe_wait.expired()&&composition_controller->states_verified()&&!composition_controller->lease_held();mandy_clothes_job=false;if(mandy_clothes_verified){const bool had_previous=!replacement_verified_source_parts.empty();confirmed_salon_hair.reset();replacement_verified_source_parts=replacement_source_parts;if(pending_replacement_profile){
                if(had_previous&&pending_replacement_profile->model!=selected_replacement.model)
                    costume_switch.previous=selected_replacement;
                selected_replacement=*pending_replacement_profile;
                verified_providers[selected_replacement.model]=selected_replacement;
            }
            pending_replacement_profile.reset();
            const bool stock=selected_replacement.id=="lucia";
            if(stock||!mandy_preflight_before||!outgoing_details(*mandy_preflight_before))replacement_details={};
            if(!stock&&mandy_preflight_before)remember_details(replacement_details,*mandy_preflight_before,replacement_source_parts);
            replacement_details_owner=stock?std::nullopt:mandy_preflight_before;
            // Check actual post-release rows independently of the saved intent,
            // which still describes the last replacement after returning to stock.
            if(const auto live=composition_port->capture_owned_sources();live&&mandy_preflight_before&&same_subject(*live,*mandy_preflight_before)){
                unsigned extras=0,cosmetics=0;
                for(const auto& part:live->parts){
                    const bool supplied=std::any_of(replacement_source_parts.begin(),replacement_source_parts.end(),
                        [&](const auto& item){return composition_row(item)==composition_row(part);});
                    if(part.kind==CompositionKind::Unknown&&!supplied)++extras;
                    if(part.category==0x8cbffd53||part.category==0x9f7ce58f||part.category==0x83973cba){
                        ++cosmetics;
                        log("Cosmetic check "+selected_replacement.label+" category="+std::to_string(part.category)+" provider_match="+std::to_string(supplied));
                    }
                }
                log("Appearance check "+selected_replacement.label+" cosmetics="+std::to_string(cosmetics)+" retained_unknown="+std::to_string(extras)+" actor_rows="+std::to_string(live->parts.size()));
            }
            trainer->set_restored_lucia(stock);
            if(persistence)persistence->replacement_profile(selected_replacement.model,selected_replacement.expected_descriptor(),replacement_source_parts);
            // A bed interaction can also drop shoes. Never record that transient
            // outfit as a successful user selection or reset the retry budget.
            if(!stock&&!automatic_face_source)record_appearance_intent(keep_intent_epoch,true);
            const auto kept=keep_look_policy(!stock,false);
            if(stock&&kept.ok)mandy_clothes_message="Lucia restored with current clothes. Keep selected look is off";
            trainer->set_message(stock&&kept.ok?mandy_clothes_message:kept.message);
            log(kept.message);
            replacement_startup_redirect=false;}else{pending_replacement_profile.reset();trainer->set_number("replacement.model",selected_replacement.id=="vicki"?1:0);if(persistence&&!automatic_face_source)persistence->user_failed(keep_intent_epoch,now);}
            automatic_face_source.reset();
            // Right after catalogue release the world is still settling and the
            // host can refuse before queueing anything; that one case is retried once.
            if(std::exchange(replacement_startup_watch,false)&&!mandy_clothes_verified&&!replacement_startup_retried&&now<replacement_startup_until&&composition_controller->message()=="Whole-recipe replacement refused before enqueue"){
                replacement_startup_retried=true;replacement_startup_pending=true;replacement_startup_poll=now+3000;
                log("Startup replacement was refused before anything was queued; trying once more");}}}
    if(costume_switch.redress&&!mandy_clothes_job&&!mandy_preflight_active){
        costume_switch.redress=false;
        const auto current=composition_port->capture_owned_sources();
        if(current&&mandy_preflight_before&&same_subject(*current,*mandy_preflight_before)&&
           keep_intent_epoch==user_intent_epoch&&mandy_clothes_verified&&persistence&&persistence->matches_selected_core(*current)){
            user_intent_epoch=persistence->user_requested();
            const auto next=start_preset_outfit(costume_switch.preset->id);
            persistence->user_result(user_intent_epoch,next.ok,now);
            preset_outfit.carry=next.ok;mandy_clothes_message=next.message;
            if(!next.ok)mandy_clothes_verified=false;
        }else{
            mandy_clothes_verified=false;mandy_clothes_message+=". Colossus not reapplied because the selected appearance could not be verified";
        }
    }
    if(prior_mandy!=mandy_clothes_message){trainer->set_message(mandy_clothes_message);log(mandy_clothes_message);publish_ui(UiCommit::Status,status());}
    if(previous!=wardrobe_runtime_message()){trainer->set_message(wardrobe_runtime_message());log(wardrobe_runtime_message());publish_ui(UiCommit::Status,status());}
    if(wardrobe_gameplay_pending&&!wardrobe_runtime_active()&&!composition_controller->active()){
        if(wardrobe_provider_wrapped){
            if(!wardrobe_provider_dispatched){if(wardrobe_provider->active()||wardrobe_provider->held())return;}
            else if(!wardrobe_provider_job_finished){
                if(wardrobe_runtime_held())return;
                const bool reset_recovered=wardrobe_job.operation==WardrobeOperation::Reset&&wardrobe_runtime_stage()=="rolled-back";
                wardrobe_provider_job_verified=!wardrobe_wait.expired()&&(wardrobe_runtime_verified()||reset_recovered);
                // Snapshot the successful explicit choice while metadata is held;
                // failure leaves old intent suspended, never silently adopted.
                if(wardrobe_provider_job_verified&&!wardrobe_wait.expired())wardrobe_provider_intent_recorded=record_appearance_intent(wardrobe_intent_epoch,false);
                wardrobe_provider->job_finished(wardrobe_provider_job_verified,now);wardrobe_provider_job_finished=true;
            }
            if(wardrobe_provider->active()||wardrobe_provider->held())return;
        }
        const auto message=wardrobe_provider_wrapped&&wardrobe_provider_job_verified&&!wardrobe_provider_intent_recorded?std::string("Clothing applied, but chosen-intent capture failed; automatic preservation remains suspended"):wardrobe_provider_wrapped?wardrobe_provider->message():wardrobe_runtime_message();const auto current=wardrobe_provider_wrapped?composition_port->observe_selected():composition_port->capture();
        const bool recovered_reset=wardrobe_job.operation==WardrobeOperation::Reset&&wardrobe_runtime_stage()=="rolled-back";
        const bool verified=!wardrobe_wait.expired()&&(wardrobe_provider_wrapped?wardrobe_provider_job_verified&&wardrobe_provider_intent_recorded&&wardrobe_provider->verified():(wardrobe_runtime_verified()||recovered_reset)&&!wardrobe_runtime_held());
        if(!wardrobe_flow_job&&!wardrobe_leaf_job&&wardrobe_plan&&current)composition_session.completed(*wardrobe_plan,*current,verified);
        WardrobeReply reply;reply.ok=verified;reply.status=reply.ok?WardrobeStatus::Available:WardrobeStatus::Failed;reply.message=message;reply.caps=current_wardrobe_caps(wardrobe_job.source);reply.summary={reply.message,"All nonclothing identity/unknown parts are retained; only qualified addon-added native body parts can be removed by Reset; visual garment fit remains unverified."};
        if(wardrobe_wait.expired()){
            wardrobe_gameplay_pending=false;wardrobe_provider_wrapped=false;
            native_menu_commands.complete_owned(NativeCommandOwner::Wardrobe,wardrobe_job_id,false,!wardrobe_runtime_held(),"Timed out. No clothing change confirmed");
            return;
        }
        if(wardrobe_model_job)trainer->receive_wardrobe(std::move(reply),wardrobe_job.revision);wardrobe_gameplay_pending=false;
        if(!wardrobe_provider_wrapped){if(verified)record_appearance_intent(wardrobe_intent_epoch,false);else if(persistence)persistence->user_failed(wardrobe_intent_epoch,now);}
        else if(!wardrobe_provider_job_verified&&persistence)persistence->user_failed(wardrobe_intent_epoch,now);
        reply_outbox->publish_wardrobe_result(json::dump(json::Value::Object{{"id",wardrobe_job_id},{"ok",verified},{"completed",true},{"operation",wardrobe_operation(wardrobe_job.operation)},
            {"message",message},{"source_resources_held",wardrobe_provider_wrapped&&wardrobe_provider->held()},{"applied_verified",wardrobe_provider_wrapped?wardrobe_provider_job_verified:verified},{"confirmed",verified?static_cast<int>(wardrobe_runtime_confirmed()):0},{"identity_preserved",verified},{"workflow",true},{"addon_parts",static_cast<int>(wardrobe_runtime_addon_parts())}})+'\n');
        native_menu_commands.complete_owned(NativeCommandOwner::Wardrobe,wardrobe_job_id,verified,!wardrobe_runtime_held()&&!(wardrobe_provider_wrapped&&wardrobe_provider->held()),message);
        wardrobe_provider_wrapped=false;publish_ui(UiCommit::Status,status());
    }
}
void advance_body_detail(std::uint64_t now){const auto previous=body_detail->message();const bool was_active=body_detail->active();body_detail->advance(now);sync_appearance_gate();if(previous!=body_detail->message()||(was_active&&!body_detail->active())){observe_body_detail();if(was_active&&!body_detail->active()&&body_detail->states_verified()&&!wardrobe_gameplay_pending)record_appearance_intent(body_intent_epoch,false);trainer->set_message(body_detail->message());log("Body detail: "+body_detail->message());publish_ui(UiCommit::Status,status());}}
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
bool host_settings_open();
ActionResult queue_animal_combat_intent(std::uint64_t now,std::uint64_t delay);
std::string diagnostic_spawned_combat_blocker(const SandboxSubject& expected,std::uint64_t correlation){
    if(!diagnostic_action_lease.enabled()||!feature_qualification.animal_combat_verified||!trainer->toggled("settings.experimental"))return "Private owned-spawn animal diagnostic is disabled";
    if(!sandbox_spawner||sandbox_spawner->busy()||!sandbox_port||!story_power_protection)return "Owned spawn or protection inspection is unavailable";
    const auto& result=sandbox_spawner->result();
    if(!result.ok||result.pending||!result.resources_released||result.entity_quarantined||result.correlation!=correlation||!sandbox_same(result.entity,expected.entity)||!sandbox_owned_entities.contains({expected.entity.lo,expected.entity.hi}))return "Last successful owned NPC spawn changed or is not ready";
    if(expected.process!=sandbox_process_token)return "Spawn belongs to another process";
    const auto fresh=sandbox_port->inspect(expected.entity),actor=sandbox_port->current();
    if(!fresh||!actor||fresh->process!=expected.process||fresh->model!=expected.model||sandbox_same(fresh->entity,actor->entity)||sandbox_distance(fresh->position,actor->position)>144.f)return "Captured NPC or current player changed, or NPC is beyond12 metres";
    if(const auto why=story_power_protection->block_reason(*fresh);!why.empty())return why;
    if(!native->call("IS_ENTITY_A_PED",{expected.entity.lo,expected.entity.hi})[0]||native->call("IS_PED_A_PLAYER",{expected.entity.lo,expected.entity.hi})[0]||native->call("NETWORK_GET_ENTITY_IS_NETWORKED",{expected.entity.lo,expected.entity.hi})[0]||!native->call("GET_ENTITY_HEALTH",{expected.entity.lo,expected.entity.hi})[0])return "Owned target is not a local living non-player NPC";
    return {};
}
bool diagnostic_camera_motion_idle(bool allow_addon_menu=false){
    return trainer&&(allow_addon_menu||!trainer->open())&&!host_settings_open()&&!appearance_busy()&&!wardrobe_gameplay_pending&&
        !trainer->travel().active()&&!deferred_travel&&(!reticle_travel||!reticle_travel->active())&&
        !trainer->features().active()&&!trainer->vehicle_control_pending()&&
        (!diagnostic_camera_aim||!diagnostic_camera_aim->active())&&(!sandbox_controller||!sandbox_controller->active())&&
        !sandbox_hotkeys.armed()&&!area_power_active()&&(!air_steering_controller||!air_steering_controller->enabled())&&
        (!vehicle_hop_controller||!vehicle_hop_controller->active())&&(!player_transform_controller||!player_transform_controller->active());
}
ActionResult ui_action(const json::Value& q) {
    const auto action=field(q,"action"),value=field(q,"value");
    if(const auto* expected=q.get("expected_actor")){
        if(action!="activate"||value!="player.heal"||!feature_qualification.native_profile_verified||!native->available("PLAYER_PED_ID"))return {false,"Actor precondition is unavailable for this action"};
        const auto actor=slot_value<Entity>(native->call("PLAYER_PED_ID",{}));
        if(!trainer->health_observation_matches(actor,field(*expected,"low"),field(*expected,"high"),field(*expected,"revision")))
            return {false,"Player changed since SDK observation; no health mutation was submitted"};
    }
    if(action=="activate"&&value=="tests.police.cancel"){
        police_response.cancel();return {true,police_response.message()};
    }
    constexpr std::string_view incident="tests.police.incident.";
    if(action=="activate"&&value.starts_with(incident)){
        const bool ok=police_response.probe(police_observation,*native,host,feature_qualification,GetTickCount64(),
            diagnostic_action_lease.enabled()&&!trainer->open()&&!host_settings_open(),
            value.substr(incident.size()),[&](const char* id){return trainer->toggled(id);});
        return {ok,police_response.message()};
    }
    constexpr std::string_view witness="tests.police.witness.";
    if(action=="activate"&&value.starts_with(witness)){
        const bool ok=police_response.arm(police_observation,GetTickCount64(),
            diagnostic_action_lease.enabled()&&!trainer->open()&&!host_settings_open()&&feature_qualification.animal_combat_verified,
            value.substr(witness.size()));
        return {ok,police_response.message()};
    }
    if(action=="activate"&&value=="tests.police.observe"){
        if(police_response.active())return {false,"Close the witness window before starting another observation"};
        const bool ok=police_observation.capture(*native,host,feature_qualification,GetTickCount64(),
            diagnostic_action_lease.enabled()&&!trainer->open()&&!host_settings_open(),
            [&](const char* id){return trainer->toggled(id);});
        return {ok,police_observation.message()};
    }
    refresh_wardrobe_recovery_readiness();
    // Capability display work belongs to an actual UI request, not idle gameplay.
    // Backend actions still perform their own fresh process/native checks.
    if(!wardrobe_gameplay_pending)trainer->update_wardrobe_caps(current_wardrobe_caps(trainer->wardrobe().source()));
    if(action=="activate"&&value=="tests.animal.attack_spawned"){
        if(!diagnostic_action_lease.enabled()||!animal_combat||!animal_combat->eligible()||!animal_attack||animal_attack->active()||animal_attack_requested||animal_reaction_observing||animal_combat_intent||animal_combat->active())return {false,"Private owned-spawn attack requires an idle qualified animal context"};
        if(!sandbox_spawner||sandbox_spawner->busy()||!sandbox_port)return {false,"No completed owned NPC spawn is available"};
        const auto result=sandbox_spawner->result();const auto target=sandbox_port->inspect(result.entity);
        if(!target)return {false,"The last spawned NPC cannot be freshly inspected"};
        if(const auto why=diagnostic_spawned_combat_blocker(*target,result.correlation);!why.empty())return {false,why};
        const auto queued=queue_animal_combat_intent(GetTickCount64(),250);
        if(!queued.ok)return queued;
        animal_combat_spawned_target=*target;animal_combat_spawned_correlation=result.correlation;trainer->show(false);
        return {true,"One attack queued against the last verified owned NPC; resume250ms before dispatch"};
    }
    if(action=="activate"&&(value=="tests.animal.native_attack"||value=="tests.animal.native_melee"||value=="tests.animal.native_fire"||value=="tests.animal.native_hold_on")){
        if(!diagnostic_action_lease.enabled()||!animal_combat||!animal_combat->active()||!animal_attack||animal_attack->active()||animal_input_probe)return {false,"Native input probe requires an idle input pulse and an active animal combat context"};
        const auto actor=slot_value<Entity>(native->call("PLAYER_PED_ID",{}));
        if(!sandbox_same(actor,animal_combat->status().actor)||!native->call("IS_PED_IN_MELEE_COMBAT",{actor.lo,actor.hi})[0])return {false,"Wait for the captured animal's original melee context before probing input"};
        animal_input_probe_actor=actor;animal_input_probe_model=native->call("GET_ENTITY_MODEL",{actor.lo,actor.hi})[0];
        const auto control=value=="tests.animal.native_fire"?"INPUT_MELEE_FIRE":value=="tests.animal.native_hold_on"?"INPUT_MELEE_ATTACK_HOLD_ON":value=="tests.animal.native_melee"?"INPUT_MELEE_ATTACK":"INPUT_ATTACK";
        animal_input_probe=static_cast<std::uint32_t>(engine_hash(control));animal_input_probe_after=0;
        // This handler already runs on the owning script thread. The next loop
        // dispatch rechecks actor/model/melee; an added250ms wait can outlive
        // the actual short player melee context. Zero also avoids comparing
        // this callback's fresh clock with the loop's earlier sampled now.
        animal_input_probe_result="One qualified native input probe queued; no OS input or melee-action key is synthesized";return {true,animal_input_probe_result};
    }
    if(diagnostic_camera_wake&&diagnostic_camera_wake->active()&&action=="activate")return {false,"Camera input cleanup is finishing; no competing action submitted"};
    if(value.starts_with("tests.camera.")){
        if(!diagnostic_action_lease.enabled())return {false,"Camera acceptance controls are disabled in this session"};
        if(action=="set"){
            const auto* n=q.get("number");const auto v=n?n->number(-1e300):-1e300;
            const bool z=value=="tests.camera.z";const auto bound=z?telekinesis_world_z:telekinesis_world_xy;
            if(!n||!std::isfinite(v)||std::abs(v)>=bound)return {false,"Camera target coordinate is outside the supported world"};
            if((diagnostic_camera_aim&&diagnostic_camera_aim->active())||(diagnostic_camera_wake&&diagnostic_camera_wake->active()))return {false,"Previous camera request is still pending; no new target staged"};
            if(value=="tests.camera.x")diagnostic_camera_target.x=static_cast<float>(v);
            else if(value=="tests.camera.y")diagnostic_camera_target.y=static_cast<float>(v);
            else if(z)diagnostic_camera_target.z=static_cast<float>(v);
            else return {false,"Unknown camera acceptance coordinate"};
            return {true,"Camera target staged; no camera or player movement requested"};
        }
        if(action=="activate"&&value=="tests.camera.wake"){
            if(!diagnostic_camera_wake||!diagnostic_camera_motion_idle(true))return {false,"Finish current camera, travel or player work before waking the camera"};
            trainer->show(false);const auto okay=diagnostic_camera_wake->begin(GetTickCount64(),diagnostic_action_lease.enabled(),diagnostic_camera_motion_idle());
            return {okay,diagnostic_camera_wake->result().message};
        }
        if(action=="activate"&&value=="tests.camera.aim"){
            if(!diagnostic_camera_aim||trainer->travel().active()||deferred_travel||(reticle_travel&&reticle_travel->active())||
               appearance_busy()||wardrobe_gameplay_pending||(sandbox_controller&&sandbox_controller->active())||area_power_active()||
               (player_transform_controller&&player_transform_controller->active()))return {false,"Finish current camera, travel or player work before aiming"};
            trainer->show(false);const auto okay=diagnostic_camera_aim->begin(diagnostic_camera_target,GetTickCount64());
            return {okay,diagnostic_camera_aim->result().message};
        }
        return {false,"Unknown camera acceptance action"};
    }
    if(action=="open"){trainer->show(true);return {true,"Menu opened"};}
    if(action=="close"){trainer->show(false);return {true,"Menu closed"};}
    if(action=="page")return {trainer->set_page(value),"Page selection: "+value};
    if(action=="search"&&trainer->page()=="wardrobe.search")return trainer->search_items(value);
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
        if(field(q,"action")=="activate"&&(field(q,"value")=="tests.bed.capture"||field(q,"value")=="tests.bed.sit")){
            static BedObservation::Seat seat{};
            const bool ready=native&&!launch_catalog_inputs.blocked()&&feature_qualification.native_profile_verified&&feature_qualification.player_observation_verified;
            if(!ready)seat={};
            json::Value data=ready?BedObservation(*native).test(seat,field(q,"value")=="tests.bed.capture",GetTickCount64()):json::Value(json::Value::Object{{"error","Waiting for qualified gameplay"}});
            publish_ui(UiCommit::Reply,json::Value::Object{{"id",id},{"ok",!data.get("error")},{"pending",false},{"completed",true},{"message","One-shot story interaction test"},{"result",data}});
            return;
        }
        constexpr std::string_view live_prefix="tests.live.";
        if(field(q,"action")=="activate"&&field(q,"value").starts_with(live_prefix)){
            json::Value data;
            try{
                if(!native||launch_catalog_inputs.blocked()||!feature_qualification.native_profile_verified||
                   !feature_qualification.player_observation_verified)throw std::runtime_error("Waiting for qualified gameplay");
                const auto config=json::parse(read_file(home/L"live-test.private.json",262144),262144);
                if(field(config,"pid")!=std::to_string(GetCurrentProcessId())||field(config,"created")!=std::to_string(process_creation_token()))
                    throw std::runtime_error("Live tests are disabled for this process");
                auto spec=json::parse(field(q,"value").substr(live_prefix.size()),1024);
                if(trainer->switching_story()&&field(spec,"op")!="stop"&&field(spec,"op")!="status")
                    throw std::runtime_error("Wait for the character switch");
                if(field(spec,"op")=="native"&&!std::filesystem::exists(home/L"gtamcp.active"))
                    throw std::runtime_error("Enable GTAMCP in the launcher");
                data=live_game.command(*native,spec,config,GetTickCount64());
            }catch(const std::exception& e){data=json::Value::Object{{"error",e.what()}};}
            publish_ui(UiCommit::Reply,json::Value::Object{{"id",id},{"ok",!data.get("error")},{"pending",false},{"completed",true},{"message","Live game test"},{"result",data}});
            return;
        }
        constexpr std::string_view seat_prefix="tests.bed.position.";
        if(field(q,"action")=="activate"&&field(q,"value").starts_with(seat_prefix)){
            json::Value data=json::Value::Object{{"error","Seat test unavailable"}};
            if(native&&!launch_catalog_inputs.blocked()&&feature_qualification.native_profile_verified&&
               feature_qualification.player_observation_verified&&!trainer->switching_story()){
                try{
                    auto spec=json::parse(field(q,"value").substr(seat_prefix.size()),512);
                    data=BedObservation(*native).position_test(spec);
                }catch(const std::exception&){data=json::Value::Object{{"error","Malformed seat test"}};}
            }
            publish_ui(UiCommit::Reply,json::Value::Object{{"id",id},{"ok",!data.get("error")},{"pending",false},{"completed",true},{"message","Recorded seat test"},{"result",data}});
            return;
        }
        if(field(q,"action")=="status"&&field(q,"value")=="bed.observe"){
            const bool ready=native&&!launch_catalog_inputs.blocked()&&feature_qualification.native_profile_verified&&feature_qualification.player_observation_verified;
            json::Value data=ready?BedObservation(*native).capture(true):json::Value(json::Value::Object{{"error","Waiting for qualified gameplay"}});
            publish_ui(UiCommit::Reply,json::Value::Object{{"id",id},{"ok",!data.get("error")},{"pending",false},{"completed",true},{"message","Read-only story interaction sample"},{"result",data}});
            return;
        }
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
        if(!out.ok||feature=="sandbox.observe"||feature.starts_with("tests.police."))pending_action=false;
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
    if(runtime_settings.load())return true;
    const auto window=GetForegroundWindow();DWORD pid{};
    if(!window||!GetWindowThreadProcessId(window,&pid)||pid!=GetCurrentProcessId())return false;
    return GetPropW(window,L"ProjectMandy.SettingsOpen")!=nullptr;
}
// The process whose window has keyboard focus. A private agent-play session
// (live PAD input under the diagnostic lease, never a public release) counts
// as focused, so its pad steps reach the powers without desktop focus.
DWORD keyboard_process(){
    DWORD pid{};if(const auto window=GetForegroundWindow())GetWindowThreadProcessId(window,&pid);return pid;
}
DWORD focused_process(){
    static const bool agent_play=!replacement_setting(L"LARP_INPUT_LIVE").empty()&&replacement_setting(L"PROJECTMANDY_DIAGNOSTIC_ACTION_LEASE")==L"1"&&replacement_setting(L"PROJECTMANDY_PUBLIC_RELEASE")!=L"1";
    if(agent_play)return GetCurrentProcessId();
    return keyboard_process();
}
std::uint64_t current_power_dispatch_delay(std::uint64_t now){
    DWORD foreground{};foreground=focused_process();
    const bool ready=trainer&&sandbox_hotkeys.armed()&&sandbox_hotkeys_enabled.load()&&!launch_catalog_inputs.blocked()&&!menu_input.blocks_game(now)&&(!native_trainer_enabled||native_input_mode.load()==0);
    return power_dispatch_delay(physical_power_dispatch,foreground==GetCurrentProcessId(),ready,!trainer||trainer->open(),host_settings_open());
}
void reset_animal_combat(){
    if(animal_combat)animal_combat_archived=animal_combat->status();
    animal_combat=std::make_unique<AnimalCombat>(*native,[]{return AnimalCombatProfile{
        sandbox_process_token,
        feature_qualification.native_profile_verified&&feature_qualification.animal_combat_verified&&feature_qualification.animal_attack_verified&&host&&!host->is_blocked(),
        feature_qualification.animal_combat_verified,
        [](std::uint64_t key){return feature_qualification.animal_loadout_verified&&feature_qualification.animal_loadouts.contains(key);},
        [](std::uint64_t key){return feature_qualification.animal_loadout_verified&&feature_qualification.animal_loadouts.contains(key)&&direct_animal_melee_candidate(key);}};});
}
ActionResult queue_animal_charge(std::uint64_t now,std::uint64_t delay=0){
    if(!animal_attack||!animal_attack->eligible()||!feature_qualification.animal_combat_verified||!feature_qualification.animal_attack_verified||!trainer->toggled("settings.experimental"))return {false,"The current animal charge contract is unavailable"};
    if(animal_attack->active()||animal_attack_requested||(animal_combat&&animal_combat->active())||animal_combat_intent||animal_reaction_observing)return {false,"The current animal action is still finishing; no second charge queued"};
    if(launch_catalog_inputs.blocked()||host_settings_open()||sandbox_hotkeys.armed()||(sandbox_controller&&sandbox_controller->active())||area_power_active()||(player_transform_controller&&player_transform_controller->active())||trainer->travel().active()||appearance_busy()||wardrobe_gameplay_pending)return {false,"Finish the current player operation and holster powers before charging"};
    animal_charge_actor=slot_value<Entity>(native->call("PLAYER_PED_ID",{}));
    animal_charge_model=native->call("GET_ENTITY_MODEL",{animal_charge_actor.lo,animal_charge_actor.hi})[0];
    if(!animal_charge_actor||!animal_charge_model)return {false,"The current animal is unavailable"};
    animal_charge_process=sandbox_process_token;animal_attack_resume_at=now+delay;animal_attack_requested=true;
    return {true,"Charge queued once; resume gameplay to execute"};
}
ActionResult queue_animal_combat_intent(std::uint64_t now,std::uint64_t delay=0){
    if(!animal_combat||!animal_combat->eligible())return {false,"The current animal combat contract is unavailable"};
    if(animal_combat->active()||animal_combat_intent)return {false,"The current attack is still finishing; no second attack queued"};
    animal_combat_spawned_target.reset();animal_combat_spawned_correlation=0;
    animal_combat_intent_actor=slot_value<Entity>(native->call("PLAYER_PED_ID",{}));
    animal_combat_intent_model=native->call("GET_ENTITY_MODEL",{animal_combat_intent_actor.lo,animal_combat_intent_actor.hi})[0];
    animal_combat_intent=true;animal_combat_intent_after=now+delay;animal_combat_intent_until=now+delay+2000;
    return {true,"Attack queued once; finding a visible nearby target"};
}
NativePromptContextHooks native_prompt_context_hooks(){
 return {
  [](std::uint32_t program){return host_script_context_available(host)&&host->script_context_enter(program)==0;},
  []{if(host_script_context_available(host))host->script_context_leave();},
  []()->std::optional<ScriptResourceOwnerObservation>{
   if(!host_owner_tick_available(host)||host->script_owner_tick()!=0||!native||!native->checked_calls_available())return {};
   const auto id=native->checked_call("GET_ID_OF_THIS_THREAD",{});
   if(id.state!=NativeCallState::Returned||!id.values[0]||id.values[0]>UINT32_MAX)return {};
   return read_script_resource_owner([](std::uint64_t address,void* out,std::size_t size){SIZE_T read{};return ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<const void*>(address),out,size,&read)!=0&&read==size;},feature_qualification.title_base,static_cast<std::uint32_t>(id.values[0]));
  }
 };
}
// A short arm reach toward a power's target through the game's own IK.
// SET_IK_TARGET: player, part (3 left arm, 4 right arm), target entity (none
// means a world point), bone (<= 0: none), offset, flags, blend in/out ms.
struct PowerGesture {std::uint64_t until{};Vec3 target{};bool slam{};Entity ped{};} power_gesture;
ActionResult start_power_gesture(bool slam,std::uint64_t now){
 if(!trainer||!trainer->toggled("gesture.enabled"))return {false,"Power gestures are off"};
 if(!native||!native->available("SET_IK_TARGET")||!native->available("GET_ENTITY_COORDS"))return {false,"The game's arm IK call is unavailable"};
 try{
  const auto ped=slot_value<Entity>(native->call("PLAYER_PED_ID",{}));if(!ped)return {false,"The player is unavailable"};
  const auto view=sandbox_port?sandbox_port->gameplay_view():std::nullopt;if(!view)return {false,"The camera view is unavailable"};
  const auto at=slot_value<Vec3>(native->call("GET_ENTITY_COORDS",{ped.lo,ped.hi,1}));if(!sandbox_position(at))return {false,"The player position is unavailable"};
  const auto f=sandbox_forward(view->rotation);const float level=std::hypot(f.x,f.y);
  const Vec3 flat=level>.01f?Vec3{f.x/level,f.y/level,0}:Vec3{0,1,0};const float reach=static_cast<float>(trainer->number("gesture.reach"));
  const Vec3 target=slam?Vec3{at.x+flat.x*1.2f,at.y+flat.y*1.2f,at.z-.6f}:Vec3{at.x+f.x*reach,at.y+f.y*reach,at.z+.5f+f.z*reach};
  power_gesture={now+static_cast<std::uint64_t>(trainer->number("gesture.ms")),target,slam,ped};
  return {true,slam?"Slam gesture: both arms reach forward and down":"Blast gesture: right arm reaches along your aim"};
 }catch(...){return {false,"The gesture could not read the player or camera"};}
}
void advance_power_gesture(std::uint64_t now){
 if(!power_gesture.until)return;
 if(now>=power_gesture.until||!trainer->toggled("gesture.enabled")){power_gesture.until=0;return;}
 try{
  const auto ped=slot_value<Entity>(native->call("PLAYER_PED_ID",{}));
  if(ped.lo!=power_gesture.ped.lo||ped.hi!=power_gesture.ped.hi){power_gesture.until=0;return;}
  Vec3 point=power_gesture.target;Entity anchor{};
  if(trainer->number("gesture.mode")>=.5){
   const auto at=slot_value<Vec3>(native->call("GET_ENTITY_COORDS",{ped.lo,ped.hi,1}));
   point={point.x-at.x,point.y-at.y,point.z-at.z};anchor=ped;
  }
  const auto flags=static_cast<std::uint64_t>(trainer->number("gesture.flags")),in=static_cast<std::uint64_t>(trainer->number("gesture.blend_in")),out=static_cast<std::uint64_t>(trainer->number("gesture.blend_out"));
  for(const std::uint64_t part:{4ull,3ull}){
   if(part==3&&!power_gesture.slam)continue;
   native->call("SET_IK_TARGET",{ped.lo,ped.hi,part,anchor.lo,anchor.hi,0xffffffffull,xy_slot(point),fslot(point.z),flags,in,out});
  }
 }catch(...){power_gesture.until=0;}
}
std::filesystem::path control_hints_file(){
 const auto root=replacement_setting(L"PROJECTMANDY_USER_SETTINGS_DIR");
 return (root.empty()?std::filesystem::path(replacement_setting(L"LOCALAPPDATA"))/L"ProjectMandy"/L"trainer-settings":std::filesystem::path(root))/L"control-hints.json";
}
std::string path_text(const std::filesystem::path& p){const auto text=p.u8string();return std::string(text.begin(),text.end());}
std::string hint_row_label(std::size_t index){
 const auto& row=hint_profile.rows[index];std::string label(hint_label_name(row.label));
 for(std::size_t i=0;i<hint_profile.rows.size();++i)if(i!=index&&hint_profile.rows[i].label==row.label){label+=" ("+row.id+")";break;}
 return label+"  "+hint_buttons(row,(hint_flags.stable()&hint_bit(HintFlag::Holding))!=0);
}
void publish_hint_rows(){
 if(!trainer)return;std::vector<std::pair<std::string,std::string>> rows;
 for(std::size_t i=0;i<hint_profile.rows.size();++i)rows.emplace_back("hints.live."+hint_profile.rows[i].id,hint_row_label(i));
 trainer->configure_control_hints(std::move(rows));
}
bool save_hint_profile(){
 try{
  std::filesystem::create_directories(hint_profile_path.parent_path());write_blob(hint_profile_path,hint_profile_text(hint_profile));
  std::error_code ec;hint_profile_time=std::filesystem::last_write_time(hint_profile_path,ec);return true;
 }catch(...){return false;}
}
void use_hint_profile(HintProfile profile,std::string status){
 hint_profile=std::move(profile);hint_profile_status=std::move(status);hint_refused_controls.clear();hint_flags.reset();
 hint_selection={};hint_applied={};hint_states.clear();hint_codes.clear();native_hints_due=0;publish_hint_rows();
}
std::string reload_hint_profile(){
 std::error_code ec;
 if(!std::filesystem::exists(hint_profile_path,ec)){use_hint_profile(default_hint_profile(),"Built-in table");return hint_profile_status=save_hint_profile()?"Wrote the default hint file":"Built-in table; the hint file could not be written";}
 hint_profile_time=std::filesystem::last_write_time(hint_profile_path,ec);
 const auto text=read_file(hint_profile_path,65536);std::string error;std::optional<HintProfile> parsed;
 if(!text.empty())parsed=parse_hint_profile(text,error);
 if(!parsed)hint_profile_status="Kept the previous table: "+(text.empty()?std::string("the file is empty or larger than 64 KB"):error);
 else{migrate_power_hints(*parsed);const auto count=parsed->rows.size();use_hint_profile(std::move(*parsed),"Loaded "+std::to_string(count)+" hints");}
 log("Control hints: "+hint_profile_status);return hint_profile_status;
}
void poll_hint_profile(std::uint64_t now){
 if(now<hint_profile_due||hint_profile_path.empty())return;hint_profile_due=now+1000;
 std::error_code ec;const auto time=std::filesystem::last_write_time(hint_profile_path,ec);
 if((ec&&hint_profile_time!=std::filesystem::file_time_type{})||(!ec&&time!=hint_profile_time)){const auto message=reload_hint_profile();if(trainer)trainer->set_message("Control hints: "+message);}
}
// Per-row text for the in-game page, the status reply and control-hints-live.json.
void refresh_hint_states(){
 const auto count=hint_profile.rows.size();hint_states.assign(count,{});hint_codes.assign(count,{});
 const auto registrations=native_gameplay_prompts?native_gameplay_prompts->registrations():std::vector<NativeGameplayPromptRegistration>{};
 for(std::size_t i=0;i<count;++i){
  auto& state=hint_states[i];auto& code=hint_codes[i];
  const auto why=i<hint_selection.reasons.size()?hint_selection.reasons[i]:native_hints_reason;
  if(!why.empty()){
   state=why;
   code=why.starts_with("needs ")||why.starts_with("hidden while ")?"hidden":why.starts_with("off ")?"off":why.starts_with("power not")?"unqualified":why.starts_with("the game refused")?"game refused":why.starts_with("button already")?"button taken":why.find("limit")!=std::string::npos||why.find("holds 4")!=std::string::npos?"over limit":"inactive";
   continue;
  }
  const auto at=std::find(hint_selection.rows.begin(),hint_selection.rows.end(),i);const auto slot=static_cast<std::size_t>(at-hint_selection.rows.begin());
  state=hint_buttons(hint_profile.rows[i],(hint_flags.stable()&hint_bit(HintFlag::Holding))!=0);
  if(at==hint_selection.rows.end()||slot>=registrations.size()||!registrations[slot].registration_complete){
   const std::string registration=slot<registrations.size()?std::string(registrations[slot].state):"not registered";
   state+=": "+registration+"; "+native_hints_reason;code=registration=="control_rejected"?"game refused":"waiting";continue;
  }
  const auto seen=hint_presentation.find(registrations[slot].handle);
  if(seen==hint_presentation.end()||!seen->second.read){state+=": registered; the HUD record was not read"+(seen==hint_presentation.end()?std::string():" ("+seen->second.error+")");code="registered";continue;}
  const auto& p=seen->second;
  if(p.reason){state+=": the HUD refused it (engine reason "+std::to_string(p.reason)+")";code="refused "+std::to_string(p.reason);}
  else{state+=": accepted by the HUD";code="shown";}
  if(p.reason_changes>=2){state+="; it changed state "+std::to_string(p.reason_changes)+" times in 2 s";code="flicker x"+std::to_string(p.reason_changes);}
 }
}
json::Value control_hints_status(){
 const auto names=[](std::uint32_t bits){json::Value::Array out;for(std::size_t i=0;i<hint_flag_names.size();++i)if(bits&(1u<<i))out.emplace_back(std::string(hint_flag_names[i]));return out;};
 const auto registrations=native_gameplay_prompts?native_gameplay_prompts->registrations():std::vector<NativeGameplayPromptRegistration>{};
 json::Value::Array rows,refused;for(const auto action:hint_refused_controls)refused.emplace_back(static_cast<double>(action));
 for(std::size_t i=0;i<hint_profile.rows.size();++i){
  const auto& row=hint_profile.rows[i];const auto at=std::find(hint_selection.rows.begin(),hint_selection.rows.end(),i);const auto slot=static_cast<std::size_t>(at-hint_selection.rows.begin());
  json::Value::Object out{{"id",row.id},{"action",std::string(hint_actions[row.action].name)},{"label",std::string(hint_label_name(row.label))},{"buttons",hint_buttons(row,(hint_flags.stable()&hint_bit(HintFlag::Holding))!=0)},{"input",std::string(hint_input(row,(hint_flags.stable()&hint_bit(HintFlag::Holding))!=0))},
   {"when",[&]{json::Value::Array w;for(const auto& c:hint_when(row))w.emplace_back(c);return w;}()},{"selected",at!=hint_selection.rows.end()},
   {"state",i<hint_states.size()?hint_states[i]:std::string()},{"code",i<hint_codes.size()?hint_codes[i]:std::string()}};
  if(at!=hint_selection.rows.end()&&slot<registrations.size()){
   const auto& r=registrations[slot];out["handle"]=static_cast<double>(r.handle);out["registration"]=std::string(r.state);
   if(const auto seen=hint_presentation.find(r.handle);seen!=hint_presentation.end()){
    out["engine_read"]=seen->second.read;out["engine_reason"]=static_cast<double>(seen->second.reason);out["engine_text"]=seen->second.text;
    out["reason_changes_2s"]=static_cast<double>(seen->second.reason_changes);out["record_changes_2s"]=static_cast<double>(seen->second.record_changes);
    if(!seen->second.error.empty())out["engine_error"]=seen->second.error;
   }
  }
  rows.emplace_back(std::move(out));
 }
 const auto& o=hint_profile.options;
 return json::Value::Object{{"file",path_text(hint_profile_path)},{"file_status",hint_profile_status},{"reason",native_hints_reason},
  {"options",json::Value::Object{{"max_visible",static_cast<double>(o.max_visible)},{"contextual",o.contextual},{"one_per_button",o.one_per_button},{"contextual_limit",static_cast<double>(o.contextual_limit)},{"poll_ms",static_cast<double>(o.poll_ms)},{"show_after_ms",static_cast<double>(o.show_after_ms)},{"hide_after_ms",static_cast<double>(o.hide_after_ms)},{"teleport_max_metres",static_cast<double>(o.teleport_max_metres)},{"min_change_ms",static_cast<double>(o.min_change_ms)}}},
  {"contextual_capacity",static_cast<double>(NativeGameplayPrompts::contextual_capacity)},{"raw_flags",names(hint_raw_flags)},{"flags",names(hint_flags.stable())},
  {"refused_inputs",std::move(refused)},{"engine_readback",native_prompt_readback&&native_prompt_readback->ready()},{"rows",std::move(rows)}};
}
void write_hint_live(std::uint64_t now){
 if(now<hint_live_due||home.empty())return;hint_live_due=now+500;
 try{auto text=json::dump(control_hints_status())+'\n';if(text==hint_live_text)return;write_blob(home/L"control-hints-live.json",text);hint_live_text=std::move(text);}catch(...){}
}
std::string control_hint_caption(std::string_view id){
 const auto& o=hint_profile.options;
 if(id=="hints.contextual")return o.contextual?"ON":"OFF";
 if(id=="hints.one_per_button")return o.one_per_button?"ON":"OFF";
 if(id=="hints.max")return std::to_string(o.max_visible);
 if(id=="hints.contextual_limit")return std::to_string(o.contextual_limit);
 if(id=="hints.poll")return std::to_string(o.poll_ms)+" ms";
 if(id=="hints.file")return hint_profile_status.starts_with("Kept")?"error":"loaded";
 if(id.starts_with("hints.live.")){
  for(std::size_t i=0;i<hint_profile.rows.size();++i)if(hint_profile.rows[i].id==id.substr(11))return i<hint_codes.size()?hint_codes[i]:std::string("waiting");
 }
 return {};
}
std::string control_hint_description(std::string_view id){
 if(id=="hints.file")return path_text(hint_profile_path)+". "+hint_profile_status+".";
 if(id=="hints.reload")return "Read the hint file again now. It is also reloaded within a second of being saved.";
 if(id=="hints.contextual")return "Show powers in the game's contextual prompt list, beside its own prompts. Off uses the game's normal per-button arbitration.";
 if(id=="hints.one_per_button")return "Skip a hint whose button is already shown by a higher hint, so no two prompts share a button.";
 if(id=="hints.max")return "Total prompts including extra actions while airborne.";
 if(id=="hints.contextual_limit")return "Shared-button powers use up to four slots. Air dash and flight can use two separate native prompts.";
 if(id=="hints.poll")return "How often hints are recomputed. Lower reacts faster to aiming.";
 if(id=="hints.save")return "Write the current settings and rows to the hint file so they survive a restart.";
 if(id=="hints.defaults")return "Replace the hint file with the built-in table.";
 if(id.starts_with("hints.live.")){
  for(std::size_t i=0;i<hint_profile.rows.size();++i)if(hint_profile.rows[i].id==id.substr(11)){
   std::string when;for(const auto& c:hint_when(hint_profile.rows[i]))when+=(when.empty()?"":", ")+c;
   return (i<hint_states.size()&&!hint_states[i].empty()?hint_states[i]:native_hints_reason)+". Shows when: "+(when.empty()?"always":when)+".";
  }
 }
 return {};
}
ActionResult control_hint_action(const std::string& id,int dir){
 auto& o=hint_profile.options;const auto applied=[&](std::string text){native_hints_due=0;return ActionResult{true,text+". Save keeps it after a restart"};};
 if(id=="hints.contextual"){o.contextual=!o.contextual;return applied(o.contextual?"Contextual list on":"Contextual list off; the game's own button arbitration applies");}
 if(id=="hints.contextual_limit"){if(!dir)return {true,"Use Left and Right to change"};o.contextual_limit=static_cast<std::size_t>(std::clamp(static_cast<int>(o.contextual_limit)+dir,1,4));return applied("Up to "+std::to_string(o.contextual_limit)+" contextual hints");}
 if(id=="hints.one_per_button"){o.one_per_button=!o.one_per_button;return applied(o.one_per_button?"One hint per button":"Hints may share a button");}
 if(id=="hints.max"){if(!dir)return {true,"Use Left and Right to change"};o.max_visible=static_cast<std::size_t>(std::clamp(static_cast<int>(o.max_visible)+dir,1,12));return applied("Up to "+std::to_string(o.max_visible)+" hints");}
 if(id=="hints.poll"){if(!dir)return {true,"Use Left and Right to change"};o.poll_ms=static_cast<unsigned>(std::clamp(static_cast<int>(o.poll_ms)+dir*50,50,1000));return applied("Recomputed every "+std::to_string(o.poll_ms)+" ms");}
 if(id=="hints.reload")return {!hint_profile_status.starts_with("Kept"),reload_hint_profile()};
 if(id=="hints.save"){const bool ok=save_hint_profile();return {ok,ok?"Saved "+path_text(hint_profile_path):"The hint file could not be written"};}
 if(id=="hints.defaults"){use_hint_profile(default_hint_profile(),"Built-in table");const bool ok=save_hint_profile();hint_profile_status=ok?"Wrote the default hint file":"Built-in table; the hint file could not be written";return {ok,hint_profile_status};}
 if(id.starts_with("hints."))return {true,control_hint_description(id)};
 return {false,"Unknown hint setting"};
}
bool clear_native_control_hints(bool transport){
 hint_flags.reset();hint_flight=false;hint_still_since=0;
 native_hint_bindings.clear();hint_selection={};hint_applied={};hint_presentation.clear();
 if(!native_gameplay_prompts)return true;
 if(!native_gameplay_prompts->visible()&&!native_gameplay_prompts->cleanup_pending()){native_hints_script_owner.reset();return true;}
 if(!transport){native_gameplay_prompts->clear(false);return false;}
 NativePromptContextScope scope(native_prompt_context_hooks(),native_hints_script_owner?native_hints_script_owner->program:0x5b5eeffeu,native_hints_script_owner);
 if(!scope){native_gameplay_prompts->clear(false);return false;}
 const auto done=native_gameplay_prompts->clear(true);
 if(done)native_hints_script_owner.reset();return done;
}
void update_native_control_hints_impl(std::uint64_t now);
void update_native_control_hints(std::uint64_t now){
 if(!native_gameplay_prompts||!trainer)return;
 poll_hint_profile(now);
 const auto due=native_hints_due;update_native_control_hints_impl(now);
 if(native_hints_due!=due){refresh_hint_states();write_hint_live(now);}
}
void update_native_control_hints_impl(std::uint64_t now){
 const auto& q=feature_qualification;
 const bool transport=q.native_profile_verified&&q.native_prompts_verified&&q.freeze_owner_context_verified&&q.freeze_owner_lookup_verified;
 const bool powers=sandbox_hotkeys.armed();
 const bool animal_session=q.animal_loadout_verified&&animal_hud_available.load()&&trainer->toggled("settings.experimental");
 const bool charge=animal_session&&q.animal_attack_verified;
 if(!powers&&!animal_session&&!native_gameplay_prompts->visible()&&!native_gameplay_prompts->cleanup_pending()){native_hints_requested=false;native_hint_bindings.clear();hint_selection={};hint_applied={};native_hints_reason="No equipped powers or eligible animal controls";native_hints_due=0;return;}
 // HUD presentation has its own original script/resource owner. It is distinct
 // from foreground keyboard ownership and must never run under an empty VM.
 const bool gameplay=!trainer->open()&&!host_settings_open()&&!launch_catalog_inputs.blocked()&&!menu_input.blocks_game(now)&&(!player_transform_controller||!player_transform_controller->active())&&!trainer->travel().active();
 if(!gameplay||!q.native_prompt_labels_verified||(!powers&&!animal_session)){
  clear_native_control_hints(transport);native_hints_requested=false;native_hints_reason=!gameplay?"Menu or startup owns the HUD":!q.native_prompt_labels_verified?"Native labels unavailable":"Hints inactive";native_hints_due=0;return;
 }
 if(now<native_hints_due)return;native_hints_due=now+hint_profile.options.poll_ms;
 try{
  const auto actor=slot_value<Entity>(native->call("PLAYER_PED_ID",{}));
  if(!actor||!native->call("GET_ENTITY_HEALTH",{actor.lo,actor.hi})[0]){clear_native_control_hints(transport);native_hints_requested=false;native_hints_reason="Player unavailable or dead; controls inactive";return;}
  const auto model=native->call("GET_ENTITY_MODEL",{actor.lo,actor.hi})[0];
  const bool animal=animal_session&&q.animal_loadouts.contains(model);
  if(!powers&&!animal){clear_native_control_hints(transport);native_hints_requested=false;native_hint_bindings.clear();native_hints_reason="Current player has no active powers or eligible animal controls";return;}
  if(!transport){clear_native_control_hints(false);native_hints_requested=false;native_hints_reason="Native HUD owner contract unavailable";return;}
  NativePromptContextScope scope(native_prompt_context_hooks(),native_hints_script_owner?native_hints_script_owner->program:0x5b5eeffeu,native_hints_script_owner);
  if(!scope){native_hints_reason="Waiting for a live HUD script resource owner; existing hints left in place";return;}
  native_hints_script_owner=scope.owner();
  const NativeGameplayPromptOwner owner{sandbox_process_token,actor.lo,actor.hi,model};
  const NativeGameplayPromptContract contract{transport,q.native_prompt_labels_verified,transport,transport,transport,"_0x62CFE87AB90C8339","_0xD1E3705136AD7FE8",12,q.native_prompts_verified};
  const bool held=sandbox_controller&&sandbox_controller->held_subject().has_value()&&!sandbox_controller->cleanup_pending();
  const auto binding_mask=qualified_power_bindings();
  std::optional<SuperJumpState> body;
  if(powers&&super_jump_port)try{if(super_jump_port->blocked().empty())body=super_jump_port->current();}catch(...){body.reset();}
  const bool on_foot=body&&super_jump_eligible(*body)&&body->actor.lo==actor.lo&&body->actor.hi==actor.hi;
  // The game's in-air, jumping and speed readings flicker through a jump.
  // Hold "in flight" from takeoff until the player has stood still briefly,
  // so the jump and dash hints change once each way.
  const bool flying=powers&&neo_flight&&neo_flight->flying()&&!neo_flight->carrying();
  const bool can_fly=powers&&neo_flight&&neo_flight->enabled()&&powers_human_jump.supported();
  // Hover has nearly zero velocity. Keep its page until flight actually
  // releases, independent of the AI locomotion and ground flags.
  if(powers&&neo_flight&&neo_flight->flying()){hint_flight=true;hint_still_since=0;}
  else if(!on_foot){hint_flight=false;hint_still_since=0;}
  else if(super_jump_in_flight(*body)||body->falling||body->jumping){hint_flight=true;hint_still_since=0;}
  else if(std::abs(body->velocity.z)<.5f){if(!hint_still_since)hint_still_since=now;if(now-hint_still_since>=300)hint_flight=false;}
  const bool dash_hint=powers&&hint_flight&&air_dash_controller&&air_dash_controller->enabled()&&(neo_flight&&neo_flight->enabled()&&neo_flight->flying()?power_carry!=PowerCarry::Landing:!air_dash_controller->awaiting_landing())&&(binding_mask&power_binding_bit(PowerBindingId::Dash));
  const bool jump_hint=on_foot&&!hint_flight&&!(neo_flight&&neo_flight->flying())&&super_jump_controller&&super_jump_controller->enabled()&&powers_human_jump.supported();
  // The aim preview runs only while powers are equipped and nothing is held.
  // Keep the last completed probe answer between rays.
  const bool aiming=now<sandbox_target_preview_until.load();const auto aim_state=aiming?sandbox_target_preview.load():0u;
  if(!aiming||!sandbox_port)hint_surface=false;
  else if(const auto& probe=sandbox_port->target_probe_result();probe.rejection!="pending")hint_surface=probe.hit_distance_available&&probe.hit_distance_metres<=hint_profile.options.teleport_max_metres;
  std::uint32_t raw{};const auto set=[&](HintFlag flag,bool on){if(on)raw|=hint_bit(flag);};
  set(HintFlag::Equipped,powers);set(HintFlag::Holding,held);set(HintFlag::AimGrabbable,powers&&!held&&aim_state==2);set(HintFlag::AimSurface,powers&&!held&&hint_surface);
  set(HintFlag::Airborne,hint_flight);set(HintFlag::CanFly,can_fly);set(HintFlag::Flying,flying);set(HintFlag::DashReady,dash_hint);set(HintFlag::JumpReady,jump_hint);
  set(HintFlag::Animal,animal);set(HintFlag::AnimalCombat,animal);set(HintFlag::AnimalCharge,animal&&charge);
  hint_raw_flags=raw;
  const auto flags=hint_flags.update(raw,now,hint_profile.options.show_after_ms,hint_profile.options.hide_after_ms);
  hint_selection=select_hints(hint_profile,flags,binding_mask,sandbox_process_token,hint_refused_controls);
  // Equip, hold and model changes apply at once; anything else may change the
  // shown set at most once per min_change_ms.
  const auto structural=flags&(hint_bit(HintFlag::Equipped)|hint_bit(HintFlag::Holding)|hint_bit(HintFlag::Animal));
  if(hint_selection.specs!=hint_applied.specs){
   if(structural==hint_structural&&!hint_applied.specs.empty()&&now-hint_changed_at<hint_profile.options.min_change_ms)hint_selection=hint_applied;
   else{hint_applied=hint_selection;hint_changed_at=now;}
  }
  hint_structural=structural;
  native_hint_bindings=hint_selection.specs;
  if(native_hint_bindings.empty()){
   if(native_gameplay_prompts->visible()||native_gameplay_prompts->cleanup_pending())native_gameplay_prompts->clear(true);
   native_hints_requested=false;native_hints_reason="No hint applies right now";hint_presentation.clear();return;
  }
  native_gameplay_prompts->set_contextual_limit(hint_profile.options.contextual_limit);
  native_hints_requested=native_gameplay_prompts->synchronize(owner,contract,native_hint_bindings,true,transport);
  native_hints_reason=native_hints_requested?"Native control hints registered":"Native prompt registration or binding was refused";
  // A button the game will not bind is dropped from the next set instead of
  // taking the whole set down with it.
  if(!native_hints_requested)for(const auto& row:native_gameplay_prompts->registrations()){
   if(row.state!="control_rejected")continue;
   for(std::size_t i=0;i<row.control_slots.size();++i)if(row.control_slots[i]==4){
    const auto action=i==0?row.requested.action:row.requested.additional_actions[i-1];
    if(action&&std::find(hint_refused_controls.begin(),hint_refused_controls.end(),action)==hint_refused_controls.end()){hint_refused_controls.push_back(action);native_hints_due=now+1;log("Control hints: the game refused input "+std::to_string(action)+"; hints using it are hidden");}
   }
  }
  hint_presentation.clear();
  if(!native_prompt_readback&&q.title_base)native_prompt_readback=std::make_unique<NativePromptReadback>([](std::uint64_t address,void* data,std::size_t size){SIZE_T count{};return ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<const void*>(address),data,size,&count)!=0&&count==size;},q.title_base);
  if(native_prompt_readback&&native_gameplay_prompts->visible()){
   std::vector<std::uint32_t> handles;for(const auto& row:native_gameplay_prompts->registrations())if(row.owned&&row.registration_complete)handles.push_back(row.handle);
   for(auto& row:native_prompt_readback->sample(handles,now))hint_presentation[row.handle]=std::move(row);
  }
 }catch(const std::exception& error){clear_native_control_hints(transport);native_hints_requested=false;native_hints_reason=std::string("Native prompt error: ")+error.what();}catch(...){clear_native_control_hints(transport);native_hints_requested=false;native_hints_reason="Native prompt call failed";}
}
void keyboard(std::uint32_t key,int is_down,void*) {
    if(!trainer_input_ready.load(std::memory_order_acquire))return;
    const bool down=is_down!=0;
    // Never turn an OS close shortcut into a trainer toggle.
    if(down&&key==VK_F4&&(GetAsyncKeyState(VK_MENU)&0x8000))return;
    if(down&&host_settings_open())return;
    if(waiting_for_rebind.load()){
        if(key==VK_RETURN&&!down)keyboard_rebind_block=false;
        if(down&&(!keyboard_rebind_block.load()||key==VK_ESCAPE)){
            std::uint32_t empty=0;rebind_key.compare_exchange_strong(empty,key);
        }
        if(!down)menu_input.keyboard(key,false,GetTickCount64());
        return;
    }
    // Hold the owner of a key until release even if the modifier or seat changes.
    static bool reserved_alert{},reserved_horn{};
    if(key==VK_F11){
        if(down&&(GetAsyncKeyState(VK_CONTROL)&0x8000))reserved_alert=true;
        if(!down)reserved_alert=false;
        if(reserved_alert)return;
    }
    if(key=='N'){
        if(down&&runtime_in_vehicle.load())reserved_horn=true;
        if(!down)reserved_horn=false;
        if(reserved_horn&&!menu_search.active())return;
    }
    if(launch_catalog_inputs.keyboard(key,is_down!=0))return;
    // The native settings pane owns foreground input; releases still drain.
    const auto now=GetTickCount64();
    sandbox_keyboard.keyboard(key,is_down!=0);
    if(sandbox_hotkeys.keyboard(key,is_down!=0,sandbox_hotkeys_enabled.load()&&!host_settings_open()&&!menu_input.blocks_game(now))){
        sandbox_last_pad=false;
        return;
    }
    if(native_trainer_enabled){
        native_menu_input.keyboard(key,is_down!=0,now);
        input_capture.publish(sandbox_input_capture.load()||native_input_mode.load()==2||native_menu_input.blocks_game(now),now,false,native_input_mode.load()==1&&native_menu_input.selective_capture());
        return;
    }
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
// The idle camera timer is driven by controls on this profile. A single
// frame of look input is deliberately independent of movement, UI input,
// script cameras, aiming, and the diagnostic locomotion wake controller.
void wardrobe_camera(std::uint64_t now,bool driving){
    auto& f=fitting;
    if(!trainer->open()||native_trainer_enabled||!(trainer->page().starts_with("wardrobe")||
       trainer->page().starts_with("character.body")||trainer->page()=="replacement.models")){
        f.camera_due=0;return;
    }
    if(driving||f.camera_stopped||now<f.camera_due||!host||!host->is_blocked||host->is_blocked()||
       !feature_qualification.native_profile_verified||!feature_qualification.camera_aim_verified||
       !native->checked_calls_available()||trainer->travel().active()||(neo_flight&&neo_flight->flying())||
       (diagnostic_camera_wake&&diagnostic_camera_wake->active())||(diagnostic_camera_aim&&diagnostic_camera_aim->active()))return;
    f.camera_due=now+1500;
    try{
        const auto read=[](const char* name,std::initializer_list<std::uint64_t> args){
            const auto r=native->checked_call(name,args);
            if(r.state!=NativeCallState::Returned)throw std::runtime_error("Camera unavailable");
            return r.values;
        };
        const bool idle=(read("IS_CINEMATIC_IDLE_CAM_RENDERING",{})[0]&255)!=0;
        const bool gameplay=(read("IS_GAMEPLAY_CAM_RENDERING",{})[0]&255)!=0;
        ++f.camera_samples;if(idle)++f.idle_samples;
        if(!idle&&!gameplay)return;
        const auto ped=slot_value<Entity>(read("PLAYER_PED_ID",{}));
        if(!ped||slot_value<Entity>(read("GET_VEHICLE_PED_IS_USING",{ped.lo,ped.hi,0})))return;
        const auto axis=static_cast<std::uint32_t>(engine_hash("INPUT_LOOK_LR"));
        const auto look=float_value(read("GET_CONTROL_NORMAL",{0,axis})[0]);
        if(!std::isfinite(look)||std::abs(look)>.001f)return;
        f.camera_due=now+6500;
        const float pulse=(f.camera_updates%2?-.16f:.16f);
        f.camera_stopped=true;
        const auto applied=native->checked_call("SET_CONTROL_VALUE_NEXT_FRAME",{0,axis,fslot(pulse)});
        if(applied.state==NativeCallState::Returned){++f.camera_updates;f.camera_stopped=false;}
    }catch(...){}
}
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
        const auto surface=now<sandbox_target_preview_until.load()?sandbox_surface_preview.load():ReticleSurface::Unknown;
        const bool busy=(lightning&&lightning->active())||(reticle_travel&&reticle_travel->active())||
            (sandbox_controller&&sandbox_controller->target_waiting())||trainer->travel().active();
        const auto mask=qualified_power_bindings();
        const auto cue=reticle_cues(state,surface,holding,busy,(mask&power_binding_bit(PowerBindingId::Lightning))!=0,
            (mask&power_binding_bit(PowerBindingId::Teleport))!=0,(mask&power_binding_bit(PowerBindingId::GrabDrop))!=0);
        const auto color=cue.brackets;
        // Contrast-backed aiming cue. Eligibility comes from the same bounded
        // visibility proof consumed by Grab, never from renderer-side queries.
        constexpr float rx=.008f,ry=.014f,th=.0013f,lx=.004f,ly=.007f;
        const auto tick=[&](float x,float y,float w,float h){rect(x-.0005f,y-.0008f,w+.001f,h+.0016f,0x080b13d0);rect(x,y,w,h,color);};
        for(float x:{.5f-rx,.5f+rx-lx})for(float y:{.5f-ry,.5f+ry-th})tick(x,y,lx,th);
        for(float x:{.5f-rx,.5f+rx-th})for(float y:{.5f-ry,.5f+ry-ly})tick(x,y,th,ly);
        // Keep the exact aim point visible against both sky and dark ground.
        // The coloured outer brackets continue to describe Grab eligibility.
        constexpr auto outline=reticle_dot(.004f,.0071f),dot=reticle_dot(.002f,.0036f);
        rect(outline.x,outline.y,outline.width,outline.height,0x080b13ff);
        rect(dot.x,dot.y,dot.width,dot.height,cue.dot);
        if(cue.grab)for(const float x:{.5f-rx,.5f+rx-th})tick(x,.498f,th,.004f);
        if(cue.floor){
            rect(.494f,.516f,.012f,.004f,0x080b13ed);
            rect(.495f,.517f,.010f,.002f,0x95baffff);
        }
    }

    if(!trainer->open())return;
    const bool docked=trainer->page().starts_with("wardrobe")||trainer->page().starts_with("character.body")||trainer->page()=="replacement.models";
    const float x=docked?MenuLayout::dock(fitting.left_dock):menu_layout.x,y=menu_layout.y;
    const float w=docked?MenuLayout::wardrobe_width:MenuLayout::width;
    constexpr float row=.034f;
    const auto& rows=trainer->rows();if(rows.empty())return;
    const auto at=std::min(trainer->cursor(),rows.size()-1);const auto first=at>=11?at-10:0;
    const auto count=std::min<std::size_t>(11,rows.size()-first);
    const float foot=y+.105f+row*static_cast<float>(count);
    rect(x,y,w,.281f+row*static_cast<float>(count),0x10121bf4);
    rect(x,y,w,.057f,0x35234efb);
    rect(x,y,w,.003f,0x9b75eaff);rect(x+w-.12f,y,.12f,.003f,0x5bcad5ff);
    text("PROJECTMANDY",x+.016f,y+.009f,.46f);
    text(clipped(trainer->page_title(),docked?33:48),x+.016f,y+.064f,.30f,0xc7bfd8ff);
    text(std::to_string(at+1)+" / "+std::to_string(rows.size()),x+w-.072f,y+.064f,.26f,0x6bd2dbff);
    for(std::size_t j=0;j<count;++j){const auto i=first+j;const auto& r=rows[i];const float ry=y+.102f+row*static_cast<float>(j);
        if(i==at){rect(x+.006f,ry-.002f,w-.012f,row,0x443656ff);rect(x+.006f,ry-.002f,.003f,row,0x6bd2dbff);}
        const auto why=trainer->blocked(r);const auto color=!why.empty()?0x998fa8ff:0xf3efffff;
        auto label=r.label;auto suffix=trainer->suffix(r);
        if(r.id=="weapons.item"||r.id=="vehicle.item"||r.id=="armor.item"){
            const auto split=suffix.find(' ');if(split!=std::string::npos){label=suffix.substr(split+1);suffix.resize(split);}
        }
        const bool variant=docked&&r.id.starts_with("wardrobe.pick.")&&suffix.starts_with("State ");
        if(variant)suffix.erase(0,6);
        else if(r.kind==Kind::Action)suffix="";
        text(clipped(label,docked?(suffix.empty()?41:32):52),x+.012f,ry,docked?.267f:.30f,color);
        text(clipped(suffix,docked?11:16),x+w-(docked?.071f:.106f),ry,.26f,variant?0x6bd2dbff:color);
    }
    rect(x+.014f,foot-.004f,w-.028f,.001f,0x4e456aff);
    const auto why=trainer->blocked(rows[at]);
    const auto help=why.empty()?trainer->row_description(rows[at]):why;
    const auto explanation=menu_lines(help,docked?51:74,2);
    for(std::size_t i=0;i<explanation.size();++i)text(explanation[i],x+.016f,foot+.009f+.026f*static_cast<float>(i),.25f,why.empty()?0xb5cdd4ff:0xe9b3aaff);
    const auto result=menu_lines(menu_search.active()&&!trainer->editing_amount()?"Search: "+trainer->search_query():trainer->last(),docked?51:74,2);
    for(std::size_t i=0;i<result.size();++i)text(result[i],x+.016f,foot+.066f+.025f*static_cast<float>(i),.25f,0xe0d9eeff);
    text(trainer->editing_amount()?"Digits  ENTER Use amount   ESC Cancel":menu_search.active()?"TYPE to filter   ENTER Done   ESC Clear":"ARROWS Navigate / adjust   ENTER Select   Y Details",x+.016f,foot+.122f,.24f,0xc3b8d9ff);
    text(trainer->search_supported()?"/ Search   BACK Return   F4 Close   SHIFT+ARROWS Move":"BACK Return   F4 Close   SHIFT+ARROWS Move",x+.016f,foot+.149f,.23f,0xa8a0b8ff);
    const auto variants=trainer->variant_options();
    if(details_open||(!docked&&variants.size()>1)){
        const float room_right=.99f-(x+w),room_left=x-.01f;
        const bool right=room_right>=room_left;const float sw=std::min(.30f,std::max(room_right,room_left)-.012f);
        const float sx=docked?MenuLayout::dock(!fitting.left_dock):right?x+w+.008f:x-sw-.008f;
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
    native_gameplay_prompts=std::make_unique<NativeGameplayPrompts>(*native);
    reset_animal_combat();
    preview=std::make_unique<OutfitPreview>(host,*native,[](std::uint64_t address,void* data,std::size_t size){
        SIZE_T count{};return ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<const void*>(address),data,size,&count)!=0&&count==size;
    });
    selective=std::make_unique<SelectivePreview>(host,*native,[](std::uint64_t address,void* data,std::size_t size){
        SIZE_T count{};return ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<const void*>(address),data,size,&count)!=0&&count==size;
    },apply_identity);
    composition_assets=std::make_shared<CompositionCatalogueAssets>(host,*native,[](std::uint64_t address,void* data,std::size_t size){SIZE_T count{};return ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<const void*>(address),data,size,&count)!=0&&count==size;},[]{return appearance_qualification_type_current(false);});
    composition_port=std::make_unique<CompositionPort>(host,*native,composition_functions(),process_creation_token(),composition_assets);
    outgoing_composition_assets=std::make_shared<CompositionCatalogueAssets>(host,*native,[](std::uint64_t address,void* data,std::size_t size){SIZE_T count{};return ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<const void*>(address),data,size,&count)!=0&&count==size;},[]{return appearance_qualification_type_current(false);});
    retained_assets=std::make_shared<CompositionCatalogueAssets>(host,*native,[](std::uint64_t address,void* data,std::size_t size){SIZE_T count{};return ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<const void*>(address),data,size,&count)!=0&&count==size;},[]{return appearance_qualification_type_current(false);});
    hair_room.source=std::make_shared<CompositionCatalogueAssets>(host,*native,[](std::uint64_t address,void* data,std::size_t size){SIZE_T count{};return ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<const void*>(address),data,size,&count)!=0&&count==size;},[]{return appearance_qualification_type_current(false);});
    replacement_reacquisition=std::make_unique<ReplacementSourceReacquisition>(*outgoing_composition_assets,[]{return composition_port->capture_owned_sources();},[]{return composition_port->capture();},[]{return ReplacementSourceProviderDiagnostic{outgoing_composition_assets->message(),outgoing_composition_assets->last_status(),outgoing_composition_assets->held(),outgoing_composition_assets->task_object()!=0};});
    fitting.assets=std::make_shared<CompositionCatalogueAssets>(host,*native,[](std::uint64_t address,void* data,std::size_t size){SIZE_T count{};return ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<const void*>(address),data,size,&count)!=0&&count==size;},[]{return appearance_qualification_type_current(false);});
    fitting.source=std::make_unique<ReplacementSourceReacquisition>(*fitting.assets,[]{return composition_port->capture_owned_sources();},[]{return composition_port->capture();},[]{return ReplacementSourceProviderDiagnostic{fitting.assets->message(),fitting.assets->last_status(),fitting.assets->held(),fitting.assets->task_object()!=0};});
    auto player_backend=composition_port->backend();player_backend.capture=[](){const auto selected=composition_port->capture_selected();return selected&&selected->persona==0x072b3ff4&&selected->model==0xfbf1dae41545b75dull?composition_port->capture_targeted():composition_port->capture();};
    player_backend.observe_after_release=[](){return composition_port->observe_selected();};
    composition_controller=std::make_unique<CompositionController>(std::move(player_backend),[](const CompositionPlan& plan){if(plan.replacement_model){const auto source=composition_port->replacement_source();return source&&valid_replacement_recipe(plan,*source,outgoing_details(plan.before));}return plan.mandy_identity?valid_mandy_composition_plan(plan,composition_port->planner_lookup()):valid_composition_plan(plan);});
    leaf_api=clothing_leaf_functions();
    clothing_leaf=std::make_unique<ClothingLeafController>(clothing_leaf_backend(leaf_api,[]{return composition_ready();},
        []{if(!leaf_before)return false;return composition_controller->recovery_pending()?composition_controller->recover(GetTickCount64()):composition_controller->recover_external(*leaf_before,GetTickCount64());},
        []{return composition_controller->active()?LeafRecoveryState::Pending:composition_controller->rollback_verified()?LeafRecoveryState::Restored:composition_controller->recovery_pending()?LeafRecoveryState::Refused:LeafRecoveryState::Uncertain;}));
    auto hair_api=leaf_api;
    hair_api.prepare=reinterpret_cast<decltype(hair_api.prepare)>(GetProcAddress(GetModuleHandleW(L"ProjectMandyHost.dll"),"pm_prepare_hairstyle_leaf"));
    hair_room.leaf=std::make_unique<ClothingLeafController>(clothing_leaf_backend(hair_api,[]{return composition_ready();},
        []{if(!hair_room.before)return false;return composition_controller->recovery_pending()?composition_controller->recover(GetTickCount64()):composition_controller->recover_external(*hair_room.before,GetTickCount64());},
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
    auto costume_backend=original_player_backend;
    // The outer preflight owns both source leases until the switch finishes.
    costume_backend.assets.reset();
    costume_switch.original=std::make_unique<OriginalWardrobe>(std::move(costume_backend),original_functions(),
        [](Entity entity){return host->entity_ptr?reinterpret_cast<std::uintptr_t>(host->entity_ptr(&entity)):0ull;},process_creation_token()^0x434f5354554d4501ull);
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
    trainer->set_key_caption([](std::string_view id){return keyboard_bindings.caption(id);});
    trainer->configure_control_hint_hooks(control_hint_caption,control_hint_description,control_hint_action);
    trainer->configure_gesture_test([](bool slam){const auto result=start_power_gesture(slam,GetTickCount64());log("Power gesture test: "+result.message);return result;});
    hint_profile_path=control_hints_file();reload_hint_profile();
    initialize_scene_census();
    trainer->configure_user_appearance(user_appearance_request,[](const std::string& id,bool accepted){if(persistence&&explicit_appearance_action(id)&&!(id=="wardrobe.reset"&&wardrobe_gameplay_pending))persistence->user_result(user_intent_epoch,accepted,GetTickCount64());});
    wchar_t npc_lab[4]{},model_lab[4]{};
    trainer->set_npc_wardrobe_lab(GetEnvironmentVariableW(L"PROJECT_MANDY_NPC_WARDROBE_LAB",npc_lab,4)==1&&npc_lab[0]==L'1');
    trainer->set_model_rebuild_lab(GetEnvironmentVariableW(L"PROJECT_MANDY_MODEL_REBUILD_LAB",model_lab,4)==1&&model_lab[0]==L'1');
    initialize_npc_wardrobe();
    trainer->configure_navigation([]{return feature_qualification.native_profile_verified&&feature_qualification.navigation_profile_verified;});
    trainer->configure_navigation_deferred_moves([]{return feature_qualification.bounded_deferred_moves_verified;},[]{return GetTickCount64();});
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
    {
        // Byte-verified game part functions live in ProjectMandyHost.dll.
        auto proc=[](const char* name){const auto module=GetModuleHandleW(L"ProjectMandyHost.dll");return module?GetProcAddress(module,name):nullptr;};
        using List=int(*)(const void*,std::uint32_t*,std::uint32_t,std::uint32_t*);using SlotList=int(*)(const void*,std::uint32_t,std::uint32_t*,std::uint32_t,std::uint32_t*);
        auto list=[](auto fn,std::vector<std::uint32_t>& out,auto&&... head){if(!fn)return 1;out.assign(1024,0);std::uint32_t count{};const int code=fn(head...,out.data(),1024u,&count);out.resize(code==0?(std::min)(count,1024u):0u);return code;};
        VehicleModsHost vmods;
        vmods.capability=[proc]{const auto fn=reinterpret_cast<std::uint32_t(*)()>(proc("pm_vehicle_mods_capability"));return fn?fn():0u;};
        vmods.slots=[proc,list](Entity car,std::vector<std::uint32_t>& out){return list(reinterpret_cast<List>(proc("pm_vehicle_mods_slots")),out,static_cast<const void*>(&car));};
        vmods.slot_parts=[proc,list](Entity car,std::uint32_t slot,std::vector<std::uint32_t>& out){return list(reinterpret_cast<SlotList>(proc("pm_vehicle_mods_slot_parts")),out,static_cast<const void*>(&car),slot);};
        vmods.slot_item=[proc](Entity car,std::uint32_t slot,std::uint32_t& item){const auto fn=reinterpret_cast<int(*)(const void*,std::uint32_t,std::uint32_t*)>(proc("pm_vehicle_mods_slot_item"));return fn?fn(&car,slot,&item):1;};
        vmods.kit=[proc](Entity car,std::uint32_t& kit){const auto fn=reinterpret_cast<int(*)(const void*,std::uint32_t*)>(proc("pm_vehicle_mods_kit"));return fn?fn(&car,&kit):1;};
        vmods.add=[proc](Entity car,std::uint32_t item){const auto fn=reinterpret_cast<int(*)(const void*,std::uint32_t)>(proc("pm_vehicle_mods_add"));return fn?fn(&car,item):1;};
        vmods.nitrous=[proc](Entity car,float& level,float& capacity){const auto fn=reinterpret_cast<int(*)(const void*,float*,float*)>(proc("pm_vehicle_mods_nitrous"));return fn?fn(&car,&level,&capacity):1;};
        trainer->configure_vehicle_mods(std::move(vmods),[](std::uint64_t address,void* data,std::size_t size){SIZE_T count{};return ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<const void*>(address),data,size,&count)!=0&&count==size;});
    }
    sandbox_port=std::make_unique<NativeSandboxPort>(*native,host,[]{return sandbox_qualification_cache;},[](Entity entity){
        if(sandbox_owned_entities.contains({entity.lo,entity.hi}))return true;
        const auto vehicle=trainer->features().spawned_entity();return entity&&entity.lo==vehicle.lo&&entity.hi==vehicle.hi;
    },current_owner_program);
    story_power_protection=std::make_unique<StoryPowerProtection>(*native,[]{
        StoryProtectionProfile profile{sandbox_process_token,feature_qualification.native_profile_verified&&feature_qualification.sandbox_world_targets_verified&&host&&host->is_blocked&&!host->is_blocked()};
        if(player_transform_port&&player_transform_port->original_player()){const auto& before=*player_transform_port->original_player();profile.retained_actor=before.actor;profile.retained_process=before.process_token;}
        return profile;
    });
    sandbox_port->story_protection([](const SandboxSubject& subject){return story_power_protection?story_power_protection->block_reason(subject):std::string("Story-character protection unavailable");});
    sandbox_controller=std::make_unique<SandboxController>(*sandbox_port,250);trainer->configure_sandbox(sandbox_controller.get());
    sandbox_observation_port=std::make_unique<NativeSandboxObservationPort>(*sandbox_port,*native,
        []{return feature_qualification.native_profile_verified&&feature_qualification.navigation_profile_verified&&feature_qualification.benchmark_native_verified&&host&&host->is_blocked&&!host->is_blocked();},
        []{return feature_qualification.native_profile_verified&&feature_qualification.super_jump_verified;},
        []{return feature_qualification.native_profile_verified&&feature_qualification.sandbox_world_targets_verified&&feature_qualification.player_observation_verified&&feature_qualification.ped_physics_preparation_verified;});
    sandbox_observer=std::make_unique<SandboxObserver>(*sandbox_observation_port);
    trainer->configure_sandbox_observer([]()->ActionResult{if(!sandbox_observer)return {false,"Physics observer is unavailable"};const bool okay=sandbox_observer->capture(GetTickCount64(),sandbox_controller?sandbox_controller->held_subject():std::nullopt);return {okay,sandbox_observer->snapshot().message};});
    trainer->configure_sandbox_controls([]{return sandbox_hotkeys.armed();},[](bool on){return on&&diagnostic_hold_dispatch?true:sandbox_hotkeys.set_armed(on);});
    super_jump_port=std::make_unique<NativeSuperJumpPort>(*native,[]{return SuperJumpQualification{sandbox_process_token,feature_qualification.native_profile_verified&&feature_qualification.super_jump_verified,host&&host->is_blocked&&!host->is_blocked(),feature_qualification.native_profile_verified&&feature_qualification.sandbox_motion_verified};},
        []{return host_owner_tick_available(host)&&host->script_owner_tick()==0;});
    super_jump_controller=std::make_unique<SuperJumpController>(*super_jump_port);
    neo_flight_port=std::make_unique<NativeNeoFlightPort>(*native,*super_jump_port,[]()->std::optional<Vec3>{
        if(!sandbox_port||!feature_qualification.sandbox_rendered_view_verified)return std::nullopt;
        const auto view=sandbox_port->gameplay_view();if(!view)return std::nullopt;
        const auto forward=sandbox_forward(view->rotation);if(!std::isfinite(forward.x)||!std::isfinite(forward.y)||!std::isfinite(forward.z))return std::nullopt;
        return forward;
    },[]{return host_owner_tick_available(host)&&host->script_owner_tick()==0;});
    neo_flight=std::make_unique<NeoFlightController>(*neo_flight_port);
    trainer->configure_flight_toggle([]()->ActionResult{
        if(!neo_flight||!neo_flight->enabled())return {false,"Turn on powers and Neo flight first"};
        trainer->show(false);const bool ok=neo_flight->toggle(GetTickCount64());return {ok,neo_flight->message()};
    });
    air_dash_port=std::make_unique<NativeAirDashPort>(*native,[]{return AirDashQualification{sandbox_process_token,feature_qualification.native_profile_verified&&feature_qualification.super_jump_verified,feature_qualification.sandbox_rendered_view_verified,host&&host->is_blocked&&!host->is_blocked()};});
    air_dash_controller=std::make_unique<AirDashController>(*air_dash_port);
    landing_protection=std::make_unique<LandingProtection>([](Entity actor,bool on){
        if(!native->available("SET_ENTITY_INVINCIBLE"))return false;
        native->call("SET_ENTITY_INVINCIBLE",{actor.lo,actor.hi,on?1ull:0ull});return true;
    },[](Entity actor,bool on){
        // No ragdoll getter exists in this build, so landing restores the
        // game's default of ragdoll allowed.
        if(!native->available("SET_PED_CAN_RAGDOLL"))return false;
        native->call("SET_PED_CAN_RAGDOLL",{actor.lo,actor.hi,on?0ull:1ull});return true;
    });
    trainer->configure_air_dash([]{return air_dash_controller&&air_dash_controller->enabled();},[](bool on)->ActionResult{
        if(!air_dash_controller||!air_dash_port)return {false,"Air dash is unavailable"};
        if(on){const auto why=air_dash_port->blocked();if(!why.empty())return {false,why};}
        air_dash_controller->set_enabled(on);return {true,air_dash_controller->message()};
    },[]{return air_dash_port?air_dash_port->blocked():std::string("Air dash is unavailable");});
    air_steering_port=std::make_unique<NativeAirSteeringPort>(*native,[]{return AirSteeringQualification{sandbox_process_token,feature_qualification.native_profile_verified&&feature_qualification.super_jump_verified,feature_qualification.sandbox_rendered_view_verified,host&&host->is_blocked&&!host->is_blocked()};});
    air_steering_controller=std::make_unique<AirSteeringController>(*air_steering_port);
    trainer->configure_air_steering([]{return air_steering_controller&&air_steering_controller->enabled();},[](bool on)->ActionResult{
        if(!air_steering_controller||!air_steering_port)return {false,"Air steering is unavailable"};
        if(on){const auto why=air_steering_port->blocked();if(!why.empty())return {false,why};if(gameplay_busy()||trainer->travel().active()||trainer->features().active()||trainer->vehicle_control_pending()||sandbox_controller->active()||(vehicle_hop_controller&&vehicle_hop_controller->active())||(player_transform_controller&&player_transform_controller->active())||(area_power_active()))return {false,"Finish the current movement/player operation first"};if(super_jump_controller)super_jump_controller->set_enabled(false);if(air_dash_controller)air_dash_controller->set_enabled(false);}
        air_steering_controller->set_enabled(on);return {true,air_steering_controller->message()};
    },[]{return air_steering_port?air_steering_port->blocked():std::string("Air steering is unavailable");});
    trainer->configure_vehicle_controls([]{return VehicleControlQualification{sandbox_process_token,feature_qualification.native_profile_verified&&feature_qualification.vehicle_hop_verified,host&&host->is_blocked&&!host->is_blocked(),feature_qualification.vehicle_repair_verified,feature_qualification.vehicle_upright_verified,feature_qualification.vehicle_boost_verified,feature_qualification.vehicle_clean_verified};});
    trainer->configure_motion_guard([](const std::string& id)->std::string{
        if(id=="player.story.switch"&&((player_transform_controller&&player_transform_controller->active())||gameplay_busy()||
            (sandbox_controller&&sandbox_controller->active())))return "Finish the current player action before switching";
        const bool motion=id=="player.story.switch"||id.starts_with("teleport.")||id=="benchmark.return"||id.starts_with("replacement.")||id.starts_with("mandy.")||id.starts_with("player.model.")||id.starts_with("vehicle.")||id=="sandbox.hold"||id=="sandbox.blast"||id=="sandbox.slam"||id=="sandbox.noclip"||id=="sandbox.free_camera"||id=="player.super_jump"||id=="player.air_dash";
        if(motion&&reticle_travel&&reticle_travel->active()&&id!="teleport.cancel"&&id!="teleport.unfreeze"&&id!="teleport.read"&&id!="teleport.save")return "Finish or cancel the current reticle query before another movement action";
        if((id=="player.super_jump"||id=="player.air_dash"||id=="sandbox.noclip"||id=="sandbox.free_camera")&&trainer->toggled(id))return {};
        if((id=="weapons.give"||id=="weapons.giveall"||id=="weapons.equip"||id.starts_with("weapons.select.")||id.starts_with("weapons.set"))&&(animal_loadout_queued||(animal_loadout&&animal_loadout->status().submitted&&!animal_loadout->status().verified&&native&&sandbox_same(slot_value<Entity>(native->call("PLAYER_PED_ID",{})),animal_loadout->status().actor))))return "Wait for the bounded model attack-loadout inventory request; it will not be repeated";
        if(player_transform_controller&&player_transform_controller->active()&&(id.starts_with("replacement.")||id.starts_with("mandy.")||id.starts_with("wardrobe.")))return "Wait for player recreation and owned cleanup before changing appearance";
        if(!motion||id=="vehicle.read"||id=="teleport.read"||id=="teleport.save"||id=="teleport.unfreeze"||id=="player.model.status"||id=="player.model.recover"||id=="player.model.continue")return {};
        if(area_power_active())return "Finish the current area power before another movement action";
        if(trainer->vehicle_control_pending())return "Wait for the pending vehicle action; it will not be repeated";
        if(air_steering_controller&&air_steering_controller->enabled())return "Turn off Air steering before starting another movement action";
        if((id=="vehicle.fix"||id=="vehicle.clean"||id.starts_with("vehicle.controls."))&&(gameplay_busy()||trainer->travel().active()||trainer->features().active()||sandbox_controller->active()||(vehicle_hop_controller&&vehicle_hop_controller->active())||(player_transform_controller&&player_transform_controller->active())||(area_power_active())))return "Finish the current movement/player operation before changing the vehicle";
        return {};
    });
    vehicle_hop_port=std::make_unique<NativeVehicleHopPort>(*native,[]{return VehicleHopQualification{sandbox_process_token,feature_qualification.native_profile_verified&&feature_qualification.vehicle_hop_verified,host&&host->is_blocked&&!host->is_blocked()};});
    vehicle_hop_controller=std::make_unique<VehicleHopController>(*vehicle_hop_port);
    trainer->configure_vehicle_hop([]()->ActionResult{
        if(!vehicle_hop_controller)return {false,"Vehicle jump is unavailable"};
        if(gameplay_busy()||trainer->travel().active()||trainer->features().active()||(sandbox_controller&&sandbox_controller->active())||(player_transform_controller&&player_transform_controller->active()))return {false,"Wait for the current player operation"};
        const auto now=GetTickCount64();const auto action=vehicle_hop_controller->request(now);
        if(action.ok&&action.pending){vehicle_hop_resume_at=now+250;trainer->show(false);}
        return {action.ok,action.message};
    },[]{return vehicle_hop_port?vehicle_hop_port->blocked():std::string("Vehicle jump is unavailable");});
    player_transform_port=std::make_unique<NativePlayerRecreationPort>(host,*native,
        [](std::uint64_t at,void* out,std::size_t bytes){SIZE_T read{};return ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<const void*>(at),out,bytes,&read)&&read==bytes;},
        []{return GetTickCount64();},
        []{return PlayerTransformQualification{feature_qualification.native_profile_verified,false,feature_qualification.player_observation_verified,feature_qualification.sandbox_camera_verified,sandbox_process_token,feature_qualification.player_recreation_verified,feature_qualification.sandbox_world_targets_verified,feature_qualification.sandbox_world_targets_verified,feature_qualification.sandbox_motion_verified,feature_qualification.player_recreation_verified?feature_qualification.title_base:0,feature_qualification.player_handoff_vm_verified,feature_qualification.player_handoff_vm_offset,feature_qualification.player_handoff_vm_program,feature_qualification.navigation_profile_verified&&feature_qualification.bounded_deferred_moves_verified,feature_qualification.candidate_pair_verified,feature_qualification.sandbox_world_targets_verified};},
        []{return SpawnHostQualification{feature_qualification.native_profile_verified,feature_qualification.spawn_ped_verified,feature_qualification.spawn_cleanup_verified,sandbox_process_token,0,feature_qualification.spawn_ped_task_type,0};},[](std::string message){log(message);},[](std::uint64_t program,std::uint32_t offset){
            if(!feature_qualification.player_handoff_vm_verified||program!=feature_qualification.player_handoff_vm_program||offset!=feature_qualification.player_handoff_vm_offset)return false;
            const auto module=GetModuleHandleW(L"ProjectMandyHost.dll");using Prepare=std::uint32_t(*)(std::uint64_t);
            const auto prepare=module?reinterpret_cast<Prepare>(GetProcAddress(module,"pm_player_handoff_thunk_prepare")):nullptr;
            return prepare&&prepare(program)==offset;
        },PlayerHandoffScheduleTransport{
            [](){const auto module=GetModuleHandleW(L"ProjectMandyHost.dll");const auto capability=module?reinterpret_cast<PlayerHandoffScheduleCapability>(GetProcAddress(module,"pm_player_handoff_schedule_capability")):nullptr;return capability&&capability()==1;},
            [](const PlayerHandoffScheduleRequest& request)->std::optional<PlayerHandoffScheduleReceipt>{
                const auto module=GetModuleHandleW(L"ProjectMandyHost.dll");const auto submit=module?reinterpret_cast<PlayerHandoffScheduleSubmit>(GetProcAddress(module,"pm_player_handoff_schedule")):nullptr;
                PlayerHandoffScheduleReceipt receipt;return submit&&submit(&request,&receipt)==1?std::optional{receipt}:std::nullopt;
            },
            [](std::uint64_t process,std::uint64_t correlation)->std::optional<PlayerHandoffScheduleReceipt>{
                const auto module=GetModuleHandleW(L"ProjectMandyHost.dll");const auto poll=module?reinterpret_cast<PlayerHandoffSchedulePoll>(GetProcAddress(module,"pm_player_handoff_schedule_status")):nullptr;
                PlayerHandoffScheduleReceipt receipt;return poll&&poll(process,correlation,&receipt)==1?std::optional{receipt}:std::nullopt;
            }});
    player_transform_controller=std::make_unique<PlayerTransformController>(player_transform_port->hooks());
    {
        BodyShapeExports exports;
        if(const auto module=GetModuleHandleW(L"ProjectMandyHost.dll")){
            exports.capability=reinterpret_cast<decltype(exports.capability)>(GetProcAddress(module,"pm_body_shape_capability"));
            exports.read=reinterpret_cast<decltype(exports.read)>(GetProcAddress(module,"pm_body_shape_read"));
            exports.write=reinterpret_cast<decltype(exports.write)>(GetProcAddress(module,"pm_body_shape_write"));
            exports.size_read=reinterpret_cast<decltype(exports.size_read)>(GetProcAddress(module,"pm_body_shape_size_read"));
            exports.size_write=reinterpret_cast<decltype(exports.size_write)>(GetProcAddress(module,"pm_body_shape_size_write"));
        }
        body_shape=std::make_unique<BodyShape>(native_body_shape_backend(*native,exports,[]()->std::string{
            wchar_t consent[4]{};if(GetEnvironmentVariableW(L"PROJECT_MANDY_EXPERIMENTAL",consent,4)!=1||consent[0]!=L'1')return "Body shape needs PROJECT_MANDY_EXPERIMENTAL=1 at launch";
            if(!feature_qualification.native_profile_verified||!feature_qualification.body_shape_verified)return "Body shape is not qualified for this game process";
            if(!host||!host->entity_ptr||(host->is_blocked&&host->is_blocked()))return "The host is not ready";
            return {};
        },[](Entity ped)->std::uint64_t{return host&&host->entity_ptr?reinterpret_cast<std::uintptr_t>(host->entity_ptr(&ped)):0;}));
        trainer->configure_body_shape(body_shape.get());
    }
    reticle_vehicle_entry=std::make_unique<ReticleVehicleEntry>(*native,[]{
        const bool ready=host&&host->is_blocked&&!host->is_blocked();
        return ReticleVehicleEntryQualification{sandbox_process_token,feature_qualification.native_profile_verified&&feature_qualification.reticle_vehicle_entry_verified,ready,ready};
    });
    reticle_travel=std::make_unique<ReticleTravel>(*native,[]()->std::optional<CameraProbeFrame>{
        if(!sandbox_port||!feature_qualification.native_profile_verified||!feature_qualification.navigation_profile_verified||!feature_qualification.sandbox_camera_ray_verified||!feature_qualification.sandbox_rendered_view_verified)return {};
        const auto actor=sandbox_port->current();const auto view=sandbox_port->gameplay_view();
        if(!actor||!view)return {};
        return CameraProbeFrame{actor->entity,actor->model,actor->process,view->position,sandbox_forward(view->rotation)};
    },[](Vec3 destination){
        const auto x=trainer->number("teleport.x"),y=trainer->number("teleport.y"),z=trainer->number("teleport.z");
        struct RestoreNumbers {double x,y,z;~RestoreNumbers(){trainer->set_number("teleport.x",x);trainer->set_number("teleport.y",y);trainer->set_number("teleport.z",z);}} restore{x,y,z};
        if(!trainer->set_number("teleport.x",destination.x)||!trainer->set_number("teleport.y",destination.y)||!trainer->set_number("teleport.z",destination.z))return false;
        // The normal route captures immutable XYZ and handles preserved-look
        // ownership before its existing collision / freeze-release transaction.
        const auto result=trainer->activate("teleport.apply");
        if(result.ok&&neo_flight&&neo_flight->flying())neo_flight->stop("reticle travel took over");
        log("Reticle destination: "+result.message);return result.ok;
    },[](const CameraSurfaceHit& hit,std::uint64_t now)->ReticleLandingDecision{
        using Kind=ReticleLandingDecision::Kind;
        if(!hit.entity)return {};
        const auto vehicle=native->checked_call("IS_ENTITY_A_VEHICLE",{hit.entity.lo,hit.entity.hi});
        if(vehicle.state!=NativeCallState::Returned)return {Kind::Refused,"Landing target could not be classified; nothing moved"};
        if(vehicle.values[0]&255){
            reticle_vehicle_target=hit.entity;if(reticle_vehicle_generation!=UINT64_MAX)++reticle_vehicle_generation;
            const bool accepted=reticle_vehicle_entry&&reticle_vehicle_entry->begin(hit.entity,now);
            const auto message=reticle_vehicle_entry?reticle_vehicle_entry->result().message:std::string("Vehicle entry unavailable");
            if(accepted&&neo_flight&&neo_flight->flying())neo_flight->stop("vehicle entry took over");
            log("Reticle vehicle: "+message);
            return {accepted?Kind::Submitted:Kind::Refused,message}; // never fall through to a moving roof drop
        }
        const auto ped=native->checked_call("IS_ENTITY_A_PED",{hit.entity.lo,hit.entity.hi});
        if(ped.state!=NativeCallState::Returned||(ped.values[0]&255))return {Kind::Refused,"Aim at solid ground or a vehicle; people are not landing surfaces"};
        if(!feature_qualification.super_jump_verified)return {Kind::Refused,"Landing-object motion cannot be checked yet"};
        const auto speed=native->checked_call("GET_ENTITY_SPEED_VECTOR",{hit.entity.lo,hit.entity.hi,0});
        if(speed.state!=NativeCallState::Returned)return {Kind::Refused,"Landing-object motion readback is unavailable"};
        const auto v=slot_value<Vec3>(speed.values);
        if(!sandbox_finite(v)||v.x*v.x+v.y*v.y+v.z*v.z>.0625f)return {Kind::Refused,"This moving object has no qualified safe landing; nothing moved"};
        return {};
    });
    diagnostic_camera_aim=std::make_unique<CameraAimController>(*native,[]{return CameraAimQualification{sandbox_process_token,
        feature_qualification.native_profile_verified&&feature_qualification.camera_aim_verified,
        host&&host->is_blocked&&!host->is_blocked()};});
    diagnostic_camera_wake=std::make_unique<CameraWakeController>(*native,[]{return CameraWakeQualification{sandbox_process_token,
        feature_qualification.native_profile_verified&&feature_qualification.camera_aim_verified,
        host&&host->is_blocked&&!host->is_blocked()};});
    reticle_travel->configure_preparation([](Vec3 point)->ReticlePreparationDecision{
        using Kind=ReticlePreparationDecision::Kind;
        if(!native||!trainer||!feature_qualification.native_profile_verified||!feature_qualification.navigation_profile_verified||
           !host||!host->is_blocked||host->is_blocked()||!native->checked_calls_available())return {Kind::Refused,"Distant collision preparation is unavailable"};
        if(trainer->travel().active()||trainer->travel().focus_owned()||deferred_travel||trainer->benchmark().active())return {Kind::Refused,"Another travel service owns streaming focus"};
        if(reticle_focus_process&&reticle_focus_process!=sandbox_process_token)return {Kind::Uncertain,"Previous-process focus cannot be reused"};
        const auto prior=reticle_focus_process;reticle_focus_process=sandbox_process_token;
        const auto focus=native->checked_call("SET_FOCUS_POS_AND_VEL",{xy_slot(point),fslot(point.z),0,0});
        if(focus.state==NativeCallState::NotSubmitted||focus.state==NativeCallState::Unavailable){reticle_focus_process=prior;return {prior?Kind::Uncertain:Kind::Refused,"Streaming focus was not submitted"};}
        if(focus.state!=NativeCallState::Returned)return {Kind::Uncertain,"Streaming focus outcome is uncertain; release before travel"};
        const auto collision=native->checked_call("REQUEST_COLLISION_AT_COORD",{xy_slot(point),fslot(point.z)});
        if(collision.state!=NativeCallState::Returned)return {Kind::Uncertain,"Collision request did not confirm; release owned focus"};
        return {Kind::Acquired,"Distant collision requested; destination still requires a real surface hit"};
    },[]{
        if(!reticle_focus_process)return true;
        if(reticle_focus_process!=sandbox_process_token||!native||!feature_qualification.native_profile_verified||!feature_qualification.navigation_profile_verified||
           !host||!host->is_blocked||host->is_blocked()||!native->checked_calls_available()||trainer->travel().focus_owned())return false;
        const auto cleared=native->checked_call("CLEAR_FOCUS",{});
        if(cleared.state!=NativeCallState::Returned)return false;
        reticle_focus_process=0;return true;
    });
    trainer->configure_reticle_travel([]()->ActionResult{
        if(!reticle_travel)return {false,"Reticle travel is unavailable"};
        if(const auto queued=release_held_before_power(SandboxHotkeys::ReticleTeleport,GetTickCount64()))return *queued;
        if(reticle_vehicle_entry&&reticle_vehicle_entry->active())return {false,"A submitted vehicle entry is still being observed; no repeat entry was sent"};
        if(movement_busy()||trainer->travel().active()||deferred_travel||trainer->features().active()||trainer->vehicle_control_pending()||(sandbox_controller&&sandbox_controller->active())||(area_power_active())||(player_transform_controller&&player_transform_controller->active())||(animal_attack&&animal_attack->active()))return {false,"Drop the held target and finish current player cleanup before reticle travel"};
        reticle_travel->configure_reach(static_cast<float>(trainer->number("teleport.reach")),static_cast<unsigned>(trainer->number("teleport.stream_wait")));
        const auto now=GetTickCount64();const auto delay=current_power_dispatch_delay(now);const bool okay=reticle_travel->begin(now);if(okay){reticle_requires_powers=sandbox_hotkeys.armed();reticle_travel_resume_at=now+delay;trainer->show(false);}return {okay,reticle_travel->message()};
    });
    nearby_doors=std::make_unique<NearbyDoors>(*native,[]{return NearbyDoorProfile{sandbox_process_token,feature_qualification.native_profile_verified&&feature_qualification.nearby_doors_verified};});
    trainer->configure_nearby_doors([]{return nearby_doors&&nearby_doors->enabled();},[](bool enabled){if(!nearby_doors)return ActionResult{false,"Nearby-door service unavailable"};const bool ok=nearby_doors->enable(enabled);return ActionResult{ok,nearby_doors->message()};},[]{return feature_qualification.native_profile_verified&&feature_qualification.nearby_doors_verified?std::string{}:std::string{"Nearby-door call contracts are not qualified for this process"};});
    animal_attack_target=std::make_unique<AnimalAttackTarget>(*native,[]{
        AnimalWorldSample out;if(!host||host->major!=1||host->size<kBaseHostApiSize||!host->world_get_all)return out;
        std::array<Entity,601> refs{};refs[600]={0x718293a4b5c6d7e8ull,0x1928374655aabbccull};
        const int count=host->world_get_all(0,refs.data(),600);
        if(count<0||refs[600].lo!=0x718293a4b5c6d7e8ull||refs[600].hi!=0x1928374655aabbccull)return out;
        out.available=true;out.truncated=count>600;out.entities.assign(refs.begin(),refs.begin()+std::min(count,600));return out;
    },[](Entity e){return player_transform_controller&&player_transform_controller->result().model_changed&&sandbox_same(e,player_transform_controller->result().before.actor);});
    animal_attack=std::make_unique<AnimalAttack>(*native,[]{return AnimalAttackProfile{sandbox_process_token,feature_qualification.native_profile_verified&&feature_qualification.animal_attack_verified&&feature_qualification.animal_loadout_verified&&feature_qualification.sandbox_camera_ray_verified&&feature_qualification.sandbox_rendered_view_verified&&host&&host->is_blocked&&!host->is_blocked(),[](std::uint64_t key){return feature_qualification.animal_loadouts.contains(key);}};},[]()->std::optional<SandboxSubject>{
        if(!animal_attack_target||!sandbox_port)return {};
        const auto view=sandbox_port->gameplay_view();if(!view)return {};
        const auto actor=slot_value<Entity>(native->call("PLAYER_PED_ID",{}));
        const auto model=native->call("GET_ENTITY_MODEL",{actor.lo,actor.hi})[0];
        return animal_attack_target->select({actor,model,sandbox_process_token,view->position,sandbox_forward(view->rotation)},GetTickCount64());
    });
    trainer->configure_animal_charge([]{const auto result=queue_animal_charge(GetTickCount64(),250);if(result.ok)trainer->show(false);return result;});
    trainer->configure_animal_attack([]{if(animal_reaction_observing)return ActionResult{false,"Nearby reaction observation is finishing"};const auto result=queue_animal_combat_intent(GetTickCount64(),250);if(result.ok)trainer->show(false);return result;},[]{animal_attack_requested=false;animal_combat_intent=false;if(animal_attack)animal_attack->cancel("Animal charge cancelled by player");if(animal_combat)animal_combat->cancel("Animal attack cancellation requested");return ActionResult{true,animal_combat?animal_combat->status().message:"No animal attack active"};},[]{
        if(!animal_attack_target||!animal_attack||!animal_attack->eligible())return ActionResult{false,"Switch to a qualified animal before checking reactions"};
        if(animal_attack->active()||animal_attack_requested||animal_reaction_observing)return ActionResult{false,"Finish the current attack or reaction observation"};
        animal_attack_target->cancel();animal_reaction_observing=true;animal_reaction_deadline=GetTickCount64()+2500;animal_reaction_notice="Observing nearby NPC behavior without changing it";trainer->show(false);return ActionResult{true,animal_reaction_notice};
    });
    trainer->configure_model_attacks([]{return queue_animal_loadout(GetTickCount64(),++sequence);});
    animal_intimidation=std::make_unique<AnimalIntimidation>(*native,[]{return AnimalAttackProfile{sandbox_process_token,feature_qualification.native_profile_verified&&feature_qualification.animal_attack_verified&&host&&host->is_blocked&&!host->is_blocked(),[](std::uint64_t key){return feature_qualification.animal_loadouts.contains(key);}};});
    trainer->configure_animal_intimidation([]{return animal_intimidation&&animal_intimidation->enabled();},[](bool value){if(!animal_intimidation)return ActionResult{false,"Animal intimidation is unavailable"};const bool okay=animal_intimidation->enable(value);return ActionResult{okay,animal_intimidation->message()};});

    force_blast_port=std::make_unique<NativeForceBlastPort>(*sandbox_port,host,native.get());
    power_contact=std::make_unique<PowerContact>(*native,[]{return PowerContactProfile{sandbox_process_token,feature_qualification.native_profile_verified&&feature_qualification.power_contact_verified};});
    power_crime=std::make_unique<PowerCrime>(*native,[]{return PowerCrimeProfile{sandbox_process_token,feature_qualification.native_profile_verified&&feature_qualification.power_crime_verified,trainer&&trainer->toggled("wanted.never")};});
    configure_live_money_heat();
    heat_aim=std::make_unique<HeatAim>(*native);
    heat_transfer=std::make_unique<HeatTransfer>(*native,[](std::string text){
        const auto& s=trainer->live_heat().status();
        log("Transfer Heat "+text+" search_cached="+std::to_string(s.level)+"/"+std::to_string(s.records)+
            " scan="+std::to_string(s.scanning)+" serial="+std::to_string(s.serial));
    },[]()->std::optional<std::uint32_t>{
        if(!report_capacity(story_read,feature_qualification.title_base)){
            log("Police report withheld for capacity");return {};
        }
        return incident_class(story_read,feature_qualification.title_base);
    },[](Entity e,bool enabled){
        if(!host||!host->entity_ptr||!host->is_blocked||host->is_blocked()||
           !feature_qualification.conflict_reads_verified)return false;
        return change_responder_role(story_read,feature_qualification.title_base,
            [&]{return reinterpret_cast<std::uintptr_t>(host->entity_ptr(&e));},toggle_law_bit,enabled);
    });
    trainer->configure_npc_control([](std::string_view action,unsigned scope,unsigned stars,unsigned intensity)->ActionResult{
        const auto ok=heat_transfer->control(host,feature_qualification,GetTickCount64(),sandbox_process_token,
            !police_response.active()&&power_crime&&!power_crime->active(),heat_aim.get(),action,scope,stars,intensity);
        return {ok,heat_transfer->message()};
    });
    trainer->configure_conflict([](bool suspects,bool rogue)->ActionResult{
        if(!suspects&&!rogue){
            const bool started=heat_transfer->control(host,feature_qualification,GetTickCount64(),sandbox_process_token,
                !police_response.active(),nullptr,"npc.attack",2,5,2);
            return {started,heat_transfer->message()};
        }
        const bool allowed=!police_response.active()&&(!rogue||(power_crime&&!power_crime->active()));
        const auto accepted=heat_transfer->begin_responders(host,feature_qualification,GetTickCount64(),sandbox_process_token,
            allowed,true,suspects,false,rogue);
        return {accepted,heat_transfer->message()};
    });
    trainer->configure_mark_responders([](bool all_nearby)->ActionResult{
        const bool allowed=!police_response.active()&&power_crime&&!power_crime->active();
        const auto accepted=heat_transfer->begin_responders(host,feature_qualification,GetTickCount64(),sandbox_process_token,allowed,false,false,all_nearby);
        return {accepted,heat_transfer->message()};
    });
    trainer->configure_mark_npc([](unsigned stars,bool patrol)->ActionResult{
        const bool allowed=!police_response.active()&&power_crime&&!power_crime->active();
        const auto accepted=heat_transfer->begin(host,feature_qualification,GetTickCount64(),sandbox_process_token,allowed,nullptr,stars,patrol);
        return {accepted,heat_transfer->message()};
    });
    trainer->configure_transfer_heat([]()->ActionResult{
        const bool allowed=!trainer->toggled("wanted.lock")&&!trainer->toggled("wanted.never")&&
            !police_response.active()&&power_crime&&!power_crime->active();
        const auto accepted=heat_transfer->begin(host,feature_qualification,GetTickCount64(),sandbox_process_token,allowed,heat_aim.get());
        if(accepted&&trainer->live_heat().available()&&!trainer->live_heat().status().scanning)
            trainer->live_heat().activate("wanted.heat.level");
        return {accepted,heat_transfer->message()};
    });
    trainer->configure_wanted_level([](unsigned desired)->ActionResult{
        if(!power_crime)return {false,"Wanted-level control unavailable"};
        const auto now=GetTickCount64();
        if(heat_transfer)heat_transfer->track_player(host,feature_qualification,now,sandbox_process_token);
        const bool accepted=power_crime->request_level(next_power_pulse(),desired,now);
        return {accepted,power_crime->message()};
    },[]{return power_crime?power_crime->current_level():std::nullopt;},[]{return !feature_qualification.native_profile_verified||!feature_qualification.power_crime_verified?std::string("Wanted-level contract is unavailable"):power_crime&&power_crime->active()?std::string("One wanted request is awaiting readback"):std::string{};});
    force_blast_port->contact(power_contact.get());
    sandbox_port->configure_power_contact([](const SandboxSubject& subject){if(power_contact)power_contact->submit(subject.entity,subject.model,subject.process);});
    force_blast_controller=std::make_unique<ForceBlastController>(*force_blast_port);
    trainer->configure_powers([]()->ActionResult{
        if(!force_blast_controller)return {false,"Force blast is unavailable"};
        if(const auto queued=release_held_before_power(SandboxHotkeys::ForcePush,GetTickCount64()))return *queued;
        if(area_power_active()||gameplay_busy()||trainer->travel().active()||trainer->features().active()||sandbox_controller->active())return {false,"Wait for the current player operation"};
        force_blast_requires_equipped=sandbox_hotkeys.armed();
        const auto now=GetTickCount64();const auto result=force_blast_controller->begin(now);
        if(result.ok){force_blast_pulse=next_power_pulse();force_blast_resume_at=now+current_power_dispatch_delay(now);trainer->show(false);}return {result.ok,result.message};
    },[]{return !force_blast_port?std::string("Force blast is unavailable"):force_blast_controller->active()?std::string("Wait for the current force blast"):sandbox_controller&&sandbox_controller->mode()==SandboxController::Mode::Telekinesis?std::string{}:force_blast_port->blocked();},
    []{return super_jump_controller&&super_jump_controller->enabled();},[](bool on)->ActionResult{
        if(!super_jump_controller||!super_jump_port)return {false,"Super jump is unavailable"};
        if(on){const auto why=super_jump_port->blocked();if(!why.empty())return {false,why};}
        super_jump_controller->set_enabled(on);return {true,super_jump_controller->message()};
    },[]{return super_jump_port?super_jump_port->blocked():std::string("Super jump is unavailable");});
    lightning=std::make_unique<LightningStrike>(*native);
    trainer->configure_lightning([]()->ActionResult{
        if(!lightning)return {false,"Lightning is unavailable"};
        const bool ok=lightning->begin(GetTickCount64(),sandbox_process_token,lightning_qualified());
        if(ok){lightning_requires_powers=sandbox_hotkeys.armed();trainer->show(false);}
        return {ok,lightning->message()};
    },[]()->std::string{
        if(!lightning)return "Lightning is unavailable";
        if(trainer->travel().active()||deferred_travel||(reticle_travel&&reticle_travel->active()))
            return "Finish the current teleport before aiming lightning";
        return lightning->blocked(lightning_qualified());
    });
    force_slam_controller=std::make_unique<ForceSlamController>(*force_blast_port);
    trainer->configure_force_slam([]()->ActionResult{
        if(!force_slam_controller||!force_blast_port)return {false,"Force slam is unavailable"};
        if(const auto queued=release_held_before_power(SandboxHotkeys::ForceSlam,GetTickCount64()))return *queued;
        if(area_power_active()||gameplay_busy()||trainer->travel().active()||trainer->features().active()||sandbox_controller->active()||(player_transform_controller&&player_transform_controller->active())||trainer->vehicle_control_pending())return {false,"Drop the held target and finish the current power or player operation"};
        force_slam_requires_equipped=sandbox_hotkeys.armed();const auto now=GetTickCount64();
        const auto result=force_slam_controller->begin(now);
        if(result.ok){force_slam_pulse=next_power_pulse();force_slam_resume_at=now+current_power_dispatch_delay(now);trainer->show(false);}return {result.ok,result.message};
    },[]{return !force_slam_controller||!force_blast_port?std::string("Force slam is unavailable"):area_power_active()?std::string("Finish the current area power first"):sandbox_controller&&sandbox_controller->mode()==SandboxController::Mode::Telekinesis?std::string{}:force_blast_port->blocked();});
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
        if(body_shape){const auto release=body_shape->prepare_swap();if(!release.ok)return {false,release.message};}
        {const auto disabled=keep_look_policy(false,false);if(!disabled.ok)return disabled;}
        if(animal_attack)animal_attack->cancel("Animal attack stopped before model change");animal_attack_requested=false;
        replacement_startup_pending=replacement_startup_redirect=false;sandbox_hotkeys.clear();if(super_jump_controller)super_jump_controller->set_enabled(false);if(air_dash_controller)air_dash_controller->set_enabled(false);if(air_steering_controller)air_steering_controller->set_enabled(false);
        const auto now=GetTickCount64();const auto accepted=player_transform_controller->begin({key,++sequence},now);
        if(accepted){player_transform_resume_at=now+250;trainer->show(false);}
        return {accepted,player_transform_controller->result().message};
    };
    trainer->configure_player_models(playable_models,transform,[]()->ActionResult{
        if(!player_transform_controller||!player_transform_port)return {false,"Original-body return is unavailable"};
        if(player_transform_controller->active())return {false,player_transform_controller->result().message};
        const auto& original=player_transform_port->original_player();
        if(!original||!player_transform_port->original_available())return {false,"Captured original body is unavailable or was retired; start a fresh story session. No duplicate body will be spawned"};
        if(appearance_busy()||(sandbox_spawner&&sandbox_spawner->busy())||wardrobe_gameplay_pending||trainer->travel().active()||trainer->features().active()||(sandbox_controller&&sandbox_controller->active())||(vehicle_hop_controller&&vehicle_hop_controller->active())||trainer->vehicle_control_pending()||area_power_active())return {false,"Finish the current player or movement operation before returning to the original body"};
        if(body_shape){const auto release=body_shape->prepare_swap();if(!release.ok)return {false,release.message};}
        {const auto disabled=keep_look_policy(false,false);if(!disabled.ok)return disabled;}
        if(animal_attack)animal_attack->cancel("Animal attack stopped before original-body return");animal_attack_requested=false;
        replacement_startup_pending=replacement_startup_redirect=false;sandbox_hotkeys.clear();if(super_jump_controller)super_jump_controller->set_enabled(false);if(air_dash_controller)air_dash_controller->set_enabled(false);if(air_steering_controller)air_steering_controller->set_enabled(false);
        const auto now=GetTickCount64();const auto accepted=player_transform_controller->begin_return_existing(*original,++sequence,now);
        if(accepted){player_transform_resume_at=now+250;trainer->show(false);}
        return {accepted,player_transform_controller->result().message};
    },[]()->ActionResult{
        if(!player_transform_controller)return {false,"Player-model switching is unavailable"};player_transform_controller->recover(GetTickCount64());return {true,player_transform_controller->result().message};
    },[]{return player_transform_controller?player_transform_controller->result().message:std::string("Unavailable");},[]{return player_transform_port?player_transform_port->blocker():std::string("Unavailable");},[]{return player_transform_controller&&player_transform_controller->active();});
    // Preferences contain model keys only; they are not session authority.
    const auto favorite_root=replacement_setting(L"PROJECTMANDY_USER_SETTINGS_DIR");
    const auto local_root=replacement_setting(L"LOCALAPPDATA");
    const auto favorite_path=(favorite_root.empty()?std::filesystem::path(local_root)/L"ProjectMandy"/L"trainer-settings":std::filesystem::path(favorite_root))/L"model_favorites.json";
    std::vector<std::uint64_t> favorite_keys;
    for(const auto& model:playable_models)if(suggested_model_favorite(model))favorite_keys.push_back(model.key);
    fitting.directory=favorite_path.parent_path()/L"outfits";
    trainer->configure_studio(fitting_action);
    trainer->configure_hair(parse_hairstyles(read_file(favorite_path.parent_path()/L"hairstyles.private.txt",384u<<10)),keep_hair);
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
        check_wardrobe_wait(GetTickCount64());
        // Keep the existing query alive before any UI work or 250 ms reticle
        // resume gate. This does not acquire a new target or authorize travel.
        if(reticle_travel)reticle_travel->service();
        if(lightning){
            const bool pending=lightning->active();
            const auto tick=GetTickCount64();
            const bool allowed=pending&&(focused_process()==GetCurrentProcessId()||diagnostic_action_lease.allows(DiagnosticActionLease::Reticle,tick))
                &&(!lightning_requires_powers||sandbox_hotkeys.armed())&&!trainer->open()&&!host_settings_open()
                &&!launch_catalog_inputs.blocked()&&trainer->toggled("settings.experimental")&&!trainer->travel().active()
                &&!deferred_travel&&(!reticle_travel||!reticle_travel->active());
            lightning->advance(tick,sandbox_process_token,lightning_qualified(),allowed);
            if(pending&&!lightning->active()){
                // Never rescan around a lightning hit. A static surface has
                // no body to move, and a busy power keeps its own transaction.
                if(lightning->submitted()&&lightning->snapshot().entity&&force_blast_controller&&
                   !area_power_active()&&sandbox_controller&&!sandbox_controller->active()&&
                   !gameplay_busy()&&force_blast_controller->begin_lightning(lightning->snapshot().entity,tick)){
                    force_blast_requires_equipped=lightning_requires_powers;
                    force_blast_pulse=next_power_pulse();force_blast_resume_at=tick;
                }
                sandbox_notice=lightning->message();sandbox_notice_until=tick+1700;
                trainer->set_message(sandbox_notice);log("Lightning: "+sandbox_notice);
            }
        }
        // Service an earlier pulse before this callback can accept another UI
        // request. Neutral cleanup still runs if a menu or owner intervened.
        // This serialized ScriptMain resume IS the eligible script callback.
        // script_owner_tick instead asks whether the borrowed game script may
        // create/delete entities; PAD input and camera reads do not need that
        // rarer context. Waiting for it can exhaust the wake readback deadline.
        if(diagnostic_camera_wake&&diagnostic_camera_wake->active())diagnostic_camera_wake->advance(GetTickCount64(),
            true,diagnostic_camera_motion_idle());
        if(host_settings_open()){menu_input.reset();menu_input.show(trainer->open(),GetTickCount64());}
        if(waiting_for_rebind.load()){
            const auto key=rebind_key.exchange(0);
            if(!trainer->open()||host_settings_open()||key){
                waiting_for_rebind=false;
                std::string why="Key change cancelled";
                if(trainer->open()&&!host_settings_open()&&key&&key!=VK_ESCAPE&&
                   keyboard_bindings.rebind(keyboard_rebind_row,key,why)){
                    apply_keyboard_bindings();
                    if(!save_keyboard_bindings())why+=". The new key works now; saving it failed.";
                }
                trainer->set_message(why);keyboard_rebind_row.clear();
            }
        }
        const auto search_update=menu_search.take();
        if(trainer->editing_amount()){
            if(search_update.changed||search_update.submitted||search_update.cancelled)
                trainer->amount_input(search_update.text,search_update.submitted,search_update.cancelled);
        }else{
            if(search_update.changed)trainer->search_items(search_update.text);
            if(search_update.cancelled)trainer->search_items("");
        }
        if(search_update.cancelled||search_update.submitted)menu_search.end();
        auto keys=menu_input.take(GetTickCount64());if(menu_search.active())keys&=Toggle;
        if(!native_trainer_enabled&&(keys&Toggle)){details_open=false;menu_search.end();trainer->show(!trainer->open());if(trainer->open()&&!wardrobe_gameplay_pending)trainer->update_wardrobe_caps(current_wardrobe_caps(trainer->wardrobe().source()));}
        if(trainer->open()){
            const auto moving=keys&(MenuMoveUp|MenuMoveDown|MenuMoveLeft|MenuMoveRight|MenuLayoutReset);
            if(moving){
                if(keys&MenuLayoutReset){menu_layout.reset();fitting.left_dock=false;}
                else if((keys&(MenuMoveLeft|MenuMoveRight))&&(trainer->page().starts_with("wardrobe")||trainer->page().starts_with("character.body")||trainer->page()=="replacement.models"))
                    fitting.left_dock=(keys&MenuMoveLeft)!=0;
                else menu_layout.move((keys&MenuMoveRight?1:0)-(keys&MenuMoveLeft?1:0),(keys&MenuMoveDown?1:0)-(keys&MenuMoveUp?1:0));
                layout_save_due=GetTickCount64()+400;
                trainer->set_message("Menu position adjusted; Shift+Home resets layout");
            }
            if(keys&MenuSearch&&trainer->search_supported()){details_open=false;trainer->set_page(trainer->search_page());menu_input.reset();menu_input.show(true,GetTickCount64());menu_search.begin(trainer->search_query());keys&=Toggle;}
            if(keys&Up){details_open=false;trainer->move(-1);}if(keys&Down){details_open=false;trainer->move(1);}
            if(keys&Left)trainer->adjust(-1);if(keys&Right)trainer->adjust(1);
            if((keys&Select)&&diagnostic_camera_wake&&diagnostic_camera_wake->active())trainer->set_message("Camera input cleanup is finishing; no competing action submitted");
            else if(keys&Select){const auto id=trainer->rows()[trainer->cursor()].id;if(id.starts_with("sandbox.key.")){keyboard_rebind_row=id;rebind_key=0;keyboard_rebind_block=(GetAsyncKeyState(VK_RETURN)&0x8000)!=0;waiting_for_rebind=true;trainer->set_message("Press a new key. Esc cancels. F and other game keys stay with the game.");log(trainer->last());}else{const bool was_busy=feature_work_active();auto action=trainer->activate(id);
                if(id=="money.custom"&&action.ok&&trainer->editing_amount()){
                    details_open=false;menu_input.reset();menu_input.show(true,GetTickCount64());
                    menu_search.begin_amount((GetAsyncKeyState(VK_RETURN)&0x8000)!=0);
                }
                begin_feature_job(id,true,action.ok,was_busy);log(action.message);}}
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
        if(!native_trainer_enabled&&!trainer->open()){
            DWORD foreground{};GetWindowThreadProcessId(GetForegroundWindow(),&foreground);
            if(foreground==GetCurrentProcessId())
                menu_input.reconcile_closed(now,[](unsigned key){return (GetAsyncKeyState(static_cast<int>(key))&0x8000)!=0;});
        }
        const auto& sq=feature_qualification;
        sandbox_qualification_cache={sq.native_profile_verified?sandbox_process_token:0,sq.native_profile_verified,sq.navigation_profile_verified&&sq.benchmark_native_verified,sq.sandbox_collision_verified,sq.sandbox_camera_verified,sq.sandbox_targeting_verified,sq.sandbox_velocity_verified,sq.native_profile_verified&&host_owner_tick_available(host),sq.sandbox_world_targets_verified,sq.freeze_owner_context_verified,sq.freeze_owner_lookup_verified,sq.sandbox_motion_verified,sq.sandbox_camera_ray_verified,sq.sandbox_physics_targets_verified,sq.sandbox_rendered_view_verified,sq.physics_impulse_verified,sq.ped_physics_preparation_verified,sq.ped_detach_verified,sq.prop_activation_verified};
        spawn_qualification_cache={sq.native_profile_verified,sq.spawn_ped_verified&&sq.spawn_object_verified,sq.spawn_cleanup_verified,sandbox_process_token,0,sq.spawn_ped_task_type,sq.spawn_object_task_type};
        if(nearby_doors){DWORD focused_pid{};focused_pid=focused_process();nearby_doors->advance(now,!trainer->open()&&focused_pid==GetCurrentProcessId()&&(!player_transform_controller||!player_transform_controller->active()));}
        const bool power_session_active=(air_steering_controller&&air_steering_controller->enabled())||sandbox_hotkeys.armed()||(sandbox_controller&&sandbox_controller->active())||(super_jump_controller&&super_jump_controller->enabled())||(air_dash_controller&&air_dash_controller->enabled())||(area_power_active());
        power_identity_snapshot.reset();
        if(power_session_active){
            std::optional<PowerIdentity> current;
            try{
                if(sq.native_profile_verified&&native->available("PLAYER_PED_ID")&&native->available("GET_ENTITY_MODEL")&&native->available("GET_ENTITY_HEALTH")){
                    const auto ped=slot_value<Entity>(native->call("PLAYER_PED_ID",{}));
                    if(ped)current=PowerIdentity{ped,native->call("GET_ENTITY_MODEL",{ped.lo,ped.hi})[0],sandbox_process_token,static_cast<std::int64_t>(native->call("GET_ENTITY_HEALTH",{ped.lo,ped.hi})[0])>0};
                }
            }catch(...){current.reset();}
            power_identity_snapshot=current;
            if(power_session.interrupted(current)){
                held_power_handoff.cancel("Power cancelled after player/model/life-state changed; no follow-up submitted");reticle_chain_intent.cancel();
                sandbox_hotkeys.clear();sandbox_keyboard.clear();if(sandbox_controller)sandbox_controller->stop(now,"Player, model or life-state changed");
                if(super_jump_controller)super_jump_controller->set_enabled(false);if(air_dash_controller)air_dash_controller->set_enabled(false);if(air_steering_controller)air_steering_controller->set_enabled(false);if(force_blast_controller)force_blast_controller->cancel();if(force_slam_controller)force_slam_controller->cancel();
                const std::string reason="Powers stopped after player, model or life-state change; owned cleanup retained";
                if(sandbox_notice!=reason){sandbox_notice=reason;sandbox_notice_until=now+5000;trainer->set_message(reason);log(reason);}
            }
        }else power_session.clear();
        static std::string sandbox_message,spawn_message,sandbox_stop_reason;
        if(sandbox_controller){
            const bool active=sandbox_controller->active();const bool was_holding=sandbox_controller->mode()==SandboxController::Mode::Telekinesis;DWORD foreground_pid{};
            foreground_pid=focused_process();
            const bool background=foreground_pid!=GetCurrentProcessId();
            const bool semantic_hold=sandbox_controller->mode()==SandboxController::Mode::Telekinesis&&diagnostic_action_lease.allows(DiagnosticActionLease::Hold,now);
            if(background&&active&&!semantic_hold)sandbox_controller->stop(now,"Game lost focus and no diagnostic action lease remains");
            if(active&&!trainer->toggled("settings.experimental"))sandbox_controller->stop(now,"Experimental powers disabled");
            const bool settings_open=host_settings_open();
            const bool input_owned=launch_catalog_inputs.blocked()||(background&&!semantic_hold)||trainer->open()||settings_open||menu_input.blocks_game(now)||(native_trainer_enabled&&native_input_mode.load()!=0);
            if(input_owned||background)sandbox_keyboard.clear();
            const bool controls_enabled=(!diagnostic_camera_wake||!diagnostic_camera_wake->active())&&!launch_catalog_inputs.blocked()&&!background&&trainer->toggled("settings.experimental")&&trainer->toggled("sandbox.shortcuts");
            const bool shortcuts=!input_owned&&controls_enabled;
            sandbox_hotkeys.configure(controls_enabled,shortcuts);
            if(background)sandbox_hotkeys.clear();
            const bool armed=sandbox_hotkeys.armed();
            const bool human_jump=powers_human_jump.observe(*native,armed?power_identity_snapshot:std::nullopt,armed&&sq.native_profile_verified&&sq.reticle_vehicle_entry_verified,now);
            if(const auto on=powers_jump_owner.update(armed,human_jump&&sq.super_jump_verified,super_jump_controller&&super_jump_controller->enabled());on&&super_jump_controller)super_jump_controller->set_enabled(*on);
            if(const auto on=powers_dash_owner.update(armed,sq.native_profile_verified&&sq.super_jump_verified&&sq.sandbox_rendered_view_verified,air_dash_controller&&air_dash_controller->enabled());on&&air_dash_controller)air_dash_controller->set_enabled(*on);
            sandbox_hotkeys.native_jump_enabled(armed);
            sandbox_hotkeys.lightning_enabled(lightning&&lightning_qualified());
            sandbox_pad_deadline=controls_enabled?now+2000:0;
            sandbox_hotkeys_enabled=shortcuts;
            // Pause/Map can drain the queued disarm while owning input. The
            // authoritative router state still requires physical restoration.
            if(was_holding&&!sandbox_hotkeys.armed()&&!semantic_hold)sandbox_controller->stop(now,"Telekinesis holstered");
            auto command=sandbox_hotkeys.take(shortcuts);bool physical_command=command!=SandboxHotkeys::None;
            if(held_power_handoff.pending()){
                const bool allowed=!input_owned&&!background&&trainer->toggled("settings.experimental")&&(!held_power_requires_equipped||armed);
                const bool waiting=sandbox_controller->active()||sandbox_controller->cleanup_pending()||command!=SandboxHotkeys::None||trainer->travel().active()||trainer->travel().focus_owned()||(reticle_travel&&reticle_travel->active())||(reticle_vehicle_entry&&reticle_vehicle_entry->active())||deferred_travel||trainer->features().active()||trainer->vehicle_control_pending()||(player_transform_controller&&player_transform_controller->active())||gameplay_busy();
                if(const auto ready=held_power_handoff.poll(now,power_identity_snapshot,allowed,waiting)){command=*ready;physical_command=held_power_physical_dispatch;held_power_physical_dispatch=false;}
                else if(held_power_handoff.pending()&&command!=SandboxHotkeys::ArmToggle&&command!=SandboxHotkeys::Disarm)command=SandboxHotkeys::None;
            }
            // Only physical, foreground gameplay can bypass the menu-release delay.
            // The scope ends before API/F4 processing; existing model guards still run.
            if(command==SandboxHotkeys::ReticleTeleport&&trainer->travel().active()){
                const auto actor=sandbox_port?sandbox_port->current():std::nullopt;
                const bool queued=actor&&reticle_chain_intent.request(*actor,now,trainer->travel().normal_chainable());
                sandbox_notice=queued?"Next teleport queued; release controls, then aim again after arrival":"Travel needs recovery; no follow-up teleport queued";
                trainer->set_message(sandbox_notice);command=SandboxHotkeys::None;
            }
            if(reticle_chain_intent.pending()){
                const auto actor=sandbox_port?sandbox_port->current():std::nullopt;
                const bool allowed=shortcuts&&armed&&!background&&command==SandboxHotkeys::None&&!gameplay_busy()&&!deferred_travel&&!trainer->features().active()&&!trainer->vehicle_control_pending()&&!area_power_active()&&(!player_transform_controller||!player_transform_controller->active())&&(!sandbox_controller->active())&&(!reticle_vehicle_entry||!reticle_vehicle_entry->active())&&(!reticle_travel||!reticle_travel->active());
                if(reticle_chain_intent.poll(now,actor,allowed,trainer->travel().active(),trainer->travel().normal_chainable(),trainer->travel().verified(),trainer->travel().freeze_owned()||trainer->travel().focus_owned(),!sandbox_hotkeys.held())){command=SandboxHotkeys::ReticleTeleport;physical_command=true;}
                else if(!reticle_chain_intent.pending()){sandbox_notice="Queued teleport cancelled after travel, controls or player changed";trainer->set_message(sandbox_notice);log(sandbox_notice);}
            }
            const PhysicalPowerDispatchScope physical_dispatch(shortcuts&&!background&&armed&&physical_command);
            if(command==SandboxHotkeys::ArmToggle||command==SandboxHotkeys::Disarm){
                if(!sandbox_hotkeys.armed()){
                    if(sandbox_controller->mode()==SandboxController::Mode::Telekinesis)sandbox_controller->stop(now);
                    sandbox_notice="Telekinesis off; normal game controls restored";
                }else if(sandbox_controller->active()&&sandbox_controller->mode()!=SandboxController::Mode::Telekinesis){
                    sandbox_hotkeys.set_armed(false);sandbox_notice="Stop no-clip or free camera before using telekinesis";
                }else sandbox_notice="Powers equipped; normal jump passes through; native controls show available powers";
                sandbox_notice_until=now+4000;trainer->set_message(sandbox_notice);
            }else if(command==SandboxHotkeys::ReticleTeleport){
                const auto result=trainer->activate("teleport.reticle");sandbox_notice=result.message;sandbox_notice_until=now+4000;trainer->set_message(result.message);log("Reticle shortcut: "+result.message);
            }else if(command==SandboxHotkeys::Lightning){
                const auto result=trainer->activate("sandbox.lightning");
                sandbox_notice=result.message;sandbox_notice_until=now+1700;trainer->set_message(result.message);
                log("Lightning shortcut: "+result.message);
            }else if(command==SandboxHotkeys::ForceSlam){
                const auto result=trainer->activate("sandbox.slam");sandbox_notice=result.message;sandbox_notice_until=now+5000;trainer->set_message(result.message);log("Force slam shortcut: "+result.message);
                if(result.ok)start_power_gesture(true,now);
            }else if(command==SandboxHotkeys::ForcePush){
                const auto result=trainer->activate("sandbox.blast");sandbox_notice=result.message;sandbox_notice_until=now+4000;trainer->set_message(result.message);log("Force push shortcut: "+result.message);
                if(result.ok)start_power_gesture(false,now);
            }else if(command==SandboxHotkeys::NativeJump){
                sandbox_notice=human_jump?"Original jump input passed through; qualified super jump observes the takeoff":"Original jump/body action passed through; animal movement remains game-controlled";
                sandbox_notice_until=now+3000;
            }else if(command==SandboxHotkeys::Dash){
                const bool allowed=!movement_busy()&&!trainer->travel().active()&&!trainer->features().active()&&!trainer->vehicle_control_pending()&&(!air_steering_controller||!air_steering_controller->enabled())&&(!player_transform_controller||!player_transform_controller->active())&&(!vehicle_hop_controller||!vehicle_hop_controller->active())&&(!sandbox_controller->active()||sandbox_controller->mode()==SandboxController::Mode::Telekinesis);
                const auto dash=neo_flight&&neo_flight->flying()&&neo_flight->enabled()&&allowed?
                    AirDashResult{neo_flight->dash(now),"Flight dash",{}}:
                    air_dash_controller?air_dash_controller->request(now,allowed):AirDashResult{false,"Air dash is unavailable",{}};
                sandbox_notice=dash.message;sandbox_notice_until=now+4000;trainer->set_message(dash.message);log("Air dash: "+dash.message);
            }else if(command){
                const auto action=command==SandboxHotkeys::Throw?(sandbox_controller->mode()==SandboxController::Mode::Telekinesis?"sandbox.throw":"sandbox.blast"):command==SandboxHotkeys::PullNear?"sandbox.pull":sandbox_controller->mode()==SandboxController::Mode::Telekinesis?"sandbox.release":"sandbox.hold";
                const bool starting=command==SandboxHotkeys::HoldRelease&&!sandbox_controller->active();
                if(starting&&(trainer->vehicle_control_pending()||(air_steering_controller&&air_steering_controller->enabled())||gameplay_busy()||trainer->travel().active()||trainer->features().active()||(area_power_active()))){sandbox_notice="Wait for current player cleanup before holding a target";trainer->set_message(sandbox_notice);}
                else{const auto delay=current_power_dispatch_delay(now);const SandboxController::HoldDispatchDelay intent_delay(*sandbox_controller,delay);const auto result=trainer->activate(action);if(starting&&result.ok)sandbox_resume_at=now+delay;if(result.ok&&(std::string_view(action)=="sandbox.throw"||std::string_view(action)=="sandbox.blast"))start_power_gesture(false,now);sandbox_notice=result.message;trainer->set_message(result.message);log(std::string("Gameplay shortcut: ")+result.message);}
                sandbox_notice_until=now+4000;
            }
            sandbox_controller->speed(static_cast<float>(trainer->number("sandbox.speed")));sandbox_controller->fov(static_cast<float>(trainer->number("sandbox.fov")));
            const bool holding=sandbox_controller->mode()==SandboxController::Mode::Telekinesis;
            if(shortcuts&&sandbox_hotkeys.armed()&&!sandbox_controller->active()&&!area_power_active()&&sandbox_port){
                sandbox_target_preview=sandbox_port->preview_target(now);
                sandbox_surface_preview=sandbox_port->preview_surface();
                sandbox_target_preview_until=now+100;
            }else{sandbox_target_preview=0;sandbox_surface_preview=ReticleSurface::Unknown;sandbox_target_preview_until=0;if(sandbox_port&&!sandbox_controller->active()&&(!animal_attack||!animal_attack->active()))sandbox_port->cancel_preview();}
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
            DWORD foreground_pid{};foreground_pid=focused_process();
            trainer->advance_vehicle_controls(now,(foreground_pid==GetCurrentProcessId()||diagnostic_action_lease.allows(DiagnosticActionLease::Vehicle,now))&&!trainer->open()&&!host_settings_open()&&!menu_input.blocks_game(now)&&!gameplay_busy()&&!trainer->travel().active()&&!trainer->features().active()&&!sandbox_controller->active()&&(!vehicle_hop_controller||!vehicle_hop_controller->active())&&(!player_transform_controller||!player_transform_controller->active())&&!area_power_active()&&(!air_steering_controller||!air_steering_controller->enabled())&&trainer->toggled("settings.experimental"));
        }
        if(air_steering_controller&&air_steering_controller->enabled()){
            DWORD foreground_pid{};foreground_pid=focused_process();
            const bool allowed=foreground_pid==GetCurrentProcessId()&&!trainer->open()&&!host_settings_open()&&!menu_input.blocks_game(now)&&!gameplay_busy()&&!trainer->travel().active()&&!trainer->features().active()&&!trainer->vehicle_control_pending()&&!sandbox_controller->active()&&(!vehicle_hop_controller||!vehicle_hop_controller->active())&&(!player_transform_controller||!player_transform_controller->active())&&!area_power_active()&&trainer->toggled("settings.experimental");
            const auto input=sandbox_keyboard.input();air_steering_controller->advance(now,{input.forward,input.right,input.up},allowed);
        }
        // Share Space (pad A) between hold, tap and double tap.
        // The runtime's Space-to-A mapping can
        // drop out during a long hold, so the focused keyboard also counts.
        const bool slam_chord=sandbox_hotkeys.armed()&&sandbox_hotkeys.button_held(SandboxHotkeys::PadRB|SandboxHotkeys::PadX);
        const bool jump_held=!slam_chord&&sandbox_pad_deadline.load()>now&&(sandbox_hotkeys.button_held(SandboxHotkeys::PadA)||(keyboard_process()==GetCurrentProcessId()&&(GetAsyncKeyState(VK_SPACE)&0x8000)!=0));
        const double hold_limit=trainer->number("player.super_jump_hold");
        const bool jump_allowed=focused_process()==GetCurrentProcessId()&&!trainer->open()&&!host_settings_open()&&
            !menu_input.blocks_game(now)&&!movement_busy()&&!trainer->travel().active()&&!trainer->features().active()&&
            !trainer->vehicle_control_pending()&&(!air_steering_controller||!air_steering_controller->enabled())&&
            (!player_transform_controller||!player_transform_controller->active())&&(!vehicle_hop_controller||!vehicle_hop_controller->active())&&
            (!sandbox_controller->active()||sandbox_controller->mode()==SandboxController::Mode::Telekinesis)&&
            !launch_catalog_inputs.blocked()&&trainer->toggled("settings.experimental");
        const bool aim_active=reticle_travel&&reticle_travel->active();
        if(super_jump_controller&&super_jump_controller->enabled()&&!(neo_flight&&neo_flight->flying())){
            if(!trainer->toggled("settings.experimental"))super_jump_controller->set_enabled(false);
            const bool allowed=jump_allowed&&!aim_active;
            super_jump_controller->set_speed(static_cast<float>(trainer->number("player.super_jump_speed")));
            super_jump_controller->set_max_rise(hold_limit<0?10.f:static_cast<float>(hold_limit));
            if(super_jump_port){
                super_jump_port->set_forward(static_cast<float>(trainer->number("player.super_jump_forward")));
                super_jump_port->set_off_owner_moves(trainer->toggled("player.super_jump_high"));
                super_jump_port->set_launch(static_cast<NativeSuperJumpPort::Launch>(std::clamp(static_cast<int>(trainer->number("player.super_jump_launch")),0,4)));
            }
            super_jump_controller->set_float(trainer->toggled("player.super_jump_float"));
            const auto takeoffs=super_jump_controller->takeoffs();super_jump_controller->advance(now,allowed,jump_held);
            if(super_jump_controller->takeoffs()!=takeoffs)log("Super jump: "+super_jump_controller->last_takeoff());
        }
        FlightGesture::Event gesture=FlightGesture::Event::None;
        if(neo_flight&&neo_flight_port){
            neo_flight->set_enabled(trainer->toggled("player.neo_flight")&&trainer->toggled("settings.experimental")&&super_jump_controller&&super_jump_controller->enabled()&&neo_flight_port->blocked().empty());
            const bool dash_enabled=air_dash_controller&&air_dash_controller->enabled();
            neo_flight_port->set_mode(static_cast<int>(trainer->number("player.flight_mode")));
            neo_flight_port->configure_pose(feature_qualification.native_profile_verified&&feature_qualification.flight_pose_verified,
                trainer->toggled("gesture.enabled")&&!power_gesture.until&&!sandbox_controller->active()&&!area_power_active()&&!aim_active,
                feature_qualification.flight_frame_verified);
            neo_flight_port->cleanup_pose();
            if((neo_flight->enabled()||dash_enabled)&&jump_allowed&&!aim_active&&!slam_chord){
                std::optional<SuperJumpState> body;
                if(jump_held||flight_gesture.pending())try{body=super_jump_port->current();}catch(...){}
                gesture=flight_gesture.update(now,jump_held,true,neo_flight->flying(),neo_flight->enabled(),dash_enabled,body);
            }else flight_gesture.cancel(jump_held);
            if(power_carry!=PowerCarry::None&&(!neo_flight->carrying()||neo_flight->coasting()))power_carry=PowerCarry::None;
            if(neo_flight->coasting()&&(aim_active||!jump_allowed||!super_jump_controller->enabled()))
                neo_flight->end_carry("coast interrupted");
            // The game's fall overrides speed and coordinate nudges sent to a
            // jumping body; flight's owner placements hold it, so a held climb
            // rides flight at the launch speed until jump is let go.
            if(super_jump_controller&&super_jump_controller->rising()&&super_jump_port&&!neo_flight->flying()&&trainer->toggled("settings.experimental")&&neo_flight_port->blocked().empty()){
                const auto run=super_jump_port->launch_carry();const float speed=super_jump_controller->speed();
                super_jump_controller->stop_rise();
                if(neo_flight->carry(now,{run.x,run.y,speed})){
                    power_carry=PowerCarry::Climb;power_carry_held_at=now;power_carry_until=hold_limit<0?UINT64_MAX:now+static_cast<std::uint64_t>(std::clamp(hold_limit,0.0,10.0)*1000);
                    log("Super jump: held climb carried at "+std::to_string(speed)+" m/s up, "+std::to_string(std::hypot(run.x,run.y))+" m/s along");
                }else log("Super jump: held climb could not start; "+neo_flight->message());
            }
            if(gesture==FlightGesture::Event::Rise&&(!neo_flight->flying()||(neo_flight->coasting()&&hold_limit<0))&&hold_limit!=0&&
               neo_flight->carry(now,{0,0,super_jump_controller->speed()})){
                power_carry=PowerCarry::Climb;power_carry_held_at=now;
                power_carry_until=hold_limit<0?UINT64_MAX:now+static_cast<std::uint64_t>(hold_limit*1000);
            }
            if(power_carry==PowerCarry::Climb){
                if(jump_held)power_carry_held_at=now;
                if(!jump_allowed||aim_active||!super_jump_controller->enabled())neo_flight->end_carry("climb interrupted");
                else if(now-power_carry_held_at>=40||now>=power_carry_until){
                    neo_flight->coast();power_carry=PowerCarry::None;
                    if(now>=power_carry_until)flight_gesture.cancel(jump_held);
                }
            }
            if(neo_flight->enabled()||neo_flight->flying()){
                const bool allowed=jump_allowed;
                neo_flight->set_speed(static_cast<float>(trainer->number("player.flight_speed")));
                if(gesture==FlightGesture::Event::Toggle){
                    if(super_jump_controller)super_jump_controller->stop_rise();
                    neo_flight->gesture_toggle(now);
                }
                if(gesture==FlightGesture::Event::Dash&&neo_flight->flying()&&neo_flight->enabled()){
                    neo_flight->dash(now);gesture=FlightGesture::Event::None;
                }
                NeoFlightInput input;
                if(neo_flight->flying()&&allowed&&native->available("GET_CONTROL_NORMAL")){
                    // Flight disables these actions for the rest of each game frame
                    // after reading them, so later callbacks in that frame reuse it.
                    static std::uint64_t flight_frame=UINT64_MAX;static NeoFlightInput frame_input;
                    const auto frame=native->available("GET_FRAME_COUNT")?native->call("GET_FRAME_COUNT",{})[0]&0xffffffffu:now;
                    if(frame!=flight_frame){
                        flight_frame=frame;
                        const auto axis=[](std::uint32_t action){const auto value=float_value(native->call("GET_CONTROL_NORMAL",{0,action})[0]);return std::isfinite(value)?std::clamp(value,-1.f,1.f):0.f;};
                        // Flight disables the on-foot actions every frame and a
                        // disabled action reads zero, so the script mirrors of the
                        // same pad controls (left stick, B, L3) carry the input.
                        const auto stronger=[](float a,float b){return std::abs(a)>=std::abs(b)?a:b;};
                        frame_input.forward=-stronger(axis(0xFDA83190u),axis(static_cast<std::uint32_t>(engine_hash("INPUT_SCRIPT_LEFT_AXIS_Y"))));
                        frame_input.right=stronger(axis(0x4D8FB4C1u),axis(static_cast<std::uint32_t>(engine_hash("INPUT_SCRIPT_LEFT_AXIS_X"))));
                        frame_input.sink=!sandbox_hotkeys.lightning_chord_active()&&std::max(axis(0xDB096B85u),axis(static_cast<std::uint32_t>(engine_hash("INPUT_SCRIPT_RRIGHT"))))>.5f;
                        frame_input.boost=std::max(axis(0x8FFC75D6u),axis(static_cast<std::uint32_t>(engine_hash("INPUT_SCRIPT_LS"))))>.5f;
                    }
                    input=frame_input;input.rise=gesture==FlightGesture::Event::Rise;
                }
                if(trainer->travel().active()&&neo_flight->flying())neo_flight->stop("travel took over");
                neo_flight->advance(now,allowed,input,reticle_travel&&reticle_travel->active());
            }
            if(neo_flight->notes()!=neo_flight_notes){neo_flight_notes=neo_flight->notes();log("Neo flight: "+neo_flight->note());}
        }
        const bool flying=neo_flight&&neo_flight->flying();
        if(air_dash_controller&&air_dash_controller->enabled()){
            if(!trainer->toggled("settings.experimental"))air_dash_controller->set_enabled(false);
            DWORD foreground_pid{};foreground_pid=focused_process();
            const bool allowed=foreground_pid==GetCurrentProcessId()&&!trainer->open()&&!host_settings_open()&&!menu_input.blocks_game(now)&&!movement_busy()&&!trainer->travel().active()&&!trainer->features().active()&&!trainer->vehicle_control_pending()&&(!air_steering_controller||!air_steering_controller->enabled())&&(!player_transform_controller||!player_transform_controller->active())&&(!vehicle_hop_controller||!vehicle_hop_controller->active())&&(!sandbox_controller->active()||sandbox_controller->mode()==SandboxController::Mode::Telekinesis);
            air_dash_controller->set_max_dashes(static_cast<unsigned>(trainer->number("player.air_dash_count")));
            air_dash_controller->advance(now,allowed);
            if(gesture==FlightGesture::Event::Dash&&!flying){
                const auto dash=air_dash_controller->request(now,allowed);
                sandbox_notice=dash.message;sandbox_notice_until=now+2000;log("Air dash (Space): "+dash.message);
            }
        }
        if(landing_protection&&super_jump_port){
            // Every powered launch and every teleport is protected until the
            // player has landed and settled, whether or not powers stay equipped.
            const auto boosts=super_jump_controller?super_jump_controller->boosts():0,dashes=air_dash_controller?air_dash_controller->dashes():0;
            const auto flights=neo_flight?neo_flight->starts():0;
            const bool launched=boosts!=landing_boosts||dashes!=landing_dashes||flights!=landing_flights||flying;landing_boosts=boosts;landing_dashes=dashes;landing_flights=flights;
            const bool traveling=trainer->travel().active();
            if(launched||((traveling||landing_protection->active())&&now>=landing_due)){
                landing_due=now+50;const bool god=trainer->toggled("player.god");
                std::optional<SuperJumpState> body;try{body=super_jump_port->current();}catch(...){body.reset();}
                const bool was=landing_protection->active();
                if((launched||traveling)&&body)landing_protection->begin(*body,now,god);else landing_protection->advance(body,now,god);
                if(was!=landing_protection->active())log("Landing protection: "+landing_protection->message());
                // One line per flight: how long until settled and how high it went.
                if(landing_protection->active()&&body&&!traveling&&native->available("GET_ENTITY_HEIGHT_ABOVE_GROUND")){
                    if(!flight_started){flight_started=now;flight_peak=0;}
                    const auto height=float_value(native->call("GET_ENTITY_HEIGHT_ABOVE_GROUND",{body->actor.lo,body->actor.hi,1})[0]);
                    if(std::isfinite(height)&&height<5000.f)flight_peak=std::max(flight_peak,height);
                }
                if(!landing_protection->active()&&flight_started){
                    log("Flight: settled after "+std::to_string((now-flight_started)/1000.0).substr(0,4)+" s; peak "+std::to_string(flight_peak).substr(0,5)+" m above ground; "+std::to_string(super_jump_port->moves())+" lifts on "+std::to_string(super_jump_port->owner_ticks())+" owner ticks");flight_started=0;
                }
                // A fast fall ends in the game's hard-landing stumble. Close to
                // the ground, slow the descent so it plays a normal landing.
                // The game's fall ignores a speed write, so the last metres ride
                // flight down at walking pace; flight hands back at landing height.
                if(!landing_protection->active())landing_assisted=false;
                else if(body&&!traveling&&!flying&&body->velocity.z<-9.f&&native->available("GET_ENTITY_HEIGHT_ABOVE_GROUND")&&native->available("SET_ENTITY_VELOCITY")){
                    const auto height=float_value(native->call("GET_ENTITY_HEIGHT_ABOVE_GROUND",{body->actor.lo,body->actor.hi,1})[0]);
                    if(std::isfinite(height)&&height>0&&height<NeoFlightController::brake_height(-body->velocity.z)){
                        const float approach=std::min(-body->velocity.z,NeoFlightController::max_descent(height));
                        const bool carried=neo_flight&&neo_flight_port&&neo_flight_port->blocked().empty()&&trainer->toggled("settings.experimental")&&
                            neo_flight->carry(now,{body->velocity.x*.3f,body->velocity.y*.3f,-approach});
                        if(carried)power_carry=PowerCarry::Landing;
                        else native->call("SET_ENTITY_VELOCITY",{body->actor.lo,body->actor.hi,xy_slot(body->velocity),fslot(-std::min(4.f,approach))});
                        if(!landing_assisted){landing_assisted=true;log("Landing assist: slowed a "+std::to_string(body->velocity.z)+" m/s fall at "+std::to_string(height)+" m above ground"+(carried?" on flight placements":""));}
                    }
                }
            }
        }
        if(vehicle_hop_controller&&vehicle_hop_controller->active()&&now>=vehicle_hop_resume_at){
            DWORD foreground_pid{};foreground_pid=focused_process();
            vehicle_hop_controller->advance(now,(foreground_pid==GetCurrentProcessId()||diagnostic_action_lease.allows(DiagnosticActionLease::Vehicle,now))&&!trainer->open()&&!host_settings_open()&&!gameplay_busy()&&!trainer->travel().active()&&!trainer->features().active()&&!trainer->vehicle_control_pending()&&(!air_steering_controller||!air_steering_controller->enabled())&&trainer->toggled("settings.experimental"));
        }
        if(player_transform_controller&&player_transform_controller->active()&&now>=player_transform_resume_at){
            DWORD foreground_pid{};foreground_pid=focused_process();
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
        if(animal_loadout_queued&&now>=animal_loadout_resume_at&&!trainer->open()&&!host_settings_open()&&!gameplay_busy()&&!trainer->features().active()&&(!player_transform_controller||!player_transform_controller->active())){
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
        if(diagnostic_camera_aim&&diagnostic_camera_aim->active()){
            DWORD camera_focus{};camera_focus=focused_process();
            diagnostic_camera_aim->advance(now,(camera_focus==GetCurrentProcessId()||diagnostic_action_lease.allows(DiagnosticActionLease::Reticle,now))&&!trainer->open()&&!host_settings_open()&&!trainer->travel().active());
        }
        if(reticle_travel&&now>=reticle_travel_resume_at){
            DWORD focus{};focus=focused_process();
            const bool allowed=(focus==GetCurrentProcessId()||diagnostic_action_lease.allows(DiagnosticActionLease::Reticle,now))&&(!reticle_requires_powers||sandbox_hotkeys.armed())&&!trainer->open()&&!host_settings_open()&&!menu_input.blocks_game(now)&&!launch_catalog_inputs.blocked()&&trainer->toggled("settings.experimental")&&!movement_busy()&&(!player_transform_controller||!player_transform_controller->active())&&(!sandbox_controller||!sandbox_controller->active())&&!area_power_active();
            const bool was_active=reticle_travel->active();
            bool hover_blocked=false;
            if(was_active&&allowed&&neo_flight&&neo_flight->flying()&&super_jump_port){
                try{const auto body=super_jump_port->current();hover_blocked=body&&body->frozen;}
                catch(...){hover_blocked=true;}
            }
            reticle_travel->advance(now,allowed,true,hover_blocked);
            if(was_active&&!reticle_travel->active()&&!reticle_travel->submitted())log("Reticle travel stopped: "+reticle_travel->message());
        }
        if(animal_attack){
            if(animal_attack_target)animal_attack_target->service();
            DWORD attack_focus{};attack_focus=focused_process();
            const bool attack_foreground=attack_focus==GetCurrentProcessId();
            const bool animal_gameplay_allowed=!launch_catalog_inputs.blocked()&&!trainer->open()&&!host_settings_open()&&!menu_input.blocks_game(now)&&!sandbox_hotkeys.armed()&&(!sandbox_controller||!sandbox_controller->active())&&!area_power_active()&&(!player_transform_controller||!player_transform_controller->active())&&!trainer->travel().active()&&!gameplay_busy();
            const bool attack_allowed=(attack_foreground||diagnostic_action_lease.allows(DiagnosticActionLease::AnimalCombat,now))&&animal_gameplay_allowed;
            if(now>=animal_availability_due){animal_availability_due=now+250;try{
                const auto availability=native_animal_availability(animal_attack->eligible(),animal_gameplay_allowed,attack_foreground);
                animal_hud_available=availability.hud;animal_attack_available=availability.physical_input;
            }catch(...){animal_hud_available=false;animal_attack_available=false;}}
            if(!animal_gameplay_allowed)animal_hud_available=false;
            if(!attack_foreground||!attack_allowed)animal_attack_available=false;
            if(animal_combat&&(animal_combat->active()||animal_combat_intent||(attack_allowed&&animal_attack_available.load()&&trainer->toggled("settings.experimental")))){
                try{
                    const auto current=slot_value<Entity>(native->call("PLAYER_PED_ID",{}));
                    if(current&&animal_combat->status().submitted&&!sandbox_same(current,animal_combat->status().actor)){
                        // Archive an old actor's uncertain outcome, without
                        // turning it into a lock on the replacement actor.
                        const bool current_intent=animal_combat_intent&&sandbox_same(current,animal_combat_intent_actor);
                        reset_animal_combat();animal_combat_intent=current_intent;
                    }
                    const bool normal_attack=animal_combat->sample_attack(now,attack_allowed&&!animal_attack->active()&&animal_attack_available.load()&&trainer->toggled("settings.experimental"));
                    if(normal_attack){++animal_native_attack_presses;const auto result=queue_animal_combat_intent(now);trainer->set_message(result.message);}
                    // The API may grant its lease later than this tick's
                    // sampled now. Preserve the captured intent through the
                    // existing resume delay; never cancel it in that same tick.
                    if(!attack_allowed&&animal_combat_intent&&now>=animal_combat_intent_after){animal_combat_intent=false;trainer->set_message("Attack not submitted: gameplay input is unavailable");}
                    if(animal_combat_intent&&attack_allowed&&now>=animal_combat_intent_after){
                        const auto model=current?native->call("GET_ENTITY_MODEL",{current.lo,current.hi})[0]:0;
                        if(!sandbox_same(current,animal_combat_intent_actor)||model!=animal_combat_intent_model||now>=animal_combat_intent_until){
                            animal_combat_intent=false;trainer->set_message("No attack submitted: player changed or no visible nearby target was found");
                        }else if(animal_combat_spawned_target){
                            const auto target=*animal_combat_spawned_target;const auto correlation=animal_combat_spawned_correlation;
                            animal_combat_intent=false;animal_combat_spawned_target.reset();animal_combat_spawned_correlation=0;
                            if(const auto why=diagnostic_spawned_combat_blocker(target,correlation);!why.empty())trainer->set_message("Owned-spawn attack not submitted: "+why);
                            else {animal_combat->begin(target,now);trainer->set_message(animal_combat->status().message);log(animal_combat->status().message);}
                        }else if(const auto view=sandbox_port->gameplay_view()){
                            if(const auto target=animal_attack_target->select({current,model,sandbox_process_token,view->position,sandbox_forward(view->rotation)},now)){
                                animal_combat_intent=false;animal_combat->begin(*target,now);trainer->set_message(animal_combat->status().message);log(animal_combat->status().message);
                            }
                        }
                    }
                }catch(const std::exception& error){animal_combat_intent=false;const auto why=std::string("Attack not submitted: ")+error.what();trainer->set_message(why);log(why);}catch(...){animal_combat_intent=false;trainer->set_message("Attack target lookup failed; no repeat submitted");}
                animal_combat->advance(now,attack_allowed);
            }
            const bool key=animal_key_input.edge((GetAsyncKeyState(static_cast<int>(keyboard_bindings.get(KeyboardAction::Charge)))&0x8000)!=0,attack_foreground&&attack_allowed&&animal_attack_available.load());
            if(key)sandbox_last_pad=false;
            const bool pad=animal_pad_attack.exchange(false);
            // Ordinary X (Classic PC B) is the title's native melee input.
            // Observing FRONTEND_X here used to queue an AI charge on that same
            // press, which could replace melee before its action selection completed.
            // Charge keeps its distinct F12 or owned RB+B chord only.
            if((key||pad)&&attack_foreground&&attack_allowed){if(pad)sandbox_last_pad=true;const auto result=queue_animal_charge(now);trainer->set_message(result.message);}
            if(animal_attack_requested&&now>=animal_attack_resume_at&&attack_allowed&&(!animal_combat||!animal_combat->active())&&!animal_combat_intent){
                animal_attack_requested=false;
                const auto actor=slot_value<Entity>(native->call("PLAYER_PED_ID",{}));
                if(animal_charge_process==sandbox_process_token&&sandbox_same(actor,animal_charge_actor)&&native->call("GET_ENTITY_MODEL",{actor.lo,actor.hi})[0]==animal_charge_model){animal_attack->begin(now,false,true);trainer->set_message(animal_attack->status().message);}
                else trainer->set_message("Charge not submitted: player identity changed");
            }
            if(!attack_allowed&&animal_attack_requested&&now>=animal_attack_resume_at+1000)animal_attack_requested=false;
            if(animal_input_probe&&now>=animal_input_probe_after){
                const auto probe_control=animal_input_probe;animal_input_probe=0;
                try{
                    const auto actor=slot_value<Entity>(native->call("PLAYER_PED_ID",{}));
                    if(attack_allowed&&sandbox_same(actor,animal_input_probe_actor)&&native->call("GET_ENTITY_MODEL",{actor.lo,actor.hi})[0]==animal_input_probe_model&&animal_combat->active()&&native->call("IS_PED_IN_MELEE_COMBAT",{actor.lo,actor.hi})[0]){
                        const bool okay=animal_attack->begin(now,false,false,probe_control);animal_input_probe_result=okay?"One bounded native input pulse submitted inside the current animal melee context":animal_attack->status().message;
                    }else animal_input_probe_result="Input probe not submitted: captured animal melee/input context changed";
                }catch(...){animal_input_probe_result="Input probe outcome unavailable; it will not be repeated";}
                log(animal_input_probe_result);
            }
            animal_attack->advance(now,attack_allowed);
            if(animal_intimidation)animal_intimidation->advance(now,!trainer->open()&&!host_settings_open()&&!launch_catalog_inputs.blocked()&&!trainer->travel().active()&&!gameplay_busy()&&(!player_transform_controller||!player_transform_controller->active()));
            if(animal_reaction_observing&&animal_attack_target){
                bool finished=false;
                if(now>=animal_reaction_deadline||trainer->open()||host_settings_open()||!animal_attack->eligible()){animal_reaction_notice="Reaction observation interrupted; any reported counts are partial";finished=true;}
                else if(const auto view=sandbox_port->gameplay_view()){
                    const auto actor=slot_value<Entity>(native->call("PLAYER_PED_ID",{}));const auto model=native->call("GET_ENTITY_MODEL",{actor.lo,actor.hi})[0];
                    if(animal_attack_target->observe({actor,model,sandbox_process_token,view->position,sandbox_forward(view->rotation)})){
                        const auto& seen=animal_attack_target->reactions();animal_reaction_notice=seen.available?"Observed "+std::to_string(seen.nearby)+" nearby NPCs: "+std::to_string(seen.fleeing)+" fleeing, "+std::to_string(seen.responding)+" responding to threats":"Nearby NPC sampling is unavailable";finished=true;
                    }
                }
                if(finished){animal_reaction_observing=false;trainer->set_message(animal_reaction_notice);log(animal_reaction_notice);}
            }
            if(!animal_attack->active()&&!animal_combat_intent&&!animal_reaction_observing&&animal_attack_target)animal_attack_target->cancel();
        }
        if(animal_loadout&&animal_loadout->active())animal_loadout->advance(now);
        if(animal_loadout&&animal_loadout->status().verified)animal_loadout_attempted.erase({animal_loadout->status().actor.lo,animal_loadout->status().actor.hi});
        if(power_crime&&trainer->toggled("wanted.never"))power_crime->reset_suspicion();
        const auto contributes_to_heat=[](Entity e,std::uint64_t model){
            if(!native||!e||!model||!feature_qualification.native_profile_verified||
               feature_qualification.animal_loadouts.contains(model))return false;
            try{
                const auto check=[&](const char* name)->std::optional<std::uint64_t>{
                    if(!native->available(name))return {};
                    const auto v=native->checked_call(name,{e.lo,e.hi});
                    if(v.state!=NativeCallState::Returned)return {};
                    return v.values[0];
                };
                if(!(check("DOES_ENTITY_EXIST").value_or(0)&255)||check("GET_ENTITY_MODEL")!=model)return false;
                return ((check("IS_ENTITY_A_PED").value_or(0)|check("IS_ENTITY_A_VEHICLE").value_or(0))&255)!=0;
            }catch(...){return false;}
        };
        if(force_blast_controller&&force_blast_controller->active()&&now>=force_blast_resume_at){
            DWORD foreground_pid{};foreground_pid=focused_process();
            const bool semantic_blast=diagnostic_action_lease.allows(force_blast_controller->lightning_contact()?DiagnosticActionLease::Reticle:DiagnosticActionLease::Blast,now);
            const bool blocked=trainer->vehicle_control_pending()||(air_steering_controller&&air_steering_controller->enabled())||(foreground_pid!=GetCurrentProcessId()&&!semantic_blast)||trainer->open()||!trainer->toggled("settings.experimental")||(force_blast_requires_equipped&&!sandbox_hotkeys.armed()&&!semantic_blast)||host_settings_open()||gameplay_busy()||trainer->travel().active()||trainer->features().active()||sandbox_controller->active()||(player_transform_controller&&player_transform_controller->active());
            if(blocked)force_blast_controller->cancel();else force_blast_controller->advance(now);
            if(!force_blast_controller->active()){
                const auto& result=force_blast_controller->result();
                if(power_crime&&std::any_of(result.outcomes.begin(),result.outcomes.end(),[&](const auto& hit){
                    return hit.state=="submitted"&&contributes_to_heat(hit.entity,hit.model);
                }))power_crime->effect(force_blast_pulse,now);
                if(sandbox_observer&&sandbox_port)try{for(const auto& outcome:result.outcomes)if(outcome.state=="submitted"){
                    const auto subject=sandbox_port->inspect(outcome.entity);
                    if(subject&&subject->model==outcome.model)sandbox_observer->capture_observed(now,*subject);
                    break; // A bounded representative exact target; later explicit readback reuses it.
                }}catch(...){log("Blast effect readback unavailable; no physics operation repeated");}
                sandbox_notice="Force blast: "+std::to_string(result.submitted)+" impulse requests"+(result.truncated?" (limited sample)":"")+(result.unknown?"; uncertain request was not retried":"");
                if(force_blast_controller->lightning_contact())
                    sandbox_notice=result.submitted?"Lightning: targeted impact requested":"Lightning: flash only, impact unconfirmed";
                sandbox_notice_until=now+5000;trainer->set_message(sandbox_notice);log(result.message+"; "+sandbox_notice);
            }
        }
        if(force_slam_controller&&force_slam_controller->active()&&now>=force_slam_resume_at){
            DWORD foreground_pid{};foreground_pid=focused_process();
            const bool semantic=diagnostic_action_lease.allows(DiagnosticActionLease::Blast,now);
            const bool blocked=trainer->vehicle_control_pending()||(air_steering_controller&&air_steering_controller->enabled())||(foreground_pid!=GetCurrentProcessId()&&!semantic)||trainer->open()||!trainer->toggled("settings.experimental")||(force_slam_requires_equipped&&!sandbox_hotkeys.armed()&&!semantic)||host_settings_open()||gameplay_busy()||trainer->travel().active()||trainer->features().active()||sandbox_controller->active()||(player_transform_controller&&player_transform_controller->active());
            if(blocked)force_slam_controller->cancel();else force_slam_controller->advance(now);
            if(!force_slam_controller->active()){
                const auto& result=force_slam_controller->result();
                if(power_crime&&std::any_of(result.outcomes.begin(),result.outcomes.end(),[&](const auto& hit){
                    return (hit.lift_requested||hit.slam_requested)&&contributes_to_heat(hit.entity,hit.model);
                }))power_crime->effect(force_slam_pulse,now);
                sandbox_notice="Force slam: "+std::to_string(result.lift_observed)+" lifts observed, "+std::to_string(result.slam_requested)+" slams requested";
                if(result.unknown)sandbox_notice+="; an uncertain request was not repeated";
                sandbox_notice_until=now+5000;trainer->set_message(sandbox_notice);log(result.message+"; "+sandbox_notice);
            }
        }
        // Red search stars may appear after the active wanted level drops.
        // A single delayed scan belongs only to a verified explicit clear.
        static std::uint64_t clear_due{},clear_id{};
        if(power_crime&&power_crime->active()){
            power_crime->advance(now);
            if(power_crime->verified()&&!power_crime->active()&&power_crime->explicit_level_request()&&power_crime->requested_level()==0){
                clear_due=now+1500;clear_id=power_crime->request_id();
            }
        }
        if(clear_due&&now>=clear_due){
            clear_due=0;
            if(power_crime&&clear_id==power_crime->request_id()&&power_crime->verified()&&trainer->toggled("settings.experimental")&&trainer->live_heat().available()){
                power_crime->refresh_current(now);
                if(power_crime->current_level()==0u){
                    const auto response=trainer->live_heat().activate("wanted.heat.clear");
                    trainer->set_message(response.message);log("Post-chase search: "+response.message);
                }
            }
        }
        if(heat_transfer&&heat_transfer->needs_tick()){
            const auto previous=heat_transfer->message();
            heat_transfer->advance(host,feature_qualification,now,sandbox_process_token,
                !police_response.active()&&(heat_transfer->npc_only()||(!trainer->toggled("wanted.lock")&&
                !trainer->toggled("wanted.never")&&power_crime&&!power_crime->active())));
            if(previous!=heat_transfer->message())trainer->set_message(heat_transfer->message());
        }
        if(heat_aim&&power_crime){
            const bool menu=native_trainer_enabled?native_input_mode.load()!=0:trainer->open();
            const auto& q=feature_qualification;
            const bool verified=q.native_profile_verified&&q.sandbox_camera_ray_verified&&q.sandbox_rendered_view_verified&&
                q.power_crime_verified&&host&&host->is_blocked&&!host->is_blocked();
            if(verified&&(!menu||trainer->page()=="wanted"))power_crime->refresh_current(now);
            const bool sample_target=!host_settings_open()&&(!heat_transfer||!heat_transfer->active());
            heat_aim->advance(now,sandbox_process_token,verified,sample_target,menu,native_trainer_enabled?heat_menu_opened.load():0);
            static bool previous_lock{};
            const bool locked=heat_aim->preview(now);
            if(previous_lock!=locked){
                previous_lock=locked;trainer->transfer_lock(locked);native_menu_changed();
            }
        }
        if(reticle_vehicle_entry&&reticle_vehicle_entry->active()){
            reticle_vehicle_entry->advance(now,feature_qualification.native_profile_verified&&!host_settings_open());
            if(!reticle_vehicle_entry->active()){trainer->set_message(reticle_vehicle_entry->result().message);log("Vehicle entry: "+reticle_vehicle_entry->result().message);}
        }
        advance_power_gesture(now);
        update_native_control_hints(now);
        const auto capture=sandbox_input_capture.load()||(native_trainer_enabled?(native_input_mode.load()==2||native_menu_input.blocks_game(now)):menu_input.blocks_game(now));
        const bool native_selective_capture=native_trainer_enabled&&native_input_mode.load()==1&&native_menu_input.selective_capture();
        input_capture.publish(capture,now,true,native_selective_capture);
        const bool drive=capture&&!native_trainer_enabled&&trainer->open()&&trainer->toggled("settings.drive_in_menu")
            &&!sandbox_input_capture.load()&&!menu_search.active()&&!trainer->editing_amount()&&!waiting_for_rebind.load()
            &&!host_settings_open()&&focused_process()==GetCurrentProcessId()&&!launch_catalog_inputs.blocked()
            &&runtime_in_vehicle.load()&&confirmed_menu_driver(*native,sq.native_profile_verified&&sq.reticle_vehicle_entry_verified);
        drive_until=drive?now+100:0;
        if(capture&&!native_selective_capture)capture_menu_controls(*native,drive);
        wardrobe_camera(now,drive);
        advance_replacement_startup(now);
        if(police_response.due(now)){
            police_response.advance(police_observation,*native,host,feature_qualification,now,
                diagnostic_action_lease.enabled()&&!trainer->open()&&!host_settings_open(),
                [&](const char* id){return trainer->toggled(id);});
            if(!police_response.active()){
                log("Private police experiment: "+police_response.message());
                publish_ui(UiCommit::Status,status());
            }
        }
        const auto previous_preview=preview->message();const bool was_active=preview->active();preview->advance(now);sync_appearance_gate();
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
        const auto previous_selective=selective->message();const bool selective_was_active=selective->active();selective->advance(now);sync_appearance_gate();
        if(selective_was_active&&!selective->active()&&selective->stage()=="states-confirmed")appearance_watch.applied(selective->target_player(),now);
        if(previous_selective!=selective->message()){trainer->set_message(selective->message());log(selective->message());publish_ui(UiCommit::Status,status());}
        advance_clothing(now);
        advance_hair(now);
        advance_fitting(now);
        advance_body_detail(now);
        if(npc_wardrobe&&npc_wardrobe->session()){
            const auto previous_npc=npc_wardrobe->message();npc_recovery->advance(now);if(npc_leaf->active()&&!npc_clothing->active())npc_leaf->advance(now);npc_wardrobe->advance(now);sync_appearance_gate();
            if(previous_npc!=npc_wardrobe->message()){trainer->set_message(npc_wardrobe->message());log("Jason NPC: "+npc_wardrobe->message());publish_ui(UiCommit::Status,status());}
        }
        advance_watch(now);
        advance_persistence(now);
        advance_deferred_travel();
        if(body_shape)body_shape->advance(appearance_busy_without_persistence()||(persistence&&persistence->held())||(player_transform_controller&&player_transform_controller->active()),static_cast<double>(now)/1000.0);
        const auto previous=trainer->last();trainer->advance(now);advance_native_menu_requests(now);advance_native_menu_commands();finish_read_only_wardrobe_timeout();finish_feature_job();finish_native_operation_owner();
        if(previous!=trainer->last()){log(trainer->last());publish_ui(UiCommit::Status,status());}
        if(now>=poll_at){poll_at=now+500;reply_outbox->flush();trainer->set_feature_transport_busy(reply_outbox->feature_pending());poll_launch_catalogs();poll_feature_files();poll_catalog_preparation();publish_trainer_stats();trainer->set_selective_capability(false);if(trainer->open()&&!wardrobe_gameplay_pending)trainer->update_wardrobe_caps(current_wardrobe_caps(trainer->wardrobe().source()));poll_research();poll_ui();}
        if(now>=hold_at){hold_at=now+250;trainer->held_tick();}
        publish_native_menu_view(now);if(!native_trainer_enabled)draw();native_script_clock.store(GetTickCount64(),std::memory_order_release);
        // Do not continue this frame's player, wardrobe or input work on a changing protagonist.
        if(native&&bed_input.pending()){
            const bool ready=!trainer->switching_story()&&!trainer->open()&&!host_settings_open()&&
                !menu_input.blocks_game(now)&&!native_menu_input.blocks_game(now)&&
                feature_qualification.native_profile_verified&&feature_qualification.player_observation_verified&&
                host&&host->game_build&&host->game_build()==1794606036u&&host->is_blocked&&!host->is_blocked();
            const auto action=bed_input.advance(*native,now,ready,[](BedInput::Ticket& owned,bool undo,bool verifying){
                return BedInput::change(feature_qualification.title_base,owned,undo,verifying,story_read,story_writable,story_exchange);
            },[](){
                constexpr auto name="_REMOVE_INTERACTION_PROMPT";
                if(!native->available(name)){log("Bed handoff: native close unavailable");return;}
                const bool closed=BedPrompt::close(feature_qualification.title_base,story_read,[&](std::uint32_t id){
                    return native->checked_call(name,{id}).state==NativeCallState::Returned;
                });
                log(closed?"Bed handoff: native close returned":"Bed handoff: no confirmed bed menu close");
            });
            if(action==1)log("Bed handoff: movement and interaction inputs mapped, prompt visibility unverified");
            else if(action==2)log("Bed handoff: original bed inputs active for occupant");
            else if(action==-1)log("Bed handoff: bed context did not match or could not be updated");
            else if(action==-3)log("Bed handoff: input refresh unconfirmed");
            else if(action==-2)log("Bed handoff: timed out waiting for actor and menu readiness");
        }
        if(native&&live_game.busy()){
            const bool ready=!trainer->switching_story()&&!trainer->open()&&!host_settings_open()&&!menu_input.blocks_game(now)&&
                !launch_catalog_inputs.blocked()&&feature_qualification.native_profile_verified&&feature_qualification.player_observation_verified;
            const auto stamp=GetTickCount64();
            if(live_game.story())live_game.dispatch(*native,stamp,ready&&!gameplay_busy(),[](std::uint32_t target,bool standard){
                const auto program=live_story_program;
                if(!program||!host_script_call_available(host)||!host->game_build||host->game_build()!=1794606036u||
                   !host->is_blocked||host->is_blocked())return false;
                log(standard?"Live story test: standard":"Live story test: alternate");
                // Fixed story switch wrapper in the verified native module. The returned task is opaque.
                constexpr std::uint32_t module=0x48391b87,entry=0x29143;
                std::uint64_t code{};std::uint32_t tag{},length{};std::array<unsigned char,24> prefix{};
                if(!story_read(program+0x10,&tag,sizeof(tag))||tag!=module||
                   !story_read(program+0xf8,&length,sizeof(length))||length<entry+prefix.size()||
                   !story_read(program+0xe8,&code,sizeof(code))||!story_read(code+entry,prefix.data(),prefix.size()))
                    return false;
                std::uint64_t stamp=14695981039346656037ull;
                for(auto byte:prefix)stamp=(stamp^byte)*1099511628211ull;
                if(stamp!=0x48d2c5c4757f0898ull)return false;
                const std::array<std::uint64_t,5> inputs{target,0,0,standard?1ull:0ull,0};
                std::uint64_t task{};
                if(native&&native->available("_IS_OTHER_PROTAGONIST_AVAILABLE")){
                    auto available=native->checked_call("_IS_OTHER_PROTAGONIST_AVAILABLE",{});
                    if(available.state==NativeCallState::Returned)
                        log((available.values[0]&255)?"Story switch: other protagonist reported available":"Story switch: other protagonist reported unavailable");
                }
                const auto rc=host->script_function_call(module,entry,inputs.data(),5,&task,1);
                return rc==0&&task!=0;
            });
            else live_game.tick(*native,stamp,ready);
        }
        if(trainer->story_queued()){
            const auto before_switch=trainer->last();
            trainer->dispatch_story_switch(now,!menu_input.blocks_game(now)&&!host_settings_open()&&!wardrobe_gameplay_pending&&!gameplay_busy());
            if(before_switch!=trainer->last())log(trainer->last());
        }
        host->script_wait(0);
    }
    if(native&&live_game.busy())live_game.stop(*native,"shutdown");
    sandbox_pad_deadline=0;sandbox_hotkeys_enabled=false;sandbox_hotkeys.clear();
    if(super_jump_controller)super_jump_controller->set_enabled(false);
    if(landing_protection)landing_protection->release(trainer&&trainer->toggled("player.god"));
    if(air_dash_controller)air_dash_controller->set_enabled(false);if(air_steering_controller)air_steering_controller->set_enabled(false);if(vehicle_hop_controller)vehicle_hop_controller->cancel();if(player_transform_controller)player_transform_controller->cancel(GetTickCount64());
    if(force_blast_controller)force_blast_controller->cancel();if(force_slam_controller)force_slam_controller->cancel();if(trainer)trainer->cancel_vehicle_controls();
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
// bit 0 = settings, bit 1 = occupied vehicle. Only a fresh script grant
// allows the runtime to pass driving axes during an otherwise full lease.
extern "C" __declspec(dllexport) int pm_trainer_input_context_v1(std::uint32_t flags) noexcept {
    if((flags&~3u)||!trainer_input_ready.load(std::memory_order_acquire))return 0;
    runtime_settings=(flags&1u)!=0;runtime_in_vehicle=(flags&2u)!=0;
    if(flags!=2){drive_until=0;return 0;}
    const auto until=drive_until.load(),now=GetTickCount64();
    return until>now&&until-now<=100?1:0;
}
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
        std::array<std::uint32_t,4> animal_masks{};
        {std::lock_guard lock(animal_pad_mutex);const bool animal_allowed=animal_attack_available.load()&&!(flags&1u);for(std::size_t i=0;i<4;++i){const auto chord=animal_pad_inputs[i].update(raw[i],animal_allowed);if(chord.pressed)animal_pad_attack=true;animal_masks[i]=chord.mask;}}
        const auto now=GetTickCount64(),deadline=sandbox_pad_deadline.load();
        if(!deadline||deadline<=now||deadline-now>2000){sandbox_hotkeys.clear();std::copy(animal_masks.begin(),animal_masks.end(),masks);return animal_attack_available.load()?0:-1;}
        SandboxHotkeys::PadButtons buttons{};for(std::size_t i=0;i<4;++i)buttons[i]=raw[i];
        const bool allowed=sandbox_hotkeys_enabled.load()&&!(flags&1u);
        const auto consumed=sandbox_hotkeys.pads(buttons,allowed);
        bool any{};for(std::size_t i=0;i<4;++i){masks[i]=(allowed?consumed[i]:0)|animal_masks[i];any=any||masks[i]!=0;}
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
extern "C" __declspec(dllexport) int pm_trainer_native_toggle_v2(){
    if(!native_trainer_enabled||!native_menu_input.take_toggle())return 0;
    if(!native_input_mode.load())heat_menu_opened.store(GetTickCount64());
    return 1;
}
extern "C" __declspec(dllexport) std::uint64_t pm_trainer_script_clock_v2(){return native_script_clock.load(std::memory_order_acquire);}
extern "C" __declspec(dllexport) int pm_trainer_native_input_v2(std::uint32_t mode,std::uint32_t* keys,char* text,std::uint32_t capacity){
    if(!native_trainer_enabled||mode>2||!keys||!text||!capacity||capacity>129)return -1;
    const auto end=std::find(text,text+capacity,'\0');if(end==text+capacity)return -1;
    std::string search(text,end);unsigned input{};const auto now=GetTickCount64();
    if(native_input_mode.exchange(mode)==0&&mode==1){
        const auto saved=heat_menu_opened.load();
        if(!saved||(now>saved&&now-saved>2500))heat_menu_opened.store(now);
    }
    const auto flags=native_menu_input.poll(mode==1,now,input,search);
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
    keyboard_bindings.load(home/L"keyboard-bindings.txt");apply_keyboard_bindings();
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
