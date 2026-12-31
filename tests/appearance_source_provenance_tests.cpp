#include "../src/appearance/source_provenance.hpp"
#include "../src/appearance/targeted_provenance.hpp"
#include <iostream>
#include <map>
#include <stdexcept>
namespace {
using namespace pm::appearance;unsigned checks{};
void check(bool value,const char* why){++checks;if(!value)throw std::runtime_error(why);}
struct Memory {
    static constexpr std::uint64_t ped=0x400000,component=0x300800,resource=0x800000,source=0x900000;
    std::map<std::uint64_t,unsigned char> bytes;unsigned source_reads{},model_reads{},reads{};bool stale_source{},stale_model{};
    template<class T>void put(std::uint64_t address,const T& value){const auto* p=reinterpret_cast<const unsigned char*>(&value);for(std::size_t i=0;i<sizeof(value);++i)bytes[address+i]=p[i];}
    void zero(std::uint64_t address,std::size_t count){for(std::size_t i=0;i<count;++i)bytes[address+i]=0;}
    Memory(){
        put(ped+0x9c,std::uint32_t{0x60001});put(0x100020,std::uint32_t{8});put(0x100028,std::uint64_t{0x200000});put(0x100030,std::uint64_t{0x210000});
        put(0x20001e,std::uint16_t{2});put(0x210070,std::uint64_t{0x300000});put(0x210078,std::uint64_t{0x400});
        put(component+0x160,std::uint32_t{3});put(component+0x168,std::uint64_t{0x500000});
        for(std::uint32_t i=0;i<3;++i){
            zero(0x500000+i*40,40);put(0x500000+i*40,std::uint64_t{0x600000+i*256});put(0x500008+i*40,std::uint64_t{0x700000+i*256});
            zero(0x600000+i*256,128);zero(0x700000+i*256,16);put(0x600050+i*256,std::uint32_t{10+i});put(0x60003c+i*256,std::uint32_t{100+i});put(0x600054+i*256,std::uint32_t{1000+i});put(0x700000+i*256,std::uint32_t{10+i});put(0x700008+i*256,std::uint32_t{100+i});
        }
        put(ped+0x20,std::uint64_t{0xa00000});put(0xa00060,std::uint64_t{0x1122334455667788});
        put(component+0x150,std::uint32_t{2});put(component+0x154,std::uint32_t{1});put(component+0x158,std::uint64_t{0xb00000});put(0xb00000,resource);
        zero(resource+0x3e0,12);put(resource+0x3e0,std::uint32_t{0x55555555});put(resource+0x188,std::uint32_t{3});put(resource+0x18c,std::uint32_t{3});put(resource+0x190,source);
        // Deliberately not key-sorted: actual engine order, contexts and final
        // metadata word must survive the capture byte-for-byte.
        put(source,ProvenanceRow{12,502,102,1002,7002,1});put(source+24,ProvenanceRow{10,500,100,1000,7000,0});put(source+48,ProvenanceRow{11,501,101,1001,7001,1});
    }
    bool read(std::uint64_t address,void* target,std::size_t count){
        ++reads;auto* p=static_cast<unsigned char*>(target);for(std::size_t i=0;i<count;++i){const auto it=bytes.find(address+i);if(it==bytes.end())return false;p[i]=it->second;}
        if(address==source&&++source_reads>1&&stale_source)p[16]^=1;
        if(address==0xa00060&&++model_reads>1&&stale_model)p[0]^=1;
        return true;
    }
    void second_owner(ProvenanceRow row){
        put(component+0x154,std::uint32_t{2});put(0xb00008,std::uint64_t{0x810000});zero(0x8103e0,12);put(0x810188,std::uint32_t{1});put(0x81018c,std::uint32_t{1});put(0x810190,std::uint64_t{0x910000});put(0x910000,row);
    }
};
SourceReadProfile profile(){return{{0x100000,0x1000,true,0x20,0x28,0x30},true};}
bool capture(Memory& m,SourceProvenance& out,std::string& why){return capture_source_provenance([&](auto at,auto target,auto count){return m.read(at,target,count);},profile(),Memory::ped,out,why);}
void order_and_exact_words(){Memory m;SourceProvenance out;std::string why;
    check(capture(m,out,why)&&out.rows.size()==3,"all selected parts resolve from actual actor-owned sources");
    check(out.rows[0]==ProvenanceRow{12,502,102,1002,7002,1}&&out.rows[1].key==10,"engine source order is retained rather than key-sorted");
    check(out.rows[2].context==7001&&out.rows[2].extra==1&&out.rows[2].state==501,"context, final word and requested state are not fabricated or zeroed");
    check(out.model==0x1122334455667788&&out.selection.handle==0x60001,"source bound to actual model and native entity");
}
void duplicate_and_ambiguity(){SourceProvenance out;std::string why;
    Memory duplicate;duplicate.second_owner({10,500,100,1000,7000,0});check(capture(duplicate,out,why)&&out.rows.size()==3,"identical duplicate source part deduplicates preserving first position");
    Memory context;context.second_owner({10,500,100,1000,7777,0});check(!capture(context,out,why)&&out.rows.empty(),"different compiled contexts refuse ambiguous provenance");
    Memory extra;extra.second_owner({10,500,100,1000,7000,1});check(!capture(extra,out,why),"different final words refuse ambiguous provenance");
    Memory state;state.second_owner({10,500,999,1000,7000,0});check(!capture(state,out,why),"stale source state cannot borrow current selection authority");
    Memory category;category.second_owner({10,500,100,5555,7000,0});check(!capture(category,out,why),"different category is rejected even with matching key and state");
}
void incomplete_and_stability(){SourceProvenance out;std::string why;
    Memory missing;missing.put(Memory::resource+0x18c,std::uint32_t{2});check(!capture(missing,out,why)&&out.rows.empty(),"missing selected part never produces a partial usable recipe");
    Memory source;source.stale_source=true;check(!capture(source,out,why),"source mutation on second pass refuses capture");
    Memory model;model.stale_model=true;check(!capture(model,out,why),"model change during source capture refuses reuse");
    Memory bound;bound.put(Memory::resource+0x188,std::uint32_t{4097});check(!capture(bound,out,why),"source capacity bound rejects excessive allocations before rows read");
    Memory owners;owners.put(Memory::component+0x154,std::uint32_t{25});check(!capture(owners,out,why),"actor owner budget is bounded to measured24");
    Memory unqualified;auto p=profile();p.source_qualified=false;const auto before=unqualified.reads;check(!capture_source_provenance([&](auto at,auto target,auto count){return unqualified.read(at,target,count);},p,Memory::ped,out,why)&&unqualified.reads==before,"caller metadata alone cannot bypass mapped source qualification");
}
void targeted_selected_object_receipts(){
    Memory m;SourceProvenance out;std::string why;
    m.put(0x500008,Memory::source+24);m.put(0x500030,Memory::source+48);m.put(0x500058,Memory::source);
    m.second_owner({10,500,100,1000,0,0x3f800001});m.put(0x500008,std::uint64_t{0x910000});
    check(!capture(m,out,why),"strict whole-outfit capture still refuses same-key owners with different genuine contexts");
    auto selected=[&](auto at,auto target,auto n){return m.read(at,target,n);};
    check(!capture_with_salon_undo(selected,profile(),Memory::ped,out,why),"non-hair ambiguity stays blocked");
    {
        Memory hair=m;
        constexpr std::uint32_t category=0x864b03aeu;
        hair.put(0x600054,category);hair.put(Memory::source+24+12,category);hair.put(0x910000+12,category);
        auto read=[&](auto at,auto target,auto n){return hair.read(at,target,n);};
        check(capture_with_salon_undo(read,profile(),Memory::ped,out,why)&&out.rows[0].context==0&&out.rows[0].extra==0x3f800001,"use only the selected native hair object");
        hair.put(0x500008,Memory::source+24);
        check(capture_with_salon_undo(read,profile(),Memory::ped,out,why)&&out.rows[0].context==7000,"base hair can be selected instead");
        hair.put(0x500008,std::uint64_t{0x700000});
        check(!capture_with_salon_undo(read,profile(),Memory::ped,out,why),"unowned hair pointer rejected");
    }
    check(capture_targeted_provenance(selected,profile(),Memory::ped,out,why)&&out.rows.size()==3,"targeted receipt binds each actual selected object to exactly one owner source vector");
    check(out.rows[0].key==10&&out.rows[0].context==0&&out.rows[0].extra==0x3f800001&&out.rows[0].state==500,"real selected context0 requested state and nonzero final padding are retained without guessing or synthesis");
    m.put(0x500008,std::uint64_t{0x700000});check(!capture_targeted_provenance(selected,profile(),Memory::ped,out,why)&&out.rows.empty(),"same key/state in an unrelated selected object cannot manufacture source ownership");
    m.put(0x500008,std::uint64_t{0x910000});m.put(0x810190,Memory::source);m.put(0x810188,std::uint32_t{3});m.put(0x81018c,std::uint32_t{3});m.put(0x500008,Memory::source+24);
    check(!capture_targeted_provenance(selected,profile(),Memory::ped,out,why),"a selected address shared by multiple resource vectors has no unique targeted owner receipt");
    const auto reads=m.reads;auto unqualified=profile();unqualified.source_qualified=false;check(!capture_targeted_provenance(selected,unqualified,Memory::ped,out,why)&&m.reads==reads,"targeted receipt requires measured source layout authority before any reads");
}

}
int main(){try{order_and_exact_words();duplicate_and_ambiguity();incomplete_and_stability();targeted_selected_object_receipts();std::cout<<checks<<" source provenance checks passed\n";return 0;}catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<'\n';return 1;}}
