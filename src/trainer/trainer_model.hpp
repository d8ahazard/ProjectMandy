// Project Mandy - original menu, feature gates and typed native actions.
#pragma once
#include "host_abi.hpp"
#include "wardrobe_model.hpp"
#include "navigation.hpp"
#include "catalogue_features.hpp"
#include "owned_armor.hpp"
#include "armor_profile.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <map>
#include <sstream>
#include <string>
#include <vector>

namespace mandy {
enum class Kind { Page, Action, Toggle, Number, Info };
struct Row {
    std::string id, label;
    Kind kind{Kind::Action};
    std::vector<std::string> natives;
    bool experimental{};
    std::string unavailable;
    double minimum{}, maximum{}, step{1};
};
struct ActionResult { bool ok{}; std::string message; };
struct ModelCheck { std::uint64_t key{},valid{},ped{},loaded{}; };
class Trainer {
public:
    using Research = std::function<ActionResult(const std::string&, int)>;
    using Appearance = std::function<ActionResult(int)>;
    using AppearanceExperiment = std::function<ActionResult(const std::string&)>;
    explicit Trainer(NativePort& port, Research research={}, Appearance appearance={}, AppearanceExperiment experiment={}, WardrobeModel::Backend wardrobe_backend={})
        : port_(port), research_(std::move(research)), appearance_(std::move(appearance)), experiment_(std::move(experiment)), wardrobe_(std::move(wardrobe_backend)), travel_(port), features_(port), owned_armor_(port) {
        pages_ = {
            {"root", {{"character","Character / Mandy",Kind::Page},{"player","Player",Kind::Page},
                {"wanted","Wanted level",Kind::Page},{"weapons","Weapons / ammo",Kind::Page},
                {"teleport","Teleport / position",Kind::Page},{"vehicle","Vehicle",Kind::Page},
                {"world","World / time",Kind::Page},{"progress","Progress / statistics",Kind::Page},
                {"saves","Saves / editor",Kind::Page},{"wardrobe","Wardrobe / clothing",Kind::Page},{"diagnostics","Diagnostics / settings",Kind::Page},
                {"about","About Project Mandy",Kind::Page}}},
            {"character", {{"mandy.preview","Preview full Mandy outfit (experimental)",Kind::Action,{},true},
                {"mandy.bodyon","Native body detail ON (candidate)",Kind::Action,{},true},
                {"mandy.bodyoff","Native body detail OFF (candidate)",Kind::Action,{},true},
                {"mandy.bodystatus","Read native body-detail state / status"},
                {"mandy.bodycancel","Stop body-detail operation / drain resources"},
                {"mandy.identity","Separate identity leaves unavailable (owner budget)",Kind::Action,{},true},
                {"mandy.identitystatus","Read selective identity status"},
                {"mandy.identitycancel","Stop selective identity / drain resources"},
                {"mandy.previewstatus","Read full-outfit experiment status"},
                {"mandy.previewcancel","Stop full-outfit preparation / release lease"},
                {"mandy.autoreapply","Keep Mandy outfit after player reload (clothes change)",Kind::Toggle,{},true},
                {"mandy.watchreset","Reapply after scene / outfit reset",Kind::Action,{},true},
                {"mandy.mode","Lookup lab (0 off / 1 observe / 2 alias)",Kind::Number,{},false,{},0,2,1},
                {"mandy.apply","Apply lookup experiment (NOT appearance)"},
                {"mandy.probe","Read current persona / outfit / model",Kind::Action,{"GET_PLAYER_INDEX","VI_GET_PLAYER_CHARACTER_HASH","_GET_PERSCHAR_OUTFIT","PLAYER_PED_ID","GET_ENTITY_MODEL"}},
                {"mandy.modelprobe","Probe model validity / direct-ped / loaded",Kind::Action,{"IS_MODEL_VALID","IS_MODEL_A_PED","HAS_MODEL_LOADED"}},
                {"mandy.reference","Initialize genuine Mandy reference (diagnostic)",Kind::Action,{"GET_PLAYER_INDEX","VI_GET_PLAYER_CHARACTER_HASH","VI_GET_PERSISTENT_CHARACTER","VI_GET_PERSCHAR_CHARACTER_HASH","_IS_PERSISTENT_CHARACTER_VALID","_CREATE_PERSISTENT_CHARACTER","_FORCE_SPAWN_PERSCHAR","_GET_PERSCHAR_PED_INDEX","DOES_ENTITY_EXIST","IS_ENTITY_A_PED","GET_ENTITY_MODEL"},true},
                {"mandy.referencestatus","Read Mandy reference initialization status"},
                {"mandy.skin","Rebuild active player as Mandy (diagnostic)",Kind::Action,{"GET_PLAYER_INDEX","VI_GET_PLAYER_CHARACTER_HASH","PLAYER_PED_ID","GET_ENTITY_MODEL","GET_ENTITY_COORDS","GET_ENTITY_HEADING","GET_ENTITY_HEALTH","REQUEST_MODEL","HAS_MODEL_LOADED","IS_MODEL_VALID","IS_MODEL_A_PED","SET_PLAYER_MODEL","SET_MODEL_AS_NO_LONGER_NEEDED"},true},
                {"mandy.skinrestore","Rebuild active player as Lucia",Kind::Action,{"GET_PLAYER_INDEX","VI_GET_PLAYER_CHARACTER_HASH","PLAYER_PED_ID","GET_ENTITY_MODEL","GET_ENTITY_COORDS","GET_ENTITY_HEADING","GET_ENTITY_HEALTH","REQUEST_MODEL","HAS_MODEL_LOADED","IS_MODEL_VALID","IS_MODEL_A_PED","SET_PLAYER_MODEL","SET_MODEL_AS_NO_LONGER_NEEDED"},true},
                {"mandy.skinjason","Rebuild as Jason (physical diagnostic)",Kind::Action,{"GET_PLAYER_INDEX","VI_GET_PLAYER_CHARACTER_HASH","PLAYER_PED_ID","GET_ENTITY_MODEL","GET_ENTITY_COORDS","GET_ENTITY_HEADING","GET_ENTITY_HEALTH","REQUEST_MODEL","HAS_MODEL_LOADED","IS_MODEL_VALID","IS_MODEL_A_PED","SET_PLAYER_MODEL","SET_MODEL_AS_NO_LONGER_NEEDED"},true},
                {"mandy.physicalmale","Physical Jason anatomy (verified markers required)",Kind::Toggle,{},true},
                {"jason.npc.clear","Jason NPC: clear clothing (research)",Kind::Action,{},true},
                {"jason.npc.reset","Jason NPC: restore captured clothing",Kind::Action,{},true},
                {"jason.npc.status","Jason NPC: read session status"},
                {"jason.npc.exit","Jason NPC: exit / release research session"},
                {"mandy.skinstatus","Read active-player rebuild status"},
                {"mandy.skinflag","Model switch flag (0/1 meaning unverified)",Kind::Number,{},false,{},0,1,1},
                {"mandy.skinwarning","Skin diagnostic may change outfit / inventory",Kind::Info},
                {"mandy.preset","Apply Mandy preset 1 (changes outfit)",Kind::Action,{"GET_PLAYER_INDEX","VI_GET_PLAYER_CHARACTER_HASH","_GET_PERSCHAR_OUTFIT","_SET_PERSCHAR_OUTFIT","PLAYER_PED_ID","GET_ENTITY_MODEL"},true},
                {"mandy.restore","Restore prior Lucia appearance (alias OFF)",Kind::Action,{"_GET_PERSCHAR_OUTFIT","_SET_PERSCHAR_OUTFIT"}},
                {"mandy.presetnote","Preset 1 is diagnostic, NOT wardrobe-retaining",Kind::Info},
                {"mandy.wardrobe","Wardrobe retention: NOT VERIFIED",Kind::Info},
                {"mandy.coverage","Global scene coverage: NOT VERIFIED",Kind::Info},
                {"mandy.explain","Mode 2 alone FAILED visible appearance replacement",Kind::Info},
                {"mandy.voice","AudioLab voice replacement: Phase 2",Kind::Info}}},
            {"player", {{"player.heal","Restore health",Kind::Action,{"PLAYER_PED_ID","GET_ENTITY_MAX_HEALTH","SET_ENTITY_HEALTH","GET_ENTITY_HEALTH"}},
                {"armor","Armor / protective clothing",Kind::Page},
                {"player.health","Health target",Kind::Number,{},false,{},1,250,10},
                {"player.sethealth","Apply health target",Kind::Action,{"PLAYER_PED_ID","SET_ENTITY_HEALTH","GET_ENTITY_HEALTH"}},
                {"player.god","Invincible",Kind::Toggle,{"PLAYER_PED_ID","SET_ENTITY_INVINCIBLE"}},
                {"player.autoheal","Keep health full",Kind::Toggle,{"PLAYER_PED_ID","GET_ENTITY_MAX_HEALTH","SET_ENTITY_HEALTH","GET_ENTITY_HEALTH"}},
                {"player.read","Read current health / model",Kind::Action,{"PLAYER_PED_ID","GET_ENTITY_HEALTH","GET_ENTITY_MODEL"}},
                {"player.flight","Flight / noclip",Kind::Info,{},false,"Not implemented in this preview"}}},
            {"wanted", {{"wanted.clear","Clear wanted level",Kind::Action,{"PLAYER_PED_ID","CLEAR_PLAYER_WANTED_LEVEL","GET_PLAYER_WANTED_LEVEL"}},
                {"wanted.cap","Maximum wanted level",Kind::Number,{"SET_MAX_WANTED_LEVEL","GET_MAX_WANTED_LEVEL"},false,{},0,6,1},
                {"wanted.apply","Apply maximum wanted level",Kind::Action,{"SET_MAX_WANTED_LEVEL","GET_MAX_WANTED_LEVEL"}},
                {"wanted.never","Never wanted",Kind::Toggle,{"PLAYER_PED_ID","CLEAR_PLAYER_WANTED_LEVEL","SET_MAX_WANTED_LEVEL","GET_MAX_WANTED_LEVEL"}},
                {"wanted.read","Read wanted level / cap",Kind::Action,{"PLAYER_PED_ID","GET_PLAYER_WANTED_LEVEL","GET_MAX_WANTED_LEVEL"}}}},
            {"weapons", {
                {"weapons.ammo","Ammo target",Kind::Number,{},false,{},0,9999,10},
                {"weapons.item","Weapon catalogue entry",Kind::Number,{},false,{},0,0,1},
                {"weapons.selectedammo","Read selected weapon ammo"},
                {"weapons.setselectedammo","Apply ammo to selected owned weapon",Kind::Action,{},true},
                {"weapons.give","Give selected weapon",Kind::Action,{},true},
                {"weapons.giveall","Give all runtime-valid catalogue weapons",Kind::Action,{},true},
                {"weapons.audit","Check current inventory"},
                {"weapons.equip","Equip selected owned weapon",Kind::Action,{},true},
                {"weapons.replace","Replace equipped weapon (unsupported)",Kind::Action,{},true},
                {"weapons.status","Read weapon grant status"},
                {"weapons.cancel","Stop new weapon grants / drain current task"},
                {"weapons.advanced","Current weapon / magazine (advanced)",Kind::Page}}},
            {"weapons.advanced",{{"weapons.clip","Infinite magazine",Kind::Toggle,{"PLAYER_PED_ID","SET_PED_INFINITE_AMMO_CLIP"},true},
                {"weapons.read","Read current weapon / ammo",Kind::Action,{"PLAYER_PED_ID","GET_CURRENT_PED_WEAPON","GET_PED_AMMO_TYPE_FROM_WEAPON","GET_PED_AMMO_BY_TYPE"}},
                {"weapons.setammo","Apply ammo to current ammo type",Kind::Action,{"PLAYER_PED_ID","GET_CURRENT_PED_WEAPON","GET_PED_AMMO_TYPE_FROM_WEAPON","SET_PED_AMMO_BY_TYPE","GET_PED_AMMO_BY_TYPE"},true},
                {"weapons.editor","Saved weapons / ownership: use save inspection",Kind::Info}}},
            {"armor", {{"armor.equip","Equip owned body armor (candidate)",Kind::Action,{},true},
                {"armor.fill","Fill equipped armor",Kind::Action,{},true},
                {"armor.profile","Activate matching armor profile (candidate)",Kind::Action,{},true},
                {"armor.restoreprofile","Restore prior armor profile",Kind::Action,{},true},
                {"armor.profilestatus","Read armor profile status"},
                {"armor.status","Read owned armor / protection status"},
                {"armor.read","Inspect six actual armor parts"},
                {"armor.clothing","Armor clothing variants (advanced)",Kind::Page}}},
            {"armor.clothing", {
                {"armor.item","Armor garment catalogue entry",Kind::Number,{},false,{},0,0,1},
                {"armor.apply","Apply selected armor garment",Kind::Action,{},true},
                {"armor.note","Garment appearance and protective value are separate",Kind::Info}}},
            {"teleport", {{"teleport.read","Read player position",Kind::Action,{"PLAYER_PED_ID","GET_ENTITY_COORDS","GET_ENTITY_HEADING"}},
                {"teleport.save","Remember current position",Kind::Action,{"PLAYER_PED_ID","GET_ENTITY_COORDS","GET_ENTITY_HEADING"}},
                {"teleport.restore","Return to remembered position",Kind::Action,{"PLAYER_PED_ID","SET_ENTITY_COORDS","GET_ENTITY_COORDS"},true},
                {"teleport.x","Target X",Kind::Number,{},false,{},-20000,20000,1},
                {"teleport.y","Target Y",Kind::Number,{},false,{},-20000,20000,1},
                {"teleport.z","Target Z",Kind::Number,{},false,{},-1000,5000,1},
                {"teleport.apply","Move to target XYZ",Kind::Action,{"PLAYER_PED_ID","SET_ENTITY_COORDS","GET_ENTITY_COORDS"},true},
                {"teleport.note","XYZ preserves requested Z; travel awaits collision and settled readback",Kind::Info}}},
            {"vehicle", {{"vehicle.read","Read current vehicle",Kind::Action,{"PLAYER_PED_ID","GET_VEHICLE_PED_IS_USING","GET_ENTITY_MODEL","GET_VEHICLE_ENGINE_HEALTH"}},
                {"vehicle.fix","Repair current vehicle",Kind::Action,{"PLAYER_PED_ID","GET_VEHICLE_PED_IS_USING","SET_VEHICLE_FIXED"},true},
                {"vehicle.clean","Clean current vehicle",Kind::Action,{"PLAYER_PED_ID","GET_VEHICLE_PED_IS_USING","SET_VEHICLE_DIRT_LEVEL"},true},
                {"vehicle.item","Full64 vehicle catalogue entry",Kind::Number,{},false,{},0,0,1},
                {"vehicle.spawn","Spawn selected vehicle 10m ahead",Kind::Action,{},true},
                {"vehicle.enter","Enter last spawned vehicle",Kind::Action,{},true},
                {"vehicle.status","Read creation status"},
                {"vehicle.cancel","Stop creation / drain submitted task"},
                {"vehicle.mods","Vehicle modifications",Kind::Info,{},false,"No verified setter in this preview"}}},
            {"world", {{"world.hour","Hour",Kind::Number,{},false,{},0,23,1},
                {"world.minute","Minute",Kind::Number,{},false,{},0,59,1},
                {"world.clock","Apply clock time",Kind::Action,{"SET_CLOCK_TIME","GET_CLOCK_HOURS","GET_CLOCK_MINUTES"}},
                {"world.read","Read clock",Kind::Action,{"GET_CLOCK_HOURS","GET_CLOCK_MINUTES"}},
                {"world.speed","Time scale",Kind::Number,{},false,{},0.25,2,0.25},
                {"world.speedapply","Apply time scale",Kind::Action,{"SET_TIME_SCALE"},true},
                {"world.normal","Restore normal time scale",Kind::Action,{"SET_TIME_SCALE"}},
                {"world.weather","Weather manipulation",Kind::Info,{},false,"Awaiting dedicated visual qualification"}}},
            {"progress", {{"save.inspect","Inspect mapped save data"},
                {"progress.review","Show last save response"},
                {"progress.story","Arbitrary mission relocation",Kind::Info,{},false,"Not implemented; percentage is not mission state"},
                {"progress.stats","Full statistic editing",Kind::Info,{},false,"Mappings available in external save engine; UI expansion pending"},
                {"progress.ownership","Vehicle / property ownership",Kind::Info,{},false,"Needs verified ownership graph"}}},
            {"saves", {{"save.snapshot","Capture committed save snapshot"},{"save.inspect","Inspect current snapshot"},
                {"save.health","Saved health target",Kind::Number,{},false,{},1,250,10},
                {"save.edithealth","Stage saved health edit"},
                {"save.owner","Money / ammo owner (0 Lucia / 1 Jason)",Kind::Number,{},false,{},0,1,1},
                {"save.account","Account (0 cash / 1 checking / 2 savings)",Kind::Number,{},false,{},0,2,1},
                {"save.money","Money target (engine limits still apply)",Kind::Number,{},false,{},0,999999999,100},
                {"save.editmoney","Stage selected account edit"},
                {"save.ammo_index","Ammo record index (from inspection)",Kind::Number,{},false,{},0,63,1},
                {"save.ammo","Saved ammo target",Kind::Number,{},false,{},0,9999,10},
                {"save.editammo","Stage selected ammo record edit"},
                {"save.review","Review last save-worker response"},
                {"save.apply","Apply staged edit ON RELOAD"},
                {"save.persistence","New game-written save reload issue: unresolved",Kind::Info}}},
            {"diagnostics", {{"settings.experimental","Allow experimental live actions",Kind::Toggle},
                {"diagnostics.probe","Read player / wanted / position",Kind::Action,{"PLAYER_PED_ID","GET_ENTITY_COORDS","GET_ENTITY_HEALTH","GET_MAX_WANTED_LEVEL"}},
                {"diagnostics.capabilities","Log available native capabilities"},
                {"diagnostics.status","Transport status / last response",Kind::Info},
                {"diagnostics.note","Accepted native call is not gameplay proof",Kind::Info}}},
            {"about", {{"about.version","Project Mandy 0.1.0 local preview",Kind::Info},
                {"about.host","Independent addon; renderer stays with the host",Kind::Info},
                {"about.scope","Offline story mode / supported game builds",Kind::Info},
                {"about.controls","F4 menu; arrows adjust; Enter applies; Back returns",Kind::Info},
                {"about.release","No global Mandy or persistent-edit claim yet",Kind::Info}}}
        };
        pages_["inspection"]={{"inspection.empty","No save-worker response yet",Kind::Info}};
        numbers_={{"player.health",200},{"wanted.cap",6},{"weapons.ammo",100},{"teleport.x",0},{"teleport.y",0},{"teleport.z",0},
                  {"world.hour",12},{"world.minute",0},{"world.speed",1},{"save.health",200},{"save.owner",0},{"save.account",0},
                  {"save.money",10000},{"save.ammo_index",0},{"save.ammo",100},{"mandy.mode",1},{"mandy.skinflag",0}};
        refresh_wardrobe();
        // Keep the everyday menu small. Diagnostic action IDs remain callable
        // and live on a separate page rather than crowding character controls.
        pages_["character_lab"]=std::move(pages_["character"]);
        pages_["character"]={{"mandy.preview","Use Mandy and preserve selection",Kind::Action,{},true},
            {"mandy.keepclothes","Mandy, keep current clothes (candidate)",Kind::Action,{},true},
            {"mandy.autoreapply","Keep selected model and clothing",Kind::Toggle,{},true},
            {"mandy.persiststatus","Read desired / current appearance"},{"mandy.persistrecover","Retry appearance cleanup"},
            {"wardrobe","Clothing",Kind::Page},
            {"mandy.probe","Current character",Kind::Action,{"GET_PLAYER_INDEX","VI_GET_PLAYER_CHARACTER_HASH","_GET_PERSCHAR_OUTFIT","PLAYER_PED_ID","GET_ENTITY_MODEL"}},
            {"character_lab","Advanced / diagnostics",Kind::Page}};
        auto& lab=pages_["character_lab"];
        lab.push_back({"mandy.keepclothesstatus","Read Mandy-with-clothes result"});
        lab.push_back({"mandy.keepclothescancel","Stop Mandy-with-clothes candidate"});
        std::erase_if(lab,[](const Row& row){return row.id=="mandy.preview"||row.id=="mandy.autoreapply"||row.id=="mandy.probe";});
        pages_["teleport_coords"]=std::move(pages_["teleport"]);
        pages_["teleport"]={{"teleport.waypoint","Go to map waypoint",Kind::Action,
            {"IS_WAYPOINT_ACTIVE","_GET_WAYPOINT_COORDS","PLAYER_PED_ID","GET_ENTITY_COORDS","SET_ENTITY_COORDS","SET_FOCUS_POS_AND_VEL","CLEAR_FOCUS","REQUEST_COLLISION_AT_COORD","GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD"},true},
            {"teleport.cancel","Cancel waypoint travel"},
            {"teleport.unfreeze","Unfreeze player",Kind::Action,{"PLAYER_PED_ID","GET_ENTITY_MODEL","DOES_ENTITY_EXIST","FREEZE_ENTITY_POSITION","_IS_ENTITY_FROZEN"},true},
            {"teleport.save","Remember this position",Kind::Action,{"PLAYER_PED_ID","GET_ENTITY_COORDS","GET_ENTITY_HEADING"}},
            {"teleport.restore","Return to saved position",Kind::Action,{"PLAYER_PED_ID","SET_ENTITY_COORDS","GET_ENTITY_COORDS"},true},
            {"teleport_coords","Coordinates / advanced",Kind::Page}};
        pages_["root"]={{"character","Character",Kind::Page},{"wardrobe","Wardrobe",Kind::Page},
            {"player","Player",Kind::Page},{"weapons","Weapons & Armor",Kind::Page},
            {"vehicle","Vehicles",Kind::Page},{"teleport","Teleport",Kind::Page},
            {"world","World",Kind::Page},{"tools","Tools",Kind::Page}};
        pages_["tools"]={{"diagnostics","Settings & diagnostics",Kind::Page},
            {"saves","Save tools (experimental)",Kind::Page},{"progress","Progress research",Kind::Page},
            {"about","About Project Mandy",Kind::Page}};
        pages_["player"].erase(std::remove_if(pages_["player"].begin(),pages_["player"].end(),[](const Row& r){return r.id=="armor"||r.id=="player.flight";}),pages_["player"].end());
        pages_["player"].push_back({"wanted","Wanted level",Kind::Page});
        pages_["weapons"].insert(pages_["weapons"].begin(),{"armor","Body armor",Kind::Page});
        auto& weapons=pages_["weapons"];
        const auto replacement=std::find_if(weapons.begin(),weapons.end(),[](const Row& r){return r.id=="weapons.replace";});
        if(replacement!=weapons.end()){pages_["weapons.advanced"].push_back(*replacement);weapons.erase(replacement);}
        auto& character=pages_["character"];
        std::erase_if(character,[](const Row& r){return r.id=="wardrobe"||r.id=="mandy.probe"||r.id=="mandy.persistrecover";});
        pages_["character_lab"].push_back({"mandy.persistrecover","Retry pending cleanup"});
        pages_["character_lab"].push_back({"mandy.probe","Character details",Kind::Action,{"GET_PLAYER_INDEX","VI_GET_PLAYER_CHARACTER_HASH","_GET_PERSCHAR_OUTFIT","PLAYER_PED_ID","GET_ENTITY_MODEL"}});
        for(auto& [page,items]:pages_){(void)page;for(auto& item:items){
            if(item.id=="mandy.preview")item.label="Use Mandy's full outfit";
            if(item.id=="mandy.keepclothes")item.label="Use Mandy, keep my clothes";
            if(item.id=="mandy.autoreapply")item.label="Keep selected look";
            if(item.id=="mandy.persiststatus")item.label="Selection details";
            if(item.id=="vehicle.item")item.label="Vehicle";
            if(item.id=="weapons.item")item.label="Weapon";
            if(item.id=="armor.item")item.label="Armor garment";
            if(item.id=="about.version")item.label="ProjectMandy 0.1.0-preview.1";
        }}
    }
    bool open() const { return open_; }
    const std::string& page() const { return page_; }
    std::string page_title() const {
        static const std::map<std::string,std::string> titles={{"root","Make GTA VI Yours"},{"character","Character"},{"wardrobe","Wardrobe"},{"player","Player"},{"weapons","Weapons & Armor"},{"vehicle","Vehicles"},{"teleport","Teleport"},{"world","World"},{"tools","Tools"},{"character_lab","Character / Advanced"},{"diagnostics","Settings & diagnostics"},{"teleport_coords","Teleport / Coordinates"},{"wanted","Wanted level"},{"saves","Save tools / Experimental"},{"progress","Progress / Research"},{"armor","Body armor"},{"about","About ProjectMandy"}};
        const auto at=titles.find(page_);return at==titles.end()?"Details":at->second;
    }
    std::size_t cursor() const { return cursor_; }
    const std::string& last() const { return last_; }
    const std::vector<Row>& rows() const { return pages_.at(page_); }
    const std::vector<std::string>& summary() const { return summary_; }
    const std::vector<ModelCheck>& model_checks() const { return model_checks_; }
    const WardrobeModel& wardrobe() const {return wardrobe_;}
    const WaypointTravel& travel() const {return travel_;}
    void cancel_travel(){travel_.cancel();}
    WardrobeResult receive_wardrobe(WardrobeReply reply,std::uint64_t revision){auto result=wardrobe_.receive(std::move(reply),revision);refresh_wardrobe();last_=result.message;return result;}
    void update_wardrobe_caps(WardrobeCaps caps){wardrobe_.update_live_caps(caps);refresh_wardrobe();}
    std::string reference_state() const { return reference_pending_?"waiting-mandy-reference-ped":reference_result_; }
    std::string reference_report() const { return reference_report_; }
    std::string skin_state() const {
        switch(skin_stage_){case SkinStage::Idle:return skin_result_;case SkinStage::WaitLuciaLoaded:return "loading-lucia";
        case SkinStage::WaitLuciaApplied:return "waiting-lucia-model-readback";case SkinStage::WaitMandyLoaded:return "loading-mandy";
        case SkinStage::WaitMandyApplied:return "waiting-mandy-model-readback";case SkinStage::WaitJasonLoaded:return "loading-jason";case SkinStage::WaitJasonApplied:return "waiting-jason-model-readback";}return "invalid";
    }
    void set_summary(std::vector<std::string> s) {
        summary_=std::move(s);auto& rows=pages_["inspection"];rows.clear();
        for(std::size_t i=0;i<summary_.size();++i)rows.push_back({"inspection.line."+std::to_string(i),summary_[i],Kind::Info});
        if(rows.empty())rows.push_back({"inspection.empty","No save-worker response yet",Kind::Info});
        if(page_=="inspection"&&cursor_>=rows.size())cursor_=rows.size()-1;
    }
    void set_message(std::string s) { last_=std::move(s); }
    void set_appearance_busy(bool value) { appearance_busy_=value; }
    void set_auto_reapply(bool value) { toggles_["mandy.autoreapply"]=value; }
    void set_selective_capability(bool value) { selective_capability_=value; }
    void set_model_rebuild_lab(bool value) { model_rebuild_lab_=value; }
    bool model_rebuild_lab() const { return model_rebuild_lab_; }
    void set_npc_wardrobe_lab(bool value) { npc_wardrobe_lab_=value; }
    bool npc_wardrobe_lab() const { return npc_wardrobe_lab_; }
    void set_feature_transport_busy(bool value){feature_transport_busy_=value;}
    bool appearance_diagnostic_pending() const {return skin_stage_!=SkinStage::Idle||reference_pending_||features_.active()||owned_armor_.active()||armor_profile_.active();}
    void show(bool on) { open_=on; }
    bool set_page(const std::string& page) { if(!pages_.contains(page))return false;page_=page;cursor_=0;return true; }
    void move(int delta) { auto n=static_cast<int>(rows().size());cursor_=static_cast<std::size_t>((static_cast<int>(cursor_)+delta+n)%n); }
    void back() { if(page_=="root")open_=false;else if(page_=="wardrobe_report"||page_=="wardrobe_more")set_page("wardrobe");else if(page_=="character_lab")set_page("character");else if(page_=="teleport_coords")set_page("teleport");else if(page_=="wanted")set_page("player");else if(page_=="armor"||page_=="weapons.advanced")set_page("weapons");else if(page_=="armor.clothing")set_page("armor");else if(page_=="saves"||page_=="progress"||page_=="diagnostics"||page_=="about")set_page("tools");else set_page("root"); }
    bool select(const std::string& id) { for(std::size_t i=0;i<rows().size();++i)if(rows()[i].id==id){cursor_=i;return true;}return false; }
    bool toggled(const std::string& id) const { auto i=toggles_.find(id);return i!=toggles_.end()&&i->second; }
    double number(const std::string& id) const {if(id=="wardrobe.source")return static_cast<int>(wardrobe_.source());if(id=="wardrobe.body")return static_cast<int>(wardrobe_.body());if(id=="wardrobe.category")return static_cast<double>(wardrobe_.category_index());if(id=="wardrobe.item")return static_cast<double>(wardrobe_.item_index());auto i=numbers_.find(id);return i==numbers_.end()?0:i->second; }
    bool set_number(const std::string& id, double value) {
        if(!std::isfinite(value))return false;
        if(id.starts_with("wardrobe.")){
            if(value<0||value!=std::trunc(value)||value>2048)return false;bool changed{};
            if(id=="wardrobe.source"&&value<=2)changed=wardrobe_.set_source(static_cast<WardrobeSource>(static_cast<int>(value)));
            else if(id=="wardrobe.body"&&value<=2)changed=wardrobe_.set_body(static_cast<WardrobeBody>(static_cast<int>(value)));
            else if(id=="wardrobe.category")changed=wardrobe_.select_category(static_cast<std::size_t>(value));
            else if(id=="wardrobe.item")changed=wardrobe_.select_item(static_cast<std::size_t>(value));
            if(changed)refresh_wardrobe();return changed;
        }
        for(const auto& [p,rs]:pages_){(void)p;for(const auto& r:rs)if(r.id==id&&r.kind==Kind::Number){if(value<r.minimum||value>r.maximum||(r.step>=1&&!id.starts_with("teleport.")&&value!=std::trunc(value)))return false;numbers_[id]=value;return true;}}
        return false;
    }
    std::string blocked(const Row& row) const {
        if(!row.unavailable.empty())return row.unavailable;
        if((row.id=="mandy.skin"||row.id=="mandy.skinrestore"||row.id=="mandy.skinjason")&&!model_rebuild_lab_)return "Unavailable: this build leaves model requests unconsumed; explicit model-rebuild research lab required";
        if((row.id=="jason.npc.clear"||row.id=="jason.npc.reset")&&!npc_wardrobe_lab_)return "Jason NPC wardrobe research lab is disabled; normal player wardrobe is separate";
        if(row.id=="weapons.audit"){if(appearance_busy_||appearance_diagnostic_pending()||feature_transport_busy_||travel_.active())return "Another appearance/catalogue or travel operation is pending";const auto why=features_.audit_blocked();if(!why.empty())return why;}
        if(row.id=="weapons.replace"){if(appearance_busy_||appearance_diagnostic_pending()||features_.active()||owned_armor_.active()||armor_profile_.held()||feature_transport_busy_||travel_.active())return "Another appearance/catalogue or travel operation is pending";const auto why=features_.swap_blocked();if(!why.empty())return why;}
        if(row.id=="weapons.equip"||row.id=="weapons.setselectedammo")if(appearance_busy_||appearance_diagnostic_pending()||feature_transport_busy_)return "Another appearance/catalogue operation is pending";
        if(row.id=="armor.fill"||row.id=="armor.apply"||row.id=="armor.equip"||row.id=="armor.profile"||row.id=="armor.restoreprofile")if(appearance_busy_||features_.active()||owned_armor_.active()||armor_profile_.active()||feature_transport_busy_||skin_stage_!=SkinStage::Idle||reference_pending_)return "Another appearance/catalogue operation is pending";
        if(row.id=="weapons.give"||row.id=="weapons.giveall"||row.id=="vehicle.spawn"){
            if(appearance_busy_||features_.active()||owned_armor_.active()||armor_profile_.active()||feature_transport_busy_||skin_stage_!=SkinStage::Idle||reference_pending_)return "Another appearance/catalogue operation or final receipt is pending";
            const auto kind=row.id=="vehicle.spawn"?CatalogueKind::Vehicle:CatalogueKind::Weapon;const auto why=features_.blocked(kind);if(!why.empty())return why;if(!features_.catalogue().count(kind))return "No private catalogue for this feature is loaded";
        }
        if(row.id=="wardrobe.preview"||row.id=="wardrobe.apply"||row.id=="wardrobe.restore"||row.id=="wardrobe.clear"||row.id=="wardrobe.reset"){
            if(appearance_busy_)return "Another appearance operation is pending";
            auto why=wardrobe_.blocked(row.id=="wardrobe.preview"?WardrobeOperation::Preview:row.id=="wardrobe.apply"?WardrobeOperation::Apply:row.id=="wardrobe.clear"?WardrobeOperation::ClearKnown:row.id=="wardrobe.reset"?WardrobeOperation::Reset:WardrobeOperation::RestoreScene);if(!why.empty())return why;
        }
        if(row.id=="mandy.identity"&&!selective_capability_)return "Independent leaves exhaust engine request-owner budget; composite route required";
        for(const auto& name:row.natives)if(!port_.available(name))return "Missing native: "+name;
        if(row.experimental&&!toggled("settings.experimental")&&!((row.id=="mandy.autoreapply"||row.id=="mandy.physicalmale")&&toggled(row.id)))return "Enable experimental actions in Tools / Settings";
        return {};
    }
    std::string suffix(const Row& row) const {
        if(row.id=="weapons.item"||row.id=="vehicle.item"||row.id=="armor.item"){const auto kind=row.id=="weapons.item"?CatalogueKind::Weapon:row.id=="vehicle.item"?CatalogueKind::Vehicle:CatalogueKind::Armor;return std::to_string(static_cast<std::size_t>(number(row.id))+1)+"/"+std::to_string(features_.catalogue().count(kind))+" "+features_.label(kind,static_cast<std::size_t>(number(row.id)));}
        if(row.id=="wardrobe.enabled")return wardrobe_.selection_label();
        if(row.id=="wardrobe.source")return wardrobe_.source()==WardrobeSource::Scene?"Scene":wardrobe_.source()==WardrobeSource::Owned?"Owned":"Catalog";
        if(row.id=="wardrobe.body")return wardrobe_.body()==WardrobeBody::Current?"All (fit unverified)":wardrobe_.body()==WardrobeBody::Female?"Female":"Male";
        if(row.kind==Kind::Page)return ">";
        if(row.kind==Kind::Info)return row.unavailable.empty()?"":"unavailable";
        if(row.kind==Kind::Toggle)return toggled(row.id)?"ON":"OFF";
        if(row.kind==Kind::Number){char s[48];std::snprintf(s,sizeof(s),"%.2f",number(row.id));return s;}
        return row.experimental?"experimental":"available";
    }
    ActionResult adjust(int dir) {
        const auto& row=rows()[cursor_];
        if(row.kind==Kind::Number){const auto id=row.id;const auto value=std::clamp(number(id)+row.step*dir,row.minimum,row.maximum);return result(set_number(id,value),id.starts_with("wardrobe.")?"Wardrobe selection changed; refresh metadata or stage an item":"Value selected; Enter on Apply changes the game");}
        if(row.kind==Kind::Toggle)return activate(row.id);
        return result(false,"This row has no adjustable value");
    }
    ActionResult activate(const std::string& id) {
        current_user_request_.clear();
        const Row* row=nullptr;
        for(const auto& [p, rs]:pages_) { (void)p;for(const auto& r:rs)if(r.id==id){row=&r;break;}if(row)break; }
        if(!row)return result(false,"Unknown feature");
        if(row->kind==Kind::Page){set_page(id);return result(true,"Opened "+id);}
        if(row->kind==Kind::Info)return result(false,row->unavailable.empty()?row->label:row->unavailable);
        if(row->kind==Kind::Number)return result(true,"Use Left/Right, then the Apply row");
        current_user_request_=id;
        if(user_appearance_){if(const auto decision=user_appearance_(id))return result(decision->ok,decision->message);}
        auto why=blocked(*row);if(!why.empty())return result(false,why);
        if(id=="jason.npc.clear"||id=="jason.npc.reset"||id=="jason.npc.status"||id=="jason.npc.exit")return experiment_?accept(experiment_(id)):result(false,"Jason NPC wardrobe research backend is not installed");
        if(id=="weapons.give"||id=="weapons.giveall"){const auto action=features_.give(static_cast<std::size_t>(number("weapons.item")),id=="weapons.giveall",clock_);return result(action.ok,action.message);}
        if(id=="weapons.audit"){const auto action=features_.audit(clock_);return result(action.ok,action.message);}
        if(id=="weapons.equip"){const auto action=features_.equip(static_cast<std::size_t>(number("weapons.item")),clock_);return result(action.ok,action.message);}
        if(id=="weapons.replace"){const auto action=features_.replace_equipped(static_cast<std::size_t>(number("weapons.item")),clock_);return result(action.ok,action.message);}
        if(id=="weapons.selectedammo"||id=="weapons.setselectedammo"){const auto action=features_.selected_ammo(static_cast<std::size_t>(number("weapons.item")),static_cast<int>(number("weapons.ammo")),id=="weapons.setselectedammo",clock_);return result(action.ok,action.message);}
        if(id=="vehicle.spawn"){const auto action=features_.spawn(static_cast<std::size_t>(number("vehicle.item")),clock_);return result(action.ok,action.message);}
        if(id=="vehicle.enter"){const auto action=features_.enter_spawned();return result(action.ok,action.message);}
        if(id=="weapons.status"||id=="vehicle.status")return result(true,features_.stage()+": "+features_.message());
        if(id=="weapons.cancel"||id=="vehicle.cancel"){features_.cancel();return result(true,features_.message());}
        if(id=="armor.equip"){const auto action=owned_armor_.begin(clock_);return result(action.ok,action.message);}
        if(id=="armor.profile"){const auto action=armor_profile_.apply(clock_);return result(action.ok,action.message);}
        if(id=="armor.restoreprofile"){const auto action=armor_profile_.restore();return result(action.ok,action.message);}
        if(id=="armor.profilestatus")return result(true,armor_profile_.stage()+"; "+armor_profile_.message());
        if(id=="armor.status")return result(true,owned_armor_.stage()+": "+owned_armor_.message());
        if(id=="armor.read"||id=="armor.fill"||id=="armor.apply"){const auto action=id=="armor.read"?features_.armor_read():id=="armor.fill"?owned_armor_.fill():features_.armor_apply(static_cast<std::size_t>(number("armor.item")));return result(action.ok,action.message);}
        if(id=="teleport.cancel"){travel_.cancel();return result(true,travel_.message());}
        if(id=="teleport.unfreeze"){
            if(appearance_busy_||appearance_diagnostic_pending()||features_.active()||owned_armor_.active()||armor_profile_.active())return result(false,"Wait for the current operation before freeze recovery");
            const bool accepted=travel_.unfreeze(clock_);return result(accepted,travel_.message());
        }
        if(id=="teleport.waypoint"){
            if(appearance_busy_||appearance_diagnostic_pending())return result(false,"Wait for the appearance operation before travelling");
            const bool accepted=travel_.start(clock_);
            if(accepted){saved_=travel_.origin();has_saved_=true;const auto ped=slot_value<Entity>(port_.call("PLAYER_PED_ID",{}));heading_=float_value(port_.call("GET_ENTITY_HEADING",{ped.lo,ped.hi})[0]);}
            return result(accepted,travel_.message());
        }
        if(id=="teleport.apply"||id=="teleport.restore"){
            if(appearance_busy_||appearance_diagnostic_pending())return result(false,"Wait for the appearance operation before travelling");
            if(id=="teleport.restore"&&!has_saved_)return result(false,"Remember a position first");
            const Vec3 target=id=="teleport.restore"?saved_:Vec3{static_cast<float>(number("teleport.x")),static_cast<float>(number("teleport.y")),static_cast<float>(number("teleport.z"))};
            const bool accepted=travel_.startAt(target,clock_,false);
            return result(accepted,travel_.message());
        }
        if(id.starts_with("wardrobe.")){
            WardrobeResult response;
            if(id=="wardrobe.refresh")response=wardrobe_.request(WardrobeOperation::Catalog);
            else if(id=="wardrobe.snapshot")response=wardrobe_.request(WardrobeOperation::SceneSnapshot);
            else if(id=="wardrobe.capabilities")response=wardrobe_.request(WardrobeOperation::Capabilities);
            else if(id=="wardrobe.preview")response=wardrobe_.request(WardrobeOperation::Preview);
            else if(id=="wardrobe.apply")response=wardrobe_.request(WardrobeOperation::Apply);
            else if(id=="wardrobe.restore")response=wardrobe_.request(WardrobeOperation::RestoreScene);
            else if(id=="wardrobe.clear")response=wardrobe_.request(WardrobeOperation::ClearKnown);
            else if(id=="wardrobe.reset")response=wardrobe_.request(WardrobeOperation::Reset);
            else if(id=="wardrobe.cancel")response=wardrobe_.request(WardrobeOperation::Cancel);
            else if(id=="wardrobe.enabled")response=wardrobe_.toggle_current();
            else if(id=="wardrobe.stage")response=wardrobe_.stage_current();
            else if(id=="wardrobe.keep")response=wardrobe_.keep_current();
            else if(id=="wardrobe.all")response=wardrobe_.all();
            else if(id=="wardrobe.none")response=wardrobe_.none();
            else if(id=="wardrobe.next")response=wardrobe_.next_page();
            else if(id=="wardrobe.previous")response=wardrobe_.previous_page();
            else if(id=="wardrobe.report"){set_page("wardrobe_report");return result(true,wardrobe_.message());}
            else return result(false,"Unknown wardrobe operation");
            refresh_wardrobe();return result(response.ok,response.message);
        }
        if(id=="mandy.persiststatus"||id=="mandy.persistrecover"||id=="mandy.keepclothes"||id=="mandy.keepclothesstatus"||id=="mandy.keepclothescancel"||id=="mandy.preview"||id=="mandy.previewstatus"||id=="mandy.previewcancel"||id=="mandy.autoreapply"||id=="mandy.watchreset"||id=="mandy.identity"||id=="mandy.identitystatus"||id=="mandy.identitycancel"||id=="mandy.bodyon"||id=="mandy.bodyoff"||id=="mandy.bodystatus"||id=="mandy.bodycancel") {
            if(id=="mandy.preview"&&(skin_stage_!=SkinStage::Idle||reference_pending_))return result(false,"Another appearance diagnostic is pending");
            return experiment_?accept(experiment_(id)):result(false,"Measured full-outfit experiment is not installed");
        }
        if(appearance_busy_&&(id=="mandy.apply"||id=="mandy.skin"||id=="mandy.skinrestore"||id=="mandy.skinjason"||id=="mandy.reference"||id=="mandy.preset"||id=="mandy.restore"))return result(false,"Full-outfit preparation is pending; stop it before another appearance mutation");
        if(id=="settings.experimental"){toggles_[id]=!toggled(id);if(!toggled(id)){travel_.cancel();if(armor_profile_.active()||armor_profile_.held()){const auto restored=armor_profile_.restore();return result(restored.ok,"Experimental actions disabled; "+restored.message);}}return result(true,toggled(id)?"Experimental actions enabled":"Experimental actions disabled");}
        if(id=="mandy.physicalmale"){toggles_[id]=!toggled(id);return result(true,toggled(id)?"Physical Jason anatomy opt-in ON; fresh physical model and male body markers still required before any body action":"Physical Jason anatomy opt-in OFF");}
        if(id=="mandy.apply")return appearance_?accept(appearance_(static_cast<int>(number("mandy.mode")))):result(false,"Appearance host adapter not installed");
        if(id=="mandy.skin"||id=="mandy.skinrestore")return begin_skin(id=="mandy.skin");
        if(id=="mandy.skinjason")return begin_skin(false,true);
        if(id=="mandy.skinstatus")return result(true,"Active-player rebuild: "+skin_state()+"; "+skin_report_);
        if(id=="mandy.modelprobe"){
            model_checks_.clear();std::string text;
            for(auto key:{kLuciaModel,kMandyModel}){
                auto c=check_model(key);if(!text.empty())text+="; ";text+=model_check_text(c);
            }
            return result(true,text+"; direct-ped query specifically tests archetype type 6");
        }
        if(id=="mandy.reference")return begin_reference();
        if(id=="mandy.referencestatus")return result(true,"Mandy reference: "+reference_state()+"; "+reference_report_);
        if(id=="mandy.probe"||id=="mandy.preset"){
            const auto player=port_.call("GET_PLAYER_INDEX",{})[0];
            const auto character=static_cast<std::uint32_t>(port_.call("VI_GET_PLAYER_CHARACTER_HASH",{player})[0]);
            if(!character)return result(false,"No current logical character; wait for gameplay");
            const auto outfit=static_cast<std::uint32_t>(port_.call("_GET_PERSCHAR_OUTFIT",{character})[0]);
            const auto ped=slot_value<Entity>(port_.call("PLAYER_PED_ID",{}));
            const auto model=ped?port_.call("GET_ENTITY_MODEL",{ped.lo,ped.hi})[0]:0;
            if(id=="mandy.probe")return result(true,"Persona "+hex32(character)+" outfit "+hex32(outfit)+" model "+hex64(model));
            if(character!=kLuciaPerschar)return result(false,"Mandy preset requires Lucia; current persona "+hex32(character));
            if(!outfit||!ped)return result(false,"No valid player/outfit; refusing appearance mutation");
            if(!appearance_)return result(false,"Appearance host adapter not installed");
            const auto switched=appearance_(2);if(!switched.ok)return accept(switched);
            if(!has_prior_outfit_){prior_outfit_=outfit;has_prior_outfit_=true;}
            numbers_["mandy.mode"]=2;
            port_.call("_SET_PERSCHAR_OUTFIT",{character,kMandyPreset1});
            const auto after=static_cast<std::uint32_t>(port_.call("_GET_PERSCHAR_OUTFIT",{character})[0]);
            const bool accepted=after==kMandyPreset1;
            if(!accepted){const auto stopped=appearance_(0);if(stopped.ok)numbers_["mandy.mode"]=0;}
            return result(accepted,"Persona "+hex32(character)+" outfit "+hex32(outfit)+" -> "+hex32(after)+
                (accepted?"; Mandy preset 1 requested; wardrobe NOT retained":"; preset rejected; alias-off requested"));
        }
        if(id=="mandy.restore"){
            if(!has_prior_outfit_)return result(false,"No prior Lucia outfit recorded by this session");
            if(!appearance_)return result(false,"Appearance host adapter not installed");
            const auto stopped=appearance_(0);if(!stopped.ok)return accept(stopped);
            numbers_["mandy.mode"]=0;
            const auto before=static_cast<std::uint32_t>(port_.call("_GET_PERSCHAR_OUTFIT",{kLuciaPerschar})[0]);
            port_.call("_SET_PERSCHAR_OUTFIT",{kLuciaPerschar,prior_outfit_});
            const auto after=static_cast<std::uint32_t>(port_.call("_GET_PERSCHAR_OUTFIT",{kLuciaPerschar})[0]);
            const bool restored=after==prior_outfit_;
            const auto message="Persona "+hex32(kLuciaPerschar)+" outfit "+hex32(before)+" -> "+hex32(after)+
                (restored?"; prior outfit readback restored; alias OFF":"; restore readback mismatch; alias remains OFF");
            if(restored)has_prior_outfit_=false;
            return result(restored,message);
        }
        if(id=="save.snapshot"||id=="save.inspect"||id=="save.edithealth"||id=="save.editmoney"||id=="save.editammo"||id=="save.apply"){
            const std::string op=id=="save.snapshot"?"snapshot":id=="save.inspect"?"inspect":id=="save.edithealth"?"edit_health":id=="save.editmoney"?"edit_money":id=="save.editammo"?"edit_ammo":"apply_on_reload";
            const auto value=static_cast<int>(number(id=="save.editmoney"?"save.money":id=="save.editammo"?"save.ammo":"save.health"));
            return research_?accept(research_(op,value)):result(false,"Save broker not connected");
        }
        if(id=="save.review"||id=="progress.review"){set_page("inspection");return result(true,summary_.empty()?"No save-worker reply yet":"Scroll to review every save-worker summary line");}
        if(id=="diagnostics.capabilities")return result(true,"Available bindings are checked per action; see status manifest");
        Entity ped{};
        if(std::find(row->natives.begin(),row->natives.end(),"PLAYER_PED_ID")!=row->natives.end()){
            ped=slot_value<Entity>(port_.call("PLAYER_PED_ID",{}));if(!ped)return result(false,"No current player; wait for loading");
        }
        if(id=="player.heal"||id=="player.sethealth"){
            int amount=static_cast<int>(number("player.health"));
            if(id=="player.heal")amount=static_cast<int>(port_.call("GET_ENTITY_MAX_HEALTH",{ped.lo,ped.hi,0})[0]);
            if(amount<1||amount>10000)return result(false,"Refused invalid maximum health");
            port_.call("SET_ENTITY_HEALTH",{ped.lo,ped.hi,static_cast<std::uint64_t>(amount),0,0,0,0});
            return result(true,"Health readback: "+std::to_string(port_.call("GET_ENTITY_HEALTH",{ped.lo,ped.hi})[0]));
        }
        if(id=="player.god"||id=="player.autoheal"||id=="weapons.clip"){
            toggles_[id]=!toggled(id);
            if(id!="player.autoheal")port_.call(id=="player.god"?"SET_ENTITY_INVINCIBLE":"SET_PED_INFINITE_AMMO_CLIP",{ped.lo,ped.hi,toggled(id)?1ull:0ull});
            return result(true,row->label+(toggled(id)?" requested ON":" requested OFF")+"; gameplay effect requires testing");
        }
        if(id=="wanted.cap"||id=="wanted.apply"){
            port_.call("SET_MAX_WANTED_LEVEL",{static_cast<std::uint64_t>(number("wanted.cap"))});
            return result(true,"Wanted cap readback: "+std::to_string(port_.call("GET_MAX_WANTED_LEVEL",{})[0]));
        }
        if(id=="wanted.never"){
            if(!toggled(id))old_cap_=static_cast<int>(port_.call("GET_MAX_WANTED_LEVEL",{})[0]);
            toggles_[id]=!toggled(id);port_.call("SET_MAX_WANTED_LEVEL",{static_cast<std::uint64_t>(toggled(id)?0:old_cap_)});
            if(toggled(id))port_.call("CLEAR_PLAYER_WANTED_LEVEL",{ped.lo,ped.hi});
            return result(true,toggled(id)?"Never wanted requested ON":"Original wanted cap restored");
        }
        if(id=="wanted.clear"){port_.call("CLEAR_PLAYER_WANTED_LEVEL",{ped.lo,ped.hi});return result(true,"Wanted readback: "+std::to_string(port_.call("GET_PLAYER_WANTED_LEVEL",{ped.lo,ped.hi})[0]));}
        if(id=="wanted.read")return result(true,"Wanted: "+std::to_string(port_.call("GET_PLAYER_WANTED_LEVEL",{ped.lo,ped.hi})[0])+" cap: "+std::to_string(port_.call("GET_MAX_WANTED_LEVEL",{})[0]));
        if(id=="player.read")return result(true,"Health: "+std::to_string(port_.call("GET_ENTITY_HEALTH",{ped.lo,ped.hi})[0])+" model token: "+std::to_string(port_.call("GET_ENTITY_MODEL",{ped.lo,ped.hi})[0]));
        if(id=="teleport.read"||id=="teleport.save"||id=="diagnostics.probe"){
            Vec3 p=slot_value<Vec3>(port_.call("GET_ENTITY_COORDS",{ped.lo,ped.hi,1}));
            numbers_["teleport.x"]=p.x;numbers_["teleport.y"]=p.y;numbers_["teleport.z"]=p.z;
            if(id=="teleport.save"){saved_=p;heading_=float_value(port_.call("GET_ENTITY_HEADING",{ped.lo,ped.hi})[0]);has_saved_=true;}
            return result(true,position(p)+(id=="teleport.save"?" remembered":""));
        }
        if(id=="weapons.read"||id=="weapons.setammo"){
            std::uint32_t weapon{};
            auto okay=port_.call("GET_CURRENT_PED_WEAPON",{ped.lo,ped.hi,reinterpret_cast<std::uintptr_t>(&weapon),0,1})[0];
            if(!okay||!weapon)return result(false,"No current weapon");
            auto type=port_.call("GET_PED_AMMO_TYPE_FROM_WEAPON",{ped.lo,ped.hi,weapon})[0];if(!type)return result(false,"No supported current ammo type");
            if(id=="weapons.setammo")port_.call("SET_PED_AMMO_BY_TYPE",{ped.lo,ped.hi,type,static_cast<std::uint64_t>(number("weapons.ammo")),0});
            return result(true,"Weapon "+std::to_string(weapon)+" ammo "+std::to_string(port_.call("GET_PED_AMMO_BY_TYPE",{ped.lo,ped.hi,type})[0]));
        }
        if(id.rfind("vehicle.",0)==0){
            auto veh=slot_value<Entity>(port_.call("GET_VEHICLE_PED_IS_USING",{ped.lo,ped.hi,0}));if(!veh)return result(false,"Not using a vehicle");
            if(id=="vehicle.fix")port_.call("SET_VEHICLE_FIXED",{veh.lo,veh.hi});
            if(id=="vehicle.clean")port_.call("SET_VEHICLE_DIRT_LEVEL",{veh.lo,veh.hi,fslot(0)});
            if(id=="vehicle.read")return result(true,"Vehicle token "+std::to_string(port_.call("GET_ENTITY_MODEL",{veh.lo,veh.hi})[0])+" engine "+std::to_string(float_value(port_.call("GET_VEHICLE_ENGINE_HEALTH",{veh.lo,veh.hi})[0])));
            return result(true,"Vehicle action requested; effect unverified");
        }
        if(id=="world.clock")port_.call("SET_CLOCK_TIME",{static_cast<std::uint64_t>(number("world.hour")),static_cast<std::uint64_t>(number("world.minute")),0,0});
        if(id=="world.clock"||id=="world.read")return result(true,"Clock: "+std::to_string(port_.call("GET_CLOCK_HOURS",{})[0])+":"+std::to_string(port_.call("GET_CLOCK_MINUTES",{})[0]));
        if(id=="world.normal"||id=="world.speedapply"){port_.call("SET_TIME_SCALE",{fslot(id=="world.normal"?1.f:static_cast<float>(number("world.speed")))});return result(true,"Time scale requested");}
        return result(false,"Feature has no action implementation");
    }
    void held_tick() {
        if(!toggled("player.god")&&!toggled("player.autoheal")&&!toggled("wanted.never")&&!toggled("weapons.clip"))return;
        auto ped=slot_value<Entity>(port_.call("PLAYER_PED_ID",{}));if(!ped)return;
        if(toggled("player.god"))port_.call("SET_ENTITY_INVINCIBLE",{ped.lo,ped.hi,1});
        if(toggled("weapons.clip"))port_.call("SET_PED_INFINITE_AMMO_CLIP",{ped.lo,ped.hi,1});
        if(toggled("player.autoheal")){
            auto max=port_.call("GET_ENTITY_MAX_HEALTH",{ped.lo,ped.hi,0})[0];
            if(max>0&&max<=10000&&port_.call("GET_ENTITY_HEALTH",{ped.lo,ped.hi})[0]<max)port_.call("SET_ENTITY_HEALTH",{ped.lo,ped.hi,max,0,0,0,0});
        }
        if(toggled("wanted.never"))port_.call("CLEAR_PLAYER_WANTED_LEVEL",{ped.lo,ped.hi});
    }
    void advance(std::uint64_t now) {
        clock_=now;
        if(features_.active()&&!features_.read_only()&&!toggled("settings.experimental"))features_.cancel();
        const auto feature_message=features_.message();features_.advance(now);if(feature_message!=features_.message())last_=features_.message();
        if(owned_armor_.active()&&!toggled("settings.experimental"))owned_armor_.cancel();const auto armor_message=owned_armor_.message();owned_armor_.advance(now);if(armor_message!=owned_armor_.message())last_=owned_armor_.message();
        const auto profile_message=armor_profile_.message();armor_profile_.advance(now);if(profile_message!=armor_profile_.message())last_=armor_profile_.message();
        const auto previous_travel=travel_.message();travel_.advance(now);if(previous_travel!=travel_.message())last_=travel_.message();
        advance_reference(now);
        if(skin_stage_==SkinStage::Idle||now<skin_poll_at_)return;
        skin_poll_at_=now+100;
        if(!model_rebuild_lab_){finish_skin(false,"Model-rebuild lab disabled; streaming resources released; queued model changes cannot be assumed canceled");return;}
        if(!toggled("settings.experimental")){finish_skin(false,"Experimental model diagnostic stopped; resources released, queued model changes cannot be assumed canceled");return;}
        if(now>=skin_deadline_){finish_skin(false,"Timed out in "+skin_state()+"; alias remains OFF");return;}
        auto player=port_.call("GET_PLAYER_INDEX",{})[0];
        auto character=static_cast<std::uint32_t>(port_.call("VI_GET_PLAYER_CHARACTER_HASH",{player})[0]);
        if(character!=kLuciaPerschar){finish_skin(false,"Logical character changed to "+hex32(character)+"; no further model requests");return;}
        if(skin_stage_==SkinStage::WaitLuciaLoaded||skin_stage_==SkinStage::WaitMandyLoaded||skin_stage_==SkinStage::WaitJasonLoaded){
            auto key=skin_stage_==SkinStage::WaitLuciaLoaded?kLuciaModel:skin_stage_==SkinStage::WaitJasonLoaded?kJasonModel:kMandyModel;
            if(!(port_.call("HAS_MODEL_LOADED",{key})[0]&0xff))return;
            const auto verified=check_model(key);
            if(!(verified.valid&0xff)||!(verified.ped&0xff)||!(verified.loaded&0xff)){
                finish_skin(false,"Loaded-model gate refused "+model_check_text(verified)+"; no SET_PLAYER_MODEL issued for this stage");return;
            }
            port_.call("SET_PLAYER_MODEL",{player,key,skin_flag_?1ull:0ull});
            skin_stage_=key==kLuciaModel?SkinStage::WaitLuciaApplied:key==kJasonModel?SkinStage::WaitJasonApplied:SkinStage::WaitMandyApplied;
            skin_deadline_=now+30000;
            last_="Queued physical player model "+hex64(key)+" flag "+std::to_string(skin_flag_)+"; waiting for model readback";
            return;
        }
        auto ped=slot_value<Entity>(port_.call("PLAYER_PED_ID",{}));if(!ped)return;
        const auto observed=port_.call("GET_ENTITY_MODEL",{ped.lo,ped.hi})[0];
        if(skin_stage_==SkinStage::WaitLuciaApplied&&observed==kLuciaModel){
            if(!skin_wants_mandy_){finish_skin(true,"Lucia physical model readback confirmed; verify outfit / inventory");return;}
            port_.call("REQUEST_MODEL",{kMandyModel,0});requested_mandy_=true;
            skin_stage_=SkinStage::WaitMandyLoaded;skin_deadline_=now+30000;
            last_="Lucia physical model confirmed; requested Mandy resources";return;
        }
        if(skin_stage_==SkinStage::WaitMandyApplied&&observed==kMandyModel){
            const auto health=port_.call("GET_ENTITY_HEALTH",{ped.lo,ped.hi})[0];
            finish_skin(true,"Mandy physical model readback confirmed; health "+std::to_string(health)+"; visual appearance / inventory still require verification");
        }
        if(skin_stage_==SkinStage::WaitJasonApplied&&observed==kJasonModel){
            finish_skin(true,"Jason physical model readback confirmed; logical Lucia unchanged. Story switch NOT performed; actual male head/body markers and visible mesh remain unverified");
        }
    }
    const std::map<std::string,std::vector<Row>>& pages() const { return pages_; }
    void configure_features(FeatureHooks hooks){features_.configure(std::move(hooks));}
    void configure_owned_armor(OwnedArmorHooks hooks){owned_armor_.configure(std::move(hooks));}
    void configure_armor_profile(ArmorProfileHooks hooks){armor_profile_.configure(std::move(hooks));}
    void configure_user_appearance(std::function<std::optional<ActionResult>(const std::string&)> callback,
        std::function<void(const std::string&,bool)> completed={}){user_appearance_=std::move(callback);user_appearance_result_=std::move(completed);}
    std::optional<Vec3> remembered_position()const{return has_saved_?std::optional{saved_}:std::nullopt;}
    ActionResult start_queued_travel(Vec3 target,bool ground){
        if(!toggled("settings.experimental")||appearance_busy_||appearance_diagnostic_pending()||features_.active()||owned_armor_.active()||armor_profile_.held()||travel_.active())return result(false,"Queued travel requires a qualified idle player; no relocation sent");
        const bool accepted=travel_.startAt(target,clock_,ground);
        if(accepted){saved_=travel_.origin();has_saved_=true;}return result(accepted,travel_.message());
    }
    void configure_navigation(std::function<bool()> qualified){travel_.configure(std::move(qualified));}
    const ArmorProfile& armor_profile()const{return armor_profile_;}
    const OwnedArmor& owned_armor()const{return owned_armor_;}
    bool load_feature_catalogue(const std::string& text){const bool okay=features_.load(text);if(okay){for(auto& [page,rows]:pages_){(void)page;for(auto& row:rows){const auto kind=row.id=="weapons.item"?CatalogueKind::Weapon:row.id=="vehicle.item"?CatalogueKind::Vehicle:CatalogueKind::Armor;if(row.id=="weapons.item"||row.id=="vehicle.item"||row.id=="armor.item"){const auto count=features_.catalogue().count(kind);row.maximum=count?static_cast<double>(count-1):0;if(number(row.id)>row.maximum)numbers_[row.id]=0;}}}}last_=features_.message();return okay;}
    const CatalogueFeatures& features()const{return features_;}
    void cancel_features(){features_.cancel();owned_armor_.cancel();if(armor_profile_.active()||armor_profile_.held())armor_profile_.restore();}
private:
    std::function<std::optional<ActionResult>(const std::string&)> user_appearance_;
    std::function<void(const std::string&,bool)> user_appearance_result_;std::string current_user_request_;
    NativePort& port_; Research research_; Appearance appearance_; AppearanceExperiment experiment_;WardrobeModel wardrobe_;WaypointTravel travel_;CatalogueFeatures features_;OwnedArmor owned_armor_;ArmorProfile armor_profile_{port_};bool appearance_busy_{},selective_capability_{},feature_transport_busy_{};
    void refresh_wardrobe(){
        const auto* category=wardrobe_.category();const auto* item=wardrobe_.item();const auto visible=wardrobe_.visible_items();
        pages_["wardrobe"]={
            {"wardrobe.clear","Clear recognised clothing / native body",Kind::Action,{},true},
            {"wardrobe.reset","Reset captured outfit / addon-added parts",Kind::Action,{},true},
            {"wardrobe.cancel","Cancel clothing operation / drain resources"},
            {"wardrobe.report","Clothing status / catalogue coverage"},
            {"wardrobe.source","Source: scene / owned / full compatible catalog",Kind::Number,{},false,{},0,2,1},
            {"wardrobe.body","Body filter: current / female / male",Kind::Number,{},false,{},0,2,1},
            {"wardrobe.refresh","Load / refresh verified catalog"},{"wardrobe.snapshot","Capture current scene clothing snapshot"},
            {"wardrobe.previous","Previous catalog page (metadata only)"},{"wardrobe.next","Next catalog page (metadata only)"},
            {"wardrobe.category",category?"Category: "+category->label+(category->kind==WardrobeKind::Identity?" [identity protected]":category->kind==WardrobeKind::Unknown?" [unclassified]":""):"Category: no verified catalog",category?Kind::Number:Kind::Info,{},false,{},0,wardrobe_.categories().empty()?0:static_cast<double>(wardrobe_.categories().size()-1),1},
            {"wardrobe.item",item?"Item: "+item->label+(item->compatible?"":" [compatibility unverified]"):"Item: no verified item for this filter",item?Kind::Number:Kind::Info,{},false,{},0,visible.empty()?0:static_cast<double>(visible.size()-1),1},
            {"wardrobe.enabled","Category plan: KEEP / ON / REMOVE",Kind::Toggle},
            {"wardrobe.stage","Stage this clothing item"},{"wardrobe.keep","Leave this category unchanged"},
            {"wardrobe.all","Select All loaded compatible clothing"},{"wardrobe.none","Select None (known clothing categories only)"},
            {"wardrobe.preview","Preview selected item",Kind::Action,{},true},
            {"wardrobe.apply","Apply staged clothing plan",Kind::Action,{},true},
            {"wardrobe.restore","Restore four recognised captured scene garments"},{"wardrobe.capabilities","Refresh backend capabilities"},
            {"wardrobe.identity","Mandy identity: always protected",Kind::Info},
            {"wardrobe.status",wardrobe_.message(),Kind::Info}};
        auto all=std::move(pages_["wardrobe"]);auto& main=pages_["wardrobe"];main.clear();
        for(const auto* id:{"wardrobe.category","wardrobe.item","wardrobe.preview","wardrobe.clear","wardrobe.reset","wardrobe.source","wardrobe.body","wardrobe.refresh"}){
            const auto found=std::find_if(all.begin(),all.end(),[&](const Row& row){return row.id==id;});
            if(found!=all.end()){main.push_back(*found);all.erase(found);}
        }
        for(auto& row:main){
            if(row.id=="wardrobe.preview")row.label="Wear selected item";
            else if(row.id=="wardrobe.clear")row.label="Clear clothing";
            else if(row.id=="wardrobe.reset")row.label="Restore outfit";
            else if(row.id=="wardrobe.source")row.label="Source";
            else if(row.id=="wardrobe.body")row.label="Body filter";
            else if(row.id=="wardrobe.refresh")row.label="Load catalogue";
        }
        main.push_back({"wardrobe_more","More / outfit plans",Kind::Page});pages_["wardrobe_more"]=std::move(all);
        auto& report=pages_["wardrobe_report"];report={{"wardrobe_report.status",wardrobe_.message(),Kind::Info}};
        report.push_back({"wardrobe_report.unknown","Current includes unknown metadata for browsing only",Kind::Info});
        report.push_back({"wardrobe_report.gender","Male/female filters require known body tags",Kind::Info});
        for(std::size_t i=0;i<wardrobe_.summary().size();++i)report.push_back({"wardrobe_report."+std::to_string(i),wardrobe_.summary()[i],Kind::Info});
        if((page_=="wardrobe"||page_=="wardrobe_more"||page_=="wardrobe_report")&&cursor_>=pages_.at(page_).size())cursor_=pages_.at(page_).size()-1;
    }
    std::map<std::string,std::vector<Row>> pages_;
    std::map<std::string,double> numbers_; std::map<std::string,bool> toggles_;
    bool open_{},has_saved_{},model_rebuild_lab_{},npc_wardrobe_lab_{};std::string page_{"root"},last_{"Project Mandy ready; F4 opens the menu"};
    std::size_t cursor_{};Vec3 saved_{};float heading_{};int old_cap_{6};std::vector<std::string> summary_;
    static constexpr std::uint32_t kLuciaPerschar=0xd058819fu,kMandyPreset1=0xefe7506bu;
    static constexpr std::uint32_t kMandyPerschar=0x03a885e6u;
    static constexpr std::uint64_t kLuciaModel=0x6b13b6b43f959856ull,kMandyModel=0x95460bfdb3907738ull,kJasonModel=0xfbf1dae41545b75dull;
    bool has_prior_outfit_{};std::uint32_t prior_outfit_{};
    enum class SkinStage { Idle,WaitLuciaLoaded,WaitLuciaApplied,WaitMandyLoaded,WaitMandyApplied,WaitJasonLoaded,WaitJasonApplied };
    SkinStage skin_stage_{SkinStage::Idle};bool skin_wants_mandy_{},requested_lucia_{},requested_mandy_{},requested_jason_{},skin_flag_{};
    std::uint64_t clock_{},skin_poll_at_{},skin_deadline_{};
    std::string skin_result_{"not-started"},skin_report_{"No active-player rebuild yet"};
    std::vector<ModelCheck> model_checks_;
    Entity reference_{},reference_ped_{};bool reference_pending_{},reference_preexisting_{},reference_created_{},reference_forced_{};
    std::uint64_t reference_deadline_{},reference_poll_at_{};
    std::string reference_result_{"not-started"},reference_report_{"No genuine Mandy reference initialization yet"};
    ModelCheck check_model(std::uint64_t key) {
        ModelCheck c{key,port_.call("IS_MODEL_VALID",{key})[0],port_.call("IS_MODEL_A_PED",{key})[0],port_.call("HAS_MODEL_LOADED",{key})[0]};
        model_checks_.push_back(c);return c;
    }
    static std::string model_check_text(const ModelCheck& c) { return hex64(c.key)+" valid="+std::to_string(c.valid)+" directPed="+std::to_string(c.ped)+" loaded="+std::to_string(c.loaded); }
    bool reference_valid(Entity ref) {
        return ref&&(port_.call("_IS_PERSISTENT_CHARACTER_VALID",{ref.lo,ref.hi})[0]&0xff)&&
            static_cast<std::uint32_t>(port_.call("VI_GET_PERSCHAR_CHARACTER_HASH",{ref.lo,ref.hi})[0])==kMandyPerschar;
    }
    ActionResult begin_reference() {
        if(reference_pending_||skin_stage_!=SkinStage::Idle)return result(false,"Another appearance diagnostic is already pending");
        auto player=port_.call("GET_PLAYER_INDEX",{})[0];auto persona=static_cast<std::uint32_t>(port_.call("VI_GET_PLAYER_CHARACTER_HASH",{player})[0]);
        if(persona!=kLuciaPerschar)return result(false,"Mandy reference diagnostic requires logical Lucia; no persona change performed");
        reference_=slot_value<Entity>(port_.call("VI_GET_PERSISTENT_CHARACTER",{kMandyPerschar}));
        reference_preexisting_=static_cast<bool>(reference_);reference_created_=reference_forced_=false;
        if(reference_&&!reference_valid(reference_))return result(false,"Existing Mandy reference is invalid or belongs to another logical character; left untouched");
        if(!reference_){reference_=slot_value<Entity>(port_.call("_CREATE_PERSISTENT_CHARACTER",{kMandyPerschar}));reference_created_=static_cast<bool>(reference_);}
        if(reference_&&!reference_valid(reference_))return result(false,"Created persistent reference failed Mandy identity validation; no force-spawn/delete/release attempted");
        reference_ped_={};reference_pending_=true;reference_result_="pending";reference_deadline_=clock_+30000;reference_poll_at_=clock_;
        reference_report_="logical Mandy "+hex32(kMandyPerschar)+(reference_preexisting_?"; reused pre-existing persistent reference":"; no pre-existing reference; one CREATE request issued")+"; no deletion or release will be performed";
        return result(true,reference_report_);
    }
    void advance_reference(std::uint64_t now) {
        if(!reference_pending_||now<reference_poll_at_)return;
        reference_poll_at_=now+250;
        if(now>=reference_deadline_){reference_pending_=false;reference_result_="timed-out";last_="Mandy reference initialization timed out; existing/acquired references were not deleted or released";return;}
        auto player=port_.call("GET_PLAYER_INDEX",{})[0];
        if(static_cast<std::uint32_t>(port_.call("VI_GET_PLAYER_CHARACTER_HASH",{player})[0])!=kLuciaPerschar){reference_pending_=false;reference_result_="persona-changed";last_="Logical player changed; Mandy diagnostic stopped without deleting or releasing references";return;}
        if(!reference_)reference_=slot_value<Entity>(port_.call("VI_GET_PERSISTENT_CHARACTER",{kMandyPerschar}));
        if(!reference_)return;
        if(!reference_valid(reference_)){reference_pending_=false;reference_result_="invalid-reference";last_="Mandy reference identity/readiness validation failed; left untouched";return;}
        auto ped=slot_value<Entity>(port_.call("_GET_PERSCHAR_PED_INDEX",{reference_.lo,reference_.hi}));
        if(ped&&(port_.call("DOES_ENTITY_EXIST",{ped.lo,ped.hi})[0]&0xff)&&(port_.call("IS_ENTITY_A_PED",{ped.lo,ped.hi})[0]&0xff)){
            reference_ped_=ped;reference_pending_=false;reference_result_="ped-readback-confirmed";
            const auto model=port_.call("GET_ENTITY_MODEL",{ped.lo,ped.hi})[0];
            reference_report_="Mandy logical "+hex32(kMandyPerschar)+" persistent "+hex64(reference_.lo)+":"+hex64(reference_.hi)+" ped "+hex64(ped.lo)+":"+hex64(ped.hi)+" model "+hex64(model)+(reference_preexisting_?"; pre-existing reference preserved":"; acquired reference retained")+(reference_forced_?"; one force-spawn request":"; existing ped, no force-spawn");
            last_=reference_report_+"; visual identity / catalog initialization still require verification";return;
        }
        if(!reference_forced_){
            port_.call("_FORCE_SPAWN_PERSCHAR",{reference_.lo,reference_.hi});reference_forced_=true;
            last_="One force-spawn request sent to genuine Mandy reference; waiting for ped existence/readback; Lucia persona unchanged";
        }
    }
    ActionResult begin_skin(bool mandy,bool jason=false) {
        if(!model_rebuild_lab_)return result(false,"Model-rebuild research lab is disabled; no native request made");
        if(skin_stage_!=SkinStage::Idle||reference_pending_)return result(false,"Another appearance diagnostic is already pending");
        if(features_.active()||owned_armor_.active()||armor_profile_.active()||travel_.active()||appearance_busy_)return result(false,"Wait for the current appearance, inventory or travel operation before rebuilding the player");
        if(jason&&toggled("mandy.autoreapply"))return result(false,"Turn off automatic Mandy outfit reapplication before the Jason physical diagnostic");
        if(!appearance_)return result(false,"Appearance host adapter not installed");
        auto player=port_.call("GET_PLAYER_INDEX",{})[0];auto character=static_cast<std::uint32_t>(port_.call("VI_GET_PLAYER_CHARACTER_HASH",{player})[0]);
        if(character!=kLuciaPerschar)return result(false,"Skin diagnostic requires logical Lucia; current persona "+hex32(character));
        auto ped=slot_value<Entity>(port_.call("PLAYER_PED_ID",{}));if(!ped)return result(false,"No active player; wait for gameplay");
        auto stopped=appearance_(0);if(!stopped.ok)return accept(stopped);numbers_["mandy.mode"]=0;
        model_checks_.clear();
        // A known model can be absent from the live registry before REQUEST_MODEL.
        // Only the exact measured Lucia/Mandy/Jason keys enter this request-first path.
        // Native loaded/valid/direct-ped gates remain mandatory before each SET.
        for(auto key:{kLuciaModel,kMandyModel})check_model(key);
        if(jason)check_model(kJasonModel);
        auto pos=slot_value<Vec3>(port_.call("GET_ENTITY_COORDS",{ped.lo,ped.hi,1}));auto health=port_.call("GET_ENTITY_HEALTH",{ped.lo,ped.hi})[0];
        auto heading=float_value(port_.call("GET_ENTITY_HEADING",{ped.lo,ped.hi})[0]);auto old_model=port_.call("GET_ENTITY_MODEL",{ped.lo,ped.hi})[0];
        skin_report_="Before: persona "+hex32(character)+" model "+hex64(old_model)+" health "+std::to_string(health)+" "+position(pos)+" heading "+std::to_string(heading);
        skin_wants_mandy_=mandy;skin_flag_=jason?false:number("mandy.skinflag")==1;requested_lucia_=!jason;requested_mandy_=false;requested_jason_=jason;skin_result_="pending";
        skin_stage_=jason?SkinStage::WaitJasonLoaded:SkinStage::WaitLuciaLoaded;skin_deadline_=clock_+30000;skin_poll_at_=clock_;
        port_.call("REQUEST_MODEL",{jason?kJasonModel:kLuciaModel,0});
        return result(true,skin_report_+(jason?"; requested Jason physical model with existing flag0. No logical/story switch; outfit, inventory and actual male body require verification":"; queued Lucia resource request. Diagnostic may change outfit / inventory"));
    }
    void finish_skin(bool ok,std::string message) {
        if(requested_lucia_)port_.call("SET_MODEL_AS_NO_LONGER_NEEDED",{kLuciaModel});
        if(requested_mandy_)port_.call("SET_MODEL_AS_NO_LONGER_NEEDED",{kMandyModel});
        if(requested_jason_)port_.call("SET_MODEL_AS_NO_LONGER_NEEDED",{kJasonModel});
        requested_lucia_=requested_mandy_=requested_jason_=false;skin_stage_=SkinStage::Idle;skin_result_=ok?"model-readback-confirmed":"failed";
        skin_report_+="; Result: "+message;
        last_=std::move(message);
    }
    ActionResult result(bool ok,std::string message) { last_=message;if(user_appearance_result_&&!current_user_request_.empty()){auto id=std::exchange(current_user_request_,{});user_appearance_result_(id,ok);}return {ok,std::move(message)}; }
    ActionResult accept(ActionResult r) {return result(r.ok,std::move(r.message));}
    static std::string position(Vec3 p){char s[140];std::snprintf(s,sizeof(s),"Position %.2f, %.2f, %.2f",p.x,p.y,p.z);return s;}
    static std::string hex32(std::uint32_t v){char s[20];std::snprintf(s,sizeof(s),"0x%08X",v);return s;}
    static std::string hex64(std::uint64_t v){char s[24];std::snprintf(s,sizeof(s),"0x%016llX",static_cast<unsigned long long>(v));return s;}
};
}
