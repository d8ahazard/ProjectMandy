// Paused-native-menu input. No Trainer, game native, filesystem or renderer.
#pragma once
#include "menu_input.hpp"
#include <algorithm>
#include <cstring>

namespace mandy {
enum NativeInputResult : unsigned {NativeInputReady=1,NativeInputChanged=2,NativeInputEditing=4,NativeInputSubmitted=8,NativeInputCancelled=16};
class NativeTrainerInput {
public:
    void keyboard(std::uint32_t key,bool down,std::uint64_t now){
        if(stopped_)return;
        if(key==0x73){
            if(down){if(!toggle_held_.exchange(true)){search_.end();toggle_.store(true);}}
            else{toggle_held_=false;toggle_release_=now+150;}
            return;
        }
        if(search_.active()&&search_.keyboard(key,down)){if(!down)keys_.keyboard(key,false,now);return;}
        keys_.keyboard(key,down,now);
    }
    bool take_toggle(){return !stopped_&&toggle_.exchange(false);}
    unsigned poll(bool open,std::uint64_t now,unsigned& keys,std::string& search){
        keys=0;if(stopped_)return 0;
        open_.store(open);keys_.show(open,now);if(!open){search_.end();return NativeInputReady;}
        keys=keys_.take(now)&~MenuToggle;
        if((keys&MenuSearch)&&!search_.active())search_.begin(search);
        keys&=~MenuSearch;
        auto update=search_.take();unsigned result=NativeInputReady;
        if(update.changed){search=update.text;result|=NativeInputChanged;}
        if(update.submitted){search=update.text;result|=NativeInputSubmitted;search_.end();}
        if(update.cancelled){result|=NativeInputCancelled;search_.end();}
        if(search_.active()){result|=NativeInputEditing;keys=0;}
        return result;
    }
    bool blocks_game(std::uint64_t now)const{return !stopped_&&(keys_.blocks_game(now)||toggle_held_||now<toggle_release_);}
    // Native Settings owns category Q/E/Tab and controller bumpers. While the
    // shared page is visible, the host filters only our row controls. Search,
    // transitions and held-key release retain the existing full capture lease.
    bool selective_capture()const{return !stopped_&&open_&&!search_.active();}
    bool open()const{return !stopped_&&open_;}
    void stop(){stopped_=true;toggle_=false;toggle_held_=false;keys_.reset();search_.end();open_=false;}
private:
    MenuInput keys_;MenuTextInput search_;
    std::atomic<bool> stopped_{},toggle_{},toggle_held_{},open_{};
    std::atomic<std::uint64_t> toggle_release_{};
};
}
