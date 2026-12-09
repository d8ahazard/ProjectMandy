#pragma once
#include <array>
#include <cstdint>
#include "source_provenance.hpp"

namespace pm::appearance::leaf {struct Subject;enum class Finish:std::uint32_t;}

namespace pm::appearance::composition {
struct Row {std::uint32_t key,state,selected_state,category,context;bool operator==(const Row&)const=default;};
struct Part {std::uint32_t key,state,category,context,kind,registered;};
struct MetadataQuery {std::uint32_t key,state;};
static_assert(sizeof(MetadataQuery)==8);
static_assert(sizeof(Row)==20&&sizeof(Part)==24);
inline constexpr unsigned profile_parts=21;
inline constexpr unsigned attachment_parts=6;
inline constexpr unsigned mandy_parts=3;
inline constexpr unsigned source_parts=4;
inline constexpr unsigned snapshot_copy_parts=2;
using SourceRow=ProvenanceRow;
// Read-only provider refusal stage. It grants no source authority or lease.
struct SourceDiagnostic {std::uint32_t stage{};std::int32_t cache_result{-2};std::uint32_t ready{},source_count{},matches{},metadata_valid{},row_valid{},stable{};};
static_assert(sizeof(SourceDiagnostic)==32);
// Read-only per-actor discovery receipt. Ticket grants no write/lifetime authority.
struct ActorObservation {std::uint64_t model{};std::uint32_t persona{},selector{},handle{},markers{};std::uint64_t ticket{},qualification_epoch{};};
static_assert(sizeof(ActorObservation)==40);
// Actual selected object is bound to one engine-owned source/definition. Status
// 0=global leaf absent,1=registered valid,2=present but validation refused. No write authority.
struct OwnedPartObservation {SourceRow source;std::uint32_t kind{},catalogue_status{};};
static_assert(sizeof(OwnedPartObservation)==32);

struct Span {std::uint32_t rva,bytes;std::array<unsigned char,32> hash;};
bool configure(void* base,std::uint64_t size,bool consent) noexcept;
bool configure_leaf_runtime(void* base,std::uint64_t size,bool consent) noexcept;
bool configure_removal_runtime(void* base,std::uint64_t size,bool consent) noexcept;
std::uint32_t classify_category(std::uint32_t category) noexcept;
#ifdef PM_APPEARANCE_TEST
struct FixtureProfile {
 void* base;std::uint64_t size;std::uint32_t timestamp;
 std::array<Span,profile_parts> spans;
 std::uint32_t cache_count_rva,cache_data_rva,stride_rva,indices_rva,pool_rva;
 std::array<Span,attachment_parts> attachment;
 std::uint32_t attachment_dispatch_rva{};
 std::array<Span,mandy_parts> mandy;
 std::array<Span,source_parts> source;
 std::array<Span,snapshot_copy_parts> snapshot_copy;
};
bool configure_fixture(const FixtureProfile&,bool consent) noexcept;
bool read_copy_fixture(std::uintptr_t,void*,std::size_t) noexcept;
std::uint64_t reserve_leaf_fixture(const leaf::Subject&) noexcept;
int finish_leaf_fixture(std::uint64_t,leaf::Finish) noexcept;
#endif
}
// Only invoke on the script callback. All row arrays are bounded to128.
// Lookup/capture are read-only. Kind0 unknown/1 identity/2 clothing/3 body.
// Only actual registered clothing may be added/removed. Every other current
// selection must survive byte-exact key/state/category/context validation.
extern "C" __declspec(dllexport) std::uint32_t pm_composition_capability() noexcept;
extern "C" __declspec(dllexport) int pm_composition_lookup(std::uint32_t key,std::uint32_t state,void* part_out24) noexcept;
// Fresh base profile once for this bounded operation; every leaf/state/category
// still undergoes the same metadata validation. Results are all-or-refuse.
extern "C" __declspec(dllexport) int pm_composition_lookup_batch(const void* key_state_pairs8,std::uint32_t count,void* parts_out24) noexcept;
// Targeted-only readback has no inferred Source24 provenance.
extern "C" __declspec(dllexport) int pm_capture_selected_appearance(std::uint64_t ped,void* parts_out24,std::uint32_t capacity,std::uint32_t* count) noexcept;
// Actual selected-object source receipt, for targeted reservation/recovery only.
extern "C" __declspec(dllexport) int pm_capture_targeted_sources(std::uint64_t ped,void* rows_out24,std::uint32_t capacity,std::uint32_t* count) noexcept;
extern "C" __declspec(dllexport) int pm_composition_capture(std::uint64_t ped,void* rows_out20,std::uint32_t capacity,std::uint32_t* count_out) noexcept;
extern "C" __declspec(dllexport) int pm_prepare_composition(std::uint64_t ped,const void* before20,std::uint32_t before_count,const void* desired20,std::uint32_t desired_count,void* descriptor_out12) noexcept;
// Explicit mature-body workflow only. Infers at most one known native body
// delta, qualifies the actual model/body markers, and never removes a body part
// that this host did not itself add and confirm on that same native subject.
extern "C" __declspec(dllexport) int pm_prepare_composition_body(std::uint64_t ped,const void* before20,std::uint32_t before_count,const void* desired20,std::uint32_t desired_count,void* descriptor_out12) noexcept;
extern "C" __declspec(dllexport) std::uint32_t pm_composition_matches(std::uint64_t low,std::uint32_t high,const void* desired20,std::uint32_t count) noexcept;
// 1 complete exact definitions;0 incomplete;UINT32_MAX invalid/unowned.
extern "C" __declspec(dllexport) std::uint32_t pm_composition_definitions(std::uint64_t low,std::uint32_t high) noexcept;
extern "C" __declspec(dllexport) int pm_replace_composition(std::uint64_t ped,std::uint64_t low,std::uint32_t high) noexcept;
extern "C" __declspec(dllexport) int pm_release_composition(std::uint64_t low,std::uint32_t high) noexcept;
// Read-only acknowledgment of independent actor ownership, not visual success.
// 1 requires this submitted resource in the actual actor's appearance owners,
// the reverse actor-pointer resource lease, and stable completed-build storage.
// 0 means not attached; UINT32_MAX means unqualified/invalid/changing evidence.
extern "C" __declspec(dllexport) std::uint32_t pm_composition_attached(
    std::uint64_t ped,std::uint64_t low,std::uint32_t high) noexcept;
