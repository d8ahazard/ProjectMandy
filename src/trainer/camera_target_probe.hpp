// Original async camera-ray transport. Native profiles live in the qualifier.
#pragma once
#include "host_abi.hpp"
#include "telekinesis_limits.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string>

namespace mandy {
struct CameraProbeFrame {Entity actor{};std::uint64_t model{},process{};Vec3 origin{},direction{};};
struct CameraProbeSnapshot {
    bool observed{},guarded{};std::uint32_t status{},hit{};Vec3 point{};Entity entity{};
    std::string rejection; // Empty only for a completed, geometrically valid entity hit.
    Vec3 origin{},direction{},normal{};
    Vec3 endpoint{};float query_distance_metres{},hit_distance_metres{};
    bool hit_distance_available{};std::uint32_t category_mask{},options{};unsigned ray_index{};
};
struct CameraSurfaceHit {Vec3 point{},normal{};Entity entity{};};
class CameraTargetProbe {
public:
    static constexpr float range(){return telekinesis_range_metres;}
    static float ray_distance(const CameraProbeFrame& frame){
        if(!valid(frame))return 0;
        float distance=range();
        const auto clip=[&](float origin,float direction,float extent){
            if(std::abs(origin)>=extent){distance=0;return;}
            if(direction>0.f)distance=std::min(distance,(extent-origin)/direction);
            else if(direction<0.f)distance=std::min(distance,(-extent-origin)/direction);
        };
        clip(frame.origin.x,frame.direction.x,telekinesis_world_xy);
        clip(frame.origin.y,frame.direction.y,telekinesis_world_xy);
        clip(frame.origin.z,frame.direction.z,telekinesis_world_z);
        return std::max(0.f,distance);
    }
    // The installed water-only probe supplies raw0x80 to the same converter.
    // Solid-world/ground uses raw0x01 independently. Keep all other categories
    // so water cannot occlude a hull, while walls/ground still occlude targets.
    static constexpr std::uint32_t collision_mask(){return 0xffffff7fu;}
    static constexpr float aperture(){return .016f;}
    static constexpr std::uint64_t cache_lifetime(){return 180;}
    explicit CameraTargetProbe(NativePort& port,bool wide=false,bool surface=false,bool recover_range=false):port_(port),wide_(wide),surface_(surface),recover_range_(recover_range){}
    bool pending()const{return flight_&&!flight_->discard;}
    bool draining()const{return flight_&&flight_->discard;}
    bool transport_uncertain()const{return blocked_;}
    std::uint64_t process()const{return flight_?flight_->frame.process:0;}
    const std::string& message()const{return message_;}
    const CameraProbeSnapshot& last_result()const noexcept{return last_;}
    // Center-ray solid-world selection accepts anonymous static geometry. It
    // never borrows the entity/aperture cache used for manipulation targeting.
    std::optional<CameraSurfaceHit> select_surface(const CameraProbeFrame& frame,std::uint64_t now,float maximum_span=range()){
        if(!surface_||blocked_||!valid(frame))return {};
        if(flight_&&flight_->discard)return {};
        if(!flight_){sequence_deadline_=now+4000;next_ray_=sequence_preferred_=next_prefix_=0;start_ray(frame,now,maximum_span);return {};}
        if(now>=flight_->deadline||!same_view(frame,flight_->frame)){last_.rejection=now>=flight_->deadline?"query-deadline":"view-changed";cancel();message_="Reticle surface query cancelled after its deadline or aim/player change";return {};}
        if(!flight_->terminal)return {};
        const auto request=flight_->frame;const auto to=flight_->to;const auto result=*flight_->terminal;flight_.reset();
        if(!result.guarded){last_.rejection="output-contract-violated";message_="Surface query output contract was violated";return {};}
        if(result.status!=2){last_.rejection="invalid-handle";message_="Surface query handle expired before completion";return {};}
        if(result.hit!=1){if(retry_prefix(request,now))return {};last_.rejection="no-hit";message_="No collision hit on this ray; distant visible scenery may not have resident collision";return {};}
        if(!point_on_ray(result.point,request)||!within_span(result.point,request.origin,to)){last_.rejection=finite(result.point)?"hit-outside-original-ray":"nonfinite-hit-point";message_="Surface hit is outside the submitted ray";return {};}
        if(!point_in_aperture(result.point,frame)){last_.rejection="aim-moved-off-hit";message_="Current aim no longer covers the completed surface hit";return {};}
        if(!finite(result.normal)||std::abs(length2(result.normal)-1.f)>.05f){last_.rejection="invalid-surface-normal";message_="Surface normal is unavailable or invalid";return {};}
        last_.rejection.clear();++completed_generation_;message_="Solid surface observed at the reticle";return CameraSurfaceHit{result.point,result.normal,result.entity};
    }
    // A bounded follow-up geometry query, not a fabricated rendered camera.
    // Keep the real camera/player frame as authority throughout the request.
    // The caller must retain its original occluding hit and validate the chosen
    // follow-up surface/clearance before submitting travel.
    std::optional<CameraSurfaceHit> select_surface_segment(const CameraProbeFrame& frame,Vec3 from,Vec3 to,std::uint64_t now){
        if(!surface_||blocked_||!valid(frame))return {};
        if(!world_point(from)||!world_point(to)||distance2(from,to)<.01f||distance2(from,to)>256.f*256.f){
            last_.rejection="invalid-surface-segment";message_="Nearby landing segment is outside supported coordinates or its bounded length";return {};
        }
        if(flight_&&flight_->discard)return {};
        if(!flight_){sequence_deadline_=now+4000;start_query(frame,from,to,now,0,true);return {};}
        if(!flight_->segment||distance2(from,flight_->from)>.0001f||distance2(to,flight_->to)>.0001f||now>=flight_->deadline||!same_view(frame,flight_->frame)){
            last_.rejection="segment-context-changed";cancel();message_="Surface follow-up cancelled after its view, identity or segment changed";return {};
        }
        if(!flight_->terminal)return {};
        const auto request=*flight_;const auto result=*request.terminal;flight_.reset();
        if(!result.guarded){last_.rejection="output-contract-violated";message_="Surface follow-up output contract was violated";return {};}
        if(result.status!=2){last_.rejection="invalid-handle";message_="Surface follow-up handle expired";return {};}
        if(result.hit!=1){last_.rejection="no-hit";message_="No collision in the bounded surface follow-up";return {};}
        if(!point_on_segment(result.point,request.from,request.to)){last_.rejection="hit-outside-segment";message_="Surface follow-up hit lies outside its submitted segment";return {};}
        if(!finite(result.normal)||std::abs(length2(result.normal)-1.f)>.05f){last_.rejection="invalid-surface-normal";message_="Surface follow-up normal is invalid";return {};}
        last_.rejection.clear();++completed_generation_;message_="Bounded follow-up surface observed";return CameraSurfaceHit{result.point,result.normal,result.entity};
    }
    void cancel(){cached_.reset();retry_at_=0;if(flight_){flight_->discard=true;flight_->discard_reason=last_.rejection.empty()||last_.rejection=="pending"?"cancelled":last_.rejection;discard_terminal();}}
    std::uint64_t completed_generation()const noexcept{return completed_generation_;}
    std::uint64_t rays_started()const noexcept{return rays_started_;}
    std::uint64_t results_polled()const noexcept{return results_polled_;}
    std::uint64_t cache_hits()const noexcept{return cache_hits_;}
    std::uint64_t keepalive_polls()const noexcept{return results_polled_;}
    std::uint64_t invalid_handles()const noexcept{return invalid_handles_;}
    // Owning gameplay callback only, BEFORE preview/controller time gates.
    // Pending native queries need this keepalive on every engine update. No
    // camera/entity reads, new submissions or selection occur here. Completion
    // consumes the native handle once; retain its value for later validation.
    void service(){
        if(!flight_||flight_->poll_uncertain)return;
        if(flight_->terminal){discard_terminal();return;}
        const auto result=read();
        if(!result){
            if(read_not_submitted_){last_.rejection="result-not-submitted";message_="Camera read was not submitted; retaining the same handle for the next eligible callback";return;}
            blocked_=true;flight_->discard=flight_->poll_uncertain=true;
            last_.rejection="result-read-failed";message_="Camera result outcome is uncertain; handle retained without another native poll";return;
        }
        if(result->status==0||result->status==2){
            if(result->status==0)++invalid_handles_;
            flight_->terminal=*result;
            if(!result->guarded){blocked_=true;flight_->discard=true;last_.rejection="output-contract-violated";}
            discard_terminal();return;
        }
        if(!result->guarded||result->status!=1){
            blocked_=true;flight_->discard=flight_->poll_uncertain=true;
            last_.rejection=!result->guarded?"output-contract-violated":"unexpected-status";
            message_="Camera result contract is uncertain; no automatic re-poll or submission";return;
        }
        last_.rejection=flight_->discard?(flight_->discard_reason.empty()?"discarded-pending":flight_->discard_reason):"pending";
        message_=flight_->discard?"Abandoned camera probe is draining":"Camera physics probe is pending";
    }
    // Eligibility is checked outside this cheap transport. Reject only the
    // matching selected candidate, then try the next independently occluded
    // aperture ray. Never continue the same ray through a wall or entity.
    void reject_selection(Entity entity,std::string reason,std::uint64_t now){
        if(!cached_||cached_->entity.lo!=entity.lo||cached_->entity.hi!=entity.hi)return;
        const auto frame=cached_->frame;cached_.reset();retry_at_=now+80;
        last_.rejection="ineligible-entity";message_=std::move(reason);
        if(!flight_)continue_aperture(frame,now);
    }
    // Inspect the completed centre ray before select() can replace it with
    // an aperture ray. Never poll, submit or consume a native handle here.
    const CameraProbeSnapshot* preview_center(const CameraProbeFrame& frame,std::uint64_t now)const{
        if(!pending()||!flight_->terminal||flight_->segment||flight_->ray||now>=flight_->deadline||
           blocked_||!valid(frame))return nullptr;
        const auto& from=flight_->frame;
        if(frame.process!=from.process||frame.model!=from.model||frame.actor.lo!=from.actor.lo||frame.actor.hi!=from.actor.hi)return nullptr;
        const auto& r=*flight_->terminal;
        if(r.hit&&(!point_on_ray(r.point,from)||!within_span(r.point,from.origin,flight_->to)))return nullptr;
        return &last_;
    }
    std::optional<Entity> select(const CameraProbeFrame& frame,std::uint64_t now){
        if(blocked_){message_="Camera probe output/submission was uncertain; this session cannot submit another probe";return {};}
        if(flight_&&flight_->discard){message_="Previous camera probe is draining; try again after it finishes";return {};}
        if(!valid(frame)){cancel();message_="Camera/player pose is unavailable";return {};}
        if(cached_&&(!cache_view(frame,cached_->frame)||now>=cached_->until))cached_.reset();
        const auto recent=[&]()->std::optional<Entity>{if(!cached_)return {}; ++cache_hits_;return cached_->entity;};
        if(!flight_){
            if(cached_&&now<refresh_at_)return recent();
            if(!cached_&&now<retry_at_&&cache_view(frame,sequence_frame_))return {};
            sequence_frame_=frame;sequence_preferred_=cached_?cached_->ray:0;next_ray_=next_prefix_=0;sequence_deadline_=now+2000;start_ray(frame,now);return recent();
        }
        if(now>=flight_->deadline||!same_view(frame,flight_->frame)){
            last_.rejection=now>=flight_->deadline?"query-deadline":"view-changed";cancel();message_="Camera/player changed or probe timed out; pending result will be discarded";return {};
        }
        if(!flight_->terminal)return recent();
        const auto result=flight_->terminal;
        const auto request=*flight_;flight_.reset();cached_.reset();retry_at_=now+80;
        if(result->status!=2){last_.rejection="invalid-handle";message_="Camera probe handle became invalid";return {};}
        if(result->hit!=1){if(!request.ray&&retry_prefix(request.frame,now))return {};last_.rejection="no-hit";message_="Camera ray did not hit collision geometry";continue_aperture(frame,now);return {};}
        if(!point_on_ray(result->point,request.frame)||!within_span(result->point,request.from,request.to)){last_.rejection=finite(result->point)?"hit-outside-original-ray":"nonfinite-hit-point";message_="Camera probe returned a hit outside its original ray";return {};}
        if(!point_in_aperture(result->point,frame)){last_.rejection="aim-moved-off-hit";message_="Aim moved off the completed hit; acquiring the current view";retry_at_=0;return {};}
        if(!result->entity){last_.rejection="world-geometry-without-entity";message_="Camera ray hit world geometry without a manipulable entity";continue_aperture(frame,now);return {};}
        last_.rejection.clear();cached_=Cached{result->entity,frame,now+cache_lifetime(),request.ray};refresh_at_=now+80;++completed_generation_;
        message_="Camera ray hit an entity; checking its current eligibility";return result->entity;
    }
    // Called only for an abandoned handle. Never starts a query or selects its
    // stale result. Status2 consumes the native handle; status0 is invalid.
    void drain(){
        if(draining())service();
    }
private:
    struct Result {std::uint32_t status{},hit{};Vec3 point{};Entity entity{};bool guarded{};Vec3 normal{};};
    struct Flight {CameraProbeFrame frame;std::uint32_t handle;std::uint64_t deadline;bool discard;unsigned ray;std::optional<Result> terminal;bool poll_uncertain{};std::string discard_reason;bool segment{};Vec3 from{},to{};};
    struct Cached {Entity entity;CameraProbeFrame frame;std::uint64_t until;unsigned ray;};
    std::optional<Cached> cached_;std::uint64_t refresh_at_{},retry_at_{},completed_generation_{},rays_started_{},results_polled_{},cache_hits_{},invalid_handles_{};
    NativePort& port_;CameraProbeSnapshot last_{};std::optional<Flight> flight_;bool blocked_{},wide_{},surface_{},recover_range_{},read_not_submitted_{};unsigned next_prefix_{};std::string message_;
    CameraProbeFrame sequence_frame_{};unsigned next_ray_{},sequence_preferred_{};std::uint64_t sequence_deadline_{};
    void discard_terminal(){
        if(!flight_||!flight_->discard||!flight_->terminal)return;
        if(flight_->terminal->guarded)last_.rejection=flight_->discard_reason.empty()?"discarded-result":flight_->discard_reason;
        flight_.reset();message_="Abandoned camera probe drained";
    }
    void continue_aperture(const CameraProbeFrame& frame,std::uint64_t now){
        if(wide_&&next_ray_<5&&now<sequence_deadline_&&same_view(frame,sequence_frame_))start_ray(sequence_frame_,now);
    }
    // A very long ray can miss in resident physics. Confirm shorter
    // spans from the same camera, only after a definite centre-ray miss.
    // Never jump past an obstruction, use stale points or fire on uncertainty.
    bool retry_prefix(const CameraProbeFrame& frame,std::uint64_t now){
        static constexpr float prefixes[]{512.f,4096.f,32768.f};
        if(!recover_range_||now>=sequence_deadline_||next_prefix_>=3)return false;
        const auto distance=prefixes[next_prefix_++];
        if(distance>=ray_distance(frame))return false;
        const Vec3 end{frame.origin.x+frame.direction.x*distance,frame.origin.y+frame.direction.y*distance,frame.origin.z+frame.direction.z*distance};
        start_query(frame,frame.origin,end,now,0,false);
        return true;
    }
    static bool within_span(Vec3 point,Vec3 from,Vec3 to){
        return std::sqrt(distance2(point,from))<=std::sqrt(distance2(to,from))+.1f;
    }
    void start_ray(CameraProbeFrame frame,std::uint64_t now,float maximum_span=range()){
        const unsigned index=next_ray_++;
        // Refresh the winning visible ray first. A center-wall hit must not
        // flicker an independently visible off-center target out of selection.
        const unsigned ray=sequence_preferred_?(index==0?sequence_preferred_:index<=sequence_preferred_?index-1:index):index;
        if(ray){
            const float horizontal=std::sqrt(frame.direction.x*frame.direction.x+frame.direction.y*frame.direction.y);
            const Vec3 right=horizontal>.001f?Vec3{frame.direction.y/horizontal,-frame.direction.x/horizontal,0}:Vec3{1,0,0};
            const Vec3 up{right.y*frame.direction.z-right.z*frame.direction.y,right.z*frame.direction.x-right.x*frame.direction.z,right.x*frame.direction.y-right.y*frame.direction.x};
            const Vec3 side=ray<=2?right:up;const float sign=(ray==1||ray==3)?1.f:-1.f;
            frame.direction={frame.direction.x+side.x*aperture()*sign,frame.direction.y+side.y*aperture()*sign,frame.direction.z+side.z*aperture()*sign};
            const float length=std::sqrt(length2(frame.direction));frame.direction={frame.direction.x/length,frame.direction.y/length,frame.direction.z/length};
        }
        const float distance=std::min(ray_distance(frame),maximum_span);
        if(distance<.1f){message_="Camera ray is outside supported world coordinates";return;}
        const Vec3 end{frame.origin.x+frame.direction.x*distance,frame.origin.y+frame.direction.y*distance,frame.origin.z+frame.direction.z*distance};
        start_query(frame,frame.origin,end,now,ray,false);
    }
    void start_query(const CameraProbeFrame& frame,Vec3 from,Vec3 end,std::uint64_t now,unsigned ray,bool segment){
        const float distance=std::sqrt(distance2(from,end));
        last_={};last_.origin=from;last_.direction={(end.x-from.x)/distance,(end.y-from.y)/distance,(end.z-from.z)/distance};last_.endpoint=end;last_.query_distance_metres=distance;
        last_.category_mask=collision_mask();last_.options=0;last_.ray_index=ray;last_.rejection="pending";
        if(!port_.checked_calls_available()){blocked_=true;cached_.reset();last_.rejection="checked-transport-unavailable";message_="Camera probes require checked native-call outcomes";return;}
        std::uint32_t handle{};
        try{
            ++rays_started_;const auto reply=port_.checked_call("START_SHAPE_TEST_LOS_PROBE",{xy_slot(from),fslot(from.z),xy_slot(end),fslot(end.z),collision_mask(),frame.actor.lo,frame.actor.hi,0});
            if(reply.state==NativeCallState::NotSubmitted){last_.rejection="submission-not-submitted";retry_at_=now+80;message_="Camera query was not submitted; no handle was allocated";return;}
            if(reply.state!=NativeCallState::Returned){blocked_=true;cached_.reset();last_.rejection="submission-unconfirmed";message_="Camera probe submission outcome is unknown; no automatic retry";return;}
            handle=static_cast<std::uint32_t>(reply.values[0]);
        }catch(...){blocked_=true;cached_.reset();last_.rejection="submission-unconfirmed";message_="Camera probe submission outcome is unknown; no automatic retry";return;}
        if(!handle){last_.rejection="submission-refused";retry_at_=now+80;message_="Physics refused the camera probe; no target acquired";return;}
        flight_=Flight{frame,handle,sequence_deadline_,false,ray,{},{},{},segment,from,end};message_=segment?"Checking a bounded landing surface or clearance":ray?"Checking the bounded visible reticle aperture":"Checking the first visible object along the camera ray";
    }
    static bool finite(Vec3 p){return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z);}
    static float length2(Vec3 p){return p.x*p.x+p.y*p.y+p.z*p.z;}
    static float distance2(Vec3 a,Vec3 b){return length2({a.x-b.x,a.y-b.y,a.z-b.z});}
    static bool valid(const CameraProbeFrame& f){return f.actor&&f.model&&f.process&&finite(f.origin)&&finite(f.direction)&&std::abs(length2(f.direction)-1.f)<.01f&&std::abs(f.origin.x)<100000&&std::abs(f.origin.y)<100000&&std::abs(f.origin.z)<10000;}
    static bool world_point(Vec3 p){return finite(p)&&std::abs(p.x)<telekinesis_world_xy&&std::abs(p.y)<telekinesis_world_xy&&std::abs(p.z)<telekinesis_world_z;}
    static bool point_on_segment(Vec3 p,Vec3 from,Vec3 to){
        if(!finite(p))return false;const Vec3 delta{to.x-from.x,to.y-from.y,to.z-from.z};const float size=length2(delta);
        if(size<.01f)return false;const float t=((p.x-from.x)*delta.x+(p.y-from.y)*delta.y+(p.z-from.z)*delta.z)/size;
        return t>=0.f&&t<=1.f&&distance2(p,{from.x+delta.x*t,from.y+delta.y*t,from.z+delta.z*t})<=.0625f;
    }
    static bool same_view(const CameraProbeFrame&a,const CameraProbeFrame&b){return a.process==b.process&&a.model==b.model&&a.actor.lo==b.actor.lo&&a.actor.hi==b.actor.hi&&distance2(a.origin,b.origin)<=1.f&&(a.direction.x*b.direction.x+a.direction.y*b.direction.y+a.direction.z*b.direction.z)>=.98480775f;}
    static bool cache_view(const CameraProbeFrame&a,const CameraProbeFrame&b){return same_view(a,b)&&distance2(a.origin,b.origin)<=.01f&&(a.direction.x*b.direction.x+a.direction.y*b.direction.y+a.direction.z*b.direction.z)>=.9999619f;}
    static bool point_in_aperture(Vec3 point,const CameraProbeFrame& f){if(!finite(point))return false;const Vec3 delta{point.x-f.origin.x,point.y-f.origin.y,point.z-f.origin.z};const auto along=delta.x*f.direction.x+delta.y*f.direction.y+delta.z*f.direction.z;const auto radius=along*aperture()+.25f;return along>=0&&along<=ray_distance(f)+.1f&&distance2(point,{f.origin.x+along*f.direction.x,f.origin.y+along*f.direction.y,f.origin.z+along*f.direction.z})<=radius*radius;}
    static bool point_on_ray(Vec3 point,const CameraProbeFrame& f){if(!finite(point))return false;const Vec3 delta{point.x-f.origin.x,point.y-f.origin.y,point.z-f.origin.z};const auto along=delta.x*f.direction.x+delta.y*f.direction.y+delta.z*f.direction.z;return along>=0&&along<=ray_distance(f)+.1f&&distance2(point,{f.origin.x+along*f.direction.x,f.origin.y+along*f.direction.y,f.origin.z+along*f.direction.z})<=.0625f;}
    std::optional<Result> read(){
        if(!flight_)return {};
        read_not_submitted_=false;
        // Original result writes aligned16-byte vectors and an Entity16, not
        // Vec3-sized buffers. Every output has its own adjacent canaries.
        struct alignas(16) Vector {float v[4]{};std::uint64_t guard[2]{0x718293a4b5c6d7e8ull,0x1928374655aabbccull};};
        struct alignas(16) EntityOut {Entity value{};std::uint64_t guard[2]{0x718293a4b5c6d7e8ull,0x1928374655aabbccull};};
        struct alignas(16) Hit {std::uint32_t value{},padding[3]{};std::uint64_t guard[2]{0x718293a4b5c6d7e8ull,0x1928374655aabbccull};};
        Vector point,normal;EntityOut entity;Hit hit;
        std::uint32_t status{};
        try{
            ++results_polled_;const auto reply=port_.checked_call("GET_SHAPE_TEST_RESULT",{flight_->handle,reinterpret_cast<std::uintptr_t>(&hit.value),reinterpret_cast<std::uintptr_t>(point.v),reinterpret_cast<std::uintptr_t>(normal.v),reinterpret_cast<std::uintptr_t>(&entity.value),1});
            if(reply.state==NativeCallState::NotSubmitted){read_not_submitted_=true;return {};}
            if(reply.state!=NativeCallState::Returned)return {};
            status=static_cast<std::uint32_t>(reply.values[0]);
        }catch(...){return {};}
        const auto intact=[](const auto& out){return out.guard[0]==0x718293a4b5c6d7e8ull&&out.guard[1]==0x1928374655aabbccull;};
        const Result result{status,hit.value,{point.v[0],point.v[1],point.v[2]},entity.value,intact(point)&&intact(normal)&&intact(entity)&&intact(hit)&&hit.value<=1,{normal.v[0],normal.v[1],normal.v[2]}};
        last_.observed=true;last_.guarded=result.guarded;last_.status=result.status;last_.hit=result.hit;last_.point=result.point;last_.entity=result.entity;last_.rejection=flight_->discard?flight_->discard_reason:std::string{};
        last_.origin=flight_->from;last_.normal={normal.v[0],normal.v[1],normal.v[2]};
        last_.hit_distance_available=result.status==2&&result.hit==1&&finite(result.point);
        last_.hit_distance_metres=last_.hit_distance_available?std::sqrt(distance2(result.point,flight_->from)):0.f;
        return result;
    }
};
}
