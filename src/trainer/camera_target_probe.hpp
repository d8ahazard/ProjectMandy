// Original async camera-ray transport. Native profiles live in the qualifier.
#pragma once
#include "host_abi.hpp"
#include "telekinesis_limits.hpp"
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
};
class CameraTargetProbe {
public:
    static constexpr float range(){return telekinesis_range_metres;}
    // The installed water-only probe supplies raw0x80 to the same converter.
    // Solid-world/ground uses raw0x01 independently. Keep all other categories
    // so water cannot occlude a hull, while walls/ground still occlude targets.
    static constexpr std::uint32_t collision_mask(){return 0xffffff7fu;}
    static constexpr float aperture(){return .016f;}
    static constexpr std::uint64_t cache_lifetime(){return 180;}
    explicit CameraTargetProbe(NativePort& port,bool wide=false):port_(port),wide_(wide){}
    bool pending()const{return flight_&&!flight_->discard;}
    bool draining()const{return flight_&&flight_->discard;}
    std::uint64_t process()const{return flight_?flight_->frame.process:0;}
    const std::string& message()const{return message_;}
    const CameraProbeSnapshot& last_result()const noexcept{return last_;}
    void cancel(){cached_.reset();retry_at_=0;if(flight_){flight_->discard=true;discard_terminal();}}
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
        last_.rejection=flight_->discard?"discarded-pending":"pending";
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
    std::optional<Entity> select(const CameraProbeFrame& frame,std::uint64_t now){
        if(blocked_){message_="Camera probe output/submission was uncertain; this session cannot submit another probe";return {};}
        if(flight_&&flight_->discard){message_="Previous camera probe is draining; try again after it finishes";return {};}
        if(!valid(frame)){cancel();message_="Camera/player pose is unavailable";return {};}
        if(cached_&&(!cache_view(frame,cached_->frame)||now>=cached_->until))cached_.reset();
        const auto recent=[&]()->std::optional<Entity>{if(!cached_)return {}; ++cache_hits_;return cached_->entity;};
        if(!flight_){
            if(cached_&&now<refresh_at_)return recent();
            if(!cached_&&now<retry_at_&&cache_view(frame,sequence_frame_))return {};
            sequence_frame_=frame;sequence_preferred_=cached_?cached_->ray:0;next_ray_=0;sequence_deadline_=now+2000;start_ray(frame);return recent();
        }
        if(now>=flight_->deadline||!same_view(frame,flight_->frame)){
            cancel();message_="Camera/player changed or probe timed out; pending result will be discarded";return {};
        }
        if(!flight_->terminal)return recent();
        const auto result=flight_->terminal;
        const auto request=*flight_;flight_.reset();cached_.reset();retry_at_=now+80;
        if(result->status!=2){last_.rejection="invalid-handle";message_="Camera probe handle became invalid";return {};}
        if(result->hit!=1){last_.rejection="no-hit";message_="Camera ray did not hit collision geometry";continue_aperture(frame,now);return {};}
        if(!point_on_ray(result->point,request.frame)){last_.rejection=finite(result->point)?"hit-outside-original-ray":"nonfinite-hit-point";message_="Camera probe returned a hit outside its original ray";return {};}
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
    struct Result {std::uint32_t status{},hit{};Vec3 point{};Entity entity{};bool guarded{};};
    struct Flight {CameraProbeFrame frame;std::uint32_t handle;std::uint64_t deadline;bool discard;unsigned ray;std::optional<Result> terminal;bool poll_uncertain{};};
    struct Cached {Entity entity;CameraProbeFrame frame;std::uint64_t until;unsigned ray;};
    std::optional<Cached> cached_;std::uint64_t refresh_at_{},retry_at_{},completed_generation_{},rays_started_{},results_polled_{},cache_hits_{},invalid_handles_{};
    NativePort& port_;CameraProbeSnapshot last_{};std::optional<Flight> flight_;bool blocked_{},wide_{};std::string message_;
    CameraProbeFrame sequence_frame_{};unsigned next_ray_{},sequence_preferred_{};std::uint64_t sequence_deadline_{};
    void discard_terminal(){
        if(!flight_||!flight_->discard||!flight_->terminal)return;
        if(flight_->terminal->guarded)last_.rejection="discarded-result";
        flight_.reset();message_="Abandoned camera probe drained";
    }
    void continue_aperture(const CameraProbeFrame& frame,std::uint64_t now){
        if(wide_&&next_ray_<5&&now<sequence_deadline_&&same_view(frame,sequence_frame_))start_ray(sequence_frame_);
    }
    void start_ray(CameraProbeFrame frame){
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
        const Vec3 end{frame.origin.x+frame.direction.x*range(),frame.origin.y+frame.direction.y*range(),frame.origin.z+frame.direction.z*range()};
        std::uint32_t handle{};
        try{++rays_started_;handle=static_cast<std::uint32_t>(port_.call("START_SHAPE_TEST_LOS_PROBE",{xy_slot(frame.origin),fslot(frame.origin.z),xy_slot(end),fslot(end.z),collision_mask(),frame.actor.lo,frame.actor.hi,0})[0]);}
        catch(...){blocked_=true;message_="Camera probe submission outcome is unknown; no automatic retry";return;}
        if(!handle){message_="Physics refused the camera probe; no target acquired";return;}
        last_={};flight_=Flight{frame,handle,sequence_deadline_,false,ray,{},{}};message_=ray?"Checking the bounded visible reticle aperture":"Checking the first visible object along the camera ray";
    }
    static bool finite(Vec3 p){return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z);}
    static float length2(Vec3 p){return p.x*p.x+p.y*p.y+p.z*p.z;}
    static float distance2(Vec3 a,Vec3 b){return length2({a.x-b.x,a.y-b.y,a.z-b.z});}
    static bool valid(const CameraProbeFrame& f){return f.actor&&f.model&&f.process&&finite(f.origin)&&finite(f.direction)&&std::abs(length2(f.direction)-1.f)<.01f&&std::abs(f.origin.x)<100000&&std::abs(f.origin.y)<100000&&std::abs(f.origin.z)<10000;}
    static bool same_view(const CameraProbeFrame&a,const CameraProbeFrame&b){return a.process==b.process&&a.model==b.model&&a.actor.lo==b.actor.lo&&a.actor.hi==b.actor.hi&&distance2(a.origin,b.origin)<=1.f&&(a.direction.x*b.direction.x+a.direction.y*b.direction.y+a.direction.z*b.direction.z)>=.98480775f;}
    static bool cache_view(const CameraProbeFrame&a,const CameraProbeFrame&b){return same_view(a,b)&&distance2(a.origin,b.origin)<=.01f&&(a.direction.x*b.direction.x+a.direction.y*b.direction.y+a.direction.z*b.direction.z)>=.9999619f;}
    static bool point_in_aperture(Vec3 point,const CameraProbeFrame& f){if(!finite(point))return false;const Vec3 delta{point.x-f.origin.x,point.y-f.origin.y,point.z-f.origin.z};const auto along=delta.x*f.direction.x+delta.y*f.direction.y+delta.z*f.direction.z;const auto radius=along*aperture()+.25f;return along>=0&&along<=range()+.1f&&distance2(point,{f.origin.x+along*f.direction.x,f.origin.y+along*f.direction.y,f.origin.z+along*f.direction.z})<=radius*radius;}
    static bool point_on_ray(Vec3 point,const CameraProbeFrame& f){if(!finite(point))return false;const Vec3 delta{point.x-f.origin.x,point.y-f.origin.y,point.z-f.origin.z};const auto along=delta.x*f.direction.x+delta.y*f.direction.y+delta.z*f.direction.z;return along>=0&&along<=range()+.1f&&distance2(point,{f.origin.x+along*f.direction.x,f.origin.y+along*f.direction.y,f.origin.z+along*f.direction.z})<=.0625f;}
    std::optional<Result> read(){
        if(!flight_)return {};
        // Original result writes aligned16-byte vectors and an Entity16, not
        // Vec3-sized buffers. Every output has its own adjacent canaries.
        struct alignas(16) Vector {float v[4]{};std::uint64_t guard[2]{0x718293a4b5c6d7e8ull,0x1928374655aabbccull};};
        struct alignas(16) EntityOut {Entity value{};std::uint64_t guard[2]{0x718293a4b5c6d7e8ull,0x1928374655aabbccull};};
        struct alignas(16) Hit {std::uint32_t value{},padding[3]{};std::uint64_t guard[2]{0x718293a4b5c6d7e8ull,0x1928374655aabbccull};};
        Vector point,normal;EntityOut entity;Hit hit;
        std::uint32_t status{};
        try{++results_polled_;status=static_cast<std::uint32_t>(port_.call("GET_SHAPE_TEST_RESULT",{flight_->handle,reinterpret_cast<std::uintptr_t>(&hit.value),reinterpret_cast<std::uintptr_t>(point.v),reinterpret_cast<std::uintptr_t>(normal.v),reinterpret_cast<std::uintptr_t>(&entity.value),1})[0]);}catch(...){return {};}
        const auto intact=[](const auto& out){return out.guard[0]==0x718293a4b5c6d7e8ull&&out.guard[1]==0x1928374655aabbccull;};
        const Result result{status,hit.value,{point.v[0],point.v[1],point.v[2]},entity.value,intact(point)&&intact(normal)&&intact(entity)&&intact(hit)&&hit.value<=1};
        last_={true,result.guarded,result.status,result.hit,result.point,result.entity,{}};
        last_.origin=flight_->frame.origin;last_.direction=flight_->frame.direction;last_.normal={normal.v[0],normal.v[1],normal.v[2]};
        return result;
    }
};
}
