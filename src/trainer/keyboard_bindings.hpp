// SPDX-License-Identifier: GPL-3.0-or-later
// Single keyboard keys for addon actions. Controller chords stay on the pad.
#pragma once
#include "power_bindings.hpp"
#include <array>
#include <cctype>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>
namespace mandy {
enum class KeyboardAction : unsigned { Grab, Throw, Pull, Near, Far, Teleport, Dash, Slam, Push, Equip, Charge, Lightning, Count };
struct KeyboardBindings {
    std::array<std::uint32_t, static_cast<unsigned>(KeyboardAction::Count)> keys{};
    static KeyboardBindings defaults(){
        KeyboardBindings out;
        const auto set=[&](KeyboardAction action,std::uint32_t key){out.keys[static_cast<unsigned>(action)]=key;};
        set(KeyboardAction::Grab,power_binding(PowerBindingId::GrabDrop).key);
        set(KeyboardAction::Throw,power_binding(PowerBindingId::ThrowPush).key);
        set(KeyboardAction::Pull,power_binding(PowerBindingId::Pull).key);
        set(KeyboardAction::Near,power_binding(PowerBindingId::Near).key);
        set(KeyboardAction::Far,power_binding(PowerBindingId::Far).key);
        set(KeyboardAction::Teleport,power_binding(PowerBindingId::Teleport).key);
        set(KeyboardAction::Dash,power_binding(PowerBindingId::Dash).key);
        set(KeyboardAction::Slam,power_binding(PowerBindingId::Slam).key);
        set(KeyboardAction::Push,power_binding(PowerBindingId::Push).key);
        set(KeyboardAction::Equip,0x71);
        set(KeyboardAction::Charge,0x7b);
        set(KeyboardAction::Lightning,power_binding(PowerBindingId::Lightning).key);
        return out;
    }
    std::uint32_t get(KeyboardAction action)const{return keys[static_cast<unsigned>(action)];}
    static std::string_view token(KeyboardAction action){
        switch(action){
        case KeyboardAction::Grab:return "grab";case KeyboardAction::Throw:return "throw";case KeyboardAction::Pull:return "pull";
        case KeyboardAction::Near:return "near";case KeyboardAction::Far:return "far";case KeyboardAction::Teleport:return "teleport";
        case KeyboardAction::Dash:return "dash";case KeyboardAction::Slam:return "slam";case KeyboardAction::Push:return "push";
        case KeyboardAction::Equip:return "equip";case KeyboardAction::Charge:return "charge";case KeyboardAction::Lightning:return "lightning";default:return {};
        }
    }
    static std::string_view action_label(KeyboardAction action,bool held){
        switch(action){
        case KeyboardAction::Grab:return held?"Drop":"Grab";
        case KeyboardAction::Throw:return held?"Throw":"Force blast";
        case KeyboardAction::Pull:return "Pull closer";
        case KeyboardAction::Near:return "Move closer";
        case KeyboardAction::Far:return "Move farther";
        case KeyboardAction::Teleport:return "Teleport";
        case KeyboardAction::Dash:return "Air dash";
        case KeyboardAction::Slam:return "Force slam";
        case KeyboardAction::Push:return "Force push";
        case KeyboardAction::Equip:return "Holster powers";
        case KeyboardAction::Charge:return "Animal charge";
        case KeyboardAction::Lightning:return "Lightning strike";
        default:return {};
        }
    }
    static bool reserved(std::uint32_t key){
        if(key>='A'&&key<='Z')return std::string_view("ABCDEFGHIJKLMPQRSTVWXZ").find(static_cast<char>(key))!=std::string_view::npos;
        switch(key){
        case 0x01:case 0x02:case 0x04:case 0x05:case 0x06:case 0x08:case 0x09:case 0x0d:case 0x10:case 0x11:case 0x12:case 0x14:
        case 0x1b:case 0x20:case 0x25:case 0x26:case 0x27:case 0x28:case 0x30:case 0x31:case 0x32:case 0x33:case 0x34:case 0x35:
        case 0x36:case 0x37:case 0x38:case 0x39:case 0x60:case 0x61:case 0x62:case 0x63:case 0x64:case 0x65:case 0x66:case 0x67:
        case 0x68:case 0x69:case 0x6b:case 0x6d:case 0x70:case 0x72:case 0x73:case 0x74:case 0x75:case 0x76:case 0x77:case 0x78:case 0x79:case 0xdb:case 0xdd:case 0xbf:
            return true;
        default:return false;
        }
    }
    static std::string key_name(std::uint32_t key){
        // Function keys F1–F11 share numeric values with lowercase letters, so
        // those names have to win. Real letter events arrive as A–Z.
        switch(key){
        case 0x21:return "PgUp";case 0x22:return "PgDn";case 0x70:return "F1";case 0x71:return "F2";case 0x72:return "F3";
        case 0x73:return "F4";case 0x74:return "F5";case 0x75:return "F6";case 0x76:return "F7";case 0x77:return "F8";
        case 0x78:return "F9";case 0x79:return "F10";case 0x7a:return "F11";case 0x7b:return "F12";
        case 0xba:return ";";case 0xbc:return ",";case 0xbe:return ".";case 0xbf:return "/";case 0xbd:return "-";
        case 0xbb:return "=";case 0xdb:return "[";case 0xdd:return "]";case 0xdc:return "\\";case 0xde:return "'";case 0xc0:return "`";
        default:break;
        }
        if(key>='A'&&key<='Z')return std::string(1,static_cast<char>(key));
        return {};
    }
    static std::uint32_t parse_key(std::string_view text){
        while(!text.empty()&&std::isspace(static_cast<unsigned char>(text.front())))text.remove_prefix(1);
        while(!text.empty()&&std::isspace(static_cast<unsigned char>(text.back())))text.remove_suffix(1);
        if(text.size()==1){
            const auto ch=static_cast<unsigned char>(text.front());
            if(ch>='a'&&ch<='z')return static_cast<std::uint32_t>(ch-'a'+'A');
            if(ch>='A'&&ch<='Z')return ch;
            switch(ch){
            case ';':return 0xba;case ',':return 0xbc;case '.':return 0xbe;case '/':return 0xbf;case '-':return 0xbd;
            case '=':return 0xbb;case '[':return 0xdb;case ']':return 0xdd;case '\\':return 0xdc;case '\'':return 0xde;case '`':return 0xc0;
            default:return 0;
            }
        }
        std::string folded(text);for(auto& ch:folded)ch=static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        if(folded=="pgup"||folded=="pageup"||folded=="page up")return 0x21;
        if(folded=="pgdn"||folded=="pagedown"||folded=="page down")return 0x22;
        if(folded.size()>=2&&folded[0]=='f'){
            int number=0;for(std::size_t i=1;i<folded.size();++i){if(folded[i]<'0'||folded[i]>'9')return 0;number=number*10+folded[i]-'0';}
            if(number>=1&&number<=12)return static_cast<std::uint32_t>(0x6f+number);
        }
        return 0;
    }
    static KeyboardAction action_from_token(std::string_view token){
        for(unsigned index=0;index<static_cast<unsigned>(KeyboardAction::Count);++index){
            const auto action=static_cast<KeyboardAction>(index);
            if(token==KeyboardBindings::token(action))return action;
        }
        return KeyboardAction::Count;
    }
    static KeyboardAction action_from_row(std::string_view id){
        constexpr std::string_view prefix="sandbox.key.";
        if(!id.starts_with(prefix))return KeyboardAction::Count;
        return action_from_token(id.substr(prefix.size()));
    }
    std::string caption(std::string_view row)const{
        const auto action=action_from_row(row);if(action==KeyboardAction::Count)return {};
        return key_name(get(action));
    }
    bool rebind(std::string_view row,std::uint32_t key,std::string& why){
        const auto action=action_from_row(row);
        if(action==KeyboardAction::Count){why="That row is not a keyboard binding";return false;}
        const auto name=key_name(key);
        if(name.empty()){why="That key cannot be shown on the hint. Pick a letter, function key, or punctuation key." ;return false;}
        if(reserved(key)){why=name+" stays with the game. F opens doors, and movement, combat, and menu keys are unchanged.";return false;}
        for(unsigned index=0;index<keys.size();++index)if(keys[index]==key&&static_cast<KeyboardAction>(index)!=action){why=name+" is already "+std::string(action_label(static_cast<KeyboardAction>(index),false));return false;}
        keys[static_cast<unsigned>(action)]=key;
        why=std::string(action_label(action,false))+" is now "+name;
        return true;
    }
    bool load(const std::filesystem::path& path){
        std::ifstream in(path);
        return load_stream(in);
    }
    bool load_stream(std::istream& in){
        if(!in)return false;
        auto next=*this;std::string line;
        // Pre-lightning profiles may already use backslash. Preserve those
        // assignments and select an unused default only after loading them.
        auto& lightning=next.keys[static_cast<unsigned>(KeyboardAction::Lightning)];
        const auto preferred=lightning;
        lightning=0;
        while(std::getline(in,line)){
            const auto split=line.find('=');if(split==std::string::npos)continue;
            const auto action=action_from_token(std::string_view(line).substr(0,split));if(action==KeyboardAction::Count)continue;
            const auto key=parse_key(std::string_view(line).substr(split+1));if(!key||key_name(key).empty()||reserved(key))continue;
            bool used=false;for(unsigned index=0;index<next.keys.size();++index)if(next.keys[index]==key&&static_cast<KeyboardAction>(index)!=action)used=true;
            if(!used)next.keys[static_cast<unsigned>(action)]=key;
        }
        if(!lightning){
            for(const auto key:{preferred,0xdcu,0xbeu,0xbcu,0xbdu,0xbbu,0xc0u}){
                bool used=false;
                for(const auto bound:next.keys)if(bound==key)used=true;
                if(!used&&!reserved(key)){lightning=key;break;}
            }
        }
        *this=next;return true;
    }
    bool save(const std::filesystem::path& path)const{
        std::ofstream out(path,std::ios::trunc);if(!out)return false;
        out<<"# Project Mandy keyboard keys. One unused key each. Controller chords are unchanged.\n";
        for(unsigned index=0;index<keys.size();++index){
            const auto action=static_cast<KeyboardAction>(index);
            out<<token(action)<<'='<<key_name(get(action))<<'\n';
        }
        return static_cast<bool>(out);
    }
};
}
