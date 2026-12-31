#include "../src/trainer/trainer_model.hpp"
#include "../src/trainer/body_shape_native.hpp"
#include <cstring>
#include "../src/features/body_slots.hpp"
#include <iostream>
#include <map>
#include <set>
#include <stdexcept>
using namespace mandy;
namespace {
unsigned checks{};
void check(bool yes,const char* why){++checks;if(!yes)throw std::runtime_error(why);}
bool near(float a,float b){return std::fabs(a-b)<1e-4f;}
const BodyControl& control(std::string_view key){const auto* c=BodyShape::control(key);if(!c)throw std::runtime_error("unknown control");return *c;}

// One fake game: bodies by ped pointer, each a set of body-control values and a size.
struct Game {
    struct Body {std::map<std::uint32_t,float> values;float size{0.942f};};
    std::map<std::uint64_t,Body> bodies;
    std::optional<BodySubject> subject{BodySubject{0x1000,0x6b13b6b43f959856ull,BodyLead::Lucia}};
    std::string gate,subject_why;
    unsigned subject_calls{},reads{},writes{},size_reads{},size_writes{};
    std::vector<std::tuple<std::uint64_t,std::uint32_t,float,float>> write_log;
    std::set<std::uint32_t> ignore;   // writes accepted but not kept
    std::optional<BodyWrite> force,force_size;
    Body& body(std::uint64_t ped){
        auto& b=bodies[ped];
        if(b.values.empty())for(const auto& c:kBodyControls){b.values[c.more]=0.2f;if(c.less)b.values[c.less]=0.1f;}
        return b;
    }
    BodyShapeBackend backend(){
        BodyShapeBackend out;
        out.unavailable=[this]{return gate;};
        out.subject=[this](std::string& why){++subject_calls;why=subject_why;return subject;};
        out.read=[this](std::uint64_t ped,std::span<const std::uint32_t> ids,std::span<float> values,std::span<std::uint8_t> present){
            ++reads;auto& b=body(ped);
            for(std::size_t i=0;i<ids.size();++i){auto f=b.values.find(ids[i]);present[i]=f!=b.values.end();values[i]=present[i]?f->second:0.f;}
            return true;
        };
        out.write=[this](std::uint64_t ped,std::uint32_t id,float expected,float value,float& readback){
            if(force)return *force;
            auto& b=body(ped);auto f=b.values.find(id);if(f==b.values.end())return BodyWrite::Refused;
            if(!near(f->second,expected))return BodyWrite::Stale;
            ++writes;write_log.emplace_back(ped,id,expected,value);
            if(!ignore.contains(id))f->second=value;
            readback=f->second;return near(readback,value)?BodyWrite::Applied:BodyWrite::NotApplied;
        };
        out.read_size=[this](std::uint64_t ped)->std::optional<float>{++size_reads;return body(ped).size;};
        out.write_size=[this](std::uint64_t ped,float expected,float value,float& readback){
            if(force_size)return *force_size;
            auto& b=body(ped);if(!near(b.size,expected))return BodyWrite::Stale;
            ++size_writes;b.size=value;readback=value;return BodyWrite::Applied;
        };
        return out;
    }
    float at(std::uint64_t ped,std::uint32_t id){return body(ped).values.at(id);}
};

void idle_and_gates(){
    {BodyShape none(BodyShapeBackend{});none.advance(false,1);check(none.blocked()=="Body shape is not configured for this session","unconfigured controller says so");}
    Game g;g.gate="Body shape is not qualified for this game process";BodyShape s(g.backend());
    s.advance(false,1);check(g.subject_calls==0&&s.blocked()==g.gate,"an unqualified session never looks up the player");
    g.gate.clear();
    for(int i=0;i<10;++i)s.advance(false,2+i*0.1);
    check(g.subject_calls==2&&g.reads==0&&g.writes==0,"with nothing set the lead is probed twice a second and nothing is read");
    check(s.blocked().empty()&&s.lead()==BodyLead::Lucia,"Lucia is recognised");
    g.subject.reset();g.subject_why="Body shape works on Jason and Lucia (including Lucia as Mandy or Vicki)";s.advance(false,10);
    check(s.blocked()==g.subject_why&&!s.lead(),"another model blocks with the reason");
    check(!s.set_slider("chest_fat",401)&&!s.set_slider("chest_fat",-101)&&!s.set_slider("size",99)&&!s.set_slider("size",126)&&!s.set_slider("nope",10)&&!s.set_slider("chest_fat",std::nan("")),"slider ranges are enforced");
}

void pair_and_single_controls(){
    Game g;BodyShape s(g.backend());const auto ped=g.subject->ped;
    const auto& fat=control("chest_fat");const auto& muscle=control("chest_muscle");
    check(s.set_slider("chest_fat",50)&&s.set_slider("chest_muscle",-30),"sliders set");
    s.advance(false,1);
    check(near(g.at(ped,fat.more),0.7f)&&near(g.at(ped,fat.less),0.1f),"positive slider raises 'more' and leaves 'less' at its own value");
    check(near(g.at(ped,muscle.more),-0.1f),"a single-input control goes below its own value");
    for(const auto& [p,id,expected,value]:g.write_log){(void)p;(void)id;(void)value;check(near(expected,0.2f),"every write names the value it read first");}
    const auto writes=g.writes;s.advance(false,1.1);check(g.writes==writes,"held values are not rewritten");
    check(s.set_slider("chest_fat",-40),"slider lowered");s.advance(false,1.2);
    check(near(g.at(ped,fat.more),0.2f)&&near(g.at(ped,fat.less),0.5f),"negative slider restores 'more' and raises 'less'");
    check(s.holding()&&s.status().find("Lucia: ")==0,"status names the lead");
    const auto reset=s.reset(false);
    check(reset.ok&&!s.holding()&&near(g.at(ped,fat.more),0.2f)&&near(g.at(ped,fat.less),0.1f)&&near(g.at(ped,muscle.more),0.2f),"reset restores every original value");
    check(s.slider("chest_fat")==0&&s.slider("chest_muscle")==0,"reset puts sliders back to the start");
}

void caps_and_macros(){
    Game g;const auto ped=g.subject->ped;const auto& fat=control("belly_fat");g.body(ped).values[fat.more]=1.4f;BodyShape s(g.backend());
    s.set_slider("belly_fat",150);s.advance(false,1);check(near(g.at(ped,fat.more),2.9f),"previous 150 remains additive");
    check(s.set_slider("belly_fat",400),"400 percent available");s.advance(false,2);
    check(near(g.at(ped,fat.more),4.0f)&&s.peak_control()==4.0,"control capped at 4.0 even over a positive starting value");
    check(s.reset(false).ok&&near(g.at(ped,fat.more),1.4f)&&!s.holding(),"reset restores pre-ceiling value");
    check(s.set_slider("all_fat",400)&&s.slider("calf_fat")==400,"macro also accepts the new limit");
    s.reset(false);
    auto limited=g.backend();auto write=limited.write;
    limited.write=[write](auto target,auto id,float expected,float value,float& after){
        auto result=write(target,id,expected,std::min(value,2.f),after);
        return result==BodyWrite::Applied&&value>2.f?BodyWrite::NotApplied:result;
    };
    BodyShape clamped(limited);clamped.set_slider("belly_fat",400);clamped.advance(false,3);
    check(clamped.peak_control()==2.0&&clamped.reset(false).ok&&near(g.at(ped,fat.more),1.4f),"intermediate native clamp retains exact reset receipt");
    check(s.set_slider("all_muscle",40)&&s.slider("all_muscle")==40&&s.slider("biceps")==40&&s.slider("chest_fat")==0,"all-muscle moves every muscle control only");
    s.set_slider("biceps",0);check(s.slider("all_muscle")==std::round(40.0*13/14),"the macro shows the rounded average");
}

void game_puts_values_back(){
    Game g;const auto ped=g.subject->ped;const auto& c=control("hip_width");BodyShape s(g.backend());s.set_slider("hip_width",20);
    s.advance(false,1);check(near(g.at(ped,c.more),0.4f),"applied");
    g.body(ped).values[c.more]=0.3f;s.advance(false,1.01);
    check(near(g.at(ped,c.more),0.5f),"a value the game puts back becomes the new base");
    for(int i=0;i<60;++i){g.body(ped).values[c.more]=0.3f;s.advance(false,1.02+i*0.01);}
    check(near(g.at(ped,c.more),0.3f)&&s.message().find("left to the game")!=std::string::npos,"a control the game keeps driving is left to the game");
    const auto writes=g.writes;s.advance(false,2);check(g.writes==writes,"no fighting after letting go");
}

void write_results(){
    {Game g;g.force=BodyWrite::Fault;BodyShape s(g.backend());s.set_slider("neck_fat",10);s.advance(false,1);
     check(s.faulted()&&s.blocked().find("faulted")!=std::string::npos,"a faulted call switches body shape off");
     const auto calls=g.subject_calls;s.advance(false,5);check(g.subject_calls==calls,"nothing runs after a fault");
     check(!s.reset(false).ok,"reset after a fault reports it");}
    {Game g;g.force=BodyWrite::Stale;BodyShape s(g.backend());s.set_slider("neck_fat",10);s.advance(false,1);
     check(!s.holding()&&!s.faulted(),"a stale read writes nothing and records nothing");
     g.force.reset();s.advance(false,1.1);check(s.holding(),"the next frame applies with a fresh read");}
    {Game g;const auto& c=control("neck_muscle");g.ignore.insert(c.more);BodyShape s(g.backend());s.set_slider("neck_muscle",10);s.advance(false,1);
     const auto writes=g.writes;s.advance(false,1.1);
     check(g.writes==writes&&s.message().find("did not read back")!=std::string::npos,"a write that does not read back is not retried");}
}

void paused_and_leads(){
    Game g;BodyShape s(g.backend());const std::uint64_t lucia=0x1000,jason=0x2000;const auto& c=control("calf_fat");
    s.set_slider("calf_fat",30);s.advance(true,1);check(g.subject_calls==0&&g.writes==0,"nothing happens during an appearance operation");
    s.advance(false,1);check(near(g.at(lucia,c.more),0.5f),"Lucia shaped");
    g.subject=BodySubject{jason,kBodyJasonModel,BodyLead::Jason};s.advance(false,2);
    check(s.lead()==BodyLead::Jason&&s.slider("calf_fat")==0&&!g.bodies.contains(jason),"Jason has his own sliders and his body is not even read");
    check(near(g.at(lucia,c.more),0.5f),"Lucia keeps her shape while Jason is played");
    g.subject=BodySubject{lucia,0x6b13b6b43f959856ull,BodyLead::Lucia};const auto writes=g.writes;s.advance(false,3);
    check(g.writes==writes&&s.slider("calf_fat")==30,"back on Lucia: nothing compounds, nothing rewritten");
    check(s.reset(false).ok&&near(g.at(lucia,c.more),0.2f),"reset after switching back restores Lucia's own value");
    // Mandy replacement: same logical Lucia, new model; a rebuilt store brings its own values.
    s.set_slider("calf_fat",30);s.advance(false,4);
    g.subject=BodySubject{lucia,0x95460bfdb3907738ull,BodyLead::Lucia};g.body(lucia).values[c.more]=0.25f;s.advance(false,5);
    check(near(g.at(lucia,c.more),0.55f),"after Mandy's store is rebuilt the slider applies on Mandy's own value");
    check(s.reset(false).ok&&near(g.at(lucia,c.more),0.25f),"reset restores Mandy's own value, not Lucia's");
    g.subject.reset();g.subject_why="Waiting for the played character";s.set_slider("calf_fat",10);s.advance(false,6);
    check(!s.lead()&&s.blocked()==g.subject_why,"loss of the player is reported");
}

void swap_rebind(){
    Game g;BodyShape s(g.backend());auto& b=g.body(g.subject->ped);
    const auto id=control("calf_fat").more;
    s.advance(false,0);s.set_slider("calf_fat",30);s.set_slider("size",110);s.advance(false,1);
    check(s.prepare_swap().ok&&!s.holding()&&near(b.values[id],0.2f)&&near(b.size,0.942f),"release before rebuilding a reused ped");
    b.values[id]=0.5f;b.size=1.0362f; // incoming defaults equal the old modified values
    s.advance(true,2);check(!s.holding()&&near(b.values[id],0.5f),"no writes while swapping");
    s.advance(false,3);check(near(b.values[id],0.8f)&&near(b.size,1.13982f),"new store gets both deltas even when old values coincide");
    for(int i=0;i<4;++i){
        check(s.prepare_swap().ok&&near(b.values[id],0.5f)&&near(b.size,1.0362f),"never compound over repeated swaps");
        s.advance(false,4+i);
    }
    g.force=BodyWrite::Stale;
    check(!s.prepare_swap().ok&&s.holding(),"failed release keeps ownership");
    g.force.reset();s.advance(false,8);g.force_size=BodyWrite::Refused;
    check(!s.prepare_swap().ok&&s.holding(),"failed size release keeps ownership");
    g.force_size.reset();check(s.prepare_swap().ok,"recover after failed release");
    g.ignore.insert(id);s.advance(false,9);g.ignore.clear();
    check(near(b.values[id],0.5f)&&s.prepare_swap().ok,"discard previous body's blocked controls");
    s.advance(false,10);check(near(b.values[id],0.8f),"fresh body retries a previously refused slider");
    g.subject=BodySubject{0x2000,0xfbf1dae41545b75dull,BodyLead::Jason};
    const auto writes=g.writes;check(s.prepare_swap().ok&&g.writes==writes,"never write a lost subject");
    s.advance(false,11);check(s.slider("calf_fat")==0&&!s.holding(),"Jason has separate settings");
}

void post_swap_settle(){
    Game g;BodyShape s(g.backend());const auto id=control("calf_fat").more;
    s.advance(false,1);s.set_slider("calf_fat",25);s.prepare_swap();
    g.ignore.insert(id);s.advance(false,2);const auto first=g.writes;
    g.ignore.clear();s.advance(false,2.05);check(g.writes==first,"no retry every tick");
    s.advance(false,2.16);check(s.holding()&&near(g.at(0x1000,id),0.45f),"transient post-swap refusal recovers automatically");
    s.prepare_swap();g.ignore.insert(id);s.advance(false,3);const auto second=g.writes;
    g.ignore.clear();g.body(0x1000).values[id]=0.45f;s.advance(false,3.3);
    check(s.holding()&&g.writes==second,"late readback never gets the delta twice");
    check(s.prepare_swap().ok&&near(g.at(0x1000,id),0.2f),"late readback keeps original baseline");
    g.ignore.insert(id);const auto start=g.writes;for(int i=0;i<20;++i)s.advance(false,4+0.15*i);
    check(g.writes==start+4&&!s.holding(),"one initial attempt plus three retries maximum");
    s.prepare_swap();s.advance(false,9);const auto deadline=g.writes;
    s.advance(false,10.1);check(g.writes==deadline,"no delayed retry past one second");
    check(s.reset(false).ok&&s.message().empty(),"reset clears old warnings");
}

void body_size(){
    Game g;const auto ped=g.subject->ped;BodyShape s(g.backend());
    s.set_slider("size",110);s.advance(false,1);check(near(g.body(ped).size,0.942f*1.1f)&&g.size_writes==1,"size grows from the character's own");
    s.advance(false,1.1);check(g.size_writes==1,"held size is not rewritten");
    g.body(ped).size=0.942f;s.advance(false,1.2);check(near(g.body(ped).size,0.942f*1.1f),"size is held when the game puts it back");
    s.set_slider("size",100);s.advance(false,1.3);check(near(g.body(ped).size,0.942f),"size back to the character's own");
    {Game big;big.body(0x1000).size=1.2f;BodyShape b(big.backend());b.set_slider("size",125);b.advance(false,1);check(near(big.body(0x1000).size,1.25f),"size never exceeds 1.25");}
    {Game odd;odd.body(0x1000).size=0.7f;BodyShape b(odd.backend());b.set_slider("size",120);b.advance(false,1);check(odd.size_writes==0&&b.message().find("outside")!=std::string::npos,"an unusual own size is refused");}
    {Game f;f.force_size=BodyWrite::Fault;BodyShape b(f.backend());b.set_slider("size",110);b.advance(false,1);check(b.faulted(),"a size fault switches body shape off");}
}

struct Port:NativePort {
    std::set<std::string> missing;Entity ped{7,8};std::uint32_t persona{kBodyLuciaPersona};std::uint64_t model{0x95460bfdb3907738ull};bool exists{true};
    bool available(std::string_view name)const override{return !missing.contains(std::string(name));}
    Slots call(std::string_view name,std::initializer_list<std::uint64_t>)override{
        Slots out{};
        if(name=="PLAYER_PED_ID")std::memcpy(out.data(),&ped,sizeof(ped));
        else if(name=="DOES_ENTITY_EXIST")out[0]=exists;
        else if(name=="VI_GET_PLAYER_CHARACTER_HASH")out[0]=persona;
        else if(name=="GET_ENTITY_MODEL")out[0]=model;
        return out;
    }
};
std::uint32_t capability_value=1;int write_code=0;
std::uint32_t fake_capability() noexcept{return capability_value;}
int fake_read(std::uint64_t,const std::uint32_t*,std::uint32_t count,float* values,std::uint8_t* present) noexcept{for(std::uint32_t i=0;i<count;++i){values[i]=0.2f;present[i]=1;}return 0;}
int fake_write(std::uint64_t,std::uint32_t,float,float value,float* readback) noexcept{*readback=value;return write_code;}
int fake_size_read(std::uint64_t,float* size) noexcept{*size=1.f;return 0;}
int fake_size_write(std::uint64_t,float,float value,float* readback) noexcept{*readback=value;return 0;}

void native_binding(){
    Port port;std::string gate;std::uint64_t pointer=0x5000;
    const BodyShapeExports full{fake_capability,fake_read,fake_write,fake_size_read,fake_size_write};
    auto backend=native_body_shape_backend(port,full,[&]{return gate;},[&](Entity){return pointer;});
    std::string why;
    check(backend.unavailable().empty(),"qualified host and gate pass");
    auto subject=backend.subject(why);check(subject&&subject->lead==BodyLead::Lucia&&subject->ped==0x5000,"Lucia as Mandy is Lucia");
    port.model=0x63073d1ee4a0783aull;check(backend.subject(why).has_value(),"Lucia as Vicki is Lucia");
    port.persona=kBodyJasonPersona;port.model=kBodyJasonModel;subject=backend.subject(why);check(subject&&subject->lead==BodyLead::Jason,"Jason is Jason");
    port.model=0x6b13b6b43f959856ull;check(!backend.subject(why)&&why.find("Jason and Lucia")!=std::string::npos,"Jason persona on Lucia's model is refused");
    port.persona=0x12345678;port.model=kBodyJasonModel;check(!backend.subject(why),"another persona is refused");
    port.persona=kBodyLuciaPersona;port.model=0x6b13b6b43f959856ull;pointer=0;check(!backend.subject(why)&&why.find("reachable")!=std::string::npos,"no ped object, no subject");
    pointer=0x5000;port.exists=false;check(!backend.subject(why),"a missing ped is refused");port.exists=true;
    port.missing.insert("VI_GET_PLAYER_CHARACTER_HASH");check(!backend.subject(why)&&why=="Missing native: VI_GET_PLAYER_CHARACTER_HASH","missing natives are named");port.missing.clear();
    gate="Body shape is not qualified for this game process";check(backend.unavailable()==gate,"the qualification gate is honoured");gate.clear();
    capability_value=0;check(backend.unavailable().find("did not match")!=std::string::npos,"host capability off blocks");capability_value=1;
    BodyShapeExports partial=full;partial.size_write=nullptr;check(!native_body_shape_backend(port,partial,[]{return std::string();},[](Entity){return std::uint64_t{1};}).unavailable().empty(),"incomplete host exports block");
    float readback{};
    for(const auto& [code,expected]:std::initializer_list<std::pair<int,BodyWrite>>{{0,BodyWrite::Applied},{1,BodyWrite::Stale},{2,BodyWrite::NotApplied},{3,BodyWrite::Refused},{4,BodyWrite::Fault},{9,BodyWrite::Refused}}){
        write_code=code;check(backend.write(1,2,0.2f,0.3f,readback)==expected,"host codes map to write results");
    }
    write_code=0;
}

struct Menu:NativePort {
    bool available(std::string_view)const override{return true;}
    Slots call(std::string_view name,std::initializer_list<std::uint64_t>)override{Slots out{};if(name=="VI_GET_PLAYER_CHARACTER_HASH")out[0]=kBodyLuciaPersona;return out;}
};
const Row* find_row(const Trainer& t,std::string_view id){for(const auto& r:t.rows())if(r.id==id)return &r;return nullptr;}

void trainer_page(){
    Menu port;Trainer t(port);
    check(t.activate("character").ok,"character opens");
    const auto& rows=t.rows();std::size_t models=rows.size(),body=rows.size();
    for(std::size_t i=0;i<rows.size();++i){if(rows[i].id=="character.models")models=i;if(rows[i].id=="character.body")body=i;}
    check(body==models+1,"Body shape sits right after Models & animals");
    check(t.activate("character.body").ok&&t.page()=="character.body","Body shape opens");
    const auto* size=find_row(t,"body.slider.size");check(size&&size->experimental&&size->minimum==100&&size->maximum==125,"size row bounds");
    check(t.blocked(*size)=="Body shape is not configured for this session","unconfigured body shape is refused in the menu");
    check(find_row(t,"body.credits")&&find_row(t,"body.credits")->label.find("KLVS and Z-ROX")!=std::string::npos,"the page credits KLVS and Z-ROX");
    Game g;BodyShape s(g.backend());t.configure_body_shape(&s);
    check(t.blocked(*size)=="Enable experimental actions in Tools / Settings"||t.blocked(*size)=="Waiting for the played character","experimental or lead gate");
    s.advance(false,1);t.activate("settings.experimental");
    check(t.blocked(*size).empty(),"qualified, experimental and on Lucia: available");
    check(t.activate("character.body.chest").ok&&find_row(t,"body.slider.breast_size"),"group pages list their controls");
    check(find_row(t,"body.slider.breast_size")->maximum==400,"menu exposes +400 percent");
    check(t.select("body.slider.breast_size")&&t.adjust(1).ok&&t.number("body.slider.breast_size")==5,"Right moves the slider one step");
    check(t.suffix(*find_row(t,"body.slider.breast_size"))=="+5%","slider shows a signed percent");
    s.advance(false,1.1);check(near(g.at(0x1000,control("breast_size").more),0.25f),"the slider applies to Lucia");
    t.set_appearance_busy(true);check(t.blocked(*find_row(t,"body.slider.breast_size"))=="Wait for the current appearance operation","appearance operations block the sliders");t.set_appearance_busy(false);
    t.back();check(t.page()=="character.body","group page returns to Body shape");
    const auto reset=t.activate("body.reset");check(reset.ok&&near(g.at(0x1000,control("breast_size").more),0.2f),"menu reset restores the original body");
    Trainer about(port);bool credited=false;
    about.activate("tools");if(about.activate("about").ok)for(const auto& r:about.rows())credited|=r.label.find("KLVS and Z-ROX")!=std::string::npos;
    check(credited,"the about page credits KLVS and Z-ROX");
}
}
static void batch_slots(){
    using namespace pm::features::body_shape;
    std::array<SlotEntry,300> entries{};
    entries[0]={11,4,0,5};entries[7]={11,3,0,7};entries[129]={11,3,0,10};entries[299]={22,3,0,12};
    std::uint32_t ids[]{22,11,11,77},offsets[4]{};
    unsigned calls=0;
    auto read=[&](unsigned first,SlotEntry* buffer,unsigned count){
        ++calls;
        if(first+count>entries.size())return false;
        std::memcpy(buffer,entries.data()+first,count*sizeof(SlotEntry));return true;
    };
    check(find_slots(300,3,ids,4,offsets,read)&&calls==3,"single bounded store walk");
    check(offsets[0]==48&&offsets[1]==28&&offsets[2]==28&&offsets[3]==0xffffffffu,"type, duplicates and missing slots");
    check(!find_slots(301,3,ids,4,offsets,read),"reject incomplete reads");
    check(!find_slots(50001,3,ids,4,offsets,read),"reject unbounded store");
}
int main(){
    try{batch_slots();idle_and_gates();pair_and_single_controls();caps_and_macros();game_puts_values_back();write_results();paused_and_leads();swap_rebind();post_swap_settle();body_size();native_binding();trainer_page();}
    catch(const std::exception& e){std::cerr<<"FAIL after "<<checks<<" checks: "<<e.what()<<"\n";return 1;}
    std::cout<<"trainer body shape tests passed: "<<checks<<" checks\n";return 0;
}
