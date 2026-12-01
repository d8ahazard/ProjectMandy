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
};
static_assert(sizeof(Entity) == 16);
static_assert(offsetof(HostApi, native_exists) == 152);
static_assert(offsetof(HostApi, script_function_call) == 160);
static_assert(offsetof(HostApi, script_object_pin) == 168);
static_assert(offsetof(HostApi, script_object_unpin) == 176);
inline constexpr std::uint32_t kBaseHostApiSize=160;
inline bool host_script_call_available(const HostApi* api) {
    return api&&api->major==1&&api->size>=offsetof(HostApi,script_function_call)+sizeof(api->script_function_call)&&api->script_function_call;
}
inline bool host_strong_pins_available(const HostApi* api) {
    return api&&api->major==1&&api->size>=offsetof(HostApi,script_object_unpin)+sizeof(api->script_object_unpin)&&api->script_object_pin&&api->script_object_unpin;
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
template<class T> T slot_value(const Slots& s) { static_assert(sizeof(T) <= sizeof(s)); T v{}; std::memcpy(&v, s.data(), sizeof(v)); return v; }
class NativePort {
public:
    virtual ~NativePort() = default;
    virtual bool available(std::string_view name) const = 0;
    virtual Slots call(std::string_view name, std::initializer_list<std::uint64_t> args) = 0;
    virtual bool available_hash(std::uint64_t) const { return false; }
    virtual Slots call_hash(std::uint64_t,std::span<const std::uint64_t>) { return {}; }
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
private:
    const HostApi* api_;
};
}
