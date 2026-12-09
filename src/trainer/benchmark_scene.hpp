// Process-local benchmark pose/readback; no guessed gameplay-camera setters.
#pragma once
#include "navigation.hpp"
#include "json.hpp"
#include <cmath>
#include <charconv>
#include <stdexcept>
#include <functional>
#include <limits>
#include <string>

namespace mandy {
class BenchmarkScene {
public:
    struct View { Vec3 position{},rotation{},final_rotation{};float fov{},final_fov{},relative_yaw{},relative_pitch{}; };
    struct Snapshot { Entity player{};std::uint64_t model{},captured_ms{};Vec3 position{};float heading{};View view{}; };
    explicit BenchmarkScene(NativePort& port):port_(port){}
    void configure(std::function<bool()> qualified){qualified_=std::move(qualified);}
    using Save = std::function<void(const json::Value&)>;
    using Load = std::function<json::Value()>;
    void configure_storage(Save save,Load load){save_=std::move(save);load_=std::move(load);}
    bool load_saved(){
        if(active_){message_="Benchmark return is pending; reference was not replaced";return false;}
        try{
            if(!load_)throw std::runtime_error("Benchmark reference loader is unavailable");
            const auto value=load_();
            if(!import_reference(value))return false;
            reference_saved_=true;return true;
        }catch(const std::exception& error){message_=std::string("Benchmark reference not loaded: ")+error.what();return false;}
    }
    bool save_reference(){
        if(active_){message_="Benchmark return is pending; reference was not exported";return false;}
        try{
            if(!has_snapshot_||!save_)throw std::runtime_error("Capture a benchmark scene and configure private storage first");
            save_(reference());reference_saved_=true;message_="Process-neutral benchmark reference exported; no entity handles stored";return true;
        }catch(const std::exception& error){reference_saved_=false;message_=std::string("Benchmark reference export failed: ")+error.what();return false;}
    }
    json::Value reference()const{
        if(!has_snapshot_)throw std::runtime_error("No benchmark reference captured");
        return encode(snapshot_);
    }
    bool import_reference(const json::Value& value){
        if(active_){message_="Benchmark return is pending; reference was not replaced";return false;}
        pose_verified_=view_matches_=false;
        try{
            const auto* object=std::get_if<json::Value::Object>(&value.data);
            if(!object||object->size()!=15)throw std::runtime_error("Reference schema fields differ");
            const auto field=[&](const char* key)->const json::Value&{const auto* found=value.get(key);if(!found)throw std::runtime_error("Reference field missing");return *found;};
            const auto text=[&](const char* key){const auto* found=std::get_if<std::string>(&field(key).data);if(!found)throw std::runtime_error("Reference string field invalid");return *found;};
            if(text("schema")!="ProjectMandy.BenchmarkReference"||text("title_sha256")!="e95020b2fa4a721db3df59fdecf75621730ac559d8835252f6c3b658d5a08993")
                throw std::runtime_error("Reference game/schema version differs");
            scalar(field("version"),1,1);scalar(field("game_build"),1794606036,1794606036);scalar(field("rotation_order"),0,0);
            Snapshot next{};const auto model=text("model");const auto converted=std::from_chars(model.data(),model.data()+model.size(),next.model);
            if(model.empty()||model.size()>20||converted.ec!=std::errc{}||converted.ptr!=model.data()+model.size()||!next.model)throw std::runtime_error("Reference model must be a full nonzero decimal64 key");
            next.position=vector(field("position"),true);next.heading=scalar(field("heading_raw"),-1e6,1e6);
            next.view.position=vector(field("camera_position"),true);next.view.rotation=vector(field("camera_rotation_raw"),false);next.view.final_rotation=vector(field("final_camera_rotation_raw"),false);
            next.view.fov=scalar(field("fov_raw"),.000001,10000);next.view.final_fov=scalar(field("final_fov_raw"),.000001,10000);
            next.view.relative_yaw=scalar(field("relative_yaw_raw"),-1e6,1e6);next.view.relative_pitch=scalar(field("relative_pitch_raw"),-1e6,1e6);
            if(capture_sequence_==std::numeric_limits<std::uint64_t>::max())throw std::runtime_error("Capture sequence exhausted");
            // No process identity exists in the file. Bind a fresh live entity
            // only when an explicit return passes process-native qualification.
            snapshot_=next;return_player_={};++capture_sequence_;has_snapshot_=reference_imported_=true;reference_saved_=false;pose_verified_=view_matches_=false;
            message_="Process-neutral reference imported; same-model live player must qualify before return; camera remains manual";return true;
        }catch(const std::exception& error){message_=std::string("Benchmark reference refused: ")+error.what();return false;}
    }
    bool capture(std::uint64_t now){
        if(active_){message_="Benchmark return is pending; capture was not replaced";return false;}
        pose_verified_=view_matches_=false;
        if(capture_sequence_==std::numeric_limits<std::uint64_t>::max()){message_="Capture sequence exhausted; restart required";return false;}
        Snapshot next{};
        if(!sample(next,now))return false;
        try{
            // Validate and durably replace the file before replacing the
            // in-memory record. A failed save preserves the previous capture.
            const auto value=encode(next);if(save_)save_(value);
        }catch(const std::exception& error){message_=std::string("Benchmark capture/export refused: ")+error.what();return false;}
        ++capture_sequence_;snapshot_=next;return_player_={};has_snapshot_=true;reference_imported_=false;reference_saved_=bool(save_);pose_verified_=view_matches_=false;
        message_="Position, raw heading and camera readbacks captured; traffic/time are not frozen";
        return true;
    }
    bool check(std::uint64_t now){
        if(active_){message_="Benchmark return is pending; check after its completion";return false;}
        if(!has_snapshot_){message_="Capture a benchmark scene first";return false;}
        pose_verified_=view_matches_=false;
        Snapshot current{};if(!sample(current,now))return false;
        pose_verified_=reference_matches_player(current)&&close(current.position,snapshot_.position,.25f)&&near_value(current.heading,snapshot_.heading,.001f);
        view_matches_=close(current.view.position,snapshot_.view.position,.25f)&&close(current.view.rotation,snapshot_.view.rotation,.05f)
            &&close(current.view.final_rotation,snapshot_.view.final_rotation,.05f)&&near_value(current.view.fov,snapshot_.view.fov,.05f)
            &&near_value(current.view.final_fov,snapshot_.view.final_fov,.05f)&&near_value(current.view.relative_yaw,snapshot_.view.relative_yaw,.05f)&&near_value(current.view.relative_pitch,snapshot_.view.relative_pitch,.05f);
        message_=pose_verified_?(view_matches_?"Pose and camera readbacks match; scene activity remains nondeterministic":"Pose matches; camera differs and requires manual framing"):
            "Benchmark pose differs; no automatic camera mutation was sent";
        return pose_verified_&&view_matches_;
    }
    bool begin_return(WaypointTravel& travel,std::uint64_t now){
        if(active_||travel.active()){message_="Wait for current travel/return cleanup";return false;}
        if(!has_snapshot_){message_="Capture a benchmark scene first";return false;}
        Snapshot current{};if(!sample(current,now))return false;
        if(!reference_matches_player(current)){message_="Player generation/model changed; capture a new benchmark scene";return false;}
        if(return_sequence_==std::numeric_limits<std::uint64_t>::max()){message_="Return sequence exhausted; restart required";return false;}
        if(!travel.startAt(snapshot_.position,now,false)){message_=travel.message();return false;}
        if(travel.subject().lo!=current.player.lo||travel.subject().hi!=current.player.hi||travel.subject_model()!=snapshot_.model){
            travel.cancel();message_="Player changed while preparing benchmark return; relocation was not sent";return false;
        }
        return_player_=current.player;++return_sequence_;active_=true;heading_sent_=false;pose_verified_=view_matches_=false;
        message_="Returning through qualified collision/settling/thaw; heading follows only after success";return true;
    }
    void advance(WaypointTravel& travel,std::uint64_t now){
        if(!active_||travel.active())return;
        if(!travel.verified()){active_=false;message_="Benchmark return stopped: "+travel.message();return;}
        if(!qualified_||!qualified_()){active_=false;message_="Benchmark proof expired; no further heading request permitted";return;}
        const auto player=slot_value<Entity>(port_.call("PLAYER_PED_ID",{}));
        if(player.lo!=return_player_.lo||player.hi!=return_player_.hi||!(port_.call("DOES_ENTITY_EXIST",{player.lo,player.hi})[0]&0xff)
            ||port_.call("GET_ENTITY_MODEL",{player.lo,player.hi})[0]!=snapshot_.model){active_=false;message_="Player changed during return; heading was not sent again";return;}
        if(!heading_sent_){
            // Exact original wrapper: 16-byte entity at cells0/1, raw float
            // at cell2. Preserve captured units; no GTA V degree assumption.
            port_.call("SET_ENTITY_HEADING",{player.lo,player.hi,fslot(snapshot_.heading)});
            heading_sent_=true;deadline_=now+2000;poll_at_=now+100;stable_=0;
            message_="Heading requested once; waiting for independent pose readback; camera stays manual";return;
        }
        if(now<poll_at_)return;poll_at_=now+100;
        if(now>=deadline_){active_=false;message_="Heading/position acknowledgement timed out; no repeat request sent";return;}
        const auto position=slot_value<Vec3>(port_.call("GET_ENTITY_COORDS",{player.lo,player.hi,1}));
        const auto heading=float_value(port_.call("GET_ENTITY_HEADING",{player.lo,player.hi})[0]);
        stable_=close(position,snapshot_.position,.25f)&&near_value(heading,snapshot_.heading,.001f)?stable_+1:0;
        if(stable_>=3){active_=false;pose_verified_=true;message_="Position/heading confirmed after thaw; frame camera manually, then check readbacks";}
    }
    void cancel(WaypointTravel& travel){
        if(!active_)return;
        active_=false;pose_verified_=view_matches_=false;
        if(travel.active())travel.cancel();
        message_="Benchmark return cancelled; existing travel retains its normal cleanup ownership";
    }
    std::uint64_t capture_sequence()const{return capture_sequence_;}std::uint64_t return_sequence()const{return return_sequence_;}
    bool reference_imported()const{return reference_imported_;}bool reference_saved()const{return reference_saved_;}
    bool active()const{return active_;}bool captured()const{return has_snapshot_;}
    bool pose_verified()const{return pose_verified_;}bool view_matches()const{return view_matches_;}
    const Snapshot& snapshot()const{return snapshot_;}const std::string& message()const{return message_;}
private:
    NativePort& port_;std::function<bool()> qualified_;Snapshot snapshot_{};Entity return_player_{};Save save_;Load load_;
    bool has_snapshot_{},active_{},heading_sent_{},pose_verified_{},view_matches_{},reference_imported_{},reference_saved_{};
    unsigned stable_{};std::uint64_t deadline_{},poll_at_{},capture_sequence_{},return_sequence_{};std::string message_{"No benchmark scene captured; gameplay camera restoration unsupported"};
    static bool near_value(float a,float b,float epsilon){return std::isfinite(a)&&std::isfinite(b)&&std::abs(a-b)<=epsilon;}
    static bool close(Vec3 a,Vec3 b,float epsilon){return near_value(a.x,b.x,epsilon)&&near_value(a.y,b.y,epsilon)&&near_value(a.z,b.z,epsilon);}
    static bool finite(Vec3 a){return std::isfinite(a.x)&&std::isfinite(a.y)&&std::isfinite(a.z);}
    static bool same_player(const Snapshot& a,const Snapshot& b){return a.player.lo==b.player.lo&&a.player.hi==b.player.hi&&a.model==b.model;}
    bool reference_matches_player(const Snapshot& current)const{
        return current.model==snapshot_.model&&(reference_imported_||same_player(current,snapshot_));
    }
    static float scalar(const json::Value& value,double low,double high){
        const auto* number=std::get_if<double>(&value.data);
        if(!number||!std::isfinite(*number)||*number<low||*number>high)throw std::runtime_error("Reference numeric value is nonfinite, wrong type or out of bounds");
        return static_cast<float>(*number);
    }
    static Vec3 vector(const json::Value& value,bool position){
        const auto* object=std::get_if<json::Value::Object>(&value.data);
        if(!object||object->size()!=3||!value.get("x")||!value.get("y")||!value.get("z"))throw std::runtime_error("Reference vector requires exact xyz fields");
        const auto bound=position?100000.:1e6;const auto z_bound=position?10000.:1e6;
        const Vec3 out{scalar(*value.get("x"),-bound,bound),scalar(*value.get("y"),-bound,bound),scalar(*value.get("z"),-z_bound,z_bound)};
        if(position&&(std::abs(out.x)>=100000.f||std::abs(out.y)>=100000.f||std::abs(out.z)>=10000.f))throw std::runtime_error("Reference position exceeds travel bounds");
        return out;
    }
    static json::Value encode(const Snapshot& value){
        const auto vec=[](Vec3 p,bool position){json::Value out=json::Value::Object{{"x",p.x},{"y",p.y},{"z",p.z}};vector(out,position);return out;};
        const auto number=[](float n,double low,double high){json::Value out=n;scalar(out,low,high);return out;};
        if(!value.model)throw std::runtime_error("Reference model is unavailable");
        return json::Value::Object{{"schema","ProjectMandy.BenchmarkReference"},{"version",1},{"game_build",1794606036},
            {"title_sha256","e95020b2fa4a721db3df59fdecf75621730ac559d8835252f6c3b658d5a08993"},{"rotation_order",0},{"model",std::to_string(value.model)},
            {"position",vec(value.position,true)},{"heading_raw",number(value.heading,-1e6,1e6)},
            {"camera_position",vec(value.view.position,true)},{"camera_rotation_raw",vec(value.view.rotation,false)},{"final_camera_rotation_raw",vec(value.view.final_rotation,false)},
            {"fov_raw",number(value.view.fov,.000001,10000)},{"final_fov_raw",number(value.view.final_fov,.000001,10000)},
            {"relative_yaw_raw",number(value.view.relative_yaw,-1e6,1e6)},{"relative_pitch_raw",number(value.view.relative_pitch,-1e6,1e6)}};
    }
    bool sample(Snapshot& out,std::uint64_t now){
        if(!qualified_||!qualified_()){message_="Exact process-bound benchmark native proof is unavailable";return false;}
        for(const auto* name:{"PLAYER_PED_ID","GET_ENTITY_COORDS","GET_ENTITY_MODEL","DOES_ENTITY_EXIST","GET_ENTITY_HEADING","SET_ENTITY_HEADING",
            "GET_GAMEPLAY_CAM_COORD","GET_GAMEPLAY_CAM_ROT","GET_GAMEPLAY_CAM_FOV","GET_GAMEPLAY_CAM_RELATIVE_HEADING","GET_GAMEPLAY_CAM_RELATIVE_PITCH","GET_FINAL_RENDERED_CAM_ROT","GET_FINAL_RENDERED_CAM_FOV"})
            if(!port_.available(name)){message_=std::string("Missing benchmark native: ")+name;return false;}
        out.player=slot_value<Entity>(port_.call("PLAYER_PED_ID",{}));if(!out.player||!(port_.call("DOES_ENTITY_EXIST",{out.player.lo,out.player.hi})[0]&0xff)){message_="Benchmark player is unavailable";return false;}
        out.model=port_.call("GET_ENTITY_MODEL",{out.player.lo,out.player.hi})[0];
        out.position=slot_value<Vec3>(port_.call("GET_ENTITY_COORDS",{out.player.lo,out.player.hi,1}));
        out.heading=float_value(port_.call("GET_ENTITY_HEADING",{out.player.lo,out.player.hi})[0]);
        out.view.position=slot_value<Vec3>(port_.call("GET_GAMEPLAY_CAM_COORD",{}));
        // Rotation-order selector0 is stored explicitly in exported metadata.
        // It is only readback, never interpreted as a setter ABI or quaternion.
        out.view.rotation=slot_value<Vec3>(port_.call("GET_GAMEPLAY_CAM_ROT",{0}));
        out.view.final_rotation=slot_value<Vec3>(port_.call("GET_FINAL_RENDERED_CAM_ROT",{0}));
        out.view.fov=float_value(port_.call("GET_GAMEPLAY_CAM_FOV",{})[0]);out.view.final_fov=float_value(port_.call("GET_FINAL_RENDERED_CAM_FOV",{})[0]);
        out.view.relative_yaw=float_value(port_.call("GET_GAMEPLAY_CAM_RELATIVE_HEADING",{})[0]);out.view.relative_pitch=float_value(port_.call("GET_GAMEPLAY_CAM_RELATIVE_PITCH",{})[0]);
        const auto after=slot_value<Entity>(port_.call("PLAYER_PED_ID",{}));
        if(after.lo!=out.player.lo||after.hi!=out.player.hi||port_.call("GET_ENTITY_MODEL",{after.lo,after.hi})[0]!=out.model
            ||!out.model||!finite(out.position)||!std::isfinite(out.heading)||!finite(out.view.position)||!finite(out.view.rotation)||!finite(out.view.final_rotation)
            ||!std::isfinite(out.view.fov)||out.view.fov<=0||!std::isfinite(out.view.final_fov)||out.view.final_fov<=0||!std::isfinite(out.view.relative_yaw)||!std::isfinite(out.view.relative_pitch)){
            message_="Benchmark readback was nonfinite, unavailable or changed player; capture preserved";return false;
        }
        out.captured_ms=now;return true;
    }
};
}
