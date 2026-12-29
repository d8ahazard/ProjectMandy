// SPDX-License-Identifier: GPL-3.0-or-later
#include "../src/trainer/police_response.hpp"
#include <iostream>
#include "../src/trainer/heat_transfer.hpp"
#include "../src/trainer/responder_role.hpp"
using namespace mandy;
namespace {
void require(bool pass){if(!pass)throw std::runtime_error("police scenario failed");}
struct Fake:NativePort{
    int count{},incidents{};
    bool shooting{},defending{},ambiguous{},mission{},driving{},network{},changed{},busy{},wanted{},fail{},stale{},officer_firing{};
    bool available(std::string_view)const override{return true;}
    Slots call(std::string_view n,std::initializer_list<std::uint64_t> args)override{
        if(n=="PLAYER_PED_ID")return {1,71};
        std::vector<std::uint64_t> a(args);
        if(n=="GET_MAX_WANTED_LEVEL")return {5};
        if(n=="VI_RAISE_PLAYER_WANTED_LEVEL"){
            ++incidents;
            if(a!=std::vector<std::uint64_t>{3,73,1})incidents=99;
            if(fail)throw std::runtime_error("unknown");
            return {};
        }
        const auto id=a.at(0);
        if(n=="DOES_ENTITY_EXIST"||n=="IS_ENTITY_A_PED"||n=="IS_ENTITY_A_VEHICLE")return {!(stale&&id==3)};
        if(n=="IS_PED_A_PLAYER")return {id==1};
        if(n=="GET_ENTITY_HEALTH")return {90};
        if(n=="GET_ENTITY_COORDS")return {xy_slot(Vec3{static_cast<float>(id),0,0})};
        if(n=="GET_ENTITY_MODEL")return {id+(changed&&id==3?50:40)};
        if(n=="GET_PLAYER_WANTED_LEVEL")return {wanted};
        if(n=="IS_ENTITY_A_MISSION_ENTITY")return {mission&&id==3};
        if(n=="NETWORK_GET_ENTITY_IS_NETWORKED")return {network&&id==2};
        if(n=="GET_VEHICLE_PED_IS_USING")return driving&&id==3?Slots{9,79}:Slots{};
        if(n=="GET_DRIVER_OF_VEHICLE")return {3,73};
        if(n=="GET_MELEE_TARGET_FOR_PED"||n=="HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY")return {};
        if(n=="IS_PED_SHOOTING")return {(id==3&&shooting)||(id==1&&defending)||(id==2&&officer_firing)};
        if(n=="_0x85BB783A449A3082")return {(id==3&&(a[2]==1||ambiguous))||(id==1&&a[2]==3)};
        if(n=="_0xC6083B9EAAA46238"||n=="_0x6CD3654A4EA32D06"||n=="_0xCCDE4ED762A365A5")return {};
        if(n=="GET_SCRIPT_TASK_STATUS")return {busy?1ull:7ull};
        if(n=="TASK_COMBAT_PED"){
            ++count;
            if(a!=std::vector<std::uint64_t>{2,72,3,73,0,0,2500,0})count=99;
            if(fail)throw std::runtime_error("unknown");
            return {};
        }
        throw std::runtime_error("unrecognized call");
    }
};
struct TransferPort:Fake{
    bool aimed{},assigned{},dropped{},clear_effect{},self{},animal{},already{},pending{};
    int released{},request{};
    std::uint64_t recipient{},patrol{},npc_level{2},cap{5},expected_score{};
    bool no_pursuit{};
    Slots call(std::string_view n,std::initializer_list<std::uint64_t> args)override{
        std::vector<std::uint64_t> a(args);
        if(n=="GET_FINAL_RENDERED_CAM_COORD"||n=="GET_FINAL_RENDERED_CAM_ROT")return {};
        if(n=="START_SHAPE_TEST_LOS_PROBE")return {22};
        if(n=="GET_SHAPE_TEST_RESULT"){
            if(pending)return {1};
            *reinterpret_cast<unsigned*>(a.at(1))=aimed;
            reinterpret_cast<float*>(a.at(2))[1]=3;
            reinterpret_cast<float*>(a.at(3))[2]=1;
            *reinterpret_cast<Entity*>(a.at(4))=aimed?Entity{3,73}:Entity{};
            return {2};
        }
        const auto id=a.empty()?0:a[0];
        const bool tagged=id==recipient&&assigned&&(!released||!dropped);
        const bool player=id==1&&wanted&&(!released||!clear_effect);
        if(n=="GET_MAX_WANTED_LEVEL")return {cap};
        if(n=="GET_ENTITY_MODEL"&&patrol&&id==patrol)return {0xfb38739e1536b27full};
        if(n=="IS_PED_HUMAN")return {!(animal&&id==2)};
        if(n=="IS_PED_A_PLAYER")return {id==1||(self&&id==3)};
        if(n=="GET_PLAYER_WANTED_LEVEL")return {tagged?npc_level:player||(already&&id==3)?2ull:0ull};
        if(n=="_0xC6083B9EAAA46238")return {player?42ull:tagged?48ull:UINT64_MAX};
        if(n=="_0x6CD3654A4EA32D06")return {player||(tagged&&!no_pursuit)?1ull:0ull};
        if(n=="GET_WANTED_LEVEL_THRESHOLD")return {id*100};
        if(n=="REPORT_CRIME"){
            require(a.size()==1&&id%16==8);
            const auto* body=reinterpret_cast<const std::byte*>(id+8);
            Entity e{};std::uint32_t key{};std::uint16_t score{};
            std::memcpy(&key,body+0x20,4);std::memcpy(&e,body+0x24,16);std::memcpy(&score,body+0x74,2);
            require(key==0xabcu&&e.hi==70+e.lo&&score==(expected_score?expected_score:wanted?200:100));
            ++request;recipient=e.lo;
            if(fail)throw std::runtime_error("submission uncertain");
            return {};
        }
        if(n=="CLEAR_PLAYER_WANTED_LEVEL"){
            require(a==std::vector<std::uint64_t>{1,71});++released;return {};
        }
        return Fake::call(n,args);
    }
};
void mark_test(int mode){
    TransferPort p;p.wanted=mode==1;p.assigned=true;p.fail=mode==4;
    HeatTransfer t(p,[](auto){},[&](){return mode==2?0u:0xabcu;});
    HostApi host{};host.major=1;host.size=sizeof(host);host.game_build=[](){return 1794606036u;};
    host.is_blocked=[](){return 0;};
    host.world_get_all=[](std::uint32_t,Entity* e,int){e[0]={3,73};e[1]={2,72};e[2]={1,71};return 3;};
    FeatureQualification q{};q.native_profile_verified=q.power_crime_verified=q.sandbox_world_targets_verified=true;
    q.reticle_vehicle_entry_verified=q.heat_transfer_reads_verified=true;q.incident_report_verified=mode!=3;
    require(t.begin(&host,q,100,123,true,nullptr,true)==(mode==0));
    if(!mode)require(!t.begin(&host,q,120,123,true,nullptr,true));
    for(std::uint64_t now=350;now<33000;now+=250)t.advance(&host,q,now,123,true);
    require(!t.active()&&!p.released&&p.request==((!mode||mode==4)?1:0));
    if(!mode)require(p.recipient==2&&t.message()=="NPC 2 stars and pursued");
}
void five_test(int mode){
    TransferPort p;p.assigned=true;p.expected_score=500;p.npc_level=mode==5?1:5;
    p.patrol=mode==2?0:3;p.already=mode==1;p.mission=mode==3;p.driving=mode==4;
    p.cap=mode==6?4:5;p.wanted=mode==7;p.no_pursuit=mode==8;p.fail=mode==9;
    HeatTransfer t(p,[](auto){},[]{return 0xabcu;});
    HostApi host{};host.major=1;host.size=sizeof(host);host.game_build=[](){return 1794606036u;};
    host.is_blocked=[](){return 0;};
    host.world_get_all=[](std::uint32_t,Entity* e,int){e[0]={3,73};e[1]={2,72};e[2]={1,71};return 3;};
    FeatureQualification q{};q.native_profile_verified=q.power_crime_verified=q.sandbox_world_targets_verified=true;
    q.reticle_vehicle_entry_verified=q.heat_transfer_reads_verified=q.incident_report_verified=true;
    const bool accepted=mode==0||mode==1||mode==5||mode==8;
    require(t.begin(&host,q,100,123,true,nullptr,5,mode!=0)==accepted);
    for(std::uint64_t now=350;now<33000;now+=250)t.advance(&host,q,now,123,true);
    require(!t.active()&&!p.released&&!p.incidents&&!p.count&&p.request==(accepted||mode==9?1:0));
    if(p.request)require(p.recipient==(mode==0?2:3));
    if(mode==5)require(t.message()=="NPC 1 of 5 stars observed");
    else if(mode==8)require(t.message()=="NPC 5 stars. No pursuer confirmed");
    else if(accepted)require(t.message()=="NPC 5 stars and pursued");
}
struct ResponderPort:TransferPort{
    std::vector<std::uint64_t> reports;
    bool changed_group{},shared_incident{},ignore{},already_max{};
    unsigned group_reads{};
    Slots call(std::string_view n,std::initializer_list<std::uint64_t> args)override{
        const auto id=args.size()?*args.begin():0;
        if(n=="GET_PED_RELATIONSHIP_GROUP_DEFAULT_HASH"){
            if(id==2)return {0xffffffffa49e591cull};
            if(id==3)return {0xffffffffad7b8c13ull};
            if(id==4)return {0xe884f9b9ull};
            if(id==5)return {changed_group&&++group_reads>1?0ull:0x98787966ull};
            throw std::runtime_error("Invalid group subject");
        }
        if(n=="GET_PLAYER_WANTED_LEVEL"&&id==2&&already_max)return {5};
        if(n=="REPORT_CRIME"){
            const auto result=TransferPort::call(n,args);
            reports.push_back(recipient);
            return result;
        }
        if(!ignore&&std::find(reports.begin(),reports.end(),id)!=reports.end()){
            if(n=="GET_PLAYER_WANTED_LEVEL")return {5};
            if(n=="_0xC6083B9EAAA46238")return {shared_incident?42ull:100ull+id};
        }
        return TransferPort::call(n,args);
    }
};
void responder_test(int mode){
    ResponderPort p;p.wanted=true;p.expected_score=500;p.driving=true;
    p.mission=mode==1;p.network=mode==2;p.already_max=mode==3;p.changed_group=mode==4;
    p.shared_incident=mode==5;p.ignore=mode==6;p.fail=mode==7;p.cap=mode==8?4:5;
    p.animal=mode==10;p.self=mode==11;p.stale=mode==12;
    std::vector<std::string> log;
    HeatTransfer t(p,[&](std::string s){log.push_back(s);},[]{return 0xabcu;});
    HostApi host{};host.major=1;host.size=sizeof(host);host.game_build=[](){return 1794606036u;};
    host.is_blocked=[](){return 0;};
    host.world_get_all=[](std::uint32_t,Entity* e,int){
        e[0]={1,71};e[1]={2,72};e[2]={3,73};e[3]={4,74};e[4]={5,75};e[5]={3,73};return 6;
    };
    FeatureQualification q{};q.native_profile_verified=q.power_crime_verified=q.sandbox_world_targets_verified=true;
    q.reticle_vehicle_entry_verified=q.heat_transfer_reads_verified=q.incident_report_verified=true;
    q.responder_group_verified=mode!=9;
    require(t.begin_responders(&host,q,100,123,true)==(mode!=8&&mode!=9));
    if(t.active())require(!t.begin_responders(&host,q,101,123,true));
    for(std::uint64_t now=120;now<34000;now+=100){
        const auto before=p.request;
        if(mode==14&&now>=500)p.wanted=false;
        t.advance(&host,q,now,mode==13?124:123,true);
        require(p.request-before<=1);
    }
    require(!t.active()&&!p.released&&!p.incidents&&!p.count);
    if(mode==7){require(p.request==1);return;}
    if(mode==8||mode==9||mode==13){require(!p.request);return;}
    std::vector<std::uint64_t> expected;
    if(mode!=2&&mode!=3&&mode!=10)expected.push_back(2);
    if(mode!=1&&mode!=11&&mode!=12)expected.push_back(3);
    if(mode!=4)expected.push_back(5);
    require(p.reports==expected);
    const auto matches=mode==5||mode==6?0:expected.size();
    require(t.message().find("confirmed "+std::to_string(matches)+"/"+std::to_string(expected.size()))!=std::string::npos);
    if(mode==14)require(std::any_of(log.begin(),log.end(),[](auto& s){
        return s.find("player transition")!=std::string::npos&&s.find("new=0/-1/")!=std::string::npos;
    }));
    t.advance(&host,q,130000,123,true);
    require(!t.needs_tick());
}
struct ConflictPort:ResponderPort{
    bool civilian_wanted{},old_damage{},uncertain{},distant{};
    static constexpr std::uint64_t rival=0xe3410bc9u;
    std::array<std::uint64_t,6> current{0,1,12,13,14,15};
    std::array<std::uint64_t,6> defaults{0,0,0xa49e591cu,0xad7b8c13u,0xe884f9b9u,0x98787966u};
    std::array<bool,6> laws{false,false,true,true,false,false},blocking{};
    int mode{},writes{},clears{};
    std::vector<std::pair<std::uint64_t,std::uint64_t>> orders;
    Slots call(std::string_view n,std::initializer_list<std::uint64_t> args)override{
        const std::vector<std::uint64_t> a(args);
        const auto id=a.empty()?0:a.front();
        if(mode==16&&n=="GET_ENTITY_HEALTH"&&id==3&&!orders.empty())return {};
        if(n=="GET_PED_RELATIONSHIP_GROUP_HASH")return {current.at(id)};
        if(n=="GET_PED_RELATIONSHIP_GROUP_DEFAULT_HASH")return {defaults.at(id)};
        if(n=="_0xCC532654BF7AE433")return {laws.at(id)};
        if(n=="_GET_BLOCKING_OF_NON_TEMPORARY_EVENTS")return {blocking.at(id)};
        if(mode>=25&&(n=="IS_PED_SHOOTING"||n=="HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY"))return {};
        if(n=="IS_PED_IN_COMBAT")return {!orders.empty()&&(mode<25||mode==29)};
        if(n=="SET_PED_RELATIONSHIP_GROUP_DEFAULT_HASH"||n=="SET_BLOCKING_OF_NON_TEMPORARY_EVENTS"){
            require(id!=1&&id!=4&&a[1]==70+id&&mode!=1);
            if(n=="SET_PED_RELATIONSHIP_GROUP_DEFAULT_HASH")defaults.at(id)=a[2];
            else blocking.at(id)=a[2]!=0;
            return {};
        }
        if(n=="_CLEAR_PED_COMBAT_TARGETS"){require(id!=1&&id!=4&&mode!=1);++clears;return {};}
        if(n=="SET_PED_RELATIONSHIP_GROUP_HASH"){
            require(a.size()==3&&id!=1&&id!=4&&a[1]==70+id&&mode!=1);
            ++writes;
            if(mode!=9)current.at(id)=a[2];
            if(mode==10&&a[2]==rival)throw std::runtime_error("uncertain assignment");
            return {};
        }
        if(n=="CLEAR_PED_TASKS"){require(mode>=19&&id==2&&a[1]==72&&a.size()==4);return {};}
        if(n=="GET_RELATIONSHIP_BETWEEN_PEDS"){
            if(mode>=19)return {a[2]==1?0ull:4ull};
            require(a.size()==4&&a[1]==70+id&&a[3]==70+a[2]);
            if(a[2]==1)return {mode==11?5ull:2ull};
            return {current.at(id)==rival&&current.at(a[2])==rival&&!(mode==12&&id==3)?5ull:0ull};
        }
        if(n=="TASK_COMBAT_PED"){
            if(mode>=19){
                require(id==2&&a[2]==3&&laws[3]&&!laws[2]&&!blocking[3]&&blocking[2]);
                require(current[2]==0xb94fc338u&&defaults[2]==0xb94fc338u&&current[3]==13);
                require(reports.size()==1&&reports.front()==2);
            }else if(mode!=1){
                require(current.at(id)==rival&&current.at(a[2])==rival);
                require(defaults.at(id)==rival&&defaults.at(a[2])==rival);
                require(blocking.at(id)&&blocking.at(a[2])&&!laws.at(id)&&!laws.at(a[2]));
            }
            require(a.size()==8&&a[0]!=1&&a[2]!=1&&a[0]!=a[2]&&a[1]==70+a[0]&&a[3]==70+a[2]&&a[6]==20000);
            orders.emplace_back(a[0],a[2]);if(uncertain)throw std::runtime_error("uncertain");
            return {};
        }
        if(n=="GET_ENTITY_COORDS"&&id==5&&distant)return {xy_slot(Vec3{40,0,0})};
        if(n=="GET_PLAYER_WANTED_LEVEL"&&id==4&&civilian_wanted)return {5};
        if(n=="_0xC6083B9EAAA46238"&&id==4&&civilian_wanted)return {55};
        if(n=="IS_PED_SHOOTING")return {id==2};
        if(n=="_0x85BB783A449A3082")return {id==2};
        if(n=="HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY")return {old_damage||(a[2]==2&&!orders.empty())};
        return ResponderPort::call(n,args);
    }
};
struct CrowdPort:ConflictPort{
    unsigned seeks{},registered{},released_tasks{};
    bool became_suspect{};
    Slots call(std::string_view n,std::initializer_list<std::uint64_t> args)override{
        const std::vector<std::uint64_t> a(args);
        const auto id=a.empty()?0:a.front();
        if(n=="SET_PED_RELATIONSHIP_GROUP_DEFAULT_HASH"||n=="SET_PED_RELATIONSHIP_GROUP_HASH"){
            require(id>1&&id<=5&&a.size()==3&&a[1]==id+70);
            (n=="SET_PED_RELATIONSHIP_GROUP_DEFAULT_HASH"?defaults:current).at(id)=a[2];
            return {};
        }
        if(n=="CLEAR_PED_TASKS"||n=="_CLEAR_PED_COMBAT_TARGETS"){
            require(id>1&&id<=5);++released_tasks;return {};
        }
        if(n=="REGISTER_HATED_TARGETS_AROUND_PED"){
            require(a.size()==4&&id>1&&!laws.at(id));++registered;return {};
        }
        if(n=="TASK_COMBAT_HATED_TARGETS"){
            require(a.size()==10&&id>1&&a[5]==20000&&registered>seeks);++seeks;return {};
        }
        if(n=="TASK_COMBAT_PED"){
            require(a.size()==8&&id>1&&a[2]>1&&a[2]!=id);
            orders.emplace_back(id,a[2]);return {};
        }
        if(n=="IS_PED_IN_COMBAT"||n=="IS_PED_SHOOTING"||n=="HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY")return {};
        auto result=ConflictPort::call(n,args);
        if(n=="REPORT_CRIME"&&became_suspect){
            require(registered>0);current.at(recipient)=0xb94fc338u;
        }
        return result;
    }
};
void crowd_test(int mode){
    CrowdPort p;p.expected_score=mode==4?300:500;p.blocking[2]=true;
    p.mission=mode==5;p.network=mode==5;p.distant=mode==5;
    p.became_suspect=mode==7;
    const auto original=p;
    HeatTransfer t(p,[](auto){},[&]{return mode==6?0u:0xabcu;},[&](Entity e,bool value){
        require(e.lo>1&&e.lo<=5);p.laws.at(e.lo)=value;return true;
    });
    HostApi host{};host.major=1;host.size=sizeof(host);host.game_build=[](){return 1794606036u;};
    host.is_blocked=[](){return 0;};
    host.world_get_all=[](std::uint32_t,Entity* e,int){
        e[0]={1,71};e[1]={2,72};e[2]={3,73};e[3]={4,74};e[4]={5,75};e[5]={3,73};return 6;
    };
    FeatureQualification q{};q.native_profile_verified=q.power_crime_verified=q.sandbox_world_targets_verified=true;
    q.reticle_vehicle_entry_verified=q.heat_transfer_reads_verified=q.incident_report_verified=true;
    q.responder_group_verified=q.animal_combat_verified=q.animal_attack_verified=q.conflict_reads_verified=true;
    const auto name=mode==1||mode==6||mode==7?"npc.both":mode==2?"npc.retire":mode==4||mode==5?"npc.report":"npc.attack";
    require(t.control(&host,q,100,123,true,nullptr,name,mode==0?0:mode==2||mode==3?2:1,mode==4?3:5,mode==0?1:2));
    for(std::uint64_t now=150;now<7800;now+=100)t.advance(&host,q,now,123,true);
    std::sort(p.reports.begin(),p.reports.end());
    require(!p.released_tasks);
    if(mode==1||mode==4||mode==7)require(p.reports==std::vector<std::uint64_t>({2,3,4,5}));
    else if(mode==5)require(p.reports==std::vector<std::uint64_t>({4}));
    else require(p.reports.empty());
    if(mode==2){
        require(!p.laws[2]&&!p.laws[3]&&!p.laws[5]&&p.current[4]==14&&p.current[3]==0xe884f9b9u);
        require(p.orders.empty()&&!p.seeks);
    }else if(mode==0)require(p.orders.size()==1&&p.orders.front().first==2&&!p.seeks&&p.laws[3]);
    else if(mode==4||mode==5)require(!p.registered&&!p.released_tasks);
    else{
        const auto count=mode==3?3u:4u;
        require(p.seeks==count&&p.orders.size()==count&&p.registered==2*count);
        if(mode==3){
            // Responder 5 is closer to civilian 4 but should select 3.
            for(const auto& [from,to]:p.orders)require(from!=4&&to!=4);
            require(std::find(p.orders.begin(),p.orders.end(),std::pair<std::uint64_t,std::uint64_t>{5,3})!=p.orders.end());
        }
        require(p.blocking[2]&&p.current[2]==(mode==7?0xb94fc338u:ConflictPort::rival));
    }
    require(t.control(&host,q,7800,123,true,nullptr,"npc.stop",0,5,2));
    t.advance(&host,q,7900,123,true);
    if(mode==7)for(unsigned i=2;i<=5;++i)require(p.current.at(i)==0xb94fc338u);
    require(!t.active()&&p.laws==original.laws&&(mode==7||p.current==original.current)&&
        p.defaults==original.defaults&&p.blocking==original.blocking);
}
void conflict_test(int mode){
    ConflictPort p;p.mode=mode;p.expected_score=500;p.wanted=true;p.civilian_wanted=mode==1;
    p.mission=mode==3;p.uncertain=mode==4;p.old_damage=mode==5;p.distant=mode==8;
    if(mode==18)p.blocking[2]=true;
    if(mode>=19)p.laws[5]=true;
    if(mode==21)p.laws[5]=p.laws[3]=false;
    if(mode==22||mode==28)p.ignore=true;
    if(mode==23)p.shared_incident=true;
    if(mode==24)p.cap=4;
    const auto original=p;
    unsigned restore_attempts=0;
    std::vector<std::string> trace;
    HeatTransfer t(p,[&](const std::string& line){trace.push_back(line);},[&]{return mode==20?0u:0xabcu;},[&](Entity e,bool value){
        require(e.lo==2||e.lo==3);
        if(value)++restore_attempts;
        if(mode==33&&value&&restore_attempts==1)return false;
        if(mode==34&&value)throw std::runtime_error("Unknown restore status");
        if(mode==17||(mode==30&&value))return false;
        p.laws.at(e.lo)=value;return true;
    });
    HostApi host{};host.major=1;host.size=sizeof(host);host.game_build=[](){return 1794606036u;};
    host.is_blocked=[](){return 0;};
    host.world_get_all=[](std::uint32_t,Entity* e,int){
        e[0]={1,71};e[1]={2,72};e[2]={3,73};e[3]={4,74};e[4]={5,75};e[5]={3,73};return 6;
    };
    FeatureQualification q{};q.native_profile_verified=q.power_crime_verified=q.sandbox_world_targets_verified=true;
    q.reticle_vehicle_entry_verified=q.heat_transfer_reads_verified=q.incident_report_verified=true;
    q.responder_group_verified=q.animal_combat_verified=q.animal_attack_verified=true;q.conflict_reads_verified=mode!=6;
    const bool nearby=mode==7||mode==8;
    require(t.begin_responders(&host,q,100,123,true,!nearby,mode==1||mode==2,nearby,mode>=19)==(mode!=6&&mode!=24));
    for(std::uint64_t now=150;now<34000;now+=100){
        if(mode==13&&now==1150)p.current[2]=88; // another script owns this actor now
        if(mode==14&&now==1150)p.changed=true; // model replaced
        if(mode>=25&&mode<=29&&now==2150){
            p.laws[2]=true;
            p.defaults[2]=original.defaults[2];
            p.current[2]=mode==27?88:original.current[2];
            p.blocking[2]=false;
        }
        if(mode==26&&now==3150)p.laws[2]=true;
        if(mode==31&&now==2150)p.laws[2]=true;
        if(mode==31&&now==2250)p.laws[2]=false;
        if(mode==32&&now==2150)p.blocking[2]=false;
        t.advance(&host,q,now,123,mode!=15||now<1150);
    }
    require(!t.active()&&!p.released&&!p.incidents);
    for(unsigned i=2;i<=5;++i){
        if((mode==13||mode==27)&&i==2)require(p.current[i]==88);
        else if((mode==14||mode==16)&&i==3)require(p.current[i]==ConflictPort::rival);
        else require(p.current[i]==10+i);
        if((mode==14||mode==16)&&i==3)continue;
        if((mode==30||mode==34)&&i==2){
            require(!p.laws[i]&&p.defaults[i]==original.defaults[i]&&p.blocking[i]==original.blocking[i]);
            continue;
        }
        require(p.defaults[i]==original.defaults[i]&&p.laws[i]==original.laws[i]&&p.blocking[i]==original.blocking[i]);
    }
    if(mode>=19){
        if(mode>=25){
            const auto count=[&](std::string_view text){return std::count_if(trace.begin(),trace.end(),
                [&](const auto& line){return line.find(text)!=std::string::npos;});};
            const bool repair=mode==25||mode==26||mode==32;
            require(count("combat role repair actor=")==int(repair));
            if(repair)require(count("verified=1")==1);
            if(mode==27)require(count("role ownership changed")==1);
            if(mode==30)require(count("field=law")==1&&count("failed=1")==1);
            if(mode==33)require(restore_attempts==2&&count("combat restore check")==1&&count("failed=0")==1);
            if(mode==34)require(restore_attempts==1&&count("failed=1")==1);
            require(p.request==1&&p.orders.size()==1&&p.clears==1);
            return;
        }
        const bool sent=mode==19||mode==22||mode==23;
        require(p.request==int(sent)&&p.orders.size()==std::size_t(sent)&&p.clears==int(sent));
        if(sent)require(t.message().find(mode==19?"5 stars 1/1":"5 stars 0/1")!=std::string::npos);
        if(!sent)require(!p.writes);
        return;
    }
    if(mode==0)require(p.writes==6&&p.clears==3);
    if(mode==16)require(t.message().find("Damage 1")!=std::string::npos);
    if(mode==1||mode==2||mode==6||nearby)require(!p.writes);
    if(mode==10)require(p.writes==2);
    if(nearby){
        require(p.orders.empty()&&p.reports.size()==(mode==7?4u:3u)&&p.reports[2]==4);
        return;
    }
    require(!p.request);
    const std::size_t counts[]={3,4,0,2,1,3,0,0,0,0,0,0,0,3,3,3,1,0,3};
    require(p.orders.size()==counts[mode]);
    for(auto [a,b]:p.orders){
        if(mode==1)require((a==4)!=(b==4));
        else require(a!=4&&b!=4);
        if(mode==3)require(a!=3&&b!=3);
    }
    if(mode==0||mode==5)require(t.message().find(mode==0?"Damage 1":"Damage 0")!=std::string::npos);
}
void role_test(){
    constexpr std::uint64_t base=0x140000000ull;
    std::uint64_t ped=0x200000000ull;
    std::array<std::byte,0x2200> data{};
    auto put=[&](unsigned i,auto x){std::memcpy(data.data()+i,&x,sizeof(x));};
    put(0x30,std::uint8_t{3});put(0x9c,0x60001u);put(0x100,77u);
    put(0x108,ped+0x200);put(0x118,ped+0x500);put(0x200+2*95,std::uint16_t{0});
    put(0x620,ped+0x800);put(0x628,0x190ull);put(0x808,ped);put(0x83c,7u);
    const auto read=[&](std::uint64_t at,void* out,std::size_t size){
        if(at==base+0xabbeecc)at=ped+0x100;
        if(at==base+0xabbeed8)at=ped+0x108;
        if(at==base+0xabbeee8)at=ped+0x118;
        if(at<ped||at>=ped+data.size()||size>data.size()-(at-ped))return false;
        std::memcpy(out,data.data()+at-ped,size);return true;
    };
    unsigned writes{};
    auto toggle=[&](bool value){return change_responder_role(read,base,[&]{return ped;},[&](auto at,auto expected){
        require(at==ped+0x83c&&expected==(value?6u:7u));put(0x83c,expected^1u);++writes;return true;
    },value);};
    require(toggle(false)&&!toggle(false)&&toggle(true));
    put(0x808,ped+16);require(!toggle(false));put(0x808,ped);
    put(0x628,0x180ull);require(!toggle(false));put(0x628,0x190ull);
    put(0x200+2*95,std::uint16_t{0xffff});require(!toggle(false)&&writes==2);
}
void pool_test(){
    constexpr std::uint64_t base=0x140000000ull,pool=0x200000000ull;
    std::array<std::byte,64> data{};
    auto set=[&](int i,auto v){std::memcpy(data.data()+i,&v,sizeof(v));};
    set(0,pool);set(12,42u);set(16,22u);set(32,1ull);set(40,pool);
    const auto reader=[&](std::uint64_t at,void* out,std::size_t size){
        if(at==base+0x9296ea8||at==base+0xa02ceb8){std::memcpy(out,&pool,8);return true;}
        if(at<pool||at+size>pool+data.size())return false;
        std::memcpy(out,data.data()+at-pool,size);return true;
    };
    require(report_capacity(reader,base));set(16,32u);require(!report_capacity(reader,base));
    set(16,12u);set(32,0x300fffffeull);require(!report_capacity(reader,base));
}
void class_test(){
    constexpr std::uint64_t base=0x7fff10000000ull,root=0x7fff20000000ull,types=root+0x200,defs=root+0x300,flags=root+0x4000;
    std::array<std::byte,0x5000> data{};
    auto put=[&](std::uint64_t at,auto value){std::memcpy(data.data()+at-root,&value,sizeof(value));};
    put(root+0x10,defs);put(root+0x18,2u);put(root+0x28,types);put(root+0x30,1u);
    put(types,30u);put(types+0x28,0xabcu);put(defs,0xabcu);put(defs+0xb28,0xabdu);
    const auto read=[&](std::uint64_t at,void* out,std::size_t n){
        if(at==base+0x98f7fb8&&n==8){const auto value=root;std::memcpy(out,&value,8);return true;}
        if(at<root||at+n>root+data.size())return false;
        std::memcpy(out,data.data()+at-root,n);return true;
    };
    require(incident_class(read,base)==0xabcu);
    require(!incident_class(read,0x800000000000ull-4));
    require(!incident_class(read,UINT64_MAX));
    put(types+0x20,1u);put(types+0x18,flags);put(flags+0x20,0xabdu);
    require(incident_class(read,base)==0xabdu);
    put(flags,1u);require(incident_class(read,base)==0xabcu);
    put(defs,0x123u);require(!incident_class(read,base));
    put(root+0x10,0ull);require(!incident_class(read,base));
}
void lock_scenario(int mode){
    TransferPort p;p.wanted=true;p.aimed=mode!=1;
    std::vector<std::string> logs;HeatAim aim(p);HeatTransfer t(p,[&](std::string s){logs.push_back(s);},[]{return 0xabcu;});
    HostApi host{};host.major=1;host.size=sizeof(host);host.game_build=[](){return 1794606036u;};
    host.is_blocked=[](){return 0;};
    host.world_get_all=[](std::uint32_t,Entity* e,int){e[0]={3,73};e[1]={2,72};e[2]={1,71};return 3;};
    FeatureQualification q{};q.native_profile_verified=q.power_crime_verified=q.sandbox_world_targets_verified=q.incident_report_verified=true;
    q.reticle_vehicle_entry_verified=q.sandbox_camera_ray_verified=q.sandbox_rendered_view_verified=q.heat_transfer_reads_verified=true;
    aim.advance(1000,123,true,true,false,0);aim.advance(1060,123,true,true,false,0);
    require(aim.preview(1060)==(mode!=1));
    p.aimed=false;
    // Gameplay thread paused while the user navigated the native menu.
    aim.advance(11000,123,true,true,true,mode==2?1900:1100);
    const bool lock=mode!=1&&mode!=2;
    require(aim.locked()==lock);
    p.changed=mode==3;p.stale=mode==4;p.mission=mode==5;
    aim.advance(11100,123,true,true,false,mode==2?1900:1100);
    const bool result=t.begin(&host,q,mode==6?72000:11200,mode==7?124:123,true,&aim);
    require(result==(mode<3));
    require(p.request==(mode<3?1:0)&&p.released==0);
    if(result)require(p.recipient==(mode==0?3ull:2ull));
    aim.advance(15000,123,true,false,false,mode==2?1900:1100);
    require(!aim.locked());
}
void transfer_scenario(int mode){
    TransferPort p;std::vector<std::string> logs;
    HeatTransfer t(p,[&](std::string s){logs.push_back(s);},[]{return 0xabcu;});
    HostApi host{};host.major=1;host.size=sizeof(host);host.game_build=[](){return 1794606036u;};
    host.is_blocked=[](){return 0;};
    host.world_get_all=[](std::uint32_t,Entity* e,int){e[0]={3,73};e[1]={2,72};e[2]={1,71};return 3;};
    FeatureQualification q{};q.native_profile_verified=q.power_crime_verified=q.sandbox_world_targets_verified=q.incident_report_verified=true;
    q.reticle_vehicle_entry_verified=q.sandbox_camera_ray_verified=q.sandbox_rendered_view_verified=true;
    q.heat_transfer_reads_verified=mode!=8;
    p.wanted=mode!=7;p.aimed=mode!=1&&mode!=2&&mode!=3;
    p.animal=mode==2;p.network=mode==3;p.mission=mode==4;p.self=mode==5;p.driving=mode==6;
    p.pending=mode==9;p.assigned=mode>=10;p.clear_effect=true;
    p.already=mode==12;p.fail=mode==13;p.dropped=mode==14;
    const bool begun=t.begin(&host,q,100,123,true);
    require(begun==(mode!=7&&mode!=8));
    if(begun)require(!t.begin(&host,q,120,123,true));
    t.advance(&host,q,180,123,true);
    p.changed=mode==11;
    for(std::uint64_t now=430;now<33000;now+=250)t.advance(&host,q,now,123,true);
    const bool expected=mode<4||mode==10||mode==11||mode==13||mode==14;
    require(p.request==(expected?1:0));
    if(expected)require(p.recipient==(mode==1?2ull:3ull));
    require(!t.active()&&p.released==((mode==10||mode==14)?1:0)&&!logs.empty());
    require((t.message().find("NPC pursuit observed")!=std::string::npos)==(mode==10));
}
void scenario(int mode){
    Fake port;PoliceObservation s;PoliceResponse r;
    HostApi host{};host.major=1;host.size=sizeof(host);host.game_build=[](){return 1794606036u;};
    host.is_blocked=[](){return 0;};
    host.world_get_all=[](std::uint32_t,Entity* e,int){e[0]={1,71};e[1]={2,72};e[2]={3,73};return 3;};
    FeatureQualification q{};q.native_profile_verified=q.police_observation_verified=q.animal_combat_verified=true;
    auto toggle=[](const char*){return false;};
    require(s.capture(port,&host,q,250,true,toggle));
    if(mode>=17){
        port.mission=mode==18;port.driving=mode==19;port.wanted=mode==20;port.changed=mode==21;
        port.shooting=mode==22;port.fail=mode==23;port.stale=mode==24;
        q.power_crime_verified=mode!=25;
        const auto id=mode==26?"1:71":mode==27?"3:71":"3:73";
        require(r.probe(s,port,&host,q,mode==28?3000:550,mode!=29,id,toggle)==(mode==17));
        if(mode==17||mode==23)require(!r.probe(s,port,&host,q,850,true,id,toggle));
        require(port.count==0&&port.incidents==((mode==17||mode==23)?1:0));
        return;
    }
    constexpr auto pair="2:72.3:73";
    require(!r.arm(s,260,false,pair)&&!r.arm(s,260,true,"1:71.3:73")&&!r.arm(s,260,true,"2:72.2:72"));
    require(!r.arm(s,2500,true,pair)&&r.arm(s,270,true,pair));
    port.shooting=true;port.defending=mode==2;
    r.advance(s,port,&host,q,550,true,toggle);require(port.count==0);
    port.defending=mode==1;
    port.ambiguous=mode==3;port.mission=mode==4;port.driving=mode==5;
    port.network=mode==6;port.changed=mode==7;port.busy=mode==8;port.wanted=mode==9;
    port.fail=mode==10;port.stale=mode==11;port.officer_firing=mode==12;
    port.shooting=mode!=13;q.animal_combat_verified=mode!=14;
    r.advance(s,port,&host,q,mode==15?2000:800,mode!=16,toggle);
    const bool submit=mode==0||mode==1||mode==10;
    require(port.count==(submit?1:0));
    r.advance(s,port,&host,q,3000,true,toggle);
    require(!r.active()&&port.count==(submit?1:0));
    if(submit)require(!r.arm(s,3010,true,pair));
}
}
int main(){
    for(int i=0;i<8;++i)crowd_test(i);
    std::cout<<"8 NPC control scenarios passed\n";
    role_test();pool_test();for(int i=0;i<35;++i)conflict_test(i);
    std::cout<<"Pool headroom and 35 conflict / nearby scenarios passed\n";
    for(int mode=0;mode<15;++mode)responder_test(mode);
    std::cout<<"15 police and military group scenarios passed\n";
    for(int mode=0;mode<10;++mode)five_test(mode);
    std::cout<<"10 five-star report scenarios passed\n";
    class_test();for(int mode=0;mode<5;++mode)mark_test(mode);
    std::cout<<"Crime class and 5 independent report scenarios passed\n";
    for(int mode=0;mode<8;++mode)lock_scenario(mode);
    std::cout<<"8 pre-menu heat targeting scenarios passed\n";
    for(int mode=0;mode<15;++mode)transfer_scenario(mode);
    std::cout<<"15 synthetic heat transfer scenarios passed\n";
    for(int mode=0;mode<=29;++mode)scenario(mode);
    std::cout<<"30 synthetic police scenarios passed\n";
}
