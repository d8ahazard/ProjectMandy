// A display-readiness gate only. Never grants native or gameplay authority.
#pragma once
#include "json.hpp"
#include <algorithm>
#include <cstdint>
#include <string_view>

namespace mandy {
enum class StartupCatalogGate { Pending, Ready, Failed };
inline bool startup_catalog_nonce(std::string_view nonce) {
    return nonce.size()==32&&std::all_of(nonce.begin(),nonce.end(),[](char c){return (c>='0'&&c<='9')||(c>='a'&&c<='f');});
}
inline StartupCatalogGate startup_catalog_gate(std::string_view raw,std::uint32_t pid,std::string_view nonce) {
    if(!pid||!startup_catalog_nonce(nonce))return StartupCatalogGate::Failed;
    if(raw.empty())return StartupCatalogGate::Pending;
    try {
        const auto value=json::parse(raw,4096);
        const auto* schema=value.get("schema");const auto* version=value.get("version");
        const auto* owner=value.get("pid");const auto* token=value.get("nonce");const auto* state=value.get("state");
        if(!schema||schema->text()!="ProjectMandy.MetadataPreparation"||!version||version->number(-1)!=1||
            !owner||owner->number(-1)!=pid||!token||token->text()!=nonce||!state)return StartupCatalogGate::Failed;
        return state->text()=="continue"?StartupCatalogGate::Ready:StartupCatalogGate::Failed;
    }catch(...){return StartupCatalogGate::Failed;}
}
}
