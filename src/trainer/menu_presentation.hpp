// Original bounded presentation helpers; no native calls or catalog work.
#pragma once
#include <algorithm>
#include <string>
#include <string_view>
#include <vector>
namespace mandy {
inline std::size_t text_boundary(std::string_view value,std::size_t bytes){
    auto end=std::min(bytes,value.size());
    while(end&&end<value.size()&&(static_cast<unsigned char>(value[end])&0xc0)==0x80)--end;
    return end;
}
inline std::string menu_clip(std::string_view value,std::size_t bytes){
    if(value.size()<=bytes)return std::string(value);
    if(bytes<3)return std::string(value.substr(0,text_boundary(value,bytes)));
    return std::string(value.substr(0,text_boundary(value,bytes-3)))+"...";
}
inline std::vector<std::string> menu_lines(std::string_view value,std::size_t columns,unsigned maximum){
    std::vector<std::string> result;
    if(!columns||!maximum)return result;
    while(!value.empty()&&result.size()<maximum){
        while(!value.empty()&&(value.front()==' '||value.front()=='\n'||value.front()=='\r'))value.remove_prefix(1);
        if(value.empty())break;
        auto end=text_boundary(value,columns);const auto newline=value.find('\n');
        if(newline<end)end=newline;
        else if(end<value.size()){const auto space=value.rfind(' ',end);if(space!=std::string_view::npos&&space>columns/3)end=space;}
        if(!end)end=text_boundary(value,std::min(value.size(),columns+4));
        if(result.size()+1==maximum&&end<value.size()){result.push_back(menu_clip(value,columns));break;}
        result.emplace_back(value.substr(0,end));value.remove_prefix(end);
    }
    return result;
}
}
