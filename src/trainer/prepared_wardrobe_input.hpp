// Reads the launcher's original metadata schema, never a game archive.
#pragma once
#include "json.hpp"
#include "wardrobe_model.hpp"
#include <array>
#include <charconv>
#include <set>
#include <stdexcept>

namespace mandy {
namespace prepared_json_detail {
inline void space(std::string_view raw,std::size_t& at){while(at<raw.size()&&(raw[at]==' '||raw[at]=='\t'||raw[at]=='\r'||raw[at]=='\n'))++at;}
inline std::size_t quoted_end(std::string_view raw,std::size_t at){
    if(at==raw.size()||raw[at]!='"')throw std::runtime_error("Prepared metadata requires a JSON string");
    for(++at;at<raw.size();++at){if(raw[at]=='"')return at+1;if(raw[at]=='\\'){if(++at==raw.size())break;}}
    throw std::runtime_error("Prepared metadata string is incomplete");
}
inline std::size_t value_end(std::string_view raw,std::size_t at){
    if(at==raw.size())throw std::runtime_error("Prepared metadata value is missing");
    if(raw[at]=='"')return quoted_end(raw,at);
    if(raw[at]!='['&&raw[at]!='{'){
        const auto start=at;while(at<raw.size()&&raw[at]!=','&&raw[at]!='}'&&raw[at]!=']'&&raw[at]!=' '&&raw[at]!='\t'&&raw[at]!='\r'&&raw[at]!='\n')++at;
        if(at==start)throw std::runtime_error("Prepared metadata value is empty");return at;
    }
    std::array<char,32> ends{};std::size_t depth{};
    for(;at<raw.size();++at){const auto c=raw[at];
        if(c=='"'){at=quoted_end(raw,at)-1;continue;}
        if(c=='['||c=='{'){if(depth==ends.size())throw std::runtime_error("Prepared metadata nesting exceeds bound");ends[depth++]=c=='['?']':'}';}
        else if(c==']'||c=='}'){if(!depth||ends[--depth]!=c)throw std::runtime_error("Prepared metadata delimiters differ");if(!depth)return at+1;}
    }
    throw std::runtime_error("Prepared metadata container is incomplete");
}
struct Document {json::Value header;std::string_view categories,items;};
inline Document split(std::string_view raw){
    Document result;json::Value::Object header;std::size_t at{};space(raw,at);
    if(at==raw.size()||raw[at++]!='{')throw std::runtime_error("Prepared metadata document must be an object");
    space(raw,at);if(at<raw.size()&&raw[at]=='}')throw std::runtime_error("Prepared metadata document is empty");
    while(at<raw.size()){
        const auto end_name=quoted_end(raw,at);const auto name=json::parse(raw.substr(at,end_name-at)).text();at=end_name;space(raw,at);
        if(at==raw.size()||raw[at++]!=':')throw std::runtime_error("Prepared metadata field is missing a colon");space(raw,at);
        const auto end_value=value_end(raw,at);const auto value=raw.substr(at,end_value-at);
        const bool array=name=="items"||name=="categories";
        if(!header.emplace(name,array?json::Value(json::Value::Array{}):json::parse(value,1048576)).second)throw std::runtime_error("Prepared metadata has duplicate fields");
        if(name=="items")result.items=value;else if(name=="categories")result.categories=value;
        at=end_value;space(raw,at);if(at==raw.size())break;
        if(raw[at]=='}'){++at;space(raw,at);if(at!=raw.size())throw std::runtime_error("Prepared metadata has trailing bytes");result.header=std::move(header);return result;}
        if(raw[at++]!=',')break;space(raw,at);
    }
    throw std::runtime_error("Prepared metadata document is incomplete");
}
template<class Visitor>void each(std::string_view raw,std::size_t bound,Visitor visit){
    std::size_t at{},count{};space(raw,at);if(at==raw.size()||raw[at++]!='[')throw std::runtime_error("Prepared metadata field must be an array");space(raw,at);
    if(at<raw.size()&&raw[at]==']'){++at;space(raw,at);if(at!=raw.size())throw std::runtime_error("Prepared metadata array has trailing bytes");return;}
    while(at<raw.size()){
        if(++count>bound)throw std::runtime_error("Prepared metadata row count exceeds bound");
        const auto end=value_end(raw,at);const auto value=raw.substr(at,end-at);
        // Reuse the strict transport parser for each bounded record, without
        // relaxing its1MiB ceiling or building a second whole-catalog DOM.
        visit(json::parse(value,65536));at=end;space(raw,at);
        if(at==raw.size())break;
        if(raw[at]==']'){++at;space(raw,at);if(at!=raw.size())throw std::runtime_error("Prepared metadata array has trailing bytes");return;}
        if(raw[at++]!=',')break;space(raw,at);
    }
    throw std::runtime_error("Prepared metadata array is incomplete");
}
}
inline WardrobeReply parse_prepared_wardrobe(std::string_view raw,std::string_view title_sha256){
    if(raw.size()>(64u<<20))throw std::runtime_error("Prepared wardrobe exceeds64MiB");
    const auto split=prepared_json_detail::split(raw);const auto& document=split.header;
    auto text=[](const json::Value& value,const char* name){const auto* item=value.get(name);return item?item->text():std::string{};};
    auto flag=[](const json::Value& value,const char* name){const auto* item=value.get(name);return item&&item->boolean();};
    auto number=[](const json::Value& value,const char* name,double fallback=-1){const auto* item=value.get(name);return item?item->number(fallback):fallback;};
    auto key=[&](const json::Value& value,const char* name){const auto token=text(value,name);std::string_view digits=token;if(digits.starts_with("0x"))digits.remove_prefix(2);std::uint32_t result{};const auto parsed=std::from_chars(digits.data(),digits.data()+digits.size(),result,16);if(digits.empty()||parsed.ec!=std::errc{}||parsed.ptr!=digits.data()+digits.size()||!result)throw std::runtime_error("Prepared wardrobe requires exact nonzero item/state keys");return result;};
    const bool empty=text(document,"status")=="verified_empty";
    if(text(document,"schema")!="ProjectMandy.PreparedWardrobe"||number(document,"version")!=1||
       text(document,"title_sha256")!=title_sha256||(!empty&&text(document,"status")!="available"))
        throw std::runtime_error("Prepared wardrobe schema, installation or readiness differs");
    const auto count=number(document,"total_items");
    if(count<0||count>131072||count!=std::trunc(count)||number(document,"offset")!=0||flag(document,"has_more"))
        throw std::runtime_error("Prepared wardrobe is not one complete bounded generation");
    const auto* caps=document.get("caps");
    if(empty&&(count!=0||!document.get("trainer_ready")||flag(document,"trainer_ready")||
               !document.get("coverage_complete")||flag(document,"coverage_complete")||!caps||
               !caps->get("browse")||flag(*caps,"browse")))
        throw std::runtime_error("Empty wardrobe must explicitly retain unavailable partial coverage");
    WardrobeReply reply;reply.ok=true;reply.status=count==0?WardrobeStatus::VerifiedEmpty:WardrobeStatus::Available;
    reply.catalog_id=text(document,"catalog_id");reply.total_items=static_cast<std::uint32_t>(count);reply.caps.browse=count>0;
    if(reply.catalog_id.empty()||reply.catalog_id.size()>128)throw std::runtime_error("Prepared wardrobe generation is missing");
    std::set<std::string> category_ids,item_ids;
    prepared_json_detail::each(split.categories,1024,[&](const auto& entry){
        const auto id=text(entry,"id"),label=text(entry,"label");
        if(id.empty()||id.size()>128||label.empty()||label.size()>240||text(entry,"kind")!="clothing"||!category_ids.insert(id).second)
            throw std::runtime_error("Prepared wardrobe category is incomplete or duplicated");
        reply.categories.push_back({id,label,WardrobeKind::Clothing});
    });
    reply.items.reserve(reply.total_items);
    prepared_json_detail::each(split.items,131072,[&](const auto& entry){
        WardrobeItem item;item.id=text(entry,"id");item.category=text(entry,"category");item.label=text(entry,"label");
        const auto body=text(entry,"body");item.body=body=="female"?WardrobeBodyTag::Female:body=="male"?WardrobeBodyTag::Male:body=="any"?WardrobeBodyTag::Any:WardrobeBodyTag::Unknown;
        if(item.id.empty()||item.id.size()>240||item.label.empty()||item.label.size()>240||!category_ids.contains(item.category)||!item_ids.insert(item.id).second||item.body==WardrobeBodyTag::Unknown||!flag(entry,"application_mapped"))
            throw std::runtime_error("Prepared wardrobe item is unresolved, duplicated or outside its categories");
        item.key=key(entry,"key");item.state=key(entry,"state");
        set_verified_wardrobe_variant(item,text(entry,"variant_group"),flag(entry,"variant_group_verified"));
        set_prepared_wardrobe_metadata(item,true,text(entry,"application_blocker"),text(entry,"family_id"),text(entry,"variant_id"),text(entry,"variant_label"),text(entry,"style_id"),flag(entry,"family_verified"),flag(entry,"variant_verified"),flag(entry,"style_verified"),text(entry,"style_label"));
        // No compatible/owned/scene/runtime_mapping flags cross this boundary.
        reply.items.push_back(std::move(item));
    });
    if(reply.items.size()!=reply.total_items)throw std::runtime_error("Prepared wardrobe item count differs from its generation");
    reply.message=count>0?"Prepared clothing names and categories ready; each selection binds to the current player before applying":
        "No named clothing choices prepared; see the catalog preparation report";
    return reply;
}
}
