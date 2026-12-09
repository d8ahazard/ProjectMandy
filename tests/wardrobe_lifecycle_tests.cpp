// Original synthetic lifecycle checks; no native host or title dependency.
#include "../src/trainer/wardrobe_model.hpp"
#include <iostream>
#include <stdexcept>
using namespace mandy;
void check(bool result,const char* text){if(!result)throw std::runtime_error(text);}
void full_warmup(){
    std::vector<WardrobeRequest> requests;WardrobeModel model([&](const WardrobeRequest& q){requests.push_back(q);WardrobeReply out;out.ok=true;out.status=WardrobeStatus::Pending;return out;});
    model.set_source(WardrobeSource::FullCompatibleCatalog);model.automatic_catalog(true);model.set_preparation("snapshot1",true,"");
    auto page=[&](const char* id,const char* category,unsigned offset,unsigned total,bool more){WardrobeReply r;r.ok=true;r.status=WardrobeStatus::Partial;r.catalog_id="fixed-input-epoch";
        r.categories={{"shirt","Shirts",WardrobeKind::Clothing},{"pants","Pants",WardrobeKind::Clothing}};
        WardrobeItem item;item.id=id;item.category=category;item.label=id;r.items={item};r.offset=offset;r.limit=1;r.total_items=total;r.has_more=more;return r;};
    auto receive=[&](WardrobeReply r){check(model.receive(std::move(r),requests.back().revision).ok,"Background metadata page accepted");};
    model.advance(1);receive(page("shirt-a","shirt",0,4,true));check(model.browse_preparing()&&!model.browse_ready(),"Initial fifty records cannot mean full browse readiness");
    model.select_category(1);model.advance(2);check(requests.back().category=="shirt"&&requests.back().offset==0,"Warmup cursor stays separate from the visible category");
    receive(page("shirt-a","shirt",0,2,true));check(model.category()->id=="pants","Background reply does not move the user's category");
    model.advance(3);check(requests.back().category=="shirt"&&requests.back().offset==1,"Background warmup advances exact category offsets");receive(page("shirt-b","shirt",1,2,false));
    model.advance(4);check(requests.back().category=="pants","Every category prefetches without opening F4");
    model.select_category(0);check(model.select_item(1),"Previously cached items remain browsable while prefetch is pending");
    receive(page("pants-a","pants",0,2,true));check(model.item()->id=="shirt-b","User selection survives a background reply and revision change");
    model.advance(5);receive(page("pants-b","pants",1,2,false));
    check(model.browse_ready()&&!model.browse_preparing()&&model.browse_items()==4&&model.browse_total()==4,"Ready means every supplied row is actually resident");
    const auto count=requests.size();model.select_category(1);model.advance(6);check(requests.size()==count&&model.visible_items().size()==2,"Completed categories browse entirely from memory");
    model.set_preparation("snapshot2",true,"");check(!model.browse_ready(),"A new index epoch invalidates warmup readiness");model.advance(7);
    model.set_body(WardrobeBody::Female);check(!model.receive(page("stale","shirt",0,1,false),requests.back().revision).ok,"A source/body generation change rejects an old background reply");
}
void large_warmup(){
    constexpr unsigned total=88478;unsigned queries{};
    WardrobeModel model([&](const WardrobeRequest& q){++queries;WardrobeReply r;r.ok=true;r.status=WardrobeStatus::Partial;r.catalog_id="large-authored-fixture";r.categories={{"shirt","Shirts",WardrobeKind::Clothing},{"pants","Pants",WardrobeKind::Clothing}};
        const unsigned category_count=q.category.empty()?total:total/2;r.total_items=category_count;r.offset=q.offset;r.limit=50;r.has_more=q.offset+50<category_count;
        for(unsigned i=q.offset;i<std::min(q.offset+50,category_count);++i){const auto number=q.category=="pants"?i+total/2:i;WardrobeItem row;row.id="synthetic-"+std::to_string(number);row.label="Synthetic garment "+std::to_string(number);row.category=q.category=="pants"?"pants":"shirt";r.items.push_back(std::move(row));}
        return r;});
    model.set_source(WardrobeSource::FullCompatibleCatalog);model.automatic_catalog(true);
    for(unsigned i=0;i<2000&&!model.browse_ready();++i)model.pump();
    check(model.browse_ready()&&model.browse_items()==total,"All88478 authored records are actually warmed before any menu action");
    model.select_category(1);check(model.visible_items().size()==total/2,"Large resident category lookup is exact");
    const auto before=queries;model.pump();check(queries==before,"Large completed snapshot produces no idle requests");
}
void many_categories_warmup(){
    constexpr unsigned count=477;unsigned queries{};
    std::vector<WardrobeCategory> categories;for(unsigned i=0;i<count;++i)categories.push_back({"synthetic-category-"+std::to_string(i),"Unclassified category "+std::to_string(i),WardrobeKind::Unknown});
    WardrobeModel model([&](const WardrobeRequest& q){++queries;WardrobeReply r;r.ok=true;r.status=WardrobeStatus::Partial;r.catalog_id="477-category-authored-fixture";r.categories=categories;r.offset=q.offset;r.limit=1;r.total_items=q.category.empty()?count:1;r.has_more=q.category.empty();
        WardrobeItem row;row.category=q.category.empty()?categories.front().id:q.category;row.id="item-"+row.category;row.label="Unidentified synthetic item";r.items.push_back(row);return r;});
    model.set_source(WardrobeSource::FullCompatibleCatalog);model.automatic_catalog(true);
    for(unsigned i=0;i<500&&!model.browse_ready();++i)model.pump();
    check(model.browse_ready()&&model.browse_items()==count&&model.categories().size()==count,"All477 supplied categories warm without truncation or guessed clothing groups");
    for(unsigned i=0;i<count;++i){check(model.select_category(i)&&model.visible_items().size()==1,"Every authored category has its resident exact item");check(model.category()->kind==WardrobeKind::Unknown,"Unknown categories never acquire guessed clothing classification");}
    const auto before=queries;model.pump();check(queries==before,"477-category snapshot remains resident without F4 requests");
}
void publication_gate(){
    WardrobePublicationGate gate;unsigned published{};
    // 2,000 correlated pages still all enter the model; observer publication
    // alone is bounded while controls are closed.
    for(unsigned page=0;page<2000;++page)published+=gate.allow(page*10,1,true,true,true,false);
    check(published==20,"Closed-menu page stream publishes at most once per second");
    check(gate.allow(20000,1,true,false,true,false),"Final catalog readiness publishes immediately");
    check(gate.allow(20001,2,true,true,true,false),"New index or actor/source generation publishes immediately");
    check(!gate.allow(20002,2,true,true,true,false),"Same generation continuation does not repeat expensive status");
    check(gate.allow(20003,2,true,true,false,false),"Metadata errors bypass progress throttle");
    check(gate.allow(20004,2,false,true,true,false),"Gameplay or explicit foreground operations are never suppressed");
    check(gate.allow(20254,2,true,true,true,true),"Visible menu can receive four progress updates per second");
    check(gate.allow(1,2,true,true,true,false),"Clock reset cannot suppress progress indefinitely");
}
void timeout_recovery(){
    std::vector<WardrobeRequest> calls;WardrobeModel model([&](const WardrobeRequest& q){calls.push_back(q);WardrobeReply r;r.ok=true;r.status=WardrobeStatus::Pending;return r;});
    auto page=[](const char* id,unsigned offset,bool more){WardrobeReply r;r.ok=true;r.status=WardrobeStatus::Partial;r.catalog_id="recovery-data";r.categories={{"shirt","Shirts",WardrobeKind::Clothing}};
        WardrobeItem item;item.id=id;item.category="shirt";item.label=id;r.items={item};r.offset=offset;r.limit=1;r.total_items=2;r.has_more=more;return r;};
    model.set_source(WardrobeSource::FullCompatibleCatalog);model.automatic_catalog(true);model.set_preparation("fingerprint:1",true,"");model.advance(1);
    check(model.receive(page("a",0,true),calls.back().revision).ok,"Initial recovery fixture metadata accepted");model.advance(2);model.advance(5002);
    check(model.take_read_only_timeout()&&model.take_read_only_recovery()&&!model.take_read_only_recovery(),"First timeout emits one read-only recovery handshake only");
    check(model.browse_items()==1&&model.browse_preparing(),"Cached rows survive while the service recovery is pending");const auto before=calls.size();model.advance(5003);check(calls.size()==before,"Healthy old epoch is not permission to resend");
    model.set_preparation("fingerprint:2",false,"Restarting");model.set_preparation("fingerprint:2",true,"");model.advance(5004);
    check(model.browse_items()==1&&calls.back().category=="shirt"&&calls.back().offset==0,"Fresh broker handshake resumes the exact cached warmup cursor");
    check(model.receive(page("a",0,true),calls.back().revision).ok,"Recovered read-only page accepted");model.advance(5005);check(model.receive(page("b",1,false),calls.back().revision).ok&&model.browse_ready(),"Recovery can finish the full warmup");
    WardrobeModel failed([&](const WardrobeRequest& q){calls.push_back(q);WardrobeReply r;r.ok=true;r.status=WardrobeStatus::Pending;return r;});
    failed.automatic_catalog(true);failed.set_preparation("same:1",true,"");failed.advance(1);failed.advance(5001);check(failed.take_read_only_recovery(),"One recovery is available for a fresh index");
    failed.set_preparation("same:2",true,"");failed.advance(5002);failed.advance(10002);check(failed.browse_unavailable()&&!failed.take_read_only_recovery(),"Second timeout is explicitly unavailable, without another recovery");
    const auto count=calls.size();failed.advance(20000);check(calls.size()==count,"A second failure cannot create a retry loop");
    WardrobeModel spent([&](const WardrobeRequest& q){calls.push_back(q);WardrobeReply r;r.ok=true;r.status=WardrobeStatus::Pending;return r;});spent.automatic_catalog(true);spent.set_preparation("spent:2",true,"",false);spent.advance(1);spent.advance(5001);check(spent.browse_unavailable()&&!spent.take_read_only_recovery(),"An already-used supervisor restart budget fails explicitly without another handshake");
    WardrobeModel delayed([](const WardrobeRequest&){WardrobeReply r;r.ok=true;r.status=WardrobeStatus::Pending;r.dispatched_at_ms=10000;return r;});delayed.advance(1);delayed.request(WardrobeOperation::Catalog);delayed.advance(10001);check(delayed.pending(),"Read-only deadline uses fresh dispatch time after a blocked callback");delayed.advance(15000);check(!delayed.pending(),"Fresh dispatch retains the five-second deadline");
}
int main(){try{
    unsigned calls{};WardrobeRequest last;
    WardrobeModel model([&](const WardrobeRequest& q){++calls;last=q;WardrobeReply out;out.ok=true;out.status=WardrobeStatus::Pending;return out;});
    model.automatic_catalog(true);model.set_preparation("waiting",false,"Preparing");model.advance(100);
    check(calls==0,"No menu-time requests before prepared broker readiness");
    model.set_preparation("epoch1",true,"");model.advance(200);
    check(calls==1&&model.pending(),"Prepared broker starts automatic metadata query");
    const auto old=last.revision;model.advance(5199);check(model.pending(),"Five-second timeout does not fire early");
    model.advance(5200);check(!model.pending()&&model.take_read_only_timeout(),"Read-only request expires after five seconds");
    check(!model.take_read_only_timeout(),"Transport cleanup notification is one-shot");
    model.advance(5300);check(calls==1,"Timeout never grants permission to retransmit");
    WardrobeReply stale;stale.ok=true;stale.status=WardrobeStatus::Available;
    check(!model.receive(stale,old).ok,"Late timed-out reply cannot become active metadata");
    model.set_preparation("epoch2",true,"");model.advance(5400);check(calls==2,"Broker/index generation can initiate one fresh read-only query");
    unsigned mutation_calls{};WardrobeModel mutation([&](const WardrobeRequest& q){++mutation_calls;last=q;WardrobeReply out;out.ok=true;out.status=WardrobeStatus::Pending;return out;});
    mutation.update_live_caps({true,false,false,false,false,true,true,false});mutation.advance(10);
    check(mutation.request(WardrobeOperation::ClearKnown).ok&&mutation.pending(),"Qualified synthetic mutation starts pending");
    mutation.advance(60000);check(mutation.pending()&&!mutation.take_read_only_timeout()&&!mutation.take_read_only_recovery()&&mutation_calls==1,"Mutation remains pending and is never timed out, recovered or sent twice");
    full_warmup();large_warmup();many_categories_warmup();publication_gate();timeout_recovery();std::cout<<"Wardrobe lifecycle and full warmup checks passed\n";return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
