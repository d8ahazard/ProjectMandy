// SPDX-License-Identifier: GPL-3.0-or-later
// Read-only story-script guard. Thread layout and iterator identity follow
// PengVIn 868b0c82, crates/pengvin-runtime/src/presence.rs. The VISE (MIT)
// table stays private. See tools/prepare_mission_scripts.py.
#pragma once
#include "story_memory.hpp"
#include <algorithm>
#include <array>
#include <charconv>
#include <string_view>
#include <utility>

namespace mandy {
class MissionScripts {
public:
    using Scripts=std::array<std::uint32_t,105>;
    // Fingerprints identify the reviewed input and the 1.0.2.1 iterator.
    // They do not authorize writes. Each feature retains its own qualification.
    static std::uint64_t fingerprint(std::string_view input){
        std::uint64_t value=14695981039346656037ull;
        for(const auto c:input)value=(value^static_cast<unsigned char>(c))*1099511628211ull;
        return value;
    }
    static bool parse(std::string_view text,Scripts& scripts){
        if(text.size()!=scripts.size()*9||fingerprint(text)!=0x919229568e27cd1full)return false;
        std::uint32_t previous{};
        for(auto& script:scripts){
            const auto [end,error]=std::from_chars(text.data(),text.data()+8,script,16);
            if(error!=std::errc{}||end!=text.data()+8||text[8]!='\n'||script<=previous)return false;
            previous=script;text.remove_prefix(9);
        }
        return true;
    }
    void configure(StoryMemory memory,std::string_view text,std::function<bool()> ready){
        memory_=std::move(memory);ready_=std::move(ready);
        installed_=parse(text,scripts_)&&story_image_refusal(memory_).empty()&&iterator_matches();
    }
    bool installed()const{return installed_&&ready_;}
    bool free_play()const{
        return installed()&&ready_()&&iterator_matches()&&clear_snapshot(memory_,scripts_);
    }
    // Read one bounded snapshot. Even a paused matching mission vetoes a
    // correction. Partial scans and a changing thread table are inconclusive.
    static bool clear_snapshot(const StoryMemory& memory,std::span<const std::uint32_t> scripts){
        constexpr std::uint32_t table_rva=0x09df7858,count_rva=0x09df7860;
        constexpr std::size_t limit=1024;
        std::uint64_t table{},after{};std::uint16_t count{},remaining{};
        if(scripts.empty()||!memory.load(memory.title+table_rva,table)||table<0x10000||table>=0x800000000000ull||
           !memory.load(memory.title+count_rva,count)||!count||count>limit)return false;
        std::array<std::uint64_t,limit> entries{};
        if(!memory.read(table,entries.data(),count*sizeof(entries[0])))return false;
        bool running=false;
        for(std::size_t i=0;i<count;++i){
            const auto thread=entries[i];if(!thread)continue;
            std::array<std::uint32_t,37> info{};
            if(thread<0x10000||thread>=0x800000000000ull||!memory.load(thread+0x2b8,info))return false;
            if(!info.back())continue; // Free slot (thread ID at +0x348).
            const auto state=info[35]&0xffu;
            if(!info.front()||state>7||std::binary_search(scripts.begin(),scripts.end(),info.front()))return false;
            running|=state<4;
        }
        return running&&memory.load(memory.title+table_rva,after)&&after==table&&
               memory.load(memory.title+count_rva,remaining)&&remaining==count;
    }
private:
    bool iterator_matches()const{
        std::array<char,39> code{};
        return memory_.load(memory_.title+0x01cd35b0,code)&&fingerprint({code.data(),code.size()})==0x7468c11fed978aedull;
    }
    Scripts scripts_{};StoryMemory memory_;std::function<bool()> ready_;bool installed_{};
};
}
