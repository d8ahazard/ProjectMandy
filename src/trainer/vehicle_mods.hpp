// Project Mandy - original vehicle customisation: mod shop, kit presets and
// nitrous. Behaviour follows Kerosene (MIT, (c) 2026 ACDevkit and the
// Kerosene contributors); see NOTICE.txt. No game data tables are shipped:
// slots, parts and presets are read from the running game.
#pragma once
#include "host_abi.hpp"
#include <algorithm>
#include <cstdio>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace mandy {
inline constexpr std::uint32_t vmods_joaat(std::string_view s){std::uint32_t h=0;for(char ch:s){auto c=static_cast<unsigned char>(ch);if(c>='A'&&c<='Z')c=static_cast<unsigned char>(c+32);h+=c;h+=h<<10;h^=h>>6;}h+=h<<3;h^=h>>11;h+=h<<15;return h;}
static_assert(vmods_joaat("boost")==0xCF237743u);
struct VehicleModsQualification {bool parts{},presets{},nitrous{};};
// Host capability bits (ProjectMandyHost.dll pm_vehicle_mods_capability).
inline constexpr std::uint32_t kVmodsRead=1,kVmodsLists=2,kVmodsCatalog=4,kVmodsAdd=8,kVmodsNitrous=16;
struct VehicleModsHost {
    std::function<std::uint32_t()> capability;
    std::function<int(Entity,std::vector<std::uint32_t>&)> slots;
    std::function<int(Entity,std::uint32_t,std::vector<std::uint32_t>&)> slot_parts;
    std::function<int(Entity,std::uint32_t,std::uint32_t&)> slot_item;
    std::function<int(Entity,std::uint32_t&)> kit;
    std::function<int(Entity,std::uint32_t)> add;
    std::function<int(Entity,float&,float&)> nitrous;
};
enum class VehicleModsKind {Page,Action,Toggle,Number,Info};
struct VehicleModsRow {std::string id,label;VehicleModsKind kind{VehicleModsKind::Action};bool experimental{};};
struct VehicleModsPage {std::string id,title;std::vector<VehicleModsRow> rows;};
struct VehicleModsReply {bool ok{};std::string message;};

