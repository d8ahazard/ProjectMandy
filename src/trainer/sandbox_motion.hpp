// Original, actor-bound sandbox controls. Native contracts belong to the port;
// accepting a setter never substitutes for its independent state readback.
#pragma once
#include "host_abi.hpp"
#include "keyboard_bindings.hpp"
#include "power_bindings.hpp"
#include "telekinesis_limits.hpp"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <optional>
#include <mutex>
#include <string>

namespace mandy {
struct SandboxSubject {
    Entity entity{}; std::uint64_t model{}, process{};
    Vec3 position{}; bool frozen{}, collision_disabled{}, vehicle{};
};
struct SandboxView { Vec3 position{}, rotation{}; float fov{50.f}; };
struct SandboxInput { float forward{}, right{}, up{}, yaw{}, pitch{}; bool fast{}, slow{}; float distance{}; };
// Physical gameplay already owns released menu input. Other callers retain the
// presentation barrier; this never substitutes for controller eligibility.
inline std::uint64_t power_dispatch_delay(bool physical,bool foreground,bool ready,bool menu,bool settings){return physical&&foreground&&ready&&!menu&&!settings?0u:250u;}
class ReticleChainIntent {
    std::optional<SandboxSubject> actor_;std::uint64_t deadline_{};
public:
    bool pending()const{return actor_.has_value();}
    void cancel(){actor_.reset();deadline_=0;}
    bool request(const SandboxSubject& actor,std::uint64_t now,bool normal_travel){
        if(!normal_travel||!actor.entity||!actor.model||!actor.process||now>UINT64_MAX-20000)return false;
        actor_=actor;deadline_=now+20000;return true; // one latest intent, no saved ray/destination
    }
    bool poll(std::uint64_t now,const std::optional<SandboxSubject>& actor,bool allowed,bool active,bool normal,bool verified,bool resources_owned,bool released){
        if(!actor_)return false;
        if(!allowed||now>=deadline_||!actor||(actor->entity.lo!=actor_->entity.lo||actor->entity.hi!=actor_->entity.hi)||actor->model!=actor_->model||actor->process!=actor_->process||(active&&!normal)||(!active&&!verified)){cancel();return false;}
        if(active||resources_owned||!released)return false;
        cancel();return true; // consume before starting a fresh aim query
    }
};
class SandboxKeyboard {
public:
    void keyboard(std::uint32_t key,bool down){
        const auto bit=std::uint64_t(key_bit(key));if(!bit)return;
        auto before=state_.load();
        for(;;){
            const auto after=down?((before&(bit<<32))?before:before|bit):before&~(bit|(bit<<32));
            if(after==before||state_.compare_exchange_weak(before,after))return;
        }
    }
    void clear(){
        auto before=state_.load();
        for(;;){const auto after=((before>>32)|(before&0xffffffffull))<<32;if(after==before||state_.compare_exchange_weak(before,after))return;}
    }
    SandboxInput input(bool holding=false)const{const auto k=static_cast<unsigned>(state_.load());auto axis=[&](unsigned a,unsigned b){return float((k&a)!=0)-float((k&b)!=0);};return {axis(1,2),axis(4,8),axis(16,32),axis(64,128),holding?0.f:axis(256,512),(k&1024)!=0,(k&2048)!=0,0.f};}
private:
    // One atomic snapshot binds held bits to their release-required bits.
    std::atomic<std::uint64_t> state_{};
    static unsigned key_bit(std::uint32_t k){switch(k){case 'W':return 1;case 'S':return 2;case 'D':return 4;case 'A':return 8;case 'E':return 16;case 'Q':return 32;case 0x27:return 64;case 0x25:return 128;case 0x28:return 256;case 0x26:return 512;case 0x10:return 1024;case 0x11:return 2048;default:return 0;}}
};
// Pure cross-device ability-mode router. Called from keyboard, input-poll and
// script threads; no native calls, file access or Trainer state live here.
class SandboxHotkeys {
public:
    enum Command:unsigned {None,HoldRelease,Throw,PullNear,ArmToggle,Disarm,Dash,ReticleTeleport,ForceSlam,ForcePush,NativeJump,Lightning,ToggleArmed=ArmToggle};
    static constexpr std::uint32_t mode_key=0x71; // F2; F6 belongs to mouse capture.
    void set_keyboard_bindings(const KeyboardBindings& bindings){std::lock_guard lock(mutex_);keyboard_keys_=bindings;}
    // U is unbound in the supported runtime keyboard/pad maps. T reaches the
    // game's Phone path independently of this addon's keyboard callback.
    static constexpr std::uint32_t throw_key='U';
    static constexpr std::uint32_t PadA=4,PadB=8,PadX=16,PadY=32,PadLB=0x400,PadRB=0x800,PadLS=0x1000,PadRS=0x2000;
    using PadButtons=std::array<std::uint32_t,4>;
    void configure(bool enabled,bool allowed){
        std::lock_guard lock(mutex_);enabled_=enabled;allowed_=allowed;
        if(!enabled_){armed_=false;drain();}else if(!allowed_)drain();
    }
    bool armed()const{std::lock_guard lock(mutex_);return armed_;}
    void native_jump_enabled(bool enabled){std::lock_guard lock(mutex_);native_jump_enabled_=enabled;}
    void lightning_enabled(bool enabled){
        std::lock_guard lock(mutex_);lightning_enabled_=enabled;
        if(!enabled){holster_pending_.fill(false);lightning_chord_.fill(false);}
    }
    bool lightning_chord_active()const{
        std::lock_guard lock(mutex_);
        return std::any_of(lightning_chord_.begin(),lightning_chord_.end(),[](bool down){return down;});
    }
    bool set_armed(bool value){
        std::lock_guard lock(mutex_);if(value&&!enabled_)return false;
        armed_=value;quarantine_actions();pending_=None;return true;
    }
    bool keyboard(std::uint32_t key,bool down,bool allowed=true){
        std::lock_guard lock(mutex_);
        const auto bit=key_bit(key);if(!bit)return false;
        const auto before=keys_;const bool owned=(owned_keys_&bit)!=0;
        if(down)keys_|=bit;else{keys_&=~bit;blocked_keys_&=~bit;owned_keys_&=~bit;}
        if(!allowed){allowed_=false;drain();return false;}
        if(!enabled_||!allowed_)return false;
        if(!down)return owned;
        if(bit==KeyPause){if(down&&!(before&bit)&&!(blocked_keys_&bit)&&armed_){armed_=false;quarantine_actions();pending_=Disarm;owned_keys_=0;}return false;}
        if(bit==KeyMode){
            if(!(before&bit)&&!(blocked_keys_&bit)){toggle();owned_keys_|=bit;}
            return true;
        }
        // Q also belongs to the runtime's right bumper. Observe its edge
        // without claiming it, then dispatch just one command on B down.
        if(bit==KeyCover)return false;
        if(!armed_)return owned;
        owned_keys_|=bit;
        if(!(before&bit)&&!(blocked_keys_&bit)){
            if(bit==KeyGrab)queue(HoldRelease);else if(bit==KeyThrow)queue(Throw);else if(bit==KeyPull)queue(PullNear);else if(bit==KeyDash)queue(Dash);else if(bit==KeyTeleport)queue(ReticleTeleport);else if(bit==KeySlam)queue(ForceSlam);else if(bit==KeyPush)queue(ForcePush);
            else if(bit==KeyLightning)queue(Lightning);
            else if(bit==KeyBlast){
                const bool slam=(keys_&~blocked_keys_&KeyCover)&&keyboard_keys_.get(KeyboardAction::Slam)==power_binding(PowerBindingId::Slam).key;
                queue(slam?ForceSlam:ForcePush);
            }
        }
        return true;
    }
    PadButtons pads(const PadButtons& raw,bool allowed=true){std::lock_guard lock(mutex_);return pads_locked(raw,allowed);}
    std::uint32_t gamepad(std::size_t slot,std::uint32_t raw,bool allowed=true){
        if(slot>=4)return 0;std::lock_guard lock(mutex_);auto values=raw_pads_;values[slot]=raw;return pads_locked(values,allowed)[slot];
    }
    unsigned take(bool allowed=true){
        std::lock_guard lock(mutex_);if(!allowed){allowed_=false;drain();return None;}
        const auto value=pending_;pending_=None;return enabled_&&allowed_?value:None;
    }
    float distance_axis()const{
        std::lock_guard lock(mutex_);if(!enabled_||!allowed_||!armed_)return 0;
        const auto keys=keys_&~blocked_keys_;int value=int((keys&KeyFar)!=0)-int((keys&KeyNear)!=0);
        for(std::size_t i=0;i<4;++i){const auto buttons=raw_pads_[i]&~blocked_pads_[i];if(lightning_chord_[i]||power_chord(buttons,PowerBindingId::Pull)||power_chord(buttons,PowerBindingId::Teleport)||power_chord(buttons,PowerBindingId::Slam)||power_chord(buttons,PowerBindingId::Push)||power_chord(buttons,PowerBindingId::Jump))continue;value+=int((buttons&PadRB)!=0)-int((buttons&PadLB)!=0);}
        return float(std::clamp(value,-1,1));
    }
    // Physical pad buttons as last delivered, including keys the runtime maps
    // onto the pad (Space reaches here as A). Reading never claims ownership.
    bool button_held(std::uint32_t mask)const{
        std::lock_guard lock(mutex_);for(const auto buttons:raw_pads_)if(buttons&mask)return true;return false;
    }
    bool held()const{
        std::lock_guard lock(mutex_);if(owned_keys_&keys_)return true;
        for(std::size_t i=0;i<4;++i)if(owned_pads_[i]&raw_pads_[i])return true;return false;
    }
    void clear(){std::lock_guard lock(mutex_);armed_=false;drain();}
private:
    static constexpr unsigned KeyGrab=1,KeyThrow=2,KeyPull=4,KeyFar=8,KeyNear=16,KeyMode=32,KeyPause=64,KeyDash=128,KeyTeleport=256,KeySlam=512,KeyPush=1024,KeyBlast=2048,KeyCover=4096,KeyLightning=8192;
    static constexpr std::uint32_t Chord=PadLS|PadRS,Actions=PadB|PadX|PadY|PadLB|PadRB;
    static_assert(power_binding(PowerBindingId::GrabDrop).buttons==PadY&&power_binding(PowerBindingId::ThrowPush).buttons==PadX&&power_binding(PowerBindingId::Pull).buttons==(PadRB|PadY));
    static_assert(power_binding(PowerBindingId::Near).buttons==PadLB&&power_binding(PowerBindingId::Far).buttons==PadRB&&power_binding(PowerBindingId::Unequip).buttons==PadB);
    static_assert(power_binding(PowerBindingId::Lightning).buttons==(PadLB|PadB));
    bool lightning_enabled_{};
    std::array<bool,4> holster_pending_{},lightning_chord_{};
    KeyboardBindings keyboard_keys_{KeyboardBindings::defaults()};
    mutable std::mutex mutex_;
    bool enabled_{true},allowed_{true},armed_{},native_jump_enabled_{};unsigned keys_{},blocked_keys_{},owned_keys_{},pending_{};std::size_t pending_pad_{4};
    PadButtons raw_pads_{},blocked_pads_{},owned_pads_{};std::array<bool,4> chord_latched_{},dash_latched_{},teleport_latched_{},slam_latched_{},push_latched_{},jump_latched_{},pull_latched_{};
    unsigned key_bit(std::uint32_t key)const{
        const auto match=[&](KeyboardAction action,unsigned bit){return key&&keyboard_keys_.get(action)==key?bit:0u;};
        if(const auto bit=match(KeyboardAction::Grab,KeyGrab))return bit;if(const auto bit=match(KeyboardAction::Throw,KeyThrow))return bit;
        if(const auto bit=match(KeyboardAction::Pull,KeyPull))return bit;if(const auto bit=match(KeyboardAction::Dash,KeyDash))return bit;
        if(const auto bit=match(KeyboardAction::Teleport,KeyTeleport))return bit;if(const auto bit=match(KeyboardAction::Far,KeyFar))return bit;
        if(const auto bit=match(KeyboardAction::Near,KeyNear))return bit;if(const auto bit=match(KeyboardAction::Slam,KeySlam))return bit;
        if(const auto bit=match(KeyboardAction::Push,KeyPush))return bit;if(const auto bit=match(KeyboardAction::Equip,KeyMode))return bit;
        if(const auto bit=match(KeyboardAction::Lightning,KeyLightning))return bit;
        // Keep the original push key and physical B independent on key-up.
        // Any explicit B binding (including animal charge) takes precedence.
        if(key=='B'&&keyboard_keys_.get(KeyboardAction::Push)==power_binding(PowerBindingId::Push).key){
            for(const auto bound:keyboard_keys_.keys)if(bound==key)return 0;
            return KeyBlast;
        }
        if(key=='Q'){
            for(const auto bound:keyboard_keys_.keys)if(bound==key)return 0;
            return KeyCover;
        }
        if(key==0x1b)return KeyPause;return 0;
    }
    bool native_jump_chord(std::uint32_t raw)const{return native_jump_enabled_&&(raw&(Actions|PadA))==power_binding(PowerBindingId::Jump).buttons;}
    bool queue(unsigned command,std::size_t source_pad=4){if(pending_!=None)return false;pending_=command;pending_pad_=source_pad;return true;}
    bool queue_teleport(std::size_t source_pad){
        // A completed chord replaces only its own not-yet-consumed Y press.
        // Other keys/pads and unrelated operations retain their queue entry.
        if(pending_!=None&&(pending_!=HoldRelease||pending_pad_!=source_pad))return false;
        pending_=ReticleTeleport;pending_pad_=source_pad;return true;
    }
    bool queue_slam(std::size_t source_pad){
        // Upgrade only this pad's unconsumed X action. An independent queued
        // keyboard action or another pad must never become an area effect.
        if(pending_!=None&&(pending_!=Throw||pending_pad_!=source_pad))return false;
        pending_=ForceSlam;pending_pad_=source_pad;return true;
    }
    bool queue_upgrade(unsigned command,unsigned constituent,std::size_t source_pad){
        if(pending_!=None&&(pending_!=constituent||pending_pad_!=source_pad))return false;
        pending_=command;pending_pad_=source_pad;return true;
    }
    void quarantine_actions(){holster_pending_.fill(false);lightning_chord_.fill(false);blocked_keys_|=keys_&~KeyMode;for(std::size_t i=0;i<4;++i)blocked_pads_[i]|=raw_pads_[i]&Actions;}
    void toggle(){armed_=!armed_;quarantine_actions();pending_=ArmToggle;}
    void drain(){holster_pending_.fill(false);lightning_chord_.fill(false);pending_=None;blocked_keys_|=keys_;for(std::size_t i=0;i<4;++i)blocked_pads_[i]|=raw_pads_[i];}
    PadButtons pads_locked(const PadButtons& raw,bool allowed){
        const auto before=raw_pads_;raw_pads_=raw;PadButtons masks{};
        for(std::size_t i=0;i<4;++i){blocked_pads_[i]&=raw[i];owned_pads_[i]&=raw[i];if(!(raw[i]&Chord))chord_latched_[i]=false;if(!(raw[i]&(PadLB|PadRB)))dash_latched_[i]=false;if(!(raw[i]&(PadRB|PadX)))slam_latched_[i]=false;if(!(raw[i]&(PadRB|PadY)))pull_latched_[i]=false;}
        if(!allowed)allowed_=false;
        if(!enabled_||!allowed_){drain();return masks;}
        bool pause_held=false,pause_pressed=false;
        // MENU=1 opens native pause. VIEW=2 also controls the game's cinematic
        // camera: passing View through must not holster powers pre-emptively.
        // If it opens an actual map/menu, the caller's existing input-ownership
        // guard suspends actions and performs held-target cleanup normally.
        for(std::size_t i=0;i<4;++i){pause_held|=(raw[i]&1)!=0;pause_pressed|=(raw[i]&~before[i]&~blocked_pads_[i]&1)!=0;}
        if(pause_held){
            if(pause_pressed&&armed_){armed_=false;quarantine_actions();pending_=Disarm;}
            owned_pads_.fill(0);return masks; // Native pause and its menu input always pass.
        }
        const bool previously_armed=armed_;bool toggled=false;
        for(std::size_t i=0;i<4;++i){
            if((raw[i]&Chord)==Chord&&!(blocked_pads_[i]&Chord)&&!chord_latched_[i]){
                chord_latched_[i]=true;owned_pads_[i]|=Chord;if(!toggled){toggle();toggled=true;}
            }
        }
        if(previously_armed||armed_)for(std::size_t i=0;i<4;++i)owned_pads_[i]|=raw[i]&Actions;
        for(std::size_t i=0;i<4;++i){
            if((raw[i]&(PadLB|PadY))!=(PadLB|PadY))teleport_latched_[i]=false;
            if(!power_chord(raw[i],PowerBindingId::Push))push_latched_[i]=false;
            if(!power_chord(raw[i],PowerBindingId::Jump))jump_latched_[i]=false;
            if(armed_){
                const auto pressed=raw[i]&~before[i]&~blocked_pads_[i];
                // The first down edge can be B or LB. Defer solo B until its
                // release so an overlapping chord never holsters the powers.
                constexpr auto strike=power_binding(PowerBindingId::Lightning).buttons;
                if(!(raw[i]&strike))lightning_chord_[i]=false;
                if(lightning_enabled_&&(pressed&PadB))holster_pending_[i]=true;
                if(holster_pending_[i]&&(raw[i]&PadB)&&(raw[i]&PadLB)){
                    holster_pending_[i]=false;lightning_chord_[i]=true;
                    if(!(blocked_pads_[i]&strike)&&(raw[i]&Actions)==strike)queue(Lightning,i);
                }
                else if((holster_pending_[i]&&!(raw[i]&PadB))||(!lightning_enabled_&&(pressed&PadB))){
                    armed_=false;quarantine_actions();pending_=Disarm;
                }
                else if(lightning_chord_[i]&&(raw[i]&PadB)){/* consume residual B */}
                else if(power_chord(raw[i],PowerBindingId::Teleport)&&!(blocked_pads_[i]&power_binding(PowerBindingId::Teleport).buttons)&&!teleport_latched_[i]){teleport_latched_[i]=queue_teleport(i);}
                else if(power_chord(raw[i],PowerBindingId::Pull)&&!(blocked_pads_[i]&power_binding(PowerBindingId::Pull).buttons)){if(!pull_latched_[i])pull_latched_[i]=queue_upgrade(PullNear,HoldRelease,i);}
                else if(power_chord(raw[i],PowerBindingId::Slam)&&!(blocked_pads_[i]&power_binding(PowerBindingId::Slam).buttons)){if(!slam_latched_[i])slam_latched_[i]=queue_slam(i);}
                else if(power_chord(raw[i],PowerBindingId::Push)&&!(blocked_pads_[i]&power_binding(PowerBindingId::Push).buttons)){if(!push_latched_[i])push_latched_[i]=queue_upgrade(ForcePush,Throw,i);}
                else if(native_jump_chord(raw[i])&&!(blocked_pads_[i]&power_binding(PowerBindingId::Jump).buttons)){if(!jump_latched_[i])jump_latched_[i]=queue_upgrade(NativeJump,HoldRelease,i);}
                else if(pressed&PadY)queue(HoldRelease,i);else if(pressed&PadX)queue(Throw,i);
                else if(power_chord(raw[i],PowerBindingId::Dash)&&!(blocked_pads_[i]&power_binding(PowerBindingId::Dash).buttons)&&!dash_latched_[i]){dash_latched_[i]=queue(Dash,i);}
            }
            masks[i]=owned_pads_[i]&raw[i];
            if(armed_&&native_jump_chord(raw[i])&&!(blocked_pads_[i]&power_binding(PowerBindingId::Jump).buttons))masks[i]&=~PadA;
        }
        return masks;
    }
};
using SandboxInputRouter=SandboxHotkeys;
enum class SandboxSubmission {NotSubmitted,Submitted,Unknown};
enum class SandboxThrowPreparation {Ready,Pending,Refused,Unknown};
struct SandboxResult { bool ok{}; std::string message; };
inline bool sandbox_same(Entity a, Entity b){return a.lo==b.lo&&a.hi==b.hi;}
inline bool sandbox_finite(Vec3 p){return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z);}
inline bool sandbox_position(Vec3 p){return sandbox_finite(p)&&std::abs(p.x)<100000.f&&std::abs(p.y)<100000.f&&std::abs(p.z)<10000.f;}
inline float sandbox_distance(Vec3 a,Vec3 b){const auto x=a.x-b.x,y=a.y-b.y,z=a.z-b.z;return x*x+y*y+z*z;}
inline Vec3 sandbox_forward(Vec3 rot){constexpr float rad=.0174532925199433f;const auto y=rot.z*rad,p=rot.x*rad;return {-std::sin(y)*std::cos(p),std::cos(y)*std::cos(p),std::sin(p)};}
class SandboxPort {
public:
    virtual ~SandboxPort()=default;
    virtual std::string blocked(bool camera,bool target=false)const=0;
    virtual std::string cleanup_blocked(bool camera,bool target=false)const{return blocked(camera,target);}
    virtual std::optional<SandboxSubject> current()=0;
    virtual std::optional<SandboxSubject> inspect(Entity)=0;
    virtual std::optional<SandboxSubject> target()=0;
    virtual std::optional<SandboxSubject> power_target(){return target();}
    virtual bool target_pending()const{return false;}
    virtual void cancel_target(){}
    // Only drain a previously cancelled asynchronous probe. Idle adapters do no work.
    virtual void poll_target_cleanup(){}
    // This lease owns only temporary manipulation, never entity lifetime or
    // mission/network ownership. Capture/restore remains controller-owned.
    virtual bool acquire_target(const SandboxSubject&)=0;
    virtual bool target_permitted(const SandboxSubject&)=0;
    virtual void release_manipulation(const SandboxSubject&)=0;
    virtual std::string target_reason()const{return "Aim at a nearby local vehicle, object or non-player NPC";}
    virtual std::optional<SandboxView> gameplay_view()=0;
    virtual bool owner_tick()=0;
    virtual bool prepare_owner(){return true;}
    virtual std::string preparation_blocked(const SandboxSubject&)const{return {};}
    virtual void release_state(const SandboxSubject&){}
    // True only when the entity is confirmed destroyed, never for a failed read.
    virtual bool entity_gone(Entity){return false;}
    virtual bool freeze(const SandboxSubject&,bool)=0;
    virtual bool collision(const SandboxSubject&,bool)=0;
    virtual bool move(const SandboxSubject&,Vec3)=0;
    virtual bool velocity(const SandboxSubject&,Vec3)=0;
    virtual SandboxSubmission submit_velocity(const SandboxSubject& subject,Vec3 value){return velocity(subject,value)?SandboxSubmission::Submitted:SandboxSubmission::Unknown;}
    virtual void power_contact(const SandboxSubject&){}
    virtual bool dynamic_hold()const{return false;}
    virtual SandboxThrowPreparation prepare_dynamic_hold(const SandboxSubject&,std::uint64_t){return SandboxThrowPreparation::Ready;}
    virtual SandboxSubmission servo_velocity(const SandboxSubject&,Vec3){return SandboxSubmission::NotSubmitted;}
    virtual SandboxThrowPreparation prepare_throw(const SandboxSubject&,std::uint64_t){return SandboxThrowPreparation::Ready;}
    virtual bool gameplay_rendering()=0;
    virtual std::int32_t create_camera()=0;
    virtual bool camera_exists(std::int32_t)=0;
    virtual bool camera_rendering(std::int32_t)=0;
    virtual std::optional<SandboxView> camera_view(std::int32_t)=0;
    virtual bool camera_place(std::int32_t,const SandboxView&)=0;
    virtual bool camera_render(std::int32_t,bool)=0;
    virtual bool camera_destroy(std::int32_t)=0;
};

