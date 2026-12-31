// Original targeted-only source receipt bound to the selected object address.
#pragma once
#include "source_provenance.hpp"
namespace pm::appearance {
// Unlike whole-outfit provenance this does not choose among same-key owners:
// the actual selected object must be an aligned element of exactly one current
// owner source vector. Every byte/context comes from that engine-owned row.
inline bool capture_targeted_provenance(const SelectionReader& reader,const SourceReadProfile& profile,std::uint64_t ped,SourceProvenance& out,std::string& why){
    out={};why.clear();if(!reader||!profile.source_qualified||!profile.selection.qualified){why="Targeted source receipt is not qualified";return false;}
    std::size_t calls=0,bytes=0;auto bounded=[&](std::uint64_t at,void* target,std::size_t n){if(at<0x10000||!n||at>=0x800000000000ull||n>0x800000000000ull-at||++calls>4096||n>(12u<<20)-bytes)return false;bytes+=n;return reader(at,target,n);};
    SelectionSnapshot selected;if(!capture_selection(bounded,profile.selection,ped,selected,why))return false;
    struct Receipt{std::uint64_t at;std::vector<unsigned char> bytes;};std::vector<Receipt> receipts;
    auto read=[&](std::uint64_t at,void* target,std::size_t n){if(receipts.size()>=512)return false;std::vector<unsigned char> raw(n);if(!bounded(at,raw.data(),n))return false;std::memcpy(target,raw.data(),n);receipts.push_back({at,std::move(raw)});return true;};
    auto fail=[&](const char* message){out={};why=message;return false;};
    std::uint64_t info=0,model=0;if(ped>UINT64_MAX-0xa0||!read(ped+0x20,&info,8)||info>UINT64_MAX-0x68||!read(info+0x60,&model,8)||!model)return fail("Actual model unavailable");
    struct Header{std::uint32_t capacity,count;std::uint64_t data;};Header owners{};
    if(selected.component>UINT64_MAX-0x170||!read(selected.component+0x150,&owners,16)||owners.count>owners.capacity||owners.capacity>64||owners.count>24)return fail("Actual actor owners exceed bounds");
    std::vector<std::uint64_t> pointers(owners.count);if(owners.count&&!read(owners.data,pointers.data(),pointers.size()*8))return fail("Actual owners unreadable");
    struct Source{Header header;std::vector<ProvenanceRow> rows;};std::vector<Source> sources;std::set<std::uint64_t> unique;
    for(const auto owner:pointers){if(owner<0x10000||owner>UINT64_MAX-0x3ec||!unique.insert(owner).second)return fail("Actual owner identity ambiguous");std::array<unsigned char,12> desc{};Header h{};
        if(!read(owner+0x3e0,desc.data(),12)||!read(owner+0x188,&h,16)||h.count>h.capacity||h.capacity>4096||h.data>UINT64_MAX-static_cast<std::uint64_t>(h.count)*24)return fail("Actual source vector invalid");
        Source source{h,std::vector<ProvenanceRow>(h.count)};if(h.count&&!read(h.data,source.rows.data(),source.rows.size()*24))return fail("Actual source vector unreadable");sources.push_back(std::move(source));}
    const auto count=selected.parts.size();std::vector<std::uint64_t> chunks((count+2)/3);if(count&&!read(selected.component+0x168,chunks.data(),chunks.size()*8))return fail("Actual selected object table unreadable");
    std::vector<ProvenanceRow> rows;std::set<std::uint32_t> seen;
    for(std::size_t i=0;i<count;++i){if(chunks[i/3]>UINT64_MAX-(i%3)*40)return fail("Actual selected object address overflow");std::array<unsigned char,40> entry{};
        if(!read(chunks[i/3]+(i%3)*40,entry.data(),entry.size()))return fail("Actual selected object entry unreadable");std::uint64_t object=0;std::memcpy(&object,entry.data()+8,8);unsigned matches=0;ProvenanceRow row{};
        for(const auto& source:sources){if(object<source.header.data)continue;const auto offset=object-source.header.data;if(offset/24>=source.header.count||offset%24)continue;row=source.rows[static_cast<std::size_t>(offset/24)];++matches;}
        if(matches!=1||!row.key||!row.state||!seen.insert(row.key).second)return fail("Selected object is not one unique actual source element");
        const auto part=std::find_if(selected.parts.begin(),selected.parts.end(),[&](const auto& p){return p.key==row.key&&p.state==row.selected_state&&p.category==row.category;});
        if(part==selected.parts.end())return fail("Selected source object conflicts with actual definition");rows.push_back(row);
    }
    for(const auto& receipt:receipts){std::vector<unsigned char> again(receipt.bytes.size());if(!bounded(receipt.at,again.data(),again.size())||again!=receipt.bytes)return fail("Targeted source receipt changed during capture");}
    SelectionSnapshot after;if(!capture_selection(bounded,profile.selection,ped,after,why))return false;
    if(after.ped!=selected.ped||after.handle!=selected.handle||after.component!=selected.component||after.parts!=selected.parts)return fail("Actual selection changed during targeted receipt");
    out={std::move(selected),model,std::move(rows)};return true;
}
inline bool capture_with_salon_undo(const SelectionReader& reader,const SourceReadProfile& profile,
    std::uint64_t ped,SourceProvenance& out,std::string& why){
    if(capture_source_provenance(reader,profile,ped,out,why))return true;
    if(why!="Selected part has ambiguous context or source provenance")return false;
    SourceProvenance selected;
    if(!capture_targeted_provenance(reader,profile,ped,selected,why))return false;
    return capture_source_provenance(reader,profile,ped,out,why,&selected);
}
}