class VehicleMods {
public:
    static constexpr const char* kGet="_0x5F92584040AFFA8B";static constexpr const char* kFit="_0xF8D9720AB9633C40";static constexpr const char* kRemove="_0xBAF45734DD937C4E";
    static constexpr const char* kPossible="_0xC16C62D9131B10A7";static constexpr const char* kApply="_0x6641A3E95C5A9BCF";
    static constexpr const char* kHasNitrous="_0xCAC43A3DF62352DD";static constexpr const char* kNitrousLevel="SET_NEXT_DESIRED_MOVE_STATE";
    static constexpr std::uint32_t kBoost=vmods_joaat("boost"),kNitrousBasic=0x587B20F4u;
    explicit VehicleMods(NativePort& port):port_(port){}
    void configure(VehicleModsHost host,std::function<bool(std::uint64_t,void*,std::size_t)> read){host_=std::move(host);read_=std::move(read);}
    void qualify(VehicleModsQualification q){q_=q;}
    const std::string& message()const{return message_;}
    std::string blocked(const std::string& id)const{
        if(id=="vehicle.mods.refresh")return {};
        if(id.starts_with("vehicle.mods.saved")||id.starts_with("vehicle.mods.paint"))return "Not ready in this preview: needs live verification of the paint and saved-vehicle restore paths";
        if(id.starts_with("vehicle.mods.preset."))return q_.presets?std::string{}:"Current process vehicle preset natives are not qualified";
        if(id=="vehicle.mods.nitrous.refill"){if(!q_.nitrous)return "Current process nitrous natives are not qualified";if(!(caps_&kVmodsNitrous))return "Nitrous level readback did not pass byte verification (ProjectMandyHost)";return {};}
        if(!q_.parts)return "Current process vehicle part natives are not qualified";
        if(id.starts_with("vehicle.mods.add.")&&(caps_&(kVmodsRead|kVmodsAdd))!=(kVmodsRead|kVmodsAdd))return "The game's add-part routine did not pass byte verification (ProjectMandyHost)";
        if(pending_)return "Waiting for the previous part to show in its slot";
        return {};
    }
    std::optional<std::string> suffix(const std::string& id)const{
        if(id.starts_with("vehicle.mods.slot.")){const auto slot=parse(id.substr(18));const auto at=items_.find(slot);if(at==items_.end()||!at->second)return std::string("unknown");return *at->second?part_label(*at->second):std::string("empty");}
        if(id.starts_with("vehicle.mods.fit.")){const auto slot=parse(id.substr(17,8)),item=parse(id.substr(26));const auto at=items_.find(slot);return at!=items_.end()&&at->second==item?std::string("fitted"):std::string{};}
        return std::nullopt;
    }
    std::vector<VehicleModsPage> pages()const{
        using K=VehicleModsKind;std::vector<VehicleModsPage> out;
        VehicleModsPage root{"vehicle.mods","Customize vehicle",{}};
        root.rows.push_back({"vehicle.mods.car",car_?"Vehicle "+hex(static_cast<std::uint32_t>(model_))+(kit_?" · kit "+hex(kit_):std::string{}):"Enter a vehicle, then reopen this page",K::Info});
        root.rows.push_back({"vehicle.mods.shop","Mod shop",K::Page});root.rows.push_back({"vehicle.mods.wheels","Wheels & tires",K::Page});
        root.rows.push_back({"vehicle.mods.nitrous","Nitrous",K::Page});root.rows.push_back({"vehicle.mods.presets","Versions (police, taxi...)",K::Page});
        root.rows.push_back({"vehicle.mods.paint","Custom paint",K::Action,true});root.rows.push_back({"vehicle.mods.saved","Saved vehicles",K::Action,true});
        root.rows.push_back({"vehicle.mods.refresh","Read the vehicle again"});out.push_back(std::move(root));
        VehicleModsPage shop{"vehicle.mods.shop","Mod shop",{}};
        for(const auto slot:slots_)shop.rows.push_back({"vehicle.mods.slot."+hex(slot),slot_name(slot),K::Page});
        if(slots_.empty())shop.rows.push_back({"vehicle.mods.shop.empty",(caps_&kVmodsLists)?"No slots read: enter a vehicle":"Slot list unavailable: the game's part list functions did not pass byte verification",K::Info});
        out.push_back(std::move(shop));
        VehicleModsPage wheels{"vehicle.mods.wheels","Wheels & tires",{}};
        for(const auto slot:slots_)if(slot==vmods_joaat("wheels")||slot==vmods_joaat("tyre_presets")||slot==vmods_joaat("tyres_sidewall_sticker"))wheels.rows.push_back({"vehicle.mods.slot."+hex(slot),slot_name(slot),K::Page});
        wheels.rows.push_back({"vehicle.controls.tyres.fix","Repair tires",K::Action,true});out.push_back(std::move(wheels));
        for(const auto slot:slots_){
            VehicleModsPage page{"vehicle.mods.slot."+hex(slot),slot_name(slot),{}};
            page.rows.push_back({"vehicle.mods.remove."+hex(slot),"Remove part",K::Action,true});
            const auto parts=parts_.find(slot);
            if(parts==parts_.end())page.rows.push_back({"vehicle.mods.slotinfo."+hex(slot),"Open again to read this slot's parts",K::Info});
            else{for(std::size_t i=0;i<parts->second.size()&&i<400;++i)page.rows.push_back({"vehicle.mods.fit."+hex(slot)+"."+hex(parts->second[i]),part_label(parts->second[i]),K::Action,true});
                if(parts->second.empty())page.rows.push_back({"vehicle.mods.slotinfo."+hex(slot),"The game lists no parts for this slot on this vehicle",K::Info});}
            out.push_back(std::move(page));
        }
        VehicleModsPage nitro{"vehicle.mods.nitrous","Nitrous",{}};
        nitro.rows.push_back({"vehicle.mods.fit."+hex(kBoost)+"."+hex(kNitrousBasic),"Fit nitrous",K::Action,true});
        nitro.rows.push_back({"vehicle.mods.remove."+hex(kBoost),"Remove nitrous",K::Action,true});
        nitro.rows.push_back({"vehicle.mods.nitrous.refill","Refill nitrous",K::Action,true});
        nitro.rows.push_back({"vehicle.mods.nitrous.unlimited","Unlimited nitrous: not ready in this preview",K::Info});out.push_back(std::move(nitro));
        VehicleModsPage versions{"vehicle.mods.presets","Versions",{}};
        for(std::size_t i=0;i<presets_.size();++i)versions.rows.push_back({"vehicle.mods.preset."+hex(presets_[i]),"Version "+std::to_string(i+1)+" ("+hex(presets_[i])+")",K::Action,true});
        versions.rows.push_back({"vehicle.mods.presets.note","Only the current kit's versions can be read from the game",K::Info});out.push_back(std::move(versions));
        return out;
    }
    VehicleModsReply open(const std::string& page){
        refresh_caps();
        if(!q_.parts&&!q_.presets&&!q_.nitrous)return {true,"Vehicle customisation natives are not qualified for this game build"};
        try{
            if(page=="vehicle.mods"||page=="vehicle.mods.shop"||page=="vehicle.mods.wheels"||page=="vehicle.mods.presets"||page=="vehicle.mods.nitrous")return read_car();
            if(page.starts_with("vehicle.mods.slot.")){const auto slot=parse(page.substr(18));const auto car=current();if(!car)return {false,"Enter a vehicle first"};
                std::vector<std::uint32_t> parts;if((caps_&kVmodsLists)&&host_.slot_parts&&host_.slot_parts(car,slot,parts)==0){if(parts.size()>1024)parts.resize(1024);parts_[slot]=parts;}
                items_[slot]=read_slot(car,slot);return {true,"Read "+std::to_string(parts.size())+" parts from the game"};}
        }catch(...){return {false,"Vehicle read failed"};}
        return {true,{}};
    }
    VehicleModsReply activate(const std::string& id,std::uint64_t now){
        refresh_caps();
        try{
            if(id=="vehicle.mods.refresh")return read_car();
            if(const auto why=blocked(id);!why.empty())return {false,why};
            const auto car=current();if(!car)return {false,"Enter a vehicle first"};
            if(id.starts_with("vehicle.mods.fit.")||id.starts_with("vehicle.mods.add."))return fit(car,parse(id.substr(17,8)),parse(id.substr(26)),id.starts_with("vehicle.mods.add."),now);
            if(id.starts_with("vehicle.mods.remove."))return fit(car,parse(id.substr(20)),0,false,now);
            if(id.starts_with("vehicle.mods.preset.")){const auto preset=parse(id.substr(20));if(std::find(presets_.begin(),presets_.end(),preset)==presets_.end())return {false,"This version is not offered for the vehicle's current kit"};
                port_.call(kApply,{car.lo,car.hi,preset});return {true,"Version requested; reopen the mod shop to read its parts (live effect unverified)"};}
            if(id=="vehicle.mods.nitrous.refill"){
                if(!(port_.call(kHasNitrous,{car.lo,car.hi})[0]&0xff))return {false,"This vehicle has no nitrous: fit it first"};
                float level{},capacity{};if(!host_.nitrous||host_.nitrous(car,level,capacity)!=0||!(capacity>0))return {false,"Nitrous level could not be read; nothing written"};
                if(level>=capacity*.99f)return {true,"Nitrous is already full"};
                port_.call(kNitrousLevel,{car.lo,car.hi,fslot(1.f)});
                if(host_.nitrous(car,level,capacity)!=0)return {false,"Nitrous refill requested; readback failed"};
                return {level>=capacity*.99f,level>=capacity*.99f?"Nitrous refilled and read back":"The game did not take the refill"};}
        }catch(...){return {false,"Vehicle part request failed; not retried"};}
        return {false,"Unknown vehicle customisation action"};
    }
    // Returns true when a pending fit was resolved (pages should be rebuilt).
    bool advance(std::uint64_t now){
        if(!pending_||now<pending_->at)return false;
        try{
            auto p=*pending_;
            if(!(port_.call("DOES_ENTITY_EXIST",{p.car.lo,p.car.hi})[0]&0xff)){pending_.reset();message_="The vehicle is gone; part check stopped";return true;}
            const auto got=read_slot(p.car,p.slot);const bool took=p.item?got==p.item:(!got||*got==0);
            if(!took&&p.item&&!p.added&&(caps_&kVmodsAdd)&&host_.add){const int code=host_.add(p.car,p.item);pending_->added=true;pending_->at=now+400;if(code==3){message_="The game's add-part routine faulted and is off for this session";pending_.reset();}return false;}
            items_[p.slot]=got;pending_.reset();
            message_=took?(p.item?"Fitted "+part_label(p.item)+" in "+slot_name(p.slot):"Removed the part from "+slot_name(p.slot)):"The game did not take "+part_label(p.item)+" on this vehicle";
        }catch(...){pending_.reset();message_="Part check failed; not retried";}
        return true;
    }
private:
    struct Pending {Entity car;std::uint32_t slot{},item{};std::uint64_t at{};bool added{};};
    NativePort& port_;VehicleModsHost host_;std::function<bool(std::uint64_t,void*,std::size_t)> read_;VehicleModsQualification q_{};std::uint32_t caps_{};
    Entity car_{};std::uint64_t model_{};std::uint32_t kit_{};std::vector<std::uint32_t> slots_,presets_;std::map<std::uint32_t,std::optional<std::uint32_t>> items_;std::map<std::uint32_t,std::vector<std::uint32_t>> parts_;
    std::optional<Pending> pending_;std::string message_;
    static std::string hex(std::uint32_t v){char s[9];std::snprintf(s,sizeof(s),"%08X",v);return s;}
    static std::uint32_t parse(std::string_view text){std::uint32_t v=0;for(char c:text.substr(0,8)){v<<=4;if(c>='0'&&c<='9')v|=static_cast<std::uint32_t>(c-'0');else if(c>='A'&&c<='F')v|=static_cast<std::uint32_t>(c-'A'+10);else return 0;}return v;}
    static std::string slot_name(std::uint32_t slot){
        static const std::pair<const char*,const char*> named[]={{"boost","Nitrous"},{"weight","Weight"},{"drive","Drivetrain"},{"probuild_presets","Pro builds"},{"wheels","Rims"},{"tyre_presets","Tires"},{"livery","Livery"},{"livery_layer_2","Livery layer 2"},{"tyres_sidewall_sticker","Tire sidewall"}};
        for(const auto& [key,label]:named)if(vmods_joaat(key)==slot)return label;
        if(slot==0xFDB508CBu)return "Primary paint";if(slot==0x96853611u)return "Secondary paint";if(slot==0x5A3D8325u)return "Third paint";
        return "Slot "+hex(slot);
    }
    static std::string part_label(std::uint32_t item){return item==kNitrousBasic?"Nitrous (basic)":"Part "+hex(item);}
    void refresh_caps(){caps_=host_.capability?host_.capability():0;}
    Entity current(){
        if(!port_.available("PLAYER_PED_ID")||!port_.available("GET_VEHICLE_PED_IS_USING"))return {};
        const auto ped=slot_value<Entity>(port_.call("PLAYER_PED_ID",{}));if(!ped)return {};
        const auto car=slot_value<Entity>(port_.call("GET_VEHICLE_PED_IS_USING",{ped.lo,ped.hi,0}));
        return car&&(port_.call("DOES_ENTITY_EXIST",{car.lo,car.hi})[0]&0xff)?car:Entity{};
    }
    std::optional<std::uint32_t> read_slot(Entity car,std::uint32_t slot){
        if((caps_&kVmodsRead)&&host_.slot_item){std::uint32_t item{};if(host_.slot_item(car,slot,item)==0)return item;}
        if(!q_.parts||!port_.available(kGet))return std::nullopt;
        const auto r=static_cast<std::uint32_t>(port_.call(kGet,{car.lo,car.hi,slot})[0]);return r==slot?std::nullopt:std::optional<std::uint32_t>{r};
    }
    std::vector<std::uint32_t> managed(const char* native,Entity car){
        if(!port_.available(native)||!read_)return {};
        alignas(16) std::uint64_t buffer[8]{};port_.call(native,{car.lo,car.hi,reinterpret_cast<std::uintptr_t>(buffer)});
        std::uint64_t count{};if(!buffer[0]||!read_(buffer[0]+0x10,&count,8)||!count||count>1024)return {};
        std::vector<std::uint32_t> values(static_cast<std::size_t>(count));if(!read_(buffer[0]+0x28,values.data(),values.size()*4))return {};
        std::erase(values,0u);return values;
    }
    VehicleModsReply read_car(){
        const auto car=current();if(!car){car_={};slots_.clear();presets_.clear();items_.clear();parts_.clear();return {false,"Enter a vehicle first"};}
        if(car.lo!=car_.lo||car.hi!=car_.hi){parts_.clear();items_.clear();}
        car_=car;model_=port_.call("GET_ENTITY_MODEL",{car.lo,car.hi})[0];kit_=0;slots_.clear();
        if((caps_&kVmodsRead)&&host_.kit)host_.kit(car,kit_);
        if((caps_&kVmodsLists)&&host_.slots&&host_.slots(car,slots_)!=0)slots_.clear();
        if(slots_.size()>512)slots_.resize(512);
        if(slots_.empty()&&q_.parts)for(const auto* name:{"boost","wheels","tyre_presets","livery"})if(read_slot(car,vmods_joaat(name)))slots_.push_back(vmods_joaat(name));
        for(const auto slot:slots_)items_[slot]=read_slot(car,slot);
        presets_=q_.presets?managed(kPossible,car):std::vector<std::uint32_t>{};
        return {true,"Read "+std::to_string(slots_.size())+" slots and "+std::to_string(presets_.size())+" versions from the game"};
    }
    VehicleModsReply fit(Entity car,std::uint32_t slot,std::uint32_t item,bool any,std::uint64_t now){
        if(!slot)return {false,"Invalid slot"};
        const auto cur=read_slot(car,slot);
        if(cur&&*cur==item)return {true,item?"Already fitted":"The slot is already empty"};
        if(cur&&*cur)port_.call(kRemove,{car.lo,car.hi,*cur});
        bool added=false;
        if(item){if(any&&(caps_&kVmodsAdd)&&host_.add){const int code=host_.add(car,item);added=code==0||code==5;}if(!added)port_.call(kFit,{car.lo,car.hi,item});}
        pending_=Pending{car,slot,item,now+400,added||!item};
        return {true,item?"Part requested; checking its slot":"Removal requested; checking its slot"};
    }
};
}
