// Original process-local input-capture lease. The host owns mapping creation.
#pragma once
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <array>
#include <cstdint>
#include <cwchar>
#include <limits>

namespace mandy {
inline constexpr std::uint64_t input_capture_lease_ms=2000,input_capture_retry_ms=500;
inline constexpr std::uint64_t input_capture_native_page=std::uint64_t{1}<<63;
inline std::array<wchar_t,96> input_capture_name(std::uint32_t pid) noexcept {
    std::array<wchar_t,96> name{};
    std::swprintf(name.data(),name.size(),L"Local\\ProjectMandy.InputCapture.v1.%lu",static_cast<unsigned long>(pid));return name;
}
inline constexpr std::uint64_t input_capture_deadline(bool blocking,std::uint64_t now,bool native_page=false) noexcept {
    const auto deadline=!blocking?0:now>std::numeric_limits<std::uint64_t>::max()-input_capture_lease_ms?
        std::numeric_limits<std::uint64_t>::max():now+input_capture_lease_ms;
    return !deadline||!native_page?deadline:deadline<input_capture_native_page?deadline|input_capture_native_page:0;
}
class InputCapturePublisher {
public:
    InputCapturePublisher()=default;
    InputCapturePublisher(const InputCapturePublisher&)=delete;
    InputCapturePublisher& operator=(const InputCapturePublisher&)=delete;
    ~InputCapturePublisher(){stop();}
    // Called during normal plugin loading, never from DllMain.
    void resume() noexcept {
        const auto error=GetLastError();AcquireSRWLockExclusive(&lock_);
        stopped_=false;next_open_=0;ReleaseSRWLockExclusive(&lock_);SetLastError(error);
    }
    // Keyboard callbacks update an already retained view without opening one.
    // The script heartbeat owns absent-map retries, at most twice per second.
    void publish(bool blocking,std::uint64_t now,bool allow_open=true,bool native_page=false) noexcept {
        const auto error=GetLastError();AcquireSRWLockExclusive(&lock_);
        if(!stopped_){
            if(!view_&&allow_open&&now>=next_open_){
                next_open_=now>UINT64_MAX-input_capture_retry_ms?UINT64_MAX:now+input_capture_retry_ms;
                const auto name=input_capture_name(GetCurrentProcessId());
                mapping_=OpenFileMappingW(FILE_MAP_WRITE,FALSE,name.data());
                if(mapping_){
                    view_=static_cast<volatile LONG64*>(MapViewOfFile(mapping_,FILE_MAP_WRITE,0,0,sizeof(LONG64)));
                    if(!view_){CloseHandle(mapping_);mapping_=nullptr;}
                }
            }
            if(view_)InterlockedExchange64(view_,static_cast<LONG64>(input_capture_deadline(blocking,now,native_page)));
        }
        ReleaseSRWLockExclusive(&lock_);SetLastError(error);
    }
    // Zero before releasing our view; a late callback cannot reopen after stop.
    void stop() noexcept {
        const auto error=GetLastError();AcquireSRWLockExclusive(&lock_);stopped_=true;
        if(view_){InterlockedExchange64(view_,0);UnmapViewOfFile(const_cast<LONG64*>(view_));view_=nullptr;}
        if(mapping_){CloseHandle(mapping_);mapping_=nullptr;}
        next_open_=0;ReleaseSRWLockExclusive(&lock_);SetLastError(error);
    }
private:
    SRWLOCK lock_=SRWLOCK_INIT;
    HANDLE mapping_{};volatile LONG64* view_{};
    std::uint64_t next_open_{};bool stopped_{};
};
static_assert(sizeof(LONG64)==8&&alignof(LONG64)>=8);
}
