// SPDX-License-Identifier: GPL-3.0-or-later
#include "../src/trainer/camera_aim.hpp"
#include <iostream>
#include <stdexcept>
#include <vector>
using namespace mandy;
namespace {
unsigned checks{};void check(bool value,const char* why){++checks;if(!value)throw std::runtime_error(why);}
struct Port final:NativePort {
    Entity actor{1,2};std::uint64_t model{100};Vec3 position{},origin{},rotation{};
    float relative_yaw{},relative_pitch{};unsigned requests{},reads{};std::vector<std::uint64_t> args;
    bool apply{true},read_failed{},gameplay{true},idle{};NativeCallState outcome{NativeCallState::Returned};
    bool available(std::string_view)const override{return true;}
    Slots call(std::string_view name,std::initializer_list<std::uint64_t> input)override{
        ++reads;const std::vector<std::uint64_t>a(input);Slots out{};
        if(name=="PLAYER_PED_ID")std::memcpy(out.data(),&actor,16);
        else if(name=="DOES_ENTITY_EXIST")out[0]=1;
        else if(name=="GET_ENTITY_MODEL")out[0]=model;
        else if(name=="GET_ENTITY_COORDS")std::memcpy(out.data(),&position,sizeof(position));
        else if(name=="GET_FINAL_RENDERED_CAM_COORD")std::memcpy(out.data(),&origin,sizeof(origin));
        else if(name=="GET_FINAL_RENDERED_CAM_ROT"){check(a.size()==1&&a[0]==2,"rendered rotation uses qualified order2");std::memcpy(out.data(),&rotation,sizeof(rotation));}
        else if(name=="GET_GAMEPLAY_CAM_RELATIVE_HEADING")out[0]=fslot(relative_yaw);
        else if(name=="GET_GAMEPLAY_CAM_RELATIVE_PITCH")out[0]=fslot(relative_pitch);
        else if(name=="IS_GAMEPLAY_CAM_RENDERING")out[0]=gameplay;
        else if(name=="IS_CINEMATIC_IDLE_CAM_RENDERING")out[0]=idle;
        else throw std::runtime_error("No movement or unrelated native is permitted");return out;
    }
    NativeCallResult checked_call(std::string_view name,std::initializer_list<std::uint64_t> input)override{
        if(name!="_CUT_GAMEPLAY_CAM_TO_RELATIVE_HEADING_AND_PITCH")return read_failed?NativeCallResult{{},NativeCallState::Failed}:NativeCallResult{call(name,input),NativeCallState::Returned};
        ++requests;args.assign(input);check(args.size()==2,"combined native receives exactly two float cells");
        if(apply&&outcome!=NativeCallState::NotSubmitted){const float yaw=float_value(args[0]),pitch=float_value(args[1]);rotation.z+=yaw-relative_yaw;rotation.x+=pitch-relative_pitch;relative_yaw=yaw;relative_pitch=pitch;}
        return {{},outcome};
    }
};
CameraAimQualification ready(){return {55,true,true};}
constexpr float pi=3.14159265358979323846f;
}
int main(){try{
    {Port p;p.gameplay=false;CameraAimController aim(p,ready);check(!aim.begin({1000,0,0},0)&&!p.requests&&!aim.result().submitted,"nonrendered gameplay camera is refused before mutation");check(aim.result().observed_before&&!aim.result().gameplay_before,"refusal preserves actual mode and raw observation");}
    {Port p;p.idle=true;CameraAimController aim(p,ready);check(!aim.begin({1000,0,0},0)&&!p.requests,"idle camera is refused before mutation");}
    {Port p;CameraAimController aim(p,ready);aim.begin({1000,0,0},0);check(aim.result().observed_before&&std::abs(aim.result().requested_yaw+pi/2)<.0001f&&aim.result().call_status==NativeCallState::Returned,"exact requested radians and checked status preserved");p.gameplay=false;aim.advance(0);aim.advance(100);aim.advance(200);check(!aim.result().verified&&aim.result().observed_after&&!aim.result().gameplay_after,"aligned scripted camera cannot satisfy gameplay readback proof");}
    {Port p;CameraAimController aim(p,ready);check(aim.begin({1000,0,0},0)&&p.requests==1,"explicit target submits one camera request");check(std::abs(float_value(p.args[0])+pi/2)<.0001f&&float_value(p.args[1])==0,"eastward target uses negative quarter-turn radians without degree guessing");check(!aim.begin({0,1000,0},1)&&p.requests==1,"pending camera request cannot be resent");aim.advance(0);aim.advance(100);check(!aim.result().verified&&aim.active(),"two fresh alignments cannot authorize reticle acceptance");aim.advance(200);check(aim.result().verified&&!aim.active()&&aim.ready_for_reticle()&&p.requests==1,"three matching rendered poses authorize a fresh reticle check, not a coordinate move");p.rotation.z+=.1f;check(!aim.ready_for_reticle()&&!aim.result().verified&&p.requests==1,"changed rendered aim invalidates the proof without correcting it automatically");}
    {Port p;p.rotation.x=.2f;p.relative_pitch=.1f;CameraAimController aim(p,ready);check(aim.begin({0,1000,1000},0),"elevated target can prepare aim");check(std::abs(float_value(p.args[1])-(pi/4-.1f))<.0001f,"pitch delta uses native radians plus existing relative pitch");aim.advance(0);aim.advance(100);aim.advance(200);check(aim.result().verified,"elevated rendered direction is verified from actual pose");}
    {Port p;p.rotation.z=pi-.1f;CameraAimController aim(p,ready);const float yaw=-pi+.1f;check(aim.begin({-std::sin(yaw)*1000,std::cos(yaw)*1000,0},0)&&std::abs(float_value(p.args[0])-.2f)<.0001f,"crossing the yaw wrap chooses the short relative turn");}
    {Port p;CameraAimController aim(p,ready);check(!aim.begin({0,0,1000},0)&&p.requests==0,"vertical target outside conservative pitch policy does not submit");check(!aim.begin({1,2,3},0)&&p.requests==0,"close target refuses the diagnostic long-range aim path");const auto before=p.reads;check(!aim.begin({NAN,1000,0},0)&&p.reads==before&&p.requests==0,"nonfinite target is refused before another observation");}
    {Port p;CameraAimController aim(p,[]{return CameraAimQualification{55,false,true};});check(!aim.begin({1000,0,0},0)&&p.requests==0&&p.reads==0,"missing process qualification does no native work");}
    {Port p;p.read_failed=true;CameraAimController aim(p,ready);check(!aim.begin({1000,0,0},0)&&p.requests==0,"failed getter cannot manufacture a usable camera pose");}
    {Port p;p.outcome=NativeCallState::NotSubmitted;CameraAimController aim(p,ready);check(!aim.begin({1000,0,0},0)&&!aim.active()&&!aim.result().submitted&&p.requests==1,"known unsubmitted cut is not a pending camera mutation");}
    {Port p;p.apply=false;CameraAimController aim(p,ready);aim.begin({1000,0,0},0);aim.advance(0);aim.advance(100);aim.advance(3000);check(!aim.active()&&!aim.result().verified&&!aim.result().ok&&p.requests==1,"returned setter with repeated mismatching actual pose fails boundedly without re-aiming");}
    {Port p;p.apply=false;p.outcome=NativeCallState::Failed;CameraAimController aim(p,ready);aim.begin({1000,0,0},0);aim.advance(3000);check(aim.active()&&!aim.begin({0,1000,0},3001)&&p.requests==1,"unknown cut outcome remains pending beyond deadline without replay");p.rotation.z=-pi/2;aim.advance(3100);aim.advance(3200);aim.advance(3300);check(aim.result().verified&&!aim.active()&&p.requests==1,"late rendered alignment reconciles the same unknown cut");}
    {Port p;p.outcome=NativeCallState::Failed;CameraAimController aim(p,ready);aim.begin({1000,0,0},0);aim.cancel();aim.advance(0,false);check(aim.active()&&!aim.result().verified,"cancelled submitted aim waits while gameplay observation is withheld");aim.advance(100);aim.advance(200);aim.advance(300);check(aim.result().verified&&p.requests==1,"cancellation can reconcile read-only without an angle restore or second cut");}
    {Port p;p.apply=false;p.outcome=NativeCallState::Failed;CameraAimController aim(p,ready);aim.begin({1000,0,0},0);p.actor={8,9};aim.advance(100);check(!aim.active()&&!aim.result().verified&&p.requests==1,"actor handoff abandons only the old camera observation, without retargeting");}
    {Port p;CameraAimController aim(p,ready);aim.begin({1000,0,0},0);p.position.x=1;aim.advance(100);check(!aim.active()&&!aim.result().verified&&p.requests==1,"player movement cannot become a repeatable fixed-scene aim proof");}
    {Port p;CameraAimController aim(p,ready);aim.begin({1000,0,0},0);p.read_failed=true;aim.advance(3000);check(aim.active()&&!aim.result().verified,"temporary readback failure is not false completion");p.read_failed=false;aim.advance(3100);aim.advance(3200);aim.advance(3300);check(aim.result().verified&&p.requests==1,"fresh readbacks can reconcile after temporary getter failure");}
    std::cout<<checks<<" camera aim checks passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
