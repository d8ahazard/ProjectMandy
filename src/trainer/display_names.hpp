// Original presentation only. Names never grant ownership, fit or native authority.
#pragma once
#include <cstddef>
#include <string>
#include <string_view>
namespace mandy {
inline bool name_has_identifier(std::string_view text){
    auto hex=[](char c){return (c>='0'&&c<='9')||(c>='a'&&c<='f')||(c>='A'&&c<='F');};
    for(std::size_t i=0;i+2<text.size();++i)if(text[i]=='0'&&(text[i+1]=='x'||text[i+1]=='X')){
        std::size_t end=i+2;while(end<text.size()&&hex(text[end]))++end;if(end-i>=8)return true;
    }
    bool all_hex=!text.empty();for(char c:text)all_hex&=hex(c);
    return all_hex&&(text.size()==8||text.size()==16);
}
inline std::string_view readable_name_candidate(std::string_view supplied){
    // Slash-separated colors/materials are names too. Remove only a suffix
    // demonstrably containing a hexadecimal diagnostic identifier.
    const auto suffix=supplied.rfind(" / ");
    return suffix!=std::string_view::npos&&name_has_identifier(supplied.substr(suffix+3))?supplied.substr(0,suffix):supplied;
}
inline std::string readable_item_name(std::string_view supplied,std::string_view fallback,std::size_t ordinal){
    const auto candidate=readable_name_candidate(supplied);
    if(!candidate.empty()&&!name_has_identifier(candidate))return std::string(candidate);
    return "Unidentified "+std::string(fallback)+" "+std::to_string(ordinal);
}
}