// On proven independent actor ownership, abandon only our caller lease and
// retain the exact host-validated previous selection as one recovery authority.
// This does not report the partial appearance as successful.
extern "C" __declspec(dllexport) int pm_abandon_attached_composition(
    std::uint64_t low,std::uint32_t high) noexcept;
// Restore accepts no caller-supplied rows or identity exemptions. It uses only
// that retained snapshot, on the same actual CPed/handle/model. Normal edits
// remain blocked until exact restoration and its lease release are confirmed.
extern "C" __declspec(dllexport) int pm_prepare_composition_restore(
    std::uint64_t ped,void* descriptor_out12) noexcept;

// Narrow optional identity operation: actual logical Lucia and measured female
// body markers only; exact fixed Mandy32 core replaces corresponding core
// categories, while every current garment/unknown/body-detail row is retained.
extern "C" __declspec(dllexport) std::uint32_t pm_mandy_composition_capability() noexcept;
extern "C" __declspec(dllexport) int pm_prepare_composition_mandy(
    std::uint64_t ped,const void* before20,std::uint32_t before_count,
    const void* desired20,std::uint32_t desired_count,void* descriptor_out12) noexcept;

// Version2 is a distinct 24-byte recipe ABI. The return value is exactly24;
// callers must never pass these buffers to the older20-byte entry points.
extern "C" __declspec(dllexport) std::uint32_t pm_composition_source_bytes_v2() noexcept;
// Read-only cache invalidation stamp, not permission to execute a native call.
extern "C" __declspec(dllexport) std::uint64_t pm_composition_profile_epoch_v3() noexcept;
// One fresh profile proof with independent per-row read-only metadata validity.
extern "C" __declspec(dllexport) int pm_composition_metadata_observe_v3(const void*,std::uint32_t,void*) noexcept;
extern "C" __declspec(dllexport) int pm_composition_capture_v2(std::uint64_t ped,void* rows_out24,std::uint32_t capacity,std::uint32_t* count_out) noexcept;
// A source lookup is authority only when an exact row is present in a stable,
// ready, native compiled provider. Registry metadata alone cannot supply it.
extern "C" __declspec(dllexport) int pm_composition_source_lookup_v2(std::uint64_t provider_low,std::uint32_t provider_high,std::uint32_t key,std::uint32_t state,void* row_out24) noexcept;
extern "C" __declspec(dllexport) int pm_composition_source_diagnostic_v2(std::uint64_t provider_low,std::uint32_t provider_high,std::uint32_t key,std::uint32_t state,void* diagnostic_out32) noexcept;
extern "C" __declspec(dllexport) int pm_prepare_composition_v2(std::uint64_t ped,const void* before24,std::uint32_t before_count,const void* desired24,std::uint32_t count,void* descriptor_out12) noexcept;
extern "C" __declspec(dllexport) int pm_prepare_composition_body_v2(std::uint64_t ped,const void* before24,std::uint32_t before_count,const void* desired24,std::uint32_t count,void* descriptor_out12) noexcept;
extern "C" __declspec(dllexport) int pm_prepare_composition_mandy_v2(std::uint64_t ped,const void* before24,std::uint32_t before_count,const void* desired24,std::uint32_t count,void* descriptor_out12) noexcept;
extern "C" __declspec(dllexport) std::uint32_t pm_composition_matches_v2(std::uint64_t low,std::uint32_t high,const void* desired24,std::uint32_t count) noexcept;

