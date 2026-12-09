// SPDX-License-Identifier: GPL-3.0-or-later
// Nine-slot policy adapted from ScriptHook VI Trainer::tp.save/tp.load.
// Copyright (C) 2026 the ScriptHook VI contributors.
// Donor bfb9a3e3b48bc6299fcce8296d1768f9ef941de9 (trainer.hpp).
// ProjectMandy modifications: bounded private JSON, transactional storage,
// original validation and no saved process/entity/mutation authority.
#pragma once
#include "host_abi.hpp"
#include "json.hpp"
#include <array>
#include <cmath>
#include <functional>
#include <optional>
#include <stdexcept>
#include <string>

namespace mandy {
class LocationBookmarks {
public:
    static constexpr std::size_t count=9;
    struct Place {Vec3 position{};float heading{};};
    using Save=std::function<void(const json::Value&)>;
    void configure(Save save){save_=std::move(save);}
    const std::optional<Place>& at(std::size_t slot)const {if(slot>=count)throw std::out_of_range("Bookmark slot must be1..9");return slots_[slot];}
    bool remember(std::size_t slot,Vec3 position,float heading){
        if(slot>=count||!valid(position)||!std::isfinite(heading)||std::abs(heading)>1e6f){message_="Current position or heading is invalid";return false;}
        auto next=slots_;next[slot]=Place{position,heading};return commit(next,"Place "+std::to_string(slot+1)+" saved privately");
    }
    bool clear(std::size_t slot){if(slot>=count)return false;auto next=slots_;next[slot].reset();return commit(next,"Saved place removed");}
    json::Value export_value()const{return encode(slots_);}
    bool load(const json::Value& value){
        try{
            const auto* schema=value.get("schema"),*version=value.get("version"),*items=value.get("places");
            if(!schema||schema->text()!="ProjectMandy.Locations"||!version||version->number()!=1||!items)throw std::runtime_error("Location file schema differs");
            const auto* rows=std::get_if<json::Value::Array>(&items->data);if(!rows||rows->size()!=count)throw std::runtime_error("Location file must contain nine slots");
            decltype(slots_) next{};
            for(std::size_t i=0;i<count;++i){const auto& row=(*rows)[i];if(std::holds_alternative<std::nullptr_t>(row.data))continue;
                auto scalar=[&](const char* name){const auto* v=row.get(name);const auto* number=v?std::get_if<double>(&v->data):nullptr;if(!number||!std::isfinite(*number))throw std::runtime_error("Location contains a non-number");return static_cast<float>(*number);};
                Place p{{scalar("x"),scalar("y"),scalar("z")},scalar("heading")};if(!valid(p.position)||!std::isfinite(p.heading)||std::abs(p.heading)>1e6f)throw std::runtime_error("Location is outside supported bounds");next[i]=p;
            }
            slots_=std::move(next);message_="Private saved places loaded";return true;
        }catch(const std::exception& e){message_=e.what();return false;}
    }
    const std::string& message()const{return message_;}
private:
    std::array<std::optional<Place>,count> slots_{};Save save_;std::string message_{"No saved places"};
    static bool valid(Vec3 p){return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z)&&std::abs(p.x)<100000.f&&std::abs(p.y)<100000.f&&std::abs(p.z)<10000.f;}
    static json::Value encode(const std::array<std::optional<Place>,count>& slots){
        json::Value::Array rows;for(const auto& p:slots){if(!p){rows.emplace_back();continue;}rows.emplace_back(json::Value::Object{{"x",p->position.x},{"y",p->position.y},{"z",p->position.z},{"heading",p->heading}});}
        return json::Value::Object{{"schema","ProjectMandy.Locations"},{"version",1},{"places",std::move(rows)}};
    }
    bool commit(const std::array<std::optional<Place>,count>& next,std::string message){
        try{if(save_)save_(encode(next));slots_=next;message_=std::move(message);return true;}
        catch(const std::exception& e){message_="Saved places were not changed: "+std::string(e.what());return false;}
    }
};
}
