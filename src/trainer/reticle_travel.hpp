// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "camera_target_probe.hpp"
#include <array>
#include <functional>
namespace mandy {
// Owns the query/intent only. The existing travel controller owns streaming,
// collision, relocation and freeze release; this never performs a second move.
struct ReticleLandingDecision {
 enum class Kind {Surface,Submitted,Refused};Kind kind{Kind::Surface};std::string message;
};
// Prefetch points are never landing destinations. The integration owns the
// global streaming-focus lease and refuses another service's focus owner.
struct ReticlePreparationDecision {
 enum class Kind {Acquired,Refused,Uncertain};Kind kind{Kind::Refused};std::string message;
};
class ReticleTravel {
public:
    using Observe=std::function<std::optional<CameraProbeFrame>()>;
    using Landing=std::function<ReticleLandingDecision(const CameraSurfaceHit&,std::uint64_t)>;
    ReticleTravel(NativePort& native,Observe observe,std::function<bool(Vec3)> travel,Landing landing={}):probe_(native,false,true),observe_(std::move(observe)),travel_(std::move(travel)),landing_(std::move(landing)){}
    void configure_preparation(std::function<ReticlePreparationDecision(Vec3)> prepare,std::function<bool()> release){if(active_||focus_owned_)return;prepare_=std::move(prepare);release_=std::move(release);}
    static constexpr std::array<float,16> preparation_distances{
        500.f,1500.f,3000.f,5000.f,8000.f,11000.f,15000.f,20000.f,
        28000.f,40000.f,56000.f,80000.f,112000.f,160000.f,224000.f,telekinesis_range_metres};
    // Farthest distant-collision step and the settle time after each one.
    // Only takes effect for the next intent.
    void configure_reach(float metres,unsigned wait_ms){
        if(active_)return;
        if(std::isfinite(metres))reach_=std::clamp(metres,preparation_distances.front(),preparation_distances.back());
        wait_ms_=std::clamp(wait_ms,200u,3000u);
    }
    float reach()const{return reach_;}
    unsigned stream_wait()const{return wait_ms_;}
    std::size_t preparation_steps()const{std::size_t n{};for(const auto d:preparation_distances){++n;if(d>=reach_)break;}return n;}
    // Owning ScriptMain callback, before UI/resume timing gates. A pending
    // native handle must be touched on every engine update, even while the
    // 250 ms post-hotkey hold still forbids selection or movement. Terminal
    // values are staged by CameraTargetProbe and consumed exactly once later.
    void service(){probe_.service();}
    bool active()const{return active_;}
    bool submitted()const{return submitted_;}
    const std::string& message()const{return message_;}
    const CameraProbeSnapshot& probe_snapshot()const{return probe_.last_result();}
    bool focus_owned()const{return focus_owned_;}
    unsigned preparation_stage()const{return preparation_stage_;}
    Vec3 preparation_point()const{return preparation_point_;}
    const char* phase()const{return !active_?"idle":cleanup_?"cleanup":wall_search_?"finding-nearby-landing":preparing_?"preparing-distant-collision":"query";}
    bool begin(std::uint64_t now){
        if(active_){message_="Reticle travel is already acquiring a destination";return false;}
        if(probe_.transport_uncertain()){message_="The previous camera query has an uncertain native outcome; no new query was sent";return false;}
        if(probe_.draining()){message_="Previous camera query is draining; wait before starting another intent";return false;}
        const auto frame=observe_?observe_():std::nullopt;
        if(!frame){message_="A qualified current player and rendered camera are required";return false;}
        hover_until_=0;expired_retries_=0;prefetch_span_=telekinesis_range_metres;anchor_=*frame;deadline_=now+(prepare_&&release_?std::max<std::uint64_t>(12000,3000+preparation_steps()*(wait_ms_+1200ull)):4500);active_=true;submitted_=cleanup_=preparing_=prefetch_limit_reached_=wall_search_=false;preparation_stage_=0;
        message_="Looking for solid ground at the reticle";probe_.select_surface(anchor_,now);
        if(!probe_.pending()){active_=false;message_=probe_.message();return false;}return true;
    }
    void advance(std::uint64_t now,bool allowed,bool query_serviced=false,bool hover_blocked=false){
        if(!query_serviced)service();if(!active_)return;
        if(cleanup_){if(release_focus()){active_=cleanup_=false;message_=cleanup_message_;}return;}
        const auto latest=observe_?observe_():std::nullopt;
        if(!allowed||!latest||latest->process!=anchor_.process||latest->model!=anchor_.model||latest->actor.lo!=anchor_.actor.lo||latest->actor.hi!=anchor_.actor.hi||CameraTargetProbe::ray_distance(*latest)<=0){
            cancel("Reticle travel cancelled before moving; player, menu, focus or qualification changed");return;
        }
        // A moving camera (especially in flight) can travel many metres
        // during one streaming step. Retain the original clicked sight line,
        // and cancel an intentional turn instead of chasing a different point.
        const auto dot=latest->direction.x*anchor_.direction.x+latest->direction.y*anchor_.direction.y+latest->direction.z*anchor_.direction.z;
        if(dot<.98480775f){cancel("Aim changed before the destination was confirmed; nothing moved");return;}
        const auto* frame=&anchor_;
        if(now>=deadline_){cancel("No streamed solid surface acquired at the reticle; distant visual proxies may not have collision");return;}
        if(hover_blocked){
            if(!hover_until_)hover_until_=now+750;
            if(now>=hover_until_){cancel("Player remains frozen by the game. No travel or unfreeze requested");return;}
            message_="Waiting for hover movement to settle";return;
        }
        hover_until_=0;
        if(wall_search_){advance_wall(*frame,now);return;}
        if(preparing_){
            ++preparation_updates_;if(now<prepare_at_||preparation_updates_<2)return;
            preparing_=false;probe_.select_surface(*frame,now,prefetch_span_);
            if(!probe_.pending())cancel(probe_.message());else message_="Distant collision preparation "+std::to_string(preparation_stage_)+"/"+std::to_string(preparation_steps())+"; checking from the original camera through the prepared area";
            return;
        }
        const auto hit=probe_.select_surface(*frame,now);
        if(!hit){
            const auto& result=probe_.last_result();
            if(probe_.transport_uncertain()){cancel(probe_.message());return;}
            if(!probe_.pending()&&!probe_.draining()){
                if(retry_expired(*frame,now,false))return;
                if(result.observed&&result.guarded&&result.status==2&&result.hit==0&&prepare_&&release_){prepare_next(*frame,now);return;}
                cancel(probe_.message());
            }
            return;
        }
        // Release the prefetch lease before either the seat service or normal
        // travel acquires its own resources. Never queue a stale hit on failure.
        if(!release_focus()){
            preparing_=false;probe_.cancel();active_=cleanup_=true;cleanup_message_="Surface found, but owned prefetch focus release was not acknowledged; no travel submitted";message_=cleanup_message_;return;
        }
        if(landing_){
            ReticleLandingDecision decision;
            try{decision=landing_(*hit,now);}catch(...){cancel("Landing check failed; no floor teleport was sent");return;}
            if(decision.kind!=ReticleLandingDecision::Kind::Surface){
                active_=false;submitted_=decision.kind==ReticleLandingDecision::Kind::Submitted;probe_.cancel();message_=std::move(decision.message);return;
            }
        }
        if(hit->normal.z<.6f){begin_wall(*hit,*frame,now);return;}
        submit_surface(*hit);
    }
    void cancel(std::string message){
        preparing_=wall_search_=false;probe_.cancel();cleanup_message_=std::move(message);
        if(release_focus()){active_=cleanup_=false;message_=cleanup_message_;}
        else{active_=cleanup_=true;message_="Acquisition stopped; waiting for this intent's streaming-focus release. "+cleanup_message_;}
    }
private:
    CameraTargetProbe probe_;Observe observe_;std::function<bool(Vec3)> travel_;Landing landing_;
    CameraProbeFrame anchor_{};std::uint64_t deadline_{},hover_until_{};bool active_{},submitted_{};std::string message_{"Aim at solid ground while powers are equipped"};
    std::function<ReticlePreparationDecision(Vec3)> prepare_;std::function<bool()> release_;
    unsigned preparation_stage_{},preparation_updates_{};Vec3 preparation_point_{};std::uint64_t prepare_at_{};
    bool focus_owned_{},preparing_{},cleanup_{},prefetch_limit_reached_{};std::string cleanup_message_;float reach_{telekinesis_range_metres},prefetch_span_{telekinesis_range_metres};unsigned wait_ms_{300};
    bool wall_search_{},wall_floor_ready_{};unsigned wall_column_{},wall_clearance_{};CameraSurfaceHit wall_hit_{},wall_floor_{};Vec3 wall_direction_{},segment_from_{},segment_to_{};
    void submit_surface(const CameraSurfaceHit& hit){
        const Vec3 destination{hit.point.x+hit.normal.x*.35f,hit.point.y+hit.normal.y*.35f,hit.point.z+1.2f};
        active_=wall_search_=false;submitted_=true;probe_.cancel();
        // Submission is single-shot even when the transport result is unknown.
        try{message_=travel_&&travel_(destination)?"Reticle destination submitted once; collision and unfreeze checks continue":"Travel refused the destination; no automatic retry";}
        catch(...){message_="Reticle travel submission uncertain; observe existing travel status without resending";}
    }
    void begin_wall(const CameraSurfaceHit& hit,const CameraProbeFrame& frame,std::uint64_t now){
        const float horizontal=std::sqrt(hit.normal.x*hit.normal.x+hit.normal.y*hit.normal.y);
        if(horizontal<.25f){cancel("The occluding surface has no usable front face for a nearby landing search");return;}
        wall_hit_=hit;wall_direction_={hit.normal.x/horizontal,hit.normal.y/horizontal,0};
        // Always search the camera-facing side, never behind the occluding wall.
        const float facing=(frame.origin.x-hit.point.x)*wall_direction_.x+(frame.origin.y-hit.point.y)*wall_direction_.y;
        if(facing<0){wall_direction_.x=-wall_direction_.x;wall_direction_.y=-wall_direction_.y;}
        wall_search_=true;wall_floor_ready_=false;wall_column_=wall_clearance_=0;next_wall_column(frame,now);
    }
    void next_wall_column(const CameraProbeFrame& frame,std::uint64_t now){
        static constexpr std::array<float,3> offsets{1.25f,2.5f,5.f};
        if(wall_column_>=offsets.size()){cancel("No supported nearby floor or roof with clear landing space on the near side of this wall");return;}
        const float offset=offsets[wall_column_++];wall_floor_ready_=false;wall_clearance_=0;
        segment_from_={wall_hit_.point.x+wall_direction_.x*offset,wall_hit_.point.y+wall_direction_.y*offset,std::min(wall_hit_.point.z+64.f,telekinesis_world_z-1.f)};
        segment_to_={segment_from_.x,segment_from_.y,std::max(wall_hit_.point.z-128.f,-telekinesis_world_z+1.f)};
        probe_.select_surface_segment(frame,segment_from_,segment_to_,now);
        if(!probe_.pending()){cancel(probe_.message());return;}
        message_="Wall hit; checking nearby front-side floor or roof "+std::to_string(wall_column_)+"/3";
    }
    void start_clearance(const CameraProbeFrame& frame,std::uint64_t now){
        const Vec3 p{wall_floor_.point.x+wall_floor_.normal.x*.35f,wall_floor_.point.y+wall_floor_.normal.y*.35f,wall_floor_.point.z};
        // One headroom ray and two body-width cross sections. These are actual
        // bounded collision queries; floor metadata alone never proves space.
        if(wall_clearance_==0){segment_from_={p.x,p.y,p.z+.15f};segment_to_={p.x,p.y,p.z+2.5f};}
        else{const float z=p.z+(wall_clearance_<=2?.5f:1.8f);const bool x=(wall_clearance_%2)==1;
            segment_from_={p.x-(x?.45f:0.f),p.y-(x?0.f:.45f),z};segment_to_={p.x+(x?.45f:0.f),p.y+(x?0.f:.45f),z};}
        probe_.select_surface_segment(frame,segment_from_,segment_to_,now);
        if(!probe_.pending())cancel(probe_.message());
        else message_="Checking nearby landing clearance "+std::to_string(wall_clearance_+1)+"/5";
    }
    unsigned expired_retries_{};
    bool retry_expired(const CameraProbeFrame& frame,std::uint64_t now,bool segment){
        const auto& result=probe_.last_result();
        // Only an explicitly dead, guarded handle is disposable. Never
        // repeat a pending query, uncertain call, travel or seat request.
        if(expired_retries_>=2||now>=deadline_||probe_.transport_uncertain()||
           !result.observed||!result.guarded||result.status!=0||result.rejection!="invalid-handle")return false;
        ++expired_retries_;
        if(segment)probe_.select_surface_segment(frame,segment_from_,segment_to_,now);
        else probe_.select_surface(frame,now,prefetch_span_);
        if(!probe_.pending())cancel(probe_.message());
        else message_="Rechecking expired collision query ("+std::to_string(expired_retries_)+"/2)";
        return true;
    }
    void advance_wall(const CameraProbeFrame& frame,std::uint64_t now){
        const auto hit=probe_.select_surface_segment(frame,segment_from_,segment_to_,now);
        if(probe_.pending()||probe_.draining())return;
        const auto& result=probe_.last_result();
        if(retry_expired(frame,now,true))return;
        if(probe_.transport_uncertain()||!result.observed||!result.guarded||result.status!=2){cancel("Nearby landing query failed; no destination or retry through the wall was submitted");return;}
        if(result.hit==1&&!hit){cancel("Nearby landing hit failed its segment or surface contract; no query skipped this obstruction");return;}
        if(!wall_floor_ready_){
            if(!hit||hit->normal.z<.6f){if(result.hit==0||hit){next_wall_column(frame,now);return;}cancel(probe_.message());return;}
            wall_floor_=*hit;wall_floor_ready_=true;wall_clearance_=0;start_clearance(frame,now);return;
        }
        if(result.hit!=0){next_wall_column(frame,now);return;}
        if(++wall_clearance_<5){start_clearance(frame,now);return;}
        submit_surface(wall_floor_);
    }
    bool release_focus(){
        if(!focus_owned_)return true;
        try{if(release_&&release_()){focus_owned_=false;return true;}}catch(...){}return false;
    }
    void prepare_next(const CameraProbeFrame& frame,std::uint64_t now){
        const auto steps=preparation_steps();
        if(preparation_stage_>=steps||prefetch_limit_reached_){cancel("No collision surface out to "+std::to_string(static_cast<unsigned>(std::min(reach_,CameraTargetProbe::ray_distance(frame))))+" m; no endpoint teleport was sent");return;}
        const float limit=CameraTargetProbe::ray_distance(frame),distance=std::min({preparation_distances[preparation_stage_],reach_,limit});
        if(distance<.1f){cancel("Camera ray is outside supported coordinates; nothing moved");return;}
        preparation_point_={frame.origin.x+frame.direction.x*distance,frame.origin.y+frame.direction.y*distance,frame.origin.z+frame.direction.z*distance};
        // The first cast already tested the entire finite world. On a miss
        // use shorter queries through each streamed area, retaining nearer
        // occlusion instead of casting from behind an unseen obstruction.
        prefetch_span_=std::min({distance+750.f,reach_,limit});
        ++preparation_stage_;prefetch_limit_reached_=distance>=limit-.1f||distance>=reach_;
        ReticlePreparationDecision decision;
        try{decision=prepare_(preparation_point_);}catch(...){focus_owned_=true;cancel("Distant preparation outcome is uncertain; no new query or travel submitted");return;}
        if(decision.kind==ReticlePreparationDecision::Kind::Refused){cancel(decision.message.empty()?"Distant preparation is unavailable or another streaming owner is active":decision.message);return;}
        focus_owned_=true;
        if(decision.kind==ReticlePreparationDecision::Kind::Uncertain){cancel(decision.message.empty()?"Distant preparation outcome is uncertain; no new query or travel submitted":decision.message);return;}
        preparing_=true;preparation_updates_=0;prepare_at_=now+wait_ms_;
        message_="Preparing distant collision "+std::to_string(preparation_stage_)+"/"+std::to_string(steps)+" at "+std::to_string(static_cast<unsigned>(distance))+" m; no landing selected";
    }
};
}
