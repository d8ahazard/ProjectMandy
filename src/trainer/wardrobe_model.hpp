// Original typed wardrobe staging model. Catalog metadata is supplied privately at runtime.
#pragma once
#include "display_names.hpp"
#include <algorithm>
#include <cstdint>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace mandy {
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
};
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
};
struct WardrobeResult {bool ok{};std::string message;};
inline const char* wardrobe_source(WardrobeSource value){switch(value){case WardrobeSource::Scene:return "scene";case WardrobeSource::Owned:return "owned";case WardrobeSource::FullCompatibleCatalog:return "full_compatible_catalog";}return "scene";}
inline const char* wardrobe_body(WardrobeBody value){switch(value){case WardrobeBody::Current:return "current";case WardrobeBody::Female:return "female";case WardrobeBody::Male:return "male";}return "current";}
inline const char* wardrobe_operation(WardrobeOperation value){switch(value){case WardrobeOperation::Catalog:return "catalog";case WardrobeOperation::SceneSnapshot:return "scene_snapshot";case WardrobeOperation::Capabilities:return "capabilities";case WardrobeOperation::Preview:return "preview";case WardrobeOperation::Apply:return "apply";case WardrobeOperation::RestoreScene:return "restore_scene";case WardrobeOperation::ClearKnown:return "clear_known";case WardrobeOperation::Cancel:return "cancel";case WardrobeOperation::Reset:return "reset";}return "capabilities";}
class WardrobeModel {
public:
    using Backend=std::function<WardrobeReply(const WardrobeRequest&)>;
    explicit WardrobeModel(Backend backend={}):backend_(std::move(backend)){}
    WardrobeSource source()const{return source_;}WardrobeBody body()const{return body_;}
    std::uint64_t revision()const{return revision_;}bool pending()const{return pending_;}bool catalog_ready()const{return catalog_ready_;}
    const std::string& message()const{return message_;}const auto& summary()const{return summary_;}const auto& categories()const{return categories_;}
    const WardrobeCaps& capabilities()const{return caps_;}std::size_t category_index()const{return category_index_;}std::size_t item_index()const{return item_index_;}
    void update_live_caps(WardrobeCaps caps){caps_=caps;}
    std::size_t staged_count()const{return selections_.size();}
    std::uint32_t page_offset()const{return page_offset_;}std::uint32_t total_items()const{return total_items_;}bool has_more()const{return has_more_;}
    bool set_source(WardrobeSource value){if(value!=source_){source_=value;invalidate();}return true;}
    bool set_body(WardrobeBody value){if(value!=body_){body_=value;invalidate();}return true;}
    const WardrobeCategory* category()const{return category_index_<categories_.size()?&categories_[category_index_]:nullptr;}
    std::vector<const WardrobeItem*> visible_items()const {
        std::vector<const WardrobeItem*> result;const auto* selected=category();if(!selected)return result;
        for(const auto& item:items_)if(item.category==selected->id&&visible(item))result.push_back(&item);
        return result;
    }
    const WardrobeItem* item()const{const auto values=visible_items();return item_index_<values.size()?values[item_index_]:nullptr;}
    bool select_category(std::size_t value){if(value>=categories_.size())return false;if(value!=category_index_||category_filter_!=categories_[value].id){++revision_;category_index_=value;category_filter_=categories_[value].id;item_index_=0;page_offset_=0;has_more_=false;}return true;}
    bool select_item(std::size_t value){auto values=visible_items();if(value>=values.size())return false;item_index_=value;const auto* c=category();auto selected=selections_.find(c->id);if(selected!=selections_.end()&&selected->second.enabled)selected->second.item=values[value]->id;return true;}
    std::string selection_label()const{const auto* c=category();if(!c)return "unavailable";if(c->kind!=WardrobeKind::Clothing)return "protected";auto i=selections_.find(c->id);return i==selections_.end()?"KEEP":i->second.enabled?"ON":"REMOVE";}
    WardrobeResult stage_current(){
        const auto* c=category();const auto* selected=item();if(!catalog_ready_||!c||c->kind!=WardrobeKind::Clothing)return fail("Only verified clothing categories can be staged; Mandy identity remains protected");
        if(!selected||!selected->compatible)return fail("Select a registered clothing state qualified for the runtime backend");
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
    std::string blocked(WardrobeOperation operation)const {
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
        if(operation==WardrobeOperation::Preview){const auto* c=category();const auto* selected=item();if(!caps_.preview)return "Preview is unavailable until complete recipes are qualified";if(!c||c->kind!=WardrobeKind::Clothing||!selected||!selected->compatible)return "Choose a registered clothing state";return {};}
        if(!caps_.apply)return "Apply is unavailable until complete recipes are qualified";
        if(selections_.empty())return "No clothing changes are staged";
        if(!caps_.remove&&std::any_of(selections_.begin(),selections_.end(),[](const auto& entry){return !entry.second.enabled;}))return "Category removal is not qualified; None cannot be applied";
        return {};
    }
    WardrobeResult next_page(){return has_more_?request(WardrobeOperation::Catalog,page_offset_+page_limit_):fail("No further verified catalog page is available");}
    WardrobeResult previous_page(){return page_offset_?request(WardrobeOperation::Catalog,page_offset_>page_limit_?page_offset_-page_limit_:0):fail("Already on the first catalog page");}
    WardrobeResult request(WardrobeOperation operation,std::uint32_t offset=0){
        const auto why=blocked(operation);if(!why.empty())return fail(why);
        WardrobeRequest query;query.operation=operation;query.source=source_;query.body=body_;query.revision=revision_;query.scene_snapshot_id=scene_snapshot_id_;
        if(offset>1000000)return fail("Catalog page offset exceeds the bounded interface");query.offset=offset;
        if(operation==WardrobeOperation::Catalog)query.category=category_filter_;else if(const auto* c=category())query.category=c->id;if(const auto* selected=item())query.item=selected->id;
        if(operation==WardrobeOperation::Preview)query.selections.push_back({query.category,query.item,true});
        else for(const auto& [id,value]:selections_){(void)id;query.selections.push_back(value);}
        if(operation==WardrobeOperation::Cancel){try{auto reply=backend_(query);message_=reply.message;return {reply.ok,message_};}catch(...){return fail("Wardrobe cancellation could not be requested; no cancellation confirmed");}}
        pending_=true;pending_revision_=revision_;pending_operation_=operation;pending_offset_=offset;pending_category_=query.category;
        try{auto reply=backend_(query);if(reply.status==WardrobeStatus::Pending){message_=reply.message.empty()?"Wardrobe request queued":reply.message;return {true,message_};}return receive(std::move(reply),query.revision);}
        catch(...){pending_=false;return fail("Wardrobe backend failed; no game mutation was confirmed");}
    }
    WardrobeResult receive(WardrobeReply reply,std::uint64_t revision){
        if(!pending_||revision!=pending_revision_)return {false,"Ignored unmatched wardrobe reply"};pending_=false;
        if(revision!=revision_)return fail("Wardrobe filters changed; stale catalog discarded; refresh the selected source");
        if(!reply.ok||reply.status==WardrobeStatus::Unavailable||reply.status==WardrobeStatus::Failed){caps_={};if(pending_operation_==WardrobeOperation::Catalog||pending_operation_==WardrobeOperation::SceneSnapshot){catalog_ready_=false;selections_.clear();}return fail(reply.message.empty()?"Wardrobe source is unavailable":reply.message);}
        if(reply.status==WardrobeStatus::Pending)return fail("Wardrobe reply did not complete");
        if(!reply.scene_snapshot_id.empty())scene_snapshot_id_=reply.scene_snapshot_id;
        if(reply.summary.size()>64||std::any_of(reply.summary.begin(),reply.summary.end(),[](const auto& line){return line.size()>1024;}))return fail("Wardrobe summary exceeds the bounded interface");summary_=std::move(reply.summary);
        if(pending_operation_==WardrobeOperation::Catalog||pending_operation_==WardrobeOperation::SceneSnapshot){
            catalog_ready_=false;caps_={};
            if(reply.categories.size()>256||reply.items.size()>2048)return fail("Wardrobe catalog exceeds the bounded interface");
            if(reply.offset!=pending_offset_||reply.limit<1||reply.limit>50||reply.items.size()>50)return fail("Wardrobe catalog page metadata is invalid");
            std::set<std::string> categories,items;for(const auto& c:reply.categories)if(c.id.empty()||c.id.size()>128||c.label.size()>256||!categories.insert(c.id).second)return fail("Wardrobe category IDs are missing or duplicated");
            for(const auto& item:reply.items)if(item.id.empty()||item.id.size()>128||item.label.size()>256||!items.insert(item.id).second||!categories.contains(item.category))return fail("Wardrobe item IDs or categories are invalid");
            if(reply.items.empty()&&reply.status!=WardrobeStatus::VerifiedEmpty)return fail("No verified catalog items were supplied; empty output is not success");
            if(reply.catalog_id.empty()||reply.catalog_id!=catalog_id_)selections_.clear();catalog_id_=std::move(reply.catalog_id);
            // Presentation does not change IDs, state, body/fit or mutation policy.
            for(std::size_t i=0;i<reply.items.size();++i){auto& item=reply.items[i];const auto category=std::find_if(reply.categories.begin(),reply.categories.end(),[&](const auto& c){return c.id==item.category;});
                const auto fallback=category!=reply.categories.end()&&!name_has_identifier(category->label)?category->label:std::string("clothing");
                item.label=readable_item_name(item.label,fallback,static_cast<std::size_t>(reply.offset)+i+1);
            }
            for(std::size_t i=0;i<reply.categories.size();++i)reply.categories[i].label=readable_item_name(reply.categories[i].label,"category",i+1);
            categories_=std::move(reply.categories);items_=std::move(reply.items);category_index_=item_index_=0;
            const auto preferred=!pending_category_.empty()?pending_category_:items_.empty()?std::string{}:items_.front().category;
            for(std::size_t i=0;i<categories_.size();++i)if(categories_[i].id==preferred)category_index_=i;
            page_offset_=reply.offset;page_limit_=reply.limit;total_items_=reply.total_items;has_more_=reply.has_more;catalog_ready_=true;
        }
        caps_=reply.caps;
        message_=reply.message.empty()?(reply.status==WardrobeStatus::VerifiedEmpty?"Verified source is empty":reply.status==WardrobeStatus::Partial?"Partial catalog loaded; full coverage is not verified":"Verified wardrobe metadata loaded"):reply.message;
        return {true,message_};
    }
private:
    Backend backend_;WardrobeSource source_{};WardrobeBody body_{};WardrobeCaps caps_;
    bool pending_{},catalog_ready_{};std::uint64_t revision_{},pending_revision_{};WardrobeOperation pending_operation_{};
    std::uint32_t page_offset_{},page_limit_{50},pending_offset_{},total_items_{};bool has_more_{};
    std::size_t category_index_{},item_index_{};std::vector<WardrobeCategory> categories_;std::vector<WardrobeItem> items_;
    std::map<std::string,WardrobeSelection> selections_;std::vector<std::string> summary_;std::string scene_snapshot_id_,catalog_id_,category_filter_,pending_category_,message_{"Choose a source and refresh; wardrobe mutations are unavailable until qualified"};
    bool visible(const WardrobeItem& item)const {
        if(source_==WardrobeSource::Owned&&(!item.ownership_known||!item.owned))return false;
        if(source_==WardrobeSource::Scene&&!item.scene)return false;
        if(body_==WardrobeBody::Female)return item.body==WardrobeBodyTag::Female||item.body==WardrobeBodyTag::Any;
        if(body_==WardrobeBody::Male)return item.body==WardrobeBodyTag::Male||item.body==WardrobeBodyTag::Any;
        return true; // Current browses all returned metadata; compatibility is a separate mutation gate.
    }
    void invalidate(){++revision_;catalog_ready_=false;caps_={};categories_.clear();items_.clear();selections_.clear();category_index_=item_index_=0;page_offset_=total_items_=0;has_more_=false;catalog_id_.clear();category_filter_.clear();message_="Source/body changed; refresh to load verified metadata";}
    WardrobeResult fail(std::string text){message_=std::move(text);return {false,message_};}
    WardrobeResult done(std::string text){message_=std::move(text);return {true,message_};}
};
}