class SandboxController {
public:
    enum class Mode {Off,Noclip,FreeCamera,Telekinesis};
    explicit SandboxController(SandboxPort& port,std::uint64_t start_delay_ms=0):port_(port),start_delay_ms_(std::min<std::uint64_t>(start_delay_ms,1000)){}
    Mode mode()const{return pending_mode_!=Mode::Off?pending_mode_:mode_;}
    bool active()const{return pending_mode_!=Mode::Off||mode_!=Mode::Off||lease_.has_value()||camera_!=0;}
    bool start_pending()const{return pending_mode_!=Mode::Off;}
    bool cleanup_pending()const{return cleaning_||recovery_;}
    bool verified()const{return ready_&&!cleaning_&&!recovery_;}
    const std::string& message()const{return message_;}
    // First cleanup cause survives later readback/status changes until the next intent.
    const std::string& stop_reason()const{return stop_reason_;}
    std::string blocked(Mode mode)const{return port_.blocked(mode==Mode::FreeCamera,mode==Mode::Telekinesis);}
    float speed()const{return speed_;}
    float fov()const{return fov_;}
    float hold_distance()const{return hold_distance_;}
    bool target_waiting()const{return pending_target_;}
    std::optional<SandboxSubmission> throw_submission()const{return throw_submission_;}
    std::optional<SandboxSubject> held_subject()const{return mode_==Mode::Telekinesis?lease_:std::nullopt;}
    void hold_distance(float value){if(std::isfinite(value))hold_distance_=std::clamp(value,telekinesis_min_distance_metres,telekinesis_range_metres);}
    SandboxResult nearer(std::uint64_t now){return adjust_distance(-2.f,now);}
    SandboxResult farther(std::uint64_t now){return adjust_distance(2.f,now);}
    SandboxResult pull_near(std::uint64_t now){(void)now;if(!holding_ready())return result(false,"Grab a target and finish its preparation first");hold_distance_=2.5f;return result(true,"Pulling held target closer");}
    void speed(float value){if(std::isfinite(value))speed_=std::clamp(value,1.f,100.f);}
    void fov(float value){if(std::isfinite(value))fov_=std::clamp(value,15.f,110.f);}
    SandboxResult set_noclip(bool on,std::uint64_t now){return on?begin(Mode::Noclip,now):mode()==Mode::Noclip?stop(now):SandboxResult{true,"No-clip is already off"};}
    SandboxResult set_free_camera(bool on,std::uint64_t now){return on?begin(Mode::FreeCamera,now):mode()==Mode::FreeCamera?stop(now):SandboxResult{true,"Free camera is already off"};}
    // Scoped only around one shared-model dispatch; captured by hold_target and
    // restored even if admission refuses/throws. Never changes no-clip/camera.
    class HoldDispatchDelay {
        SandboxController& owner_;std::optional<std::uint64_t> before_;
    public:
        HoldDispatchDelay(SandboxController& owner,std::uint64_t delay):owner_(owner),before_(owner.hold_dispatch_delay_){owner_.hold_dispatch_delay_=std::min<std::uint64_t>(delay,1000);}
        ~HoldDispatchDelay(){owner_.hold_dispatch_delay_=before_;}
        HoldDispatchDelay(const HoldDispatchDelay&)=delete;
        HoldDispatchDelay& operator=(const HoldDispatchDelay&)=delete;
    };
    SandboxResult hold_target(std::uint64_t now){return begin(Mode::Telekinesis,now,hold_dispatch_delay_.value_or(start_delay_ms_));}
    SandboxResult hold_target(std::uint64_t now,std::uint64_t delay){return begin(Mode::Telekinesis,now,std::min<std::uint64_t>(delay,1000));}
    SandboxResult release_target(std::uint64_t now,float throw_speed=0){
        try{return release_target_impl(now,throw_speed);}
        catch(...){if(active()&&!cleaning_&&!recovery_)stop(now);return result(false,"Throw readback failed; restoring the captured target without a throw");}
    }
private:
    SandboxResult release_target_impl(std::uint64_t now,float throw_speed){
        if(mode()!=Mode::Telekinesis)return result(false,"No target is held");
        if(cleaning_||recovery_)return result(false,"Target cleanup is pending; no release or throw repeated");
        if(!std::isfinite(throw_speed)||throw_speed<0||throw_speed>50)return result(false,"Throw speed must be between 0 and 50 m/s");
        Vec3 direction{};
        if(throw_speed>0){
            if(!holding_ready()||!lease_)return result(false,"Wait for the target to be held before throwing");
            const auto current=port_.current(),target=port_.inspect(lease_->entity);const auto camera=port_.gameplay_view();
            if(!current||!target||!same_subject(*target,*lease_)||current->process!=lease_->process||current->model!=player_model_||!sandbox_same(current->entity,player_)||!port_.target_permitted(*lease_)||!camera||!valid_view(*camera))return result(false,"Current player, target or aiming view is unavailable; throw was not submitted");
            if(move_pending_&&sandbox_distance(target->position,wanted_)>.25f)return result(false,"Target movement is still pending; no throw submitted");
            direction=sandbox_forward(camera->rotation);
        }
        const auto stopped=stop(now);
        if(stopped.ok&&lease_){throw_speed_=throw_speed;throw_direction_=direction;}
        return stopped;
    }
public:
    SandboxResult stop(std::uint64_t now,std::string reason="Release requested"){
        if((start_pending()||active())&&!cleaning_&&!recovery_)stop_reason_=std::move(reason);
        if(start_pending()){clear();return result(true,"Sandbox start cancelled before acquiring an entity or camera");}
        if(!active())return result(true,"Sandbox controls are off");
        if(cleaning_||recovery_)return result(true,"Sandbox cleanup is pending; no request repeated");
        throw_speed_=0;throw_direction_={};
        cleaning_=true;ready_=false;recovery_=false;cleanup_sent_=camera_destroy_sent_=false;cleanup_freeze_sent_=cleanup_collision_sent_=false;
        deadline_=now+5000;next_=0;return result(true,"Restoring only trainer-owned camera and captured entity state");
    }
    SandboxResult recover(std::uint64_t now){
        if(!recovery_)return result(false,"No sandbox cleanup needs recovery");
        recovery_=false;cleaning_=true;deadline_=now+5000;next_=0;
        // A timed-out setter/destroy is not resent. Recovery observes late
        // completion; a lost profile/owner can issue its still-unsent work.
        return result(true,"Checking pending sandbox cleanup without duplicating submitted work");
    }
    void advance(std::uint64_t now,SandboxInput input={},bool menu_open=false,bool focus_lost=false){
        const bool was_cleaning=cleaning_||recovery_;
        try{advance_impl(now,input,menu_open,focus_lost);}
        catch(...){fault(now);}
        if(!was_cleaning&&(cleaning_||recovery_))stop_reason_=message_;
    }
private:
    void advance_impl(std::uint64_t now,SandboxInput input,bool menu_open,bool focus_lost){
        port_.poll_target_cleanup();
        if(menu_open&&start_pending()){stop(now,"Menu opened before acquisition");message_="Menu opened; sandbox start cancelled before acquisition";return;}
        if(menu_open&&active()&&!cleaning_&&!recovery_){stop(now,"Menu opened while holding captured state");message_="Menu opened; restoring captured sandbox state";}
        if(start_pending()){
            const auto requested=pending_mode_;
            if(focus_lost){stop(now);message_="Sandbox start cancelled after focus loss; no entity was acquired";return;}
            const auto current=port_.current();
            if(!current||!pending_actor_||!same_subject(*current,*pending_actor_)){stop(now);message_="Player changed during sandbox preparation; no entity was acquired";return;}
            const auto why=port_.blocked(requested==Mode::FreeCamera,requested==Mode::Telekinesis);
            if(!why.empty()){stop(now);message_=why;return;}
            if(now>=pending_deadline_){const bool target_wait=pending_target_;stop(now);message_=target_wait?"Aim query timed out; no target was acquired":"No valid script owner arrived within five seconds; nothing was acquired";return;}
            if(now<start_not_before_)return;
            if(pending_target_){
                if(!pending_target_result_){
                    const auto target=port_.power_target();
                    if(!target&&port_.target_pending())return;
                    if(!target){const auto expected_actor=pending_actor_;pending_mode_=Mode::Off;pending_actor_.reset();pending_target_=false;begin_ready(requested,now,{},true,expected_actor);return;}
                    pending_target_result_=*target;
                }
                if(requires_owner(requested)&&!port_.prepare_owner()){message_="Aim target found; waiting for a valid owning callback before acquisition";return;}
                const auto target=port_.inspect(pending_target_result_->entity);
                if(!target||!same_subject(*target,*pending_target_result_)){stop(now);message_="Aimed entity changed while awaiting its owner; nothing was acquired";return;}
                const auto expected_actor=pending_actor_;pending_mode_=Mode::Off;pending_actor_.reset();pending_target_=false;pending_target_result_.reset();
                begin_ready(requested,now,target,true,expected_actor);return;
            }
            if(requires_owner(requested)&&!port_.prepare_owner())return;
            const auto expected_actor=pending_actor_;
            pending_mode_=Mode::Off;pending_actor_.reset();
            begin_ready(requested,now,{},false,expected_actor);return;
        }
        if(focus_lost&&active()){
            throw_speed_=0;throw_direction_={};
            if(!cleaning_&&!recovery_){stop(now,"Focus lost");message_="Focus lost; restoring the held target and captured state";}
        }
        if(!active()||now<next_)return;
        next_=now+16;
        if(cleaning_||recovery_){cleanup(now);return;}
        const bool camera=mode_==Mode::FreeCamera,target=mode_==Mode::Telekinesis;
        const auto why=port_.blocked(camera,target);
        if(!why.empty()){stop(now);message_=why+"; owned cleanup retained";return;}
        const auto subject=lease_?port_.inspect(lease_->entity):std::nullopt;
        const auto current=port_.current();
        if(!subject||!same_subject(*subject,*lease_)||!current||
            current->process!=lease_->process||current->model!=player_model_||!sandbox_same(current->entity,player_)){
            stop(now);message_="Player/subject changed; restoring the previous owned state";return;
        }
        if(target&&!port_.target_permitted(*lease_)){
            const auto why_target=port_.target_reason();stop(now);message_="Target is no longer eligible: "+why_target+"; restoring its captured state";return;
        }
        if(now>=deadline_&&!ready_){stop(now);message_="Sandbox initialization was not confirmed; restoring captured state";return;}
        if(dynamic_hold_){advance_dynamic(now,input,*subject);return;}
        if(!subject->frozen||(!camera&&!subject->collision_disabled)){
            // Once confirmed, these are our movement prerequisites rather than
            // an invitation to acquire another tag. A game/script handoff may
            // remove them; stop before moving and restore the captured state.
            if(ready_){stop(now);message_="Held physical state changed; restoring captured state without reacquiring it";}
            return;
        }
        if(camera){
            if(!camera_){
                if(!port_.owner_tick())return;
                camera_=port_.create_camera();
                if(!camera_){stop(now);message_="Camera creation returned no owned camera";return;}
                if(!port_.camera_place(camera_,view_)||!port_.camera_render(camera_,true)){
                    stop(now);message_="Camera activation was not accepted; cleanup retained";return;
                }
                return;
            }
            if(!port_.camera_exists(camera_)){stop(now);message_="Owned camera disappeared";return;}
            if(!port_.camera_rendering(camera_)){
                if(ready_){stop(now);message_="Another camera took over; sandbox stopped";}
                return;
            }
            const auto shown=port_.camera_view(camera_);
            if(!shown||!valid_view(*shown))return;
            if(camera_pending_){
                if(sandbox_distance(shown->position,view_.position)>.25f){
                    if(now>=move_deadline_){stop(now);message_="Camera movement was not acknowledged; no duplicate placement sent";}
                    return;
                }
                camera_pending_=false;
            }
        }
        ready_=true;message_=camera?"Free camera active; opening a menu restores the player":target?"Holding target; release or throw to finish":"No-clip active; captured collision and freeze will be restored";
        const auto dt=last_?std::clamp(static_cast<float>(now-last_)/1000.f,0.f,.1f):0.f;last_=now;
        if(menu_open)return;
        if(camera){
            view_.rotation.z-=axis(input.yaw)*90.f*dt;
            view_.rotation.x=std::clamp(view_.rotation.x-axis(input.pitch)*90.f*dt,-89.f,89.f);
            view_.fov=fov_;
        }else{
            const auto view=port_.gameplay_view();if(!view||!valid_view(*view)){stop(now);return;}view_=*view;
            if(move_pending_){
                if(sandbox_distance(subject->position,wanted_)>.25f){
                    if(now>=move_deadline_){stop(now);message_="Movement was not acknowledged (squared error "+std::to_string(sandbox_distance(subject->position,wanted_))+"); no duplicate move sent";}
                    return;
                }
                move_pending_=false;
            }
        }
        const auto direction=sandbox_forward(view_.rotation);
        const float rad=view_.rotation.z*.0174532925199433f;
        Vec3 delta{direction.x*axis(input.forward)+std::cos(rad)*axis(input.right),
                   direction.y*axis(input.forward)+std::sin(rad)*axis(input.right),
                   direction.z*axis(input.forward)+axis(input.up)};
        const auto magnitude=std::sqrt(delta.x*delta.x+delta.y*delta.y+delta.z*delta.z);
        const auto scale=speed_*dt*(input.fast?3.f:input.slow?.25f:1.f)/std::max(1.f,magnitude);
        auto position=camera?view_.position:subject->position;
        if(target){
            if(axis(input.distance)!=0)hold_distance(hold_distance_+axis(input.distance)*12.f*dt);
            position={view_.position.x+direction.x*hold_distance_,view_.position.y+direction.y*hold_distance_,view_.position.z+direction.z*hold_distance_};
        }
        else{position={position.x+delta.x*scale,position.y+delta.y*scale,position.z+delta.z*scale};}
        if(!sandbox_position(position)){stop(now);message_="Sandbox movement exceeded safe world bounds";return;}
        if(camera){
            if(sandbox_distance(position,view_.position)<1e-8f&&std::abs(input.yaw)+std::abs(input.pitch)<1e-5f&&std::abs(shown_fov_-fov_)<.01f)return;
            view_.position=position;
            if(!port_.camera_place(camera_,view_)){stop(now);return;}
            camera_pending_=true;move_deadline_=now+2000;shown_fov_=fov_;
        }else if(sandbox_distance(position,subject->position)>1e-6f){
            wanted_=position;
            move_pending_=true;move_deadline_=now+2000;
            try{if(!port_.move(*lease_,position)){move_pending_=false;stop(now);return;}}
            catch(...){message_="Position request outcome unknown; awaiting readback without resubmission";return;}
        }
    }
private:
    SandboxPort& port_;Mode mode_{Mode::Off};std::optional<SandboxSubject> lease_;
    Mode pending_mode_{Mode::Off};std::optional<SandboxSubject> pending_actor_;std::optional<std::uint64_t> hold_dispatch_delay_;std::uint64_t pending_deadline_{},start_delay_ms_{},start_not_before_{};bool pending_target_{};std::optional<SandboxSubject> pending_target_result_;
    Entity player_{};std::uint64_t player_model_{};SandboxView view_{};Vec3 wanted_{};std::int32_t camera_{};
    bool contact_notified_{},dynamic_hold_{},dynamic_prepare_pending_{},ready_{},cleaning_{},recovery_{},cleanup_sent_{},cleanup_freeze_sent_{},cleanup_collision_sent_{},camera_destroy_sent_{},move_pending_{},camera_pending_{};
    float speed_{10.f},fov_{50.f},shown_fov_{50.f},throw_speed_{},hold_distance_{8.f};
    Vec3 throw_direction_{};std::uint64_t throw_prepare_deadline_{};bool throw_attempted_{};std::optional<SandboxSubmission> throw_submission_;
    std::uint64_t next_{},last_{},deadline_{},move_deadline_{};std::string message_{"Sandbox controls are off"},stop_reason_;
    static float axis(float n){return std::isfinite(n)?std::clamp(n,-1.f,1.f):0.f;}
    static bool valid_view(const SandboxView& v){return sandbox_position(v.position)&&sandbox_finite(v.rotation)&&std::isfinite(v.fov)&&v.fov>=1&&v.fov<=179;}
    static bool same_subject(const SandboxSubject& a,const SandboxSubject& b){return sandbox_same(a.entity,b.entity)&&a.model==b.model&&a.process==b.process;}
    SandboxResult result(bool ok,std::string message){message_=std::move(message);return {ok,message_};}
    bool requires_owner(Mode mode)const{return mode!=Mode::Telekinesis||!port_.dynamic_hold();}
    bool holding_ready()const{return mode_==Mode::Telekinesis&&ready_&&!start_pending()&&!cleaning_&&!recovery_;}
    SandboxResult adjust_distance(float delta,std::uint64_t now){(void)now;if(!holding_ready())return result(false,"Grab a target and finish its preparation first");hold_distance(hold_distance_+delta);return result(true,delta>0?"Moving held target farther away":"Bringing held target closer");}
    SandboxResult begin(Mode mode,std::uint64_t now,std::optional<std::uint64_t> delay={}){
        try{return begin_impl(mode,now,delay.value_or(start_delay_ms_));}
        catch(...){fault(now);return result(false,active()?"Sandbox request failed; captured cleanup retained":"Sandbox preparation failed before acquisition");}
    }
    SandboxResult begin_impl(Mode mode,std::uint64_t now,std::uint64_t start_delay){
        if(active())return result(false,"Stop the current sandbox mode and finish its cleanup first");
        stop_reason_.clear();
        const bool camera=mode==Mode::FreeCamera,target=mode==Mode::Telekinesis;
        const auto why=port_.blocked(camera,target);if(!why.empty())return result(false,why);
        const auto current=port_.current();
        if(!current||!current->entity||!current->model||!current->process)return result(false,"Current player is unavailable");
        if(start_delay){
            // An immediately ready owner or synchronous aim result must not
            // bypass the presentation/input-release barrier. No owner, ray,
            // freeze, collision or camera is acquired until advance passes it.
            pending_mode_=mode;pending_actor_=*current;start_not_before_=now+start_delay;
            pending_deadline_=start_not_before_+5000;next_=0;
            return result(true,"Sandbox start queued until the menu/input release barrier");
        }
        if(requires_owner(mode)&&!port_.prepare_owner()){
            pending_mode_=mode;pending_actor_=*current;pending_deadline_=now+5000;next_=0;
            return result(true,"Waiting for a valid script owner; no target, freeze or camera has been acquired");
        }
        return begin_ready(mode,now,{},false,current);
    }
    SandboxResult begin_ready(Mode mode,std::uint64_t now,std::optional<SandboxSubject> prepared_target={},bool target_prepared=false,std::optional<SandboxSubject> expected_actor={}){
        const bool camera=mode==Mode::FreeCamera,target=mode==Mode::Telekinesis;
        const auto current=port_.current(),subject=target?(target_prepared?prepared_target:port_.power_target()):current;
        const auto view=port_.gameplay_view();
        if(expected_actor&&(!current||!same_subject(*current,*expected_actor))){port_.cancel_target();return result(false,"Player changed as the aim result completed; no target acquired");}
        if(target&&!subject){
            if(!target_prepared&&port_.target_pending()&&current){pending_mode_=mode;pending_actor_=*current;pending_target_=true;pending_target_result_.reset();pending_deadline_=now+2000;return result(true,"Finding the aimed target; no physical state has been changed");}
            port_.cancel_target();return result(false,port_.target_reason());
        }
        if(!current||!subject||!subject->entity||!subject->model||!subject->process||
            current->process!=subject->process||!sandbox_position(subject->position)||!view||!valid_view(*view))return result(false,"Current subject/view is not qualified");
        const auto acquired_distance=target?std::sqrt(sandbox_distance(subject->position,view->position)):0.f;
        if(target&&(!std::isfinite(acquired_distance)||acquired_distance<.1f||acquired_distance>telekinesis_range_metres))return result(false,"Aimed target is outside supported world coordinates");
        if(camera&&!port_.gameplay_rendering())return result(false,"Exit the cutscene or other scripted camera before enabling free camera");
        if(const auto preparation=port_.preparation_blocked(*subject);!preparation.empty())return result(false,preparation);
        const auto latest=port_.current();
        if(!latest||!same_subject(*latest,*current)){port_.cancel_target();return result(false,"Player changed before sandbox acquisition; no physical state changed");}
        if(target&&!port_.acquire_target(*subject))return result(false,port_.target_reason());
        player_=current->entity;player_model_=current->model;lease_=*subject;mode_=mode;view_=*view;fov_=std::clamp(view->fov,15.f,110.f);
        // Every acquisition starts at this target's CURRENT measured distance.
        // Previous pull/distance/death/drop state must not move a new target.
        if(target)hold_distance_=acquired_distance;
        ready_=cleaning_=recovery_=cleanup_sent_=camera_destroy_sent_=move_pending_=camera_pending_=false;
        camera_=0;throw_speed_=0;throw_direction_={};throw_prepare_deadline_=0;throw_attempted_=false;throw_submission_.reset();last_=now;next_=0;deadline_=now+5000;
        dynamic_hold_=target&&port_.dynamic_hold();
        if(dynamic_hold_){dynamic_prepare_pending_=true;deadline_=now+2000;return result(true,"Preparing target attachment and existing physics; no coordinate move requested");}
        // Capture before mutation, never assume default enabled collision or
        // unfrozen state. A pre-existing freeze is preserved on every exit.
        if(!port_.freeze(*lease_,true)||(!camera&&!port_.collision(*lease_,false))){stop(now);return result(false,"Sandbox preparation refused; captured cleanup retained");}
        return result(true,"Preparing sandbox mode; waiting for physical state readback");
    }
    void cleanup(std::uint64_t now){
        next_=now+100;
        if(!lease_){clear();return;}
        const bool camera=mode_==Mode::FreeCamera,target=mode_==Mode::Telekinesis;
        if(dynamic_hold_){cleanup_dynamic(now);return;}
        if(!port_.cleanup_blocked(camera,target).empty()){expired(now);return;}
        if(target&&throw_speed_>0){
            const auto player=port_.current();
            if(!player||player->process!=lease_->process||player->model!=player_model_||!sandbox_same(player->entity,player_)||!port_.target_permitted(*lease_)){throw_speed_=0;throw_direction_={};throw_submission_=SandboxSubmission::NotSubmitted;}
        }
        if(camera_){
            if(port_.camera_exists(camera_)){
                if(!port_.owner_tick()){expired(now);return;}
                if(!camera_destroy_sent_){
                    // Render off only while our own camera is the renderer;
                    // never tear down a cutscene camera which replaced it.
                    if(port_.camera_rendering(camera_))port_.camera_render(camera_,false);
                    camera_destroy_sent_=port_.camera_destroy(camera_);
                }
                if(port_.camera_exists(camera_)){expired(now);return;}
            }
            camera_=0;
        }
        const auto subject=port_.inspect(lease_->entity);
        if(!subject&&port_.entity_gone(lease_->entity)){clear();message_="Held target no longer exists; nothing left to restore";return;}
        if(!subject){expired(now);message_="Owned entity readback is unavailable; cleanup ownership retained";return;}
        // A reused handle names another entity: release it untouched.
        if(!same_subject(*subject,*lease_)){clear();message_="Held target was replaced by another entity; released without changing it";return;}
        if(!cleanup_sent_){
            if(camera)cleanup_collision_sent_=true;
            else if(!cleanup_collision_sent_)cleanup_collision_sent_=port_.collision(*lease_,!lease_->collision_disabled);
            if(!cleanup_freeze_sent_)cleanup_freeze_sent_=port_.freeze(*lease_,lease_->frozen);
            cleanup_sent_=cleanup_collision_sent_&&cleanup_freeze_sent_;
        }
        const auto check=port_.inspect(lease_->entity);
        if(!check||!same_subject(*check,*lease_)||check->frozen!=lease_->frozen||(!camera&&check->collision_disabled!=lease_->collision_disabled)){expired(now);return;}
        finish_lease(now,target);
    }
    void finish_lease(std::uint64_t now,bool target){
        if(target&&throw_speed_>0&&!throw_attempted_){
            if(!throw_prepare_deadline_)throw_prepare_deadline_=now+1200;
            if(now>=throw_prepare_deadline_){throw_speed_=0;throw_submission_=SandboxSubmission::NotSubmitted;}
            else{
                const auto preparation=port_.prepare_throw(*lease_,now);
                if(preparation==SandboxThrowPreparation::Pending){message_="Target restored; waiting briefly for NPC physics before one throw";return;}
                if(preparation!=SandboxThrowPreparation::Ready){throw_speed_=0;throw_submission_=SandboxSubmission::NotSubmitted;}
            }
        }
        if(target&&throw_speed_>0){
            if(!throw_attempted_){
                throw_attempted_=true;
                throw_submission_=SandboxSubmission::Unknown;
                try{throw_submission_=port_.submit_velocity(*lease_,{throw_direction_.x*throw_speed_,throw_direction_.y*throw_speed_,throw_direction_.z*throw_speed_});}
                catch(...){/* Entry may have submitted; preserve Unknown and never resend. */}
                if(throw_submission_==SandboxSubmission::Submitted)try{port_.power_contact(*lease_);}catch(...){/* A contact failure cannot replay a successful throw. */}
            }
            throw_speed_=0;
        }
        if(target&&throw_submission_){
            switch(*throw_submission_){
            case SandboxSubmission::NotSubmitted:message_=dynamic_hold_?"Dynamic hold ended; throw was not submitted":"Target state restored; throw was not submitted";break;
            case SandboxSubmission::Submitted:message_=dynamic_hold_?"Dynamic hold ended; one impulse requested (physical effect unverified)":"Target restored; one impulse requested (physical effect unverified)";break;
            case SandboxSubmission::Unknown:message_=dynamic_hold_?"Dynamic hold ended; throw outcome unknown and will not be resent":"Target state restored; throw outcome is unknown and will not be resent";break;
            }
        }else message_=dynamic_hold_?"Dynamic hold stopped; target manipulation lease released":"Sandbox stopped; captured entity state restored";
        // Physical state is independently confirmed above. An uncertain one-shot
        // velocity remains recorded, not mistaken for an unreleased freeze lease.
        clear();
    }
    void advance_dynamic(std::uint64_t now,SandboxInput input,const SandboxSubject& subject){
        if(subject.frozen||(subject.collision_disabled&&!dynamic_prepare_pending_)){stop(now,"Dynamic target became frozen or collision-disabled");message_="Dynamic target physical state changed; no replacement state was imposed";return;}
        if(subject.collision_disabled){
            const auto blocked=port_.preparation_blocked(subject);
            if(!blocked.empty()){stop(now,"Existing-body activation is not qualified");message_=blocked;return;}
        }
        const auto preparation=port_.prepare_dynamic_hold(*lease_,now);
        if(preparation==SandboxThrowPreparation::Pending){
            if(!dynamic_prepare_pending_){dynamic_prepare_pending_=true;deadline_=now+2000;}
            ready_=false;message_="Waiting for observed dynamic target physics; no coordinate move or freeze requested";return;
        }
        if(preparation!=SandboxThrowPreparation::Ready){stop(now,"Dynamic target preparation refused or uncertain");message_="Dynamic target preparation did not complete; no repeated task or servo request";return;}
        // Preparation can intentionally activate an existing local prop body.
        // Require a new identity/state observation before the first servo; the
        // pre-preparation snapshot cannot establish completed activation.
        const auto prepared=port_.inspect(lease_->entity);
        if(!prepared||!same_subject(*prepared,*lease_)||prepared->frozen||prepared->collision_disabled){stop(now,"Dynamic target readiness readback failed");return;}
        dynamic_prepare_pending_=false;ready_=true;
        const auto camera=port_.gameplay_view();if(!camera||!valid_view(*camera)){stop(now,"Displayed camera unavailable during dynamic hold");return;}
        const float dt=last_?std::clamp(float(now-last_)/1000.f,0.f,.1f):0.f;last_=now;
        if(axis(input.distance)!=0)hold_distance(hold_distance_+axis(input.distance)*12.f*dt);
        const auto direction=sandbox_forward(camera->rotation);
        const Vec3 desired{camera->position.x+direction.x*hold_distance_,camera->position.y+direction.y*hold_distance_,camera->position.z+direction.z*hold_distance_};
        if(!sandbox_position(desired)){stop(now,"Dynamic hold destination exceeded world bounds");return;}
        Vec3 velocity{(desired.x-prepared->position.x)*8.f,(desired.y-prepared->position.y)*8.f,(desired.z-prepared->position.z)*8.f};
        const auto speed=std::sqrt(velocity.x*velocity.x+velocity.y*velocity.y+velocity.z*velocity.z);
        if(speed>30.f){const auto scale=30.f/speed;velocity={velocity.x*scale,velocity.y*scale,velocity.z*scale};}
        // This is a fresh feedback-control update, not retrying a one-shot
        // position/throw request. Every tick uses the observed current position.
        const auto submitted=port_.servo_velocity(*lease_,velocity);
        if(submitted!=SandboxSubmission::Submitted){stop(now,submitted==SandboxSubmission::Unknown?"Dynamic servo outcome uncertain":"Dynamic servo refused before submission");message_="Dynamic hold stopped after a refused or uncertain servo; no automatic retry";return;}
        if(!contact_notified_){contact_notified_=true;try{port_.power_contact(*lease_);}catch(...){/* Optional contact never repeats or invalidates a successful servo. */}}
        message_="Dynamic target held; drop or throw to finish";
    }
    void cleanup_dynamic(std::uint64_t now){
        if(throw_speed_>0){
            try{
                const auto actor=port_.current(),subject=port_.inspect(lease_->entity);
                if(!actor||!subject||!same_subject(*subject,*lease_)||actor->process!=lease_->process||actor->model!=player_model_||!sandbox_same(actor->entity,player_)||subject->frozen||subject->collision_disabled||!port_.target_permitted(*lease_)){throw_speed_=0;throw_submission_=SandboxSubmission::NotSubmitted;}
            }catch(...){throw_speed_=0;throw_submission_=SandboxSubmission::NotSubmitted;}
        }
        // No freeze, collision, gravity or invincibility state was acquired.
        // Stopping the servo and relinquishing this identity lease is cleanup.
        finish_lease(now,true);
    }
    void expired(std::uint64_t now){if(now>=deadline_){recovery_=true;cleaning_=false;message_="Sandbox cleanup awaits qualification/readback; no submitted operation repeated";}}
    void fault(std::uint64_t now){
        if(start_pending()){clear();message_="Sandbox observation failed; pending start cancelled without acquisition";return;}
        if(dynamic_hold_&&active()){
            stop_reason_="Dynamic hold native/readback failed";throw_speed_=0;clear();message_="Dynamic hold stopped after an uncertain observation; no servo retry";return;
        }
        if(active()){
            if(!cleaning_&&!recovery_)stop(now);else expired(now);
            message_="Sandbox native/readback failed; captured cleanup ownership retained";
        }else message_="Sandbox observation failed before acquiring state";
    }
    void clear(){if(mode_==Mode::Telekinesis||pending_mode_==Mode::Telekinesis)port_.cancel_target();pending_target_=false;pending_target_result_.reset();start_not_before_=0;if(lease_&&!dynamic_hold_)port_.release_state(*lease_);if(mode_==Mode::Telekinesis&&lease_)port_.release_manipulation(*lease_);mode_=pending_mode_=Mode::Off;pending_actor_.reset();lease_.reset();camera_=0;contact_notified_=false;dynamic_hold_=dynamic_prepare_pending_=false;ready_=cleaning_=recovery_=false;}
};
}
