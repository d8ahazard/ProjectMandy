#include "../src/trainer/trainer_model.hpp"
#include "../src/trainer/json.hpp"
#include "../src/trainer/reply_outbox.hpp"
#include <iostream>
#include <stdexcept>

namespace {
int checks{};
void check(bool value,const char* text){++checks;if(!value)throw std::runtime_error(text);}
mandy::WardrobeReply catalog(){
    using namespace mandy;WardrobeReply reply;reply.ok=true;reply.status=WardrobeStatus::Available;reply.catalog_id="frozen-v1";reply.scene_snapshot_id="scene-v1";reply.caps.browse=true;
    reply.categories={{"shirt","Shirts",WardrobeKind::Clothing},{"pants","Pants",WardrobeKind::Clothing},{"head","Mandy head",WardrobeKind::Identity},{"unknown","Unclassified",WardrobeKind::Unknown}};
    reply.items={{"shirt-f","shirt","Scene shirt",WardrobeBodyTag::Female,true,true,true,true},{"pants-f","pants","Scene pants",WardrobeBodyTag::Female,true,true,true,true},
        {"head-mandy","head","Mandy identity",WardrobeBodyTag::Current,true,false,false,true},{"unknown-item","unknown","Unclassified item",WardrobeBodyTag::Unknown,false,false,false,true},
        {"shirt-m","shirt","Male shirt",WardrobeBodyTag::Male,false,true,true,false},{"unproven-owned","shirt","Available female item",WardrobeBodyTag::Female,true,false,true,false}};
    return reply;
}
void readable_clothing_names(){
    using namespace mandy;auto reply=catalog();reply.items[0].label="0x12345678 / 0x44E21C90";reply.items[0].key=0x12345678;reply.items[0].state=0x44e21c90;
    WardrobeModel model([&](const auto&){return reply;});check(model.request(WardrobeOperation::Catalog).ok,"legacy scene IDs remain valid underlying metadata");
    const auto* item=model.item();check(item&&item->label=="Unidentified Shirts 1"&&item->key==0x12345678&&item->state==0x44e21c90&&item->id=="shirt-f","clothing presentation uses verified category plus ordinal without modifying authority");
    reply.items[0].label="Synthetic named shirt / 0x44E21C90";model.request(WardrobeOperation::Catalog);check(model.item()&&model.item()->label=="Synthetic named shirt","real metadata name keeps no state hash suffix");
    check(readable_item_name("Kit 0x12345678 / 0x44E21C90","Shoes",51)=="Unidentified Shoes 51","paged ordinals remain readable without inventing actual garment names");
}
void source_and_identity_tests(){
    using namespace mandy;WardrobeModel absent;check(!absent.request(WardrobeOperation::Catalog).ok&&!absent.all().ok&&!absent.none().ok,"missing backend/catalog never reports success");
    unsigned calls{};WardrobeRequest last;WardrobeModel wardrobe([&](const auto& query){++calls;last=query;return catalog();});
    check(wardrobe.request(WardrobeOperation::Catalog).ok&&wardrobe.catalog_ready(),"verified catalog accepted");
    check(wardrobe.visible_items().size()==1,"scene source shows actual scene items only");
    check(wardrobe.all().ok&&wardrobe.staged_count()==2,"All selects clothing categories and protects identity/unknown");
    check(wardrobe.none().ok&&wardrobe.staged_count()==2,"None stages clothing removal only");
    check(!wardrobe.request(WardrobeOperation::Apply).ok&&calls==1,"unqualified staged removal makes no backend mutation request");
    wardrobe.select_category(2);check(!wardrobe.stage_current().ok&&!wardrobe.toggle_current().ok,"identity cannot be selected for clothing replacement/removal");
    wardrobe.select_category(3);check(wardrobe.visible_items().size()==1&&!wardrobe.stage_current().ok,"Current browses unknown metadata without granting compatibility");
    wardrobe.set_source(WardrobeSource::Owned);wardrobe.set_body(WardrobeBody::Female);check(!wardrobe.catalog_ready()&&wardrobe.staged_count()==0,"source/body change invalidates previous catalog and staging");
    wardrobe.request(WardrobeOperation::Catalog);check(wardrobe.visible_items().size()==1,"ownership unknown is not treated as owned");
    check(last.source==WardrobeSource::Owned&&last.body==WardrobeBody::Female,"typed source/body reach backend");
    check(!wardrobe.request(WardrobeOperation::SceneSnapshot).ok,"Owned source cannot masquerade as a scene snapshot");
    wardrobe.set_source(WardrobeSource::FullCompatibleCatalog);wardrobe.set_body(WardrobeBody::Male);wardrobe.request(WardrobeOperation::Catalog);
    check(wardrobe.visible_items().size()==1&&!wardrobe.stage_current().ok,"male metadata can be browsed without claiming unverified compatibility");
    auto unverified=catalog();unverified.items[0].compatible=false;WardrobeModel current([&](const auto&){return unverified;});current.set_source(WardrobeSource::Owned);current.request(WardrobeOperation::Catalog);
    check(current.visible_items().size()==2&&!current.stage_current().ok,"Current shows known female/male returned metadata even when compatibility is unverified");
}
void mutation_gates_tests(){
    using namespace mandy;bool allow_remove{};unsigned mutations{};WardrobeRequest last;
    WardrobeModel wardrobe([&](const auto& query){last=query;if(query.operation==WardrobeOperation::Apply||query.operation==WardrobeOperation::Preview||query.operation==WardrobeOperation::RestoreScene)++mutations;auto reply=catalog();reply.caps={true,true,true,true,allow_remove,true};return reply;});
    wardrobe.request(WardrobeOperation::Catalog);wardrobe.all();check(wardrobe.request(WardrobeOperation::Apply).ok&&last.preserve_mandy_identity&&last.selections.size()==2,"qualified apply receives clothing-only typed plan with identity policy");
    wardrobe.none();check(!wardrobe.request(WardrobeOperation::Apply).ok&&mutations==1,"None cannot invoke an unqualified remove operation");
    allow_remove=true;wardrobe.request(WardrobeOperation::Capabilities);check(wardrobe.request(WardrobeOperation::Apply).ok&&std::all_of(last.selections.begin(),last.selections.end(),[](const auto& value){return !value.enabled&&value.category!="head";}),"qualified removal plan never includes protected identity");
    check(wardrobe.request(WardrobeOperation::RestoreScene).ok&&last.scene_snapshot_id=="scene-v1","restoration carries exact captured scene token");
    wardrobe.select_category(0);wardrobe.select_item(0);check(wardrobe.request(WardrobeOperation::Preview).ok&&last.selections.size()==1&&last.selections[0].enabled,"preview targets one verified compatible clothing item");
}
void async_and_validation_tests(){
    using namespace mandy;WardrobeModel pending([](const auto&){WardrobeReply reply;reply.ok=true;reply.status=WardrobeStatus::Pending;return reply;});
    check(pending.request(WardrobeOperation::Catalog).ok&&pending.pending(),"async metadata request waits for reply");const auto revision=pending.revision();
    check(!pending.request(WardrobeOperation::Catalog).ok,"one wardrobe request is outstanding");pending.set_source(WardrobeSource::Owned);
    check(!pending.receive(catalog(),revision).ok&&!pending.catalog_ready()&&!pending.pending(),"stale filter reply is discarded instead of becoming current inventory");
    auto empty=catalog();empty.items.clear();WardrobeModel invalid([&](const auto&){return empty;});check(!invalid.request(WardrobeOperation::Catalog).ok,"empty catalog is not invented success");
    empty.status=WardrobeStatus::VerifiedEmpty;empty.categories.clear();check(invalid.request(WardrobeOperation::Catalog).ok&&!invalid.all().ok,"explicitly verified empty source is shown without fake selection");
    auto duplicate=catalog();duplicate.items.push_back(duplicate.items.front());WardrobeModel bad([&](const auto&){return duplicate;});check(!bad.request(WardrobeOperation::Catalog).ok,"duplicate opaque IDs are refused");
    duplicate=catalog();duplicate.items.front().category="not-a-category";check(!bad.request(WardrobeOperation::Catalog).ok,"unknown category reference is refused");
}
void paging_tests(){
    using namespace mandy;std::vector<std::uint32_t> requested;
    WardrobeModel wardrobe([&](const auto& query){requested.push_back(query.offset);auto reply=catalog();reply.offset=query.offset;reply.limit=1;reply.total_items=2;reply.has_more=query.offset==0;reply.items={reply.items[query.offset?1:0]};return reply;});
    wardrobe.request(WardrobeOperation::Catalog);wardrobe.stage_current();check(wardrobe.has_more()&&wardrobe.next_page().ok&&wardrobe.page_offset()==1,"Next browses metadata page without loading assets");
    wardrobe.stage_current();check(wardrobe.staged_count()==2&&requested==std::vector<std::uint32_t>{0,1},"stable catalog token preserves deliberate selections across pages");
    check(!wardrobe.next_page().ok&&wardrobe.previous_page().ok&&wardrobe.page_offset()==0&&wardrobe.staged_count()==2,"Previous returns to first page and missing next page is explicit");
}
struct NoGame final:mandy::NativePort {unsigned calls{};bool available(std::string_view)const override{return false;}mandy::Slots call(std::string_view,std::initializer_list<std::uint64_t>)override{++calls;return {};}};
void ui_and_parser_tests(){
    using namespace mandy;NoGame native;Trainer trainer(native,{},{},{},[](const auto&){return catalog();});
    check(trainer.activate("wardrobe").ok&&trainer.page()=="wardrobe","Wardrobe is reachable in F4 root menu");
    check(trainer.set_number("wardrobe.source",1)&&trainer.set_number("wardrobe.body",1)&&!trainer.set_number("wardrobe.source",3),"source/body selectors have typed bounded choices");
    check(trainer.activate("wardrobe.refresh").ok&&trainer.activate("wardrobe.all").ok&&trainer.activate("wardrobe.none").ok,"catalog browsing and All/None work as reversible staging");
    check(!trainer.activate("wardrobe.apply").ok&&!trainer.activate("wardrobe.preview").ok&&native.calls==0,"UI never fakes a mutation or issues natives when backend is unqualified");
    std::string large="\""+std::string(70000,'x')+"\"";bool refused{};try{json::parse(large);}catch(...){refused=true;}check(refused,"normal transport retains64KiB bound");
    check(json::parse(large,1048576).text().size()==70000,"only explicit bounded metadata response accepts larger input");refused=false;try{json::parse("{}",2097152);}catch(...){refused=true;}check(refused,"metadata parser ceiling cannot be raised beyond1MiB");
}
void reply_outbox_tests(){
    using namespace mandy;bool locked=true;unsigned actions{},commits{};std::string reply,status;
    ReplyOutbox outbox([&](UiCommit kind,const std::string& data){if(locked)return false;++commits;(kind==UiCommit::Reply?reply:status)=data;return true;});
    ++actions;check(outbox.publish_reply("immutable action result")&&outbox.reply_pending(),"failed reply commit retains exact action result");
    outbox.flush();outbox.flush();check(actions==1&&commits==0,"retrying locked commit never reexecutes action");
    check(!outbox.publish_reply("different result"),"pending immutable reply cannot be overwritten");outbox.publish_status("old status");outbox.publish_status("latest status");
    locked=false;outbox.flush();check(reply=="immutable action result"&&status=="latest status"&&outbox.pending()==0&&actions==1,"unlocked commit publishes original reply and coalesced status once");
    bool throws=true;ReplyOutbox throwing([&](UiCommit,const std::string&){if(throws)throw std::runtime_error("temporary file lock");return true;});throwing.publish_reply("still immutable");check(throwing.reply_pending(),"writer exception preserves pending reply");throws=false;throwing.flush();check(!throwing.reply_pending(),"writer exception recovery commits without another action");
}
}
int main(){try{readable_clothing_names();source_and_identity_tests();mutation_gates_tests();async_and_validation_tests();paging_tests();ui_and_parser_tests();reply_outbox_tests();std::cout<<checks<<" wardrobe checks passed\n";return 0;}catch(const std::exception& error){std::cerr<<"FAIL: "<<error.what()<<'\n';return 1;}}
