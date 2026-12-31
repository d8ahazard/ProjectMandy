// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "bed_observation.hpp"

namespace mandy {
// Script-thread-only experiments. No addresses, user-selected native hashes,
// raw argument cells, script programs, or external code execution.
class LiveGameTest {
    using Value=json::Value;
    using Object=Value::Object;
    std::string action_,stage_="idle";
    std::uint32_t role_{},group_{};
    std::uint64_t queued_{},started_{},duration_{},frames_{},reads_{};
    float level_{};
    bool enable_{};
    static std::string text(const Value& q,const std::string& key){
        auto p=q.get(key);return p?p->text():std::string{};
    }
    static double num(const Value& q,const std::string& key,double fallback){
        auto p=q.get(key);const auto n=p?p->number(1e12):fallback;
        if(!std::isfinite(n))throw std::runtime_error("Nonfinite input");
        return n;
    }
    static bool name(const std::string& s){
        return !s.empty()&&s.size()<=96&&s.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_")==std::string::npos;
    }
    static Slots invoke(NativePort& port,std::string_view n,std::initializer_list<std::uint64_t> a){
        auto v=port.checked_call(n,a);
        if(v.state!=NativeCallState::Returned)throw std::runtime_error("Native unavailable: "+std::string(n));
        return v.values;
    }
    static std::uint32_t role(NativePort& port){
        auto i=invoke(port,"GET_PLAYER_INDEX",{})[0];
        return static_cast<std::uint32_t>(invoke(port,"VI_GET_PLAYER_CHARACTER_HASH",{i})[0]);
    }
    static double scalar(std::uint64_t bits){
        auto v=float_value(bits);if(!std::isfinite(v))throw std::runtime_error("Invalid native reading");return double(v);
    }
    Object report()const{
        return {{"stage",stage_},{"action",action_},{"frames",double(frames_)},{"pressed_frames",double(reads_)},
                {"source",std::to_string(role_)},{"duration_ms",double(duration_)}};
    }
public:
    // Script-thread dispatch. The private profile supplies a compact signature
    // from the installed title database. Callers supply typed values only.
    Value bound_call(NativePort& port,const Value& q,const Value& profile){
        if(busy())throw std::runtime_error("Live test busy");
        auto key=text(q,"name");
        auto table=profile.get("calls");
        auto signature=table?text(*table,key):std::string{};
        auto args=q.get("args");
        auto list=args?std::get_if<Value::Array>(&args->data):nullptr;
        if(!name(key)||signature.empty()||!list||signature.size()!=list->size()+1||
           signature.find_first_not_of("biufvex")!=std::string::npos||
           key.starts_with("NETWORK_")||key.starts_with("_NETWORK_"))
            throw std::runtime_error("Unknown or mismatched game signature");
        std::array<std::uint64_t,12> cells{};size_t count=0;
        auto push=[&](std::uint64_t n){
            if(count>=cells.size())throw std::runtime_error("Too many argument cells");
            cells[count++]=n;
        };
        auto real=[](const Value& v){
            auto x=v.number(1e30);
            if(!std::isfinite(x)||std::abs(x)>1e8)throw std::runtime_error("Expected finite game number");
            return static_cast<float>(x);
        };
        for(size_t i=0;i<list->size();++i){
            const auto& arg=(*list)[i];
            switch(signature[i+1]){
            case 'e':{
                auto label=arg.text();
                if(label!="player"&&label!="partner"&&label!="vehicle")throw std::runtime_error("Unknown actor reference");
                auto ped=BedObservation(port).live_actor(label=="partner");
                if(label=="vehicle"){
                    auto vehicle=invoke(port,"GET_VEHICLE_PED_IS_USING",{ped.lo,ped.hi});
                    if(!vehicle[0]||!(invoke(port,"IS_ENTITY_A_VEHICLE",{vehicle[0],vehicle[1]})[0]&255))
                        throw std::runtime_error("No current vehicle");
                    push(vehicle[0]);push(vehicle[1]);
                }else{push(ped.lo);push(ped.hi);}
                break;
            }
            case 'b':
                if(!std::holds_alternative<bool>(arg.data))throw std::runtime_error("Expected boolean");
                push(arg.boolean());break;
            case 'i':case 'u':{
                const bool sign=signature[i+1]=='i';auto n=arg.number(1e30);
                if(!std::isfinite(n)||std::floor(n)!=n||n<(sign?-2147483648.:0.)||n>(sign?2147483647.:4294967295.))
                    throw std::runtime_error("Expected 32-bit integer");
                push(static_cast<std::uint32_t>(static_cast<std::int64_t>(n)));break;
            }
            case 'f':push(fslot(real(arg)));break;
            case 'v':{
                auto xyz=std::get_if<Value::Array>(&arg.data);
                if(!xyz||xyz->size()!=3)throw std::runtime_error("Expected three coordinates");
                Vec3 p{real((*xyz)[0]),real((*xyz)[1]),real((*xyz)[2])};
                push(xy_slot(p));push(fslot(p.z));break;
            }
            default:throw std::runtime_error("Unsupported parameter");
            }
        }
        Slots result{};
        switch(count){
        case 0:result=invoke(port,key,{});break;
        case 1:result=invoke(port,key,{cells[0]});break;
        case 2:result=invoke(port,key,{cells[0],cells[1]});break;
        case 3:result=invoke(port,key,{cells[0],cells[1],cells[2]});break;
        case 4:result=invoke(port,key,{cells[0],cells[1],cells[2],cells[3]});break;
        case 5:result=invoke(port,key,{cells[0],cells[1],cells[2],cells[3],cells[4]});break;
        case 6:result=invoke(port,key,{cells[0],cells[1],cells[2],cells[3],cells[4],cells[5]});break;
        case 7:result=invoke(port,key,{cells[0],cells[1],cells[2],cells[3],cells[4],cells[5],cells[6]});break;
        case 8:result=invoke(port,key,{cells[0],cells[1],cells[2],cells[3],cells[4],cells[5],cells[6],cells[7]});break;
        case 9:result=invoke(port,key,{cells[0],cells[1],cells[2],cells[3],cells[4],cells[5],cells[6],cells[7],cells[8]});break;
        case 10:result=invoke(port,key,{cells[0],cells[1],cells[2],cells[3],cells[4],cells[5],cells[6],cells[7],cells[8],cells[9]});break;
        case 11:result=invoke(port,key,{cells[0],cells[1],cells[2],cells[3],cells[4],cells[5],cells[6],cells[7],cells[8],cells[9],cells[10]});break;
        case 12:result=invoke(port,key,{cells[0],cells[1],cells[2],cells[3],cells[4],cells[5],cells[6],cells[7],cells[8],cells[9],cells[10],cells[11]});break;
        default:throw std::runtime_error("Unsupported arity");
        }
        Value value;
        switch(signature.front()){
        case 'b':value=bool(result[0]&255);break;
        case 'i':value=double(static_cast<std::int32_t>(result[0]));break;
        case 'u':value=double(static_cast<std::uint32_t>(result[0]));break;
        case 'f':value=scalar(result[0]);break;
        case 'v':value=Value::Array{scalar(result[0]),scalar(result[0]>>32),scalar(result[1])};break;
        case 'e':value=Object{{"present",bool(result[0]||result[1])}};break;
        }
        return Object{{"name",key},{"returned",true},{"value",value}};
    }
    bool story()const{return stage_=="story queued";}
    bool busy()const{return story()||stage_=="queued"||stage_=="pressed";}
    template<class F> void dispatch(NativePort& port,std::uint64_t now,bool ready,F submit){
        if(!story()||now<queued_||now-queued_<300)return;
        if(now-queued_>2600){stage_="expired";return;}
        if(!ready)return;
        stage_="story refused";
        try{
            if(role(port)!=role_||(invoke(port,"IS_PLAYER_SWITCH_IN_PROGRESS",{})[0]&255))return;
            const auto other=role_==0xd058819fu?0x072b3ff4u:0xd058819fu;
            if(submit(other,action_=="standard"))stage_="story submitted";
        }catch(...){stage_="story outcome unknown";}
    }
    void stop(NativePort& port,const char* why){
        if(stage_=="pressed")port.checked_call("SET_CONTROL_VALUE_NEXT_FRAME",{group_,static_cast<std::uint32_t>(engine_hash(action_)),fslot(0.f)});
        stage_=why;
    }
    void tick(NativePort& port,std::uint64_t now,bool free){
        if(!busy()||story())return;
        try{
            // The caller can supply the frame start just before command receipt.
            if(now<queued_)return;
            if(now-queued_>4000){stop(port,"expired");return;}
            if(!free){
                if(stage_=="pressed")stop(port,"interrupted");
                return;
            }
            if(role(port)!=role_){stop(port,"actor changed");return;}
            if(stage_=="queued"){started_=now;stage_="pressed";}
            const auto key=static_cast<std::uint32_t>(engine_hash(action_));
            if(enable_)invoke(port,"ENABLE_CONTROL_ACTION",{group_,key,1});
            if(invoke(port,"IS_CONTROL_PRESSED",{group_,key})[0]&255)++reads_;
            if(now-started_>=duration_){stop(port,"released");return;}
            if(!(invoke(port,"SET_CONTROL_VALUE_NEXT_FRAME",{group_,key,fslot(level_)})[0]&255)){
                stop(port,"input rejected");return;
            }
            ++frames_;
        }catch(...){stop(port,"input unavailable");}
    }
    Value command(NativePort& port,const Value& q,const Value& profile,std::uint64_t now){
        const auto op=text(q,"op");
        if(op=="status")return report();
        if(op=="native")return bound_call(port,q,profile);
        if(op=="stop"){stop(port,"cancelled");return report();}
        if(op=="switch_script"){
            if(busy()||stage_=="story queued")throw std::runtime_error("Live test busy");
            const auto actor=role(port);
            if(actor!=0xd058819fu&&actor!=0x072b3ff4u)throw std::runtime_error("Unknown player");
            if(text(q,"from")!=std::to_string(actor))throw std::runtime_error("Player changed");
            if(text(q,"method")!="standard"&&text(q,"method")!="alternate")throw std::runtime_error("Unknown switch test");
            role_=actor;action_=text(q,"method");stage_="story queued";queued_=now;
            started_=duration_=frames_=reads_=0;
            return report();
        }
        if(op=="reset_gait"){
            if(busy())throw std::runtime_error("Wait for input release");
            const auto index=invoke(port,"GET_PLAYER_INDEX",{})[0];
            invoke(port,"RESET_PLAYER_INPUT_GAIT",{index});
            return Object{{"submitted",true}};
        }
        if(op=="read"){
            const auto key=text(q,"name"),actor=text(q,"actor");
            auto table=profile.get("reads");
            const auto type=table?text(*table,key):std::string{};
            if(!name(key)||!(key.starts_with("GET_")||key.starts_with("IS_")||key.starts_with("HAS_"))||
               (type!="float"&&type!="int"&&type!="uint"&&type!="bool"))throw std::runtime_error("Unregistered actor read");
            if(actor!="player"&&actor!="partner")throw std::runtime_error("Unknown actor");
            const auto ped=BedObservation(port).live_actor(actor=="partner");
            const auto bits=invoke(port,key,{ped.lo,ped.hi})[0];
            Value result;
            if(type=="float")result=scalar(bits);
            else if(type=="bool")result=bool(bits&255);
            else if(type=="int")result=double(static_cast<std::int32_t>(bits));
            else result=std::to_string(bits);
            return Object{{"name",key},{"actor",actor},{"value",result}};
        }
        const auto action=text(q,"action");
        const auto group=num(q,"group",0);
        if(!name(action)||!action.starts_with("INPUT_")||!profile.get("actions")||
           !profile.get("actions")->get(action)||group<0||group>2||std::floor(group)!=group)throw std::runtime_error("Unregistered control or group");
        const auto g=static_cast<std::uint32_t>(group),key=static_cast<std::uint32_t>(engine_hash(action));
        if(op=="input")return Object{{"action",action},{"pressed",bool(invoke(port,"IS_CONTROL_PRESSED",{g,key})[0]&255)},
            {"value",scalar(invoke(port,"GET_CONTROL_NORMAL",{g,key})[0])},{"unbound",scalar(invoke(port,"GET_CONTROL_UNBOUND_NORMAL",{g,key})[0])}};
        if(op!="pulse"||busy())throw std::runtime_error("Unknown operation or input still in progress");
        const auto ms=num(q,"ms",130),value=num(q,"level",1);
        if(ms<16||ms>1200||std::floor(ms)!=ms||value< -1||value>1)throw std::runtime_error("Invalid pulse bounds");
        const auto id=role(port);
        if(id!=0xd058819fu&&id!=0x072b3ff4u)throw std::runtime_error("Not a story player");
        action_=action;group_=g;role_=id;stage_="queued";queued_=now;duration_=static_cast<std::uint64_t>(ms);
        started_=frames_=reads_=0;level_=static_cast<float>(value);enable_=q.get("enable")&&q.get("enable")->boolean();
        return report();
    }
};
}
