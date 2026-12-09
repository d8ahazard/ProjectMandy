// SPDX-License-Identifier: GPL-3.0-or-later
// ModelKeyOf adapted from ScriptHook VI trainer_models.hpp, GPL-3.0-or-later.
// Copyright (C) 2026 the ScriptHook VI contributors; donor bfb9a3e3b48bc6299fcce8296d1768f9ef941de9.
// No generated model/name tables. ProjectMandy adds strict private JSON input.
#pragma once
#include "json.hpp"
#include <algorithm>
#include <charconv>
#include <cstdint>
#include <set>
#include <string_view>
#include <vector>
namespace mandy {
constexpr std::uint64_t user_model_key(std::string_view s){
    constexpr std::uint64_t c1=0x87c37b91114253d5ull,c2=0x4cf5ad432745937full;
    auto rot=[](std::uint64_t x,int r){return (x<<r)|(x>>(64-r));};
    auto mix=[](std::uint64_t x){x^=x>>33;x*=0xff51afd7ed558ccdull;x^=x>>33;x*=0xc4ceb9fe1a85ec53ull;return x^(x>>33);};
    auto load=[&](std::size_t at,std::size_t n){std::uint64_t v{};for(std::size_t i=0;i<n;++i){auto ch=static_cast<unsigned char>(s[at+i]);if(ch>='A'&&ch<='Z')ch=static_cast<unsigned char>(ch+32);v|=std::uint64_t{ch}<<(8*i);}return v;};
    std::uint64_t h1{},h2{};const auto n=s.size(),blocks=n/16;
    for(std::size_t b=0;b<blocks;++b){auto k1=load(b*16,8),k2=load(b*16+8,8);k1*=c1;k1=rot(k1,31);k1*=c2;h1^=k1;h1=rot(h1,27);h1+=h2;h1=h1*5+0x52dce729;k2*=c2;k2=rot(k2,33);k2*=c1;h2^=k2;h2=rot(h2,31);h2+=h1;h2=h2*5+0x38495ab5;}
    const auto tail=blocks*16,left=n-tail;if(left>8){auto k2=load(tail+8,left-8);k2*=c2;k2=rot(k2,33);k2*=c1;h2^=k2;}
    if(left){auto k1=load(tail,left<8?left:8);k1*=c1;k1=rot(k1,31);k1*=c2;h1^=k1;}
    h1^=n;h2^=n;h1+=h2;h2+=h1;h1=mix(h1);h2=mix(h2);return h1+h2;
}
struct UserModel {std::string kind,label;std::uint64_t key{};std::string category;std::string family_id,family_label,variant_label;std::string spawn_blocked_reason;};
// Display-only suggestions resolve against supplied metadata, never game keys.
inline bool suggested_model_favorite(const UserModel& model){
    if(model.kind!="ped")return false;if(model.category=="Animals / Cats"||model.category.starts_with("Animals / Cats /")||model.category=="Animals / Mammals / Cats"||model.category.starts_with("Animals / Mammals / Cats /"))return true;std::string label=model.label+" "+model.family_label;
    std::transform(label.begin(),label.end(),label.begin(),[](unsigned char c){return static_cast<char>(c>='A'&&c<='Z'?c+32:c);});
    for(const std::string_view name:{"raccoon","labrador","cat","bald eagle","wolf","bear","bigfoot","skunk ape"}){
        auto at=label.find(name);while(at!=std::string::npos){
            const auto letter=[](char c){return c>='a'&&c<='z';};
            if((at==0||!letter(label[at-1]))&&(at+name.size()==label.size()||!letter(label[at+name.size()])))return true;
            at=label.find(name,at+1);
        }
    }return false;
}
inline std::vector<UserModel> parse_user_models(const json::Value& document){
    const auto* version=document.get("version"),*schema=document.get("schema"),*items=document.get("models");
    if(!version||version->number()!=1||!schema||schema->text()!="ProjectMandy.UserModels"||!items)throw std::runtime_error("User model file schema differs");
    const auto* rows=std::get_if<json::Value::Array>(&items->data);if(!rows||rows->size()>4096)throw std::runtime_error("User model list exceeds4096 entries");
    std::vector<UserModel> output;std::set<std::pair<std::string,std::uint64_t>> seen;
    for(const auto& row:*rows){auto text=[&](const char* name){const auto* value=row.get(name);return value?value->text():std::string{};};UserModel model{text("kind"),text("label"),0};
        if(model.kind!="ped"&&model.kind!="object"&&model.kind!="vehicle")throw std::runtime_error("Choose ped, object or vehicle model kind");
        const auto key=text("key"),name=text("name");if(!key.empty()){
            if(!name.empty()||key.size()<11||key.size()>18||!key.starts_with("0x"))throw std::runtime_error("Use one full64-bit model key or model name; short hashes are ambiguous");
            const auto converted=std::from_chars(key.data()+2,key.data()+key.size(),model.key,16);if(converted.ec!=std::errc{}||converted.ptr!=key.data()+key.size()||!model.key)throw std::runtime_error("Full model key is invalid");
        }else{
            if(name.empty()||name.size()>128)throw std::runtime_error("Model name is missing or too long");
            for(const unsigned char ch:name)if(!((ch>='a'&&ch<='z')||(ch>='A'&&ch<='Z')||(ch>='0'&&ch<='9')||ch=='_'))throw std::runtime_error("Use an exact ASCII model name");
            model.key=user_model_key(name);if(model.label.empty())model.label=name;
        }
        model.category=text("category");if(model.category.size()>96||std::any_of(model.category.begin(),model.category.end(),[](unsigned char c){return c<32||c==127;}))throw std::runtime_error("Invalid model category");
        auto optional_text=[&](const char* key,std::size_t limit){const auto* value=row.get(key);if(!value)return std::string{};const auto* text=std::get_if<std::string>(&value->data);if(!text||text->size()>limit||std::any_of(text->begin(),text->end(),[](unsigned char c){return c<32||c==127;}))throw std::runtime_error("Invalid model metadata text");return *text;};
        model.spawn_blocked_reason=optional_text("spawn_blocked_reason",384);
        model.family_id=optional_text("family_id",128);model.family_label=optional_text("family_label",192);model.variant_label=optional_text("variant_label",96);
        if(model.label.empty()||model.label.size()>192)throw std::runtime_error("Model label is missing or too long");
        for(const unsigned char ch:model.label)if(ch<32||ch==127)throw std::runtime_error("Model label contains controls");
        if(!seen.emplace(model.kind,model.key).second)throw std::runtime_error("Duplicate user model");output.push_back(std::move(model));
    }
    return output;
}
}
