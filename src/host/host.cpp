// Project Mandy's original host boundary. No renderer or game object layouts.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cstdint>
#include <cstddef>
#include <cwchar>
#include <string>
#include "../appearance/appearance.hpp"
#include "../appearance/transient.hpp"
#include "../appearance/wardrobe_bridge.hpp"
#include "../appearance/recipe_bridge.hpp"
#include "../appearance/composition_bridge.hpp"
#include "../features/item_thunk_host.hpp"
#include "../features/vehicle_reference_host.hpp"
#include "../features/vehicle_mods_host.hpp"
#include "../features/player_handoff_schedule_host.hpp"
#include "../features/body_shape_host.hpp"
#include "../features/wallet_heat_host.hpp"

struct TitleInfo {
    std::uint32_t struct_size, version;
    void* image_base;
    std::uint64_t image_size;
    const wchar_t* exe_path;
};
static_assert(sizeof(TitleInfo) == 32);
static_assert(offsetof(TitleInfo, exe_path) == 24);
struct PMStatus {
    std::uint32_t size, version, mode, installed, wardrobe_verified, coverage_verified;
    std::uint64_t lucia_requests, mandy_requests, remapped, fallback;
};
namespace {
bool experimental = false;
bool attached = false;
std::wstring setting(const wchar_t* key) {
    const DWORD size = GetEnvironmentVariableW(key, nullptr, 0);
    if (!size || size > 32768) return {};
    std::wstring result(size, L'\0');
    const DWORD count = GetEnvironmentVariableW(key, result.data(), size);
    if (!count || count >= size) return {};
    result.resize(count);
    return result;
}
void record(const char* status, const char* mode) {
    const auto path = setting(L"PROJECT_MANDY_HOST_LOG");
    if (path.empty()) return;
    const HANDLE file = CreateFileW(path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                   nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return;
    const std::string text = std::string("ProjectMandy host: ") + status + "; mode=" + mode +
        "; wardrobe_verified=false; coverage_verified=false\r\n";
    DWORD written = 0;
    WriteFile(file, text.data(), static_cast<DWORD>(text.size()), &written, nullptr);
    CloseHandle(file);
}
int attach(const TitleInfo* info) {
    if (!info || info->struct_size < sizeof(TitleInfo) || info->version != 1 ||
        !info->image_base || !info->image_size || !info->exe_path || !*info->exe_path) return -1;
    if (attached) return -2;
    const auto text = setting(L"PROJECT_MANDY_APPEARANCE");
    auto mode = pm::appearance::Mode::Observe;
    if (text == L"off") mode = pm::appearance::Mode::Off;
    else if (text == L"experimental-model-alias") mode = pm::appearance::Mode::ExperimentalModelAlias;
    else if (!text.empty() && text != L"observe") return -3;
    experimental = setting(L"PROJECT_MANDY_EXPERIMENTAL") == L"1";
    const bool transient_ready = pm::appearance::transient::configure(info->image_base, info->image_size, experimental);
    record(transient_ready ? "identity-apply-profile-ready" : "identity-apply-profile-unavailable", "transient-kind1");
    const bool clothing_ready = pm::appearance::wardrobe::configure(info->image_base, info->image_size, experimental);
    record(clothing_ready ? "clothing-profile-ready" : "clothing-profile-unavailable", "known-leaf-mode1");
    const bool recipe_ready = pm::appearance::recipe::configure(info->image_base, info->image_size, experimental);
    record(recipe_ready ? "body-recipe-profile-ready" : "body-recipe-profile-unavailable", "explicit-source-kind2");
    const bool composition_ready = pm::appearance::composition::configure(info->image_base, info->image_size, experimental);
    record(composition_ready ? "composition-profile-ready" : "composition-profile-unavailable", "complete-source-kind2");
    const bool leaf_ready=composition_ready&&pm::appearance::composition::configure_leaf_runtime(info->image_base,info->image_size,experimental);
    record(leaf_ready?"clothing-leaf-profile-ready":"clothing-leaf-profile-unavailable","dynamic-kind1-with-exclusive-recovery");
    const bool removal_ready=composition_ready&&pm::appearance::composition::configure_removal_runtime(info->image_base,info->image_size,experimental);
    record(removal_ready?"clothing-removal-profile-ready":"clothing-removal-profile-unavailable","targeted-active-leaf-removal");
    const bool item_requested=experimental&&setting(L"PROJECT_MANDY_ITEM_VM_THUNK")==L"1";
    const bool item_ready=pm::features::configure_item_thunk(info->image_base,info->image_size,item_requested,setting(L"PROJECT_MANDY_ITEM_VM_ZERO_TAIL")==L"1");
    const bool scheduled_handoff_ready=pm::features::handoff::configure(info->image_base,info->image_size,item_requested);
    record(scheduled_handoff_ready?"player-scheduled-handoff-profile-ready":"player-scheduled-handoff-profile-unavailable","experimental-original-scheduler-node");
    record(item_ready&&item_requested?"item-thunk-profile-ready":"item-thunk-disabled-or-awaiting-native-base","optional-original-allocated-wrapper");
    const bool vehicle_reference_ready=pm::features::vehicle::configure(info->image_base,info->image_size,experimental&&setting(L"SHVI_EXPERIMENTAL_VEHICLE")==L"1");
    record(vehicle_reference_ready?"vehicle-reference-profile-ready":"vehicle-reference-profile-unavailable","exact-task-callback-correlation");
    const bool body_shape_ready=pm::features::body_shape::configure(info->image_base,info->image_size,experimental);
    record(body_shape_ready?"body-shape-profile-ready":"body-shape-profile-unavailable","read-before-write-body-controls");
    const bool wallet_heat_ready=pm::features::wallet_heat::configure(info->image_base,info->image_size,experimental);
    record(wallet_heat_ready?"wallet-heat-profile-ready":"wallet-heat-profile-unavailable","signature-checked-live-money-and-heat");
    const bool vehicle_mods_ready=pm::features::vehicle_mods::configure(info->image_base,info->image_size,experimental);
    record(vehicle_mods_ready?"vehicle-mods-profile-pending-first-use":"vehicle-mods-profile-unavailable","byte-verified-part-functions");
    const auto result = pm::appearance::attach({info->image_base, info->image_size, mode, experimental});
    record(pm::appearance::status_name(result.status), pm::appearance::mode_name(mode));
    attached = result.status == pm::appearance::Status::Installed || result.status == pm::appearance::Status::Disabled;
    return attached ? 0 : -10 - static_cast<int>(result.status);
}
}
extern "C" __declspec(dllexport) int victory_on_title_mapped(const TitleInfo* info) {
    const DWORD old_error = GetLastError();
    const int result = attach(info);
    SetLastError(old_error);
    return result;
}
extern "C" __declspec(dllexport) int project_mandy_on_title_mapped(const TitleInfo* info) {
    return victory_on_title_mapped(info);
}
extern "C" __declspec(dllexport) int pm_set_appearance_mode(std::uint32_t mode) {
    if (mode > static_cast<std::uint32_t>(pm::appearance::Mode::ExperimentalModelAlias)) return -1;
    const auto result = pm::appearance::set_mode(static_cast<pm::appearance::Mode>(mode), experimental);
    return result == pm::appearance::Status::Installed || result == pm::appearance::Status::Disabled
        ? 0 : -100-static_cast<int>(result);
}
extern "C" __declspec(dllexport) int pm_select_replacement_model(std::uint64_t model) {
    return pm::appearance::select_replacement(model,experimental)?0:-1;
}
extern "C" __declspec(dllexport) std::uint64_t pm_selected_replacement_model() {
    return pm::appearance::selected_replacement();
}
extern "C" __declspec(dllexport) std::uint32_t pm_get_appearance_status(PMStatus* out, std::uint32_t size) {
    if (!out || size < sizeof(PMStatus)) return 0;
    const auto value = pm::appearance::snapshot();
    *out = {sizeof(PMStatus), 1, static_cast<std::uint32_t>(value.mode), value.installed,
            value.wardrobe_retention_verified, value.global_scene_coverage_verified,
            value.lucia_requests, value.mandy_requests, value.remapped, value.fallback};
    return sizeof(PMStatus);
}
