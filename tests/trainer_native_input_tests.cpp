#include "../src/trainer/native_trainer_input.hpp"
#include <iostream>
#include <stdexcept>
using namespace mandy;
int main(){try{
    unsigned checks{},keys{};std::string search;
    auto check=[&](bool value,const char* message){++checks;if(!value)throw std::runtime_error(message);};
    NativeTrainerInput input;
    check(!input.selective_capture(),"closed native menu has no selective lease");
    input.keyboard(0x73,true,10);check(input.take_toggle(),"F4 available while gameplay script is paused");
    input.keyboard(0x73,true,11);check(!input.take_toggle(),"held F4 cannot reopen after close");
    check(input.blocks_game(12),"opening press captured before frontend exists");
    input.keyboard(0x73,false,20);check(input.blocks_game(21),"F4 release grace retained");
    input.poll(true,30,keys,search);input.keyboard(0x28,true,31);input.poll(true,32,keys,search);check(keys==MenuDown,"paused owner receives navigation without script drain");
    check(input.selective_capture(),"visible native page selectively captures owned controls");
    input.keyboard('Q',true,33);input.keyboard(0x09,true,33);input.poll(true,34,keys,search);
    check(keys==0&&input.selective_capture(),"Q and Tab remain stock category keys, not addon actions");
    input.keyboard('Q',false,35);input.keyboard(0x09,false,35);
    input.poll(false,40,keys,search);check(input.blocks_game(200),"closing while direction held retains ownership");
    check(!input.selective_capture(),"leaving native page restores full release drain rather than selective navigation");
    input.keyboard(0x28,false,201);check(!input.blocks_game(202),"released direction returns ownership");
    input.poll(true,210,keys,search);input.keyboard(0xbf,true,211);auto flags=input.poll(true,212,keys,search);check((flags&NativeInputEditing)&&!keys,"search begins on native owner");
    check(!input.selective_capture(),"search retains full capture so Q types instead of changing category");
    input.keyboard('R',true,213);input.keyboard('R',false,214);input.keyboard('P',true,215);input.keyboard('P',false,216);input.keyboard('G',true,217);input.keyboard('G',false,218);
    flags=input.poll(true,219,keys,search);check(search=="rpg"&&(flags&NativeInputChanged)&&!keys,"search text never leaks into menu shortcuts");
    input.keyboard(0x0d,true,220);flags=input.poll(true,221,keys,search);check((flags&NativeInputSubmitted)&&!(flags&NativeInputEditing)&&!keys,"Enter submits search without activating weapon");
    input.keyboard(0x0d,false,222);input.keyboard(0x73,true,223);check(input.take_toggle(),"F4 closes from search/native pane");
    input.keyboard(0x20,true,224);input.poll(true,225,keys,search);check(keys==MenuSelect,"Space selects the same owned native row as Enter");
    input.keyboard(0x20,false,226);input.keyboard(0x0d,true,226);input.poll(true,227,keys,search);check(keys==MenuSelect,"Enter retains native select semantics");
    input.keyboard(0x0d,false,228);input.keyboard(0x11,true,228);input.poll(true,229,keys,search);check(keys==MenuBack,"Ctrl matches native Back hint without reaching stock Settings");
    input.keyboard(0x11,false,230);
    input.stop();input.keyboard(0x73,false,224);input.keyboard(0x73,true,225);check(!input.take_toggle()&&!input.blocks_game(225),"late callbacks cannot reclaim stopped input");
    std::cout<<checks<<" native paused input checks passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
