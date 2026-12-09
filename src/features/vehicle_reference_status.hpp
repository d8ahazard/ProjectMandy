#pragma once
#include <cstdint>
namespace pm::features::vehicle {
// Bounded diagnostic counters; no raw memory reads or game calls in this ABI.
struct ReferenceStats {
    std::uint32_t size{},version{};
    std::uint64_t callbacks{},callbacks_with_tracked{},entry_matches{},entry_map_refused{},entry_task_mismatch{},entry_type_refused{},stamp_refused{},observations{},copier_calls{},copier_scope_matches{},copier_callsite_matches{},copier_type_matches{},track_calls{},tls_refused{};
    std::uint64_t last_creation{},last_physical{},last_map_code{},last_map_handle{},last_mapped_task{},last_tracked_task{},last_gc_group{},last_copier_return{},last_copier_bytes{};
    std::uint64_t domain_refused{},ambiguous_domains{},last_domain_code{},last_domain_mask{},last_selected_gc{};
};
}
