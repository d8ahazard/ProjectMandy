// Original metadata-only catalogue. Game-derived lists are supplied privately at runtime.
#pragma once
#include "json.hpp"
#include "display_names.hpp"
#include <algorithm>
#include <array>
#include <charconv>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

namespace mandy {
enum class CatalogueKind { Weapon,WeaponCollection,Vehicle,Armor };
inline const char* catalogue_kind(CatalogueKind kind){switch(kind){case CatalogueKind::Weapon:return "weapon";case CatalogueKind::WeaponCollection:return "weapon_collection";case CatalogueKind::Vehicle:return "vehicle";case CatalogueKind::Armor:return "armor";}return "unknown";}
struct CatalogueEntry {CatalogueKind kind{};std::uint64_t key{};std::string label,category,source;std::uint32_t state{};std::string label_basis,debug_label;std::uint32_t group_key{};std::string category_basis;};
inline std::uint64_t catalogue_key(std::string_view text){if(text.starts_with("0x")||text.starts_with("0X"))text.remove_prefix(2);if(text.empty()||text.size()>16)return 0;std::uint64_t value{};const auto parsed=std::from_chars(text.data(),text.data()+text.size(),value,16);return parsed.ec==std::errc{}&&parsed.ptr==text.data()+text.size()?value:0;}
class FeatureCatalogue {
public:
    bool load(const std::string& text){
        if(text.size()>1024*1024)return refuse("Private catalogue exceeds the metadata size limit");
        try{const auto root=json::parse(text,1024*1024);const auto* version=root.get("version"),*build=root.get("build"),*data=root.get("entries");
            if(!version||version->number()!=1||!build||build->number()!=1794606036||!data)return refuse("Unsupported private catalogue version/build");
            const auto* rows=std::get_if<json::Value::Array>(&data->data);if(!rows||rows->size()>20000)return refuse("Catalogue must contain at most 20000 metadata rows");
            std::vector<CatalogueEntry> staged;std::array<std::size_t,4> ordinals{};std::set<std::tuple<int,std::uint64_t,std::uint32_t>> seen;
            for(const auto& row:*rows){auto value=[&](const char* key){const auto* v=row.get(key);return v?v->text():std::string{};};const auto kind=value("kind");CatalogueEntry entry;
                if(kind=="weapon")entry.kind=CatalogueKind::Weapon;else if(kind=="weapon_collection")entry.kind=CatalogueKind::WeaponCollection;else if(kind=="vehicle")entry.kind=CatalogueKind::Vehicle;else if(kind=="armor")entry.kind=CatalogueKind::Armor;else return refuse("Catalogue contains an unknown item kind");
                const auto key_text=value("key");entry.key=catalogue_key(key_text);entry.label=value("label");entry.category=value("category");entry.source=value("source");
                if(entry.kind==CatalogueKind::Vehicle&&(key_text.starts_with("0x")||key_text.starts_with("0X")?key_text.size()!=18:key_text.size()!=16))return refuse("Vehicle catalogue keys must preserve all 16 hexadecimal digits");
                const auto state=catalogue_key(value("state"));if(state>UINT32_MAX)return refuse("Invalid state key");entry.state=static_cast<std::uint32_t>(state);
                const auto group=catalogue_key(value("group_key"));if(group>UINT32_MAX)return refuse("Invalid weapon group key");entry.group_key=static_cast<std::uint32_t>(group);entry.category_basis=value("category_basis");if(entry.category_basis.size()>256)return refuse("Category proof exceeds its bound");
                if(!entry.key||(entry.kind!=CatalogueKind::Vehicle&&entry.key>UINT32_MAX)||entry.label.empty()||entry.label.size()>120||entry.category.size()>64||entry.source.empty()||entry.source.size()>256||!seen.emplace(static_cast<int>(entry.kind),entry.key,entry.state).second)return refuse("Catalogue contains an invalid or duplicate metadata row");
                if(entry.label.find_first_of("\r\n\t")!=std::string::npos)return refuse("Catalogue labels must be one line");entry.debug_label=entry.label;entry.label_basis=value("label_basis");if(entry.label_basis.size()>256)return refuse("Catalogue name provenance exceeds its bound");
                const char* fallback=entry.kind==CatalogueKind::Weapon?"weapon":entry.kind==CatalogueKind::Armor?"body armor":entry.kind==CatalogueKind::Vehicle?"vehicle":"weapon collection";
                const auto ordinal=++ordinals[static_cast<std::size_t>(entry.kind)];
                entry.label=readable_item_name(entry.label,fallback,ordinal);
                if(entry.label_basis.empty()){const auto supplied=readable_name_candidate(entry.debug_label);entry.label_basis=supplied.empty()||name_has_identifier(supplied)?"unresolved":"supplied metadata name; localization unverified";}
                staged.push_back(std::move(entry));
            }
            std::array<std::vector<std::size_t>,4> staged_index;for(std::size_t i=0;i<staged.size();++i)staged_index[static_cast<std::size_t>(staged[i].kind)].push_back(i);entries_=std::move(staged);by_kind_=std::move(staged_index);++revision_;message_="Private catalogue loaded: "+std::to_string(entries_.size())+" entries; presence is not runtime availability or ownership";return true;
        }catch(...){return refuse("Malformed private catalogue; prior metadata retained");}
    }
    std::vector<const CatalogueEntry*> entries(CatalogueKind kind,std::string_view category={})const{std::vector<const CatalogueEntry*> rows;for(const auto& item:entries_)if(item.kind==kind&&(category.empty()||item.category==category))rows.push_back(&item);return rows;}
    const CatalogueEntry* at(CatalogueKind kind,std::size_t index)const{const auto k=static_cast<std::size_t>(kind);if(k>=by_kind_.size())return nullptr;const auto& rows=by_kind_[k];return index<rows.size()?&entries_[rows[index]]:nullptr;}
    std::size_t count(CatalogueKind kind)const{const auto k=static_cast<std::size_t>(kind);return k<by_kind_.size()?by_kind_[k].size():0;}
    const std::string& message()const{return message_;}std::uint64_t revision()const{return revision_;}
private:
    std::array<std::vector<std::size_t>,4> by_kind_;
    std::vector<CatalogueEntry> entries_;std::string message_{"No private catalogue loaded"};std::uint64_t revision_{};
    bool refuse(std::string why){message_=std::move(why);return false;}
};
}
