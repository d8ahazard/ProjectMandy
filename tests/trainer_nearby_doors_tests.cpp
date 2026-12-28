#include "../src/trainer/nearby_doors.hpp"
#include <iostream>
#include <stdexcept>
#include <vector>
using namespace mandy;
unsigned checks{};void check(bool value,const char* message){++checks;if(!value)throw std::runtime_error(message);}
struct Port:NativePort {
    Entity actor{1,2},object{3,4};unsigned calls{},writes{},handles{},destroyed{},candidates{1};
    bool prop{true},network{},object_kind{true},throw_write{},swap{};float distance{2},ratio{};
    bool available(std::string_view)const override{return true;}
    bool available_hash(std::uint64_t)const override{return true;}
    Slots call(std::string_view name,std::initializer_list<std::uint64_t> values)override{
        ++calls;std::vector<std::uint64_t>a(values);Slots out{};
        auto entity=[&](Entity e){std::memcpy(out.data(),&e,sizeof(e));};
        if(name=="PLAYER_PED_ID")entity(actor);
        else if(name=="DOES_ENTITY_EXIST")out[0]=1;
        else if(name=="GET_ENTITY_COORDS"){Vec3 v{a[0]==actor.lo?0:distance,0,0};std::memcpy(out.data(),&v,sizeof(v));}
        else if(name=="IS_ENTITY_AN_OBJECT")out[0]=object_kind;
        else if(name=="NETWORK_GET_ENTITY_IS_NETWORKED")out[0]=network;
        else if(name=="CREATE_ITEMSET")out[0]=50;
        else if(name=="IS_ITEMSET_VALID")out[0]=1;
        else if(name=="GET_ITEMSET_SIZE")out[0]=candidates;
        else if(name=="GET_INDEXED_ITEM_IN_ITEMSET")out[0]=a[0]+1;
        else if(name=="_GET_ENTITY_FROM_ITEM")entity(object);
        else if(name=="DESTROY_ITEMSET"){check(a==std::vector<std::uint64_t>{50},"release exact owned set");++destroyed;}
        else if(name=="_GET_ENTITIES_NEAR_POINT")check(a==std::vector<std::uint64_t>{0,0,fslot(6),50,3},"packed vector3, radius, itemset and object kind use five cells");
        return out;
    }
    Slots call_hash(std::uint64_t hash,std::span<const std::uint64_t> a)override{
        ++calls;Slots out{};
        if(hash==0xB462B7D1CCF5FD3Eull)out[0]=prop;
        else if(hash==0x00D31BCE46639701ull){++handles;check(prop&&object_kind,"door handle requires both object and door predicates");out[0]=75;if(swap)++actor.hi;}
        else if(hash==0x568293CB26F4DBBCull)out[0]=fslot(ratio);
        else if(hash==0x1DE879FD25AF2169ull){check(a.size()==2&&a[0]==75&&a[1]==0,"unlock exact two cells");++writes;if(throw_write)throw std::runtime_error("uncertain");}
        else if(hash==0xD86113579EC79365ull){check(a.size()==4&&a[0]==75&&a[1]==fslot(1)&&a[2]==0&&a[3]==1,"open exact four cells");++writes;ratio=1;}
        return out;
    }
};
int main(){try{
    Port p;NearbyDoorProfile q{99,true};NearbyDoors doors(p,[&]{return q;});
    doors.advance(0,true);check(p.calls==0,"disabled service has no native overhead");
    check(doors.enable(true),"qualified service enables");doors.advance(0,true);
    check(p.writes==2&&p.destroyed==1,"one scan opens once and releases its itemset");
    const auto calls=p.calls;doors.advance(100,true);check(p.calls==calls,"scan cooldown has no native overhead");
    doors.advance(1000,true);check(p.writes==2,"observed open door is not written again");
    doors.enable(false);const auto stopped=p.calls;doors.advance(2000,true);check(p.calls==stopped,"disable stops scans");
    for(int mode=0;mode<4;++mode){Port bad;bad.prop=mode!=0;bad.object_kind=mode!=1;bad.network=mode==2;bad.distance=mode==3?20.f:2.f;NearbyDoors d(bad,[&]{return q;});d.enable(true);d.advance(0,true);check(!bad.writes&&!bad.handles,"non-door, non-object, network or distant candidates cannot reach a door handle");}
    Port many;many.candidates=400;many.prop=false;NearbyDoors bounded(many,[&]{return q;});bounded.enable(true);bounded.advance(0,true);check(many.destroyed==0&&many.calls<80,"large scans yield after eight candidates");bounded.advance(50,false);check(many.destroyed==1,"menu/focus suspension releases partial scan");
    Port fault;fault.throw_write=true;NearbyDoors uncertain(fault,[&]{return q;});uncertain.enable(true);uncertain.advance(0,true);uncertain.advance(1000,true);check(!uncertain.enabled()&&fault.writes==1&&fault.destroyed==1,"uncertain mutation stops without retry and frees scan");
    Port changed;changed.swap=true;NearbyDoors handoff(changed,[&]{return q;});handoff.enable(true);handoff.advance(0,true);check(changed.writes==0,"actor handoff before mutation is refused");
    q.verified=false;check(!handoff.enable(true),"missing current-process proof blocks enable");
    std::cout<<checks<<" nearby-door checks passed\n";return 0;
}catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}}
