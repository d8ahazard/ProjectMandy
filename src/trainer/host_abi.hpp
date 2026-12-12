// Project Mandy - independently authored interface declarations for a ScriptHook VI host.
// The external host and its SDK are not bundled. Only the documented C ABI is used.
#pragma once
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include <span>
#include <string_view>

namespace mandy {
struct Entity { std::uint64_t lo{}, hi{}; explicit operator bool() const { return lo || hi; } };
struct Vec3 { float x{}, y{}, z{}; };
struct HostApi {
    std::uint32_t size; std::uint16_t major, minor;
    void (*log)(const char*);
    const char* (*game_name)();
    std::uint32_t (*game_build)();
    int (*is_blocked)();
    int (*script_register)(void*, void (*)(void*), void*);
    void (*module_unregister)(void*);
    void (*script_wait)(std::uint32_t);
    void (*native_init)(std::uint64_t);
    void (*native_push64)(std::uint64_t);
    std::uint64_t* (*native_call)();
    std::uint64_t* (*global_ptr)(std::int32_t);
    int (*keyboard_register)(void (*)(std::uint32_t, int, void*), void*);
    int (*tick_register)(void*, void (*)(void*), void*);
    int (*world_get_all)(std::uint32_t, Entity*, int);
    void* (*entity_ptr)(const Entity*);
    void* (*static_ptr)(std::uint32_t, std::uint32_t, std::uint32_t);
    int (*present_register)(void*, void*);
    int (*present_unregister)(void*, void*);
    int (*native_exists)(std::uint64_t);
    int (*script_function_call)(std::uint32_t,std::uint32_t,const std::uint64_t*,std::uint32_t,std::uint64_t*,std::uint32_t);
    int (*script_object_pin)(std::uint64_t,std::uint64_t*);
    int (*script_object_unpin)(std::uint64_t);
    // Optional append-only ScriptHook VI SDK extensions (GPL-3.0-or-later),
    // donor bfb9a3e3b48bc6299fcce8296d1768f9ef941de9. No installed core swap.
    int (*hud_subtitle_show)(const char*,std::int32_t);
    int (*hud_subtitle_clear)();
    int (*hud_help_show)(const char*,std::int32_t,std::uint64_t*);
    int (*hud_help_clear)(std::uint64_t);
    int (*script_context_enter)(std::uint32_t);
    int (*script_context_leave)();
    int (*script_native_task)(std::uint64_t,std::uint64_t,const std::uint64_t*,std::uint32_t,std::uint64_t*);
    int (*script_task_is_completed)(std::uint64_t,std::int32_t*);
    int (*script_owner_tick)();
    // Optional append-only checked-call extension. Read immediately after
    // native_call, before another invocation replaces this thread's status.
    // 0 returned, 1 not submitted, 2 deferred, 3 failed/unknown; negative unavailable.
    int (*native_call_status)();
};
static_assert(sizeof(Entity) == 16);
static_assert(offsetof(HostApi, native_exists) == 152);
static_assert(offsetof(HostApi, script_function_call) == 160);
static_assert(offsetof(HostApi, script_object_pin) == 168);
static_assert(offsetof(HostApi, script_object_unpin) == 176);
static_assert(offsetof(HostApi,hud_subtitle_show)==184);
static_assert(offsetof(HostApi,script_context_enter)==216);
static_assert(offsetof(HostApi,script_context_leave)==224);
static_assert(offsetof(HostApi,script_native_task)==232);
static_assert(offsetof(HostApi,script_task_is_completed)==240);
static_assert(offsetof(HostApi,script_owner_tick)==248);
static_assert(offsetof(HostApi,native_call_status)==256);
static_assert(sizeof(HostApi)==264);
inline constexpr std::uint32_t kBaseHostApiSize=160;
inline bool host_script_call_available(const HostApi* api) {
    return api&&api->major==1&&api->size>=offsetof(HostApi,script_function_call)+sizeof(api->script_function_call)&&api->script_function_call;
}
inline bool host_strong_pins_available(const HostApi* api) {
    return api&&api->major==1&&api->size>=offsetof(HostApi,script_object_unpin)+sizeof(api->script_object_unpin)&&api->script_object_pin&&api->script_object_unpin;
}
// Availability is an ABI contract check, not per-game native qualification.
// These APIs run on the host script callback only. Contexts end on script_wait;
// start a fresh context after yielding. Never replace a pending native task.
inline bool host_script_context_available(const HostApi* api) {
    return api&&api->major==1&&api->size>=offsetof(HostApi,script_context_leave)+sizeof(api->script_context_leave)
        &&api->script_context_enter&&api->script_context_leave;
}
inline bool host_native_task_available(const HostApi* api) {
    return host_strong_pins_available(api)&&api->size>=offsetof(HostApi,script_task_is_completed)+sizeof(api->script_task_is_completed)
        &&api->script_native_task&&api->script_task_is_completed;
}
inline bool host_owner_tick_available(const HostApi* api) {
    return api&&api->major==1&&api->size>=offsetof(HostApi,script_owner_tick)+sizeof(api->script_owner_tick)&&api->script_owner_tick;
}
constexpr std::uint64_t engine_hash(std::string_view text) {
    std::uint32_t h = 0;
    bool quoted = !text.empty() && text.front() == '"';
    for (std::size_t i = quoted ? 1 : 0; i < text.size(); ++i) {
        auto c = static_cast<unsigned char>(text[i]);
        if (quoted && c == '"') break;
        if (c >= 'A' && c <= 'Z') c = static_cast<unsigned char>(c + ('a' - 'A'));
        if (c == '\\') c = '/';
        h += c; h += h << 10; h ^= h >> 6;
    }
    h += h << 3; h ^= h >> 11; h += h << 15;
    return 0x5649000000000000ull | h;
}
inline std::uint64_t fslot(float v) { return std::bit_cast<std::uint32_t>(v); }
inline std::uint64_t xy_slot(Vec3 v) { return fslot(v.x) | (fslot(v.y) << 32); }
inline float float_value(std::uint64_t v) { return std::bit_cast<float>(static_cast<std::uint32_t>(v)); }
using Slots = std::array<std::uint64_t, 4>;
enum class NativeCallState:int {Unavailable=-1,Returned=0,NotSubmitted=1,Deferred=2,Failed=3};
struct NativeCallResult {Slots values{};NativeCallState state{NativeCallState::Unavailable};};
template<class T> T slot_value(const Slots& s) { static_assert(sizeof(T) <= sizeof(s)); T v{}; std::memcpy(&v, s.data(), sizeof(v)); return v; }
class NativePort {
public:
    virtual ~NativePort() = default;
    virtual bool available(std::string_view name) const = 0;
    virtual Slots call(std::string_view name, std::initializer_list<std::uint64_t> args) = 0;
    virtual bool available_hash(std::uint64_t) const { return false; }
    virtual Slots call_hash(std::uint64_t,std::span<const std::uint64_t>) { return {}; }
    // Original synthetic ports use ordinary C++ call completion. Production
    // adapters must override availability rather than pretending legacy zero
    // slots establish that a void mutation completed.
    virtual bool checked_calls_available()const{return true;}
    virtual NativeCallResult checked_call(std::string_view name,std::initializer_list<std::uint64_t> args){
        if(!available(name))return {{},NativeCallState::NotSubmitted};
        try{return {call(name,args),NativeCallState::Returned};}
        catch(...){return {{},NativeCallState::Failed};}
    }
};
class HostPort final : public NativePort {
public:
    explicit HostPort(const HostApi* api) : api_(api) {}
    bool available(std::string_view name) const override { return api_->native_exists(engine_hash(name)) != 0; }
    bool available_hash(std::uint64_t hash) const override { return api_->native_exists(hash) != 0; }
    Slots call(std::string_view name, std::initializer_list<std::uint64_t> args) override {
        return call_hash(engine_hash(name),std::span<const std::uint64_t>(args.begin(),args.size()));
    }
    Slots call_hash(std::uint64_t hash,std::span<const std::uint64_t> args) override {
        Slots out{};
        if (!available_hash(hash) || api_->is_blocked()) return out;
        api_->native_init(hash);
        for (auto arg : args) api_->native_push64(arg);
        if (auto* ret = api_->native_call()) std::memcpy(out.data(), ret, sizeof(out));
        return out;
    }
    bool checked_calls_available()const override{
        return api_&&api_->major==1&&api_->size>=offsetof(HostApi,native_call_status)+sizeof(api_->native_call_status)&&api_->native_call_status;
    }
    NativeCallResult checked_call(std::string_view name,std::initializer_list<std::uint64_t> args)override{
        if(!checked_calls_available())return {};
        const auto hash=engine_hash(name);
        if(!available_hash(hash)||api_->is_blocked())return {{},NativeCallState::NotSubmitted};
        api_->native_init(hash);for(const auto arg:args)api_->native_push64(arg);
        auto* returned=api_->native_call();const auto status=api_->native_call_status();
        NativeCallResult result;
        if(status>=0&&status<=3)result.state=static_cast<NativeCallState>(status);
        else result.state=NativeCallState::Failed; // an attempted call has uncertain effects
        if(result.state==NativeCallState::Returned){
            if(returned)std::memcpy(result.values.data(),returned,sizeof(result.values));
            else result.state=NativeCallState::Failed;
        }
        return result;
    }
private:
    const HostApi* api_;
};
}
