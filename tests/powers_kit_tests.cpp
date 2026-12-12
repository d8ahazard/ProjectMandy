#include "../src/trainer/powers_kit.hpp"
#include "../src/trainer/sandbox_motion.hpp"
#include "../src/trainer/native_control_hints.hpp"
#include <iostream>
#include <map>
#include <stdexcept>
namespace {
using namespace mandy;unsigned checks{};void check(bool pass,const char* why){++checks;if(!pass)throw std::runtime_error(why);}
struct Port:NativePort{
    Entity actor{1,2};std::uint64_t model{3};bool exists=true,human=true;std::map<std::string,unsigned> calls;std::string failed;
    bool available(std::string_view)const override{return true;}
    NativeCallResult checked_call(std::string_view name,std::initializer_list<std::uint64_t> args)override{auto result=NativePort::checked_call(name,args);if(name==failed)result.state=NativeCallState::Failed;return result;}
    Slots call(std::string_view name,std::initializer_list<std::uint64_t>)override{++calls[std::string(name)];Slots slots{};if(name=="PLAYER_PED_ID")std::memcpy(slots.data(),&actor,sizeof(actor));else if(name=="GET_ENTITY_MODEL")slots[0]=model;else if(name=="DOES_ENTITY_EXIST")slots[0]=exists;else if(name=="IS_PED_HUMAN")slots[0]=human;return slots;}
};
void ownership(){
    OwnedPowerToggle jump;check(jump.update(true,true,false)==true&&jump.owned(),"F2 owns and enables a previously disabled supported setting");
    check(!jump.update(true,true,true),"owned enabled setting is not written every frame");
    check(jump.update(false,true,true)==false&&!jump.owned(),"holster restores originally disabled setting");
    OwnedPowerToggle dash;check(!dash.update(true,true,true)&&dash.owned(),"F2 captures an already enabled setting without rewriting it");
    check(!dash.update(false,true,true)&&!dash.owned(),"pre-existing enabled dash stays enabled after holster");
    check(!dash.update(true,false,true)&&!dash.owned(),"unqualified setting is never acquired or disabled");
    jump.update(true,true,false);check(!jump.update(true,true,false),"manual disable during kit ownership is not polled over");
    check(!jump.update(false,true,false),"manual disabled state already matches original state on release");
}
void body_support(){
    Port port;HumanJumpSupport support;PowerIdentity actor{port.actor,3,4,true};
    check(!support.observe(port,actor,false,0)&&port.calls.empty(),"inactive or unqualified body support does no native work");
    port.exists=false;check(!support.observe(port,actor,true,1)&&port.calls["IS_PED_HUMAN"]==0,"missing entity cannot use original getter's true fallback");
    port.exists=true;check(support.observe(port,actor,true,251),"fresh existing human supports qualified automatic jump boost");const auto calls=port.calls;
    check(support.observe(port,actor,true,252)&&port.calls==calls,"unchanged human body reuses bounded read-only support cache");
    ++port.model;actor.model=port.model;port.human=false;check(!support.observe(port,actor,true,253),"new animal body invalidates cache immediately and never receives automatic human boost");
    port.human=true;port.failed="IS_PED_HUMAN";check(!support.observe(port,actor,true,503),"failed getter status cannot borrow true return slots");
    const auto before=port.calls;check(!support.observe(port,std::nullopt,false,504)&&port.calls==before,"holster clears cached body support without native reads");
}
void handoff(){
    const PowerIdentity actor{{1,2},3,4,true};HeldPowerHandoff handoff;
    check(handoff.begin(SandboxHotkeys::ForceSlam,actor,0),"held target follow-up captures one exact actor and command");
    check(!handoff.begin(SandboxHotkeys::ReticleTeleport,actor,1),"second request cannot overwrite a pending power");
    check(!handoff.poll(100,actor,true,true)&&handoff.pending(),"owned target cleanup must finish before dispatch");
    check(handoff.poll(101,actor,true,false)==SandboxHotkeys::ForceSlam&&!handoff.pending(),"clean release dispatches the original command exactly once");
    check(!handoff.poll(102,actor,true,false),"completed handoff cannot replay its command");
    handoff.begin(SandboxHotkeys::ForcePush,actor,200);auto changed=actor;++changed.entity.hi;
    check(!handoff.poll(201,changed,true,false)&&!handoff.pending(),"actor generation change cancels follow-up before dispatch");
    handoff.begin(SandboxHotkeys::ReticleTeleport,actor,300);check(!handoff.poll(10300,actor,true,false)&&!handoff.pending(),"uncertain cleanup deadline means no action, never resend");
    handoff.begin(SandboxHotkeys::ForcePush,actor,10400);check(!handoff.poll(10401,actor,false,false)&&!handoff.pending(),"focus loss or menu input cancels pending follow-up");
}
void readable_contract(){
    for(const auto& binding:power_bindings){
        check(!power_control_name(binding.id,false).empty()&&!power_control_name(binding.id,true).empty(),"all shared controls have readable labels in both contexts");
        check(!power_pad_chord(binding.id).empty(),"every displayed control exposes its controller chord");
        check(power_input_ready(binding.id,true,true,true,true,false),"qualified foreground held context admits each shared input");
        check(!power_input_ready(binding.id,true,true,false,true,false),"readable status never claims input while focus/menu ownership is absent");
        check(!power_input_ready(binding.id,true,true,true,false,false),"readable status does not borrow an unqualified capability");
        check(!power_input_ready(binding.id,true,true,true,true,true),"owned cleanup keeps follow-up input unavailable");
    }
    check(!power_context_ready(PowerBindingId::Pull,false)&&!power_context_ready(PowerBindingId::Near,false)&&!power_context_ready(PowerBindingId::Far,false),"distance and pull require a held subject");
    check(power_pad_chord(PowerBindingId::Slam)=="RB + X"&&power_binding(PowerBindingId::Slam).buttons==(SandboxHotkeys::PadRB|SandboxHotkeys::PadX),"Slam description is its real dispatcher chord");
    check(power_control_name(PowerBindingId::ThrowPush,true)=="Throw target"&&power_control_name(PowerBindingId::ThrowPush,false)=="Force push","same face button describes its actual held versus idle behavior");
    check(power_keyboard_alias(PowerBindingId::Teleport)=="F11"&&power_keyboard_alias(PowerBindingId::Dash)=="Y"&&power_keyboard_alias(PowerBindingId::Slam)==";"&&power_keyboard_alias(PowerBindingId::Push)=="'","keyboard aliases are the single keys the hints show");
}
void physical_dispatch(){
    for(const auto id:{PowerBindingId::Teleport,PowerBindingId::Dash,PowerBindingId::Slam,PowerBindingId::Push,PowerBindingId::Jump}){
        SandboxHotkeys router;router.set_armed(true);router.native_jump_enabled(true);SandboxHotkeys::PadButtons raw{};raw[0]=power_binding(id).buttons;
        const auto owned=router.pads(raw);const auto expected=id==PowerBindingId::Teleport?SandboxHotkeys::ReticleTeleport:id==PowerBindingId::Dash?SandboxHotkeys::Dash:id==PowerBindingId::Slam?SandboxHotkeys::ForceSlam:id==PowerBindingId::Push?SandboxHotkeys::ForcePush:SandboxHotkeys::NativeJump;
        check(router.take()==expected,"every shared native chord routes to its matching actual command");
        check(owned[0]==(id==PowerBindingId::Jump?SandboxHotkeys::PadLB:raw[0]),"only explicit jump chord passes A to original game while owning its modifier");
        router.pads(raw);check(router.take()==SandboxHotkeys::None,"held powers chord cannot repeat");
    }
    for(const auto first:{SandboxHotkeys::PadA,SandboxHotkeys::PadLB}){
        SandboxHotkeys router;router.set_armed(true);router.native_jump_enabled(true);SandboxHotkeys::PadButtons raw{};raw[0]=first;router.pads(raw);raw[0]=power_binding(PowerBindingId::Jump).buttons;const auto owned=router.pads(raw);
        check(router.take()==SandboxHotkeys::NativeJump&&owned[0]==SandboxHotkeys::PadLB,"staggered jump replaces only its constituent grab and reaches title A");
    }
    SandboxHotkeys router;router.set_armed(true);router.native_jump_enabled(true);SandboxHotkeys::PadButtons raw{};raw[0]=SandboxHotkeys::PadA;
    check(router.pads(raw)[0]==0&&router.take()==SandboxHotkeys::None,"normal A jump is never consumed or routed to Grab");
    raw[0]|=SandboxHotkeys::PadLB;check(router.pads(raw)[0]==SandboxHotkeys::PadLB&&router.take()==SandboxHotkeys::NativeJump,"jump modifier after consumed grab still passes original A");
    router.configure(true,false);router.pads(raw,false);router.configure(true,true);check(router.pads(raw)[0]==SandboxHotkeys::PadLB&&router.take()==SandboxHotkeys::None,"menu quarantine owns only the modifier and never normal A");
    raw={};router.pads(raw);raw[0]=power_binding(PowerBindingId::Jump).buttons;check(router.pads(raw)[0]==SandboxHotkeys::PadLB,"physical release rearms normal jump passthrough");
    raw[0]|=SandboxHotkeys::PadX;check((router.pads(raw)[0]&SandboxHotkeys::PadA)==0,"even another power chord never owns normal A");
    for(const auto first:{SandboxHotkeys::PadY,SandboxHotkeys::PadRB}){
        SandboxHotkeys pull;pull.set_armed(true);SandboxHotkeys::PadButtons values{};values[0]=first;pull.pads(values);values[0]=SandboxHotkeys::PadRB|SandboxHotkeys::PadY;pull.pads(values);
        check(pull.take()==SandboxHotkeys::PullNear&&pull.distance_axis()==0,"either pull chord order upgrades only its own unconsumed Y grab and suppresses distance");
        pull.pads(values);check(pull.take()==SandboxHotkeys::None,"held RB+Y cannot repeat pull or fall through to grab");
        pull.pads(values,false);pull.configure(true,true);pull.pads(values);check(pull.take()==SandboxHotkeys::None,"held pull stays quarantined through menu ownership");
    }
    SandboxHotkeys grab;grab.set_armed(true);SandboxHotkeys::PadButtons values{};values[0]=SandboxHotkeys::PadY;
    check(grab.pads(values)[0]==SandboxHotkeys::PadY&&grab.take()==SandboxHotkeys::HoldRelease,"Y is now the owned grab/drop button");
    const auto held=select_hints(default_hint_profile(),hint_bit(HintFlag::Equipped)|hint_bit(HintFlag::Holding)|hint_bit(HintFlag::DashReady),0xffffffffu,4).specs;
    check(held.size()==NativeGameplayPrompts::contextual_capacity,"held powers fill the engine's four-slot contextual list and never overflow it");
    for(const auto& spec:held){bool dispatched=false;for(const auto& binding:power_bindings)dispatched|=spec.action==static_cast<std::uint32_t>(engine_hash(binding.native))&&spec.additional_actions[0]==(binding.extra.empty()?0u:static_cast<std::uint32_t>(engine_hash(binding.extra)));check(dispatched,"every shown power hint is the chord that dispatches a power");}
}
}
int main(){try{ownership();body_support();handoff();physical_dispatch();readable_contract();std::cout<<checks<<" powers kit CPU checks passed\n";return 0;}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
