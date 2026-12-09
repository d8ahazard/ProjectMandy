// Original small bridge from private metadata IDs to positively classified runtime garments.
#pragma once
#include "garment_controller.hpp"
#include "wardrobe_model.hpp"
#include "composition.hpp"
#include <charconv>
#include <cstdio>

namespace mandy {
class GarmentCatalog {
public:
    struct Pair{std::uint32_t key,state;};
    inline static constexpr std::array<Pair,11> known{{{0xf7b47268,0x0ca9532a},{0x2bef8f94,0x44e21c90},{0x4c8626cc,0x44e21c90},{0x9a933fc0,0x44e21c90},{0x00f906ae,0x44e21c90},{0xbcb9eef9,0x44e21c90},{0xdc09f658,0x1e2f0834},{0x7ed8f429,0x9ed83011},{0xaf27cfab,0x44e21c90},{0x12510f45,0x44e21c90},{0xe043fc8f,0x44e21c90}}};
    inline static constexpr std::array<Pair,4> original_scene{{{0xdc09f658,0x1e2f0834},{0x7ed8f429,0x9ed83011},{0xaf27cfab,0x44e21c90},{0x12510f45,0x44e21c90}}};
    using Policy=std::function<std::uint32_t(std::uint32_t,std::uint32_t)>;
    inline static constexpr std::array<Pair,4> male{{{0x5f119040,0x1e2f0834},{0x683e9b0a,0x44e21c90},{0xafec22c6,0x44e21c90},{0xf454bfe1,0x6d3254dc}}};
    using Selected=std::function<std::uint32_t(std::uint32_t)>;
    static std::vector<Pair> all_known(){std::vector<Pair> result(known.begin(),known.end());result.insert(result.end(),male.begin(),male.end());return result;}
    // A loader-produced whole metadata generation, never per-item live scans.
    // The caller must already have validated installation/schema/coverage.
    bool ingest_prepared(WardrobeReply& reply,WardrobeSource source,bool passive_qualified,WardrobeBodyTag body,std::uint64_t actor_epoch=0){
        if(source!=WardrobeSource::FullCompatibleCatalog||!reply.ok||(reply.status!=WardrobeStatus::Available&&reply.status!=WardrobeStatus::VerifiedEmpty)||reply.catalog_id.empty()||reply.catalog_id.size()>128||reply.items.size()>131072||reply.categories.size()>1024||reply.has_more||reply.offset||reply.total_items!=reply.items.size()||(reply.items.empty()&&reply.status!=WardrobeStatus::VerifiedEmpty)){reply.message="A complete bounded prepared clothing generation is required";return false;}
        std::map<std::string,WardrobeKind> categories;std::map<std::string,WardrobeItem> staged;
        for(const auto& category:reply.categories)if(category.id.empty()||category.id.size()>128||category.label.empty()||category.label.size()>256||!categories.emplace(category.id,category.kind).second){reply.message="Prepared clothing categories are invalid";return false;}
        const bool body_known=body==WardrobeBodyTag::Female||body==WardrobeBodyTag::Male;bool mapped=false;
        for(auto& item:reply.items){
            const auto category=categories.find(item.category);
            if(item.id.empty()||item.id.size()>128||item.label.empty()||item.label.size()>256||!item.application_mapped||!item.key||!item.state||!wardrobe_slot_id(item.category)||category==categories.end()||category->second!=WardrobeKind::Clothing||(item.body!=WardrobeBodyTag::Female&&item.body!=WardrobeBodyTag::Male&&item.body!=WardrobeBodyTag::Any)||staged.contains(item.id)){reply.message="Prepared clothing item has no exact named definition, slot, state or body mapping";return false;}
            item.compatible=item.preparation_available=false;item.binding_available=passive_qualified&&body_known&&(item.body==WardrobeBodyTag::Any||item.body==body);mapped|=item.binding_available;
            item.application_blocker=!passive_qualified||!body_known?"Wait for the current player's qualified clothing channel":item.binding_available?std::string{}:"This garment belongs to a different body profile";
            staged.emplace(item.id,item);
        }
        const auto slot=static_cast<std::size_t>(source);
        std::size_t other=0;for(const auto& [id,owner]:registry_source_){(void)id;if(owner!=source)++other;}if(other+staged.size()>131072){reply.message="Combined garment metadata exceeds its resident bound";return false;}
        for(auto at=registry_source_.begin();at!=registry_source_.end();)if(at->second==source){registry_.erase(at->first);at=registry_source_.erase(at);}else ++at;
        for(auto& [id,item]:staged){registry_[id]=std::move(item);registry_source_[id]=source;}
        metadata_categories_[slot].clear();generations_[slot]=reply.catalog_id;mapped_[slot]=mapped;
        binding_scopes_[slot]={passive_qualified,body,actor_epoch};reply.caps=capabilities(source,false);reply.caps.browse=true;return true;
    }
    bool qualify_prepared_scope(WardrobeSource source,bool passive_qualified,WardrobeBodyTag body,std::uint64_t actor_epoch=0){
        const auto slot=static_cast<std::size_t>(source);const BindingScope next{passive_qualified,body,actor_epoch};if(binding_scopes_[slot]==next)return false;
        binding_scopes_[slot]=next;const bool body_known=body==WardrobeBodyTag::Female||body==WardrobeBodyTag::Male;bool mapped=false;
        for(const auto& [id,owner]:registry_source_)if(owner==source){auto& item=registry_.at(id);if(item.application_mapped){
            item.compatible=false;item.binding_available=passive_qualified&&body_known&&(item.body==WardrobeBodyTag::Any||item.body==body);
            item.application_blocker=!passive_qualified||!body_known?"Wait for the current player's qualified clothing channel":item.binding_available?std::string{}:"This garment belongs to a different body profile";
        }mapped|=item.compatible||item.binding_available||item.preparation_available;}
        mapped_[slot]=mapped;return true;
    }
    void ingest(WardrobeReply& reply,WardrobeSource source,WardrobeOperation op,const Policy& policy,bool ready,WardrobeBodyTag body=WardrobeBodyTag::Female,bool experimental_owned=false,bool prepare_ready=false){
        const auto slot=static_cast<std::size_t>(source);
        if(!reply.catalog_id.empty()&&reply.catalog_id!=generations_[slot]){
            for(auto at=registry_source_.begin();at!=registry_source_.end();)if(at->second==source){registry_.erase(at->first);at=registry_source_.erase(at);}else ++at;
            metadata_categories_[slot].clear();mapped_[slot]=false;generations_[slot]=reply.catalog_id;
            if(source==WardrobeSource::Scene)scene_token_.clear();
        }
        for(auto& item:reply.items){item.compatible=item.preparation_available=false;item.runtime_catalog_candidate=item.runtime_catalog_candidate&&experimental_owned;if(source==WardrobeSource::Owned&&!owned_qualified(item))continue;
            if(item.application_mapped&&body!=WardrobeBodyTag::Female&&body!=WardrobeBodyTag::Male){item.application_blocker="Wait for the current character's qualified body profile";continue;}
            if(item.application_mapped&&item.body!=WardrobeBodyTag::Any&&item.body!=body){item.application_blocker="This garment belongs to a different body profile";continue;}
            const auto category=policy?policy(item.key,item.state):0;
            if(!category){
                // This permits an exact-source preparation request only. The
                // strict composition check still needs the registered pair
                // after assets are prepared, before any garment is applied.
                std::string_view raw=item.category;if(raw.starts_with("0x"))raw.remove_prefix(2);std::uint32_t slot_value{};const auto parsed=std::from_chars(raw.data(),raw.data()+raw.size(),slot_value,16);
                if(item.application_mapped&&item.key&&item.state&&ready&&prepare_ready&&slot_value&&parsed.ec==std::errc{}&&parsed.ptr==raw.data()+raw.size()&&(registry_.size()<131072||registry_.contains(item.id))){
                    item.preparation_available=true;item.application_blocker.clear();
                    registry_[item.id]=item;registry_source_[item.id]=source;mapped_[slot]=true;
                }
                continue;
            }
            // Prepared definitions carry the actual slot. A runtime disagreement
            // invalidates the mapping; it must not silently reclassify a garment.
            if(item.application_mapped&&item.category!=hex(category)){item.application_blocker="Prepared garment slot disagrees with the current actor's registered definition";continue;}
            const auto original_category=item.category;item.category=hex(category);item.compatible=ready;if(ready)item.application_blocker.clear();
            metadata_categories_[static_cast<std::size_t>(source)][item.category]=original_category;
            auto existing=std::find_if(reply.categories.begin(),reply.categories.end(),[&](const auto& row){return row.id==item.category;});
            if(existing==reply.categories.end()){const auto original=std::find_if(reply.categories.begin(),reply.categories.end(),[&](const auto& row){return row.id==original_category;});reply.categories.push_back({item.category,original!=reply.categories.end()&&!original->label.empty()?original->label:label(category),WardrobeKind::Clothing});}else{existing->kind=WardrobeKind::Clothing;if(existing->label.empty())existing->label=label(category);}
            if(registry_.size()<131072||registry_.contains(item.id)){registry_[item.id]=item;registry_source_[item.id]=source;mapped_[static_cast<std::size_t>(source)]=true;}else item.compatible=false;
        }
        if(op==WardrobeOperation::SceneSnapshot){scene_token_.clear();if(source==WardrobeSource::Scene&&!reply.scene_snapshot_id.empty()){
            bool complete=true;for(const auto& pair:original_scene)if(std::none_of(reply.items.begin(),reply.items.end(),[&](const auto& item){return item.scene&&item.key==pair.key&&item.state==pair.state&&policy(item.key,item.state);}))complete=false;
            if(complete)scene_token_=reply.scene_snapshot_id;
        }}
        reply.caps=capabilities(source,ready);
        if(ready)reply.summary.emplace_back("Live experimental operations cover positively classified registered garments. Saved-item catalog variants do not prove owned variants, selected state or cross-model fit.");
    }
    std::string metadata_category(WardrobeSource source,const std::string& category)const{const auto& mappings=metadata_categories_[static_cast<std::size_t>(source)];const auto at=mappings.find(category);return at==mappings.end()?category:at->second;}
    bool composition_choices(const WardrobeRequest& query,const Policy& policy,std::vector<CompositionChoice>& out,std::string& why,bool allow_preparation=false,WardrobeBodyTag target_body=WardrobeBodyTag::Unknown)const{
        out.clear();std::set<std::uint32_t> categories;
        for(const auto& selection:query.selections){
            std::string_view text=selection.category;if(text.starts_with("0x"))text.remove_prefix(2);std::uint32_t category=0;const auto parsed=std::from_chars(text.data(),text.data()+text.size(),category,16);
            if(!category||parsed.ec!=std::errc{}||parsed.ptr!=text.data()+text.size()||!categories.insert(category).second){why="Staged category is not a unique qualified runtime clothing category";return false;}
            CompositionChoice choice{category,0,0,selection.enabled};
            if(selection.enabled){const auto at=registry_.find(selection.item);const auto source=registry_source_.find(selection.item);
                if(at==registry_.end()||source==registry_source_.end()||source->second!=query.source||at->second.category!=selection.category||(query.source==WardrobeSource::Owned&&!owned_qualified(at->second))){why="Selected metadata is unmapped, stale or not a qualified clothing state";return false;}
                if(at->second.application_mapped&&((target_body!=WardrobeBodyTag::Female&&target_body!=WardrobeBodyTag::Male)||(at->second.body!=WardrobeBodyTag::Any&&at->second.body!=target_body))){why="The current actor body no longer matches this prepared garment";return false;}
                const bool prepared=at->second.application_mapped&&at->second.preparation_available;
                const auto actual_category=policy?policy(at->second.key,at->second.state):0;
                if(actual_category!=category){
                    if(actual_category||!allow_preparation||!prepared){why="The exact garment must be prepared and registered before composition";return false;}
                }else if(!at->second.compatible&&!prepared&&!(at->second.application_mapped&&at->second.binding_available)){why="Current metadata does not permit this clothing state";return false;}
                choice.key=at->second.key;choice.state=at->second.state;
            }
            out.push_back(choice);
        }
        if(out.empty()){why="Stage a registered garment or category removal first";return false;}return true;
    }
    WardrobeCaps capabilities(WardrobeSource source,bool ready)const{const bool mapped=mapped_[static_cast<std::size_t>(source)];return {true,ready&&mapped,ready&&mapped,ready&&!scene_token_.empty(),ready&&mapped,ready,ready};}
    bool plan(const WardrobeRequest& query,const Policy& policy,const Selected& selected,std::vector<GarmentChange>& changes,std::string& why)const{
        changes.clear();auto add=[&](Pair pair,GarmentAction action){if(!policy(pair.key,pair.state))return;if(std::none_of(changes.begin(),changes.end(),[&](const auto& value){return value.key==pair.key;}))changes.push_back({pair.key,pair.state,action});};
        if(query.operation==WardrobeOperation::ClearKnown||query.operation==WardrobeOperation::RestoreScene){
            if(query.operation==WardrobeOperation::RestoreScene&&(scene_token_.empty()||query.scene_snapshot_id!=scene_token_)){why="Capture a current-process scene snapshot containing the four recognised original garments";return false;}
            if(query.operation==WardrobeOperation::RestoreScene)for(const auto& pair:original_scene)if(!policy(pair.key,pair.state)){why="Original scene garment policy is not qualified";return false;}
            for(const auto& pair:all_known())if(policy(pair.key,pair.state)&&selected(pair.key)==pair.state){bool desired=false;if(query.operation==WardrobeOperation::RestoreScene)for(const auto& original:original_scene)if(original.key==pair.key&&original.state==pair.state)desired=true;if(!desired)add(pair,GarmentAction::Remove);}
            if(query.operation==WardrobeOperation::RestoreScene)for(const auto& pair:original_scene)add(pair,GarmentAction::Merge);
        }else{
            for(const auto& selection:query.selections){
                if(selection.enabled){auto item=registry_.find(selection.item);if(item==registry_.end()||item->second.category!=selection.category||!policy(item->second.key,item->second.state)||(query.source==WardrobeSource::Owned&&!owned_qualified(item->second))){why="Selected clothing metadata is unavailable or outside the positive runtime mapping policy";return false;}add({item->second.key,item->second.state},GarmentAction::Merge);}
                else for(const auto& pair:all_known())if(hex(policy(pair.key,pair.state))==selection.category&&selected(pair.key)==pair.state)add(pair,GarmentAction::Remove);
            }
        }
        if(changes.empty()){why="No recognised clothing changes are needed; unknown clothing was not modified";return false;}return true;
    }
private:
    struct BindingScope{bool qualified{};WardrobeBodyTag body{WardrobeBodyTag::Unknown};std::uint64_t actor_epoch{};bool operator==(const BindingScope&)const=default;};
    static bool owned_qualified(const WardrobeItem& item){return item.ownership_known&&item.owned&&item.runtime_mapping_verified;}
    std::map<std::string,WardrobeItem> registry_;std::map<std::string,WardrobeSource> registry_source_;std::array<std::map<std::string,std::string>,3> metadata_categories_;std::string scene_token_;std::array<bool,3> mapped_{};std::array<std::string,3> generations_;std::array<BindingScope,3> binding_scopes_;
    static std::string hex(std::uint32_t value){char text[11];std::snprintf(text,sizeof(text),"0x%08x",value);return text;}
    static std::string label(std::uint32_t category){switch(category){case 0x917311a8:return "Shorts";case 0xd7c6badd:return "Shoes";case 0x7fe84e9e:return "Watches";case 0xe42fa6f7:return "Bracelets";case 0x3f50f104:return "Tank tops";case 0x284f1925:return "Necklaces";case 0x70d4be6a:return "Hoodies";case 0x4e347dc1:return "Base bottoms";case 0x7b420f92:return "Socks";case 0x768bc00a:return "Underwear";default:return "Clothing "+hex(category);}}
};
}
