// Private wardrobe choices. Stored identifiers are requests only. The live
// registry and actual player are checked again before each native change.
#pragma once
#include "wardrobe_flow.hpp"
#include "composition.hpp"
#include "json.hpp"
#include <array>
#include <algorithm>
#include <cstdint>
#include <optional>
#include <set>
#include <vector>
namespace mandy::studio {
using Piece=WardrobeFlowPart;
using Outfit=std::vector<Piece>;
constexpr unsigned slots=8;
inline bool equal(Piece a,Piece b){return a.category==b.category&&a.key==b.key&&a.state==b.state;}
inline bool contains(const Outfit& items,Piece p){
    return std::any_of(items.begin(),items.end(),[&](auto item){return equal(p,item);});
}
inline bool matches(const Outfit& a,const Outfit& b){
    return a.size()==b.size()&&std::all_of(a.begin(),a.end(),[&](auto item){return contains(b,item);});
}
inline bool valid(const Outfit& items){
    std::set<std::uint32_t> seen;
    if(items.size()>24)return false;
    for(auto p:items)if(!p.key||!p.state||!p.category||!seen.insert(p.key).second)return false;
    return true;
}
// A single merge may resolve other layers. A confirmed preview binds to
// the resulting outfit. Never replay the pre-preview layers on Enter.
inline bool verified_selection(const Outfit& observed,Piece selected,bool native_verified){
    return native_verified&&valid(observed)&&contains(observed,selected);
}
inline Outfit replacing(Outfit base,Piece picked){
    std::erase_if(base,[&](auto p){return p.category==picked.category||p.key==picked.key;});
    base.push_back(picked);return base;
}
// Merge before removing extras. An invalid new garment must never start
// a destructive clear. Native merges can already displace the old slot.
inline std::vector<WardrobeFlowChange> changes(const Outfit& current,const Outfit& wanted){
    std::vector<WardrobeFlowChange> result;
    for(auto p:wanted)if(!contains(current,p))result.push_back({p,WardrobeFlowChangeKind::Merge});
    for(auto p:current)if(!contains(wanted,p)&&std::none_of(wanted.begin(),wanted.end(),[&](auto other){return other.key==p.key;}))
        result.push_back({p,WardrobeFlowChangeKind::Remove});
    return result;
}
inline json::Value encode(const Outfit& items,std::uint32_t persona){
    json::Value::Array rows;
    for(auto p:items)rows.emplace_back(json::Value::Object{{"key",double(p.key)},{"state",double(p.state)},{"category",double(p.category)}});
    return json::Value::Object{{"version",1},{"persona",double(persona)},{"clothing",std::move(rows)}};
}
inline std::optional<Outfit> decode(std::string_view raw,std::uint32_t persona){
    try{
        if(raw.empty()||raw.size()>8192||!persona)return {};
        const auto doc=json::parse(raw,8192);
        const auto integer=[](const auto& obj,const char* key)->std::uint32_t{
            const auto* v=obj.get(key);const auto n=v?v->number():0;
            return n>=1&&n<=UINT32_MAX&&std::floor(n)==n?static_cast<std::uint32_t>(n):0;
        };
        if(integer(doc,"version")!=1||integer(doc,"persona")!=persona)return {};
        const auto* list=doc.get("clothing");
        const auto* rows=list?std::get_if<json::Value::Array>(&list->data):nullptr;
        if(!rows||rows->empty()||rows->size()>24)return {};
        Outfit items;
        for(const auto& row:*rows)items.push_back({integer(row,"key"),integer(row,"state"),integer(row,"category")});
        if(valid(items))return items;
    }catch(...){}
    return {};
}
// Do not enqueue every row while the user holds a direction.
struct Highlight {
    std::string id;
    std::uint64_t due{};
    bool handled{};
    void focus(const std::string& next,std::uint64_t now){
        if(id==next)return;
        id=next;due=now+180;handled=false;
    }
    bool ready(std::uint64_t now)const{return !id.empty()&&!handled&&now>=due;}
};
// A provider snapshot is not a lease. Keep genuine definitions resident
// between adjacent highlights, and release after a short idle period.
struct PreviewLease {
    std::uint64_t until{},actor{};
    void arm(std::uint64_t now,std::uint64_t epoch){until=now+4000;actor=epoch;}
    bool reusable(std::uint64_t now,std::uint64_t epoch,bool subject_matches)const{
        return subject_matches&&actor==epoch&&now<until;
    }
};
// Compare actor-owned observations with fully registered rows by key.
 // Enumeration order may differ. No source fields can be substituted.
inline bool registered_snapshot(const CompositionSubject& owned,const CompositionSubject& fresh){
    if(!same_subject(owned,fresh)||owned.parts.empty()||!same_parts(owned.parts,fresh.parts))return false;
    for(const auto& item:owned.parts){
        if(!item.owned_definition_observed||!item.source_provenance||item.source_basis!=CompositionSource::ActualActor)return false;
        const auto row=std::find_if(fresh.parts.begin(),fresh.parts.end(),[&](const auto& p){return p.key==item.key;});
        if(row==fresh.parts.end()||!row->registered||!row->source_provenance||row->source_basis!=CompositionSource::ActualActor||
           row->kind!=item.kind||composition_row(*row)!=composition_row(item))return false;
    }
    return true;
}
struct Look {const char* name;std::array<const char*,3> labels;};
inline constexpr std::array<Look,3> looks{{
    {"Boardwalk",{"247 Big Chug T-Shirt","Old Denim Cutoffs","Canvas Low Tops"}},
    {"Track day",{"Basic Jersey T-Shirt","Drip Drops Track Pants","Basic Cross Trainers"}},
    {"After hours",{"Basic Zipped Hoodie","Old Denim Cutoffs","Canvas High Tops"}}
}};
}
