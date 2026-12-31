// Original bounded read-only capture of actual actor-owned appearance recipes.
#pragma once
#include "selection_snapshot.hpp"
#include <map>

namespace pm::appearance {
struct ProvenanceRow {
    std::uint32_t key{},state{},selected_state{},category{},context{},extra{};
    bool operator==(const ProvenanceRow&)const=default;
};
static_assert(sizeof(ProvenanceRow)==24);
struct SourceReadProfile {SelectionReadProfile selection;bool source_qualified{};};
struct SourceProvenance {
    SelectionSnapshot selection;
    std::uint64_t model{};
    std::vector<ProvenanceRow> rows;
};
// Qualification must include the measured owner/source layout and actual model
// accessor. Preserve engine source order and all six words; never synthesize
// contexts or flatten the final word into zero. No engine functions are called.
inline bool capture_source_provenance(const SelectionReader& reader,const SourceReadProfile& profile,
    std::uint64_t ped,SourceProvenance& out,std::string& why,const SourceProvenance* selected_objects=nullptr){
    out={};why.clear();
    if(!reader||!profile.source_qualified||!profile.selection.qualified){why="Source provenance profile is not qualified";return false;}
    constexpr std::uint64_t ceiling=0x800000000000ull;
    std::size_t calls{},total{};
    auto bounded=[&](std::uint64_t at,void* target,std::size_t size){
        if(at<0x10000||!size||at>=ceiling||size>ceiling-at||++calls>2048||size>(12u<<20)-total)return false;
        total+=size;return reader(at,target,size);
    };
    SelectionSnapshot selected;
    if(!capture_selection(bounded,profile.selection,ped,selected,why))return false;
    auto refuse=[&](const char* reason){out={};why=reason;return false;};
    if(ped>=ceiling-0xa0||selected.component>=ceiling-0x170)return refuse("Actor provenance address overflow");
    struct Receipt{std::uint64_t address;std::vector<unsigned char> bytes;};std::vector<Receipt> receipts;
    auto read=[&](std::uint64_t at,void* target,std::size_t size){
        if(receipts.size()>=128)return false;
        std::vector<unsigned char> bytes(size);if(!bounded(at,bytes.data(),size))return false;
        std::memcpy(target,bytes.data(),size);receipts.push_back({at,std::move(bytes)});return true;
    };
    std::uint64_t model_info{},model{};
    if(!read(ped+0x20,&model_info,8)||model_info<0x10000||model_info>=ceiling-0x68||!read(model_info+0x60,&model,8)||!model)return refuse("Actual actor model is unavailable");
    struct VectorHeader {std::uint32_t capacity{},count{};std::uint64_t data{};};static_assert(sizeof(VectorHeader)==16);
    VectorHeader owner_header{};
    if(!read(selected.component+0x150,&owner_header,16)||owner_header.count>24||owner_header.capacity>64||owner_header.count>owner_header.capacity)return refuse("Actor owner collection exceeds measured bounds");
    std::vector<std::uint64_t> owners(owner_header.count);
    if(owner_header.count&&!read(owner_header.data,owners.data(),owners.size()*8))return refuse("Actor owner pointers are unreadable");
    std::map<std::uint32_t,SelectedPart> needed;for(const auto& part:selected.parts)needed.emplace(part.key,part);
    std::map<std::uint32_t,ProvenanceRow> found;std::vector<ProvenanceRow> ordered;
    std::set<std::uint64_t> visited;
    for(const auto resource:owners){
        if(!resource||!visited.insert(resource).second)return refuse("Null or duplicated actor resource owner");
        if(resource>=ceiling-0x3ec)return refuse("Actor resource address exceeds bound");
        // Bind the actual cache object identity as well as its source collection.
        std::array<unsigned char,12> descriptor{};
        if(!read(resource+0x3e0,descriptor.data(),descriptor.size()))return refuse("Actor resource descriptor is unreadable");
        VectorHeader source{};
        if(!read(resource+0x188,&source,16)||source.count>4096||source.capacity>4096||source.count>source.capacity)return refuse("Actor source rows exceed measured bounds");
        std::vector<ProvenanceRow> rows(source.count);
        if(source.count&&!read(source.data,rows.data(),rows.size()*sizeof(ProvenanceRow)))return refuse("Actor source rows are unreadable");
        for(const auto& row:rows){
            const auto match=needed.find(row.key);if(match==needed.end())continue;
            const auto& actual=match->second;
            if(!row.state||row.selected_state!=actual.state||row.category!=actual.category)return refuse("Actor source conflicts with the actual selected state/category");
            const auto existing=found.find(row.key);
            if(existing!=found.end()){
                if(existing->second!=row){
                    // Salon undo can leave the base owner and a selected leaf with
                    // the same cut. Require an independent, exact object binding.
                    if(!selected_objects||row.category!=0x864b03ae||existing->second.state!=row.state)
                        return refuse("Selected part has ambiguous context or source provenance");
                    const auto& bound=selected_objects->rows;
                    const auto hair=std::find_if(bound.begin(),bound.end(),[&](const auto& p){return p.key==row.key;});
                    if(hair==bound.end()||(*hair!=row&&*hair!=existing->second))
                        return refuse("Selected hair does not belong to either measured source");
                    existing->second=*hair;
                }
                continue;
            }
            found.emplace(row.key,row);ordered.push_back(row);
        }
    }
    if(found.size()!=needed.size())return refuse("Not every selected part has actual actor-owned source provenance");
    for(const auto& receipt:receipts){
        std::vector<unsigned char> again(receipt.bytes.size());
        if(!bounded(receipt.address,again.data(),again.size())||again!=receipt.bytes)return refuse("Actor source provenance changed during capture");
    }
    SelectionSnapshot after;
    if(!capture_selection(bounded,profile.selection,ped,after,why))return false;
    if(after.ped!=selected.ped||after.component!=selected.component||after.handle!=selected.handle||after.parts!=selected.parts)return refuse("Actor selection changed while capturing source provenance");
    if(selected_objects){
        const auto& live=selected_objects->selection;
        if(selected_objects->model!=model||live.ped!=selected.ped||live.component!=selected.component||
           live.handle!=selected.handle||live.parts!=selected.parts||selected_objects->rows.size()!=found.size())
            return refuse("Selected hair owner changed during recapture");
        for(const auto& row:selected_objects->rows){
            const auto item=found.find(row.key);
            if(item==found.end()||item->second!=row)return refuse("Selected object differs from actor sources");
            found.erase(item);
        }
        ordered=selected_objects->rows;
    }
    out={std::move(selected),model,std::move(ordered)};return true;
}
}
