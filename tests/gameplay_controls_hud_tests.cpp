#include "../src/trainer/gameplay_controls_hud.hpp"
#include "../src/trainer/native_gameplay_prompts.hpp"
#include <iostream>
#include <map>
#include <stdexcept>
using namespace mandy;
struct PromptFixture final:NativePort {
 unsigned begun{},deleted{},calls{};bool accept=true,delete_completes=true;std::map<unsigned,bool> handles;
 std::map<unsigned,const char*> text;
 bool available(std::string_view)const override{return true;}
 Slots call(std::string_view name,std::initializer_list<std::uint64_t> raw)override{
  ++calls;const std::vector<std::uint64_t> args(raw);
  if(name=="_UI_PROMPT_REGISTER_BEGIN"){const auto h=++begun;handles[h]=accept;return {h};}
  if(name=="_UI_PROMPT_IS_VALID")return {handles[static_cast<unsigned>(args[0])]?1ull:0ull};
  if(name=="_UI_PROMPT_DELETE"){++deleted;if(delete_completes)handles[static_cast<unsigned>(args[0])]=false;}
  if(name=="fixture.text")text[static_cast<unsigned>(args[0])]=reinterpret_cast<const char*>(args[1]);
  return {};
 }
};
int main(){
 unsigned n{};auto check=[&](bool b){++n;if(!b)throw std::runtime_error("HUD/prompt contract "+std::to_string(n));};
 GameplayControlsHud s;
 check(gameplay_controls_hud(s).front().find("F2")!=std::string::npos);
 auto hints=gameplay_control_hints(s);check(hints.count==2);check(hints.controls()[0].key=="F2");
 s.equipped=true;hints=gameplay_control_hints(s);check(hints.count==3);
 check(hints.controls()[0].key=="O"&&hints.controls()[0].label=="Grab");
 check(hints.controls()[1].key=="U"&&hints.controls()[1].label=="Force blast");
 s.held=true;hints=gameplay_control_hints(s);check(hints.count==5);
 check(hints.controls()[0].label=="Drop");check(hints.controls()[1].label=="Throw");
 check(hints.controls()[2].key=="N");check(hints.controls()[3].key=="PgUp / PgDn");check(hints.controls()[4].key=="F2");
 for(std::size_t i=0;i<hints.count;++i){const auto p=gameplay_control_placement(hints.controls()[i],i,hints.count);check(p.x>.5f&&p.x+p.key_width<.97f&&p.y>.75f&&p.y<.95f);}
 s.gamepad=true;hints=gameplay_control_hints(s);check(hints.gamepad);check(hints.controls()[0].key=="A");
 check(hints.controls()[1].key=="X");check(hints.controls()[2].key=="Y");check(hints.controls()[3].key=="LB / RB");check(hints.controls()[4].key=="B");
 s.pending=true;check(gameplay_control_hints(s).status=="Preparing target...");
 s.animal=true;s.animal_attack_verified=true;check(gameplay_control_hints(s).count==5);
 check(powers_reticle_color(PowersReticleState::Neutral).a<1);check(powers_reticle_color(PowersReticleState::Valid).g==1);
 check(powers_reticle_color(PowersReticleState::Held).b==1);check(powers_reticle_color(PowersReticleState::Pending).r==1);
 PromptFixture fixture;NativeGameplayPrompts prompts(fixture);
 const NativeGameplayPromptOwner owner{1,2,3,4};
 NativeGameplayPromptContract contract{true,true,true,true,false,"fixture.text"};
 const std::vector<NativeGameplayPromptSpec> wanted{{11,"Grab"},{12,"Blast"}};
 check(!prompts.synchronize(owner,contract,wanted,true,true));check(fixture.calls==0);
 contract.placement=true;
 check(prompts.synchronize(owner,contract,wanted,true,true));check(prompts.visible());check(fixture.begun==2);
 check(std::string(fixture.text[1])=="Grab");check(std::string(fixture.text[2])=="Blast");
 const auto calls=fixture.calls;check(prompts.synchronize(owner,contract,wanted,true,true));check(fixture.calls==calls);
 check(!prompts.synchronize(owner,contract,wanted,true,false));check(fixture.calls==calls);check(prompts.cleanup_pending());
 check(!prompts.synchronize(owner,contract,wanted,false,true));check(fixture.deleted==2);check(!prompts.cleanup_pending());
 check(prompts.synchronize(owner,contract,wanted,true,true));check(fixture.begun==4);
 fixture.delete_completes=false;check(!prompts.clear(true));const auto deleted=fixture.deleted;
 check(!prompts.clear(true));check(fixture.deleted==deleted);
 check(!prompts.synchronize({1,7,8,9},contract,wanted,true,true));check(fixture.begun==4);
 check(std::string(fixture.text[3])=="Grab");
 for(auto& item:fixture.handles)item.second=false;
 check(prompts.clear(true));check(!prompts.cleanup_pending());
 fixture.accept=false;check(!prompts.synchronize(owner,contract,wanted,true,true));const auto begun=fixture.begun;
 check(!prompts.synchronize(owner,contract,wanted,true,true));check(fixture.begun==begun);
 check(prompts.clear(true));
 check(!prompts.synchronize(owner,contract,{{0,"Invalid"}},true,true));check(fixture.begun==begun);
 PromptFixture unclean;const char* retained{};
 {NativeGameplayPrompts leaving(unclean);check(leaving.synchronize(owner,contract,wanted,true,true));retained=unclean.text[1];check(!leaving.clear(false));}
 check(std::string(retained)=="Grab"); // uncertain teardown cannot dangle engine text
 std::cout<<n<<" HUD and native-prompt CPU checks passed\n";
}
