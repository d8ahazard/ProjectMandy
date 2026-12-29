#include "../src/trainer/trainer_model.hpp"
#include "../src/trainer/json.hpp"
#include "../src/trainer/reply_outbox.hpp"
#include "../src/trainer/wardrobe_recovery.hpp"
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
void dressing_category_pages(){
    using namespace mandy;
    struct NoNatives:NativePort{bool available(std::string_view)const override{return false;}Slots call(std::string_view,std::initializer_list<std::uint64_t>)override{throw std::runtime_error("No native calls expected");}} port;
    WardrobeRequest last;unsigned previews{};
    Trainer trainer(port,{}, {}, {}, [&](const WardrobeRequest& query){last=query;auto out=catalog();out.caps.preview=out.caps.preserve_identity=true;if(query.operation==WardrobeOperation::Preview)++previews;return out;});
    trainer.activate("settings.experimental");check(trainer.activate("wardrobe.refresh").ok,"initial metadata loads for category menu");
    trainer.set_page("wardrobe");check(trainer.select("wardrobe.open.shirt")&&trainer.select("wardrobe.open.pants"),"normal wardrobe exposes discovered clothes as named categories");
    check(!trainer.select("wardrobe.open.head")&&!trainer.select("wardrobe.open.unknown"),"identity and unclassified groups stay out of normal dressing categories");
    check(trainer.activate("wardrobe.open.pants").ok&&trainer.page_title()=="Wardrobe / Pants","opening indexed category uses resident metadata without a redundant backend request");
    check(trainer.select("wardrobe.wear.pants-f")&&trainer.activate("wardrobe.wear.pants-f").ok&&previews==1&&last.preserve_mandy_identity,"direct clothing choice delegates to existing qualified identity-preserving preview");
    trainer.back();check(trainer.page()=="wardrobe","category back returns to dressing menu");
    trainer.set_number("wardrobe.source",0);check(!trainer.activate("wardrobe.wear.pants-f").ok&&previews==1,"filter invalidation removes stale wearable routes before any new mutation");
    trainer.set_page("wardrobe_more");check(!trainer.select("wardrobe.source")&&!trainer.select("wardrobe.refresh")&&!trainer.select("wardrobe.next"),"no manual source/load/page picker remains in visible Advanced");trainer.set_page("wardrobe.transport");check(trainer.select("wardrobe.category")&&trainer.select("wardrobe.item"),"unlinked legacy transport IDs retain compatibility");
    check(trainer.load_feature_catalogue(R"({"version":1,"build":1794606036,"entries":[{"kind":"weapon","key":"0x12345678","label":"Weapon 0x12345678","category":"fixture","source":"synthetic"},{"kind":"weapon","key":"0x2","label":"Synthetic pistol","category":"fixture","source":"synthetic"}]})"),"synthetic mixed-name catalogue loaded");
    trainer.set_page("weapons");check(trainer.select("weapons.catalog.0"),"weapon primary menu opens actual metadata categories");trainer.activate("weapons.catalog.0");check(trainer.select("weapons.select.0x0000000012345678:0x00000000")&&trainer.select("weapons.select.0x0000000000000002:0x00000000"),"distinct weapon identities remain distinct even when one name is unidentified");
    check(trainer.activate("weapons.unidentified").ok&&trainer.select("weapons.unknown.12345678"),"unidentified catalogue remains explicitly accessible in Advanced");
    check(trainer.activate("weapons.unknown.12345678").ok&&trainer.number("weapons.item")==0&&trainer.page()=="weapons.advanced","unidentified selection keeps original raw selector index without a native call");
}

