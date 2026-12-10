#include "../src/trainer/prepared_wardrobe_input.hpp"
#include <iostream>
using namespace mandy;
int main(){try{
    unsigned checks{};auto check=[&](bool value,const char* message){++checks;if(!value)throw std::runtime_error(message);};
    json::Value::Array items;
    for(unsigned i=0;i<80;++i)items.emplace_back(json::Value::Object{{"id","invented-"+std::to_string(i)},{"category","0x00000123"},{"label","Invented garment "+std::to_string(i)},{"body","female"},{"key","0x00000456"},{"state","0x00000789"},{"application_mapped",true},{"compatible",true},{"owned",true},{"runtime_mapping_verified",true}});
    json::Value doc=json::Value::Object{{"schema","ProjectMandy.PreparedWardrobe"},{"version",1},{"title_sha256","synthetic-title"},{"catalog_id","synthetic-generation"},{"status","available"},{"offset",0},{"has_more",false},{"total_items",80},{"categories",json::Value::Array{json::Value::Object{{"id","0x00000123"},{"label","Invented tops"},{"kind","clothing"}}}},{"items",items}};
    auto parsed=parse_prepared_wardrobe(json::dump(doc),"synthetic-title");check(parsed.items.size()==80&&parsed.total_items==80,"complete batch is not restricted to one old broker page");
    check(!parsed.items[0].compatible&&!parsed.items[0].owned&&!parsed.items[0].runtime_mapping_verified&&!parsed.caps.apply,"JSON cannot establish runtime ownership or compatibility");
    auto rejects=[&](const json::Value& value,const char* expected){bool rejected=false;try{(void)parse_prepared_wardrobe(json::dump(value),"synthetic-title");}catch(const std::runtime_error&){rejected=true;}check(rejected,expected);};
    auto empty=doc;auto& empty_fields=std::get<json::Value::Object>(empty.data);
    empty_fields["status"]="verified_empty";empty_fields["total_items"]=0;empty_fields["items"]=json::Value::Array{};
    empty_fields["trainer_ready"]=false;empty_fields["coverage_complete"]=false;empty_fields["caps"]=json::Value::Object{{"browse",false}};
    auto no_choices=parse_prepared_wardrobe(json::dump(empty),"synthetic-title");
    check(no_choices.status==WardrobeStatus::VerifiedEmpty&&!no_choices.caps.browse&&!no_choices.caps.apply,"empty domain stays unavailable without blocking other trainer categories");
    WardrobeModel empty_model;auto installed_empty=empty_model.install_prepared_catalog(no_choices);
    check(installed_empty.ok&&!empty_model.capabilities().browse&&empty_model.message().find("No named clothing choices")!=std::string::npos,"installing empty metadata cannot turn browsing on or report clothing ready");
    empty_fields["items"]=items;rejects(empty,"empty status cannot hide usable rows or a count mismatch");
    empty_fields["items"]=json::Value::Array{};empty_fields["trainer_ready"]=true;rejects(empty,"empty domain cannot advertise trainer readiness");
    auto changed=doc;std::get<json::Value::Object>(changed.data)["title_sha256"]="other-title";rejects(changed,"wrong installation rejected");
    changed=doc;std::get<json::Value::Object>(changed.data)["total_items"]=79;rejects(changed,"partial generation rejected");
    changed=doc;std::get<json::Value::Object>(changed.data)["has_more"]=true;rejects(changed,"paged data cannot pretend to be complete");
    changed=doc;auto& rows=std::get<json::Value::Array>(std::get<json::Value::Object>(changed.data)["items"].data);rows[1]=rows[0];rejects(changed,"duplicate identifiers rejected");
    changed=doc;auto& bad=std::get<json::Value::Object>(std::get<json::Value::Array>(std::get<json::Value::Object>(changed.data)["items"].data)[0].data);bad["application_mapped"]=false;rejects(changed,"unresolved application cannot enter ordinary menu");
    changed=doc;auto& large_rows=std::get<json::Value::Array>(std::get<json::Value::Object>(changed.data)["items"].data);
    for(unsigned i=80;i<5000;++i){auto row=items.front();std::get<json::Value::Object>(row.data)["id"]="invented-large-"+std::to_string(i);large_rows.push_back(std::move(row));}
    std::get<json::Value::Object>(changed.data)["total_items"]=5000;const auto large=json::dump(changed);
    check(large.size()>1048576&&parse_prepared_wardrobe(large,"synthetic-title").items.size()==5000,"large prepared generation streams bounded records without whole DOM");
    bool transport_rejected=false;try{(void)json::parse(large,64u<<20);}catch(const std::runtime_error&){transport_rejected=true;}
    check(transport_rejected,"ordinary transport retains its original ceiling");
    auto malformed=json::dump(doc);malformed.insert(malformed.size()-1,",\"items\":[]");bool duplicate_rejected=false;
    try{(void)parse_prepared_wardrobe(malformed,"synthetic-title");}catch(const std::runtime_error&){duplicate_rejected=true;}
    check(duplicate_rejected,"large-array split still rejects duplicate document fields");
    std::cout<<checks<<" prepared wardrobe parser checks passed\n";return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