// Experimental category-template construction, distinct from an exact native
// provider row. Target must be registered Clothing; context/role must come from
// an actual same-category source on this subject or its held native provider.
extern "C" __declspec(dllexport) std::uint32_t pm_composition_template_capability_v2() noexcept;
extern "C" __declspec(dllexport) int pm_composition_template_resolve_v2(
    std::uint64_t ped,std::uint64_t provider_low,std::uint32_t provider_high,
    std::uint32_t key,std::uint32_t state,void* row_out24) noexcept;
// Read-only original wardrobe authority, independent of per-operation leases.
// Two actual actor snapshots maximum; no caller-supplied rows grant authority.
extern "C" __declspec(dllexport) std::uint32_t pm_appearance_baseline_capability() noexcept;
extern "C" __declspec(dllexport) int pm_capture_appearance_baseline(std::uint64_t ped,std::uint64_t session,std::uint64_t* token) noexcept;
// Atomic explicit recapture: refusal preserves the previous Reset authority.
extern "C" __declspec(dllexport) int pm_recapture_appearance_baseline(std::uint64_t previous,std::uint64_t ped,std::uint64_t session,std::uint64_t* token) noexcept;
extern "C" __declspec(dllexport) int pm_appearance_baseline_original(std::uint64_t token,std::uint64_t ped,std::uint64_t session,void* rows24,std::uint32_t capacity,std::uint32_t* count) noexcept;
extern "C" __declspec(dllexport) int pm_prepare_appearance_baseline_restore(std::uint64_t token,std::uint64_t ped,std::uint64_t session,void* descriptor_out12) noexcept;
extern "C" __declspec(dllexport) std::uint32_t pm_appearance_baseline_matches(std::uint64_t token,std::uint64_t ped,std::uint64_t session,std::uint64_t descriptor_low,std::uint32_t descriptor_high) noexcept;
// 1 means exact full original appearance AND clean native caller ownership.
extern "C" __declspec(dllexport) std::uint32_t pm_appearance_baseline_verified(std::uint64_t token,std::uint64_t ped,std::uint64_t session) noexcept;
// Discards read-only data, not a restoration claim. Held/uncertain native
// restoration references prevent discard; changed/despawned actors do not.
extern "C" __declspec(dllexport) int pm_release_appearance_baseline(std::uint64_t token,std::uint64_t ped,std::uint64_t session) noexcept;

// Process-local desired selection; only a successfully selected actual Mandy32
// snapshot grants authority. No UI rows, external actor pointers or disk recipes.
extern "C" __declspec(dllexport) std::uint32_t pm_appearance_intent_capability() noexcept;
extern "C" __declspec(dllexport) int pm_capture_appearance_intent(std::uint64_t ped,std::uint64_t session,std::uint64_t expected_revision,std::uint64_t* revision) noexcept;
extern "C" __declspec(dllexport) int pm_appearance_intent_original(std::uint64_t session,std::uint64_t revision,void* rows24,std::uint32_t capacity,std::uint32_t* count) noexcept;
extern "C" __declspec(dllexport) int pm_prepare_appearance_intent(std::uint64_t ped,std::uint64_t session,std::uint64_t revision,void* descriptor12) noexcept;
extern "C" __declspec(dllexport) std::uint32_t pm_appearance_intent_matches(std::uint64_t session,std::uint64_t revision,std::uint64_t low,std::uint32_t high) noexcept;
extern "C" __declspec(dllexport) int pm_release_appearance_intent(std::uint64_t session,std::uint64_t revision) noexcept;

extern "C" __declspec(dllexport) int pm_observe_appearance_actors(const void* peds64,const void* handles32,std::uint32_t count,void* observations40) noexcept;

extern "C" __declspec(dllexport) int pm_observe_owned_appearance(std::uint64_t ped,void* out,std::uint32_t capacity,std::uint32_t* count) noexcept;

// Version3 held-provider replacement: source rows stay process-local and are
// revalidated against the exact supported provider before recipe acquisition.
extern "C" __declspec(dllexport) int pm_composition_replacement_rows_v3(std::uint64_t,std::uint32_t,void*,std::uint32_t,std::uint32_t*) noexcept;
extern "C" __declspec(dllexport) int pm_prepare_replacement_identity_v3(std::uint64_t,std::uint64_t,std::uint32_t,const void*,std::uint32_t,const void*,std::uint32_t,void*) noexcept;

// Read-only host-owned recovery authority. No caller rows are accepted. This
// verifies the exact held recovery snapshot/resource and current actor binding.
extern "C" __declspec(dllexport) std::uint32_t pm_composition_recovery_matches(std::uint64_t low,std::uint32_t high,std::uint64_t ped) noexcept;
