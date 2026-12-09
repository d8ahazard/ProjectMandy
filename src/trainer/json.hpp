// Small strict JSON transport parser. Never used to parse or rewrite game saves.
#pragma once
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <stdexcept>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace mandy::json {
struct Value {
    using Object = std::map<std::string, Value>;
    using Array = std::vector<Value>;
    std::variant<std::nullptr_t, bool, double, std::string, Object, Array> data{};
    Value() = default;
    Value(bool v) : data(v) {}
    Value(double v) : data(v) {}
    Value(int v) : data(static_cast<double>(v)) {}
    Value(std::string v) : data(std::move(v)) {}
    Value(const char* v) : data(std::string(v)) {}
    Value(Object v) : data(std::move(v)) {}
    Value(Array v) : data(std::move(v)) {}
    const Value* get(const std::string& k) const { auto* o=std::get_if<Object>(&data); if (!o) return nullptr; auto i=o->find(k); return i==o->end()?nullptr:&i->second; }
    std::string text(std::string fallback={}) const { auto* s=std::get_if<std::string>(&data); return s?*s:fallback; }
    double number(double fallback=0) const { auto* n=std::get_if<double>(&data); return n?*n:fallback; }
    bool boolean(bool fallback=false) const { auto* b=std::get_if<bool>(&data); return b?*b:fallback; }
};
class Parser {
public:
    explicit Parser(std::string_view s,std::size_t limit=65536) : s_(s) { if (limit>1048576||s.size()>limit) fail(); }
    Value run() { auto v=value(0); space(); if (p_!=s_.size()) fail(); return v; }
private:
    std::string_view s_; std::size_t p_{};
    [[noreturn]] static void fail() { throw std::runtime_error("invalid transport JSON"); }
    void space() { while(p_<s_.size() && (s_[p_]==' '||s_[p_]=='\r'||s_[p_]=='\n'||s_[p_]=='\t')) ++p_; }
    bool take(char c) { space(); if(p_<s_.size()&&s_[p_]==c){++p_;return true;}return false; }
    unsigned hex4() { unsigned v=0; for(int i=0;i<4;++i){if(p_==s_.size())fail();char c=s_[p_++];v<<=4;if(c>='0'&&c<='9')v|=c-'0';else if(c>='a'&&c<='f')v|=c-'a'+10;else if(c>='A'&&c<='F')v|=c-'A'+10;else fail();}return v; }
    static void utf8(std::string& s,unsigned v) { if(v<128)s+=static_cast<char>(v);else if(v<2048){s+=static_cast<char>(0xc0|(v>>6));s+=static_cast<char>(0x80|(v&63));}else if(v<65536){s+=static_cast<char>(0xe0|(v>>12));s+=static_cast<char>(0x80|((v>>6)&63));s+=static_cast<char>(0x80|(v&63));}else{s+=static_cast<char>(0xf0|(v>>18));s+=static_cast<char>(0x80|((v>>12)&63));s+=static_cast<char>(0x80|((v>>6)&63));s+=static_cast<char>(0x80|(v&63));} }
    std::string string() {
        if(!take('"'))fail(); std::string out;
        while(p_<s_.size()) { unsigned char c=static_cast<unsigned char>(s_[p_++]);if(c=='"')return out;if(c<32)fail();if(c!='\\'){out+=static_cast<char>(c);continue;}if(p_==s_.size())fail();c=static_cast<unsigned char>(s_[p_++]);
            switch(c){case '"':case '\\':case '/':out+=static_cast<char>(c);break;case 'b':out+='\b';break;case 'f':out+='\f';break;case 'n':out+='\n';break;case 'r':out+='\r';break;case 't':out+='\t';break;case 'u':{unsigned v=hex4();if(v>=0xd800&&v<=0xdbff){if(p_+2>s_.size()||s_.substr(p_,2)!="\\u")fail();p_+=2;unsigned lo=hex4();if(lo<0xdc00||lo>0xdfff)fail();v=0x10000+((v-0xd800)<<10)+(lo-0xdc00);}else if(v>=0xdc00&&v<=0xdfff)fail();utf8(out,v);break;}default:fail();}
        }fail();
    }
    Value value(unsigned depth) {
        if(depth>32)fail();space();if(p_==s_.size())fail();char c=s_[p_];
        if(c=='"')return Value(string());
        if(take('{')){Value::Object o;if(take('}'))return o;do{auto k=string();if(!take(':'))fail();if(!o.emplace(std::move(k),value(depth+1)).second)fail();if(take('}'))return o;}while(take(','));fail();}
        if(take('[')){Value::Array a;if(take(']'))return a;do{a.push_back(value(depth+1));if(take(']'))return a;}while(take(','));fail();}
        for(auto word:{std::string_view("null"),std::string_view("true"),std::string_view("false")})if(s_.substr(p_,word.size())==word){p_+=word.size();return word=="null"?Value():Value(word=="true");}
        auto start=p_;if(s_[p_]=='-')++p_;if(p_==s_.size())fail();if(s_[p_]=='0')++p_;else{if(s_[p_]<'1'||s_[p_]>'9')fail();while(p_<s_.size()&&s_[p_]>='0'&&s_[p_]<='9')++p_;}
        if(p_<s_.size()&&s_[p_]=='.'){++p_;auto b=p_;while(p_<s_.size()&&s_[p_]>='0'&&s_[p_]<='9')++p_;if(b==p_)fail();}
        if(p_<s_.size()&&(s_[p_]=='e'||s_[p_]=='E')){++p_;if(p_<s_.size()&&(s_[p_]=='+'||s_[p_]=='-'))++p_;auto b=p_;while(p_<s_.size()&&s_[p_]>='0'&&s_[p_]<='9')++p_;if(b==p_)fail();}
        double n=std::strtod(std::string(s_.substr(start,p_-start)).c_str(),nullptr);if(!std::isfinite(n))fail();return n;
    }
};
inline std::string quote(std::string_view s) { std::string o="\"";const char* h="0123456789abcdef";for(unsigned char c:s){if(c=='"'||c=='\\'){o+='\\';o+=static_cast<char>(c);}else if(c<32){o+="\\u00";o+=h[c>>4];o+=h[c&15];}else o+=static_cast<char>(c);}return o+'"'; }
inline std::string dump(const Value& v) {
    if(std::holds_alternative<std::nullptr_t>(v.data))return "null";
    if(auto b=std::get_if<bool>(&v.data))return *b?"true":"false";
    if(auto n=std::get_if<double>(&v.data)){char buf[64];std::snprintf(buf,sizeof(buf),"%.17g",*n);return buf;}
    if(auto s=std::get_if<std::string>(&v.data))return quote(*s);
    std::string out;bool comma=false;
    if(auto o=std::get_if<Value::Object>(&v.data)){out="{";for(auto& [k,x]:*o){if(comma)out+=',';comma=true;out+=quote(k)+':'+dump(x);}return out+'}';}
    out="[";for(auto& x:std::get<Value::Array>(v.data)){if(comma)out+=',';comma=true;out+=dump(x);}return out+']';
}
inline Value parse(std::string_view s,std::size_t limit=65536) { return Parser(s,limit).run(); }
}
