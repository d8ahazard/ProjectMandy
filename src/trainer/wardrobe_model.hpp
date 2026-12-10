// Original typed wardrobe staging model. Catalog metadata is supplied privately at runtime.
#pragma once
#include "display_names.hpp"
#include <algorithm>
#include <charconv>
#include <cstdint>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <unordered_map>
#include <vector>

namespace mandy {
inline bool wardrobe_slot_id(std::string_view value){
    if(value.size()!=10||!value.starts_with("0x"))return false;
    if(std::any_of(value.begin()+2,value.end(),[](char ch){return !((ch>='0'&&ch<='9')||(ch>='a'&&ch<='f'));}))return false;
    std::uint32_t slot{};const auto parsed=std::from_chars(value.data()+2,value.data()+value.size(),slot,16);
    return slot&&parsed.ec==std::errc{}&&parsed.ptr==value.data()+value.size();
}
enum class WardrobeSource { Scene,Owned,FullCompatibleCatalog };
enum class WardrobeBody { Current,Female,Male };
enum class WardrobeKind { Clothing,Identity,Unknown };
enum class WardrobeBodyTag { Current,Female,Male,Any,Unknown };
enum class WardrobeOperation { Catalog,SceneSnapshot,Capabilities,Preview,Apply,RestoreScene,ClearKnown,Cancel,Reset };
enum class WardrobeStatus { Pending,Available,Partial,VerifiedEmpty,Unavailable,Failed };
struct WardrobeCaps {bool browse{},preview{},apply{},restore_scene{},remove{},preserve_identity{},clear_known{},reset_captured{};};
struct WardrobeCategory {std::string id,label;WardrobeKind kind{WardrobeKind::Unknown};};
struct WardrobeItem {
    std::string id,category,label;WardrobeBodyTag body{WardrobeBodyTag::Unknown};
    bool compatible{},ownership_known{},owned{},scene{};
    std::uint32_t key{},state{};
    bool runtime_mapping_verified{};
    bool runtime_catalog_candidate{};
    std::string variant_group;bool variant_group_verified{};
    // Definition metadata is display/application routing, never current-process
    // mutation authority. GarmentCatalog revalidates the exact pair on ingest.
    bool application_mapped{},preparation_available{},binding_available{};
    std::string application_blocker,family_id,variant_id,variant_label,style_id,style_label;
    bool family_verified{},variant_verified{},style_verified{};
    bool operator==(const WardrobeItem&)const=default;
};
inline void set_verified_wardrobe_variant(WardrobeItem& item,std::string group,bool verified){
    item.variant_group.clear();item.variant_group_verified=false;
    if(!verified||!item.key||!item.state||group.size()>160)return;
    std::string expected=item.category+":0x00000000";constexpr char hex[]="0123456789abcdef";
    for(unsigned i=0;i<8;++i)expected[expected.size()-1-i]=hex[(item.key>>(i*4))&15];
    if(group==expected){item.variant_group=std::move(group);item.variant_group_verified=true;}
}
inline void set_prepared_wardrobe_metadata(WardrobeItem& item,bool mapped,std::string blocker,
    std::string family,std::string variant,std::string variant_label,std::string style,
    bool family_verified,bool variant_verified,bool style_verified,std::string style_label={}){
    auto identifier=[](const std::string& value){return !value.empty()&&value.size()<=160&&std::all_of(value.begin(),value.end(),[](unsigned char ch){return ch>=33&&ch<127;});};
    item.application_mapped=mapped&&item.key&&item.state;item.preparation_available=item.binding_available=false;
    item.application_blocker=blocker.size()<=240?std::move(blocker):blocker.substr(0,240);
    item.family_id.clear();item.variant_id.clear();item.variant_label.clear();item.style_id.clear();item.style_label.clear();
    item.family_verified=item.variant_verified=item.style_verified=false;
    if(item.application_mapped&&family_verified&&identifier(family)){
        item.family_id=std::move(family);item.family_verified=true;
        if(variant_verified&&identifier(variant)&&variant_label.size()<=240&&std::none_of(variant_label.begin(),variant_label.end(),[](unsigned char ch){return ch<32||ch==127;})){
            item.variant_id=std::move(variant);item.variant_label=std::move(variant_label);item.variant_verified=true;
        }
    }
    if(item.application_mapped&&style_verified&&identifier(style)&&!style_label.empty()&&style_label.size()<=240&&std::none_of(style_label.begin(),style_label.end(),[](unsigned char ch){return ch<32||ch==127;})){
        item.style_id=std::move(style);item.style_label=std::move(style_label);item.style_verified=true;
    }
}
struct WardrobeSelection {std::string category,item;bool enabled{};};
struct WardrobeRequest {
    WardrobeOperation operation{WardrobeOperation::Catalog};WardrobeSource source{};WardrobeBody body{};
    std::uint64_t revision{};std::string category,item,scene_snapshot_id;
    std::vector<WardrobeSelection> selections;bool preserve_mandy_identity{true};
    std::uint32_t offset{},limit{50};
};
struct WardrobeReply {
    bool ok{};WardrobeStatus status{WardrobeStatus::Unavailable};std::string message,scene_snapshot_id;
    WardrobeCaps caps;std::vector<WardrobeCategory> categories;std::vector<WardrobeItem> items;std::vector<std::string> summary;
    std::string catalog_id;std::uint32_t offset{},limit{50},total_items{};bool has_more{};
    std::uint64_t dispatched_at_ms{};
};
struct WardrobeResult {bool ok{};std::string message;};
// Read-only warmup may receive thousands of small pages. Keep every model
// update, but bound expensive status/qualification serialization between them.
// New generations, final readiness, errors and gameplay operations stay prompt.
class WardrobePublicationGate {
public:
    bool allow(std::uint64_t now,std::uint64_t generation,bool background,bool preparing,bool ok,bool menu_open){
        const auto interval=menu_open?250u:1000u;
        const bool publish=!seen_||generation!=generation_||!background||!preparing||!ok||now<at_||now-at_>=interval;
        if(publish){seen_=true;generation_=generation;at_=now;}
        return publish;
    }
private:
    bool seen_{};std::uint64_t generation_{},at_{};
};
inline const char* wardrobe_source(WardrobeSource value){switch(value){case WardrobeSource::Scene:return "scene";case WardrobeSource::Owned:return "owned";case WardrobeSource::FullCompatibleCatalog:return "full_compatible_catalog";}return "scene";}
inline const char* wardrobe_body(WardrobeBody value){switch(value){case WardrobeBody::Current:return "current";case WardrobeBody::Female:return "female";case WardrobeBody::Male:return "male";}return "current";}
inline const char* wardrobe_operation(WardrobeOperation value){switch(value){case WardrobeOperation::Catalog:return "catalog";case WardrobeOperation::SceneSnapshot:return "scene_snapshot";case WardrobeOperation::Capabilities:return "capabilities";case WardrobeOperation::Preview:return "preview";case WardrobeOperation::Apply:return "apply";case WardrobeOperation::RestoreScene:return "restore_scene";case WardrobeOperation::ClearKnown:return "clear_known";case WardrobeOperation::Cancel:return "cancel";case WardrobeOperation::Reset:return "reset";}return "capabilities";}
class WardrobeModel {
public:
    using Backend=std::function<WardrobeReply(const WardrobeRequest&)>;
    explicit WardrobeModel(Backend backend={}):backend_(std::move(backend)){}
    void automatic_catalog(bool enabled){automatic_=enabled&&!prepared_installed_;}
    void set_preparation(std::string epoch,bool available,std::string detail,bool recovery_available=true){
        if(prepared_installed_)return; // A legacy broker heartbeat cannot restart discovery after a whole seed.
        recovery_available_=recovery_available;
        const auto index=[](const std::string& value){const auto colon=value.rfind(':');return value.substr(0,colon);};
        const bool same_index=!preparation_epoch_.empty()&&index(epoch)==index(preparation_epoch_);
        // A separately supervised, newly healthy broker generation may recover
        // display browsing even after the client's restart budget was spent.
        // Keep that budget spent; never clear or replay a pending mutation.
        const bool fresh_recovery=recovery_waiting_?epoch!=recovery_epoch_:unavailable_&&epoch!=preparation_epoch_;
        if(fresh_recovery&&!pending_&&same_index&&available){
            preparation_epoch_=std::move(epoch);preparation_known_=preparation_available_=true;recovery_waiting_=false;
            unavailable_=false;
            warming_=recovery_resume_;auto_requested_=recovery_resume_;auto_next_=false;
            message_="Wardrobe metadata service recovered; continuing cached browse preparation";return;
        }
        if(recovery_waiting_&&!recovery_available_&&epoch==recovery_epoch_){recovery_waiting_=false;unavailable_=true;message_="Wardrobe metadata unavailable; the service already used its one restart";}
        const bool changed=epoch!=preparation_epoch_;preparation_epoch_=std::move(epoch);preparation_known_=true;preparation_available_=available;
        if(!same_index){recovery_used_=recovery_waiting_=recovery_request_=unavailable_=false;}
        if(recovery_waiting_||unavailable_)return;
        if(changed){auto_requested_=false;auto_next_=false;supplied_loaded_=false;warming_=false;complete_categories_.clear();prefetch_categories_.clear();prefetch_cursor_=prefetch_offset_=0;++catalog_generation_;}
        if(!available&&!pending_&&!catalog_ready_)message_=detail.empty()?"Wardrobe metadata is preparing":std::move(detail);
    }
    void advance(std::uint64_t now){
        now_=now;clock_ready_=true;
        if(recovery_waiting_&&now>=recovery_since_&&now-recovery_since_>=10000){recovery_waiting_=false;unavailable_=true;message_="Wardrobe metadata unavailable after its one recovery attempt; cached choices remain available";return;}
        if(pending_&&!pending_clock_ready_){pending_since_=now;pending_clock_ready_=true;}
        if(pending_&&(pending_operation_==WardrobeOperation::Catalog||pending_operation_==WardrobeOperation::Capabilities||pending_operation_==WardrobeOperation::SceneSnapshot)&&now>=pending_since_&&now-pending_since_>=5000){
            pending_=false;read_only_timeout_=true;auto_next_=false;auto_requested_=true;
            if(automatic_&&pending_operation_==WardrobeOperation::Catalog&&!recovery_used_&&recovery_available_){
                recovery_used_=recovery_waiting_=recovery_request_=true;recovery_resume_=warming_;recovery_epoch_=preparation_epoch_;recovery_since_=now;
                message_="Wardrobe metadata timed out; requesting one read-only service recovery";
            }else{unavailable_=true;message_="Wardrobe metadata unavailable after timeout; cached choices remain available; no gameplay operation was resent";}
            warming_=false;++revision_;return;
        }
        pump();
    }
    bool take_read_only_timeout(){return std::exchange(read_only_timeout_,false);}
    bool take_read_only_recovery(){return std::exchange(recovery_request_,false);}
    bool browse_unavailable()const{return unavailable_;}
    bool browse_ready()const{return supplied_loaded_;}
    bool background_catalog_pending()const{return pending_&&pending_background_&&pending_operation_==WardrobeOperation::Catalog;}
    std::uint64_t publication_generation()const{return catalog_generation_;}
    bool browse_preparing()const{return automatic_&&!supplied_loaded_&&!unavailable_&&(recovery_waiting_||warming_||!auto_requested_||pending_background_&&pending_);}
    std::size_t browse_items()const{return items_.size();}
    std::uint32_t browse_total()const{return browse_total_;}
    bool supplied_catalog_loaded()const{return supplied_loaded_||(!category_filter_.empty()&&complete_categories_.contains(category_filter_));}
    void pump(){
        if(prepared_installed_||!automatic_||pending_||!backend_||recovery_waiting_||unavailable_||(preparation_known_&&!preparation_available_))return;
        if(!auto_requested_){auto_requested_=true;request_catalog({},0,true);}
        else if(warming_&&prefetch_cursor_<prefetch_categories_.size()){request_catalog(prefetch_categories_[prefetch_cursor_],prefetch_offset_,true);}
        else if(auto_next_){auto_next_=false;request(WardrobeOperation::Catalog,page_offset_+page_limit_);}
    }
    WardrobeResult stage_clear_category(){
        const auto* c=category();if(!c||c->kind!=WardrobeKind::Clothing)return fail("Choose a clothing category");
        selections_.clear();selections_[c->id]={c->id,{},false};return done("Category removal selected");
    }
    WardrobeSource source()const{return source_;}WardrobeBody body()const{return body_;}
    std::uint64_t revision()const{return revision_;}bool pending()const{return pending_;}bool catalog_ready()const{return catalog_ready_;}
    const std::string& message()const{return message_;}const auto& summary()const{return summary_;}const auto& categories()const{return categories_;}
    const WardrobeCaps& capabilities()const{return caps_;}std::size_t category_index()const{return category_index_;}std::size_t item_index()const{return item_index_;}
    WardrobeResult install_prepared_catalog(WardrobeReply reply){
        if(pending_)return fail("Wait for the current wardrobe request before replacing its prepared index");
        if(!reply.ok||(reply.status!=WardrobeStatus::Available&&reply.status!=WardrobeStatus::VerifiedEmpty)||reply.catalog_id.empty()||reply.catalog_id.size()>128||reply.categories.size()>1024||reply.items.size()>131072||reply.has_more||reply.offset||reply.total_items!=reply.items.size()||(reply.items.empty()&&reply.status!=WardrobeStatus::VerifiedEmpty))return fail("Prepared clothing index is missing, incomplete or exceeds its bounds");
        std::map<std::string,WardrobeKind> categories;std::set<std::string> ids;
        for(const auto& category:reply.categories)if(category.id.empty()||category.id.size()>128||category.label.empty()||category.label.size()>256||!categories.emplace(category.id,category.kind).second)return fail("Prepared clothing categories are invalid or duplicated");
        for(auto& item:reply.items){
            const auto category=categories.find(item.category);
            if(item.id.empty()||item.id.size()>128||item.label.empty()||item.label.size()>256||!ids.insert(item.id).second||category==categories.end()||category->second!=WardrobeKind::Clothing||!wardrobe_slot_id(item.category)||!item.application_mapped||!item.key||!item.state||(item.body!=WardrobeBodyTag::Female&&item.body!=WardrobeBodyTag::Male&&item.body!=WardrobeBodyTag::Any))return fail("Prepared clothing item lacks its exact named definition, slot, state or body mapping");
            item.compatible=item.preparation_available=item.binding_available=false;
            item.application_blocker="Wait for the current player's qualified clothing channel";
        }
        const auto previous_category=category()?category()->id:std::string{};const auto previous_item=item()?item()->id:std::string{};
        source_=WardrobeSource::FullCompatibleCatalog;categories_=std::move(reply.categories);items_=std::move(reply.items);reindex_items();
        catalog_id_=std::move(reply.catalog_id);selections_.clear();category_index_=item_index_=0;
        for(std::size_t i=0;i<categories_.size();++i)if(categories_[i].id==previous_category){category_index_=i;break;}
        if(!previous_item.empty())select_item_id(previous_item);
        caps_={};caps_.browse=!items_.empty();catalog_ready_=supplied_loaded_=auto_requested_=prepared_installed_=true;automatic_=false;
        auto_next_=warming_=pending_background_=false;prefetch_categories_.clear();prefetch_cursor_=prefetch_offset_=0;
        browse_total_=total_items_=static_cast<std::uint32_t>(items_.size());page_offset_=0;has_more_=false;
        complete_categories_.clear();for(const auto& category:categories_)if(category.kind==WardrobeKind::Clothing)complete_categories_.insert(category.id);
        binding_scope_ready_=false;binding_scope_body_=WardrobeBodyTag::Unknown;binding_scope_epoch_=0;
        unavailable_=recovery_waiting_=recovery_request_=false;++catalog_generation_;++revision_;
        return done(items_.empty()?"No named clothing choices prepared; see the catalog preparation report":
            "Prepared clothing index ready; selected items are validated against the current player on apply");
    }
    bool set_binding_scope(bool qualified,WardrobeBodyTag body,std::uint64_t actor_epoch=0){
        if(binding_scope_ready_==qualified&&binding_scope_body_==body&&binding_scope_epoch_==actor_epoch)return false;
        binding_scope_ready_=qualified;binding_scope_body_=body;binding_scope_epoch_=actor_epoch;
        const bool known=body==WardrobeBodyTag::Female||body==WardrobeBodyTag::Male;
        for(auto& item:items_)if(item.application_mapped){
            item.compatible=item.preparation_available=false;item.binding_available=qualified&&known&&(item.body==WardrobeBodyTag::Any||item.body==body);
            item.application_blocker=!qualified||!known?"Wait for the current player's qualified clothing channel":item.binding_available?std::string{}:"This garment belongs to a different body profile";
        }
        ++revision_;return true;
    }
    bool prepared_catalog_installed()const{return prepared_installed_;}
    void update_live_caps(WardrobeCaps caps){caps_=caps;}
    std::size_t staged_count()const{return selections_.size();}
    std::uint32_t page_offset()const{return page_offset_;}std::uint32_t total_items()const{return total_items_;}bool has_more()const{return has_more_;}
    bool set_source(WardrobeSource value){if(value!=source_){source_=value;invalidate();}return true;}
    bool set_body(WardrobeBody value){if(value!=body_){body_=value;invalidate();}return true;}
    const WardrobeCategory* category()const{return category_index_<categories_.size()?&categories_[category_index_]:nullptr;}
    std::vector<const WardrobeItem*> visible_items()const {
        const auto* selected=category();return selected?visible_items(selected->id):std::vector<const WardrobeItem*>{};
    }
    std::vector<const WardrobeItem*> visible_items(const std::string& category_id)const {
        std::vector<const WardrobeItem*> result;
        const auto found=category_items_.find(category_id);if(found==category_items_.end())return result;
        for(const auto i:found->second)if(visible(items_[i]))result.push_back(&items_[i]);
        return result;
    }
    const WardrobeItem* find_item(const std::string& id)const {
        const auto found=item_lookup_.find(id);return found==item_lookup_.end()?nullptr:&items_[found->second];
    }
    bool select_item_id(const std::string& id){
        const auto* value=find_item(id);if(!value||!visible(*value))return false;
        const auto category_at=std::find_if(categories_.begin(),categories_.end(),[&](const auto& c){return c.id==value->category&&c.kind==WardrobeKind::Clothing;});
        if(category_at==categories_.end())return false;
        const auto candidates=visible_items(value->category);
        const auto selected=std::find_if(candidates.begin(),candidates.end(),[&](const auto* item){return item->id==id;});
        if(selected==candidates.end())return false;
        category_index_=static_cast<std::size_t>(category_at-categories_.begin());
        item_index_=static_cast<std::size_t>(selected-candidates.begin());return true;
    }
    std::string item_blocked(const std::string& id)const {
        const auto* value=find_item(id);if(!value||!visible(*value))return "This garment is not available for the current character filter";
        if(!value->compatible&&!(value->application_mapped&&(value->preparation_available||value->binding_available)))return value->application_blocker.empty()?"This garment's exact state is not qualified for the current character":value->application_blocker;
        const auto at=std::find_if(categories_.begin(),categories_.end(),[&](const auto& c){return c.id==value->category;});
        if(at==categories_.end()||at->kind!=WardrobeKind::Clothing)return "Hair, body identity and unclassified parts cannot be replaced as clothing";
        if(pending_)return "Another wardrobe operation is pending";
        if(!catalog_ready_||!caps_.preserve_identity||!caps_.preview)return "Clothing application is not qualified for this process";
        return {};
    }
    const WardrobeItem* item()const{const auto values=visible_items();return item_index_<values.size()?values[item_index_]:nullptr;}
    bool select_category(std::size_t value){if(value>=categories_.size())return false;if(value!=category_index_||category_filter_!=categories_[value].id){++revision_;category_index_=value;category_filter_=categories_[value].id;item_index_=0;page_offset_=0;has_more_=false;auto_next_=false;if(automatic_&&!warming_&&!supplied_loaded_&&!pending_&&!complete_categories_.contains(category_filter_))auto_requested_=false;}return true;}
    bool select_item(std::size_t value){auto values=visible_items();if(value>=values.size())return false;item_index_=value;const auto* c=category();auto selected=selections_.find(c->id);if(selected!=selections_.end()&&selected->second.enabled)selected->second.item=values[value]->id;return true;}
    std::string selection_label()const{const auto* c=category();if(!c)return "unavailable";if(c->kind!=WardrobeKind::Clothing)return "protected";auto i=selections_.find(c->id);return i==selections_.end()?"KEEP":i->second.enabled?"ON":"REMOVE";}
    WardrobeResult stage_current(){
        const auto* c=category();const auto* selected=item();if(!catalog_ready_||!c||c->kind!=WardrobeKind::Clothing)return fail("Only verified clothing categories can be staged; Mandy identity remains protected");
        if(!selected||(!selected->compatible&&!(selected->application_mapped&&(selected->preparation_available||selected->binding_available))))return fail("Select a registered or exactly mapped clothing state with a qualified validation channel");
        selections_[c->id]={c->id,selected->id,true};return done("Clothing item staged; game unchanged");
    }
    WardrobeResult toggle_current(){
        const auto* c=category();if(!catalog_ready_||!c||c->kind!=WardrobeKind::Clothing)return fail("Identity and unclassified categories cannot be removed");
        auto i=selections_.find(c->id);if(i!=selections_.end()&&i->second.enabled){selections_[c->id]={c->id,{},false};return done("Category removal staged; game unchanged");}
        return stage_current();
    }
    WardrobeResult keep_current(){const auto* c=category();if(!c)return fail("No category is loaded");selections_.erase(c->id);return done("Category left unchanged");}
    WardrobeResult all(){
        if(!catalog_ready_)return fail("Load a verified catalog before selecting All");
        auto plan=selections_;std::size_t found_count{};for(const auto& c:categories_)if(c.kind==WardrobeKind::Clothing){auto found=std::find_if(items_.begin(),items_.end(),[&](const auto& x){return x.category==c.id&&visible(x)&&x.compatible;});if(found!=items_.end()){plan[c.id]={c.id,found->id,true};++found_count;}}
        if(!found_count)return fail("No registered clothing choices are available on this page; All was not staged");
        selections_=std::move(plan);return done("Available clothing choices on this page staged; identity retained; visual fit unverified");
    }
    WardrobeResult none(){
        if(!catalog_ready_)return fail("Load verified clothing categories before selecting None");
        std::map<std::string,WardrobeSelection> plan;for(const auto& c:categories_)if(c.kind==WardrobeKind::Clothing)plan[c.id]={c.id,{},false};
        if(plan.empty())return fail("No verified clothing categories are available; None was not staged");
        selections_=std::move(plan);return done("No clothing staged; removal still requires a qualified backend; Mandy identity protected");
    }
    void set_gameplay_recovery_available(bool value){gameplay_recovery_available_=value;gameplay_recovery_pending_=value;}
    void set_gameplay_recovery_pending(bool value){gameplay_recovery_pending_=value;}
    bool gameplay_recovery_pending()const{return gameplay_recovery_pending_;}
    bool gameplay_recovery_available()const{return gameplay_recovery_available_;}
    std::string blocked(WardrobeOperation operation)const {
        if(operation==WardrobeOperation::Reset&&gameplay_recovery_pending_){if(!pending_)return "Recovery is not bound to a pending wardrobe request";return backend_?"":"Wardrobe backend is not connected";}
        if(operation==WardrobeOperation::Cancel)return backend_?"":"Wardrobe backend is not connected";
        if(pending_)return "A wardrobe backend request is pending";
        if(!backend_)return "Wardrobe metadata backend is not connected";
        if(operation==WardrobeOperation::SceneSnapshot&&source_!=WardrobeSource::Scene)return "Choose Scene source before capturing scene clothing";
        if(operation==WardrobeOperation::Catalog||operation==WardrobeOperation::SceneSnapshot||operation==WardrobeOperation::Capabilities)return {};
        if(!caps_.preserve_identity)return "Complete appearance recipes are not qualified for this process";
        if(operation==WardrobeOperation::Reset)return caps_.reset_captured?"":"Apply, Preview or Clear captures your outfit before Reset is available";
        if(operation==WardrobeOperation::ClearKnown)return caps_.clear_known?"":"Clearing positively classified clothing is not qualified";
        if(operation==WardrobeOperation::RestoreScene)return !caps_.restore_scene?"Scene restoration is not qualified":scene_snapshot_id_.empty()?"Capture a verified scene snapshot first":"";
        if(!catalog_ready_)return "No verified wardrobe catalog is loaded";
        if(operation==WardrobeOperation::Preview){const auto* c=category();const auto* selected=item();if(!caps_.preview)return "Preview is unavailable until complete recipes are qualified";if(!c||c->kind!=WardrobeKind::Clothing||!selected||(!selected->compatible&&!(selected->application_mapped&&(selected->preparation_available||selected->binding_available))))return "Choose a registered or exactly mapped clothing state with a qualified validation channel";return {};}
        if(!caps_.apply)return "Apply is unavailable until complete recipes are qualified";
        if(selections_.empty())return "No clothing changes are staged";
        if(!caps_.remove&&std::any_of(selections_.begin(),selections_.end(),[](const auto& entry){return !entry.second.enabled;}))return "Category removal is not qualified; None cannot be applied";
        return {};
    }
    WardrobeResult next_page(){return has_more_?request(WardrobeOperation::Catalog,page_offset_+page_limit_):fail("No further verified catalog page is available");}
    WardrobeResult previous_page(){return page_offset_?request(WardrobeOperation::Catalog,page_offset_>page_limit_?page_offset_-page_limit_:0):fail("Already on the first catalog page");}
    WardrobeResult request(WardrobeOperation operation,std::uint32_t offset=0){return request_impl(operation,offset,nullptr,false);}
    WardrobeResult request_catalog(const std::string& category,std::uint32_t offset,bool background){return request_impl(WardrobeOperation::Catalog,offset,&category,background);}
    WardrobeResult request_impl(WardrobeOperation operation,std::uint32_t offset,const std::string* category_override,bool background){
        if(operation==WardrobeOperation::Catalog&&prepared_installed_)return done("Prepared clothing index is already resident; no catalog builder was started");
        const auto why=blocked(operation);if(!why.empty())return fail(why);
        WardrobeRequest query;query.operation=operation;query.source=source_;query.body=body_;query.revision=revision_;query.scene_snapshot_id=scene_snapshot_id_;
        if(offset>1000000)return fail("Catalog page offset exceeds the bounded interface");query.offset=offset;
        if(operation==WardrobeOperation::Catalog)query.category=category_filter_;else if(const auto* c=category())query.category=c->id;if(const auto* selected=item())query.item=selected->id;
        if(category_override)query.category=*category_override;
        if(operation==WardrobeOperation::Preview)query.selections.push_back({query.category,query.item,true});
        else for(const auto& [id,value]:selections_){(void)id;query.selections.push_back(value);}
        if(operation==WardrobeOperation::Cancel||(operation==WardrobeOperation::Reset&&pending_&&gameplay_recovery_pending_)){if(operation==WardrobeOperation::Reset)query.revision=pending_revision_;try{auto reply=backend_(query);message_=reply.message;return {reply.ok,message_};}catch(...){return fail("Wardrobe cleanup/recovery could not be requested; no cleanup confirmed");}}
        if(operation==WardrobeOperation::Catalog){auto_requested_=true;auto_next_=false;}
        pending_=true;pending_revision_=revision_;pending_operation_=operation;pending_offset_=offset;pending_category_=query.category;pending_since_=now_;pending_clock_ready_=clock_ready_;pending_background_=background;pending_generation_=catalog_generation_;
        try{auto reply=backend_(query);if(reply.status==WardrobeStatus::Pending){if(reply.dispatched_at_ms){pending_since_=reply.dispatched_at_ms;pending_clock_ready_=true;}message_=reply.message.empty()?"Wardrobe request queued":reply.message;return {true,message_};}return receive(std::move(reply),query.revision);}
        catch(...){pending_=false;return fail("Wardrobe backend failed; no game mutation was confirmed");}
    }
    WardrobeResult receive(WardrobeReply reply,std::uint64_t revision){
        if(!pending_||revision!=pending_revision_)return {false,"Ignored unmatched wardrobe reply"};pending_=false;
        if(pending_generation_!=catalog_generation_||revision!=revision_&&!pending_background_)return fail("Wardrobe filters changed; stale catalog discarded; refresh the selected source");
        if(!reply.ok||reply.status==WardrobeStatus::Unavailable||reply.status==WardrobeStatus::Failed){warming_=false;caps_={};if(pending_operation_==WardrobeOperation::Catalog||pending_operation_==WardrobeOperation::SceneSnapshot){catalog_ready_=false;selections_.clear();complete_categories_.clear();supplied_loaded_=false;}return fail(reply.message.empty()?"Wardrobe source is unavailable":reply.message);}
        if(reply.status==WardrobeStatus::Pending)return fail("Wardrobe reply did not complete");
        if(!reply.scene_snapshot_id.empty())scene_snapshot_id_=reply.scene_snapshot_id;
        if(reply.summary.size()>64||std::any_of(reply.summary.begin(),reply.summary.end(),[](const auto& line){return line.size()>1024;}))return fail("Wardrobe summary exceeds the bounded interface");summary_=std::move(reply.summary);
        if(pending_operation_==WardrobeOperation::Catalog||pending_operation_==WardrobeOperation::SceneSnapshot){
            catalog_ready_=false;caps_={};
            if(reply.categories.size()>1024||reply.items.size()>2048)return catalog_failure("Wardrobe catalog exceeds the bounded interface");
            if(reply.total_items>131072)return catalog_failure("Supplied catalog exceeds the resident metadata bound");
            if(reply.offset!=pending_offset_||reply.limit<1||reply.limit>50||reply.items.size()>50)return catalog_failure("Wardrobe catalog page metadata is invalid");
            if(reply.has_more&&(reply.items.empty()||reply.limit!=reply.items.size()||reply.total_items<=reply.offset+reply.items.size()))return catalog_failure("Wardrobe continuation does not advance within its total");
            std::set<std::string> categories,items;for(const auto& c:reply.categories)if(c.id.empty()||c.id.size()>128||c.label.size()>256||!categories.insert(c.id).second)return catalog_failure("Wardrobe category IDs are missing or duplicated");
            for(const auto& item:reply.items)if(item.id.empty()||item.id.size()>128||item.label.size()>256||!items.insert(item.id).second||!categories.contains(item.category))return catalog_failure("Wardrobe item IDs or categories are invalid");
            if(reply.items.empty()&&reply.status!=WardrobeStatus::VerifiedEmpty)return catalog_failure("No verified catalog items were supplied; empty output is not success");
            const bool same_catalog=!reply.catalog_id.empty()&&reply.catalog_id==catalog_id_;
            if(pending_background_&&!pending_category_.empty()&&!same_catalog)return catalog_failure("Catalog identity changed during warmup; waiting for the new prepared epoch");
            if(!same_catalog){selections_.clear();complete_categories_.clear();supplied_loaded_=false;}catalog_id_=reply.catalog_id;
            // Presentation does not change IDs, state, body/fit or mutation policy.
            for(std::size_t i=0;i<reply.items.size();++i){auto& item=reply.items[i];const auto category=std::find_if(reply.categories.begin(),reply.categories.end(),[&](const auto& c){return c.id==item.category;});
                const auto fallback=category!=reply.categories.end()&&!name_has_identifier(category->label)?category->label:std::string("clothing");
                item.label=readable_item_name(item.label,fallback,static_cast<std::size_t>(reply.offset)+i+1);
            }
            for(std::size_t i=0;i<reply.categories.size();++i)reply.categories[i].label=readable_item_name(reply.categories[i].label,"category",i+1);
            // Keep other resident categories when querying one indexed category.
            // Only that category is refreshed at offset zero; its continuation
            // pages append. Never repeatedly walk the unfiltered 88k-row index.
            const bool append=automatic_&&same_catalog&&(pending_offset_>0||!pending_category_.empty());
            const auto selected_id=item()?item()->id:std::string{};
            const auto selected_category=category()?category()->id:std::string{};
            if(append&&pending_offset_==0){std::erase_if(items_,[&](const auto& row){return row.category==pending_category_;});complete_categories_.erase(pending_category_);reindex_items();}
            if(append){if(items_.size()+reply.items.size()>131072)return catalog_failure("Supplied catalog exceeds the resident metadata bound");
                for(auto& row:reply.items){const auto old=item_lookup_.find(row.id);if(old==item_lookup_.end()){item_lookup_[row.id]=items_.size();category_items_[row.category].push_back(items_.size());items_.push_back(std::move(row));}else if(!(items_[old->second]==row))return catalog_failure("Conflicting item identity across catalog pages");}
            }else{items_=std::move(reply.items);complete_categories_.clear();supplied_loaded_=false;reindex_items();}
            categories_=std::move(reply.categories);category_index_=item_index_=0;
            const auto preferred=pending_background_&&!selected_category.empty()?selected_category:!pending_category_.empty()?pending_category_:items_.empty()?std::string{}:items_.front().category;
            for(std::size_t i=0;i<categories_.size();++i)if(categories_[i].id==preferred)category_index_=i;
            const auto visible=visible_items();for(std::size_t i=0;i<visible.size();++i)if(visible[i]->id==selected_id)item_index_=i;
            if(!pending_background_){page_offset_=reply.offset;page_limit_=reply.limit;total_items_=reply.total_items;has_more_=reply.has_more;}catalog_ready_=true;
            if(automatic_){
                // The initial page discovers categories. The existing indexed
                // backend can seek directly to any opened category, so global
                // continuation is unnecessary background work and steals UI
                // selection while the user is browsing a different category.
                auto_next_=!pending_background_&&reply.has_more&&!pending_category_.empty();
                if(pending_background_){
                    if(pending_category_.empty()){
                        browse_total_=reply.total_items;prefetch_categories_.clear();prefetch_cursor_=prefetch_offset_=0;
                        if(!reply.has_more){supplied_loaded_=true;warming_=false;for(const auto& c:categories_)complete_categories_.insert(c.id);}
                        else{for(const auto& c:categories_)prefetch_categories_.push_back(c.id);warming_=!prefetch_categories_.empty();}
                    }else if(reply.has_more){prefetch_offset_=reply.offset+static_cast<std::uint32_t>(reply.items.size());}
                    else{complete_categories_.insert(pending_category_);prefetch_offset_=0;++prefetch_cursor_;
                        if(prefetch_cursor_>=prefetch_categories_.size()){warming_=false;supplied_loaded_=items_.size()==browse_total_;if(!supplied_loaded_)return fail("Supplied catalog changed during warmup; cached rows remain available");}}
                }else if(!reply.has_more){if(pending_category_.empty())supplied_loaded_=true;else complete_categories_.insert(pending_category_);}
            }
        }
        caps_=reply.caps;
        message_=reply.message.empty()?(reply.status==WardrobeStatus::VerifiedEmpty?"Verified source is empty":reply.status==WardrobeStatus::Partial?"Partial catalog loaded; full coverage is not verified":"Verified wardrobe metadata loaded"):reply.message;
        return {true,message_};
    }
private:
    Backend backend_;WardrobeSource source_{};WardrobeBody body_{};WardrobeCaps caps_;
    bool automatic_{},auto_requested_{},auto_next_{},supplied_loaded_{};
    bool warming_{},pending_background_{};std::vector<std::string> prefetch_categories_;std::size_t prefetch_cursor_{};std::uint32_t prefetch_offset_{},browse_total_{};std::uint64_t catalog_generation_{},pending_generation_{};
    bool recovery_used_{},recovery_waiting_{},recovery_request_{},recovery_resume_{},unavailable_{},recovery_available_{true};std::uint64_t recovery_since_{};std::string recovery_epoch_;
    std::set<std::string> complete_categories_;
    bool pending_{},catalog_ready_{},gameplay_recovery_available_{},gameplay_recovery_pending_{};std::uint64_t revision_{},pending_revision_{};WardrobeOperation pending_operation_{};
    bool prepared_installed_{};
    bool binding_scope_ready_{};WardrobeBodyTag binding_scope_body_{WardrobeBodyTag::Unknown};std::uint64_t binding_scope_epoch_{};
    std::uint64_t now_{},pending_since_{};bool clock_ready_{},pending_clock_ready_{},read_only_timeout_{},preparation_known_{},preparation_available_{};std::string preparation_epoch_;
    std::uint32_t page_offset_{},page_limit_{50},pending_offset_{},total_items_{};bool has_more_{};
    std::size_t category_index_{},item_index_{};std::vector<WardrobeCategory> categories_;std::vector<WardrobeItem> items_;
    std::unordered_map<std::string,std::size_t> item_lookup_;std::map<std::string,std::vector<std::size_t>> category_items_;
    std::map<std::string,WardrobeSelection> selections_;std::vector<std::string> summary_;std::string scene_snapshot_id_,catalog_id_,category_filter_,pending_category_,message_{"Choose a source and refresh; wardrobe mutations are unavailable until qualified"};
    bool visible(const WardrobeItem& item)const {
        if(source_==WardrobeSource::Owned&&(!item.ownership_known||!item.owned))return false;
        if(source_==WardrobeSource::Scene&&!item.scene)return false;
        if(body_==WardrobeBody::Female)return item.body==WardrobeBodyTag::Female||item.body==WardrobeBodyTag::Any;
        if(body_==WardrobeBody::Male)return item.body==WardrobeBodyTag::Male||item.body==WardrobeBodyTag::Any;
        return true; // Current browses all returned metadata; compatibility is a separate mutation gate.
    }
    void reindex_items(){item_lookup_.clear();category_items_.clear();for(std::size_t i=0;i<items_.size();++i){item_lookup_[items_[i].id]=i;category_items_[items_[i].category].push_back(i);}}
    WardrobeResult catalog_failure(std::string text){warming_=false;supplied_loaded_=false;return fail(std::move(text));}
    void invalidate(){prepared_installed_=false;binding_scope_ready_=false;binding_scope_body_=WardrobeBodyTag::Unknown;binding_scope_epoch_=0;auto_requested_=auto_next_=supplied_loaded_=warming_=false;recovery_used_=recovery_waiting_=recovery_request_=unavailable_=false;prefetch_categories_.clear();prefetch_cursor_=prefetch_offset_=browse_total_=0;++catalog_generation_;complete_categories_.clear();++revision_;catalog_ready_=false;caps_={};categories_.clear();items_.clear();reindex_items();selections_.clear();category_index_=item_index_=0;page_offset_=total_items_=0;has_more_=false;catalog_id_.clear();category_filter_.clear();message_="Source/body changed; refresh to load verified metadata";}
    WardrobeResult fail(std::string text){message_=std::move(text);return {false,message_};}
    WardrobeResult done(std::string text){message_=std::move(text);return {true,message_};}
};
}