void studio_tests(){
    using namespace mandy;using namespace mandy::studio;
    CompositionSubject owned{};owned.ped={1,2};owned.model=2;owned.persona=3;owned.process_token=4;
    for(unsigned key:{10,20})owned.parts.push_back({key,2,3,4,CompositionKind::Clothing,true,5,6,true,CompositionSource::ActualActor,true});
    auto fresh=owned;std::reverse(fresh.parts.begin(),fresh.parts.end());
    check(registered_snapshot(owned,fresh),"keyed source validation accepts identical rows in a different order");
    fresh.parts[0].source_extra++;check(!registered_snapshot(owned,fresh),"source flags must match");
    fresh=owned;fresh.parts[0].registered=false;check(!registered_snapshot(owned,fresh),"observation without registration is insufficient");
    fresh=owned;fresh.parts[0].requested_state++;check(!registered_snapshot(owned,fresh),"request state is checked separately");
    const Piece tights{1,20,3},shorts{2,21,3},shoes{3,22,4},top{4,23,5};
    const Outfit displayed{top,tights};
    check(verified_selection(displayed,tights,true)&&!matches(displayed,replacing({top,shoes,shorts},tights)),"a verified choice survives automatic removal of conflicting layers");
    check(!verified_selection(displayed,shorts,true)&&!verified_selection(displayed,{1,21,3},true),"wrong item or variant cannot be confirmed");
    check(!verified_selection(displayed,tights,false)&&!verified_selection({tights,tights},tights,true),"unverified or duplicate parts cannot qualify");
    check(changes(displayed,displayed).empty(),"keeping the displayed outfit requires no second native mutation");
    PreviewLease lease;
    check(!lease.reusable(0,1,true),"unheld preview is never a resident source");
    lease.arm(25,3);
    check(lease.reusable(4024,3,true)&&!lease.reusable(4025,3,true),"a nearby highlight shares a bounded provider interval");
    check(!lease.reusable(50,2,true)&&!lease.reusable(50,3,false),"actor or outfit change invalidates provider reuse");
    Highlight h;h.focus("first",100);h.focus("second",230);
    check(!h.ready(290)&&h.ready(410)&&h.id=="second","scrolling drops obsolete preview requests");
    h.handled=true;h.focus("second",440);check(!h.ready(999),"same highlight is never resubmitted");
    h.focus({},999);check(!h.ready(1200),"leaving a row disarms try-on");
    Outfit before{{1,10,100},{2,10,200}},after=replacing(before,{3,10,100});
    check(contains(after,{2,10,200})&&contains(after,{3,10,100})&&!contains(after,before[0]),"one item replaces its own category");
    const auto delta=changes(before,after);
    check(delta.size()==2&&delta.front().kind==WardrobeFlowChangeKind::Merge&&delta.back().kind==WardrobeFlowChangeKind::Remove,"new piece goes on before obsolete clothing is removed");
    check(changes(before,before).empty()&&changes(before,replacing(before,{1,11,100})).size()==1,"no-op and same-key state changes");
    check(matches(before,*decode(json::dump(encode(before,99)),99))&&!decode(json::dump(encode(before,99)),33),"serialized choices are per lead");
    check(!decode("{bad",99)&&!decode(json::dump(encode({before[0],before[0]},99)),99)&&!decode(json::dump(encode({{1,1,0}},99)),99),"malformed, duplicate or untyped outfits rejected");
    NoGame native;auto data=catalog();data.items.clear();data.categories={{"0x00000321","Shirts",WardrobeKind::Clothing}};data.caps={true,true,true,false,true,true,true,true};
    for(unsigned i=0;i<83;++i){WardrobeItem item;item.id="shirt"+std::to_string(i);item.category="0x00000321";item.body=WardrobeBodyTag::Female;item.application_mapped=true;item.label=i?"Crew "+std::to_string(i):"Weekend polo";item.key=i+1;item.state=10;item.compatible=true;data.items.push_back(item);}
    data.limit=100;data.total_items=83;
    Trainer t(native,{},{},{},[&](const WardrobeRequest&){return data;});
    std::string action;t.configure_studio([&](std::string id){action=id;return ActionResult{true,"OK"};});
    t.activate("settings.experimental");check(t.install_prepared_wardrobe(data).ok,"studio prepared catalog");t.set_wardrobe_binding_scope(true,WardrobeBodyTag::Female);t.update_wardrobe_caps(data.caps);t.show(true);t.set_page("wardrobe");t.prepare_menu_snapshot();
    check(t.search_supported()&&t.search_page()=="wardrobe.search"&&t.toggled("wardrobe.live"),"wardrobe has search and preview");
    check(t.activate("wardrobe.open.0x00000321").ok&&t.rows().size()==3,"long categories split into bounded ranges");
    t.set_page("wardrobe.search");check(t.search_items("POLO").ok&&t.rows().size()==1&&t.highlighted_garment()=="shirt0","search resolves exact visible item");
    check(t.activate("wardrobe.pick.shirt0").ok&&action=="keep.shirt0","explicit keep uses exact displayed option");
    t.activate("wardrobe.live");check(t.highlighted_garment().empty(),"live preview can be disabled");
    t.studio_worn({{"studio.remove.1","Current shorts"},{"studio.remove.2","Current top"}});
    t.set_page("wardrobe.clear.menu");check(t.select("studio.remove.1")&&t.activate("studio.remove.1").ok&&action=="studio.remove.1","single worn item is sent to the removal handler");
    t.studio_worn({{"studio.remove.2","Current top"}});
    check(!t.select("studio.remove.1")&&t.select("studio.remove.2"),"removed items disappear and remaining items survive");
    check(t.activate("wardrobe.clear").ok&&action=="wardrobe.clear","all clothing has a separate explicit action");
    t.studio_slot(2,"Weekend polo");t.prepare_menu_snapshot();t.set_page("wardrobe.outfits");
    check(t.select("studio.load.2")&&!t.select("studio.load.3"),"only occupied slots can be loaded");
}
void indexed_dressing_tests(){
    using namespace mandy;NoGame native;WardrobeRequest last;unsigned apply{};
    auto data=catalog();data.items.clear();data.categories={{"shirt","Shirts",WardrobeKind::Clothing}};
    data.caps={true,true,true,false,true,true,true,true};
    for(auto [id,key,state]:{std::tuple{"a",1u,10u},std::tuple{"b",1u,11u},std::tuple{"c",2u,10u}}){WardrobeItem item;item.id=id;item.category="shirt";item.label="Same supplied name";item.key=key;item.state=state;item.compatible=true;if(key==1){item.variant_group="verified-shirt";item.variant_group_verified=true;}data.items.push_back(item);}
    Trainer trainer(native,{},{},{},[&](const WardrobeRequest& query){last=query;if(query.operation==WardrobeOperation::Apply)++apply;return data;});
    trainer.activate("settings.experimental");trainer.activate("wardrobe.refresh");trainer.set_page("wardrobe");
    check(trainer.select("wardrobe.clear.menu")&&!trainer.select("wardrobe.source")&&!trainer.select("wardrobe.refresh"),"normal clothing menu has Clear and actual categories without source or load controls");
    trainer.activate("wardrobe.open.shirt");check(trainer.rows().size()==2,"same native item states share one row while a distinct same-name item remains separate");
    check(trainer.select("wardrobe.pick.a")&&trainer.suffix(trainer.rows()[trainer.cursor()])=="State 1/2","actual metadata states expose a side selector");
    trainer.adjust(1);check(trainer.suffix(trainer.rows()[trainer.cursor()])=="State 2/2","side selection changes only the chosen native state");
    check(trainer.activate("wardrobe.pick.a").ok&&last.item=="b"&&last.operation==WardrobeOperation::Preview,"Enter applies selected exact state through qualified preview");
    check(trainer.activate("wardrobe.clear.category.shirt").ok&&apply==1&&last.selections.size()==1&&!last.selections[0].enabled&&last.selections[0].category=="shirt","category Clear submits only one protected clothing category through existing apply gates");
}
void variant_transport_tests(){
    using namespace mandy;NoGame native;auto data=catalog();data.items.clear();data.categories={{"shirt","Shirts",WardrobeKind::Clothing}};
    const auto wire=json::parse(R"([{"id":"a","variant_group":"shirt:0x00000001","variant_group_verified":true},{"id":"b","variant_group":"shirt:0x00000001","variant_group_verified":true},{"id":"c","variant_group":"shirt:0x00000001","variant_group_verified":false}])");
    unsigned state=10;for(const auto& row:std::get<json::Value::Array>(wire.data)){WardrobeItem item;item.id=row.get("id")->text();item.category="shirt";item.label="Supplied garment";item.key=1;item.state=state++;
        set_verified_wardrobe_variant(item,row.get("variant_group")->text(),row.get("variant_group_verified")->boolean());data.items.push_back(item);}
    Trainer trainer(native,{},{},{},[&](const WardrobeRequest&){return data;});trainer.activate("wardrobe.refresh");trainer.activate("wardrobe.open.shirt");
    check(trainer.rows().size()==2&&trainer.select("wardrobe.pick.a")&&trainer.suffix(trainer.rows()[trainer.cursor()])=="State 1/2","JSON verified relationships reach the trainer while unverified entries stay separate");
    auto malformed=data.items.front();set_verified_wardrobe_variant(malformed,"pants:0x00000001",true);check(!malformed.variant_group_verified&&malformed.variant_group.empty(),"A category mismatch cannot manufacture a verified variant relationship");
    set_verified_wardrobe_variant(malformed,"shirt:0x00000002",true);check(!malformed.variant_group_verified,"A native-key mismatch stays honestly ungrouped");
    set_verified_wardrobe_variant(malformed,std::string(161,'x'),true);check(!malformed.variant_group_verified,"Variant relationship text remains bounded");
}
void paused_tree_and_prepared_mapping_tests(){
    using namespace mandy;NoGame port;WardrobeRequest last;unsigned calls{};
    auto data=catalog();data.caps={true,true,true,false,true,true,true,true};
    data.items.resize(2);data.items[0].key=1;data.items[0].state=10;data.items[1].key=2;data.items[1].state=20;
    Trainer trainer(port,{},{},{},[&](const WardrobeRequest& q){last=q;++calls;return data;});
    trainer.activate("settings.experimental");trainer.activate("wardrobe.refresh");trainer.prepare_menu_snapshot();
    const auto page=trainer.page();const auto category=trainer.wardrobe().category_index();const auto before=calls;
    check(trainer.menu_pages().contains("wardrobe.open.shirt")&&trainer.menu_pages().contains("wardrobe.open.pants"),"all resident categories are published before native pause navigation");
    check(trainer.rows("wardrobe.open.pants").front().id=="wardrobe.pick.pants-f","non-current category snapshot contains real choices, not a load action");
    check(trainer.page()==page&&trainer.wardrobe().category_index()==category&&calls==before,"arbitrary page snapshot reads neither navigate nor call a metadata/game backend");
    const auto& rows=trainer.rows("wardrobe");const auto at=std::find_if(rows.begin(),rows.end(),[](const Row& r){return r.id=="wardrobe.open.pants";});
    check(at!=rows.end()&&at->kind==Kind::Page,"native categories use actual Page rows with stable destinations");
    check(!trainer.activate_on_enter(*at)&&trainer.activate_on_enter(Row{"apply","Apply",Kind::Action})&&trainer.activate_on_enter(Row{"toggle","Toggle",Kind::Toggle}),"shared model describes native Enter behavior for pages, actions and toggles");
    check(trainer.activate_on_enter(Row{"replacement.model","Model",Kind::Number})&&!trainer.activate_on_enter(Row{"player.health","Health",Kind::Number}),"only numbers whose existing Enter applies gameplay are marked for controlled resume");
    check(trainer.activate("wardrobe.pick.pants-f").ok&&last.item=="pants-f"&&last.operation==WardrobeOperation::Preview,"item dispatch selects its exact category without relying on paused frontend navigation");
    data.items[1].compatible=false;data.items[1].application_blocker="Wrong body profile";
    trainer.activate("wardrobe.refresh");trainer.prepare_menu_snapshot();
    const auto& pants=trainer.rows("wardrobe.open.pants");
    check(trainer.blocked(pants.front())=="Wrong body profile","disabled clothing row explains the selected item's actual blocker before dispatch");
    const auto rejected=calls;check(!trainer.activate(pants.front().id).ok&&calls==rejected,"unusable item cannot call the application backend despite global capabilities");

    WardrobeItem first;first.id="blue";first.category="shirt";first.key=101;first.state=11;first.body=WardrobeBodyTag::Female;first.label="Prepared coat";first.compatible=true;
    auto second=first;second.id="red";second.key=102;second.state=12;
    set_prepared_wardrobe_metadata(first,true,{},"coat","blue","Blue",{},true,true,false);
    set_prepared_wardrobe_metadata(second,true,{},"coat","red","Red",{},true,true,false);
    data.items={first,second};data.categories={{"shirt","Shirts",WardrobeKind::Clothing}};
    Trainer families(port,{},{},{},[&](const WardrobeRequest& q){last=q;return data;});families.activate("settings.experimental");families.activate("wardrobe.refresh");families.prepare_menu_snapshot();
    const auto& garments=families.rows("wardrobe.open.shirt");check(garments.size()==1&&garments.front().kind==Kind::Page,"only proved definition family links combine distinct native keys into a garment family");
    const auto& variants=families.rows(garments.front().id);check(variants.size()==2&&variants.front().label=="Blue"&&variants.back().label=="Red","family side page shows actual variant labels and exact wear IDs");
    check(families.activate("wardrobe.wear.red").ok&&last.item=="red","choosing a prepared variant applies that exact state");
    WardrobeItem invalid=first;set_prepared_wardrobe_metadata(invalid,true,{},"coat","red","Red",{},false,true,false);
    check(!invalid.family_verified&&!invalid.variant_verified&&invalid.family_id.empty(),"an unproven family never gains grouping authority from its name");
    set_prepared_wardrobe_metadata(first,true,{},"coat","blue","Blue","garden",true,true,true,"Garden Collection");
    set_prepared_wardrobe_metadata(second,true,{},"coat","red","Red","garden",true,true,true,"Garden Collection");
    data.items={first,second};Trainer styles(port,{},{},{},[&](const WardrobeRequest&){return data;});styles.activate("settings.experimental");styles.activate("wardrobe.refresh");styles.prepare_menu_snapshot();
    const auto& style_root=styles.rows("wardrobe.styles.shirt");check(style_root.size()==1&&style_root.front().label=="Garden Collection","style filter uses actual proved collection labels");
    const auto& style_rows=styles.rows(style_root.front().id);check(style_rows.size()==1&&style_rows.front().kind==Kind::Page,"collection filter retains the real garment family");
    check(styles.rows(style_rows.front().id).size()==2,"collection family retains its two actual variants");
}
void bulk_prepared_browse_tests(){
    using namespace mandy;NoGame port;unsigned calls{};Trainer trainer(port,{},{},{},[&](const WardrobeRequest&){++calls;return WardrobeReply{};});
    WardrobeReply prepared;prepared.ok=true;prepared.status=WardrobeStatus::Available;prepared.catalog_id="complete-offline-generation";
    prepared.categories={{"0x00000321","Invented tops",WardrobeKind::Clothing}};
    for(unsigned i=0;i<80;++i){WardrobeItem item;item.id="prepared-"+std::to_string(i);item.category=prepared.categories.front().id;item.label="Invented named top "+std::to_string(i);item.key=i+1;item.state=3;item.application_mapped=true;item.body=WardrobeBodyTag::Female;item.compatible=item.preparation_available=item.binding_available=true;prepared.items.push_back(item);}
    prepared.total_items=static_cast<std::uint32_t>(prepared.items.size());
    check(trainer.install_prepared_wardrobe(prepared).ok&&trainer.wardrobe().browse_ready()&&trainer.wardrobe().browse_items()==80,"whole prelaunch generation seeds more than a broker page before native browsing");
    const auto* item=trainer.wardrobe().find_item("prepared-70");check(item&&!item->compatible&&!item->preparation_available&&!item->binding_available,"bulk input cannot smuggle current-process authority through cached booleans");
    trainer.advance(1);trainer.wardrobe().set_preparation("legacy-broker:9",false,"Unavailable");trainer.activate("wardrobe.refresh");trainer.prepare_menu_snapshot();
    check(calls==0&&trainer.wardrobe().browse_ready()&&trainer.rows("wardrobe.open.0x00000321").size()==80,"first open, explicit refresh and legacy broker heartbeat cannot restart builders or page warmup after seeding");
    check(trainer.set_wardrobe_binding_scope(true,WardrobeBodyTag::Female,1)&&!trainer.set_wardrobe_binding_scope(true,WardrobeBodyTag::Female,1),"actor qualification updates eligibility only when its scope changes");
    check(trainer.wardrobe().find_item("prepared-70")->binding_available&&!trainer.wardrobe().find_item("prepared-70")->compatible,"qualified passive binding is not falsely reported as verified registration or physical fit");
    check(!trainer.wardrobe().item_blocked("prepared-70").empty(),"passive reads alone cannot qualify the mutation/composition backend");
    trainer.update_wardrobe_caps({true,true,true,false,true,true,true,true});check(trainer.wardrobe().item_blocked("prepared-70").empty(),"separate qualified composition capability permits exact selected-item validation");
    trainer.set_wardrobe_binding_scope(true,WardrobeBodyTag::Male,2);check(!trainer.wardrobe().find_item("prepared-70")->binding_available&&trainer.wardrobe().item_blocked("prepared-70")=="This garment belongs to a different body profile","actor handoff invalidates prior eligible garments before dispatch");
    auto broken=prepared;broken.items.back().id=broken.items.front().id;check(!trainer.install_prepared_wardrobe(broken).ok&&trainer.wardrobe().browse_items()==80,"invalid replacement seed leaves the previous valid resident generation intact");
    broken=prepared;broken.has_more=true;check(!trainer.install_prepared_wardrobe(broken).ok,"bulk seed rejects partial paging disguised as a whole generation");
}
void automatic_catalog_tests(){
    using namespace mandy;std::vector<std::string> requested;
    WardrobeModel model([&](const WardrobeRequest& q){requested.push_back(q.category);auto out=catalog();out.categories.resize(2);const bool pants=q.category=="pants";out.items={out.items[pants?1:0]};out.offset=0;out.limit=1;out.total_items=q.category.empty()?2:1;out.has_more=q.category.empty();return out;});
    model.set_source(WardrobeSource::FullCompatibleCatalog);model.automatic_catalog(true);model.pump();model.pump();model.pump();
    check(requested==std::vector<std::string>{"","shirt","pants"}&&model.browse_ready(),"all categories prefetch automatically without opening a menu");
    model.select_category(1);check(model.visible_items().size()==1&&model.item()->id=="pants-f"&&model.supplied_catalog_loaded(),"selected category is already resident before F4");
    model.select_category(0);model.pump();model.select_category(1);model.pump();check(requested.size()==3&&model.item()->id=="pants-f","category navigation never emits a load-more request after warmup");
    model.set_body(WardrobeBody::Female);check(!model.browse_ready()&&!model.catalog_ready(),"body change invalidates all resident completion authority");
}
void externally_recovered_metadata_generation(){
    using namespace mandy;unsigned requests{};
    WardrobeModel model([&](const WardrobeRequest&){++requests;WardrobeReply reply;reply.ok=true;reply.status=WardrobeStatus::Pending;return reply;});
    model.set_source(WardrobeSource::FullCompatibleCatalog);model.automatic_catalog(true);
    model.set_preparation("invented-index:1",true,"Ready",false);model.advance(0);model.advance(5000);
    check(model.browse_unavailable()&&requests==1,"timed-out read-only metadata stops without an automatic restart budget");
    model.set_preparation("invented-index:1",true,"Same stale broker",false);model.advance(5001);
    check(model.browse_unavailable()&&requests==1,"the same broker generation cannot clear the timeout latch");
    model.set_preparation("invented-index:2",true,"New healthy broker",false);model.advance(5002);
    check(!model.browse_unavailable()&&requests==2,"an independently restarted healthy broker restores metadata browsing");
    model.advance(10002);
    check(model.browse_unavailable()&&!model.take_read_only_recovery(),"new readiness never manufactures another automatic restart budget");
}
void asynchronous_category_browsing(){
    using namespace mandy;NoGame native;std::vector<WardrobeRequest> requests;
    Trainer trainer(native,{},{},{},[&](const WardrobeRequest& query){requests.push_back(query);WardrobeReply out;out.ok=true;out.status=WardrobeStatus::Pending;return out;});
    trainer.advance(1);check(requests.size()==1&&requests.back().category.empty(),"startup begins asynchronous category discovery without F4");
    auto reply=catalog();reply.categories.resize(2);reply.items={reply.items[0]};reply.limit=1;reply.total_items=3;reply.has_more=true;
    trainer.receive_wardrobe(reply,requests.back().revision);trainer.advance(2);
    check(requests.back().category=="shirt"&&requests.back().offset==0,"idle startup prefetches first category instead of waiting for a click");
    reply.total_items=1;reply.has_more=false;trainer.receive_wardrobe(reply,requests.back().revision);trainer.advance(3);
    check(requests.back().category=="pants"&&requests.back().offset==0,"all categories are queued independently of visible selection");
    reply=catalog();reply.categories.resize(2);reply.items={reply.items[1]};reply.items[0].compatible=false;reply.limit=1;reply.total_items=2;reply.has_more=true;
    trainer.receive_wardrobe(reply,requests.back().revision);trainer.advance(4);
    check(requests.back().category=="pants"&&requests.back().offset==1,"startup drains exact category continuation pages");
    reply.items[0].id="pants-second";reply.items[0].label="Second supplied pants";reply.offset=1;reply.has_more=false;
    trainer.receive_wardrobe(reply,requests.back().revision);const auto count=requests.size();
    check(trainer.activate("wardrobe.open.pants").ok&&trainer.page()=="wardrobe.open.pants"&&trainer.rows().size()==2&&trainer.select("wardrobe.wear.pants-f"),"opening a warmed category exposes both cached pages");
    check(!trainer.activate("wardrobe.wear.pants-f").ok&&native.calls==0,"cached unqualified metadata never grants mutation authority");
    trainer.update_wardrobe_caps({true});check(trainer.select("wardrobe.wear.pants-second"),"capability refresh retains cached rows");
    trainer.advance(5);check(requests.size()==count,"opening completed categories does not request metadata");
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
void retained_recovery_reaches_authority_without_new_intent(){
    using namespace mandy;NoGame native;unsigned reset_requests=0,appearance_intents=0,appearance_completions=0;std::uint64_t original_revision=0;
    Trainer trainer(native,{},{},{},[&](const WardrobeRequest& q){
        if(q.operation==WardrobeOperation::Apply){original_revision=q.revision;WardrobeReply r;r.ok=true;r.status=WardrobeStatus::Pending;return r;}
        if(q.operation==WardrobeOperation::Reset){++reset_requests;check(q.revision==original_revision,"unretryable recovery retains original revision");WardrobeReply r;r.status=WardrobeStatus::Failed;r.message="Exact recovery still owns uncertain work; no retry submitted";return r;}
        auto r=catalog();r.caps={true,true,true,true,true,true,true,true};return r;});
    trainer.activate("settings.experimental");trainer.activate("wardrobe.refresh");trainer.wardrobe().all();trainer.wardrobe().request(WardrobeOperation::Apply);trainer.set_appearance_busy(true);
    trainer.configure_user_appearance([&](const std::string&)->std::optional<ActionResult>{++appearance_intents;return {};},[&](const std::string&,bool){++appearance_completions;});
    trainer.wardrobe().set_gameplay_recovery_available(false);trainer.wardrobe().set_gameplay_recovery_pending(true);
    const auto result=trainer.activate("wardrobe.reset");
    check(!result.ok&&reset_requests==1&&result.message.find("uncertain work")!=std::string::npos,"retained but unretryable recovery reaches authoritative explanation instead of generic busy refusal");
    check(appearance_intents==0&&appearance_completions==0,"joining cleanup cannot cancel providers or increment the user's appearance epoch");
    check(trainer.wardrobe().pending()&&!trainer.wardrobe().gameplay_recovery_available(),"authoritative refusal preserves the original pending ownership without claiming readiness");
}
void pending_recovery_handoff(){
    using namespace mandy;
    WardrobeRecoveryState state{true,true,false,false,true,false,true};
    check(wardrobe_recovery_route(state)==WardrobeRecoveryRoute::Leaf,"explicit recovery chooses the current inactive failed leaf");
    state.leaf_held=true;check(wardrobe_recovery_route(state)==WardrobeRecoveryRoute::None,"uncertain/native leaf ownership cannot be bypassed");state.leaf_held=false;
    state.composition_active=true;check(wardrobe_recovery_route(state)==WardrobeRecoveryRoute::None,"one recovery is already running and cannot be resubmitted");state.composition_active=false;
    state.leaf_job=false;check(wardrobe_recovery_route(state)==WardrobeRecoveryRoute::Composition,"an existing composition rollback can resume while its outer flow waits");
    state.pending=false;check(wardrobe_recovery_route(state)==WardrobeRecoveryRoute::None,"an unrelated idle recovery cannot borrow another job");
    unsigned detached_calls=0;WardrobeModel detached([&](const auto&){++detached_calls;return catalog();});detached.set_gameplay_recovery_available(true);
    check(!detached.request(WardrobeOperation::Reset).ok&&!detached.pending()&&detached_calls==0,"an idle model cannot take ownership of another pending gameplay recovery");
    NoGame native;unsigned applies=0,resets=0;std::uint64_t original_revision=0;
    Trainer trainer(native,{},{},{},[&](const WardrobeRequest& q){
        if(q.operation==WardrobeOperation::Apply){++applies;original_revision=q.revision;WardrobeReply reply;reply.ok=true;reply.status=WardrobeStatus::Pending;return reply;}
        if(q.operation==WardrobeOperation::Reset){++resets;check(q.revision==original_revision,"recovery joins the original immutable revision");WardrobeReply reply;reply.ok=true;reply.status=WardrobeStatus::Pending;return reply;}
        auto reply=catalog();reply.caps={true,true,true,true,true,true,true,true};return reply;});
    trainer.activate("settings.experimental");trainer.activate("wardrobe.refresh");trainer.wardrobe().set_preparation("synthetic:1",true,"Synthetic metadata ready",false);trainer.wardrobe().all();
    check(trainer.wardrobe().request(WardrobeOperation::Apply).ok&&trainer.wardrobe().pending()&&applies==1,"one original clothing transaction is pending");
    trainer.set_appearance_busy(true);check(!trainer.activate("wardrobe.reset").ok&&resets==0,"ordinary busy Reset stays blocked before actual recovery readiness");
    trainer.wardrobe().set_gameplay_recovery_available(true);
    check(trainer.activate("wardrobe.reset").ok&&trainer.wardrobe().pending()&&resets==1&&applies==1,"explicit recovery passes both UI gates without clearing pending or repeating garment grant");
    trainer.wardrobe().set_gameplay_recovery_available(false);
    check(!trainer.activate("wardrobe.reset").ok&&resets==1,"accepted recovery disables another request while it executes");
    WardrobeReply completed;completed.status=WardrobeStatus::Failed;completed.message="Original garment failed; exact baseline restored and leases released";
    check(!trainer.receive_wardrobe(completed,original_revision).ok&&!trainer.wardrobe().pending(),"original correlated completion drains the job without claiming failed garment success");
}
}
int main(){try{studio_tests();externally_recovered_metadata_generation();retained_recovery_reaches_authority_without_new_intent();pending_recovery_handoff();readable_clothing_names();source_and_identity_tests();mutation_gates_tests();async_and_validation_tests();paging_tests();ui_and_parser_tests();dressing_category_pages();indexed_dressing_tests();variant_transport_tests();paused_tree_and_prepared_mapping_tests();bulk_prepared_browse_tests();automatic_catalog_tests();asynchronous_category_browsing();reply_outbox_tests();std::cout<<checks<<" wardrobe checks passed\n";return 0;}catch(const std::exception& error){std::cerr<<"FAIL: "<<error.what()<<'\n';return 1;}}
