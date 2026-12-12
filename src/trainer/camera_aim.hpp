// SPDX-License-Identifier: GPL-3.0-or-later
// Original explicit diagnostic aim. A camera request is never a teleport.
#pragma once
#include "host_abi.hpp"
#include "telekinesis_limits.hpp"
#include <algorithm>
#include <cmath>
#include <functional>
#include <stdexcept>
#include <string>
namespace mandy {
struct CameraAimQualification {std::uint64_t process_token{};bool verified{},host_ready{};};
struct CameraAimResult {
    bool ok{},pending{},submitted{},verified{};std::string message;Vec3 target{};
    float alignment_dot{};unsigned agreeing_samples{};
    bool observed_before{},observed_after{},gameplay_before{},gameplay_after{},idle_before{},idle_after{};
    Vec3 origin_before{},origin_after{},rotation_before{},rotation_after{};
    float relative_yaw_before{},relative_yaw_after{},relative_pitch_before{},relative_pitch_after{};
    float wanted_yaw{},wanted_pitch{},requested_yaw{},requested_pitch{};
    NativeCallState call_status{NativeCallState::Unavailable};
};
class CameraAimController {
public:
    using Profile=std::function<CameraAimQualification()>;
    CameraAimController(NativePort& native,Profile profile):native_(native),profile_(std::move(profile)){}
    bool active()const{return result_.pending;}
    const CameraAimResult& result()const{return result_;}
    bool begin(Vec3 target,std::uint64_t now){
        if(active())return false;
        result_={};result_.target=target;unknown_=false;mismatches_=0;
        if(!point(target))return refuse("Camera aim target must be a finite point inside the supported world");
        if(const auto why=blocked();!why.empty())return refuse(why);
        try{
            anchor_=observe();
            record(anchor_,false);
            if(!anchor_.gameplay||anchor_.idle)return refuse("Rendered camera is not the active non-idle gameplay camera; no aim request submitted");
            const Vec3 delta{target.x-anchor_.origin.x,target.y-anchor_.origin.y,target.z-anchor_.origin.z};
            const auto distance=std::sqrt(length2(delta));
            if(!std::isfinite(distance)||distance<20.f)return refuse("Diagnostic camera aim requires a target at least 20 metres away");
            const float wanted_yaw=std::atan2(-delta.x,delta.y),wanted_pitch=std::atan2(delta.z,std::hypot(delta.x,delta.y));
            const float relative_yaw=wrap(anchor_.relative_yaw+wrap(wanted_yaw-anchor_.rotation.z));
            const float relative_pitch=anchor_.relative_pitch+wanted_pitch-anchor_.rotation.x;
            result_.wanted_yaw=wanted_yaw;result_.wanted_pitch=wanted_pitch;result_.requested_yaw=relative_yaw;result_.requested_pitch=relative_pitch;
            if(!std::isfinite(relative_pitch)||std::abs(relative_pitch)>1.55f)return refuse("Target exceeds the conservative gameplay-camera pitch range; nothing changed");
            const auto fresh=observe();
            if(!same(fresh,anchor_)||!fresh.gameplay||fresh.idle||length2(sub(fresh.position,anchor_.position))>.0625f||length2(sub(fresh.origin,anchor_.origin))>.25f||length2(sub(fresh.rotation,anchor_.rotation))>.0001f||std::abs(fresh.relative_yaw-anchor_.relative_yaw)>.001f||std::abs(fresh.relative_pitch-anchor_.relative_pitch)>.001f)
                return refuse("Player or camera moved during aim preparation; nothing submitted");
            deadline_=now+3000;next_=now;result_.pending=result_.submitted=true;
            const auto reply=native_.checked_call("_CUT_GAMEPLAY_CAM_TO_RELATIVE_HEADING_AND_PITCH",{fslot(relative_yaw),fslot(relative_pitch)});
            result_.call_status=reply.state;
            if(reply.state==NativeCallState::NotSubmitted||reply.state==NativeCallState::Unavailable){result_.pending=result_.submitted=false;return refuse("Camera aim was not submitted");}
            unknown_=reply.state!=NativeCallState::Returned;result_.ok=!unknown_;
            result_.message=unknown_?"Camera request outcome is pending; no automatic retry":"One camera aim requested; waiting for actual rendered alignment";
            return true;
        }catch(...){
            if(result_.submitted){unknown_=true;result_.pending=true;result_.message="Camera request outcome is pending; no automatic retry";return true;}
            return refuse("Camera observation failed; no aim request submitted");
        }
    }
    void advance(std::uint64_t now,bool allowed=true){
        if(!active()||!allowed||now<next_)return;next_=now+100;
        if(!blocked().empty()){result_.agreeing_samples=mismatches_=0;result_.message="Waiting for qualified camera observation; no new request";return;}
        try{
            const auto actual=observe();
            record(actual,true);
            if(!same(actual,anchor_)){result_.pending=result_.ok=false;result_.message="Player, model or process changed; camera observation abandoned without retargeting";return;}
            if(length2(sub(actual.position,anchor_.position))>.0625f){result_.pending=result_.ok=false;result_.message="Player moved during camera aim; no teleport authorized";return;}
            result_.alignment_dot=alignment(actual,result_.target);
            if(actual.gameplay&&!actual.idle&&result_.alignment_dot>=aligned_dot){mismatches_=0;if(++result_.agreeing_samples>=3){result_.pending=false;result_.ok=result_.verified=true;result_.message="Actual rendered camera aligns with the target; no gameplay movement performed";}}
            else{result_.agreeing_samples=0;++mismatches_;}
            if(active()&&now>=deadline_){
                result_.ok=false;
                if(!unknown_&&mismatches_>=3){result_.pending=false;result_.message="Rendered camera did not align within three seconds; no request repeated or teleport authorized";}
                else result_.message="Camera outcome remains pending; read-only alignment checks continue without resubmission";
            }
        }catch(...){result_.agreeing_samples=mismatches_=0;result_.message="Camera readback unavailable; submitted request remains pending";}
    }
    bool ready_for_reticle(){
        if(!result_.verified||!blocked().empty())return false;
        try{
            const auto actual=observe();
            record(actual,true);
            if(actual.gameplay&&!actual.idle&&same(actual,anchor_)&&length2(sub(actual.position,anchor_.position))<=.0625f&&alignment(actual,result_.target)>=aligned_dot)return true;
        }catch(...){}
        result_.ok=result_.verified=false;result_.message="Rendered aim or player changed; the previous aim proof no longer authorizes a reticle test";return false;
    }
    void cancel(){if(active()){unknown_=true;result_.ok=false;result_.message="Camera request cancelled; only read-only reconciliation remains, with no retry";}}
private:
    struct Snapshot {Entity actor{};std::uint64_t model{},process{};Vec3 position{},origin{},rotation{};float relative_yaw{},relative_pitch{};bool gameplay{},idle{};};
    NativePort& native_;Profile profile_;Snapshot anchor_{};CameraAimResult result_{};
    std::uint64_t deadline_{},next_{};unsigned mismatches_{};bool unknown_{};
    static constexpr float pi=3.14159265358979323846f,aligned_dot=.999961923f;
    CameraAimQualification qualification()const{return profile_?profile_():CameraAimQualification{};}
    std::string blocked()const{
        const auto q=qualification();if(!q.process_token||!q.verified||!q.host_ready||!native_.checked_calls_available())return "Diagnostic camera aim requires current-process camera and checked-call qualification";
        for(const auto* name:{"PLAYER_PED_ID","DOES_ENTITY_EXIST","GET_ENTITY_MODEL","GET_ENTITY_COORDS","GET_FINAL_RENDERED_CAM_COORD","GET_FINAL_RENDERED_CAM_ROT","GET_GAMEPLAY_CAM_RELATIVE_HEADING","GET_GAMEPLAY_CAM_RELATIVE_PITCH","IS_GAMEPLAY_CAM_RENDERING","IS_CINEMATIC_IDLE_CAM_RENDERING","_CUT_GAMEPLAY_CAM_TO_RELATIVE_HEADING_AND_PITCH"})if(!native_.available(name))return "A qualified camera aim binding is unavailable";
        return {};
    }
    Slots read(const char* name,std::initializer_list<std::uint64_t> args){const auto reply=native_.checked_call(name,args);if(reply.state!=NativeCallState::Returned)throw std::runtime_error("Unconfirmed camera observation");return reply.values;}
    Snapshot observe(){
        if(!blocked().empty())throw std::runtime_error("Camera qualification unavailable");Snapshot s;s.process=qualification().process_token;
        s.actor=slot_value<Entity>(read("PLAYER_PED_ID",{}));if(!s.actor||!(read("DOES_ENTITY_EXIST",{s.actor.lo,s.actor.hi})[0]&255))throw std::runtime_error("No current player");
        s.model=read("GET_ENTITY_MODEL",{s.actor.lo,s.actor.hi})[0];s.position=slot_value<Vec3>(read("GET_ENTITY_COORDS",{s.actor.lo,s.actor.hi,1}));
        s.origin=slot_value<Vec3>(read("GET_FINAL_RENDERED_CAM_COORD",{}));s.rotation=slot_value<Vec3>(read("GET_FINAL_RENDERED_CAM_ROT",{2}));
        s.relative_yaw=float_value(read("GET_GAMEPLAY_CAM_RELATIVE_HEADING",{})[0]);s.relative_pitch=float_value(read("GET_GAMEPLAY_CAM_RELATIVE_PITCH",{})[0]);
        s.gameplay=(read("IS_GAMEPLAY_CAM_RENDERING",{})[0]&255)!=0;s.idle=(read("IS_CINEMATIC_IDLE_CAM_RENDERING",{})[0]&255)!=0;
        const auto after=slot_value<Entity>(read("PLAYER_PED_ID",{}));
        if(after.lo!=s.actor.lo||after.hi!=s.actor.hi||qualification().process_token!=s.process||read("GET_ENTITY_MODEL",{s.actor.lo,s.actor.hi})[0]!=s.model||!s.model||!point(s.position)||!point(s.origin)||!finite(s.rotation)||std::abs(s.rotation.x)>pi/2+.01f||!std::isfinite(s.relative_yaw)||!std::isfinite(s.relative_pitch)||std::abs(s.relative_yaw)>pi+.01f||std::abs(s.relative_pitch)>pi+.01f)throw std::runtime_error("Camera/player observation changed or is invalid");
        return s;
    }
    static bool same(const Snapshot&a,const Snapshot&b){return a.process==b.process&&a.model==b.model&&a.actor.lo==b.actor.lo&&a.actor.hi==b.actor.hi;}
    void record(const Snapshot& s,bool after){if(after){result_.observed_after=true;result_.origin_after=s.origin;result_.rotation_after=s.rotation;result_.relative_yaw_after=s.relative_yaw;result_.relative_pitch_after=s.relative_pitch;result_.gameplay_after=s.gameplay;result_.idle_after=s.idle;}else{result_.observed_before=true;result_.origin_before=s.origin;result_.rotation_before=s.rotation;result_.relative_yaw_before=s.relative_yaw;result_.relative_pitch_before=s.relative_pitch;result_.gameplay_before=s.gameplay;result_.idle_before=s.idle;}}
    static bool finite(Vec3 p){return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z);}
    static bool point(Vec3 p){return finite(p)&&std::abs(p.x)<telekinesis_world_xy&&std::abs(p.y)<telekinesis_world_xy&&std::abs(p.z)<telekinesis_world_z;}
    static Vec3 sub(Vec3 a,Vec3 b){return {a.x-b.x,a.y-b.y,a.z-b.z};}
    static float length2(Vec3 p){return p.x*p.x+p.y*p.y+p.z*p.z;}
    static float wrap(float value){return std::remainder(value,2*pi);}
    static float alignment(const Snapshot& s,Vec3 target){const auto d=sub(target,s.origin);const auto length=std::sqrt(length2(d));if(!std::isfinite(length)||length<.1f)return -1.f;const float pitch=std::cos(s.rotation.x);return std::clamp((-std::sin(s.rotation.z)*pitch*d.x+std::cos(s.rotation.z)*pitch*d.y+std::sin(s.rotation.x)*d.z)/length,-1.f,1.f);}
    bool refuse(std::string message){result_.ok=false;result_.message=std::move(message);return false;}
};
// Diagnostic-only ordinary locomotion input. This never authorizes aiming,
// teleporting or repeating an uncertain input. The caller owns one gameplay
// tick and keeps other motion owners excluded until the neutral readback.
struct CameraWakeQualification {std::uint64_t process_token{};bool verified{},host_ready{};};
struct CameraWakeResult {
    bool pending{},submitted{},release_attempted{},cleanup_verified{},input_observed{},exit_verified{},unknown{};
    NativeCallState pulse_status{NativeCallState::Unavailable},release_status{NativeCallState::Unavailable};
    bool gameplay_before{},gameplay_after{},idle_before{},idle_after{};float control_before{},control_after{};
    unsigned agreeing_samples{};Vec3 position_before{},position_after{};std::string message;
};
class CameraWakeController {
public:
    using Profile=std::function<CameraWakeQualification()>;
    CameraWakeController(NativePort& native,Profile profile):native_(native),profile_(std::move(profile)){}
    const CameraWakeResult& result()const{return result_;}
    bool active()const{return result_.pending;}
    bool begin(std::uint64_t now,bool diagnostics_enabled,bool allowed){
        if(active()||(result_.submitted&&result_.unknown&&!result_.cleanup_verified))return false;
        result_={};
        if(!diagnostics_enabled||!allowed||!qualified()||now>UINT64_MAX-1000){result_.message="Camera wake requires explicit diagnostics, a closed menu and an idle qualified motion owner";return false;}
        try{
            anchor_=observe();result_.gameplay_before=anchor_.gameplay;result_.idle_before=anchor_.idle;result_.control_before=anchor_.control;result_.position_before=anchor_.position;
            if(anchor_.gameplay&&!anchor_.idle){result_.message="Gameplay camera is already active without idle cinematic; no input submitted";return false;}
            if(std::abs(anchor_.control)>.001f){result_.message="Locomotion input is already active; no diagnostic input submitted";return false;}
            const auto fresh=observe();if(!same(anchor_,fresh)){result_.message="Player identity changed before camera wake";return false;}
            deadline_=now+1000;result_.pending=result_.submitted=true;
            NativeCallResult pulse;try{pulse=native_.checked_call("SET_CONTROL_VALUE_NEXT_FRAME",{0,move_action,fslot(.15f)});}catch(...){pulse.state=NativeCallState::Failed;}
            result_.pulse_status=pulse.state;
            if(pulse.state==NativeCallState::NotSubmitted||pulse.state==NativeCallState::Unavailable){result_.pending=result_.submitted=false;result_.message="Camera wake input was not submitted; no retry";return false;}
            result_.unknown=pulse.state!=NativeCallState::Returned;
            // Its BOOL means context present, NOT that an active action accepted
            // the override. Readback, not returned slots, establishes effect.
            result_.message="One small locomotion-axis pulse requested; neutral release is due on the next owning tick";return true;
        }catch(...){result_.message="Camera wake observation unavailable; no input submitted";return false;}
    }
    void advance(std::uint64_t now,bool owner_tick,bool allowed){
        if(!active())return;
        if(!owner_tick){expire_unknown(now,"Camera wake owning tick unavailable; no input replay");return;}
        if(!qualified()){expire_unknown(now,"Camera wake qualification unavailable; no unqualified input or replay");return;}
        try{
            const auto identity=observe(false);
            if(!same(anchor_,identity)){result_.pending=false;result_.unknown=true;result_.message="Camera wake actor/model/process changed; no input redirected to the replacement";return;}
            Snapshot actual;bool readback=false;
            try{actual=observe();readback=true;result_.control_after=actual.control;result_.gameplay_after=actual.gameplay;result_.idle_after=actual.idle;result_.position_after=actual.position;
                if(std::abs(actual.control)>.001f)result_.input_observed=true;}catch(...){}
            if(!result_.release_attempted){
                // Mark before crossing the boundary. Even uncertain release is
                // never repeated; this override is scoped to one frame.
                result_.release_attempted=true;NativeCallResult release;
                try{release=native_.checked_call("SET_CONTROL_VALUE_NEXT_FRAME",{0,move_action,fslot(0.f)});}catch(...){release.state=NativeCallState::Failed;}
                result_.release_status=release.state;result_.unknown=result_.unknown||release.state!=NativeCallState::Returned;
                result_.message="Camera wake neutral requested once; observing actual input and camera state";return;
            }
            if(!readback){result_.agreeing_samples=0;result_.unknown=true;result_.message="Camera wake readback unavailable; no input replay";if(now>=deadline_)result_.pending=false;return;}
            result_.cleanup_verified=std::abs(actual.control)<=.001f;
            if(allowed&&actual.gameplay&&!actual.idle&&result_.cleanup_verified){
                if(++result_.agreeing_samples>=3){result_.exit_verified=!result_.gameplay_before||result_.idle_before;result_.pending=false;result_.unknown=false;result_.message="Gameplay camera and neutral input confirmed in three reads; aim/reticle proof remains separate";return;}
            }else result_.agreeing_samples=0;
            if(now>=deadline_){result_.pending=false;result_.message=result_.cleanup_verified?"Camera wake pulse ended with neutral input; cinematic exit was not verified, no replay":"Camera wake outcome unconfirmed; frame-scoped input was not replayed";}
        }catch(...){
            expire_unknown(now,"Camera wake identity readback unavailable; no positive input or release replay");
        }
    }
    inline static constexpr std::uint32_t move_action=0xFDA83190u;
private:
    struct Snapshot {Entity actor{};std::uint64_t model{},process{};Vec3 position{};float control{};bool gameplay{},idle{};};
    NativePort& native_;Profile profile_;CameraWakeResult result_{};Snapshot anchor_{};std::uint64_t deadline_{};
    void expire_unknown(std::uint64_t now,const char* message){
        result_.agreeing_samples=0;result_.message=message;
        if(now>=deadline_){result_.pending=false;result_.unknown=true;result_.cleanup_verified=false;}
    }
    bool qualified()const{
        const auto q=profile_?profile_():CameraWakeQualification{};
        if(!q.process_token||!q.verified||!q.host_ready||!native_.checked_calls_available())return false;
        for(const auto* n:{"PLAYER_PED_ID","DOES_ENTITY_EXIST","GET_ENTITY_MODEL","GET_ENTITY_COORDS","GET_CONTROL_NORMAL","IS_GAMEPLAY_CAM_RENDERING","IS_CINEMATIC_IDLE_CAM_RENDERING","SET_CONTROL_VALUE_NEXT_FRAME"})if(!native_.available(n))return false;
        return true;
    }
    Slots read(const char* n,std::initializer_list<std::uint64_t> args){const auto r=native_.checked_call(n,args);if(r.state!=NativeCallState::Returned)throw std::runtime_error("Unconfirmed camera wake observation");return r.values;}
    Snapshot observe(bool include_observations=true){
        if(!qualified())throw std::runtime_error("Camera wake qualification unavailable");
        Snapshot s;s.process=profile_().process_token;s.actor=slot_value<Entity>(read("PLAYER_PED_ID",{}));
        if(!s.actor||!(read("DOES_ENTITY_EXIST",{s.actor.lo,s.actor.hi})[0]&255))throw std::runtime_error("Camera wake player absent");
        s.model=read("GET_ENTITY_MODEL",{s.actor.lo,s.actor.hi})[0];
        if(include_observations){s.position=slot_value<Vec3>(read("GET_ENTITY_COORDS",{s.actor.lo,s.actor.hi,1}));
            s.control=float_value(read("GET_CONTROL_NORMAL",{0,move_action})[0]);s.gameplay=(read("IS_GAMEPLAY_CAM_RENDERING",{})[0]&255)!=0;s.idle=(read("IS_CINEMATIC_IDLE_CAM_RENDERING",{})[0]&255)!=0;}
        const auto again=slot_value<Entity>(read("PLAYER_PED_ID",{}));
        if(!s.model||again.lo!=s.actor.lo||again.hi!=s.actor.hi||profile_().process_token!=s.process||read("GET_ENTITY_MODEL",{s.actor.lo,s.actor.hi})[0]!=s.model||!std::isfinite(s.control)||std::abs(s.control)>1.001f||!std::isfinite(s.position.x)||!std::isfinite(s.position.y)||!std::isfinite(s.position.z))throw std::runtime_error("Camera wake identity or input observation invalid");
        return s;
    }
    static bool same(const Snapshot&a,const Snapshot&b){return a.process==b.process&&a.model==b.model&&a.actor.lo==b.actor.lo&&a.actor.hi==b.actor.hi;}
};

}
