// SPDX-License-Identifier: GPL-3.0-or-later
// Read-only view of the engine's own records for prompt handles this addon
// registered. Nothing is written; an unreadable or recycled record is unknown.
#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <functional>
#include <iterator>
#include <map>
#include <string>
#include <vector>
namespace mandy {
struct NativePromptPresentation {
 std::uint32_t handle{};bool read{};
 // Original 0x6f9dfd: zero means no rejection reason has been recorded.
 std::uint32_t reason{};
 unsigned reason_changes{},record_changes{};
 std::string text,error;
};
class NativePromptReadback {
public:
 using Reader=std::function<bool(std::uint64_t,void*,std::size_t)>;
 static constexpr std::uint32_t build_key=1794606036;
 static constexpr std::uint64_t pool_root=0x98f84a0,record_block=0xb50,window_ms=2000;
 NativePromptReadback(Reader read,std::uint64_t title_base):read_(std::move(read)),base_(title_base){}
 bool ready(){
  if(checked_)return image_size_!=0;checked_=true;
  if(base_<0x10000||base_>=0x800000000000ull)return false;
  std::array<unsigned char,4096> header{};if(!read_(base_,header.data(),header.size()))return false;
  const auto pe=u32(header.data(),0x3c);
  if(header[0]!='M'||header[1]!='Z'||pe>3500||std::memcmp(header.data()+pe,"PE\0\0",4)!=0||u32(header.data(),pe+8)!=build_key)return false;
  image_size_=u32(header.data(),pe+80);return image_size_!=0;
 }
 std::vector<NativePromptPresentation> sample(const std::vector<std::uint32_t>& handles,std::uint64_t now){
  std::vector<NativePromptPresentation> out;out.reserve(handles.size());
  const auto fail=[&](const char* why){for(const auto h:handles)out.push_back({h,false,0,0,0,{},why});return out;};
  if(!ready())return fail("engine prompt records are not readable in this build");
  std::uint64_t pool{};std::array<unsigned char,0x38> head{};
  if(!read_(base_+pool_root,&pool,8)||!pool||!read_(pool,head.data(),head.size()))return fail("prompt pool unavailable");
  const auto records=u64(head.data(),0),flags=u64(head.data(),0x28);const auto stride=u32(head.data(),8),mask=u32(head.data(),0x30);
  if(stride<0x20||stride>0x1000||!records||!flags)return fail("prompt pool layout differs");
  for(const auto h:handles){
   NativePromptPresentation row{h};const auto index=static_cast<std::uint64_t>(h>>8);std::uint32_t flag{};std::uint64_t object{},vtable{};
   std::array<unsigned char,0x130> data{};
   if(!h||h==0xffffffffu||index>=131072){row.error="invalid handle";}
   else if(!read_(flags+index*4,&flag,4)||(mask&~flag)||((flag^(h<<24))&0x7f000000u)){row.error="handle recycled or freed";}
   else if(!read_(records+index*stride+0x18,&object,8)||!object||!read_(object,&vtable,8)||vtable<base_||vtable>=base_+image_size_){row.error="record is not a prompt";}
   else if(!read_(object+record_block,data.data(),data.size())){row.error="record unreadable";}
   else{
    row.read=true;row.reason=u32(data.data(),0x88);row.text=text(data.data());
    std::uint64_t print=1469598103934665603ull;const auto mix=[&](std::size_t from,std::size_t to){for(std::size_t i=from;i<to;++i){print^=data[i];print*=1099511628211ull;}};
    mix(0x80,0xb8);mix(0xd8,0xdc);mix(0x12a,0x12c);
    auto& t=tracks_[h];
    if(t.seen&&t.reason!=row.reason)t.reason_at[t.reason_next++%t.reason_at.size()]=now;
    if(t.seen&&t.print!=print)t.record_at[t.record_next++%t.record_at.size()]=now;
    t.seen=true;t.reason=row.reason;t.print=print;
    row.reason_changes=recent(t.reason_at,now);row.record_changes=recent(t.record_at,now);
   }
   out.push_back(std::move(row));
  }
  for(auto it=tracks_.begin();it!=tracks_.end();)it=std::find(handles.begin(),handles.end(),it->first)==handles.end()?tracks_.erase(it):std::next(it);
  return out;
 }
private:
 struct Track {bool seen{};std::uint32_t reason{};std::uint64_t print{};std::array<std::uint64_t,16> reason_at{},record_at{};std::size_t reason_next{},record_next{};};
 static std::uint32_t u32(const unsigned char* p,std::size_t at){std::uint32_t v;std::memcpy(&v,p+at,4);return v;}
 static std::uint64_t u64(const unsigned char* p,std::size_t at){std::uint64_t v;std::memcpy(&v,p+at,8);return v;}
 static unsigned recent(const std::array<std::uint64_t,16>& at,std::uint64_t now){unsigned n{};for(const auto t:at)if(t&&now>=t&&now-t<window_ms)++n;return n;}
 // Short engine strings are stored inline with a length tag in the last byte.
 std::string text(const unsigned char* data){
  const auto tag=data[15];
  if(tag&128){const auto n=tag&127u;return n<=15?std::string(reinterpret_cast<const char*>(data),n):std::string{};}
  std::uint16_t n{};std::memcpy(&n,data+8,2);const auto at=u64(data,0);
  if(!n||n>64||!at)return {};
  std::string out(n,'\0');return read_(at,out.data(),n)?out:std::string{};
 }
 Reader read_;std::uint64_t base_{};std::uint32_t image_size_{};bool checked_{};std::map<std::uint32_t,Track> tracks_;
};
}
