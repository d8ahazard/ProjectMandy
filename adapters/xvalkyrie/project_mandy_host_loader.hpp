// Original optional mapped-title loader for XValkyrie. No title-specific code.
#pragma once
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <string>

namespace project_mandy_host {
struct TitleInfo {
    std::uint32_t struct_size, version;
    void* image_base;
    std::uint64_t image_size;
    const wchar_t* exe_path;
};
static_assert(sizeof(TitleInfo) == 32);
inline void load_requested(std::uint64_t base, std::uint64_t bytes, const std::wstring& exe) {
    const DWORD previous_error = GetLastError();
    const DWORD needed = GetEnvironmentVariableW(L"XV_HOST_DLLS", nullptr, 0);
    if (!needed || needed > 32768) { SetLastError(previous_error); return; }
    std::wstring paths(needed,L'\0');
    const DWORD got = GetEnvironmentVariableW(L"XV_HOST_DLLS", paths.data(), needed);
    if (!got || got >= needed) { SetLastError(previous_error); return; }
    paths.resize(got);
    const TitleInfo info{sizeof(TitleInfo),1,reinterpret_cast<void*>(base),bytes,exe.c_str()};
    std::size_t start = 0;
    do {
        const auto end = paths.find(L';',start);
        const auto name = paths.substr(start,end == std::wstring::npos ? end : end-start);
        if (!name.empty()) {
            const std::filesystem::path path(name);
            if (!path.is_absolute()) {
                std::fprintf(stderr,"[HostAddons] relative path refused\n");
            } else {
                const HMODULE module = LoadLibraryExW(path.c_str(),nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
                if (!module) std::fprintf(stderr,"[HostAddons] DLL failed, error %lu\n",GetLastError());
                else {
                    auto entry = GetProcAddress(module,"project_mandy_on_title_mapped");
                    if (!entry) entry = GetProcAddress(module,"victory_on_title_mapped");
                    if (entry) {
                        const auto call = reinterpret_cast<int(*)(const TitleInfo*)>(entry);
                        std::fprintf(stderr,"[HostAddons] mapped callback returned %d\n",call(&info));
                    } else std::fprintf(stderr,"[HostAddons] no mapped-title callback\n");
                    // Hooks can retain code for process lifetime. Never unload here.
                }
            }
        }
        if (end == std::wstring::npos) break;
        start = end+1;
    } while (start < paths.size());
    SetLastError(previous_error);
}
}
