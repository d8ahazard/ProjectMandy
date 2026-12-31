#include "../src/trainer/actor_target.hpp"
#include "../src/trainer/bed_observation.hpp"
#include "../src/trainer/live_game_test.hpp"
#include <algorithm>
#include <functional>
#include <iostream>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>
using namespace mandy;
namespace {
int checks{};
void check(bool ok,const char* text){++checks;if(!ok)throw std::runtime_error(text);}
struct Fixture final:NativePort {
    static inline Fixture* current{};
    HostApi api{};Entity reference{0x120003,0x11223344},entity{0x860000,0x55667788};
    std::uint64_t model=0xfbf1dae41545b75dull,pointer=0x12345000;
    std::uint32_t persona=0x072b3ff4,selector{};
    bool valid=true,exists=true,ped=true,blocked=false;
    unsigned rounds{},pointer_reads{};std::set<std::string> missing;
    std::vector<std::string> calls;std::function<void(Fixture&)> second_round;
    Fixture(){current=this;api.size=sizeof(api);api.major=1;api.is_blocked=[](){return current->blocked?1:0;};
        api.entity_ptr=[](const Entity* e)->void*{auto& f=*current;++f.pointer_reads;
            check(e&&e->lo==f.entity.lo&&e->hi==f.entity.hi,"host receives the actual resolved Entity16");
            return reinterpret_cast<void*>(static_cast<std::uintptr_t>(f.pointer));};}
    bool available(std::string_view name)const override{return !missing.contains(std::string(name));}
    Slots call(std::string_view name,std::initializer_list<std::uint64_t> values)override{
        calls.emplace_back(name);const std::vector<std::uint64_t> a(values);Slots out{};
        if(name=="VI_GET_PERSISTENT_CHARACTER"){
            check(a==std::vector<std::uint64_t>{0x072b3ff4},"persistent lookup uses exact Jason logical hash");
            if(++rounds==2&&second_round)second_round(*this);
            std::memcpy(out.data(),&reference,sizeof(reference));return out;
        }
        if(name=="_GET_PERSCHAR_OUTFIT"){
            check(a==std::vector<std::uint64_t>{0x072b3ff4},"outfit getter takes one logical persona cell");
            out[0]=selector;return out;
        }
        if(name=="_IS_PERSISTENT_CHARACTER_VALID"||name=="VI_GET_PERSCHAR_CHARACTER_HASH"||name=="_GET_PERSCHAR_PED_INDEX"){
            check(a==std::vector<std::uint64_t>{reference.lo,reference.hi},"persistent getters retain both reference cells");
            if(name=="_IS_PERSISTENT_CHARACTER_VALID")out[0]=valid;
            else if(name=="VI_GET_PERSCHAR_CHARACTER_HASH")out[0]=persona;
            else std::memcpy(out.data(),&entity,sizeof(entity));return out;
        }
        check(a==std::vector<std::uint64_t>{entity.lo,entity.hi},"entity getters retain both Entity16 cells");
        if(name=="DOES_ENTITY_EXIST")out[0]=exists;
        else if(name=="IS_ENTITY_A_PED")out[0]=ped;
        else if(name=="GET_ENTITY_MODEL")out[0]=model;
        else throw std::runtime_error("Unexpected native: "+std::string(name));return out;
    }
    void read_only()const{
        const std::set<std::string> allowed{"VI_GET_PERSISTENT_CHARACTER","_IS_PERSISTENT_CHARACTER_VALID",
            "VI_GET_PERSCHAR_CHARACTER_HASH","_GET_PERSCHAR_PED_INDEX","DOES_ENTITY_EXIST","IS_ENTITY_A_PED",
            "GET_ENTITY_MODEL","_GET_PERSCHAR_OUTFIT"};
        check(std::all_of(calls.begin(),calls.end(),[&](const auto& s){return allowed.contains(s);}),
              "no player getter, creation, force-spawn or mutator native is called");
        check(calls.size()<=16,"resolver has a fixed sixteen-call bound");
    }
};
void success(){Fixture f;std::string why;auto result=resolve_existing_jason(&f.api,f,123,&why);
    check(result.has_value()&&why.empty(),"existing genuine Jason resolves");
    check(result->persona==f.persona&&result->model==f.model&&result->selector==0&&result->ped==f.pointer&&
          result->process_token==123,"actual identity and valid unset selector are retained");
    check(result->reference.hi==f.reference.hi&&result->entity.hi==f.entity.hi&&f.rounds==2&&f.pointer_reads==2,
          "two complete native/pointer resolutions retain reference generations");f.read_only();
    auto changed=*result;changed.process_token=124;check(!same_actor_target(*result,changed),"different process token is a different subject");}
void drift(){
    const std::vector<std::function<void(Fixture&)>> changes={[](auto& f){f.reference.hi^=1;},[](auto& f){f.entity.hi^=1;},
        [](auto& f){f.model^=1;},[](auto& f){f.persona=0xd058819f;},[](auto& f){f.selector=1;},[](auto& f){f.pointer+=16;}};
    for(auto change:changes){Fixture f;f.second_round=change;std::string why;
        check(!resolve_existing_jason(&f.api,f,123,&why)&&!why.empty(),"reference/entity/model/persona/selector/pointer drift refuses");f.read_only();}}
void unavailable(){
    for(const auto name:{"VI_GET_PERSISTENT_CHARACTER","_IS_PERSISTENT_CHARACTER_VALID","VI_GET_PERSCHAR_CHARACTER_HASH",
            "_GET_PERSCHAR_PED_INDEX","DOES_ENTITY_EXIST","IS_ENTITY_A_PED","GET_ENTITY_MODEL","_GET_PERSCHAR_OUTFIT"}){
        Fixture f;f.missing.insert(name);check(!resolve_existing_jason(&f.api,f,123)&&f.calls.empty(),"all bindings preflight before any native call");f.read_only();}
    {Fixture f;f.api.entity_ptr=nullptr;check(!resolve_existing_jason(&f.api,f,123)&&f.calls.empty(),"missing host pointer resolver refuses");}
    {Fixture f;f.api.size=offsetof(HostApi,entity_ptr);check(!resolve_existing_jason(&f.api,f,123)&&f.calls.empty(),"truncated host ABI refuses");}
    {Fixture f;check(!resolve_existing_jason(&f.api,f,0)&&f.calls.empty(),"missing current process token refuses");}
    {Fixture f;f.blocked=true;check(!resolve_existing_jason(&f.api,f,123)&&f.calls.empty(),"blocked host refuses");}
}
void invalid(){
    const std::vector<std::function<void(Fixture&)>> changes={[](auto& f){f.reference={};},[](auto& f){f.valid=false;},
        [](auto& f){f.entity={};},[](auto& f){f.exists=false;},[](auto& f){f.ped=false;},[](auto& f){f.pointer=0;},
        [](auto& f){f.model=0x6b13b6b43f959856ull;},[](auto& f){f.persona=0xd058819f;}};
    for(auto change:changes){Fixture f;change(f);check(!resolve_existing_jason(&f.api,f,123),"missing/invalid/non-ped/wrong identity refuses");f.read_only();}
}
}
struct BedPort final:NativePort{
    bool seated{},switched{},loaded{},bad{},missing{},partner_seated{},registered{};
    int presses{},releases{};bool switching{};
    std::uint64_t role=0xd058819f;
    int player_calls{},calls{},submits{};
    bool available(std::string_view n)const override{return !missing||n!="_GET_SCENARIO_POINT_PED_IS_USING";}
    Slots call(std::string_view n,std::initializer_list<std::uint64_t> args)override{
        ++calls;
        if(n=="PLAYER_PED_ID"){++player_calls;return {11,switched&&player_calls==2?8ull:7ull};}
        if(n=="GET_PLAYER_INDEX")return {1};
        if(n=="IS_PLAYER_SWITCH_IN_PROGRESS")return {switching?1ull:0ull};
        if(n=="VI_GET_PLAYER_CHARACTER_HASH")return {role};
        if(n=="VI_GET_PERSISTENT_CHARACTER")return {loaded?(registered&&*args.begin()==role?18ull:22ull):0ull};
        if(n=="VI_GET_PERSCHAR_CHARACTER_HASH"&&*args.begin()==18)return {role};
        if(n=="_GET_PERSCHAR_PED_INDEX"&&*args.begin()==18)return {11,7};
        if(n=="VI_GET_PERSCHAR_CHARACTER_HASH")return {role==0xd058819f?0x072b3ff4ull:0xd058819full};
        if(n=="_GET_PERSCHAR_PED_INDEX")return {33,9};
        if(n=="_IS_PERSISTENT_CHARACTER_VALID"||n=="DOES_ENTITY_EXIST"||n=="IS_ENTITY_A_PED"||n=="DOES_SCENARIO_POINT_EXIST")return {1};
        if(n=="GET_ENTITY_MODEL"||n=="GET_INTERIOR_FROM_ENTITY")return {998};
        if(n=="GET_ENTITY_COORDS"||n=="_GET_SCENARIO_POINT_COORDS")return {xy_slot({10,11,12}),fslot(12)};
        if(n=="_IS_OTHER_PROTAGONIST_AVAILABLE")return {loaded?1ull:0ull};
        if(n=="GET_ENTITY_HEADING")return {fslot(210)};
        if(n=="SET_CONTROL_VALUE_NEXT_FRAME"){
            if(args.begin()[2])++presses;else ++releases;
            return {1};
        }
        if(n=="ENABLE_CONTROL_ACTION"||n=="IS_CONTROL_PRESSED")return {1};
        if(n=="IS_PED_USING_ANY_SCENARIO")return {(*args.begin()==11?seated:partner_seated)?1ull:0ull};
        if(n=="TASK_USE_NEAREST_SCENARIO_TO_COORD"||n=="TASK_START_SCENARIO_AT_POSITION"){
            if(args.begin()[0]!=33||args.begin()[1]!=9)bad=true;
            if(n=="TASK_USE_NEAREST_SCENARIO_TO_COORD"&&args.size()!=10)bad=true;
            if(n=="TASK_START_SCENARIO_AT_POSITION"&&(args.size()!=12||args.begin()[2]!=123||args.begin()[7]!=1||args.begin()[8]))bad=true;
            ++submits;return {};
        }
        if(n=="_GET_SCENARIO_POINT_TYPE_PED_IS_USING")return {123};
        if(n=="_GET_SCENARIO_POINT_PED_IS_USING")return {44,2};
        if(n=="IS_PED_USING_THIS_SCENARIO")return {seated&&*args.begin()==11?1ull:0ull};
        if(n=="_GET_PED_USING_SCENARIO_POINT")return {};
        if(n=="TASK_USE_SCENARIO_POINT"){
            if(args.size()!=13||args.begin()[0]!=33||args.begin()[1]!=9||args.begin()[2]!=44||args.begin()[3]!=2)bad=true;
            ++submits;return {};
        }
        bad=true;throw std::runtime_error("unexpected call");
    }
};
void bed_checks(){
    for(auto role:{0xd058819fu,0x072b3ff4u}){
        BedPort s;s.registered=s.loaded=s.seated=true;s.role=role;
        const auto other=role==0xd058819fu?0x072b3ff4u:0xd058819fu;
        const auto request=BedObservation(s).handoff(other,1,2);
        check(request.expected_actor.lo==11&&request.target.lo==33&&request.target_persona==other&&request.expected_persona==role,"real partner is target");
        check(!request.flags[0]&&!request.flags[1]&&!request.flags[2]&&!s.bad&&!s.submits,"preserve both actors and no seat task manipulation");
        s.loaded=false;bool refused=false;
        try{BedObservation(s).handoff(other,1,3);}catch(const std::exception&){refused=true;}
        check(refused&&!s.submits,"never synthesize a missing partner");
    }
    {
    {
        using namespace mandy;
        check(BedObservation::measured_seat({1998.438f,1595.533f,25.413f},126465),"Lucia seat");
        check(BedObservation::measured_seat({1998.747f,1596.103f,25.404f},126465),"Jason seat");
        check(!BedObservation::measured_seat({1998.747f,1596.103f,25.804f},126465),"bed prompt not seat");
        check(!BedObservation::measured_seat({1998.438f,1595.533f,25.413f},0),"wrong interior");
        check(!BedPrompt::valid_title(0)&&!BedPrompt::valid_title(0x7ffff8000000ull)&&
              !BedPrompt::valid_title(UINT64_MAX),"reject invalid title spans");
    }
    for(const std::uint64_t title:{0x100000ull,0x7fff10000000ull}){
        using namespace mandy;
        using Word=std::uint32_t;
        using Address=std::uint64_t;
        using Result=BedInput::Result;
        const Address manager=title+0xab778d0,slot=manager+0xf48+30*96;
        Address table=0x4400000;
        Word floor=30;
        std::uint8_t dirty=0;
        BedInput::Ticket owned{};
        std::array<Word,22> layer{};
        const std::array<Word,4> entry{0x1e020074,4,0,2},empty{0xffff,0,0,0};
        const Address storage=slot+48;
        layer[8]=layer[9]=1;
        std::memcpy(&layer[10],&storage,8);
        std::memcpy(&layer[12],entry.data(),16);
        layer[16]=13;layer[17]=0xdd9db122;layer[21]=0x51e02;
        bool fail_refresh=false,physical=false,logical=false,signature=true;
        std::array<Word,22> paired{},focus{};
        bool block_context=false,fail_focus=false,shared_input=true;
        unsigned writes=0;
        auto refresh=[&]{
            dirty=0;floor=layer[9]?30u:0u;logical=physical=!floor;
            for(auto p:{&layer,&paired,&focus})
                for(int i:{0,4})std::memcpy(&(*p)[i],(*p)[9]?&(*p)[12]:empty.data(),16);
        };
        refresh();
        auto read=[&](Address at,void* to,std::size_t count){
            auto send=[&](const auto& v){if(count!=sizeof(v))return false;std::memcpy(to,&v,count);return true;};
            using Op=std::array<std::uint8_t,7>;
            if(at==title+0x50718f9)return send(Op{0x48,0x8d,0x3d,0xd0,0x5f,0xb0,0x05});
            if(at==title+0x41cb481)return signature&&send(Op{0x80,0x3d,0x8f,0xee,0x9a,0x06,1});
            if(at==title+0x41cb4b9)return send(Op{0xc6,0x05,0x57,0xee,0x9a,0x06,0});
            if(at==manager+0x308)return send(table);
            if(at==manager+0x2a45)return send(std::uint8_t{2});
            if(at==manager+0x2a47)return send(dirty);
            if(at==manager+0x2a40)return send(floor);
            if(at==slot)return send(layer);
            if(at==slot+3*96)return send(paired);
            if(at==slot+2*96)return send(focus);
            if(at==table+475*352+0x128)return send(0x65f9ec5bu);
            if(at==table+475*352+0x130)return send(0x100000001ull);
            if(at==table+475*352+0x28)return send(0x3001u);
            if(at==table+109*352+0x28)return send(shared_input?0x3001u:0x3002u);
            for(unsigned code:{541u,581u,249u,31u,28u,410u,109u}){
                const auto row=table+code*352;
                const Address list=0x5600000+8*code,binding=0x6000000+128*code;
                if(at==row+0x12c||at==binding+24)return send(code|0x20000u);
                if(at==row+0x158)return send(static_cast<std::uint8_t>((code%2?136:232)|(logical?2:0)));
                if(at==row+4)return send(1u);
                if(at==row+8)return send(list);
                if(at==list)return send(binding);
                if(at==binding+65)return send(static_cast<std::uint8_t>(code==109?!block_context:physical||(code!=410&&logical)));
            }
            return false;
        };
        auto exchange=[&](Address at,const void* old,const void* next,std::size_t len){
            void* field=nullptr;
            if(at==slot+36&&len==4)field=&layer[9];
            if(at==slot+3*96+36&&len==4)field=&paired[9];
            if(at==slot+2*96+36&&len==4&&!fail_focus)field=&focus[9];
            if(at==manager+0x2a47&&len==1&&!fail_refresh)field=&dirty;
            if(!field||std::memcmp(field,old,len))return false;
            std::memcpy(field,next,len);++writes;return true;
        };
        auto change=[&](bool undo=false,bool verifying=false){
            return BedInput::change(title,owned,undo,verifying,read,[](auto,auto){return true;},exchange);
        };
        signature=false;check(change()==Result::Retry&&!writes,"unknown input manager");
        signature=true;layer[9]=2;check(change()==Result::Retry&&!writes,"never remove stacked contexts");
        layer[9]=1;layer[17]^=1;check(change()==Result::Retry&&!writes,"wrong interaction");
        layer[17]^=1;floor=31;check(change()==Result::Retry&&!writes,"another context has priority");
        floor=30;fail_refresh=true;
        check(change()==Result::Retry&&layer[9]==1&&!owned.table&&writes==2,"rollback failed refresh");
        fail_refresh=false;
        check(change()==Result::Refresh&&owned.table==table&&!layer[9]&&dirty,"suspend one bed entry");
        check(change(false,true)==Result::Retry&&writes==4,"allow engine to rebuild bindings");
        refresh();physical=false;
        check(change(false,true)==Result::Retry&&writes==4,"enabled axes with one missing physical direction");
        physical=true;
        check(change(false,true)==Result::Verified&&writes==4,"all six physical bindings active");
        layer[21]+=65536;
        check(change(true)==Result::Retry&&writes==4,"do not revive a reused context");
        layer[21]-=65536;layer[13]++;
        check(change(true)==Result::Retry&&writes==4,"entry overwritten while away");
        layer[13]--;table+=1024;
        check(change(true)==Result::Retry&&writes==4,"new controls table");
        table-=1024;
        check(change(true)==Result::Refresh&&layer[9]&&dirty&&writes==6,"return original entry");
        refresh();
        check(change(true,true)==Result::Verified&&!owned.table,"return confirmed by game");
        check(change(true)==Result::Retry&&writes==6,"no unowned return");
        paired=focus=layer;
        auto setup=[&](auto& item,Word index,Word tag,Word key,Word serial){
            const Address addr=slot+index*96+48;
            std::memcpy(&item[10],&addr,8);
            item[12]=tag;item[14]=2;item[17]=key;item[21]=serial;
        };
        setup(paired,3,0x21020098,0x2bb53f1e,0x52102);
        setup(focus,2,0x2002009b,0x908ce3b8,0x32002);
        focus[18]=focus[19]=focus[20]=2;
        paired[13]++;refresh();
        check(change()==Result::Retry&&writes==6,"other owner has interaction context");
        paired[13]--;refresh();shared_input=false;
        check(change()==Result::Retry&&writes==6,"unrelated secondary binding");
        shared_input=true;fail_focus=true;
        check(change()==Result::Retry&&layer[9]&&paired[9]&&focus[9]&&!dirty&&!owned.table,"rollback partial stack");
        fail_focus=false;
        check(change()==Result::Refresh&&!layer[9]&&!paired[9]&&!focus[9]&&dirty,"release matched context set");
        refresh();block_context=true;
        check(change(false,true)==Result::Retry,"walking alone is not interaction readiness");
        block_context=false;
        check(change(false,true)==Result::Verified,"movement and interaction physically mapped");
        focus[21]+=65536;focus[9]=1;refresh();
        check(change(true)==Result::Retry&&!layer[9]&&!paired[9]&&focus[9],"preserve active replacement");
        focus[21]-=65536;focus[9]=0;refresh();
        check(change(true)==Result::Refresh&&layer[9]&&paired[9]&&focus[9],"return all suspended entries");
        refresh();
        check(change(true,true)==Result::Verified&&!owned.table,"confirm matched return");
        check(change()==Result::Refresh,"suspend before a new interaction");
        refresh();check(change(false,true)==Result::Verified,"second walking handoff");
        focus[21]+=65536;focus[13]++;
        check(change(true)==Result::Refresh&&layer[9]&&paired[9]&&!focus[9],"skip retired focus slot");
        refresh();
        check(change(true,true)==Result::Verified&&!owned.table,"return original context without expired focus");
    }
    {
        // Model a dynamic slot. Recycled handles must never close another prompt.
        using A=std::uint64_t;
        using C=std::uint32_t;
        constexpr A title=0x7fff10000000ull,groups=0x201000,actions=0x202000,object=0x400000,vt=title+0x55000,list=0x450000;
        BedPrompt::Pool g{0x510000,32,1850,{},0x610000,0xffffff};
        BedPrompt::Pool e{0x710000,3872,320,{},0x810000,0x1ffff};
        C slot=29,stamp=0x1affffff,script=0x5b5eeffe;
        std::array<C,4> handles{0x40002,0x40005,0x40006,0x40001};
        C keys[]{0xe3f63a64,0xa313f24d,0x4c059837,0x7576ae41};
        C registered=(slot<<8)|0x1a;
        auto read=[&](A at,void* dst,std::size_t size){
            auto send=[&](auto v){if(size!=sizeof(v))return false;std::memcpy(dst,&v,size);return true;};
            if(at==title+0x98f84a0)return send(groups);
            if(at==title+0xa9b3f48)return send(actions);
            if(at==groups)return send(g);
            if(at==actions)return send(e);
            if(at==g.flags+slot*4)return send(stamp);
            if(at==g.data+slot*g.stride+0x18)return send(object);
            if(at==object)return send(vt);
            if(at==vt+8)return send(title+0x369ab60);
            if(at==object+0xfc)return send(C{4});
            if(at==object+0x100)return send(list);
            if(at==list)return send(handles);
            if(at==object+0x150)return send(registered);
            for(unsigned j=0;j<4;++j){
                auto idx=handles[j]&e.mask;
                if(at==e.flags+4*idx)return send(C{0x5ffff});
                if(at==e.data+e.stride*idx+0x24)return send(keys[j]);
                if(at==e.data+e.stride*idx+0x24c)return send(script);
            }
            return false;
        };
        C removed{};
        auto close=[&]{return BedPrompt::close(title,read,[&](C handle){removed=handle;return true;});};
        ++script;check(!close()&&!removed,"other owner");--script;
        ++keys[2];check(!close()&&!removed,"other actions");--keys[2];
        stamp+=0x1000000;check(!close()&&!removed,"recycled prompt");stamp-=0x1000000;
        handles[2]+=0x20000;check(!close()&&!removed,"recycled action");handles[2]-=0x20000;
        check(close()&&removed==registered,"close the matching interaction by its script handle");
    }
        BedPort s;LiveGameTest lab;
        auto table=json::parse(R"({"calls":{"GET_ENTITY_HEADING":"fe","GET_PLAYER_INDEX":"i","GET_ENTITY_COORDS":"veb"}})");
        auto read=[&](const char* request){return lab.command(s,json::parse(request),table,0);};
        check(read(R"({"op":"native","name":"GET_ENTITY_HEADING","args":["player"]})").get("value")->number()==210,"typed GTAMCP actor");
        check(read(R"({"op":"native","name":"GET_PLAYER_INDEX","args":[]})").get("value")->number()==1,"zero-argument GTAMCP call");
        check(json::dump(read(R"({"op":"native","name":"GET_ENTITY_COORDS","args":["player",true]})")).find("[10,11,12]")!=std::string::npos,"GTAMCP vector");
        for(auto spec:{R"({"op":"native","name":"BAD","args":[]})",R"({"op":"native","name":"GET_ENTITY_HEADING","args":[77]})",R"({"op":"native","name":"GET_ENTITY_COORDS","args":["player",1]})"}){
            bool rejected=false;try{read(spec);}catch(...){rejected=true;}check(rejected&&!s.bad,"reject mismatched arguments");
        }
        json::Value cfg=json::parse(R"({"actions":{"INPUT_SWITCH_CHARACTER":true},"reads":{"GET_ENTITY_HEADING":"float"}})");
        json::Value step=json::parse(R"({"op":"pulse","action":"INPUT_SWITCH_CHARACTER","ms":100,"enable":true})");
        lab.command(s,step,cfg,5);lab.tick(s,2,true);lab.tick(s,10,false);
        check(lab.busy()&&!s.presses,"wait for menu release");
        lab.tick(s,30,true);lab.tick(s,150,true);
        check(!lab.busy()&&s.presses==1&&s.releases==1,"native press and release");
        lab.command(s,step,cfg,200);lab.tick(s,230,true);s.role=0x072b3ff4u;lab.tick(s,240,true);
        check(!lab.busy()&&s.releases==2,"release if actor changes");
        bool refused=false;
        try{lab.command(s,json::parse(R"({"op":"pulse","action":"INPUT_FORGED"})"),cfg,1000);}catch(...){refused=true;}
        check(refused&&!s.bad&&!s.submits,"reject unknown actions");
        auto value=lab.command(s,json::parse(R"({"op":"read","actor":"player","name":"GET_ENTITY_HEADING"})"),cfg,1000);
        check(value.get("value")&&value.get("value")->number()==210,"typed live read");
        auto cmd=json::Value::Object{{"op","switch_script"},{"from",std::to_string(s.role)},{"method","standard"}};
        int transfers=0;
        auto submit=[&](std::uint32_t role,bool mode){if(role==0xd058819fu&&mode)++transfers;return true;};
        lab.command(s,cmd,cfg,1100);lab.dispatch(s,1450,false,submit);
        check(lab.story()&&!transfers,"no dispatch over menu");
        lab.dispatch(s,1550,true,submit);lab.dispatch(s,1750,true,submit);
        check(transfers==1&&!lab.busy(),"one submission for the expected actor");
        lab.command(s,cmd,cfg,1900);s.role=0xd058819fu;lab.dispatch(s,2400,true,submit);
        check(transfers==1&&!lab.busy(),"stale actor never submits a switch");
        s.role=0x072b3ff4u;s.switching=true;lab.command(s,cmd,cfg,2800);lab.dispatch(s,3200,true,submit);
        check(transfers==1&&!lab.busy()&&!s.bad,"no overlap with a game switch");
    }
    BedPort p;BedObservation observe(p);
    check(observe.capture(false).get("error")&&p.calls==0,"no reads outside the qualified session");
    auto a=observe.capture(true);
    check(a.get("player")&&!a.get("player")->get("type")&&a.get("partner")&&!a.get("partner")->get("loaded")->boolean(),"no invented scenario or partner");
    p.loaded=true;p.seated=true;
    auto b=observe.capture(true);
    check(b.get("player")&&b.get("player")->get("type")->text()=="123"&&b.get("player")->get("point_position")&&b.get("partner")->get("loaded")->boolean(),"point and loaded partner");
    p.role=0x072b3ff4;p.missing=true;
    auto c=observe.capture(true);
    check(c.get("partner_persona")->text()==std::to_string(0xd058819fu)&&c.get("player")->get("unavailable")&&!c.get("player")->get("type"),"missing point read stays unknown");
    p.switched=true;p.player_calls=0;
    check(observe.capture(true).get("error")&&!p.bad,"reject changed actor and never submit tasks");
    BedPort f;BedObservation probe(f);BedObservation::Seat seat{};
    f.seated=f.loaded=true;
    check(probe.test(seat,true,1).get("captured")&&probe.test(seat,false,2).get("error")&&!f.submits,"do not displace player");
    for(auto role:{0xd058819fu,0x072b3ff4u}){
        f.role=role;f.seated=true;
        check(probe.test(seat,true,10).get("captured"),"capture exact point");
        f.seated=false;
        check(probe.test(seat,false,20).get("submitted")&&probe.test(seat,false,21).get("error"),"one shot only");
    }
    check(!f.bad&&f.submits==2,"partner only, both directions");
    BedPort r;r.loaded=true;BedObservation loc(r);
    json::Value::Object q{{"room","998"},{"target",std::to_string(0x072b3ff4u)},{"x",14.0},{"y",11.0},{"z",12.0},{"heading",90.0},{"pose","nearest"}};
    check(loc.position_test(q).get("submitted")&&r.submits==1,"use nearby point at the recorded seat");
    q["pose"]="123";check(loc.position_test(q).get("error")&&r.submits==1,"never invent a scenario");
    r.partner_seated=true;check(loc.position_test(q).get("submitted")&&r.submits==2&&!r.bad,"same partner pose without warp");
    q["x"]=10.0;check(loc.position_test(q).get("error")&&r.submits==2,"occupied seat");
    f.seated=true;probe.test(seat,true,30);f.seated=false;
    check(probe.test(seat,false,180030).get("error")&&f.submits==2,"stale point expires");
}
int main(){try{success();drift();unavailable();invalid();bed_checks();std::cout<<checks<<" actor target checks passed\n";return 0;}
    catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
