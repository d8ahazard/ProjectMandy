// Project Mandy - original menu, feature gates and typed native actions.
#pragma once
#include "host_abi.hpp"
#include "wardrobe_model.hpp"
#include "wardrobe_studio.hpp"
#include "hairstyles.hpp"
#include "navigation.hpp"
#include "menu_navigation.hpp"
#include "benchmark_scene.hpp"
#include "catalogue_features.hpp"
#include "owned_armor.hpp"
#include "armor_profile.hpp"
#include "trainer_cheats.hpp"
#include "location_bookmarks.hpp"
#include "world_vehicle_controls.hpp"
#include "weather_types.hpp"
#include "classic_cheats.hpp"
#include "live_wallet.hpp"
#include "heat_records.hpp"
#include "story_stats.hpp"
#include "mission_scripts.hpp"
#include "timed_weather.hpp"
#include "vehicle_mods.hpp"
#include "sandbox_motion.hpp"
#include "user_models.hpp"
#include "replacement_profile.hpp"
#include "body_shape.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <map>
#include <sstream>
#include <string>
#include <tuple>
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
struct PlayerHealthSnapshot {
    Entity actor{};
    std::uint64_t current{},maximum{},observed_ms{},revision{};
    bool available{},maximum_available{};
};
struct ModelCheck { std::uint64_t key{},valid{},ped{},loaded{}; };
class Trainer {
public:
    using MenuRow=Row;
    using Research = std::function<ActionResult(const std::string&, int)>;
    using Appearance = std::function<ActionResult(int)>;
    using AppearanceExperiment = std::function<ActionResult(const std::string&)>;
    explicit Trainer(NativePort& port, Research research={}, Appearance appearance={}, AppearanceExperiment experiment={}, WardrobeModel::Backend wardrobe_backend={})
        : port_(port), research_(std::move(research)), appearance_(std::move(appearance)), experiment_(std::move(experiment)), wardrobe_(std::move(wardrobe_backend)), travel_(port), features_(port), owned_armor_(port) {
        pages_ = {
            {"root", {{"character","Character / Mandy",Kind::Page},{"player","Player",Kind::Page},
                {"behavior","Character behavior",Kind::Page},{"weapons","Weapons / ammo",Kind::Page},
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
            {"wanted", {{"wanted.current","Current wanted level",Kind::Info},
                {"wanted.level","Wanted level",Kind::Number,{},false,{},0,6,1},
                {"wanted.set","Apply wanted level",Kind::Action},
                {"wanted.transfer","Transfer Heat",Kind::Action},
                {"wanted.mark","Make nearest NPC wanted",Kind::Action},
                {"wanted.five","Nearest NPC - 5 stars",Kind::Action},
                {"wanted.nearby","Nearby NPCs - 5 stars",Kind::Action},
                {"wanted.rogue","Rogue responders - 5 stars",Kind::Action},
                {"wanted.crossfire","Police and military free-for-all",Kind::Action},
                {"wanted.resist","Wanted NPCs fight police",Kind::Action},
                {"wanted.responders","All police and military - 5 stars",Kind::Action},
                {"wanted.patrol","Patrol model - 5 stars",Kind::Action},
                {"wanted.clear","Clear wanted level and search",Kind::Action,{"PLAYER_PED_ID","CLEAR_PLAYER_WANTED_LEVEL","GET_PLAYER_WANTED_LEVEL"}},
                {"wanted.cap","Maximum wanted level",Kind::Number,{"SET_MAX_WANTED_LEVEL","GET_MAX_WANTED_LEVEL"},false,{},0,6,1},
                {"wanted.apply","Apply maximum wanted level",Kind::Action,{"SET_MAX_WANTED_LEVEL","GET_MAX_WANTED_LEVEL"}},
                {"wanted.never","Never wanted",Kind::Toggle,{"PLAYER_PED_ID","CLEAR_PLAYER_WANTED_LEVEL","GET_PLAYER_WANTED_LEVEL"}},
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
                {"weapons.read","Read current / requested weapon",Kind::Action,{"PLAYER_PED_ID","GET_CURRENT_PED_WEAPON"}},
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
                {"teleport.reticle","Teleport to reticle",Kind::Action,{},true},
                {"teleport.save","Remember current position",Kind::Action,{"PLAYER_PED_ID","GET_ENTITY_COORDS","GET_ENTITY_HEADING"}},
                {"teleport.restore","Return to remembered position",Kind::Action,{"PLAYER_PED_ID","SET_ENTITY_COORDS","GET_ENTITY_COORDS"},true},
                {"teleport.x","Target X",Kind::Number,{},false,{},-99999,99999,1},
                {"teleport.y","Target Y",Kind::Number,{},false,{},-99999,99999,1},
                {"teleport.z","Target Z",Kind::Number,{},false,{},-9999,9999,1},
                {"teleport.apply","Move to target XYZ",Kind::Action,{"PLAYER_PED_ID","SET_ENTITY_COORDS","GET_ENTITY_COORDS"},true},
                {"teleport.applyground","Move to ground at target XY",Kind::Action,{"PLAYER_PED_ID","GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD","SET_ENTITY_COORDS"},true},
                {"teleport.note","XYZ preserves requested Z; travel awaits collision and settled readback",Kind::Info}}},
            {"vehicle", {{"vehicle.read","Read current vehicle",Kind::Action,{"PLAYER_PED_ID","GET_VEHICLE_PED_IS_USING","GET_ENTITY_MODEL","GET_VEHICLE_ENGINE_HEALTH"}},
                {"vehicle.fix","Repair current vehicle",Kind::Action,{"PLAYER_PED_ID","GET_VEHICLE_PED_IS_USING","SET_VEHICLE_FIXED"},true},
                {"vehicle.clean","Clean current vehicle",Kind::Action,{"PLAYER_PED_ID","GET_VEHICLE_PED_IS_USING","SET_VEHICLE_DIRT_LEVEL"},true},
                {"vehicle.item","Full64 vehicle catalogue entry",Kind::Number,{},false,{},0,0,1},
                {"vehicle.spawn","Spawn selected vehicle 10m ahead",Kind::Action,{},true},
                {"vehicle.enter","Enter last spawned vehicle",Kind::Action,{},true},
                {"vehicle.status","Read creation status"},
                {"vehicle.cancel","Stop creation / drain submitted task"},
                {"vehicle.mods","Customize vehicle",Kind::Page}}},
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
                {"story","Story stats",Kind::Page},
                {"progress.ownership","Vehicle / property ownership",Kind::Info,{},false,"Needs verified ownership graph"}}},
            {"saves", {{"save.snapshot","Capture committed save snapshot"},{"save.inspect","Inspect current snapshot"},
                {"save.health","Saved health target",Kind::Number,{},false,{},1,250,10},
                {"save.edithealth","Stage saved health edit"},
                {"save.owner","Money / ammo owner (0 Lucia / 1 Jason)",Kind::Number,{},false,{},0,1,1},
                {"save.account","Account (0 cash / 1 checking / 2 savings)",Kind::Number,{},false,{},0,2,1},
                {"save.money","Money target (engine limits still apply)",Kind::Number,{},false,{},0,999999999,100},
                {"save.editmoney","Stage money edit (applies on reload)"},
                {"save.ammo_index","Ammo record index (from inspection)",Kind::Number,{},false,{},0,63,1},
                {"save.ammo","Saved ammo target",Kind::Number,{},false,{},0,9999,10},
                {"save.editammo","Stage selected ammo record edit"},
                {"save.outfit.costume_party","Add Costume Party to Jason's saved outfits"},
                {"save.outfit.colossus","Add Colossus to Lucia's saved outfits"},
                {"save.review","Review last save-worker response"},
                {"save.apply","Apply staged edit ON RELOAD"},
                {"save.persistence","New game-written save reload issue: unresolved",Kind::Info}}},
            {"diagnostics", {{"settings.experimental","Allow experimental live actions",Kind::Toggle},
                {"diagnostics.probe","Read player / wanted / position",Kind::Action,{"PLAYER_PED_ID","GET_ENTITY_COORDS","GET_ENTITY_HEALTH","GET_MAX_WANTED_LEVEL"}},
                {"diagnostics.capabilities","Log available native capabilities"},
                {"diagnostics.status","Transport status / last response",Kind::Info},
                {"benchmark.capture","Capture benchmark pose and camera readback"},
                {"benchmark.return","Return benchmark position / heading (camera manual)",Kind::Action,{},true},
                {"benchmark.check","Check benchmark pose / camera differences"},
                {"benchmark.cancel","Cancel benchmark return"},
                {"benchmark.import","Load private benchmark reference"},
                {"benchmark.export","Export private benchmark reference"},
                {"diagnostics.note","Accepted native call is not gameplay proof",Kind::Info}}},
            {"about", {{"about.version","Project Mandy 0.1.0 local preview",Kind::Info},
                {"about.host","Independent addon; renderer stays with the host",Kind::Info},
                {"about.scope","Offline story mode / supported game builds",Kind::Info},
                {"about.controls","F4 menu; arrows adjust; Enter applies; Back returns",Kind::Info},
                {"about.release","No global Mandy or persistent-edit claim yet",Kind::Info},
                {"about.credits.bodyshape","Body shape: method by Modmee, built on KLVS and Z-ROX",Kind::Info},
                {"about.credits.bodynames","Body control names: SixNG by holdmysocks; port via Kerosene",Kind::Info}}}
        };
        pages_["inspection"]={{"inspection.empty","No save-worker response yet",Kind::Info}};
        numbers_={{"npc.scope",0},{"npc.stars",5},{"npc.intensity",2},{"player.health",200},{"wanted.cap",6},{"wanted.level",0},{"weapons.ammo",100},{"teleport.x",0},{"teleport.y",0},{"teleport.z",0},
                  {"world.hour",12},{"world.minute",0},{"world.speed",1},{"save.health",200},{"save.owner",0},{"save.account",0},
                  {"save.money",10000},{"save.ammo_index",0},{"save.ammo",100},{"mandy.mode",1},{"mandy.skinflag",0}};
        wardrobe_.set_source(WardrobeSource::FullCompatibleCatalog);wardrobe_.automatic_catalog(true);
        refresh_wardrobe();
        // Keep the everyday menu small. Diagnostic action IDs remain callable
        // and live on a separate page rather than crowding character controls.
        pages_["character_lab"]=std::move(pages_["character"]);
        pages_["replacement.models"]={{"replacement.choose.mandy","Mandy",Kind::Action,{},true},{"replacement.choose.vicki","Vicki",Kind::Action,{},true},{"replacement.choose.lucia","Restore Lucia",Kind::Action,{},true}};
        pages_["character"]={{"replacement.models","Lucia appearance",Kind::Page},
            {"mandy.autoreapply","Preserve Look",Kind::Toggle,{},true},
            {"character_lab","Advanced / diagnostics",Kind::Page}};
        for(const auto& row:pages_["player"])if(row.id!="armor"&&row.id!="player.flight")pages_["character"].push_back(row);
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
            {"teleport.bookmarks","Saved places",Kind::Page},
            {"teleport_coords","Coordinates / advanced",Kind::Page},
            {"teleport.casino","Casino / advanced",Kind::Page}};
        pages_["tools.live_tests"]={{"character.playas","Test player models",Kind::Page},{"player.model.status","Read model-switch result",Kind::Action},{"player.model.attacks","Restore model attack loadout",Kind::Action,{},true},{"player.model.continue","Continue accepted model change",Kind::Action,{},true},{"player.model.recover","Reconcile model cleanup",Kind::Action},{"tests.spawn.target","Create a test target in view",Kind::Action,{},true},{"tests.flight.toggle","Start or end Neo flight now",Kind::Action,{},true},{"sandbox.observe","Read player, target and camera",Kind::Action},{"sandbox.telekinesis","Telekinesis controls",Kind::Page},{"sandbox.stop","Release owned powers / stop",Kind::Action},{"teleport_coords","Travel test coordinates",Kind::Page},{"teleport.unfreeze","Recover player freeze",Kind::Action,{},true},{"vehicle","Vehicle controls",Kind::Page},{"tests.note","Explicit actions only; results are logged, and pending actions are never resent",Kind::Info}};
        refresh_bookmarks();
        pages_["teleport.casino"]={
            {"teleport.casino.capture","Set current roof as casino marker",Kind::Action,{"PLAYER_PED_ID","GET_ENTITY_COORDS"}},
            {"teleport.casino.approach","Find nearby lower ground (unavailable)",Kind::Action,{"PLAYER_PED_ID","GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD"},true,"Disabled after live travel stall; no relocation will be sent"},
            {"teleport.casino.inside","Try floor below roof (unavailable)",Kind::Action,{"PLAYER_PED_ID","GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD"},true,"Disabled after live travel stall; no relocation will be sent"},
            {"teleport.casino.roof","Return to casino roof",Kind::Action,{"PLAYER_PED_ID","SET_ENTITY_COORDS"},true},
            {"teleport.casino.note","Experimental floor search; does not unlock doors or prove an interior",Kind::Info}};
        pages_["root"]={{"character","Character",Kind::Page},{"wardrobe","Wardrobe",Kind::Page},
            {"weapons","Weapons & Armor",Kind::Page},
            {"vehicle","Vehicles",Kind::Page},{"teleport","Teleport",Kind::Page},
            {"world","World",Kind::Page},{"behavior","Character behavior",Kind::Page},{"tools","Tools",Kind::Page}};
        pages_["tools"]={{"tools.live_tests","Live Tests",Kind::Page},{"diagnostics","Settings & diagnostics",Kind::Page},
            {"saves","Save tools (experimental)",Kind::Page},{"progress","Progress research",Kind::Page},
            {"about","About Project Mandy",Kind::Page}};
        pages_["player"].erase(std::remove_if(pages_["player"].begin(),pages_["player"].end(),[](const Row& r){return r.id=="armor"||r.id=="player.flight";}),pages_["player"].end());
        pages_["weapons"].insert(pages_["weapons"].begin(),{"armor","Body armor",Kind::Page});
        auto& weapons=pages_["weapons"];
        const auto replacement=std::find_if(weapons.begin(),weapons.end(),[](const Row& r){return r.id=="weapons.replace";});
        if(replacement!=weapons.end()){pages_["weapons.advanced"].push_back(*replacement);weapons.erase(replacement);}
        for(const auto* id:{"weapons.giveall","weapons.cancel","weapons.status","weapons.audit"}){
            const auto found=std::find_if(weapons.begin(),weapons.end(),[&](const Row& r){return r.id==id;});
            if(found!=weapons.end()){pages_["weapons.advanced"].push_back(*found);weapons.erase(found);}
        }
        weapons.push_back({"weapons.identify","Find weapon I am holding"});
        weapons.push_back({"weapons.details","Selected weapon details"});
        auto& advanced_weapons=pages_["weapons.advanced"];
        advanced_weapons.insert(advanced_weapons.begin(),{"weapons.item","All catalogue entries",Kind::Number,{},false,{},0,0,1});
        advanced_weapons.insert(advanced_weapons.begin(),{"weapons.unidentified","Unidentified (Advanced)",Kind::Page});
        for(const auto* id:{"weapons.give","weapons.equip","weapons.selectedammo","weapons.setselectedammo"}){
            const auto found=std::find_if(weapons.begin(),weapons.end(),[&](const Row& r){return r.id==id;});
            if(found!=weapons.end())advanced_weapons.push_back(*found);
        }
        pages_["weapons.unidentified"]={{"weapons.unidentified.empty","Load a catalogue to inspect unidentified entries",Kind::Info}};
        auto& character=pages_["character"];
        std::erase_if(character,[](const Row& r){return r.id=="wardrobe"||r.id=="mandy.probe"||r.id=="mandy.persistrecover";});
        pages_["character_lab"].push_back({"mandy.persistrecover","Retry pending cleanup"});
        pages_["character_lab"].push_back({"mandy.probe","Character details",Kind::Action,{"GET_PLAYER_INDEX","VI_GET_PLAYER_CHARACTER_HASH","_GET_PERSCHAR_OUTFIT","PLAYER_PED_ID","GET_ENTITY_MODEL"}});
        for(auto& [page,items]:pages_){(void)page;for(auto& item:items){
            if(item.id=="mandy.preview")item.label="Replace with Mandy; preserve clothes";
            if(item.id=="mandy.keepclothes")item.label="Use Mandy, keep my clothes";
            if(item.id=="mandy.autoreapply")item.label="Preserve Look";
            if(item.id=="mandy.persiststatus")item.label="Selection details";
            if(item.id=="vehicle.item")item.label="Vehicle";
            if(item.id=="weapons.item")item.label="Weapon";
            if(item.id=="armor.item")item.label="Armor garment";
            if(item.id=="about.version")item.label="ProjectMandy 0.1.0-preview.1";
        }}
        pages_["weapons.controls"]=pages_["weapons"];pages_["vehicle.controls"]=pages_["vehicle"];
        refresh_feature_pages();
        pages_["legacy.routes"]={{"player","Player",Kind::Page},
            {"replacement.model","Replace Model",Kind::Number,{},true,{},0,1,1},
            {"mandy.preview","Full Mandy outfit (changes clothes)",Kind::Action,{},true},
            {"replacement.preserve.vicki","Replace Vicki while preserving clothes",Kind::Action,{},true},
            {"replacement.resolve","Enable replacement persistence",Kind::Action,{},true},
            {"replacement.off","Disable replacement persistence",Kind::Action},
            {"mandy.keepclothes","Use Mandy with current clothes",Kind::Action,{},true},
            {"mandy.persiststatus","Selection details",Kind::Action}};
        pages_["character_lab"].push_back({"mandy.persiststatus","Appearance details",Kind::Action});
        pages_["character_lab"].push_back({"mandy.preview","Full Mandy outfit (changes clothes)",Kind::Action,{},true});
        pages_["character_lab"].push_back({"replacement.vicki","Full Vicki outfit (changes clothes)",Kind::Action,{},true});
        pages_["character.full"]=pages_["character"];
        pages_["character"].push_back({"player.repair","Clean blood",Kind::Action,{"PLAYER_PED_ID","CLEAR_PED_BLOOD_DAMAGE"},true});
        pages_["character.full"].push_back(pages_["character"].back());
        pages_["world"].push_back({"world.weather.types","Set weather",Kind::Page});
        pages_["world"].push_back({"world.weather.keep","Keep this weather",Kind::Toggle,{"_SET_WEATHER_TYPE_FROZEN"},true});
        pages_["world"].push_back({"world.weather.random","Random story weather",Kind::Action,{"SET_RANDOM_WEATHER_TYPE"},true});
        pages_["world"].push_back({"world.weather.reset","Resume natural weather",Kind::Action,{"CLEAR_OVERRIDE_WEATHER","CLEAR_WEATHER_TYPE_PERSIST"},true});
        pages_["tools"].push_back({"tools.cheats","Built-in cheat registry",Kind::Info,{},false,"No qualified built-in cheat-unlock registry or reversible setter is available; trainer actions are separate"});
        pages_["character"].push_back({"player.stamina","Unlimited stamina",Kind::Toggle,{},true});
        for(auto& row:pages_["weapons.advanced"])if(row.id=="weapons.clip")row.label="No reload";
        pages_["weapons.advanced"].push_back({"weapons.auditbind","Bind validation to audited player"});
        pages_["weapons.advanced"].push_back({"weapons.auditunbind","End weapon validation"});
        pages_["armor.more"]=pages_["armor"];
        pages_["armor"]={{"armor.equip","Equip body armor",Kind::Action,{},true},{"armor.fill","Repair body armor",Kind::Action,{},true},{"armor.clothing","Armor appearance",Kind::Page},{"armor.more","Details / advanced",Kind::Page}};
        std::erase_if(pages_["world"],[](const Row& row){return row.id=="world.weather";});
        const std::map<std::string,std::string> labels{{"player.health","Health target"},{"player.sethealth","Apply health"},{"player.heal","Heal"},{"player.read","Character details"},
            {"wanted.cap","Maximum wanted level"},{"wanted.apply","Apply wanted limit"},{"wanted.read","Wanted details"},{"weapons.ammo","Ammunition target"},
            {"weapons.give","Give selected weapon"},{"weapons.giveall","Give all weapons"},{"weapons.equip","Equip selected weapon"},{"weapons.audit","Inspect current inventory"},
            {"weapons.read","Current weapon details"},{"weapons.setammo","Refill current ammunition"},{"weapons.setselectedammo","Refill selected ammunition"},
            {"weapons.cancel","Cancel weapon action"},{"weapons.status","Weapon action status"},{"vehicle.item","Vehicle selection"},{"vehicle.fix","Repair vehicle"},{"vehicle.clean","Clean vehicle"},
            {"vehicle.enter","Enter spawned vehicle"},{"vehicle.status","Vehicle action status"},{"vehicle.cancel","Cancel vehicle action"},{"world.clock","Apply time"},{"world.read","Clock details"},
            {"world.speedapply","Apply game speed"},{"world.normal","Normal game speed"},{"tools.cheats","Built-in game cheats"},{"teleport.cancel","Cancel travel"},
            {"armor.read","Armor protection details"},{"armor.status","Armor action status"},{"armor.profilestatus","Armor profile details"},{"wardrobe_more","Advanced"}};
        for(auto& [page,items]:pages_){(void)page;for(auto& row:items)if(const auto found=labels.find(row.id);found!=labels.end())row.label=found->second;}
        add_world_vehicle_pages();refresh_vehicle_mods();
        pages_["character"].push_back({"sandbox","Movement & camera",Kind::Page});
        pages_["sandbox"]={{"sandbox.noclip","No-clip",Kind::Toggle,{},true},{"sandbox.free_camera","Free camera",Kind::Toggle,{},true},
            {"sandbox.speed","Move speed (m/s)",Kind::Number,{},true,{},1,100,1},{"sandbox.fov","Camera field of view",Kind::Number,{},true,{},15,110,5},
            {"sandbox.stop","Stop & restore controls"},{"sandbox.recover","Check pending cleanup"},
            {"sandbox.observe","Observe physics (read-only)"},
            {"sandbox.keys","WASD move · Q/E down/up · Arrows look · Shift fast · Ctrl slow",Kind::Info}};
        numbers_["sandbox.speed"]=10;numbers_["sandbox.fov"]=50;
        pages_["world"].push_back({"sandbox.telekinesis","Telekinesis",Kind::Page});
        pages_["sandbox.telekinesis"]={{"sandbox.armed","Equip powers (F2 / L3+R3)",Kind::Toggle},
            {"sandbox.hold","Grab aimed target (O / A)",Kind::Action,{},true},
            {"sandbox.release","Drop held target (O / A)"},{"sandbox.pull","Pull close (N)",Kind::Action,{},true},
            {"sandbox.distance","Hold distance (m)",Kind::Number,{},false,{},telekinesis_min_distance_metres,telekinesis_range_metres,.5},
            {"sandbox.throw_speed","Throw speed (m/s)",Kind::Number,{},false,{},1,50,1},
            {"sandbox.throw","Throw held target (U / X)",Kind::Action,{},true},
            {"sandbox.blast","Force blast (B or U / X when empty)",Kind::Action,{},true},
            {"sandbox.slam","Force slam",Kind::Action,{},true},
            {"sandbox.lightning","Lightning strike",Kind::Action,{},true},
            {"sandbox.stop","Stop & restore controls"},{"sandbox.recover","Check pending cleanup"},
            {"sandbox.telek_keys","On-screen hints show the button that fires each power.",Kind::Info},
            {"sandbox.hints","Control hints",Kind::Page},
            {"sandbox.gestures","Power gestures",Kind::Page},
            {"sandbox.keyboard","Keyboard controls",Kind::Page}};
        pages_["sandbox.hints"]=control_hint_settings();
        pages_["sandbox.gestures"]={{"gesture.enabled","Arm gestures with powers",Kind::Toggle},{"gesture.test","Play the blast gesture now"},{"gesture.test_slam","Play the slam gesture now"},
            {"gesture.ms","Gesture length (ms)",Kind::Number,{},false,{},100,2000,50},{"gesture.blend_in","Blend in (ms)",Kind::Number,{},false,{},0,1000,20},
            {"gesture.blend_out","Blend out (ms)",Kind::Number,{},false,{},0,1500,20},{"gesture.reach","Blast reach (m)",Kind::Number,{},false,{},1,20,.5},
            {"gesture.mode","Target: 0 world point, 1 relative to player",Kind::Number,{},false,{},0,1,1},{"gesture.flags","IK flags (experimental)",Kind::Number,{},false,{},0,255,1}};
        toggles_["gesture.enabled"]=true;numbers_["gesture.ms"]=450;numbers_["gesture.blend_in"]=120;numbers_["gesture.blend_out"]=300;numbers_["gesture.reach"]=6;
        pages_["sandbox.keyboard"]={{"sandbox.key.grab","Grab / drop"},{"sandbox.key.throw","Throw / force blast"},{"sandbox.key.pull","Pull closer"},
            {"sandbox.key.near","Move closer"},{"sandbox.key.far","Move farther"},{"sandbox.key.teleport","Teleport"},{"sandbox.key.dash","Air dash"},
            {"sandbox.key.slam","Force slam"},{"sandbox.key.push","Force push"},{"sandbox.key.equip","Equip / holster"},{"sandbox.key.charge","Animal charge"},{"sandbox.key.lightning","Lightning strike"}};
        pages_["diagnostics"].push_back({"sandbox.shortcuts","Enable telekinesis controls",Kind::Toggle});
        numbers_["sandbox.distance"]=8;numbers_["sandbox.throw_speed"]=20;toggles_["sandbox.shortcuts"]=true;
        pages_["character"].push_back({"player.super_jump","Super jump",Kind::Toggle,{},true});
        pages_["character"].push_back({"player.super_jump_speed","Super jump launch speed (m/s)",Kind::Number,{},false,{},8,30,1});numbers_["player.super_jump_speed"]=20;
        pages_["character"].push_back({"player.super_jump_hold","Climb limit in seconds (-1 until release)",Kind::Number,{},false,{},-1,10,1});numbers_["player.super_jump_hold"]=-1;
        pages_["character"].push_back({"player.super_jump_forward","Super jump forward push (m/s)",Kind::Number,{},false,{},0,15,1});numbers_["player.super_jump_forward"]=5;
        pages_["character"].push_back({"player.super_jump_launch","Super jump launch: 0 lift, 1 task, 2 speed, 3 clear, 4 impulse",Kind::Number,{},false,{},0,4,1});numbers_["player.super_jump_launch"]=0;
        pages_["character"].push_back({"player.super_jump_float","Float while holding jump",Kind::Toggle});toggles_["player.super_jump_float"]=true;
        pages_["character"].push_back({"player.super_jump_high","High jump (rare crash risk)",Kind::Toggle});toggles_["player.super_jump_high"]=true;
        pages_["character"].push_back({"player.neo_flight","Neo flight (double press jump in the air)",Kind::Toggle});toggles_["player.neo_flight"]=true;
        pages_["character"].push_back({"player.flight_speed","Flight speed (m/s)",Kind::Number,{},false,{},4,60,2});numbers_["player.flight_speed"]=18;
        pages_["character"].push_back({"player.flight_mode","Flight pose (4 relaxed, 3 lean, 2 dive, 1 normal, 0 velocity)",Kind::Number,{},false,{},0,4,1});numbers_["player.flight_mode"]=4;
        pages_["character"].push_back({"player.air_dash","Air dash",Kind::Toggle,{},true});
        pages_["character"].push_back({"player.air_dash_count","Air dashes per jump",Kind::Number,{},false,{},1,10,1});numbers_["player.air_dash_count"]=5;
        pages_["character"].push_back({"player.air_steering","Air steering",Kind::Toggle,{},true});
        pages_["character"].push_back({"player.refill_stamina","Refill stamina",Kind::Action,{},true});
        pages_["vehicle.controls"].push_back({"vehicle.hop","Jump vehicle",Kind::Action,{},true});
        pages_["character"].push_back({"character.playas","Change model",Kind::Page});
        pages_["character.playas"]={{"player.model.unavailable","Player-model switching is not configured",Kind::Info}};
        pages_["world"].push_back({"world.spawn","Spawn entities",Kind::Page});pages_["world.spawn"]={{"world.spawn.empty","Add a private user_models.json before launch",Kind::Info}};
        organize_everyday_pages();
        add_body_shape_pages();
        pages_["character.full"]=pages_["character"];
        reconcile_navigation();
    }
    Trainer(const Trainer&)=delete;Trainer& operator=(const Trainer&)=delete;
    Trainer(Trainer&&)=delete;Trainer& operator=(Trainer&&)=delete;
    void update_clock_qualification(bool verified){clock_qualified_=verified;if(!verified)timed_weather_.stop();}
    void update_control_qualification(bool damage,bool weather){damage_qualified_=damage;weather_qualified_=weather;if(!weather)timed_weather_.stop();}
    void update_weather_type_qualification(bool type,bool freeze){weather_type_qualified_=type;weather_freeze_qualified_=freeze;}
    void update_classic_qualification(ClassicCheatProfile profile){classic_.update(profile);}
    const ClassicCheats& classic()const{return classic_;}
    void configure_body_shape(BodyShape* body){body_shape_=body;}
    bool editing_amount()const{return editing_amount_;}
    void amount_input(std::string_view digits,bool submitted,bool cancelled){
        if(!editing_amount_)return;
        if(cancelled||!open_||page_!="money"){
            editing_amount_=false;last_="Amount unchanged";return;
        }
        if(!submitted){last_="Type whole dollars: $"+std::string(digits);return;}
        editing_amount_=false;
        if(!live_money_.select_custom(digits)){
            last_="Enter digits from 1 to 2000000000. Amount unchanged.";return;
        }
        last_=wallet_money(live_money_.selected(0))+" selected. Choose a money action to apply it.";
    }
    LiveMoney& live_money(){return live_money_;}
    LiveHeat& live_heat(){return live_heat_;}
    std::optional<bool> damage_allowed(){
        if(!damage_qualified_||!port_.checked_calls_available())return {};
        const auto player=port_.checked_call("PLAYER_PED_ID",{});
        const auto ped=slot_value<Entity>(player.values);
        if(player.state!=NativeCallState::Returned||!ped)return {};
        const auto value=port_.checked_call("GET_ENTITY_CAN_BE_DAMAGED",{ped.lo,ped.hi});
        if(value.state!=NativeCallState::Returned)return {};
        return (value.values[0]&255)!=0;
    }
    void update_story_qualification(StoryQualification q){story_.qualify(q);}
    void configure_story_memory(StoryMemory memory){
        mission_memory_=memory;missions_={};timed_weather_.stop();story_.configure(std::move(memory));
    }
    void configure_mission_scripts(std::string_view text,std::function<bool()> ready){
        story_.stop_locks();timed_weather_.stop();missions_.configure(mission_memory_,text,std::move(ready));
    }
    void update_vehicle_mods_qualification(VehicleModsQualification q){vehicle_mods_.qualify(q);}
    void configure_vehicle_mods(VehicleModsHost host,std::function<bool(std::uint64_t,void*,std::size_t)> read){vehicle_mods_.configure(std::move(host),std::move(read));}
    const std::vector<std::string>& details_lines()const{return details_lines_;}
    ActionResult details_selected(){
        if(rows().empty())return result(false,"No selection");const auto& row=rows()[cursor_];details_lines_={row.label,row_description(row)};
        if(row.id.starts_with("weapons.select.")||row.id.starts_with("vehicle.select.")){
            const auto kind=row.id.starts_with("weapons.select.")?CatalogueKind::Weapon:CatalogueKind::Vehicle;
            for(const auto* entry:features_.catalogue().entries(kind))if(catalog_action(kind,*entry)==row.id){details_lines_.push_back("Category: "+entry->category);details_lines_.push_back("Name: "+entry->label_basis);details_lines_.push_back("Key: "+hex64(entry->key));if(!entry->category_basis.empty())details_lines_.push_back(entry->category_basis);break;}
        }else if(row.id.starts_with("wardrobe.pick.")){
            const auto group=wardrobe_variant_group(row.id);if(!group.empty()){const auto* item=group[variant_index()];details_lines_.push_back("State: "+hex32(item->state));details_lines_.push_back(item->ownership_known?(item->owned?"Ownership verified":"Not owned"):"Ownership unknown; index presence does not prove ownership");}
        }
        const auto why=blocked(row);if(!why.empty())details_lines_.push_back(why);return result(true,"Item details; close to continue");
    }
    bool open() const { return open_; }
    const PlayerHealthSnapshot& health_snapshot() const { return health_snapshot_; }
    bool health_observation_matches(Entity actor,const std::string& low,const std::string& high,const std::string& revision) const {
        return actor&&health_snapshot_.available&&health_snapshot_.actor.lo==actor.lo&&health_snapshot_.actor.hi==actor.hi
            &&low==std::to_string(actor.lo)&&high==std::to_string(actor.hi)&&revision==std::to_string(health_snapshot_.revision);
    }
    const std::string& page() const { return page_; }
    const MenuNavigation& navigation()const{return menu_navigation_;}
    std::vector<MenuNavigation::Frame> navigation_frames()const{auto frames=menu_navigation_.parents();frames.push_back(menu_navigation_.current());return frames;}
    std::vector<std::string> breadcrumb_pages()const{std::vector<std::string> pages;for(const auto& frame:menu_navigation_.parents())pages.push_back(frame.page);pages.push_back(page_);return pages;}
    void set_menu_viewport(std::optional<std::size_t> first){menu_navigation_.current().first_visible=first;reconcile_navigation();}
    std::string page_title() const {return page_title(page_);}
    std::string page_title(const std::string& page) const {
        if(const auto title=presentation_titles_.find(page);title!=presentation_titles_.end())return title->second;
        if(page=="sandbox")return "Movement & camera";
        if(page=="sandbox.telekinesis")return "Telekinesis";
        if(page=="sandbox.keyboard")return "Keyboard controls";
        if(page=="sandbox.hints")return "Control hints";
        if(page=="sandbox.gestures")return "Power gestures";
        if(page=="character.playas")return "Change model";
        if(const auto title=player_model_titles_.find(page);title!=player_model_titles_.end())return title->second;
        if(page=="world.spawn")return "Spawn entities";
        if(page=="tools.live_tests")return "Live Tests";
        if(page=="vehicle.controls")return "Current vehicle";
        if(page=="vehicle.controls.doors")return "Doors & locks";
        if(page=="vehicle.controls.lights")return "Lights";
        if(page=="vehicle.controls.motion")return "Driving & gravity";
        if(page=="world.controls.population")return "Population";
        if(page=="teleport.bookmarks")return "Saved places";
        if(page.starts_with("teleport.bookmark."))return "Saved place "+page.substr(18);
        if(const auto found=feature_titles_.find(page);found!=feature_titles_.end())return found->second;
        if(page=="wardrobe.clear.menu")return "Clear clothing";
        if(page=="replacement.models")return "Lucia appearance";
        if(const auto found=wardrobe_titles_.find(page);found!=wardrobe_titles_.end())return "Wardrobe / "+found->second;
        static const std::map<std::string,std::string> titles={{"root","Make it yours"},{"character","Character"},{"wardrobe","Wardrobe"},{"player","Player"},{"weapons","Weapons & Armor"},{"vehicle","Vehicles"},{"teleport","Teleport"},{"world","World"},{"tools","Tools"},{"character_lab","Character / Advanced"},{"diagnostics","Settings & diagnostics"},{"teleport_coords","Teleport / Coordinates"},{"teleport.casino","Casino / Advanced"},{"wanted","Wanted & heat"},{"saves","Save tools / Experimental"},{"progress","Progress / Research"},{"armor","Body armor"},{"about","About ProjectMandy"}};
        const auto at=titles.find(page);return at==titles.end()?"Details":at->second;
    }
    std::size_t cursor() const { return cursor_; }
    const std::string& last() const { return last_; }
    const std::vector<Row>& rows() const { return pages_.at(page_); }
    // Called only by the script-thread publisher. Native UI readers consume
    // its immutable copy; they never navigate or mutate this Trainer.
    void prepare_menu_snapshot(){if(wardrobe_dirty_&&(!wardrobe_.browse_preparing()||wardrobe_.browse_ready()))refresh_wardrobe();}
    const auto& menu_pages()const{return pages_;}
    const std::vector<Row>& rows(const std::string& page)const{static const std::vector<Row> empty;const auto found=pages_.find(page);return found==pages_.end()?empty:found->second;}
    void set_restored_lucia(bool value){restored_lucia_=value;}
    bool activate_on_enter(const Row& row)const{return row.kind==Kind::Action||row.kind==Kind::Toggle||(row.kind==Kind::Number&&row.id=="replacement.model");}
    std::size_t page_cursor(const std::string& page)const{
        if(page==page_)return cursor_;
        const auto& parents=menu_navigation_.parents();
        for(auto it=parents.rbegin();it!=parents.rend();++it)if(it->page==page)return it->cursor;
        return 0;
    }
    const std::vector<std::string>& summary() const { return summary_; }
    const std::vector<ModelCheck>& model_checks() const { return model_checks_; }
    WardrobeModel& wardrobe() {return wardrobe_;}
    const WardrobeModel& wardrobe() const {return wardrobe_;}
    WardrobeResult install_prepared_wardrobe(WardrobeReply reply){const auto result=wardrobe_.install_prepared_catalog(std::move(reply));if(result.ok){wardrobe_changed();prepare_menu_snapshot();}return result;}
    bool set_wardrobe_binding_scope(bool qualified,WardrobeBodyTag body,std::uint64_t actor_epoch=0){if(!wardrobe_.set_binding_scope(qualified,body,actor_epoch))return false;studio_body_=body;wardrobe_changed();return true;}
    const WaypointTravel& travel() const {return travel_;}
    const TrainerCheats& cheats()const{return cheats_;}
    void update_cheat_capabilities(TrainerCheatProfile profile){cheats_.update_capabilities(profile);}
    void stop_cheats(std::uint64_t now){story_.stop_locks();timed_weather_.stop();toggles_["settings.drive_in_menu"]=false;editing_amount_=false;cheats_.stop(now);classic_.stop(now);snow_prior_weather_.reset();numbers_["player.runspeed"]=numbers_["vehicle.speedmult"]=1;numbers_["world.wind"]=-1;world_vehicle_.stop();toggles_["weapons.clip"]=toggles_["weapons.unlimitedammo"]=toggles_["player.stamina"]=false;for(const auto* key:{"world.controls.traffic.enabled","world.controls.peds.enabled","world.controls.ambient.enabled"})toggles_[key]=false;}
    std::size_t selected_weapon_index()const{return static_cast<std::size_t>(number("weapons.item"));}
    std::uint32_t selected_weapon_key()const{const auto* item=features_.catalogue().at(CatalogueKind::Weapon,selected_weapon_index());return item?static_cast<std::uint32_t>(item->key):0;}
    bool weapon_selection_verified()const{return !pending_equip_&&weapon_selection_verified_;}
    bool weapon_selection_pending()const{return pending_equip_.has_value();}
    const std::string& weapon_selection_message()const{return weapon_selection_message_;}
    void configure_hair(HairCatalog catalog,std::function<ActionResult(HairChoice)> keep){
        hairstyles_=std::move(catalog);keep_hair_=std::move(keep);wardrobe_changed();
    }
    bool hair_for(HairChoice choice,WardrobeBodyTag body)const{
        const auto it=hairstyles_.find("hairstyle."+std::to_string(choice.key));
        return it!=hairstyles_.end()&&it->second.body==body&&std::find(it->second.variants.begin(),it->second.variants.end(),choice)!=it->second.variants.end();
    }
    std::optional<HairChoice> highlighted_hair()const{
        if(!open_||page_!="wardrobe.hair"||!toggled("wardrobe.live")||!toggled("settings.experimental")||cursor_>=rows().size())return {};
        const auto it=hairstyles_.find(rows()[cursor_].id);
        if(it==hairstyles_.end()||it->second.body!=studio_body_)return {};
        return it->second.choice();
    }
    void configure_studio(std::function<ActionResult(std::string)> callback){
        studio_action_=std::move(callback);toggles_["wardrobe.live"]=true;wardrobe_changed();
    }
    void studio_worn(std::vector<std::pair<std::string,std::string>> worn){
        if(worn==studio_worn_)return;
        studio_worn_=std::move(worn);
        refresh_worn();
        if(page_=="wardrobe.clear.menu")cursor_=0;
    }
    void studio_slot(unsigned index,std::string label){
        if(index>=slot_labels_.size()||slot_labels_[index]==label)return;
        slot_labels_[index]=std::move(label);wardrobe_dirty_=true;
    }
    std::string garment_id(const std::string& action)const{
        if(action.starts_with("wardrobe.wear."))return action.substr(14);
        if(!action.starts_with("wardrobe.pick."))return {};
        const auto group=wardrobe_variant_group(action);if(group.empty())return {};
        const auto found=wardrobe_variants_.find(verified_variant_group(*group.front()));
        return group[found==wardrobe_variants_.end()?0:found->second%group.size()]->id;
    }
    std::string highlighted_garment()const{
        if(!open_||!page_.starts_with("wardrobe.")||!toggled("wardrobe.live")||!toggled("settings.experimental")||cursor_>=rows().size())return {};
        return garment_id(rows()[cursor_].id);
    }
    bool search_supported()const{return page_.starts_with("wardrobe")||page_.starts_with("weapons")||page_.starts_with("vehicle")||page_.starts_with("character.playas");}
    std::string search_page()const{return page_.starts_with("wardrobe")?"wardrobe.search":page_.starts_with("character.playas")?"character.playas.search":page_.starts_with("weapons")?"weapons.search":"vehicle.search";}
    const std::string& search_query()const{return page_.starts_with("wardrobe")?clothing_query_:search_query_;}
    ActionResult search_items(std::string query){
        if(!search_supported())return result(false,"Search is available in Wardrobe, Weapons, Vehicles and player models");
        if(query.size()>64||std::any_of(query.begin(),query.end(),[](unsigned char ch){return ch<32||ch==127;}))return result(false,"Use up to 64 printable characters");
        if(page_.starts_with("wardrobe")){
            clothing_query_=std::move(query);refresh_clothing_search();reconcile_navigation();
            return result(true,clothing_query_.empty()?"Type part of a clothing name":"Matching garments. Enter keeps the highlighted item");
        }
        search_query_=std::move(query);if(page_.starts_with("character.playas"))refresh_player_model_pages();else refresh_feature_pages();return result(true,search_query_.empty()?"Type a name to search":"Matching indexed names; Y shows details");
    }
    std::vector<std::string> variant_options()const{
        if(rows().empty())return {};const auto group=wardrobe_variant_group(rows()[cursor_].id);if(group.size()<2)return {};
        std::vector<std::string> options;for(std::size_t i=0;i<group.size();++i)options.push_back("Variant "+std::to_string(i+1));return options;
    }
    std::size_t variant_index()const{if(rows().empty())return 0;const auto group=wardrobe_variant_group(rows()[cursor_].id);if(group.empty())return 0;const auto it=wardrobe_variants_.find(verified_variant_group(*group.front()));return it==wardrobe_variants_.end()?0:it->second%group.size();}
    std::string row_description(const Row& row)const{
        if(!row.unavailable.empty())return row.unavailable;
        if(row.id=="replacement.choose.lucia")return "Restore Lucia's face, body and hair, keep current clothing and turn off Keep selected look";
        if(row.id=="replacement.models")return "Choose the replacement appearance; current clothing stays in place";
        if(row.id=="replacement.choose.mandy"||row.id=="replacement.choose.vicki")return "Use this character's face, body and hair while preserving the clothing currently being worn";
        if(row.id.starts_with("story.")){const auto text=story_.describe(row.id);if(!text.empty())return text;}
        const auto& id=row.id;
        if(id.starts_with("body."))return body_shape_description(id);
        if(id=="sandbox.shortcuts")return "Allow F2 or both stick clicks to toggle telekinesis mode. Disable to restore normal controls and release a held target.";
        if(id=="sandbox.armed")return "Toggle telekinesis controls. The on-screen hints name the buttons that fire each power. Switch off to restore the game bindings.";
        if(id=="sandbox.keyboard")return "Change one keyboard key at a time. Enter, then press the new key. Esc cancels. F and the game's other keys stay with the game.";
        if(id=="sandbox.gestures")return "Your arms reach toward the target when you use force blast, push, throw or slam. Uses the game's arm IK; tune it here while playing.";
        if(id=="gesture.test"||id=="gesture.test_slam")return "Play the arm gesture once with the current settings, without using a power. Close the menu to see it.";
        if(id=="gesture.mode")return "0 aims the arm at a point in the world. 1 gives the point relative to the player. Try 1 if 0 does nothing.";
        if(id=="gesture.flags")return "Passed to the game's IK call unchanged. Leave at 0 unless experimenting.";
        if(id=="gesture.reach")return "How far ahead along your aim the blast gesture points.";
        if(id=="sandbox.hints")return "Which on-screen hints show, and why. Edit control-hints.json in the trainer settings folder; changes apply within a second.";
        if(id.starts_with("hints.")&&hint_description_){const auto text=hint_description_(id);if(!text.empty())return text;}
        if(id.starts_with("sandbox.key."))return "Enter starts the change. The next key becomes this action and the hint updates. Esc cancels. Game keys, including F for doors, are refused.";
        if(id=="sandbox.hold")return "Grab the local object, vehicle or NPC under your aim. Fixed scenery and script-owned targets may be unavailable.";
        if(id=="sandbox.release")return "Drop the held target and restore its captured collision and freeze state. The player stays in place.";
        if(id=="sandbox.observe")return "Capture fresh player/target positions, physical state, qualified world velocity and the final rendered camera. No game state is changed; see the typed status snapshot.";
        if(id=="sandbox.pull")return "Bring the held target to 2.5 metres in front of the camera. It remains held.";
        if(id=="sandbox.distance")return "Adjust distance now, or use Page Up/Down or RB/LB in telekinesis mode. Grab a loaded target at any distance. A new grab starts at its actual distance.";
        if(id=="sandbox.throw_speed")return "Choose the speed of the next throw. The direction follows your aim when you press U or X.";
        if(id=="sandbox.throw")return "Restore the target's physics, then throw it once in the direction you are aiming.";
        if(id=="sandbox.blast")return "Blast the target under the reticle at any loaded distance, plus the nearby cone. Fixed scenery and protected characters are excluded.";
        if(id=="outfit.wear.colossus")return "Full seven-piece costume. The male cape and cowl sit high on female characters.";
        if(id=="sandbox.lightning")return "Aim at a person, animal, vehicle or surface. Use the Lightning strike prompt (LB + B on pad) or press "+(key_caption_?key_caption_("sandbox.key.lightning"):std::string("backslash"))+" to call lightning at the first hit.";
        if(id=="sandbox.slam")return "Lift nearby movable targets and slam them down. Hold Q and press B, use the semicolon key, or press RB + X. Custom keyboard bindings take priority.";
        if(id=="player.super_jump")return "Boost a normal rising jump once. Enable, then use the game's usual jump button; walking off a ledge does not trigger it. You are invincible from launch until you have landed.";
        if(id=="teleport.reach")return "Teleport checks your full sight line first. On a miss this sets how far it tries loading collision. A visible backdrop alone is not a landing surface.";
        if(id=="teleport.stream_wait")return "Time to let distant collision load at each step. Raise it if long teleports report no collision surface.";
        if(id=="player.super_jump_speed")return "Upward speed of the next super jump, and of hold-to-rise. 20 m/s reaches about 20 m from a tap; 30 m/s about 45 m. Applies to the next jump.";
        if(id=="player.super_jump_launch")return "How a super jump leaves the game's jump animation before the boost. 0 lifts the player half a metre (proven, but the host can occasionally abandon it). 1 starts the game's own jump task first. 2 sends the speed alone, which the animation ignores. 3 clears the jump task so falling physics carries the speed. 4 pushes the physics body upward the way force blast does.";
        if(id=="player.super_jump_high")return "Super jump only gains real height by moving you up while you climb. The game's script host occasionally abandons one of those moves; the climb then stops, and rarely the game can crash a few seconds later. Turn this off for a safe, modest jump of about 2.5 m.";
        if(id=="player.neo_flight")return "Hold Space or A to climb. Tap once in midair to dash. Double tap to enter or leave flight. Steer with the camera and movement controls, sprint to boost and release movement to hover.";
        if(id=="player.flight_speed")return "Neo flight cruising speed; sprint multiplies it.";
        if(id=="player.flight_mode")return "4 leans into flight and hangs loosely in hover. 3 uses full lean and may snap upright. Both yield the arms to powers. 2 requests the experimental skydive pose. 1 uses normal movement without pose control. 0 sets velocity only.";
        if(id=="player.super_jump_float")return "Turn gravity off only while you hold jump after a super jump, so the climb holds its speed. Gravity returns when you let go, land, reach the hold limit or switch character.";
        if(id=="player.super_jump_forward")return "Extra speed added in the direction you are already moving when a super jump launches. A standing jump stays straight up. 0 turns it off.";
        if(id=="player.super_jump_hold")return "Hold Space or A to climb until released (-1). Select a positive limit in seconds or 0 to disable the climb.";
        if(id=="player.air_steering")return "Opt-in airborne directional velocity for at most15seconds. WASD plus Q/E steer; neutral falls naturally. Gravity and collision stay unchanged. Opening a menu stops an active burst.";
        if(id=="player.air_dash")return "Press jump (Space or A) while in the air to dash forward along the camera; the Air dash key (Y by default) and both bumpers also work. Several dashes per jump, then land to get them back. You stay invincible until you have landed.";
        if(id=="player.air_dash_count")return "How many air dashes you get before you need to land again.";
        if(id=="player.refill_stamina")return "Restore the current player's stamina once and check readback. Unlimited stamina is a separate toggle.";
        if(id=="vehicle.hop")return "Jump the vehicle you are driving. Requires settled ground contact and loaded collision; preserves forward motion and does not disable gravity.";
        if(id=="character.playas")return "Browse animals and people. Mandy and Vicki have a separate Lucia appearance picker. Other bodies may not support every movement, clothing or story animation.";
        if(id=="player.animal.attack")return "Request one qualified melee attack against a visible nearby NPC. Uses the current animal combat controller; damage is not guaranteed. Charge is a separate action.";
        if(id=="player.animal.charge")return "With powers holstered, face a nearby NPC and request one animal charge. The charge key (F12 by default) or RB + B uses this same controller. Menus, focus or player changes cancel owned work; damage remains experimental.";
        if(id=="player.animal.intimidation")return "Ask nearby neutral NPCs to flee while you are an animal. Applies to mapped animals, not just predators. Disable to stop new requests; existing reactions finish naturally.";
        if(id=="player.animal.cancel")return "Cancel this trainer-owned animal attack and return control.";
        if(id=="player.story.switch")return "Play as the other story character. Each keeps their own appearance and inventory.";
        if(id=="player.model.restore")return "Reapply the captured original model after the current change finishes. Uses the existing player-model transformation.";
        if(id=="player.model.status")return "Show the existing model transaction result without making a new request.";
        if(id=="player.model.recover")return "Reconcile the existing operation and its owned resources; this does not submit the model again.";
        if(id=="player.model.continue")return "Continue the already accepted model transaction; do not start another request.";
        if(id=="player.model.attacks")return "Apply the selected model's qualified attack loadout, where one is available.";
        if(id=="wanted.cap")return "Limit the maximum wanted level; this does not award the chosen number of stars. Confirm with Apply wanted limit.";
        if(id=="wanted.five")return "Request five stars for the nearest eligible person on foot within 35 m. Start without stars.";
        if(id=="behavior")return "Manage heat, police response and NPC aggression, or start a preset.";
        if(id=="behavior.fun")return "One press starts a preset. Your custom NPC settings stay unchanged.";
        if(id=="npc.riot")return "Everyone nearby on foot goes berserk. Let the game decide who gets wanted.";
        if(id=="npc.manhunt")return "Nearby NPCs on foot go berserk. Request five stars for each while dispatch has room.";
        if(id=="npc.mutiny")return "Nearby police and military on foot go berserk and get a five-star request.";
        if(id=="npc.offduty")return "Remove police status from nearby responders without giving them stars or combat orders.";
        if(id=="npc"||id=="npc.scope")return "Aim before opening the menu or choose the nearest person, everyone, or police and military within 35 m.";
        if(id=="npc.report"||id=="npc.stars")return "Ask for 1 to 5 stars. Higher levels stay. Dispatch capacity can limit reports.";
        if(id=="npc.intensity")return "Attack gives one order. Berserk seeks fresh targets for 60 seconds. Only people on foot fight.";
        if(id=="npc.attack")return "Let the game decide whether to report their actions. No stars assigned by the trainer.";
        if(id=="npc.both")return "Start fights and request stars separately. The player is never assigned as a target.";
        if(id=="npc.retire")return "Take selected police, SWAT and military off duty until stopped or unloaded. No attack or report.";
        if(id=="npc.stop")return "Stop the current action and restore surviving NPC roles. Existing crimes and injuries remain.";
        if(id=="wanted.never")return "Police ignore you and your wanted level is disabled. NPCs can still be wanted.";
        if(id=="wanted.nearby")return "Request five stars once for eligible people within 35 m. Stops before running out of dispatch slots.";
        if(id=="wanted.rogue")return "Pair responders on foot within 35 m. One per pair turns hostile and gets five stars. The other stays on duty.";
        if(id=="wanted.crossfire")return "Send nearby police and military berserk for 60 seconds. No star requests.";
        if(id=="wanted.resist")return "Direct wanted NPCs and local responders to fight each other. Requires both in the area.";
        if(id=="wanted.responders")return "Request five stars once for each loaded local police, SWAT and military NPC, including vehicle occupants. Mission characters are excluded.";
        if(id=="wanted.patrol")return "Request five stars for one nearby person wearing the tested patrol model. Other models are excluded.";
        if(id=="wanted.mark")return "Experimental. Request one star for the nearest person on foot. Start without stars. Your heat stays untouched.";
        if(id=="wanted.transfer")return "Experimental. Aim before opening this menu. Locked keeps that person. Nearest picks someone on foot.";
        if(id=="wanted.current")return "Latest qualified engine wanted-level observation; menu rendering never calls the game.";
        if(id=="wanted.level"||id=="wanted.set")return "Choose 0 to clear, or 1 to 6 to request a wanted level within the current maximum. Existing higher levels stay unchanged. Apply once and wait for readback; police arrival is not guaranteed.";
        if(id=="weapons.ammo")return "Choose the reserve-ammunition target, then use Refill current ammunition.";
        if(id.starts_with("player.model."))return "Submit one physical-model change and observe the actual player. A queued request is not success; uncertain requests cannot be repeated. Restore is available only after completion.";
        if(id.starts_with("weapons.select."))return "Give and equip this weapon once. Y: name, category and status.";
        if(id.starts_with("vehicle.select."))return "Spawn this vehicle ahead of you. Y: details.";
        if(id.starts_with("hairstyle."))return toggled("wardrobe.live")?"Highlight to preview. Left/Right changes variants. Enter keeps it. Back undoes it.":"Left/Right changes variants. Enter keeps the selected style.";
        if(id=="wardrobe.live")return "Preview after a short pause. Enter keeps it. Back or closing F4 undoes the unconfirmed preview.";
        if(id=="wardrobe.search")return "Search all compatible garments by name or category with /";
        if(id.starts_with("studio.remove."))return "Remove only this worn item. Other clothes stay on.";
        if(id.starts_with("studio.save."))return "Save the clothing you are wearing to a private outfit slot for this lead.";
        if(id.starts_with("studio.load."))return "Wear the entire saved look. Hair, body and makeup are protected.";
        if(id.starts_with("studio.look."))return "Wear this complete combination from the installed clothing catalog.";
        if(id.starts_with("wardrobe.pick.")||id.starts_with("wardrobe.wear."))return toggled("wardrobe.live")?"Preview on highlight. Enter keeps it. Back undoes it. Left/Right changes variants.":"Enter to wear. Left/Right changes variants.";
        if(id=="wardrobe.clear.menu")return "Select one worn garment to remove, or clear all clothing.";
        if(id=="wardrobe.clear"||id.starts_with("wardrobe.clear.category."))return "Remove the selected clothing scope; protected identity is retained.";
        if(id=="replacement.model")return "Use Mandy or Vicki while keeping the clothing you are wearing.";
        if(id=="mandy.autoreapply")return "Keep your selected appearance and clothes through supported player reloads.";
        if(id=="player.stamina")return "Prevent stamina depletion; turning off restores the original multiplier.";
        if(id=="weapons.clip")return "Enable the game's no-reload flag for your current character.";
        if(id=="weapons.unlimitedammo")return "Replenish current ammunition with paced, verified quantity transactions.";
        if(id=="teleport.waypoint")return "Travel to your map waypoint after collision is ready.";
        if(id=="teleport.unfreeze")return "Recover a retained player freeze; wait for confirmed release before travelling.";
        if(id=="weapons.audit")return "Read current inventory ownership only; this does not validate every weapon.";
        if(id=="settings.drive_in_menu")return "Allow only steering, throttle and brake while driving with F4 open. Typing and key binding still block driving.";
        if(id=="world.weather.timer")return "Choose random story weather at the interval below. Known story missions pause the timer. Selecting weather manually stops it.";
        if(id=="world.weather.hours")return "Game hours between natural weather requests. Changing the interval restarts the countdown.";
        if(id=="world.weather.random")return "Jump to another weather of the story's own cycle; the cycle carries on from there.";
        if(id.starts_with("world.weather.type."))return "Switch to this weather now and hold it; story events can still change it unless Keep this weather is on.";
        if(id=="world.weather.keep")return "Freeze the current weather: the weather cycle and mission scripts stop changing it.";
        if(LiveMoney::owns(id)){const auto text=LiveMoney::description(id);if(!text.empty())return text;}
        if(LiveHeat::owns(id)){const auto text=LiveHeat::description(id);if(!text.empty())return text;}
        if(id=="world.doors")return "Open existing nearby doors within 6 m, including while playing an animal. Does not create interiors or unlock story missions. Opened doors follow game state after disabling.";
        if(id=="world.weather.reset")return "Clear trainer weather overrides, rain, snow and wind, and let the game choose weather.";
        if(id=="player.noragdoll")return "You stay on your feet when hit or bumped. Held every frame; off gives the game's ragdoll back.";
        if(id=="player.invisible")return "Hide your character. Off shows her again, retrying for a few seconds if a game script holds her hidden.";
        if(id=="player.policeignore")return "Police ignore you. Never wanted keeps this protection active even if this separate setting is off.";
        if(id=="player.everyoneignore")return "No one reacts to you. Off restores normal reactions.";
        if(id=="player.runspeed")return "Plays walking and running faster while above 1.00, applied live. The game ignores rates above 1.15, so this is a modest boost.";
        if(id=="wanted.lock")return "Keep your current wanted level: stars you gain or lose are set back within a second. Never wanted and setting a level need it off.";
        if(id=="vehicle.god")return "The vehicle you are using cannot be damaged. Leaving it or switching vehicle makes the old one damageable again.";
        if(id=="vehicle.speedmult")return "Keep extra engine power and top speed on the vehicle you are using, applied live. 1.0 is off; switching vehicle resets the old one.";
        if(id=="vehicle.refuel")return "Fill the fuel tank of the vehicle you are using.";
        if(id=="vehicle.infinitefuel")return "The fuel level of the vehicle you are using cannot drop. Leaving it lets the old one burn fuel again.";
        if(id=="vehicle.unlock")return "Unlock the vehicle you are using or entering and clear its immobilizer, so it starts without cloning a key.";
        if(id=="world.freezetime")return "Hold game time at a standstill. Off restores normal game speed.";
        if(id=="world.wind"||id=="world.wind.apply")return "Choose a wind speed in m/s (-1 lets the weather decide), then Apply wind. Kept until changed or weather is resumed.";
        if(id=="world.cleararea")return "Remove the ambient people, traffic, fires and projectiles within 300 m once. Story-mission characters may be kept by the game.";
        if(id=="world.keepclear")return "Clear the 300 m area around you again every 1.5 seconds while on.";
        if(id=="world.nocops")return "No ambient police patrols are created. Police sent for a wanted level still come.";
        if(id=="world.weather.rain"||id.starts_with("world.weather.rain."))return "Rain on top of any weather through the game's own rain modules. Weather decides hands it back; rain replaces snow.";
        if(id=="world.weather.snow"||id.starts_with("world.weather.snow."))return "Falling white flakes (the game's hail effect) on a rainy sky; there is no ground snow. Off returns to the weather before.";
        if(row.kind==Kind::Page)return "Open "+row.label+".";
        if(row.kind==Kind::Toggle)return "Turn "+row.label+" on or off.";
        if(row.kind==Kind::Number)return "Choose a value with Left/Right; use its Apply action to confirm.";
        if(row.kind==Kind::Info)return row.unavailable.empty()?"Information only; no game change.":row.unavailable;
        return "Run "+row.label+" once; the result appears below.";
    }
    void cancel_travel(){travel_.cancel();}
    WardrobeResult receive_wardrobe(WardrobeReply reply,std::uint64_t revision){auto result=wardrobe_.receive(std::move(reply),revision);wardrobe_changed();last_=result.message;return result;}
    void update_wardrobe_caps(WardrobeCaps caps){
        const auto& old=wardrobe_.capabilities();
        if(old.browse==caps.browse&&old.preview==caps.preview&&old.apply==caps.apply&&old.restore_scene==caps.restore_scene&&
            old.remove==caps.remove&&old.preserve_identity==caps.preserve_identity&&old.clear_known==caps.clear_known&&old.reset_captured==caps.reset_captured)return;
        wardrobe_.update_live_caps(caps);wardrobe_changed();
    }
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
        reconcile_navigation();
    }
    void set_message(std::string s) { last_=std::move(s); }
    void set_appearance_busy(bool value,bool cleanup_only=false) { appearance_busy_=value;appearance_cleanup_only_=cleanup_only; }
    bool gameplay_busy()const{return appearance_busy_&&!appearance_cleanup_only_;}
    void set_auto_reapply(bool value) { toggles_["mandy.autoreapply"]=value; }
    void set_selective_capability(bool value) { selective_capability_=value; }
    void set_model_rebuild_lab(bool value) { model_rebuild_lab_=value; }
    void hide_developer_controls() {
        const std::set<std::string> hidden={"diagnostics","character_lab","progress","weapons.manual","weapons.validation","weapons.editor"};
        for(auto& [page,rows]:pages_){(void)page;std::erase_if(rows,[&](const Row& row){
            return hidden.contains(row.id)||row.id.starts_with("diagnostics.")||row.id.starts_with("tools.live_tests")||row.id.starts_with("tests.")||row.id.starts_with("benchmark.");
        });}
        auto& tools=pages_["tools"];std::erase_if(tools,[](const Row& row){return row.id=="tools.advanced";});
        if(pages_.contains("tools.cheats")&&!pages_["tools.cheats"].empty())tools.push_back({"tools.cheats","Built-in cheats",Kind::Page});
        reconcile_navigation();
    }
    bool model_rebuild_lab() const { return model_rebuild_lab_; }
    void set_npc_wardrobe_lab(bool value) { npc_wardrobe_lab_=value; }
    bool npc_wardrobe_lab() const { return npc_wardrobe_lab_; }
    void set_feature_transport_busy(bool value){feature_transport_busy_=value;}
    bool appearance_diagnostic_pending() const {return skin_stage_!=SkinStage::Idle||reference_pending_||features_.active()||owned_armor_.active()||armor_profile_.active();}
    void show(bool on) { open_=on;if(!on)editing_amount_=false;if(on&&wardrobe_dirty_)refresh_wardrobe(); }
    bool set_page(const std::string& page) { if(wardrobe_dirty_&&page.starts_with("wardrobe"))refresh_wardrobe();if(!pages_.contains(page))return false;const auto route=logical_route(page);if(!menu_navigation_.route(route))return false;reconcile_navigation();return true; }
    bool open_page(const std::string& page,const std::string& action={}){
        if(!pages_.contains(page))return false;
        const auto selected=action.empty()?page:action;
        const auto row=std::find_if(rows().begin(),rows().end(),[&](const Row& value){return value.id==selected;});
        if(row==rows().end())return set_page(page); // Direct automation uses a logical route.
        cursor_=static_cast<std::size_t>(row-rows().begin());menu_navigation_.current().selected=selected;
        if(!menu_navigation_.open(page))return false;reconcile_navigation();return true;
    }
    void move(int delta) { auto n=static_cast<int>(rows().size());if(!n)return;cursor_=static_cast<std::size_t>((static_cast<int>(cursor_)+delta+n)%n);remember_navigation_selection(); }
    void back() { if(page_=="root"){open_=false;return;}if(!menu_navigation_.back()){set_page("root");return;}reconcile_navigation(); }
    bool select(const std::string& id) { for(std::size_t i=0;i<rows().size();++i)if(rows()[i].id==id){cursor_=i;remember_navigation_selection();return true;}return false; }
    bool toggled(const std::string& id) const {
        if(StoryStats::lock_row(id))return story_.locked(id);
        if(id=="world.weather.timer")return timed_weather_.enabled();
        if(const auto classic=classic_toggle(id))return classic_.on(*classic);if(id=="player.animal.intimidation"&&animal_intimidation_enabled_)return animal_intimidation_enabled_();if(id=="world.doors"&&nearby_doors_enabled_)return nearby_doors_enabled_();if(id=="sandbox.armed"&&sandbox_armed_)return sandbox_armed_();if(id=="player.super_jump"&&super_jump_enabled_)return super_jump_enabled_();if(id=="player.air_dash"&&air_dash_enabled_)return air_dash_enabled_();if(id=="player.air_steering"&&air_steering_enabled_)return air_steering_enabled_();auto i=toggles_.find(id);return i!=toggles_.end()&&i->second; }
    double number(const std::string& id) const {if(id.starts_with("body.slider."))return body_shape_?body_shape_->slider(std::string_view(id).substr(12)):0;if(id=="sandbox.distance"&&sandbox_)return sandbox_->hold_distance();if(id=="wardrobe.source")return static_cast<int>(wardrobe_.source());if(id=="wardrobe.body")return static_cast<int>(wardrobe_.body());if(id=="wardrobe.category")return static_cast<double>(wardrobe_.category_index());if(id=="wardrobe.item")return static_cast<double>(wardrobe_.item_index());auto i=numbers_.find(id);return i==numbers_.end()?0:i->second; }
    bool set_number(const std::string& id, double value) {
        if(!std::isfinite(value))return false;
        if(id.starts_with("body.slider."))return body_shape_&&body_shape_->set_slider(std::string_view(id).substr(12),value);
        if(id.starts_with("wardrobe.")){
            if(value<0||value!=std::trunc(value)||value>2048)return false;bool changed{};
            if(id=="wardrobe.source"&&value<=2)changed=wardrobe_.set_source(static_cast<WardrobeSource>(static_cast<int>(value)));
            else if(id=="wardrobe.body"&&value<=2)changed=wardrobe_.set_body(static_cast<WardrobeBody>(static_cast<int>(value)));
            else if(id=="wardrobe.category")changed=wardrobe_.select_category(static_cast<std::size_t>(value));
            else if(id=="wardrobe.item")changed=wardrobe_.select_item(static_cast<std::size_t>(value));
            if(changed)refresh_wardrobe();return changed;
        }
        for(const auto& [p,rs]:pages_){(void)p;for(const auto& r:rs)if(r.id==id&&r.kind==Kind::Number){if(value<r.minimum||value>r.maximum||(r.step>=1&&!id.starts_with("teleport.")&&value!=std::trunc(value)))return false;numbers_[id]=value;if(id=="world.weather.hours"&&timed_weather_.enabled())timed_weather_.reset_interval(static_cast<unsigned>(value));if(id=="money.amount")live_money_.select_preset();if(id=="sandbox.distance"&&sandbox_)sandbox_->hold_distance(static_cast<float>(value));return true;}}
        return false;
    }
    std::string blocked(const Row& row) const {
        if(StoryStats::lock_row(row.id)||row.id=="world.weather.timer"){
            if(toggled(row.id))return {};
            if(!missions_.installed())return "Needs the private mission list and the verified game script table";
            if(row.id=="world.weather.timer"){
                if(!clock_qualified_)return "Current process game clock is not qualified";
                if(!weather_qualified_)return "Current process weather natives are not qualified";
                if(explicit_weather())return "Resume natural weather before starting the timer";
            }
        }
        if((row.id=="wanted.mark"||row.id=="wanted.five"||row.id=="wanted.patrol")&&!mark_npc_)return "NPC incident reporting unavailable";
        if(row.id.starts_with("npc.")&&row.kind==Kind::Action&&!npc_control_)return "NPC controls unavailable";
        if((row.id=="wanted.rogue"||row.id=="wanted.crossfire"||row.id=="wanted.resist")&&!conflict_)return "Combat unavailable";
        if((row.id=="wanted.responders"||row.id=="wanted.nearby")&&!mark_responders_)return "Police and military targeting unavailable";
        if(story_destination_&&(row.id=="player.story.switch"||row.id.starts_with("player.model.")||row.id.starts_with("wardrobe.")||row.id.starts_with("replacement.")))return "Waiting for the story character switch";
        if(row.id=="wanted.transfer"&&!transfer_heat_)return "Transfer Heat is unavailable";
        if(row.id=="wanted.set"){
            if(!wanted_level_set_)return "Wanted-level control is not configured for this session";
            if(wanted_level_blocked_){const auto why=wanted_level_blocked_();if(!why.empty())return why;}
        }
        if(player_model_pending_&&player_model_pending_()&&row.kind!=Kind::Page&&row.kind!=Kind::Info&&row.id!="player.model.status"&&row.id!="player.model.recover"&&row.id!="player.model.continue"&&row.id!="sandbox.observe"&&row.id!="sandbox.stop"&&row.id!="sandbox.release"&&row.id!="sandbox.recover"&&row.id!="wardrobe.cancel"){
            if(row.id.starts_with("player.model.")||row.id.starts_with("replacement.")||row.id.starts_with("mandy.")||row.id.starts_with("wardrobe.")||row.id.starts_with("teleport.")||row.id.starts_with("sandbox."))return "The original player-model request is still pending; check its status without resubmitting";
        }
        if(row.id.starts_with("player.model.")&&row.id!="player.model.status"&&row.id!="player.model.recover"&&row.id!="player.model.continue"&&player_model_blocked_){const auto why=player_model_blocked_();if(!why.empty())return why;}
        if(row.id=="sandbox.blast"){
            if(!force_blast_)return "Force blast is not configured for this session";
            if(gameplay_busy()||travel_.active()||features_.active()||feature_transport_busy_)return "Wait for the current player operation";
            if(sandbox_&&sandbox_->active()&&(sandbox_->mode()!=SandboxController::Mode::Telekinesis||sandbox_->cleanup_pending()))return "Finish the current sandbox mode or held-target cleanup first";
            if(force_blast_blocked_){const auto why=force_blast_blocked_();if(!why.empty())return why;}
        }
        if(row.id=="sandbox.lightning"){
            if(!lightning_||!lightning_blocked_)return "Lightning is unavailable";
            const auto why=lightning_blocked_();if(!why.empty())return why;
        }
        if(row.id=="sandbox.slam"){
            if(!force_slam_)return "Force slam is not configured for this session";
            if(!sandbox_)return "Sandbox controller is not configured";
            if(!toggled("settings.experimental"))return "Enable experimental actions in Tools / Settings";
            if(gameplay_busy()||travel_.active()||features_.active()||feature_transport_busy_)return "Wait for the current player operation";
            if(sandbox_&&sandbox_->active()&&(sandbox_->mode()!=SandboxController::Mode::Telekinesis||sandbox_->cleanup_pending()))return "Finish the current sandbox mode or held-target cleanup first";
            if(force_slam_blocked_){const auto why=force_slam_blocked_();if(!why.empty())return why;}
        }
        if(row.id=="world.doors"&&!toggled(row.id)){if(!nearby_doors_set_)return "Nearby-door service is unavailable";if(nearby_doors_blocked_)return nearby_doors_blocked_();}
        if(row.id=="player.super_jump"){
            if(!super_jump_set_)return "Super jump is not configured for this session";
            if(!toggled(row.id)&&super_jump_blocked_){const auto why=super_jump_blocked_();if(!why.empty())return why;}
        }
        if(row.id=="player.air_dash"){
            if(!air_dash_set_)return "Air dash is not configured for this session";
            if(!toggled(row.id)&&air_dash_blocked_){const auto why=air_dash_blocked_();if(!why.empty())return why;}
        }
        if(row.id=="player.air_steering"){if(!air_steering_set_)return "Air steering is not configured";if(!toggled(row.id)&&air_steering_blocked_){const auto why=air_steering_blocked_();if(!why.empty())return why;}}
        if(row.id=="vehicle.fix"||row.id=="vehicle.clean"){const auto why=world_vehicle_.blocked(row.id=="vehicle.fix"?"repair":"clean");if(!why.empty())return why;}
        if(row.id=="vehicle.hop"){
            if(!vehicle_hop_)return "Vehicle jump is not configured for this session";
            if(vehicle_hop_blocked_){const auto why=vehicle_hop_blocked_();if(!why.empty())return why;}
        }
        if(row.id=="player.refill_stamina"&&!cheats_.capabilities().stamina)return "Stamina refill is not qualified for this session";
        if(row.id.starts_with("sandbox.")&&row.kind!=Kind::Page&&row.kind!=Kind::Info&&row.kind!=Kind::Number){
            if(!sandbox_)return "Sandbox controller is not configured";
            if(row.id=="sandbox.armed"&&!sandbox_arm_)return "Telekinesis input is not configured for this session";
            if(row.id=="sandbox.armed"&&!toggled(row.id)&&(!toggled("settings.experimental")||!toggled("sandbox.shortcuts")))return "Enable experimental actions and telekinesis controls in Tools";
            if(row.id=="sandbox.armed"&&!toggled(row.id)&&sandbox_->active()&&sandbox_->mode()!=SandboxController::Mode::Telekinesis)return "Stop no-clip or free camera before using telekinesis";
            if(((row.id=="sandbox.noclip"||row.id=="sandbox.free_camera")&&!toggled(row.id))||row.id=="sandbox.hold"){
                if(gameplay_busy()||travel_.active()||features_.active()||feature_transport_busy_)return "Wait for the current player operation";
                const auto mode=row.id=="sandbox.noclip"?SandboxController::Mode::Noclip:row.id=="sandbox.free_camera"?SandboxController::Mode::FreeCamera:SandboxController::Mode::Telekinesis;
                const auto why=sandbox_->blocked(mode);if(!why.empty())return why;
            }
        }
        if(row.id.starts_with("vehicle.mods.")&&row.kind!=Kind::Page&&row.kind!=Kind::Info){const auto why=vehicle_mods_.blocked(row.id);if(!why.empty())return why;}
        if(row.id.starts_with("vehicle.controls.")&&row.kind==Kind::Action){const auto why=world_vehicle_.blocked(row.id.substr(17));if(!why.empty())return why;}
        if(row.id.starts_with("world.controls.")&&row.kind==Kind::Toggle&&!toggled(row.id)){
            const auto kind=row.id.find("traffic")!=std::string::npos?"traffic":row.id.find("ambient")!=std::string::npos?"ambient":"peds";
            const auto why=world_vehicle_.blocked(std::string("density.")+kind);if(!why.empty())return why;
        }
        if(row.id.starts_with("body.")&&row.kind!=Kind::Page&&row.kind!=Kind::Info){
            if(!body_shape_)return "Body shape is not configured for this session";
            if(const auto why=body_shape_->blocked();!why.empty())return why;
            if(appearance_busy_)return "Wait for the current appearance operation";
        }
        if(!row.unavailable.empty())return row.unavailable;
        const auto cheat_caps=cheats_.capabilities();
        if((row.id=="weapons.clip"||row.id=="weapons.unlimitedammo"||row.id=="player.stamina")&&!toggled(row.id)&&(gameplay_busy()||travel_.active()||features_.active()||feature_transport_busy_))return "Wait for the current player operation before enabling a cheat";
        if(row.id=="weapons.clip"&&!cheats_.clip()&&!cheat_caps.clip)return "No reload has not been qualified for this session";
        if(row.id=="player.stamina"&&!cheats_.stamina()&&!cheat_caps.stamina)return "Stamina control has not been qualified for this session";
        if(row.id=="weapons.unlimitedammo"&&!cheats_.ammo()&&!cheat_caps.ammo)return "Ammo transactions have not been qualified for this session";
        if(row.id.starts_with("wardrobe.wear.")||row.id.starts_with("wardrobe.pick.")){
            if(appearance_busy_)return "Another appearance operation is pending";
            std::string wanted=row.id.substr(14);
            if(row.id.starts_with("wardrobe.pick.")){
                const auto group=wardrobe_variant_group(row.id);if(group.empty())return "This garment family is no longer available";
                const auto found=wardrobe_variants_.find(verified_variant_group(*group.front()));const auto n=found==wardrobe_variants_.end()?0:found->second%group.size();wanted=group[n]->id;
            }
            const auto why=wardrobe_.item_blocked(wanted);if(!why.empty())return why;
        }
        if((row.id=="replacement.models"||row.id=="replacement.model"||row.id=="replacement.choose.mandy"||row.id=="replacement.choose.vicki"||row.id=="replacement.choose.lucia"||row.id=="replacement.preserve.vicki"||row.id=="replacement.vicki"||row.id=="replacement.resolve"||row.id=="mandy.preview"||row.id=="mandy.keepclothes")&&!logical_lucia_)return "Choose logical Lucia before changing her appearance";
        if(row.id=="mandy.autoreapply"&&!logical_lucia_&&!toggled(row.id))return "Choose logical Lucia before keeping her replacement appearance";
        if(row.id=="player.repair"&&!damage_qualified_)return "Current process damage-control native profile is not qualified";
        if((row.id=="world.weather.random"||row.id=="world.weather.reset")&&!weather_qualified_)return "Current process weather natives are not qualified";
        if(row.id.starts_with("world.weather.type.")&&!weather_type_qualified_)return "Current process weather type natives are not qualified";
        if(row.id=="world.weather.keep"&&!toggled(row.id)&&!weather_freeze_qualified_)return "Current process weather freeze native is not qualified";
        if(const auto classic=classic_toggle(row.id);classic&&!toggled(row.id)&&!classic_.qualified(*classic))return "Current process natives for this cheat are not qualified";
        const auto& caps=classic_.profile();
        if((row.id=="player.runspeed"&&!caps.body)||(row.id=="vehicle.speedmult"&&!caps.vehicle)||(row.id=="vehicle.refuel"&&!caps.fuel)||(row.id=="vehicle.unlock"&&!caps.nokey)
            ||(row.id=="world.cleararea"&&!caps.clear)||((row.id=="world.wind"||row.id=="world.wind.apply")&&!caps.world)||(row.id.starts_with("world.weather.rain.")&&!caps.precip))return "Current process natives for this cheat are not qualified";
        if(row.id.starts_with("world.weather.snow.")&&row.id!="world.weather.snow.0"&&(!caps.precip||!weather_type_qualified_))return "Snow needs the rain modules and weather type natives qualified";
        if(row.id=="wanted.lock"&&!toggled(row.id)&&toggled("wanted.never"))return "Never wanted is on and already keeps the level at zero";
        if(row.id=="wanted.never"&&!toggled(row.id)&&toggled("wanted.lock"))return "Lock wanted level is on; turn it off first";
        if((row.id=="wanted.set"||row.id=="wanted.clear")&&toggled("wanted.lock"))return "Lock wanted level is on; turn it off to change the level";
        if(LiveMoney::owns(row.id)){const auto why=live_money_.blocked(row.id,toggled(row.id));if(!why.empty())return why;}
        if(LiveHeat::owns(row.id)){const auto why=live_heat_.blocked(row.id);if(!why.empty())return why;}
        if(row.id.starts_with("story.")){const auto why=story_.blocked(row.id);if(!why.empty())return why;}
        if((row.id=="mandy.skin"||row.id=="mandy.skinrestore"||row.id=="mandy.skinjason")&&!model_rebuild_lab_)return "Unavailable: this build leaves model requests unconsumed; explicit model-rebuild research lab required";
        if((row.id=="jason.npc.clear"||row.id=="jason.npc.reset")&&!npc_wardrobe_lab_)return "Jason NPC wardrobe research lab is disabled; normal player wardrobe is separate";
        if(row.id=="weapons.audit"){if(gameplay_busy()||appearance_diagnostic_pending()||feature_transport_busy_||travel_.active())return "Another appearance/catalogue or travel operation is pending";const auto why=features_.audit_blocked();if(!why.empty())return why;}
        if(row.id=="weapons.replace"){if(gameplay_busy()||appearance_diagnostic_pending()||features_.active()||owned_armor_.active()||armor_profile_.held()||feature_transport_busy_||travel_.active())return "Another appearance/catalogue or travel operation is pending";const auto why=features_.swap_blocked();if(!why.empty())return why;}
        if(row.id=="weapons.equip"||row.id=="weapons.setselectedammo")if(gameplay_busy()||appearance_diagnostic_pending()||feature_transport_busy_)return "Another appearance/catalogue operation is pending";
        if(row.id=="armor.fill"||row.id=="armor.apply"||row.id=="armor.equip"||row.id=="armor.profile"||row.id=="armor.restoreprofile")if(appearance_busy_||features_.active()||owned_armor_.active()||armor_profile_.active()||feature_transport_busy_||skin_stage_!=SkinStage::Idle||reference_pending_)return "Another appearance/catalogue operation is pending";
        if(row.id=="weapons.giveall")return "Bulk grants cause repeated drops. Choose one weapon instead";
        if(row.id=="weapons.give"||row.id=="vehicle.spawn"){
            if(gameplay_busy()||features_.active()||owned_armor_.active()||armor_profile_.active()||feature_transport_busy_||skin_stage_!=SkinStage::Idle||reference_pending_)return "Another appearance/catalogue operation or final receipt is pending";
            const auto kind=row.id=="vehicle.spawn"?CatalogueKind::Vehicle:CatalogueKind::Weapon;const auto why=features_.blocked(kind);if(!why.empty())return why;if(!features_.catalogue().count(kind))return "No private catalogue for this feature is loaded";
        }
        if(row.id=="wardrobe.preview"||row.id=="wardrobe.apply"||row.id=="wardrobe.restore"||row.id=="wardrobe.clear"||row.id=="wardrobe.reset"){
            if(appearance_busy_&&!(row.id=="wardrobe.reset"&&wardrobe_.gameplay_recovery_pending()))return "Another appearance operation is pending";
            auto why=wardrobe_.blocked(row.id=="wardrobe.preview"?WardrobeOperation::Preview:row.id=="wardrobe.apply"?WardrobeOperation::Apply:row.id=="wardrobe.clear"?WardrobeOperation::ClearKnown:row.id=="wardrobe.reset"?WardrobeOperation::Reset:WardrobeOperation::RestoreScene);if(!why.empty())return why;
        }
        if(row.id=="mandy.identity"&&!selective_capability_)return "Independent leaves exhaust engine request-owner budget; composite route required";
        for(const auto& name:row.natives)if(!port_.available(name))return "Missing native: "+name;
        if(row.experimental&&!toggled("settings.experimental")&&!(row.id=="teleport.unfreeze"&&travel_.freeze_owned())&&!((row.id=="mandy.autoreapply"||row.id=="mandy.physicalmale")&&toggled(row.id)))return "Enable experimental actions in Tools / Settings";
        return {};
    }
    std::string suffix(const Row& row) const {
        if(row.id=="world.weather.timer"&&timed_weather_.paused())return "PAUSED";
        if(row.id=="world.weather.hours")return std::to_string(static_cast<unsigned>(number(row.id)))+" game h";
        if(LiveMoney::owns(row.id)){const auto text=live_money_.suffix(row.id,static_cast<std::size_t>(number("money.amount")));if(!text.empty())return text;}
        if(LiveHeat::owns(row.id)){const auto text=live_heat_.suffix(row.id);if(!text.empty())return text;}
        if(row.id=="npc.scope")return number(row.id)==0?(transfer_locked_?"Locked":"Nearest"):number(row.id)==1?"Everyone":"Police & military";
        if(row.id=="npc.intensity")return number(row.id)==1?"Attack":"Berserk";
        if(row.id=="npc.stars")return std::to_string(static_cast<unsigned>(number(row.id)));
        if(row.id=="player.policeignore"&&toggled("wanted.never")&&!toggled(row.id))return "Never wanted";
        if(row.id.starts_with("hairstyle.")){
            const auto& style=hairstyles_.at(row.id);
            return hair_state_name(style.choice().state);
        }
        if(row.id=="wanted.transfer")return transfer_locked_?"Locked":"Nearest";
        if(row.id=="wanted.current"){const auto value=wanted_level_read_?wanted_level_read_():std::nullopt;return value?std::to_string(*value):"unavailable";}
        if(row.id=="wanted.level"||row.id=="wanted.cap")return std::to_string(static_cast<unsigned>(number(row.id)));
        if(row.id.starts_with("story.")){if(row.kind==Kind::Number)return std::to_string(static_cast<int>(number(row.id)));if(const auto text=story_.suffix(row.id))return *text;}
        if(row.id=="replacement.models")return restored_lucia_?"Lucia":number("replacement.model")==0?"Mandy":"Vicki";
        if(row.id.starts_with("world.weather.rain.")||row.id.starts_with("world.weather.snow.")){
            const bool rain=row.id.starts_with("world.weather.rain.");const auto level=std::stoi(row.id.substr(std::string_view("world.weather.rain.").size()));
            return (rain?classic_.rain():classic_.snow())==level?"ON":"";
        }
        if(row.id=="player.runspeed"||row.id=="vehicle.speedmult"){char s[16];std::snprintf(s,sizeof(s),"%.2fx",number(row.id));return s;}
        if(row.id=="world.wind"){if(number(row.id)<0)return "Weather decides";return std::to_string(static_cast<int>(number(row.id)))+" m/s";}
        if(row.id.starts_with("wardrobe.pick.")){
            const auto group=wardrobe_variant_group(row.id);if(group.size()<2)return {};
            const auto found=wardrobe_variants_.find(verified_variant_group(*group.front()));const auto n=found==wardrobe_variants_.end()?0:found->second%group.size();
            return "State "+std::to_string(n+1)+"/"+std::to_string(group.size());
        }
        if(row.id=="weapons.item"||row.id=="vehicle.item"||row.id=="armor.item"){const auto kind=row.id=="weapons.item"?CatalogueKind::Weapon:row.id=="vehicle.item"?CatalogueKind::Vehicle:CatalogueKind::Armor;return std::to_string(static_cast<std::size_t>(number(row.id))+1)+"/"+std::to_string(features_.catalogue().count(kind))+" "+features_.label(kind,static_cast<std::size_t>(number(row.id)));}
        if(row.id=="wardrobe.enabled")return wardrobe_.selection_label();
        if(row.id=="wardrobe.source")return wardrobe_.source()==WardrobeSource::Scene?"Scene":wardrobe_.source()==WardrobeSource::Owned?"Owned":"Catalog";
        if(row.id=="wardrobe.body")return wardrobe_.body()==WardrobeBody::Current?"All (fit unverified)":wardrobe_.body()==WardrobeBody::Female?"Female":"Male";
        if(row.id.starts_with("sandbox.key.")&&key_caption_){const auto name=key_caption_(row.id);if(!name.empty())return name;}
        if(row.id.starts_with("hints.")&&hint_caption_)return hint_caption_(row.id);
        if(row.id=="body.status")return body_shape_?body_shape_->status():"unavailable";
        if(row.id.starts_with("body.slider.")){const auto value=static_cast<int>(std::lround(number(row.id)));return (row.id!="body.slider.size"&&value>0?"+":"")+std::to_string(value)+"%";}
        if(row.id.starts_with("vehicle.mods."))if(const auto value=vehicle_mods_.suffix(row.id))return *value;
        if(row.kind==Kind::Page)return ">";
        if(row.kind==Kind::Info)return row.unavailable.empty()?"":"unavailable";
        if(row.kind==Kind::Toggle)return toggled(row.id)?"ON":"OFF";
        if(row.id=="replacement.model")return number(row.id)==0?"Mandy":"Vicki";
        if(row.kind==Kind::Number){char s[48];std::snprintf(s,sizeof(s),"%.2f",number(row.id));return s;}
        return row.experimental?"experimental":"available";
    }
    ActionResult adjust(int dir) {
        if(rows()[cursor_].id.starts_with("hints.")&&hint_action_)return accept(hint_action_(rows()[cursor_].id,dir));
        if(rows()[cursor_].id=="replacement.model")return result(set_number("replacement.model",number("replacement.model")==0?1:0),"Model selected; Enter changes appearance and keeps the clothes being worn");
        if(auto it=hairstyles_.find(rows()[cursor_].id);it!=hairstyles_.end()){
            it->second.cycle(dir);return result(true,it->second.name+" ("+hair_state_name(it->second.choice().state)+")");
        }
        if(rows()[cursor_].id.starts_with("wardrobe.pick.")){
            const auto group=wardrobe_variant_group(rows()[cursor_].id);if(group.empty())return result(false,"No native variants");
            auto& selected=wardrobe_variants_[verified_variant_group(*group.front())];selected=(selected+group.size()+(dir<0?-1:1))%group.size();
            return result(true,"Variant selected; Enter wears it");
        }
        const auto& row=rows()[cursor_];
        if(row.id=="weapons.item"&&page_=="weapons"){
            const auto count=features_.catalogue().count(CatalogueKind::Weapon);
            if(!count)return result(false,"No weapon catalogue loaded");
            auto next=static_cast<std::size_t>(number(row.id));
            for(std::size_t i=0;i<count;++i){next=dir<0?(next+count-1)%count:(next+1)%count;
                if(const auto* entry=features_.catalogue().at(CatalogueKind::Weapon,next);entry&&!entry->label.starts_with("Unidentified "))
                    return result(set_number(row.id,static_cast<double>(next)),"Weapon selected; unidentified entries are under Advanced");
            }
            return result(false,"No named weapons; use Unidentified (Advanced)");
        }
        if(row.id.starts_with("body.slider.")){
            if(const auto why=blocked(row);!why.empty())return result(false,why);
            const auto value=std::clamp(number(row.id)+row.step*dir,row.minimum,row.maximum);
            return result(set_number(row.id,value),"Applies to "+BodyShape::lead_name(body_shape_->lead().value_or(BodyLead::Lucia))+" now; Reset restores the original body");
        }
        if(row.kind==Kind::Number){const auto id=row.id;const auto value=std::clamp(number(id)+row.step*dir,row.minimum,row.maximum);return result(set_number(id,value),id.starts_with("wardrobe.")?"Wardrobe selection changed; refresh metadata or stage an item":"Value selected; Enter on Apply changes the game");}
        if(row.kind==Kind::Toggle)return activate(row.id);
        return result(false,"This row has no adjustable value");
    }
    ActionResult activate(std::string id) {
        if(id=="player.read"||id=="player.heal"||id=="player.sethealth"){
            health_snapshot_={};health_snapshot_.revision=++health_revision_;
        }
        if(wardrobe_dirty_&&id.starts_with("wardrobe"))refresh_wardrobe();
        if(benchmark_.active()&&id!="benchmark.cancel"&&id!="benchmark.check"&&id!="teleport.cancel"&&id!="teleport.unfreeze")return result(false,"Benchmark return pending; wait or cancel before another action");
        current_user_request_.clear();
        const Row* row=nullptr;
        for(const auto& [p, rs]:pages_) { (void)p;for(const auto& r:rs)if(r.id==id){row=&r;break;}if(row)break; }
        if(!row)return result(false,"Unknown feature");
        if(id.starts_with("hints.")&&hint_action_)return accept(hint_action_(id,0));
        if(id=="gesture.enabled"){toggles_[id]=!toggled(id);return result(true,toggled(id)?"Arms follow force blasts and slams":"Power gestures off");}
        if(id=="player.super_jump_high"){toggles_[id]=!toggled(id);return result(true,toggled(id)?"High jump on: real height, rare crash risk":"High jump off: safe, modest jumps");}
        if(id=="player.neo_flight"){toggles_[id]=!toggled(id);return result(true,toggled(id)?"Neo flight on: double press jump in the air to fly":"Neo flight off");}
        if(id=="player.super_jump_float"){toggles_[id]=!toggled(id);return result(true,toggled(id)?"Gravity is off while you hold jump after a super jump":"Held climb keeps normal gravity");}
        if(id=="gesture.test"||id=="gesture.test_slam")return gesture_test_?accept(gesture_test_(id=="gesture.test_slam")):result(false,"Power gestures are unavailable");
        // A local rejection is checked before any adapter can stream, create,
        // or hand off an actor, including direct automation actions.
        if(const auto rejected=player_model_rejections_.find(id);rejected!=player_model_rejections_.end())return result(false,rejected->second);
        if(const auto model=user_models_.find(id);model!=user_models_.end()){
            if(!model->second.spawn_blocked_reason.empty())return result(false,model->second.spawn_blocked_reason);
            if(model->second.kind=="ped")if(const auto rejected=player_model_rejections_.find("player.model."+hex64(model->second.key));rejected!=player_model_rejections_.end())return result(false,rejected->second);
        }
        if(const auto choice=player_models_.find(id);choice!=player_models_.end())for(const auto& [spawn_id,model]:user_models_){(void)spawn_id;if(model.kind=="ped"&&model.key==choice->second&&!model.spawn_blocked_reason.empty())return result(false,model.spawn_blocked_reason);}
        // Scope pages and toggles before generic navigation/appearance adapters.
        if(!logical_lucia_&&(id=="replacement.choose.lucia"||id=="replacement.models"||(id=="mandy.autoreapply"&&!toggled(id))))return result(false,"Choose logical Lucia before changing her appearance");
        if(id=="replacement.choose.mandy"||id=="replacement.choose.vicki"){
            const auto why=blocked(*row);if(!why.empty())return result(false,why);
            if(!set_number("replacement.model",id=="replacement.choose.mandy"?0:1))return result(false,"Character choice could not be selected");
            return activate("replacement.model");
        }
        if(studio_action_&&(id=="wardrobe.clear"||id.starts_with("studio.remove."))){
            if(!toggled("settings.experimental"))return result(false,"Enable experimental actions in Settings first");
            if(const auto why=blocked(*row);!why.empty())return result(false,why);
            return accept(studio_action_(id));
        }
        if(id.starts_with("hairstyle.")){
            const auto it=hairstyles_.find(id);
            if(!toggled("settings.experimental"))return result(false,"Enable experimental actions in Settings first");
            if(!keep_hair_||it==hairstyles_.end()||it->second.body!=studio_body_)return result(false,"Choose a style for this character");
            return accept(keep_hair_(it->second.choice()));
        }
        if(id=="wardrobe.live"){
            toggles_[id]=!toggled(id);return result(true,toggled(id)?"Preview on highlight. Enter keeps, Back undoes":"Select an item to wear it");
        }
        if(studio_action_&&(id.starts_with("studio.")||id.starts_with("wardrobe.wear.")||id.starts_with("wardrobe.pick."))){
            if(!toggled("settings.experimental"))return result(false,"Enable experimental actions in Settings first");
            if(const auto why=blocked(*row);!why.empty()&&why!="Another appearance operation is pending")return result(false,why);
            return accept(studio_action_(id.starts_with("studio.")?id:"keep."+garment_id(id)));
        }
        if(id.starts_with("wardrobe.open.")){
            const std::string page=id,category=id.substr(14);
            const auto& categories=wardrobe_.categories();
            for(std::size_t i=0;i<categories.size();++i)if(categories[i].id==category&&categories[i].kind==WardrobeKind::Clothing){
                wardrobe_.select_category(i);const auto reply=WardrobeResult{true,wardrobe_.browse_ready()?"Indexed clothing choices ready":"Browsing cached choices; preparation continues automatically"};
                refresh_wardrobe();open_page(page,id);return result(reply.ok,reply.message);
            }
            return result(false,"Clothing category is no longer available; reload the catalogue");
        }
        if(id.starts_with("wardrobe.wear.")){
            const std::string item=id.substr(14);
            const auto why=wardrobe_.item_blocked(item);if(!why.empty())return result(false,why);
            if(wardrobe_.select_item_id(item))return activate("wardrobe.preview");
            return result(false,"This garment is no longer present in the prepared catalog");
        }
        if(id.starts_with("weapons.select.")||id.starts_with("vehicle.select.")){
            const bool vehicle=id.starts_with("vehicle.select.");
            const auto kind=vehicle?CatalogueKind::Vehicle:CatalogueKind::Weapon;
            for(std::size_t i=0;i<features_.catalogue().count(kind);++i)if(catalog_action(kind,*features_.catalogue().at(kind,i))==id){
                if(pending_equip_)return result(false,"A weapon selection is pending; do not submit it again");
                numbers_[vehicle?"vehicle.item":"weapons.item"]=static_cast<double>(i);if(vehicle)return activate("vehicle.spawn");
                weapon_selection_verified_=false;
                if(!features_.profile().weapon_selection_verified)return result(false,"Weapon equip readback is not qualified for this session");
                const auto subject=slot_value<Entity>(port_.call("PLAYER_PED_ID",{}));const auto model=subject?port_.call("GET_ENTITY_MODEL",{subject.lo,subject.hi})[0]:0;
                const auto granted=activate("weapons.give");if(!granted.ok)return granted;
                const auto bound=features_.bound_player();if(!subject||!model||bound.lo!=subject.lo||bound.hi!=subject.hi||features_.bound_model()!=model){features_.cancel();return result(false,"Player changed before selected weapon was bound; no equip will be submitted");}
                pending_equip_=PendingEquip{i,subject,model,0};weapon_selection_message_="Preparing selected weapon; one grant followed by confirmed equip";return result(true,weapon_selection_message_);
            }
            return result(false,"Catalog choice no longer available");
        }
        if(id.starts_with("wardrobe.pick.")){
            const auto group=wardrobe_variant_group(id);if(group.empty())return result(false,"Clothing metadata changed");
            const auto variant=wardrobe_variants_[verified_variant_group(*group.front())]%group.size();const auto* target=group[variant];
            const auto why=wardrobe_.item_blocked(target->id);if(!why.empty())return result(false,why);
            if(wardrobe_.select_item_id(target->id))return activate("wardrobe.preview");
            return result(false,"Selected variant no longer available");
        }
        if(id.starts_with("wardrobe.clear.category.")){
            const auto category=id.substr(24);for(std::size_t i=0;i<wardrobe_.categories().size();++i)if(wardrobe_.categories()[i].id==category){
                wardrobe_.select_category(i);const auto clear=wardrobe_.stage_clear_category();refresh_wardrobe();return clear.ok?activate("wardrobe.apply"):result(false,clear.message);
            }return result(false,"Clothing category no longer available");
        }
        if(id.starts_with("body.")&&row->kind!=Kind::Page){
            if(row->kind==Kind::Info)return result(true,id=="body.status"&&body_shape_?body_shape_->status():row->label);
            if(const auto why=blocked(*row);!why.empty())return result(false,why);
            if(row->kind==Kind::Number)return result(true,"Use Left/Right; body values apply as the slider moves");
            if(id=="body.reset"){const auto reset=body_shape_->reset(appearance_busy_);return result(reset.ok,reset.message);}
        }
        if(StoryStats::lock_row(id)){
            if(const auto why=blocked(*row);!why.empty())return result(false,why);
            const auto done=story_.toggle_lock(id,clock_,!story_.locked(id)&&free_play());
            return result(done.ok,done.message);
        }
        if(id=="world.weather.timer"){
            if(timed_weather_.enabled()){timed_weather_.stop();return result(true,"Weather timer off");}
            if(const auto why=blocked(*row);!why.empty())return result(false,why);
            if(!free_play())return result(false,"Wait for free play and a verified mission check");
            if(!timed_weather_.start(port_,clock_qualified_,clock_,static_cast<unsigned>(number("world.weather.hours"))))
                return result(false,"Cannot read a valid qualified game clock");
            return result(true,"Weather timer on. The next change waits one full interval.");
        }
        if(id.starts_with("story.")&&row->kind==Kind::Action){
            if(const auto why=blocked(*row);!why.empty())return result(false,why);
            if(const auto done=story_.activate(id,[this](const std::string& n){return number(n);},clock_))return result(done->ok,done->message);
        }
        if(row->kind==Kind::Page&&id.starts_with("vehicle.mods")){const auto read=vehicle_mods_.open(id);refresh_vehicle_mods();const bool opened=open_page(id,id);return result(opened,opened?(read.message.empty()?"Opened "+page_title():read.message):"Page unavailable or navigation limit reached");}
        if(row->kind==Kind::Page){const bool opened=open_page(id,id);return result(opened,opened?"Opened "+page_title():"Page unavailable or navigation limit reached");}
        if(row->kind==Kind::Info)return result(false,row->unavailable.empty()?row->label:row->unavailable);
        if(id=="replacement.model")return activate(number(id)==0?"mandy.keepclothes":"replacement.preserve.vicki");
        if(row->kind==Kind::Number)return result(true,"Use Left/Right, then the Apply row");
        if(motion_guard_){const auto why=motion_guard_(id);if(!why.empty())return result(false,why);}
        current_user_request_=id;
        // Refuse quarantined destinations before appearance handoff can queue
        // travel or release a held appearance owner.
        if(!row->unavailable.empty())return result(false,row->unavailable);
        const bool retained_recovery=id=="wardrobe.reset"&&wardrobe_.pending()&&wardrobe_.gameplay_recovery_pending();
        if(retained_recovery)current_user_request_.clear(); // No new intent/epoch or completion callback.
        if(user_appearance_&&!retained_recovery){if(const auto decision=user_appearance_(id))return result(decision->ok,decision->message);}
        auto why=blocked(*row);if(!why.empty())return result(false,why);
        if(id=="player.story.switch"){
            if(!request_story_||!port_.checked_calls_available())return result(false,"Story switch unavailable in this session");
            if(story_destination_||appearance_busy_||wardrobe_.pending()||appearance_diagnostic_pending()||
               travel_.active()||(player_model_pending_&&player_model_pending_()))
                return result(false,"Finish the current player action first");
            const auto busy=port_.checked_call("IS_PLAYER_SWITCH_IN_PROGRESS",{});
            if(busy.state!=NativeCallState::Returned||(busy.values[0]&255))return result(false,"Story switch already active or unavailable");
            const auto current=story_persona();
            if(current!=lucia_story&&current!=jason_story)return result(false,"Switch requires Lucia or Jason");
            const auto next=current==lucia_story?jason_story:lucia_story;
            story_destination_=next;story_deadline_=clock_+3000;story_poll_=clock_+300;story_confirmations_=0;
            story_queued_=true;
            show(false);
            return result(true,next==jason_story?"Switching to Jason":"Switching to Lucia");
        }
        if(id.starts_with("world.weather.")||id=="world.wind.apply")timed_weather_.stop();
        if(const auto classic=classic_toggle(id)){const auto reply=classic_.set(*classic,!toggled(id),clock_);return result(reply.ok,reply.message);}
        if(id=="vehicle.refuel"||id=="vehicle.unlock"||id=="world.cleararea"){const auto reply=id=="vehicle.refuel"?classic_.refuel():id=="vehicle.unlock"?classic_.unlock():classic_.clear_area();return result(reply.ok,reply.message);}
        if(id=="world.wind.apply"){const auto reply=classic_.set_wind(static_cast<float>(number("world.wind")),clock_);return result(reply.ok,reply.message);}
        if(id.starts_with("world.weather.rain.")){
            const int level=std::stoi(id.substr(std::string_view("world.weather.rain.").size()));
            if(classic_.snow())end_snow_weather();
            const auto reply=classic_.set_rain(level,clock_);return result(reply.ok,reply.message);
        }
        if(id.starts_with("world.weather.snow.")){
            const int level=std::stoi(id.substr(std::string_view("world.weather.snow.").size()));
            if(level<0||level>=static_cast<int>(std::size(kClassicSnow)))return result(false,"Unknown snow level");
            if(!level){if(!classic_.snow())return result(true,"Snow is already off");end_snow_weather();const auto reply=classic_.set_snow(0,clock_);return result(reply.ok,"Snow off; the weather before it is back");}
            if(!classic_.snow())snow_prior_weather_=weather_forced_;
            const auto base=weather_joaat(kClassicSnow[level].weather);
            if(weather_forced_!=base){const auto forced=force_weather_type(base,kClassicSnow[level].weather);if(!forced.ok){if(!classic_.snow())snow_prior_weather_.reset();return forced;}}
            const auto reply=classic_.set_snow(level,clock_);return result(reply.ok,reply.message);
        }
        if(id=="money.custom"){
            if(!open_||page_!="money")return result(false,"Open the Money page to type an amount");
            editing_amount_=true;return result(true,"Type whole dollars and press Enter. Esc cancels.");
        }
        if(LiveMoney::owns(id)){const auto reply=live_money_.activate(id,static_cast<std::size_t>(number("money.amount")),clock_);sync_live_toggles();return result(reply.ok,reply.message);}
        if(LiveHeat::owns(id)){const auto reply=live_heat_.activate(id);sync_live_toggles();return result(reply.ok,reply.message);}
        if(id=="models.favorite.add"||id=="models.favorite.remove"){
            try{const auto player=slot_value<Entity>(port_.call("PLAYER_PED_ID",{}));if(!player)return result(false,"Current player is unavailable");const auto key=port_.call("GET_ENTITY_MODEL",{player.lo,player.hi})[0];if(!set_model_favorite(key,id=="models.favorite.add"))return result(false,"Current model is not in the prepared model browser");return result(true,id=="models.favorite.add"?"Current model added to favorites":"Current model removed from favorites");}
            catch(...){return result(false,"Current model favorite could not be read or saved");}
        }
        if(id=="jason.npc.clear"||id=="jason.npc.reset"||id=="jason.npc.status"||id=="jason.npc.exit")return experiment_?accept(experiment_(id)):result(false,"Jason NPC wardrobe research backend is not installed");
        if(id.starts_with("sandbox.key."))return result(true,"Press a new key. Esc cancels. Keys the game already uses, including F, stay with the game.");
        if(id.starts_with("sandbox.")){
            if(!sandbox_)return result(false,"Sandbox controller is not configured");
            SandboxResult reply;
            if(id=="sandbox.observe"){if(!sandbox_observe_)return result(false,"Physics observer is not configured");const auto observed=sandbox_observe_();return result(observed.ok,observed.message);}
            if(id=="sandbox.noclip")reply=sandbox_->set_noclip(!toggled(id),clock_);
            else if(id=="sandbox.free_camera")reply=sandbox_->set_free_camera(!toggled(id),clock_);
            else if(id=="sandbox.shortcuts"){toggles_[id]=!toggled(id);if(!toggled(id)){if(sandbox_arm_)sandbox_arm_(false);if(sandbox_->mode()==SandboxController::Mode::Telekinesis)sandbox_->stop(clock_);}return result(true,toggled(id)?"Telekinesis controls available: F2 or both sticks toggle the mode":"Telekinesis controls off; any held target is being released");}
            else if(id=="sandbox.armed"){const bool wanted=!toggled(id);if(!sandbox_arm_||!sandbox_arm_(wanted))return result(false,"Telekinesis controls are not ready; enable them in Tools");if(!wanted&&sandbox_->mode()==SandboxController::Mode::Telekinesis)sandbox_->stop(clock_);return result(true,wanted?"Powers on. On-screen hints show the buttons that fire each power.":"Telekinesis mode off; normal game controls restored");}
            else if(id=="sandbox.hold"){if(sandbox_arm_&&!toggled("sandbox.armed")&&(!toggled("sandbox.shortcuts")||!sandbox_arm_(true)))return result(false,"Enable telekinesis controls before grabbing a target");reply=sandbox_->hold_target(clock_);}
            else if(id=="sandbox.release")reply=sandbox_->release_target(clock_);
            else if(id=="sandbox.pull")reply=sandbox_->pull_near(clock_);
            else if(id=="sandbox.throw")reply=sandbox_->release_target(clock_,static_cast<float>(number("sandbox.throw_speed")));
            else if(id=="sandbox.blast"){if(!force_blast_)return result(false,"Force blast is unavailable");const auto blast=force_blast_();return result(blast.ok,blast.message);}
            else if(id=="sandbox.lightning")return lightning_?accept(lightning_()):result(false,"Lightning is unavailable");
            else if(id=="sandbox.slam"){if(!force_slam_)return result(false,"Force slam is unavailable");const auto slam=force_slam_();return result(slam.ok,slam.message);}
            else if(id=="sandbox.stop"){if(sandbox_arm_)sandbox_arm_(false);reply=sandbox_->stop(clock_);}
            else if(id=="sandbox.recover")reply=sandbox_->recover(clock_);
            else return result(false,"Adjust the sandbox value with arrows");
            if(reply.ok){toggles_["sandbox.noclip"]=sandbox_->mode()==SandboxController::Mode::Noclip;toggles_["sandbox.free_camera"]=sandbox_->mode()==SandboxController::Mode::FreeCamera;if(sandbox_arm_&&(sandbox_->mode()==SandboxController::Mode::Noclip||sandbox_->mode()==SandboxController::Mode::FreeCamera))sandbox_arm_(false);}
            return result(reply.ok,reply.message);
        }
        if(const auto model=user_models_.find(id);model!=user_models_.end())return model_spawn_?model_spawn_(model->second,clock_):result(false,"Fresh spawn task qualification is not available");
        if(sandbox_&&sandbox_->active()&&(id.starts_with("teleport.")||id.starts_with("replacement.")||id.starts_with("wardrobe.")||id.starts_with("mandy.")))return result(false,"Stop sandbox controls and wait for cleanup before changing the player");
        if(id.starts_with("vehicle.mods.")&&row->kind!=Kind::Number){
            if(gameplay_busy()||appearance_diagnostic_pending()||feature_transport_busy_||travel_.active())return result(false,"Wait for the current player operation before changing the vehicle");
            const auto reply=vehicle_mods_.activate(id,clock_);refresh_vehicle_mods();reconcile_navigation();return result(reply.ok,reply.message);
        }
        if(id.starts_with("vehicle.controls.")){
            if(gameplay_busy()||appearance_diagnostic_pending()||feature_transport_busy_||travel_.active())return result(false,"Wait for the current player operation before changing the vehicle");
            const auto action=id.substr(17);const float value=static_cast<float>(number(action=="boost"?"vehicle.controls.boost.value":action=="power"?"vehicle.controls.power.value":"vehicle.controls.maxspeed.value"));
            const bool primary=action=="stop"||action=="boost"||action=="upright";
            const auto reply=primary?world_vehicle_.request(action,value,clock_):world_vehicle_.vehicle(action,value);if(reply.ok&&reply.pending){vehicle_resume_at_=clock_+250;show(false);}return result(reply.ok,reply.message);
        }
        if(id.starts_with("world.controls.")&&row->kind==Kind::Toggle){
            const auto kind=id.find("traffic")!=std::string::npos?"traffic":id.find("ambient")!=std::string::npos?"ambient":"peds";
            const auto reply=world_vehicle_.density(kind,!toggled(id),static_cast<float>(number(std::string("world.controls.")+kind+".value")));
            if(reply.ok)toggles_[id]=!toggled(id);return result(reply.ok,reply.message);
        }
        if(id.starts_with("weapons.unknown.")){
            const auto selected=catalogue_key(id.substr(16));
            for(std::size_t i=0;i<features_.catalogue().count(CatalogueKind::Weapon);++i){
                const auto* entry=features_.catalogue().at(CatalogueKind::Weapon,i);
                if(entry&&entry->key==selected&&entry->label.starts_with("Unidentified ")){
                    numbers_["weapons.item"]=static_cast<double>(i);set_page("weapons.advanced");
                    return result(true,"Unidentified entry selected; no item was granted or equipped");
                }
            }
            return result(false,"Unidentified entry is no longer in this catalogue");
        }
        if(id=="weapons.identify"){
            std::size_t found{};const auto action=features_.identify_equipped(found);weapon_selection_verified_=action.ok;
            if(action.ok){numbers_["weapons.item"]=static_cast<double>(found);const auto* entry=features_.catalogue().at(CatalogueKind::Weapon,found);if(entry&&entry->label.starts_with("Unidentified "))set_page("weapons.advanced");}
            return result(action.ok,action.message);
        }
        if(id=="weapons.auditbind"||id=="weapons.auditunbind"){const auto action=features_.audit_guard(id=="weapons.auditbind");return result(action.ok,action.message);}
        if(id=="weapons.read"){const auto read=features_.read_equipped();return result(read.ok,read.message);}
        if(id=="weapons.setammo"){
            std::size_t selected{};const auto identified=features_.identify_equipped(selected);if(!identified.ok)return result(false,identified.message);numbers_["weapons.item"]=static_cast<double>(selected);
            const auto action=features_.selected_ammo(selected,static_cast<int>(number("weapons.ammo")),id=="weapons.setammo",clock_);return result(action.ok,action.message);
        }
        if(id=="weapons.details"){
            const auto* entry=features_.catalogue().at(CatalogueKind::Weapon,static_cast<std::size_t>(number("weapons.item")));
            if(!entry)return result(false,"No weapon selected");
            pages_["weapons.details.page"]={{"weapons.details.name",entry->label,Kind::Info},
                {"weapons.details.provenance","Name: "+entry->label_basis,Kind::Info},
                {"weapons.details.source","Source: "+entry->source,Kind::Info},
                {"weapons.details.key","Key: "+std::to_string(entry->key),Kind::Info},
                {"weapons.details.identify","Select one weapon in the game wheel, then use Find weapon I am holding",Kind::Info}};
            open_page("weapons.details.page",id);return result(true,"Weapon name evidence; no inventory changes");
        }
        if(id=="weapons.giveall")return result(false,"Bulk grants cause repeated drops. Choose one weapon instead");
        if(id=="weapons.give"){const auto action=features_.give(static_cast<std::size_t>(number("weapons.item")),false,clock_);return result(action.ok,action.message);}
        if(id=="weapons.audit"){const auto action=features_.audit(clock_);return result(action.ok,action.message);}
        if(id=="weapons.equip"){const auto action=features_.equip(static_cast<std::size_t>(number("weapons.item")),clock_);return result(action.ok,action.message);}
        if(id=="weapons.replace"){const auto action=features_.replace_equipped(static_cast<std::size_t>(number("weapons.item")),clock_);return result(action.ok,action.message);}
        if(id=="weapons.selectedammo"||id=="weapons.setselectedammo"){const auto action=features_.selected_ammo(static_cast<std::size_t>(number("weapons.item")),static_cast<int>(number("weapons.ammo")),id=="weapons.setselectedammo",clock_);return result(action.ok,action.message);}
        if(id=="vehicle.spawn"){const auto action=features_.spawn(static_cast<std::size_t>(number("vehicle.item")),clock_);return result(action.ok,action.message);}
        if(id=="vehicle.enter"){const auto action=features_.enter_spawned();return result(action.ok,action.message);}
        if(id=="weapons.status"||id=="vehicle.status")return result(true,features_.stage()+": "+features_.message());
        if(id=="weapons.cancel"||id=="vehicle.cancel"){if(id=="weapons.cancel")pending_equip_.reset();features_.cancel();return result(true,features_.message());}
        if(id=="armor.equip"){const auto action=owned_armor_.begin(clock_);return result(action.ok,action.message);}
        if(id=="armor.profile"){const auto action=armor_profile_.apply(clock_);return result(action.ok,action.message);}
        if(id=="armor.restoreprofile"){const auto action=armor_profile_.restore();return result(action.ok,action.message);}
        if(id=="armor.profilestatus")return result(true,armor_profile_.stage()+"; "+armor_profile_.message());
        if(id=="armor.status")return result(true,owned_armor_.stage()+": "+owned_armor_.message());
        if(id=="armor.read"||id=="armor.fill"||id=="armor.apply"){const auto action=id=="armor.read"?features_.armor_read():id=="armor.fill"?owned_armor_.fill():features_.armor_apply(static_cast<std::size_t>(number("armor.item")));return result(action.ok,action.message);}
        if(id=="benchmark.capture"||id=="benchmark.return"){
            if(gameplay_busy()||appearance_diagnostic_pending()||features_.active()||owned_armor_.active()||armor_profile_.held()||feature_transport_busy_||travel_.active())return result(false,"Benchmark capture/return requires an idle qualified player");
            const bool okay=id=="benchmark.capture"?benchmark_.capture(clock_):benchmark_.begin_return(travel_,clock_);
            return result(okay,benchmark_.message());
        }
        if(id=="benchmark.import"||id=="benchmark.export"){
            if(travel_.active())return result(false,"Travel cleanup must finish before replacing/exporting a reference");
            const bool okay=id=="benchmark.import"?benchmark_.load_saved():benchmark_.save_reference();return result(okay,benchmark_.message());
        }
        if(id=="benchmark.check"){const bool okay=benchmark_.check(clock_);return result(okay,benchmark_.message());}
        if(id=="benchmark.cancel"){benchmark_.cancel(travel_);return result(true,benchmark_.message());}
        if(id=="teleport.cancel"){benchmark_.cancel(travel_);travel_.cancel();return result(true,travel_.message());}
        if(id=="teleport.casino.capture"){
            if(travel_.active())return result(false,"Wait for travel cleanup before replacing the marker");
            const auto ped=slot_value<Entity>(port_.call("PLAYER_PED_ID",{}));
            if(!ped)return result(false,"Player is unavailable");
            const auto roof=slot_value<Vec3>(port_.call("GET_ENTITY_COORDS",{ped.lo,ped.hi,1}));
            if(!valid_casino_roof(roof))return result(false,"Casino roof coordinate is invalid");
            try{if(save_casino_)save_casino_(roof);}catch(const std::exception& e){return result(false,std::string("Casino marker was not saved: ")+e.what());}
            casino_roof_=roof;return result(true,"Casino roof marker saved; no player movement");
        }
        if(id=="teleport.casino.approach"||id=="teleport.casino.inside"||id=="teleport.casino.roof"){
            if(!casino_roof_)return result(false,"Set the casino roof marker first");
            if(gameplay_busy()||appearance_diagnostic_pending()||features_.active()||owned_armor_.active()||armor_profile_.held()||feature_transport_busy_)return result(false,"Wait for the current operation before casino travel");
            const bool accepted=id=="teleport.casino.roof"?travel_.startAt(*casino_roof_,clock_,false):travel_.startBelowRoof(*casino_roof_,clock_,id=="teleport.casino.inside");
            if(accepted){saved_=travel_.origin();has_saved_=true;}
            return result(accepted,travel_.message());
        }
        if(id=="teleport.unfreeze"){
            if(!travel_.owned_cleanup_recoverable()&&(gameplay_busy()||appearance_diagnostic_pending()||features_.active()||owned_armor_.active()||armor_profile_.active()))return result(false,"Wait for the current operation before freeze recovery");
            const bool accepted=travel_.unfreeze(clock_);return result(accepted,travel_.message());
        }
        if(id=="teleport.reticle")return reticle_travel_action_?accept(reticle_travel_action_()):result(false,"Reticle travel is unavailable");
        if(id=="teleport.waypoint"){
            if(gameplay_busy()||appearance_diagnostic_pending())return result(false,"Wait for the appearance operation before travelling");
            const bool accepted=travel_.start(clock_);
            if(accepted){saved_=travel_.origin();has_saved_=true;const auto ped=slot_value<Entity>(port_.call("PLAYER_PED_ID",{}));heading_=float_value(port_.call("GET_ENTITY_HEADING",{ped.lo,ped.hi})[0]);}
            return result(accepted,travel_.message());
        }
        if(id=="teleport.apply"||id=="teleport.applyground"||id=="teleport.restore"){
            if(gameplay_busy()||appearance_diagnostic_pending())return result(false,"Wait for the appearance operation before travelling");
            if(id=="teleport.restore"&&!has_saved_)return result(false,"Remember a position first");
            const Vec3 target=id=="teleport.restore"?saved_:Vec3{static_cast<float>(number("teleport.x")),static_cast<float>(number("teleport.y")),static_cast<float>(number("teleport.z"))};
            const bool accepted=travel_.startAt(target,clock_,id=="teleport.applyground");
            return result(accepted,travel_.message());
        }
        if(id.starts_with("teleport.bookmark.")){
            const auto dot=id.rfind('.');const auto token=id.substr(dot+1);unsigned slot{};
            const auto parsed=std::from_chars(token.data(),token.data()+token.size(),slot);
            if(parsed.ec!=std::errc{}||parsed.ptr!=token.data()+token.size()||slot<1||slot>LocationBookmarks::count)return result(false,"Choose a saved place1..9");
            --slot;
            if(id.starts_with("teleport.bookmark.clear.")){const bool okay=bookmarks_.clear(slot);if(okay)refresh_bookmarks();return result(okay,bookmarks_.message());}
            if(id.starts_with("teleport.bookmark.save.")){
                const auto ped=slot_value<Entity>(port_.call("PLAYER_PED_ID",{}));if(!ped)return result(false,"Player is not available");
                const auto model=port_.call("GET_ENTITY_MODEL",{ped.lo,ped.hi})[0];
                const auto position=slot_value<Vec3>(port_.call("GET_ENTITY_COORDS",{ped.lo,ped.hi,1}));
                const auto heading=float_value(port_.call("GET_ENTITY_HEADING",{ped.lo,ped.hi})[0]);
                const auto again=slot_value<Entity>(port_.call("PLAYER_PED_ID",{}));
                if(!model||again.lo!=ped.lo||again.hi!=ped.hi||port_.call("GET_ENTITY_MODEL",{ped.lo,ped.hi})[0]!=model)return result(false,"Player changed; place was not saved");
                const bool okay=bookmarks_.remember(slot,position,heading);if(okay)refresh_bookmarks();return result(okay,bookmarks_.message());
            }
            if(id.starts_with("teleport.bookmark.go.")){
                if(gameplay_busy()||appearance_diagnostic_pending()||feature_transport_busy_)return result(false,"Wait for the current player operation before travelling");
                const auto& place=bookmarks_.at(slot);if(!place)return result(false,"Save this place first");
                const bool okay=travel_.startAt(place->position,clock_,false);return result(okay,travel_.message());
            }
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
            else if(id=="wardrobe.report"){open_page("wardrobe_report",id);return result(true,wardrobe_.message());}
            else return result(false,"Unknown wardrobe operation");
            refresh_wardrobe();return result(response.ok,response.message);
        }
        if(id.starts_with("replacement.")||id.starts_with("outfit.wear.")||id=="mandy.persiststatus"||id=="mandy.persistrecover"||id=="mandy.keepclothes"||id=="mandy.keepclothesstatus"||id=="mandy.keepclothescancel"||id=="mandy.preview"||id=="mandy.previewstatus"||id=="mandy.previewcancel"||id=="mandy.autoreapply"||id=="mandy.watchreset"||id=="mandy.identity"||id=="mandy.identitystatus"||id=="mandy.identitycancel"||id=="mandy.bodyon"||id=="mandy.bodyoff"||id=="mandy.bodystatus"||id=="mandy.bodycancel") {
            if(id=="mandy.preview"&&(skin_stage_!=SkinStage::Idle||reference_pending_))return result(false,"Another appearance diagnostic is pending");
            return experiment_?accept(experiment_(id)):result(false,"Measured full-outfit experiment is not installed");
        }
        if(appearance_busy_&&(id=="mandy.apply"||id=="mandy.skin"||id=="mandy.skinrestore"||id=="mandy.skinjason"||id=="mandy.reference"||id=="mandy.preset"||id=="mandy.restore"))return result(false,"Full-outfit preparation is pending; stop it before another appearance mutation");
        if(id=="player.super_jump"){if(!super_jump_set_)return result(false,"Super jump is unavailable");const auto jump=super_jump_set_(!toggled(id));return result(jump.ok,jump.message);}
        if(id=="player.air_steering"){if(!air_steering_set_)return result(false,"Air steering is unavailable");const auto steering=air_steering_set_(!toggled(id));return result(steering.ok,steering.message);}
        if(id=="player.air_dash"){if(!air_dash_set_)return result(false,"Air dash is unavailable");const auto dash=air_dash_set_(!toggled(id));return result(dash.ok,dash.message);}
        if(id=="vehicle.hop"){if(!vehicle_hop_)return result(false,"Vehicle jump is unavailable");const auto hop=vehicle_hop_();return result(hop.ok,hop.message);}
        if(id=="player.refill_stamina"){const auto refill=cheats_.refill_stamina(clock_);return result(refill.ok,refill.message);}
        if(id=="tests.spawn.target")return live_test_spawn_?accept(live_test_spawn_()):result(false,"Test target creation is unavailable");
        if(id=="tests.flight.toggle")return flight_toggle_?accept(flight_toggle_()):result(false,"Neo flight is unavailable");        if(id=="player.model.continue")return player_model_continue_?accept(player_model_continue_()):result(false,"No model continuation is configured");
        if(id=="player.animal.charge")return animal_charge_action_?accept(animal_charge_action_()):result(false,"Animal charge controller unavailable");
        if(id=="player.animal.attack")return animal_attack_action_?accept(animal_attack_action_()):result(false,"Animal attack controller unavailable");
        if(id=="player.animal.cancel")return animal_attack_cancel_?accept(animal_attack_cancel_()):result(false,"No animal attack controller");
        if(id=="player.animal.intimidation")return animal_intimidation_set_?accept(animal_intimidation_set_(!toggled(id))):result(false,"Animal intimidation unavailable");
        if(id=="player.animal.reactions")return animal_reaction_action_?accept(animal_reaction_action_()):result(false,"Animal reaction observation unavailable");
        if(id=="player.model.attacks")return player_model_attacks_?accept(player_model_attacks_()):result(false,"Model attack-loadout installation is unavailable");
        if(id=="player.model.status")return result(true,player_model_status_?player_model_status_():"Player-model switching is unavailable");
        if(id=="player.model.recover")return player_model_recover_?accept(player_model_recover_()):result(false,"No model recovery is configured");
        if(id=="player.model.restore")return player_model_restore_?track_player_model_result(player_model_restore_(),"Original player"):result(false,"No original model has been captured");
        if(const auto choice=player_models_.find(id);choice!=player_models_.end())return player_model_apply_?track_player_model_result(player_model_apply_(choice->second),row->label):result(false,"Player-model switching is unavailable");
        if(id=="settings.drive_in_menu"){
            const bool enabled=toggles_[id]=!toggled(id);
            return result(true,enabled?"Driving with F4 open enabled":"F4 blocks driving controls");
        }
        if(id=="settings.experimental"){toggles_[id]=!toggled(id);if(!toggled(id)){if(super_jump_set_)super_jump_set_(false);if(air_dash_set_)air_dash_set_(false);if(air_steering_set_)air_steering_set_(false);world_vehicle_.cancel_vehicle();pending_equip_.reset();stop_cheats(clock_);travel_.cancel();if(armor_profile_.active()||armor_profile_.held()){const auto restored=armor_profile_.restore();return result(restored.ok,"Experimental actions disabled; "+restored.message);}}return result(true,toggled(id)?"Experimental actions enabled":"Experimental actions disabled");}
        if(id=="weapons.clip"||id=="weapons.unlimitedammo"||id=="player.stamina"){
            const bool value=!toggled(id);const auto action=id=="weapons.clip"?cheats_.set_clip(value,clock_):id=="player.stamina"?cheats_.set_stamina(value,clock_):cheats_.set_ammo(value,clock_);
            if(action.ok||!value)toggles_[id]=value;return result(action.ok,action.message);
        }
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
        if(id=="save.outfit.costume_party"||id=="save.outfit.colossus")
            return research_?accept(research_("edit_add_outfit:"+id.substr(std::string_view("save.outfit.").size()),0)):result(false,"Save broker not connected");
        if(id=="save.review"||id=="progress.review"){open_page("inspection",id);return result(true,summary_.empty()?"No save-worker reply yet":"Scroll to review every save-worker summary line");}
        if(id=="diagnostics.capabilities")return result(true,"Available bindings are checked per action; see status manifest");
        Entity ped{};
        if(std::find(row->natives.begin(),row->natives.end(),"PLAYER_PED_ID")!=row->natives.end()){
            ped=slot_value<Entity>(port_.call("PLAYER_PED_ID",{}));if(!ped)return result(false,"No current player; wait for loading");
        }
        if(id=="player.repair"){port_.call("CLEAR_PED_BLOOD_DAMAGE",{ped.lo,ped.hi});return result(true,"Blood cleanup requested; permanent model damage and clothing changes are separate");}
        if(id=="world.doors"){if(!nearby_doors_set_)return result(false,"Nearby-door service is unavailable");return accept(nearby_doors_set_(!toggled(id)));}
        if(id=="world.weather.random"){port_.call("SET_RANDOM_WEATHER_TYPE",{0,0});return result(true,"Native weather change requested; story weather may override it");}
        if(id.starts_with("world.weather.type.")){
            const auto name=std::string_view(id).substr(std::string_view("world.weather.type.").size());
            const auto* type=std::find_if(std::begin(kWeatherTypes),std::end(kWeatherTypes),[&](const auto& t){return t.id==name;});
            if(type==std::end(kWeatherTypes))return result(false,"Unknown weather type");
            if(classic_.snow()){snow_prior_weather_.reset();classic_.set_snow(0,clock_);}
            return force_weather_type(weather_joaat(type->id),type->label);
        }
        if(id=="world.weather.keep"){
            const bool on=!toggled(id);port_.call("_SET_WEATHER_TYPE_FROZEN",{on?1ull:0ull});toggles_[id]=on;
            return result(true,on?"Weather kept: the weather cycle and mission scripts no longer change it":"Weather unfrozen; the weather cycle can change it again");
        }
        if(id=="world.weather.reset"){
            snow_prior_weather_.reset();
            if(classic_.snow())classic_.set_snow(0,clock_);
            if(classic_.rain())classic_.set_rain(0,clock_);
            if(classic_.wind()>=0.f){classic_.set_wind(-1.f,clock_);numbers_["world.wind"]=-1;}
            return release_weather();
        }
        if(id=="player.heal"||id=="player.sethealth"){
            int amount=static_cast<int>(number("player.health"));
            if(id=="player.heal")amount=static_cast<int>(port_.call("GET_ENTITY_MAX_HEALTH",{ped.lo,ped.hi,0})[0]);
            if(amount<1||amount>10000)return result(false,"Refused invalid maximum health");
            port_.call("SET_ENTITY_HEALTH",{ped.lo,ped.hi,static_cast<std::uint64_t>(amount),0,0,0,0});
            const auto current=slot_value<Entity>(port_.call("PLAYER_PED_ID",{}));
            if(current.lo!=ped.lo||current.hi!=ped.hi)return result(false,"Player changed during health refill; request was not repeated");
            const auto actual=port_.call("GET_ENTITY_HEALTH",{ped.lo,ped.hi})[0];
            if(actual<=10000){health_snapshot_.actor=ped;health_snapshot_.current=actual;health_snapshot_.observed_ms=clock_;health_snapshot_.available=true;
                if(id=="player.heal"){health_snapshot_.maximum=static_cast<std::uint64_t>(amount);health_snapshot_.maximum_available=true;}}
            return result(actual==static_cast<std::uint64_t>(amount),actual==static_cast<std::uint64_t>(amount)?"Health restored: "+std::to_string(actual):"Health refill unconfirmed: requested "+std::to_string(amount)+", read "+std::to_string(actual)+"; request was not repeated");
        }
        if(id=="player.god"||id=="player.autoheal"){
            toggles_[id]=!toggled(id);
            if(id=="player.god"){
                // Enabling invincibility can itself mask the original damage flag.
                if(toggled(id)&&damage_qualified_)protect_damage(ped);
                port_.call("SET_ENTITY_INVINCIBLE",{ped.lo,ped.hi,toggled(id)?1ull:0ull});
                if(!toggled(id)&&damage_qualified_)restore_damage_prior();
            }
            if(id=="player.god"&&!toggled(id)&&damage_prior_)damage_restore_pending_=true;
            return result(true,row->label+(toggled(id)?" requested ON":" requested OFF")+"; gameplay effect requires testing");
        }
        if(id=="wanted.cap"||id=="wanted.apply"){
            port_.call("SET_MAX_WANTED_LEVEL",{static_cast<std::uint64_t>(number("wanted.cap"))});
            return result(true,"Wanted cap readback: "+std::to_string(port_.call("GET_MAX_WANTED_LEVEL",{})[0]));
        }
        if(id=="npc.riot"||id=="npc.manhunt"||id=="npc.mutiny"||id=="npc.offduty"){
            if(!npc_control_)return result(false,"NPC controls unavailable");
            const auto reply=npc_control_(id=="npc.offduty"?"npc.retire":id=="npc.riot"?"npc.attack":"npc.both",
                id=="npc.mutiny"||id=="npc.offduty"?2u:1u,5,2);
            return result(reply.ok,reply.message);
        }
        if(id=="npc.attack"||id=="npc.report"||id=="npc.both"||id=="npc.retire"||id=="npc.stop"){
            if(!npc_control_)return result(false,"NPC controls unavailable");
            const auto reply=npc_control_(id,static_cast<unsigned>(number("npc.scope")),
                static_cast<unsigned>(number("npc.stars")),static_cast<unsigned>(number("npc.intensity")));
            return result(reply.ok,reply.message);
        }
        if(id=="wanted.rogue"||id=="wanted.crossfire"||id=="wanted.resist"){
            if(!conflict_)return result(false,"Combat unavailable");
            const auto reply=conflict_(id=="wanted.resist",id=="wanted.rogue");return result(reply.ok,reply.message);
        }
        if(id=="wanted.responders"||id=="wanted.nearby"){
            if(!mark_responders_)return result(false,"Police and military targeting unavailable");
            const auto reply=mark_responders_(id=="wanted.nearby");return result(reply.ok,reply.message);
        }
        if(id=="wanted.mark"||id=="wanted.five"||id=="wanted.patrol"){
            if(!mark_npc_)return result(false,"NPC incident reporting unavailable");
            const auto reply=mark_npc_(id=="wanted.mark"?1u:5u,id=="wanted.patrol");return result(reply.ok,reply.message);
        }
        if(id=="wanted.transfer"){
            if(!transfer_heat_)return result(false,"Transfer Heat is unavailable");
            const auto reply=transfer_heat_();return result(reply.ok,reply.message);
        }
        if(id=="wanted.set"){
            if(!wanted_level_set_)return result(false,"Wanted-level control unavailable");const auto response=wanted_level_set_(static_cast<unsigned>(number("wanted.level")));return result(response.ok,response.message);
        }
        if(id=="wanted.clear"){if(wanted_level_set_){const auto response=wanted_level_set_(0);return result(response.ok,response.message);}port_.call("CLEAR_PLAYER_WANTED_LEVEL",{ped.lo,ped.hi});return result(true,"Wanted readback: "+std::to_string(port_.call("GET_PLAYER_WANTED_LEVEL",{ped.lo,ped.hi})[0]));}
        if(id=="wanted.read")return result(true,"Wanted: "+std::to_string(port_.call("GET_PLAYER_WANTED_LEVEL",{ped.lo,ped.hi})[0])+" cap: "+std::to_string(port_.call("GET_MAX_WANTED_LEVEL",{})[0]));
        if(id=="player.read"){
            const auto actual=port_.call("GET_ENTITY_HEALTH",{ped.lo,ped.hi})[0];
            const bool has_maximum=port_.available("GET_ENTITY_MAX_HEALTH");
            const auto maximum=has_maximum?port_.call("GET_ENTITY_MAX_HEALTH",{ped.lo,ped.hi,0})[0]:0;
            const auto current=slot_value<Entity>(port_.call("PLAYER_PED_ID",{}));
            if(current.lo!=ped.lo||current.hi!=ped.hi||actual>10000)return result(false,"Player changed or health was invalid during observation");
            health_snapshot_.actor=ped;health_snapshot_.current=actual;health_snapshot_.observed_ms=clock_;health_snapshot_.available=true;
            health_snapshot_.maximum=maximum;health_snapshot_.maximum_available=has_maximum&&maximum>0&&maximum<=10000;
            return result(true,"Health: "+std::to_string(actual));
        }
        if(id=="teleport.read"||id=="teleport.save"||id=="diagnostics.probe"){
            Vec3 p=slot_value<Vec3>(port_.call("GET_ENTITY_COORDS",{ped.lo,ped.hi,1}));
            numbers_["teleport.x"]=p.x;numbers_["teleport.y"]=p.y;numbers_["teleport.z"]=p.z;
            if(id=="teleport.save"){saved_=p;heading_=float_value(port_.call("GET_ENTITY_HEADING",{ped.lo,ped.hi})[0]);has_saved_=true;}
            return result(true,position(p)+(id=="teleport.save"?" remembered":""));
        }
        if(id.rfind("vehicle.",0)==0){
            auto veh=slot_value<Entity>(port_.call("GET_VEHICLE_PED_IS_USING",{ped.lo,ped.hi,0}));if(!veh)return result(false,"Not using a vehicle");
            if(id=="vehicle.fix"||id=="vehicle.clean"){
                if(gameplay_busy()||appearance_diagnostic_pending()||feature_transport_busy_||travel_.active()||features_.active())return result(false,"Wait for the current player operation before changing the vehicle");
                const auto reply=world_vehicle_.request(id=="vehicle.fix"?"repair":"clean",0,clock_);
                if(reply.ok&&reply.pending){vehicle_resume_at_=clock_+250;show(false);}return result(reply.ok,reply.message);
            }
            if(id=="vehicle.read")return result(true,"Vehicle token "+std::to_string(port_.call("GET_ENTITY_MODEL",{veh.lo,veh.hi})[0])+" engine "+std::to_string(float_value(port_.call("GET_VEHICLE_ENGINE_HEALTH",{veh.lo,veh.hi})[0])));
            return result(true,"Vehicle action requested; effect unverified");
        }
        if(id=="world.clock"&&timed_weather_.enabled())timed_weather_.reset_interval(static_cast<unsigned>(number("world.weather.hours")));
        if(id=="world.clock")port_.call("SET_CLOCK_TIME",{static_cast<std::uint64_t>(number("world.hour")),static_cast<std::uint64_t>(number("world.minute")),0,0});
        if(id=="world.clock"||id=="world.read")return result(true,"Clock: "+std::to_string(port_.call("GET_CLOCK_HOURS",{})[0])+":"+std::to_string(port_.call("GET_CLOCK_MINUTES",{})[0]));
        if(id=="world.normal"||id=="world.speedapply"){port_.call("SET_TIME_SCALE",{fslot(id=="world.normal"?1.f:static_cast<float>(number("world.speed")))});return result(true,"Time scale requested");}
        return result(false,"Feature has no action implementation");
    }
    void held_tick() {
        if(!toggled("player.god")&&!toggled("player.autoheal"))return;
        auto ped=slot_value<Entity>(port_.call("PLAYER_PED_ID",{}));if(!ped)return;
        if(toggled("player.god")){
            if(damage_qualified_&&(!damage_prior_||damage_prior_->ped.lo!=ped.lo||damage_prior_->ped.hi!=ped.hi||clock_>=damage_next_)){
                damage_next_=clock_+500;protect_damage(ped);
            }
            port_.call("SET_ENTITY_INVINCIBLE",{ped.lo,ped.hi,1});
        }
        if(toggled("player.autoheal")){
            auto max=port_.call("GET_ENTITY_MAX_HEALTH",{ped.lo,ped.hi,0})[0];
            if(max>0&&max<=10000&&port_.call("GET_ENTITY_HEALTH",{ped.lo,ped.hi})[0]<max)port_.call("SET_ENTITY_HEALTH",{ped.lo,ped.hi,max,0,0,0,0});
        }
    }
    void advance(std::uint64_t now) {
        clock_=now;
        sync_player_model_result(now);
        if(story_destination_&&!story_queued_&&now>=story_poll_){
            story_poll_=now+200;
            const auto busy=port_.checked_call("IS_PLAYER_SWITCH_IN_PROGRESS",{});
            const bool ready=busy.state==NativeCallState::Returned&&!(busy.values[0]&255)&&story_persona()==story_destination_;
            story_confirmations_=ready?story_confirmations_+1:0;
            if(story_confirmations_>=2){
                last_=story_destination_==jason_story?"Playing as Jason":"Playing as Lucia";
                story_destination_=0;wardrobe_changed();
            }else if(now>=story_deadline_){
                story_destination_=0;last_="Story switch not confirmed. No retry sent.";
            }
        }
        if(sandbox_){toggles_["sandbox.noclip"]=sandbox_->mode()==SandboxController::Mode::Noclip;toggles_["sandbox.free_camera"]=sandbox_->mode()==SandboxController::Mode::FreeCamera;}
        if(damage_restore_pending_&&damage_qualified_)restore_damage_prior();
        const bool weather_due=timed_weather_.needs_sample(now);
        const bool safe=(weather_due||story_.locks_due(now))&&free_play();
        if(weather_due){
            if(!weather_qualified_||!port_.available("SET_RANDOM_WEATHER_TYPE")||explicit_weather())timed_weather_.stop();
            else if(timed_weather_.advance(port_,clock_qualified_,now,safe))port_.call("SET_RANDOM_WEATHER_TYPE",{0,0});
        }
        {auto tick=story_.advance(now,open_?page_:std::string{},safe);for(const auto& [id,value]:tick.seeds)numbers_[id]=value;if(!tick.message.empty())last_=tick.message;}
        if(now>=character_scope_next_){character_scope_next_=now+500;
            bool lucia=false;if(port_.available("GET_PLAYER_INDEX")&&port_.available("VI_GET_PLAYER_CHARACTER_HASH"))lucia=static_cast<std::uint32_t>(port_.call("VI_GET_PLAYER_CHARACTER_HASH",{port_.call("GET_PLAYER_INDEX",{})[0]})[0])==kLuciaPerschar;
            if(lucia!=logical_lucia_){logical_lucia_=lucia;pages_["character.models"]=pages_["character.models.full"];
                if(!lucia)std::erase_if(pages_["character.models"],[](const Row& row){return row.id.starts_with("mandy.")||row.id.starts_with("replacement.");});
                if(!lucia&&page_=="replacement.models")set_page("character.models");
                else if(page_=="character.models")reconcile_navigation();
            }
        }

        const bool catalog_pending=wardrobe_.pending();wardrobe_.advance(now);if(catalog_pending!=wardrobe_.pending())wardrobe_changed();
        if(features_.active()&&!features_.read_only()&&!toggled("settings.experimental"))features_.cancel();
        const auto feature_message=features_.message();features_.advance(now);if(feature_message!=features_.message())last_=features_.message();
        advance_weapon_selection(now);
        if(vehicle_mods_.advance(now)){refresh_vehicle_mods();reconcile_navigation();last_=vehicle_mods_.message();}
        cheats_.advance(now,gameplay_busy()||travel_.active()||features_.active()||features_.audit_guard_active()||owned_armor_.active()||armor_profile_.active());
        classic_.advance(now,gameplay_busy()||travel_.active()||features_.active()||owned_armor_.active()||armor_profile_.active(),static_cast<float>(number("player.runspeed")),static_cast<float>(number("vehicle.speedmult")));
        if(world_vehicle_.traffic()||world_vehicle_.peds()||world_vehicle_.ambient())world_vehicle_.advance(gameplay_busy()||travel_.active()||features_.active(),static_cast<float>(number("world.controls.traffic.value")),static_cast<float>(number("world.controls.peds.value")),static_cast<float>(number("world.controls.ambient.value")));
        if(owned_armor_.active()&&!toggled("settings.experimental"))owned_armor_.cancel();const auto armor_message=owned_armor_.message();owned_armor_.advance(now);if(armor_message!=owned_armor_.message())last_=owned_armor_.message();
        const auto profile_message=armor_profile_.message();armor_profile_.advance(now);if(profile_message!=armor_profile_.message())last_=armor_profile_.message();
        const auto previous_travel=travel_.message();travel_.advance(now);if(previous_travel!=travel_.message())last_=travel_.message();
        for(auto& row:pages_["teleport"])if(row.id=="teleport.unfreeze")row.label=travel_.freeze_owned()?(travel_.release_retry_ready()?"Retry player release":"Player release / status"):"Unfreeze player";
        if(benchmark_.active()&&!toggled("settings.experimental"))benchmark_.cancel(travel_);
        const auto benchmark_message=benchmark_.message();benchmark_.advance(travel_,now);if(benchmark_message!=benchmark_.message())last_=benchmark_.message();
        advance_reference(now);
        if(const auto money=live_money_.advance(now,toggled("settings.experimental"),open_&&page_=="money");!money.empty())last_=money;
        if(const auto heat=live_heat_.advance(now);!heat.empty())last_=heat;
        sync_live_toggles();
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
    void configure_features(FeatureHooks hooks){features_.configure(std::move(hooks));cheats_.configure([this](){const auto q=features_.profile();return TrainerCheatProfile{q.native_profile_verified&&q.no_reload_verified,q.native_profile_verified&&q.stamina_verified,q.native_profile_verified&&q.weapon_ammo_verified&&q.weapon_selection_verified};},[this](std::uint32_t key,int target,std::uint64_t now){for(std::size_t i=0;i<features_.catalogue().count(CatalogueKind::Weapon);++i)if(features_.catalogue().at(CatalogueKind::Weapon,i)->key==key){const auto before=features_.ammo_request_token();const auto action=features_.selected_ammo(i,target,true,now);return TrainerCheatResult{action.ok,action.message,features_.ammo_request_token()!=before?features_.ammo_request_token():0};}return TrainerCheatResult{false,"Current weapon is outside the registered index"};},[this](){return features_.ammo_confirmed_token();});}
    void configure_owned_armor(OwnedArmorHooks hooks){owned_armor_.configure(std::move(hooks));}
    void configure_armor_profile(ArmorProfileHooks hooks){armor_profile_.configure(std::move(hooks));}
    void configure_user_appearance(std::function<std::optional<ActionResult>(const std::string&)> callback,
        std::function<void(const std::string&,bool)> completed={}){user_appearance_=std::move(callback);user_appearance_result_=std::move(completed);}
    std::optional<Vec3> remembered_position()const{return has_saved_?std::optional{saved_}:std::nullopt;}
    void configure_bookmarks(LocationBookmarks::Save save){bookmarks_.configure(std::move(save));}
    bool load_bookmarks(const json::Value& value){const bool okay=bookmarks_.load(value);if(okay)refresh_bookmarks();return okay;}
    const LocationBookmarks& bookmarks()const{return bookmarks_;}
    void configure_sandbox(SandboxController* controller){sandbox_=controller;if(sandbox_)sandbox_->hold_distance(static_cast<float>(numbers_["sandbox.distance"]));}
    void configure_sandbox_observer(std::function<ActionResult()> observer){sandbox_observe_=std::move(observer);}
    void configure_nearby_doors(std::function<bool()> enabled,std::function<ActionResult(bool)> set,std::function<std::string()> blocked){nearby_doors_enabled_=std::move(enabled);nearby_doors_set_=std::move(set);nearby_doors_blocked_=std::move(blocked);}
    void configure_animal_intimidation(std::function<bool()> enabled,std::function<ActionResult(bool)> set){animal_intimidation_enabled_=std::move(enabled);animal_intimidation_set_=std::move(set);}
    void configure_animal_charge(std::function<ActionResult()> charge){animal_charge_action_=std::move(charge);}
    void configure_animal_attack(std::function<ActionResult()> attack,std::function<ActionResult()> cancel,std::function<ActionResult()> reactions={}){animal_attack_action_=std::move(attack);animal_attack_cancel_=std::move(cancel);animal_reaction_action_=std::move(reactions);}
    void configure_reticle_travel(std::function<ActionResult()> action){reticle_travel_action_=std::move(action);}
    void configure_model_attacks(std::function<ActionResult()> action){player_model_attacks_=std::move(action);}
    void configure_live_tests(std::function<ActionResult()> spawn,std::function<ActionResult()> continuation){live_test_spawn_=std::move(spawn);player_model_continue_=std::move(continuation);}
    void configure_flight_toggle(std::function<ActionResult()> toggle){flight_toggle_=std::move(toggle);}    void configure_sandbox_controls(std::function<bool()> read,std::function<bool(bool)> write){sandbox_armed_=std::move(read);sandbox_arm_=std::move(write);}
    void set_key_caption(std::function<std::string(std::string_view)> caption){key_caption_=std::move(caption);}
    void configure_gesture_test(std::function<ActionResult(bool)> test){gesture_test_=std::move(test);}
    void configure_control_hint_hooks(std::function<std::string(std::string_view)> caption,std::function<std::string(std::string_view)> description,std::function<ActionResult(const std::string&,int)> action){
        hint_caption_=std::move(caption);hint_description_=std::move(description);hint_action_=std::move(action);
    }
    // One read-only row per hint in the file, after the settings rows.
    void configure_control_hints(std::vector<std::pair<std::string,std::string>> live){
        auto& rows=pages_["sandbox.hints"];rows=control_hint_settings();
        for(auto& [id,label]:live)rows.push_back({std::move(id),std::move(label),Kind::Info});
        reconcile_navigation();
    }
    void configure_powers(std::function<ActionResult()> blast,std::function<std::string()> blast_blocked,
        std::function<bool()> jump_enabled,std::function<ActionResult(bool)> jump_set,std::function<std::string()> jump_blocked){
        force_blast_=std::move(blast);force_blast_blocked_=std::move(blast_blocked);super_jump_enabled_=std::move(jump_enabled);super_jump_set_=std::move(jump_set);super_jump_blocked_=std::move(jump_blocked);
    }
    void configure_lightning(std::function<ActionResult()> run,std::function<std::string()> blocker){lightning_=std::move(run);lightning_blocked_=std::move(blocker);}
    void configure_force_slam(std::function<ActionResult()> run,std::function<std::string()> blocker){force_slam_=std::move(run);force_slam_blocked_=std::move(blocker);}
    void transfer_lock(bool locked){transfer_locked_=locked;}
    using NpcControl=std::function<ActionResult(std::string_view,unsigned,unsigned,unsigned)>;
    void configure_npc_control(NpcControl fn){npc_control_=std::move(fn);}
    void configure_conflict(std::function<ActionResult(bool,bool)> fn){conflict_=std::move(fn);}
    void configure_mark_responders(std::function<ActionResult(bool)> mark){mark_responders_=std::move(mark);}
    void configure_mark_npc(std::function<ActionResult(unsigned,bool)> mark){mark_npc_=std::move(mark);}
    void configure_transfer_heat(std::function<ActionResult()> transfer){transfer_heat_=std::move(transfer);}
    void configure_wanted_level(std::function<ActionResult(unsigned)> set,std::function<std::optional<unsigned>()> read,std::function<std::string()> blocked={}){wanted_level_set_=std::move(set);wanted_level_read_=std::move(read);wanted_level_blocked_=std::move(blocked);}
    void configure_world_profile(std::function<bool()> profile){world_vehicle_.configure(std::move(profile));}
    void configure_air_dash(std::function<bool()> enabled,std::function<ActionResult(bool)> set,std::function<std::string()> blocked){air_dash_enabled_=std::move(enabled);air_dash_set_=std::move(set);air_dash_blocked_=std::move(blocked);}
    void configure_air_steering(std::function<bool()> enabled,std::function<ActionResult(bool)> set,std::function<std::string()> blocked){air_steering_enabled_=std::move(enabled);air_steering_set_=std::move(set);air_steering_blocked_=std::move(blocked);}
    void configure_vehicle_controls(std::function<VehicleControlQualification()> profile){world_vehicle_.configure_vehicle(std::move(profile));}
    void configure_story_switch(std::function<ActionResult(std::uint32_t)> fn){request_story_=std::move(fn);}
    bool switching_story()const{return story_destination_!=0;}
    bool story_queued()const{return story_queued_;}
    void dispatch_story_switch(std::uint64_t now,bool released){
        if(!story_queued_||now<story_poll_)return;
        auto cancel=[&](const std::string& message){story_queued_=false;story_destination_=0;last_=message;};
        if(now>=story_deadline_){cancel("Switch expired before the controls were released");return;}
        if(!released||open_||wardrobe_.pending()||(player_model_pending_&&player_model_pending_()))return;
        auto busy=port_.checked_call("IS_PLAYER_SWITCH_IN_PROGRESS",{});
        const auto expected=story_destination_==jason_story?lucia_story:jason_story;
        if(busy.state!=NativeCallState::Returned||(busy.values[0]&255)||story_persona()!=expected||!request_story_){
            cancel("Story player changed before the switch");return;
        }
        story_queued_=false;
        story_poll_=now+300;story_deadline_=now+15000;
        auto reply=request_story_(story_destination_);
        if(!reply.ok)cancel(reply.message);
    }
    void configure_motion_guard(std::function<std::string(const std::string&)> guard){motion_guard_=std::move(guard);}
    bool vehicle_control_pending()const{return world_vehicle_.vehicle_pending();}
    const WorldVehicleResult& vehicle_control_result()const{return world_vehicle_.vehicle_result();}
    void advance_vehicle_controls(std::uint64_t now,bool allowed){if(now>=vehicle_resume_at_){const auto before=world_vehicle_.vehicle_result().message;world_vehicle_.advance_vehicle(now,allowed);if(before!=world_vehicle_.vehicle_result().message)last_=world_vehicle_.vehicle_result().message;}}
    void cancel_vehicle_controls(){world_vehicle_.cancel_vehicle();}
    bool damage_restore_pending()const{return damage_restore_pending_;}
    void configure_vehicle_hop(std::function<ActionResult()> request,std::function<std::string()> blocked){vehicle_hop_=std::move(request);vehicle_hop_blocked_=std::move(blocked);}
    void configure_player_models(const std::vector<UserModel>& models,std::function<ActionResult(std::uint64_t)> apply,std::function<ActionResult()> restore,std::function<ActionResult()> recover,std::function<std::string()> status,std::function<std::string()> blocked,std::function<bool()> pending){
        player_model_result_waiting_=false;player_model_result_footer_.clear();
        player_model_apply_=std::move(apply);player_model_restore_=std::move(restore);player_model_recover_=std::move(recover);player_model_status_=std::move(status);player_model_blocked_=std::move(blocked);player_model_pending_=std::move(pending);
        refresh_player_model_metadata(models);
    }
    // Metadata refresh does not replace callbacks, favorites or transaction state.
    void refresh_player_model_metadata(const std::vector<UserModel>& models){
        player_models_.clear();player_model_choices_.clear();player_model_rejections_.clear();
        for(const auto& model:models)if(model.kind=="ped"&&model.key&&!model.label.empty()){const auto id="player.model."+hex64(model.key);if(player_models_.emplace(id,model.key).second){player_model_choices_.push_back(model);if(!model.spawn_blocked_reason.empty())player_model_rejections_.emplace(id,model.spawn_blocked_reason);}}
        refresh_player_model_pages();
    }
    void set_catalog_preparation_message(std::string message){
        if(message==catalog_preparation_message_)return;catalog_preparation_message_=std::move(message);
        for(auto& [page,rows]:pages_)for(auto& row:rows)if(row.id.ends_with(".catalog.empty")||row.id=="world.spawn.empty"||(row.id.starts_with("character.playas.")&&row.id.ends_with(".empty")&&row.id!="player.model.search.empty"))row.label=catalog_preparation_message_;
    }
    void configure_model_favorites(std::vector<std::uint64_t> keys,std::function<void(const std::vector<std::uint64_t>&)> save={}){player_model_favorites_=std::move(keys);model_favorites_save_=std::move(save);model_favorites_configured_=true;refresh_player_model_pages();}
    bool set_model_favorite(std::uint64_t key,bool enabled){
        if(!player_models_.contains("player.model."+hex64(key))||(enabled&&player_model_rejections_.contains("player.model."+hex64(key))))return false;
        if(!model_favorites_configured_){for(const auto& model:player_model_choices_)if(suggested_model_favorite(model))player_model_favorites_.push_back(model.key);model_favorites_configured_=true;}
        std::erase(player_model_favorites_,key);if(enabled)player_model_favorites_.push_back(key);refresh_player_model_pages();if(model_favorites_save_)model_favorites_save_(player_model_favorites_);return true;
    }
    const std::vector<std::uint64_t>& model_favorites()const{return player_model_favorites_;}
    void refresh_player_model_pages(){
        std::erase_if(pages_,[](const auto& page){return page.first.starts_with("character.playas.group.");});player_model_titles_.clear();
        const std::string base="character.playas",animals=base+".animals",people=base+".people",favorites=base+".favorites",search=base+".search",advanced=base+".advanced",unknown=base+".unidentified",creatures=base+".creatures",unavailable=base+".unavailable";
        player_model_titles_={{animals,"Animals"},{people,"People"},{favorites,"Favorites"},{search,search_query_.empty()?"Search named models":"Models: "+search_query_},{advanced,"Model / Advanced"},{unknown,"Unidentified models"},{creatures,"Unclassified creatures"},{unavailable,"Unavailable models"}};
        pages_[base]={{"player.animal.attack","Attack nearby NPC",Kind::Action,{},true},{"player.animal.charge","Charge nearby NPC",Kind::Action,{},true},{"player.animal.cancel","Cancel animal attack",Kind::Action},{"player.animal.intimidation","Animal intimidation",Kind::Toggle,{},true},{favorites,"Favorites",Kind::Page},{animals,"Animals",Kind::Page},{people,"People",Kind::Page},{search,"Search models",Kind::Page},{"player.model.restore","Restore original player",Kind::Action,{},true},{advanced,"Advanced",Kind::Page}};
        pages_[advanced]={{"player.animal.reactions","Check nearby reactions",Kind::Action},{unavailable,"Unavailable models",Kind::Page},{unknown,"Unidentified models",Kind::Page},{creatures,"Unclassified creatures",Kind::Page},{"player.model.status","Model change status",Kind::Action},{"player.model.attacks","Restore model attack loadout",Kind::Action,{},true},{"player.model.recover","Reconcile pending change",Kind::Action},{"player.model.continue","Continue accepted change",Kind::Action,{},true}};
        pages_[animals].clear();pages_[people].clear();pages_[favorites].clear();pages_[search].clear();pages_[unknown].clear();pages_[creatures].clear();pages_[unavailable].clear();
        std::map<std::string,std::vector<UserModel>> groups;std::vector<UserModel> favorite_models;
        auto display=[](const UserModel& m){return m.family_label.empty()?m.label:m.family_label+(m.variant_label.empty()?"":" / "+m.variant_label);};
        auto unidentified=[&](const UserModel& m){const auto label=folded(m.label),category=folded(m.category);return label.starts_with("unidentified ")||label.starts_with("unknown ")||category.find("unidentified")!=std::string::npos;};
        for(const auto& model:player_model_choices_){
            const auto id="player.model."+hex64(model.key);
            if(!model.spawn_blocked_reason.empty()){pages_[unavailable].push_back({id,display(model),Kind::Action,{},true,model.spawn_blocked_reason});continue;}
            const bool explicit_favorite=model_favorites_configured_&&std::find(player_model_favorites_.begin(),player_model_favorites_.end(),model.key)!=player_model_favorites_.end();if(explicit_favorite)favorite_models.push_back(model);
            if(unidentified(model)){pages_[unknown].push_back({id,model.label,Kind::Action,{},true});continue;}
            const bool animal=model.category=="Animals"||model.category.starts_with("Animals /");auto category=model.category;
            if(animal){category=category.substr(7);const auto first=category.find_first_not_of(" /");category=first==std::string::npos?"":category.substr(first);}
            else if(category=="Other models"||category=="Humans"||category=="People")category.clear();
            const bool unclassified=model.category=="Animals / Other species"||model.category.starts_with("Animals / Other species /");
            groups[(unclassified?creatures:animal?animals:people)+"|"+(unclassified?std::string{}:category)].push_back(model);if(unclassified)continue;
            const auto label=display(model);if(search_query_.empty()||folded(model.label+" "+model.family_label+" "+model.variant_label).find(folded(search_query_))!=std::string::npos)pages_[search].push_back({id,label,Kind::Action,{},true});
            if(!model_favorites_configured_&&suggested_model_favorite(model))favorite_models.push_back(model);
        }
        auto sort_rows=[](auto& rows){std::sort(rows.begin(),rows.end(),[](const auto&a,const auto&b){return a.label==b.label?a.id<b.id:a.label<b.label;});};
        auto paginate=[&](const std::string& parent,std::vector<Row> rows){sort_rows(rows);if(rows.size()<=64){for(auto& row:rows)pages_[parent].push_back(std::move(row));return;}
            for(std::size_t first=0;first<rows.size();first+=64){const auto end=std::min(first+64,rows.size());const auto chunk="character.playas.group.chunk."+hex64(user_model_key(parent))+"."+std::to_string(first/64);player_model_titles_[chunk]=rows[first].label+" - "+rows[end-1].label;pages_[parent].push_back({chunk,player_model_titles_[chunk],Kind::Page});pages_[chunk]={rows.begin()+first,rows.begin()+end};}};
        auto families=[&](const std::string& parent,const std::vector<UserModel>& models){
            std::map<std::string,std::vector<UserModel>> grouped;for(const auto& model:models)grouped[model.family_id.empty()?"model:"+hex64(model.key):model.family_id].push_back(model);std::vector<Row> rows;
            for(auto& [family,variants]:grouped){std::sort(variants.begin(),variants.end(),[](const auto&a,const auto&b){return a.key<b.key;});const auto& first=variants.front();const auto label=first.family_label.empty()?first.label:first.family_label;
                if(variants.size()==1){rows.push_back({"player.model."+hex64(first.key),label,Kind::Action,{},true});continue;}
                const auto page="character.playas.group.family."+hex64(user_model_key(parent+"|"+family));player_model_titles_[page]=label;pages_[page].clear();rows.push_back({page,label,Kind::Page});std::map<std::string,unsigned> used;
                for(const auto& model:variants){auto variant=model.variant_label.empty()?model.label:model.variant_label;const auto count=++used[variant];if(count>1)variant+=" ("+std::to_string(count)+")";pages_[page].push_back({"player.model."+hex64(model.key),variant,Kind::Action,{},true});}
            }sort_rows(rows);for(auto& row:rows)pages_[parent].push_back(std::move(row));
        };
        std::set<std::string> linked;
        for(const auto& [group,models]:groups){const auto bar=group.find('|');auto parent=group.substr(0,bar);const auto category=group.substr(bar+1);std::string path;std::size_t first=0;
            while(first<category.size()){const auto end=category.find('/',first);auto label=category.substr(first,end==std::string::npos?std::string::npos:end-first);const auto left=label.find_first_not_of(' '),right=label.find_last_not_of(' ');label=left==std::string::npos?"Models":label.substr(left,right-left+1);path+="/"+label;const auto page="character.playas.group.category."+hex64(user_model_key(group.substr(0,bar)+path));player_model_titles_[page]=label;if(linked.insert(page).second){pages_[page].clear();pages_[parent].push_back({page,label,Kind::Page});}parent=page;if(end==std::string::npos)break;first=end+1;}
            families(parent,models);
        }
        families(favorites,favorite_models);pages_[favorites].push_back({"models.favorite.add","Add current model to favorites",Kind::Action,{"PLAYER_PED_ID","GET_ENTITY_MODEL"}});pages_[favorites].push_back({"models.favorite.remove","Remove current model from favorites",Kind::Action,{"PLAYER_PED_ID","GET_ENTITY_MODEL"}});
        auto unknown_rows=std::move(pages_[unknown]);pages_[unknown].clear();paginate(unknown,std::move(unknown_rows));sort_rows(pages_[search]);
        sort_rows(pages_[unavailable]);
        for(const auto& page:{animals,people,unknown,creatures,unavailable})if(pages_[page].empty())pages_[page].push_back({page+".empty",catalog_preparation_message_,Kind::Info});
        if(pages_[search].empty())pages_[search].push_back({"player.model.search.empty","No matching named models",Kind::Info});reconcile_navigation();
    }

    void configure_user_models(std::vector<UserModel> models,std::function<ActionResult(const UserModel&,std::uint64_t)> spawn){
        model_spawn_=std::move(spawn);refresh_user_model_metadata(std::move(models));
    }
    std::size_t model_catalog_count()const{return user_models_.size();}
    std::size_t model_candidate_count()const{return static_cast<std::size_t>(std::count_if(user_models_.begin(),user_models_.end(),[](const auto& row){return row.second.spawn_blocked_reason.empty();}));}
    void refresh_user_model_metadata(std::vector<UserModel> models){
        auto& rows=pages_["world.spawn"];rows.clear();user_models_.clear();
        auto& rejected=pages_["world.spawn.unavailable"];rejected.clear();
        presentation_titles_["world.spawn.unavailable"]="Unavailable models";
        for(auto& model:models){const auto id="world.spawn."+model.kind+"."+hex64(model.key);
            auto& target=model.spawn_blocked_reason.empty()?rows:rejected;
            target.push_back({id,model.label+" ("+model.kind+")",Kind::Action,{},true,!model.spawn_blocked_reason.empty()?model.spawn_blocked_reason:model.kind=="vehicle"?"Use the prepared Vehicles catalogue for vehicle creation":""});user_models_.emplace(id,std::move(model));}
        sort_choices(rows);sort_choices(rejected);
        if(!rejected.empty())rows.push_back({"world.spawn.unavailable","Unavailable models",Kind::Page});
        if(rows.empty())rows.push_back({"world.spawn.empty",catalog_preparation_message_,Kind::Info});reconcile_navigation();
    }
    std::optional<Vec3> casino_roof()const{return casino_roof_;}
    void configure_casino(std::function<void(Vec3)> save,std::optional<Vec3> roof={}){save_casino_=std::move(save);if(roof&&valid_casino_roof(*roof))casino_roof_=*roof;}
    ActionResult start_queued_travel(Vec3 target,bool ground,int lower_mode=0){
        if(lower_mode)return result(false,"Lower-floor travel disabled after live stall; no relocation sent");
        if(!toggled("settings.experimental")||appearance_busy_||appearance_diagnostic_pending()||features_.active()||owned_armor_.active()||armor_profile_.held()||travel_.active())return result(false,"Queued travel requires a qualified idle player; no relocation sent");
        const bool accepted=lower_mode?travel_.startBelowRoof(target,clock_,lower_mode==1):travel_.startAt(target,clock_,ground);
        if(accepted){saved_=travel_.origin();has_saved_=true;}return result(accepted,travel_.message());
    }
    void configure_navigation(std::function<bool()> qualified){travel_.configure(std::move(qualified));}
    void configure_navigation_deferred_moves(std::function<bool()> qualified,std::function<std::uint64_t()> clock){travel_.configure_bounded_deferred_moves(std::move(qualified),std::move(clock));}
    void configure_navigation_owner(std::function<bool(std::uint32_t)> enter,std::function<void()> leave,std::function<bool()> qualified,std::function<std::optional<std::uint32_t>(std::uint32_t)> lookup={},std::function<void()> request_owner_tick={}){travel_.configure_owner_context(std::move(enter),std::move(leave),std::move(qualified),std::move(lookup),std::move(request_owner_tick));}
    void configure_benchmark(std::function<bool()> qualified){benchmark_.configure(std::move(qualified));}
    void configure_benchmark_storage(BenchmarkScene::Save save,BenchmarkScene::Load load){benchmark_.configure_storage(std::move(save),std::move(load));}
    bool load_benchmark_reference(){return !travel_.active()&&benchmark_.load_saved();}
    const BenchmarkScene& benchmark()const{return benchmark_;}
    const ArmorProfile& armor_profile()const{return armor_profile_;}
    const OwnedArmor& owned_armor()const{return owned_armor_;}
    bool load_feature_catalogue(const std::string& text){const bool okay=features_.load(text);if(okay){for(auto& [page,rows]:pages_){(void)page;for(auto& row:rows){const auto kind=row.id=="weapons.item"?CatalogueKind::Weapon:row.id=="vehicle.item"?CatalogueKind::Vehicle:CatalogueKind::Armor;if(row.id=="weapons.item"||row.id=="vehicle.item"||row.id=="armor.item"){const auto count=features_.catalogue().count(kind);row.maximum=count?static_cast<double>(count-1):0;if(number(row.id)>row.maximum)numbers_[row.id]=0;}}}}if(okay){auto& unknown=pages_["weapons.unidentified"];unknown.clear();
        for(const auto* entry:features_.catalogue().entries(CatalogueKind::Weapon))if(entry->label.starts_with("Unidentified "))
            unknown.push_back({"weapons.unknown."+hex32(static_cast<std::uint32_t>(entry->key)).substr(2),entry->label});
        if(unknown.empty())unknown.push_back({"weapons.unidentified.empty","All loaded weapon entries have supplied names",Kind::Info});
        const auto* selected=features_.catalogue().at(CatalogueKind::Weapon,static_cast<std::size_t>(number("weapons.item")));
        if(!selected||selected->label.starts_with("Unidentified "))for(std::size_t i=0;i<features_.catalogue().count(CatalogueKind::Weapon);++i){const auto* entry=features_.catalogue().at(CatalogueKind::Weapon,i);if(entry&&!entry->label.starts_with("Unidentified ")){numbers_["weapons.item"]=static_cast<double>(i);break;}}
    }if(okay)refresh_feature_pages();last_=features_.message();return okay;}
    const CatalogueFeatures& features()const{return features_;}
    void cancel_features(){features_.cancel();owned_armor_.cancel();if(armor_profile_.active()||armor_profile_.held())armor_profile_.restore();}
private:
    std::function<std::optional<ActionResult>(const std::string&)> user_appearance_;
    std::function<void(const std::string&,bool)> user_appearance_result_;std::string current_user_request_;
    bool appearance_cleanup_only_{};
    NativePort& port_; Research research_; Appearance appearance_; AppearanceExperiment experiment_;WardrobeModel wardrobe_;WaypointTravel travel_;BenchmarkScene benchmark_{port_};CatalogueFeatures features_;TrainerCheats cheats_{port_};OwnedArmor owned_armor_;ArmorProfile armor_profile_{port_};bool appearance_busy_{},selective_capability_{},feature_transport_busy_{};
    std::optional<Vec3> casino_roof_;std::function<void(Vec3)> save_casino_;
    static bool valid_casino_roof(Vec3 p){return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z)&&std::abs(p.x)<20000&&std::abs(p.y)<20000&&p.z>-1000&&p.z<2000;}
    MissionScripts missions_;
    StoryMemory mission_memory_;
    TimedWeather timed_weather_;bool clock_qualified_{};
    bool explicit_weather()const{
        return weather_forced_||toggled("world.weather.keep")||classic_.rain()||classic_.snow()||classic_.wind()>=0;
    }
    bool free_play(){
        if(!toggled("settings.experimental")||appearance_busy_||appearance_diagnostic_pending()||
           feature_transport_busy_||travel_.active()||benchmark_.active()||wardrobe_.pending()||
           (player_model_pending_&&player_model_pending_())||!missions_.free_play())return false;
        for(const auto name:{"GET_PLAYER_INDEX","VI_GET_PLAYER_CHARACTER_HASH","PLAYER_PED_ID","GET_ENTITY_HEALTH"})
            if(!port_.available(name))return false;
        const auto lead=static_cast<std::uint32_t>(port_.call("VI_GET_PLAYER_CHARACTER_HASH",{port_.call("GET_PLAYER_INDEX",{})[0]})[0]);
        if(lead!=TrainingLevels::kCharacters[0]&&lead!=TrainingLevels::kCharacters[1])return false;
        const auto ped=slot_value<Entity>(port_.call("PLAYER_PED_ID",{}));
        if(!ped)return false;
        const auto health=port_.call("GET_ENTITY_HEALTH",{ped.lo,ped.hi})[0];
        return health>0&&health<=100000;
    }
    bool editing_amount_{};
    bool weather_type_qualified_{},weather_freeze_qualified_{};BodyShape* body_shape_{};std::uint32_t weather_forced_{},weather_story_{};
    StoryStats story_{port_};
    LiveMoney live_money_;LiveHeat live_heat_;
    void sync_live_toggles(){for(const auto* id:{"money.lock","money.lockbank"})toggles_[id]=live_money_.toggled(id);for(const auto* id:{"wanted.heat.clothing","wanted.heat.appearance","wanted.heat.vehicle"})toggles_[id]=live_heat_.toggled(id);}
    ClassicCheats classic_{port_};std::optional<std::uint32_t> snow_prior_weather_;
    static std::optional<ClassicToggle> classic_toggle(std::string_view id){
        static const std::map<std::string_view,ClassicToggle> ids{{"player.noragdoll",ClassicToggle::NoRagdoll},{"player.invisible",ClassicToggle::Invisible},
            {"player.policeignore",ClassicToggle::PoliceIgnore},{"player.everyoneignore",ClassicToggle::EveryoneIgnore},{"wanted.never",ClassicToggle::NeverWanted},{"wanted.lock",ClassicToggle::WantedLock},
            {"vehicle.god",ClassicToggle::VehicleGod},{"vehicle.infinitefuel",ClassicToggle::InfiniteFuel},{"world.freezetime",ClassicToggle::FreezeTime},
            {"world.keepclear",ClassicToggle::KeepClear},{"world.nocops",ClassicToggle::NoCops}};
        const auto found=ids.find(id);return found==ids.end()?std::nullopt:std::optional<ClassicToggle>{found->second};
    }
    ActionResult force_weather_type(std::uint32_t hash,std::string_view name){
        std::string label(name);
        for(const auto& type:kWeatherTypes)if(weather_joaat(type.id)==hash)label=type.label;
        auto weather=[&](const char* native){return static_cast<std::uint32_t>(port_.call(native,{})[0]);};
        const auto before=weather("GET_NEXT_WEATHER_TYPE_HASH_NAME");
        if(!weather_forced_)weather_story_=before;
        // now, persistent, no override transition, clouds switched at once.
        port_.call("SET_WEATHER_TYPE",{hash,1,1,0,fslot(0.f),2,0});
        if(toggled("world.weather.keep"))port_.call("_SET_WEATHER_TYPE_FROZEN",{1});
        const auto prev=weather("GET_PREV_WEATHER_TYPE_HASH_NAME"),next=weather("GET_NEXT_WEATHER_TYPE_HASH_NAME");
        if(next!=hash&&prev==before&&next==before)return result(false,label+" was not taken: the game has not loaded this weather type");
        weather_forced_=hash;
        if(next!=hash)return result(true,label+" requested; the game substituted weather "+hex32(next));
        return result(true,label+(toggled("world.weather.keep")?" set and kept":" set; story events can still change it"));
    }
    ActionResult release_weather(){
        if(weather_freeze_qualified_&&port_.available("_SET_WEATHER_TYPE_FROZEN"))port_.call("_SET_WEATHER_TYPE_FROZEN",{0});toggles_["world.weather.keep"]=false;
        port_.call("CLEAR_OVERRIDE_WEATHER",{});port_.call("CLEAR_WEATHER_TYPE_PERSIST",{});
        // A forced type outside the story cycle stays persistent through the
        // clears; setting a cycle weather the cycle's way (now, not
        // persistent) hands control back.
        const auto forced=std::exchange(weather_forced_,0u),story=std::exchange(weather_story_,0u);
        if(forced&&weather_type_qualified_){
            auto weather=[&](const char* native){return static_cast<std::uint32_t>(port_.call(native,{})[0]);};
            auto stuck=[&]{return weather("GET_PREV_WEATHER_TYPE_HASH_NAME")==forced&&weather("GET_NEXT_WEATHER_TYPE_HASH_NAME")==forced;};
            if(stuck()&&story&&story!=forced)port_.call("SET_WEATHER_TYPE",{story,1,0,0,fslot(0.f),0,0});
            if(stuck()){port_.call("SET_RANDOM_WEATHER_TYPE",{0,0});const auto next=weather("GET_NEXT_WEATHER_TYPE_HASH_NAME");if(next&&next!=forced)port_.call("SET_WEATHER_TYPE",{next,1,0,0,fslot(0.f),0,0});}
            if(stuck())return result(false,"Weather overrides cleared, but the forced weather is still holding; try again after a moment");
        }
        return result(true,"Weather overrides cleared; the story's weather cycle resumes");
    }
    // The weather snow forced goes back to what was set before it.
    void end_snow_weather(){
        const auto prior=snow_prior_weather_.value_or(0u);snow_prior_weather_.reset();
        if(prior)force_weather_type(prior,"Previous weather");
        else if(weather_qualified_)release_weather();
    }
    bool restored_lucia_{},damage_qualified_{},weather_qualified_{},logical_lucia_{true},damage_restore_pending_{};std::uint64_t damage_next_{},character_scope_next_{};
    struct DamagePrior{Entity ped;std::uint64_t model;bool can_damage;bool restore_sent{};};std::optional<DamagePrior> damage_prior_;
    void restore_damage_prior(){
        if(!damage_prior_||!damage_qualified_)return;
        damage_restore_pending_=true;const auto prior=*damage_prior_;const auto old=prior.ped;
        try{
            if(!(port_.call("DOES_ENTITY_EXIST",{old.lo,old.hi})[0]&0xff)||port_.call("GET_ENTITY_MODEL",{old.lo,old.hi})[0]!=prior.model){last_="Damage restoration awaits the original player/model; no replacement was modified";return;}
            if(!damage_prior_->restore_sent){damage_prior_->restore_sent=true;port_.call("SET_ENTITY_CAN_BE_DAMAGED",{old.lo,old.hi,prior.can_damage?1ull:0ull});}
            if(port_.call("GET_ENTITY_MODEL",{old.lo,old.hi})[0]==prior.model&&((port_.call("GET_ENTITY_CAN_BE_DAMAGED",{old.lo,old.hi})[0]&0xff)!=0)==prior.can_damage){damage_prior_.reset();damage_restore_pending_=false;}
            else last_="Damage restoration is awaiting readback; submitted request was not repeated";
        }catch(...){last_="Damage restoration readback unavailable; ownership retained without retry";}
    }
    void protect_damage(Entity ped){
        const auto model=port_.call("GET_ENTITY_MODEL",{ped.lo,ped.hi})[0];if(!model)return;
        if(damage_prior_&&(damage_prior_->ped.lo!=ped.lo||damage_prior_->ped.hi!=ped.hi||damage_prior_->model!=model))restore_damage_prior();
        if(damage_restore_pending_|| (damage_prior_&&(damage_prior_->ped.lo!=ped.lo||damage_prior_->ped.hi!=ped.hi||damage_prior_->model!=model)))return;
        if(!damage_prior_)damage_prior_=DamagePrior{ped,model,(port_.call("GET_ENTITY_CAN_BE_DAMAGED",{ped.lo,ped.hi})[0]&0xff)!=0};
        if(port_.call("GET_ENTITY_MODEL",{ped.lo,ped.hi})[0]==model&&(port_.call("GET_ENTITY_CAN_BE_DAMAGED",{ped.lo,ped.hi})[0]&0xff))port_.call("SET_ENTITY_CAN_BE_DAMAGED",{ped.lo,ped.hi,0});
    }
    static std::string catalog_action(CatalogueKind kind,const CatalogueEntry& entry){return std::string(kind==CatalogueKind::Weapon?"weapons.select.":"vehicle.select.")+hex64(entry.key)+":"+hex32(entry.state);}
    std::map<std::string,std::string> feature_titles_;
    std::vector<std::string> details_lines_;
    std::string catalog_preparation_message_{"No models or items in the prepared data"};
    std::string search_query_,weapon_selection_message_{"No weapon selected"};
    bool weapon_selection_verified_{};
    struct PendingEquip{std::size_t index;Entity player;std::uint64_t model;unsigned phase;};std::optional<PendingEquip> pending_equip_;
    static std::string folded(std::string value){for(auto& c:value)if(c>='A'&&c<='Z')c=static_cast<char>(c-'A'+'a');return value;}
    bool name_matches(const CatalogueEntry& item)const{return search_query_.empty()||folded(item.label).find(folded(search_query_))!=std::string::npos;}
    void advance_weapon_selection(std::uint64_t now){
        if(!pending_equip_||features_.active())return;const auto request=*pending_equip_;
        if(request.phase){weapon_selection_verified_=features_.verified();weapon_selection_message_=weapon_selection_verified_?"Selected weapon equipped":"Weapon equip was not confirmed; do not repeat a pending grant";pending_equip_.reset();last_=weapon_selection_message_;return;}
        const auto actual=slot_value<Entity>(port_.call("PLAYER_PED_ID",{}));
        if(!toggled("settings.experimental")||actual.lo!=request.player.lo||actual.hi!=request.player.hi||!actual||port_.call("GET_ENTITY_MODEL",{actual.lo,actual.hi})[0]!=request.model){pending_equip_.reset();weapon_selection_message_="Player changed or actions were disabled; selected weapon was not equipped";last_=weapon_selection_message_;return;}
        const auto equip=features_.equip(request.index,now);weapon_selection_message_=equip.message;if(equip.ok)pending_equip_->phase=1;else pending_equip_.reset();last_=weapon_selection_message_;
    }
    std::map<std::string,std::string> presentation_titles_;
    static void sort_choices(std::vector<Row>& rows){
        const auto folded=[](std::string text){for(auto& c:text)if(c>='A'&&c<='Z')c=static_cast<char>(c-'A'+'a');return text;};
        std::stable_sort(rows.begin(),rows.end(),[&](const Row& a,const Row& b){const auto x=folded(a.label),y=folded(b.label);return x==y?a.id<b.id:x<y;});
    }
    // Body shape: method by Modmee, built on KLVS and Z-ROX; control names from SixNG.
    void add_body_shape_pages(){
        auto& character=pages_["character"];auto at=std::find_if(character.begin(),character.end(),[](const Row& r){return r.id=="character.models";});
        character.insert(at==character.end()?character.end():at+1,Row{"character.body","Body shape",Kind::Page});
        presentation_titles_["character.body"]="Body shape";
        auto& page=pages_["character.body"];
        for(const auto& group:kBodyGroups){
            const auto id="character.body."+std::string(group.key);page.push_back({id,std::string(group.label),Kind::Page});presentation_titles_[id]="Body shape / "+std::string(group.label);
            for(const auto& control:kBodyControls)if(control.group==group.group)pages_[id].push_back({"body.slider."+std::string(control.key),std::string(control.label),Kind::Number,{},true,{},kBodySliderMin,kBodySliderMax,5});
        }
        page.push_back({"body.slider.all_fat","Body fat (all)",Kind::Number,{},true,{},kBodySliderMin,kBodySliderMax,5});
        page.push_back({"body.slider.all_muscle","Body muscle (all)",Kind::Number,{},true,{},kBodySliderMin,kBodySliderMax,5});
        page.push_back({"body.slider.size","Body size",Kind::Number,{},true,{},kBodySizeMin,kBodySizeMax,1});
        page.push_back({"body.reset","Reset to original body",Kind::Action,{},true});
        page.push_back({"body.status","Status",Kind::Info});
        page.push_back({"body.credits","Method: Modmee, built on KLVS and Z-ROX; names: SixNG",Kind::Info});
    }
    std::string body_shape_description(const std::string& id)const{
        if(id=="body.slider.all_fat"||id=="body.slider.all_muscle")return std::string("Moves every ")+(id=="body.slider.all_fat"?"fat":"muscle")+" control of the current lead at once. Applies now; each lead keeps its own sliders.";
        if(id=="body.slider.size")return "Makes the current lead bigger, never smaller than their own size (up to 125%). At large sizes the knees may bend.";
        if(id=="body.reset")return "Puts the current lead's sliders back to the start and restores the body values the character had.";
        if(id=="body.status")return body_shape_?body_shape_->status():"Body shape is not configured for this session";
        if(id=="body.credits")return "Method from the Modmee Character Editor (used with permission), built on the research of KLVS and Z-ROX. Control names from SixNG by holdmysocks. Port via Kerosene.";
        if(id.starts_with("body.slider."))if(const auto* control=BodyShape::control(std::string_view(id).substr(12)))return "Moves the game's "+std::string(control->label)+" control above or below this character's own value. Applies now; Reset restores the original.";
        return {};
    }
    void organize_everyday_pages(){
        // Presentation only: action IDs and their dispatch remain unchanged.
        // Take a copy before regrouping so no legacy action is accidentally lost.
        const auto original=pages_;
        auto group=[&](const std::string& page,const std::string& title,std::initializer_list<const char*> ids){
            auto& output=pages_[page];output.clear();presentation_titles_[page]=title;
            for(const auto* id:ids){bool found=false;for(const auto& [source,rows]:original){(void)source;for(const auto& row:rows)if(row.id==id){output.push_back(row);found=true;break;}if(found)break;}}
        };
        pages_["character"]={{"character.models","Models & animals",Kind::Page},{"character.health","Health & stamina",Kind::Page},{"character.movement","Movement & powers",Kind::Page},
            {"player.story.switch","Switch Jason / Lucia",Kind::Action,{"GET_PLAYER_INDEX","VI_GET_PLAYER_CHARACTER_HASH","IS_PLAYER_SWITCH_IN_PROGRESS","PLAYER_PED_ID","DOES_ENTITY_EXIST"}},
            {"story","Story stats",Kind::Page},{"character_lab","Advanced",Kind::Page}};
        story_.install(pages_,presentation_titles_);
        pages_["character.models"]={{"character.playas","Animals & NPCs",Kind::Page},{"replacement.models","Lucia appearance",Kind::Page},{"mandy.autoreapply","Keep selected look",Kind::Toggle,{},true},{"player.model.restore","Restore original model",Kind::Action,{},true}};
        pages_["character.models.full"]=pages_["character.models"];
        presentation_titles_["character.models"]="Models & animals";
        presentation_titles_["armor.more"]="Armor / Advanced";presentation_titles_["armor.clothing"]="Armor appearance";
        presentation_titles_["wardrobe_more"]="Wardrobe / Advanced";presentation_titles_["wardrobe.clear.menu"]="Clear clothing";
        presentation_titles_["weapons.advanced"]="Weapons / Advanced";presentation_titles_["weapons.unidentified"]="Unidentified weapons / Research";
        group("character.health","Health & stamina",{"player.heal","player.refill_stamina","player.repair","player.god","player.autoheal","player.stamina"});
        pages_["character.health"].push_back({"character.health.advanced","Advanced",Kind::Page});
        group("character.health.advanced","Health / Advanced",{"player.health","player.sethealth","player.read"});
        group("character.movement","Movement & powers",{"sandbox.telekinesis","player.super_jump","player.super_jump_speed","player.super_jump_hold","player.super_jump_forward","player.super_jump_high","player.super_jump_launch","player.super_jump_float","player.neo_flight","player.flight_speed","player.flight_mode","player.air_dash","player.air_dash_count","player.air_steering","sandbox"});
        for(auto& row:pages_["character.movement"]){if(row.id=="sandbox.telekinesis")row.label="Telekinesis";if(row.id=="sandbox")row.label="Free movement & camera";}
        presentation_titles_["behavior"]="Character behavior";
        pages_["behavior"]={
            {"wanted","Wanted & heat",Kind::Page},{"behavior.police","Police behavior",Kind::Page},
            {"npc","NPC aggression",Kind::Page},{"behavior.fun","Fun presets",Kind::Page},
            {"npc.stop","Stop and restore roles",Kind::Action}};
        group("wanted","Wanted & heat",{"wanted.current","wanted.transfer","wanted.clear","wanted.never","wanted.level","wanted.set","wanted.cap","wanted.apply"});
        group("behavior.police","Police behavior",{"wanted.responders","wanted.patrol"});
        auto& patrol=pages_["behavior.police"];
        patrol.insert(patrol.begin(),{
            {"player.policeignore","Police ignore you",Kind::Toggle,{},true},
            {"world.nocops","No random police",Kind::Toggle,{},true},
            {"npc.offduty","Take nearby responders off duty",Kind::Action},
            {"npc.stop","Stop and restore roles",Kind::Action}});
        group("behavior.fun","Fun presets",{"wanted.crossfire","wanted.rogue","wanted.resist","wanted.nearby","wanted.mark","wanted.five"});
        auto& fun=pages_["behavior.fun"];
        fun.insert(fun.begin(),{
            {"npc.riot","Everyone berserk",Kind::Action},
            {"npc.manhunt","Everyone berserk + 5 stars",Kind::Action},
            {"npc.mutiny","Responders berserk + 5 stars",Kind::Action}});
        fun.push_back({"npc.stop","Stop and restore roles",Kind::Action});
        presentation_titles_["npc"]="NPC aggression";
        pages_["npc"]={
            {"npc.scope","Targets",Kind::Number,{},false,{},0,2,1},
            {"npc.stars","Wanted stars",Kind::Number,{},false,{},1,5,1},
            {"npc.intensity","Aggression",Kind::Number,{},false,{},1,2,1},
            {"npc.report","Raise wanted level",Kind::Action},
            {"npc.attack","Start fights",Kind::Action},
            {"npc.both","Start fights + wanted",Kind::Action},
            {"npc.retire","Remove police status",Kind::Action},
            {"player.everyoneignore","Everyone ignores you",Kind::Toggle,{},true},
            {"npc.stop","Stop and restore roles",Kind::Action}};
        group("wanted.advanced","Wanted / Details",{"wanted.read"});
        pages_["wanted"].insert(pages_["wanted"].end(),{{"wanted.heat.level","Check red search stars",Kind::Action,{},true},{"wanted.heat.clear","Clear heat (police search)",Kind::Action,{},true},
            {"wanted.heat.identity","Clear identification icons",Kind::Action,{},true},{"wanted.heat.clothing","Hide clothing icon",Kind::Toggle,{},true},
            {"wanted.heat.appearance","Hide appearance icon",Kind::Toggle,{},true},{"wanted.heat.vehicle","Hide vehicle icon",Kind::Toggle,{},true}});
        pages_["wanted"].push_back({"wanted.advanced","Details",Kind::Page});
        // Live money beside the save editor's reload-staged money edit.
        pages_["character"].insert(pages_["character"].end()-1,{"money","Money",Kind::Page});presentation_titles_["money"]="Money";
        pages_["money"]={{"money.note","Live: changes the running game now",Kind::Info},{"money.cash","Cash",Kind::Info},{"money.bank","Bank",Kind::Info},{"money.stash","Stash",Kind::Info},{"money.total","Total",Kind::Info},
            {"money.amount","Amount",Kind::Number,{},false,{},0,static_cast<double>(kWalletSteps.size()-1),1},
            {"money.custom","Type custom amount",Kind::Action},
            {"money.add","Add cash (live)",Kind::Action,{},true},{"money.remove","Remove cash (live)",Kind::Action,{},true},{"money.set","Set cash (live)",Kind::Action,{},true},
            {"money.pay","Pay cash through the game (live)",Kind::Action,{},true},{"money.deposit","Deposit into bank (live)",Kind::Action,{},true},
            {"money.lock","Lock cash (live)",Kind::Toggle,{},true},{"money.lockbank","Lock bank (live)",Kind::Toggle,{},true},{"money.read","Read balances now",Kind::Action},
            {"saves.advanced","Save-file money (applies on reload)",Kind::Page}};
        numbers_["money.amount"]=1;
        // The appearance laboratories are still callable, but never intermixed
        // with supported model selection or health controls.
        pages_["character_lab"].clear();
        const std::vector<std::pair<std::string,std::string>> labs={{"appearance","Appearance & outfit research"},{"models","Player-model research"},{"body","Body & identity research"},{"reference","Reference character research"},{"lookup","Lookup research"},{"npc","NPC wardrobe research"},{"status","Status & coverage"}};
        for(const auto& [key,label]:labs){const auto page="character_lab."+key;pages_[page].clear();presentation_titles_[page]=label;pages_["character_lab"].push_back({page,label,Kind::Page});}
        for(const auto& row:original.at("character_lab")){
            std::string key="status";
            if(row.id.starts_with("jason.npc."))key="npc";
            else if(row.id.starts_with("mandy.reference"))key="reference";
            else if(row.id.starts_with("mandy.skin")||row.id=="mandy.modelprobe")key="models";
            else if(row.id.starts_with("mandy.body")||row.id.starts_with("mandy.identity")||row.id=="mandy.physicalmale")key="body";
            else if(row.id=="mandy.mode"||row.id=="mandy.apply")key="lookup";
            else if(row.id=="mandy.preview"||row.id=="replacement.vicki"||row.id=="mandy.preset"||row.id=="mandy.restore"||row.id.starts_with("mandy.keepclothes")||row.id=="mandy.watchreset"||row.id.starts_with("mandy.preview"))key="appearance";
            pages_["character_lab."+key].push_back(row);
        }
        // Workflow controls remain adjacent: configure, apply, reset. We sort
        // item catalogs, never these transaction-oriented controls.
        group("sandbox","Free movement & camera",{"sandbox.noclip","sandbox.free_camera","sandbox.speed","sandbox.fov","sandbox.stop","sandbox.keys"});
        group("sandbox.advanced","Movement / Advanced",{"sandbox.recover","sandbox.observe"});pages_["sandbox"].push_back({"sandbox.advanced","Advanced",Kind::Page});
        group("sandbox.telekinesis","Telekinesis",{"sandbox.armed","sandbox.hold","sandbox.release","sandbox.pull","sandbox.distance","sandbox.throw","sandbox.blast","sandbox.slam","sandbox.lightning","sandbox.throw_speed","sandbox.stop","sandbox.telek_keys","sandbox.hints","sandbox.gestures","sandbox.keyboard"});pages_["sandbox.telekinesis"].push_back({"sandbox.advanced","Advanced",Kind::Page});
        group("world.time","Time of day",{"world.hour","world.minute","world.clock"});
        group("world.weather.controls","Weather",{"world.weather.types","world.weather.keep","world.weather.random","world.weather.reset"});
        auto& weather=pages_["world.weather.controls"];
        weather.insert(weather.end()-1,{{"world.weather.timer","Timed random weather",Kind::Toggle,{"SET_RANDOM_WEATHER_TYPE","GET_GAME_TIMER","GET_CLOCK_HOURS","GET_CLOCK_MINUTES"},true},
            {"world.weather.hours","Change every",Kind::Number,{},false,{},1,24,1}});
        numbers_.try_emplace("world.weather.hours",3);
        presentation_titles_["world.weather.types"]="Set weather";
        for(const auto& type:kWeatherTypes)pages_["world.weather.types"].push_back({"world.weather.type."+std::string(type.id),std::string(type.label),Kind::Action,{"SET_WEATHER_TYPE","GET_PREV_WEATHER_TYPE_HASH_NAME","GET_NEXT_WEATHER_TYPE_HASH_NAME"},true});
        group("world.speed.controls","Game speed",{"world.speed","world.speedapply","world.normal"});
        pages_["world"]={{"world.time","Time of day",Kind::Page},{"world.weather.controls","Weather",Kind::Page},{"world.speed.controls","Game speed",Kind::Page},{"world.controls.population","Population",Kind::Page},{"world.doors","Open nearby doors",Kind::Toggle},{"world.advanced","Advanced",Kind::Page}};
        group("world.advanced","World / Advanced",{"world.spawn","world.read"});
        pages_["teleport"].push_back({"teleport.reach","Distant streaming reach (m)",Kind::Number,{},false,{},1000,telekinesis_range_metres,1000});numbers_["teleport.reach"]=telekinesis_range_metres;
        pages_["teleport"].push_back({"teleport.stream_wait","Distant ground wait per step (ms)",Kind::Number,{},false,{},200,3000,100});numbers_["teleport.stream_wait"]=600;
        group("teleport","Teleport",{"teleport.waypoint","teleport.reticle","teleport.reach","teleport.stream_wait","teleport.bookmarks","teleport.save","teleport.restore","teleport.cancel","teleport.unfreeze"});pages_["teleport"].push_back({"teleport.advanced","Advanced",Kind::Page});
        group("teleport.advanced","Teleport / Advanced",{"teleport_coords","teleport.casino"});
        group("teleport_coords","Coordinates",{"teleport.x","teleport.y","teleport.z","teleport.apply","teleport.applyground","teleport.note"});
        pages_["tools"]={{"saves","Save tools (experimental)",Kind::Page},{"tools.options","Controls & options",Kind::Page},{"about","About ProjectMandy",Kind::Page},{"tools.advanced","Advanced",Kind::Page}};
        group("tools.options","Controls & options",{"settings.experimental","sandbox.shortcuts"});
        pages_["tools.options"].push_back({"settings.drive_in_menu","Drive with F4 open",Kind::Toggle,{},true});
        group("tools.advanced","Tools / Advanced",{"diagnostics","tools.live_tests","progress","tools.cheats"});
        std::erase_if(pages_["diagnostics"],[](const Row& row){return row.id=="settings.experimental"||row.id=="sandbox.shortcuts";});
        group("saves","Save tools / Experimental",{"save.snapshot","save.inspect","save.review","save.persistence"});pages_["saves"].push_back({"saves.advanced","Edit snapshot / Advanced",Kind::Page});
        group("saves.advanced","Save edits / Advanced",{"save.health","save.edithealth","save.owner","save.account","save.money","save.editmoney","save.ammo_index","save.ammo","save.editammo","save.outfit.costume_party","save.outfit.colossus","save.apply"});
        group("weapons.controls","Ammo & equipment",{"weapons.unlimitedammo","weapons.clip","weapons.ammo","weapons.setammo","weapons.identify","weapons.details"});
        pages_["weapons.controls"].insert(pages_["weapons.controls"].begin(),{"weapons.unlimitedammo","Unlimited ammo",Kind::Toggle,{},true});
        pages_["weapons.controls"].push_back({"weapons.advanced","Advanced",Kind::Page});
        group("vehicle.controls","Current vehicle",{"vehicle.fix","vehicle.clean","vehicle.hop","vehicle.mods","vehicle.controls.doors","vehicle.controls.lights","vehicle.controls.motion"});
        pages_["vehicle.controls"].push_back({"vehicle.advanced","Advanced",Kind::Page});
        presentation_titles_["vehicle.advanced"]="Vehicles / Advanced";
        pages_["vehicle.advanced"]={{"vehicle.read","Current vehicle details",Kind::Action,{"PLAYER_PED_ID","GET_VEHICLE_PED_IS_USING","GET_ENTITY_MODEL","GET_VEHICLE_ENGINE_HEALTH"}},
            {"vehicle.item","Catalog entry",Kind::Number,{},false,{},0,0,1},{"vehicle.spawn","Spawn selected entry",Kind::Action,{},true},
            {"vehicle.enter","Enter spawned vehicle",Kind::Action,{},true},{"vehicle.status","Spawn status"},{"vehicle.cancel","Cancel pending spawn"}};
        group("armor.more","Armor / Advanced",{"armor.profile","armor.restoreprofile","armor.profilestatus","armor.status","armor.read"});
        pages_["weapons.advanced"]={{"weapons.inspection","Inventory details",Kind::Page},{"weapons.manual","Manual grants / Research",Kind::Page},{"weapons.validation","Audit qualification",Kind::Page},{"weapons.unidentified","Unidentified entries",Kind::Page},{"weapons.cancel","Cancel pending weapon action"}};
        group("weapons.inspection","Inventory details",{"weapons.read","weapons.audit","weapons.selectedammo","weapons.status","weapons.editor"});
        group("weapons.manual","Manual grants / Research",{"weapons.item","weapons.give","weapons.equip","weapons.setselectedammo","weapons.giveall","weapons.replace"});
        group("weapons.validation","Audit qualification",{"weapons.auditbind","weapons.auditunbind"});
        group("vehicle.controls.speed","Speed & power",{"vehicle.controls.boost.value","vehicle.controls.boost","vehicle.controls.power.value","vehicle.controls.power","vehicle.controls.maxspeed.value","vehicle.controls.maxspeed"});
        group("vehicle.controls.gravity","Gravity / Experimental",{"vehicle.controls.gravity.off","vehicle.controls.gravity.on"});
        group("vehicle.controls.motion","Driving",{"vehicle.controls.engine.on","vehicle.controls.engine.off","vehicle.controls.stop","vehicle.controls.upright"});
        pages_["vehicle.controls.motion"].push_back({"vehicle.controls.speed","Speed & power",Kind::Page});pages_["vehicle.controls.motion"].push_back({"vehicle.controls.gravity","Gravity (experimental)",Kind::Page});
        group("diagnostics.benchmark","Benchmark tools",{"benchmark.capture","benchmark.return","benchmark.check","benchmark.cancel","benchmark.import","benchmark.export"});
        group("diagnostics","Diagnostics",{"diagnostics.probe","diagnostics.capabilities","diagnostics.status","diagnostics.note"});pages_["diagnostics"].push_back({"diagnostics.benchmark","Benchmark tools",Kind::Page});
        group("tools.live_tests.models","Model tests",{"character.playas","player.model.status","player.model.attacks","player.model.continue","player.model.recover"});
        group("tools.live_tests.powers","Power tests",{"tests.spawn.target","tests.flight.toggle","sandbox.observe","sandbox.telekinesis","sandbox.stop"});
        group("tools.live_tests.travel","Travel tests",{"teleport_coords","teleport.unfreeze","vehicle"});
        pages_["tools.live_tests"]={{"tools.live_tests.models","Models",Kind::Page},{"tools.live_tests.powers","Powers",Kind::Page},{"tools.live_tests.travel","Travel & vehicles",Kind::Page},{"tests.note","Explicit tests only; pending actions are never resent",Kind::Info}};
        add_classic_cheat_rows();
        // Retain removed presentation rows for typed automation. Moving an
        // action into a cleaner workflow must not silently remove its ID.
        std::set<std::string> retained;for(const auto& [page,rows]:pages_){(void)page;for(const auto& row:rows)retained.insert(row.id);}
        for(const auto& [page,rows]:original){(void)page;for(const auto& row:rows)if(row.kind!=Kind::Page&&retained.insert(row.id).second)pages_["legacy.routes"].push_back(row);}
        // Legacy automation uses these pages but they are not visible routes.
        pages_["character.full"]=pages_["character"];
        refresh_feature_pages();
    }
    void add_classic_cheat_rows(){
        auto before=[&](const std::string& page,const std::string& anchor,std::initializer_list<Row> rows){
            auto& output=pages_[page];auto at=std::find_if(output.begin(),output.end(),[&](const Row& row){return row.id==anchor;});
            output.insert(at,rows);
        };
        before("character","character_lab",{{"character.cheats","Classic cheats",Kind::Page}});
        presentation_titles_["character.cheats"]="Classic cheats";
        pages_["character.cheats"]={{"player.noragdoll","No ragdoll",Kind::Toggle,{},true},{"player.invisible","Invisible",Kind::Toggle,{},true},
            {"player.runspeed","Run speed (the game caps it at 1.15x)",Kind::Number,{},true,{},1,1.15,.05}};
        before("wanted","wanted.cap",{{"wanted.lock","Lock wanted level",Kind::Toggle,{},true}});
        before("vehicle.controls","vehicle.advanced",{{"vehicle.god","Vehicle invincible",Kind::Toggle,{},true},{"vehicle.speedmult","Vehicle speed multiplier",Kind::Number,{},true,{},1,5,.5},
            {"vehicle.refuel","Refuel",Kind::Action,{},true},{"vehicle.infinitefuel","Infinite fuel",Kind::Toggle,{},true},{"vehicle.unlock","Unlock without key",Kind::Action,{},true}});
        pages_["world.speed.controls"].push_back({"world.freezetime","Freeze time",Kind::Toggle,{},true});
        before("world.weather.controls","world.weather.reset",{{"world.weather.rain","Rain",Kind::Page},{"world.weather.snow","Snow",Kind::Page},
            {"world.wind","Wind strength (-1 lets the weather decide)",Kind::Number,{},true,{},-1,12,1},{"world.wind.apply","Apply wind",Kind::Action,{},true}});
        presentation_titles_["world.weather.rain"]="Rain";presentation_titles_["world.weather.snow"]="Snow";
        auto& rain=pages_["world.weather.rain"];rain.clear();
        for(int level=0;level<static_cast<int>(std::size(kClassicRain));++level)rain.push_back({"world.weather.rain."+std::to_string(level),std::string(kClassicRain[level].label),Kind::Action,{},true});
        auto& snow=pages_["world.weather.snow"];snow.clear();
        for(int level=0;level<static_cast<int>(std::size(kClassicSnow));++level)snow.push_back({"world.weather.snow."+std::to_string(level),std::string(kClassicSnow[level].label),Kind::Action,{},true});
        before("world.controls.population","world.controls.note",{{"world.cleararea","Clear the area (300 m)",Kind::Action,{},true},{"world.keepclear","Keep the area clear",Kind::Toggle,{},true}});
        numbers_.try_emplace("player.runspeed",1.);numbers_.try_emplace("vehicle.speedmult",1.);numbers_.try_emplace("world.wind",-1.);
    }
    void refresh_feature_pages(){
        std::erase_if(pages_,[](const auto& page){return page.first.starts_with("weapons.catalog.")||page.first.starts_with("vehicle.catalog.");});
        feature_titles_.clear();
        for(const auto kind:{CatalogueKind::Weapon,CatalogueKind::Vehicle}){
            const std::string root=kind==CatalogueKind::Weapon?"weapons":"vehicle";
            auto& main=pages_[root];main.clear();
            main.push_back({root+".search","Search by name",Kind::Page});
            auto& found=pages_[root+".search"];found.clear();for(std::size_t i=0;i<features_.catalogue().count(kind);++i){const auto* item=features_.catalogue().at(kind,i);if(name_matches(*item))found.push_back({catalog_action(kind,*item),item->label,Kind::Action,{},true});}
            sort_choices(found);
            if(found.empty())found.push_back({root+".search.empty","No matching indexed names",Kind::Info});
            feature_titles_[root+".search"]=search_query_.empty()?"Search indexed names":"Search: "+search_query_;
            std::map<std::string,std::vector<std::pair<std::size_t,const CatalogueEntry*>>> categories;
            for(std::size_t i=0;i<features_.catalogue().count(kind);++i){const auto* item=features_.catalogue().at(kind,i);categories[item->category.empty()?"Other":item->category].push_back({i,item});}
            unsigned n=0;for(const auto& [label,items]:categories){const auto page=root+".catalog."+std::to_string(n++);const auto readable=(label=="registered_weapon"||label=="weapon")?std::string("All weapons"):label=="vehicle"?std::string("All vehicles"):readable_item_name(label,"Other",n);feature_titles_[page]=(kind==CatalogueKind::Weapon?"Weapons / ":"Vehicles / ")+readable;main.push_back({page,readable,Kind::Page});auto& rows=pages_[page];rows.clear();
                for(const auto& indexed:items)rows.push_back({catalog_action(kind,*indexed.second),indexed.second->label,Kind::Action,{},true});sort_choices(rows);
            }
            if(categories.empty())main.push_back({root+".catalog.empty",catalog_preparation_message_,Kind::Info});
            if(kind==CatalogueKind::Weapon)main.push_back({"armor","Body armor",Kind::Page});
            main.push_back({root+".controls",kind==CatalogueKind::Weapon?"Ammo & equipment":"Current vehicle",Kind::Page});
            if(kind==CatalogueKind::Vehicle)main.push_back({"vehicle.mods","Customize vehicle",Kind::Page});
        }
        reconcile_navigation();
    }
    std::function<ActionResult(std::string)> studio_action_;
    std::array<std::string,studio::slots> slot_labels_{};
    HairCatalog hairstyles_;
    std::function<ActionResult(HairChoice)> keep_hair_;
    WardrobeBodyTag studio_body_{WardrobeBodyTag::Unknown};
    std::string clothing_query_;
    std::vector<Row> clothing_index_;
    std::vector<std::pair<std::string,std::string>> studio_worn_;
    void refresh_worn(){
        auto& rows=pages_["wardrobe.clear.menu"];
        rows.clear();
        rows.push_back({"wardrobe.worn.info",studio_worn_.empty()?"No worn items indexed":"Wearing now / select one to remove",Kind::Info});
        for(const auto& [id,label]:studio_worn_)rows.push_back({id,label,Kind::Action,{},true});
        rows.push_back({"wardrobe.clear","All clothing",Kind::Action,{},true});
    }
    bool show_garment(const WardrobeItem& item)const{
        if(!studio_action_||!item.application_mapped||studio_body_==WardrobeBodyTag::Unknown)return true;
        return item.body==WardrobeBodyTag::Any||item.body==studio_body_;
    }
    void refresh_clothing_search(){
        auto& out=pages_["wardrobe.search"];out.clear();
        const auto term=folded(clothing_query_);
        wardrobe_titles_["wardrobe.search"]=term.empty()?"Search by name":"Search / "+clothing_query_;
        if(!term.empty())for(const auto& row:clothing_index_)if(folded(row.label).find(term)!=std::string::npos){
            out.push_back(row);if(out.size()==100){out.push_back({"wardrobe.narrow","First 100 matches. Type more to narrow",Kind::Info});break;}
        }
        if(out.empty())out.push_back({"wardrobe.search.empty",term.empty()?"Press / and type a name":"No matches. Press / to search",Kind::Info});
    }
    void organize_garments(const WardrobeCategory& category,std::vector<Row>& rows){
        if(!studio_action_)return;
        for(auto& row:rows){
            auto copy=row;copy.label=category.label+" / "+copy.label;clothing_index_.push_back(std::move(copy));
        }
        if(rows.size()<=48)return;
        auto source=std::move(rows);rows.clear();
        for(std::size_t i=0;i<source.size();i+=40){
            const auto end=std::min(i+40,source.size());
            const auto label=source[i].label.substr(0,15)+" - "+source[end-1].label.substr(0,15)+" ("+std::to_string(i+1)+"-"+std::to_string(end)+")";
            const auto page="wardrobe.range."+category.id+"."+std::to_string(i);
            wardrobe_titles_[page]=category.label+" / "+std::to_string(i+1)+"-"+std::to_string(end);
            pages_[page].assign(source.begin()+i,source.begin()+end);
            rows.push_back({page,label,Kind::Page});
        }
    }
    std::map<std::string,std::size_t> wardrobe_variants_;
    std::map<std::string,std::vector<WardrobeItem>> wardrobe_variant_cache_;
    template<class Item>static std::string verified_variant_group(const Item& item){
        if constexpr(requires{item.family_id;item.family_verified;item.variant_verified;})if(item.family_verified&&item.variant_verified&&!item.family_id.empty())return item.category+":definition:"+item.family_id+":"+std::to_string(static_cast<unsigned>(item.body));
        if constexpr(requires{item.variant_group;item.variant_group_verified;})if(item.variant_group_verified&&!item.variant_group.empty())return item.category+":"+item.variant_group;
        return "individual:"+item.id;
    }
    std::vector<const WardrobeItem*> wardrobe_variant_group(const std::string& action)const{
        const auto group=wardrobe_variant_cache_.find(action);if(group==wardrobe_variant_cache_.end())return {};
        std::vector<const WardrobeItem*> result;for(const auto& item:group->second)result.push_back(&item);return result;
    }
    void wardrobe_changed(){wardrobe_dirty_=true;if(open_&&page_.starts_with("wardrobe"))refresh_wardrobe();}
    void refresh_wardrobe(){
        wardrobe_dirty_=false;
        std::erase_if(pages_["legacy.routes"],[](const Row& row){return row.id.starts_with("wardrobe.pick.");});
        std::erase_if(pages_,[](const auto& page){return page.first.starts_with("wardrobe.range.")||page.first.starts_with("wardrobe.open.")||page.first.starts_with("wardrobe.family.")||page.first.starts_with("wardrobe.style.")||page.first.starts_with("wardrobe.styles.");});
        const auto* category=wardrobe_.category();const auto* item=wardrobe_.item();const auto visible=wardrobe_.visible_items();
        wardrobe_variant_cache_.clear();std::map<std::string,std::string> variant_rows;
        for(const auto& c:wardrobe_.categories())if(c.kind==WardrobeKind::Clothing)for(const auto* part:wardrobe_.visible_items(c.id))if(part->key&&show_garment(*part)){const auto [row,inserted]=variant_rows.emplace(verified_variant_group(*part),"wardrobe.pick."+part->id);(void)inserted;wardrobe_variant_cache_[row->second].push_back(*part);}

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
        main.push_back({"wardrobe.clear.menu","Clear clothing",Kind::Page});
        main.push_back({"wardrobe.reset","Undo clothing change",Kind::Action,{},true});
        main.push_back({"wardrobe.costumes","Costumes",Kind::Page});
        pages_["wardrobe.costumes"]={{"outfit.wear.colossus","Colossus (full, loose cape and cowl)",Kind::Action,{},true},
            {"outfit.wear.colossus_light","Colossus (no cape or cowl)",Kind::Action,{},true},
            {"outfit.wear.costume_party","Superhero suit: Costume Party (Jason)",Kind::Action,{},true}};
        pages_["wardrobe.clear.menu"]={{"wardrobe.clear","All clothing",Kind::Action,{},true}};
        wardrobe_titles_.clear();clothing_index_.clear();
        if(studio_action_){
            main.insert(main.begin(),{{"wardrobe.search","Search clothing  /",Kind::Page},{"wardrobe.live","Live preview",Kind::Toggle},
                {"wardrobe.outfits","Outfits",Kind::Page}});
            if(keep_hair_){
                main.insert(main.begin()+2,Row{"wardrobe.hair","Hairstyles",Kind::Page});
                wardrobe_titles_["wardrobe.hair"]="Hairstyles";
                auto& styles=pages_["wardrobe.hair"];styles.clear();
                for(const auto& [id,style]:hairstyles_)if(style.body==studio_body_)
                    styles.push_back({id,style.name,Kind::Action,{},true});
                std::sort(styles.begin(),styles.end(),[](const Row& a,const Row& b){return a.label<b.label;});
                if(styles.empty())styles.push_back({"hair.empty",hairstyles_.empty()?"Hair catalog unavailable":"Choose Lucia or Jason",Kind::Info});
            }
            wardrobe_titles_["wardrobe.outfits"]="Outfits";
            wardrobe_titles_["wardrobe.save"]="Save current outfit";
            auto& outfits=pages_["wardrobe.outfits"];outfits={{"wardrobe.save","Save current outfit",Kind::Page},{"wardrobe.costumes","Costumes",Kind::Page}};
            auto& save=pages_["wardrobe.save"];save.clear();
            for(unsigned i=0;i<studio::slots;++i){
                auto name=std::to_string(i+1)+"  "+(slot_labels_[i].empty()?std::string("Empty"):slot_labels_[i]);
                save.push_back({"studio.save."+std::to_string(i),name,Kind::Action,{},true});
                if(!slot_labels_[i].empty())outfits.push_back({"studio.load."+std::to_string(i),name,Kind::Action,{},true});
            }
            for(unsigned i=0;i<studio::looks.size();++i)outfits.push_back({"studio.look."+std::to_string(i),studio::looks[i].name,Kind::Action,{},true});
        }
        const auto first_category=main.size();
        for(const auto& c:wardrobe_.categories())if(c.kind==WardrobeKind::Clothing){
            const auto page="wardrobe.open."+c.id;wardrobe_titles_[page]=c.label;main.push_back({page,c.label,Kind::Page});
            pages_["wardrobe.clear.menu"].push_back({"wardrobe.clear.category."+c.id,c.label,Kind::Action,{},true});
            auto& choices=pages_[page];choices.clear();
            {
                std::set<std::string> grouped;
                for(const auto* choice:wardrobe_.visible_items(c.id)){
                    if(!show_garment(*choice))continue;
                    // Only identical native item keys share a variant selector.
                    // Distinct items with the same display name stay separate.
                    if(!choice->key){choices.push_back({"wardrobe.wear."+choice->id,choice->label,Kind::Action,{},true});continue;}
                    if(!grouped.insert(verified_variant_group(*choice)).second)continue;
                    const auto pick="wardrobe.pick."+choice->id;
                    const auto group=wardrobe_variant_group(pick);
                    if(group.size()>1&&choice->family_verified&&choice->variant_verified){
                        const auto family="wardrobe.family."+hex64(menu_identity(verified_variant_group(*choice)));wardrobe_titles_[family]=choice->label;choices.push_back({family,choice->label,Kind::Page});
                        auto& variants=pages_[family];
                        for(const auto* part:group)variants.push_back({"wardrobe.wear."+part->id,part->variant_label.empty()?part->label:part->variant_label,Kind::Action,{},true});
                        pages_["legacy.routes"].push_back({pick,choice->label,Kind::Action,{},true});
                    }else choices.push_back({pick,choice->label,Kind::Action,{},true});
                }
                if(choices.empty())choices.push_back({"wardrobe.empty",wardrobe_.pending()?"Indexing choices...":"No discovered clothing in this category",Kind::Info});
            }
            sort_choices(choices);
            organize_garments(c,choices);
            append_wardrobe_styles(c,choices);
        }
        if(wardrobe_titles_.empty())main.push_back({"wardrobe.categories.empty","Preparing private clothing index...",Kind::Info});
        pages_["wardrobe.transport"]=all; // Unlinked compatibility IDs, never a manual source/paging UI.
        std::erase_if(all,[](const Row& row){return row.id!="wardrobe.cancel"&&row.id!="wardrobe.report"&&row.id!="wardrobe.status";});
        if(main.size()>first_category){std::vector<Row> categories(main.begin()+first_category,main.end());sort_choices(categories);std::copy(categories.begin(),categories.end(),main.begin()+first_category);}
        if(studio_action_)refresh_clothing_search();
        main.push_back({"wardrobe_more","Advanced",Kind::Page});pages_["wardrobe_more"]=std::move(all);
        pages_["wardrobe_more"].push_back({"wardrobe.unlockall","In-game wardrobe ownership",Kind::Info,{},false,"Unavailable: catalog presence does not establish ownership; no verified reversible inventory grant exists"});
        pages_["wardrobe_more"].push_back({"wardrobe.protected","Hair and body identity remain protected",Kind::Info});
        if(studio_action_)refresh_worn();
        else if(pages_["wardrobe.clear.menu"].size()>1){auto& clear=pages_["wardrobe.clear.menu"];std::vector<Row> categories(clear.begin()+1,clear.end());sort_choices(categories);std::copy(categories.begin(),categories.end(),clear.begin()+1);}
        if((page_.starts_with("wardrobe.open.")||page_.starts_with("wardrobe.family."))&&!wardrobe_titles_.contains(page_)){
            if(!menu_navigation_.ancestor("wardrobe"))menu_navigation_.route(logical_route("wardrobe"));
        }
        auto& report=pages_["wardrobe_report"];report={{"wardrobe_report.status",wardrobe_.message(),Kind::Info}};
        report.push_back({"wardrobe_report.unknown","Current includes unknown metadata for browsing only",Kind::Info});
        report.push_back({"wardrobe_report.gender","Male/female filters require known body tags",Kind::Info});
        for(std::size_t i=0;i<wardrobe_.summary().size();++i)report.push_back({"wardrobe_report."+std::to_string(i),wardrobe_.summary()[i],Kind::Info});
        reconcile_navigation();
    }
    static std::uint64_t menu_identity(std::string_view text){std::uint64_t value=14695981039346656037ull;for(const unsigned char ch:text){value^=ch;value*=1099511628211ull;}return value;}
    void append_wardrobe_styles(const WardrobeCategory& category,std::vector<Row>& choices){
        struct Style{std::string label;std::vector<const WardrobeItem*> items;};std::map<std::string,Style> styles;
        for(const auto* item:wardrobe_.visible_items(category.id))if(show_garment(*item)&&item->style_verified&&!item->style_id.empty()&&!item->style_label.empty()){
            auto& style=styles[item->style_id];style.label=item->style_label;style.items.push_back(item);
        }
        if(styles.empty())return;
        const auto root="wardrobe.styles."+category.id;choices.insert(choices.begin(),{root,"Styles and collections",Kind::Page});wardrobe_titles_[root]=category.label+" / Styles";
        for(const auto& [id,style]:styles){
            const auto page="wardrobe.style."+category.id+":"+hex64(menu_identity(id));pages_[root].push_back({page,style.label,Kind::Page});wardrobe_titles_[page]=category.label+" / "+style.label;
            std::map<std::string,std::vector<const WardrobeItem*>> families;
            for(const auto* item:style.items)families[verified_variant_group(*item)].push_back(item);
            for(const auto& [family,items]:families){
                const auto* first=items.front();
                if(items.size()>1&&first->family_verified&&first->variant_verified){
                    const auto variants=page+":"+hex64(menu_identity(family));pages_[page].push_back({variants,first->label,Kind::Page});wardrobe_titles_[variants]=first->label;
                    for(const auto* item:items)pages_[variants].push_back({"wardrobe.wear."+item->id,item->variant_label.empty()?item->label:item->variant_label,Kind::Action,{},true});
                }else for(const auto* item:items)pages_[page].push_back({"wardrobe.wear."+item->id,item->label,Kind::Action,{},true});
            }
        }
    }
    static std::string fallback_parent(const std::string& page){
        if(page.starts_with("character.body."))return "character.body";
        if(page=="character.body")return "character";
        if(page=="replacement.models"||page=="character.playas"||page=="character.models.full")return "character.models";
        if(page.starts_with("character_lab."))return "character_lab";
        if(page=="character.health.advanced")return "character.health";
        if(page=="character.models"||page=="character.health"||page=="character.movement"||page=="player"||page=="character_lab"||page=="character.full")return "character";
        if(page=="wanted.advanced")return "wanted";
        if(page=="wanted"||page=="npc"||page=="behavior.police"||page=="behavior.fun")return "behavior";
        if(page=="money")return "character";
        if(page=="sandbox.telekinesis"||page=="sandbox")return "character.movement";
        if(page=="sandbox.advanced")return "sandbox";
        if(page=="tools.advanced"||page=="tools.options")return "tools";
        if(page.starts_with("tools.live_tests."))return "tools.live_tests";
        if(page=="diagnostics.benchmark")return "diagnostics";
        if(page=="weapons.inspection"||page=="weapons.manual"||page=="weapons.validation")return "weapons.advanced";
        if(page=="saves.advanced")return "saves";
        if(page=="world.time"||page=="world.weather.controls"||page=="world.speed.controls"||page=="world.advanced")return "world";
        if(page=="world.weather.types"||page=="world.weather.rain"||page=="world.weather.snow")return "world.weather.controls";
        if(page=="character.cheats")return "character";
        if(const auto story=StoryStats::parent(page);!story.empty())return story;
        if(page=="world.spawn")return "world.advanced";
        if(page=="world.spawn.unavailable")return "world.spawn";
        if(page=="teleport.advanced")return "teleport";
        if(page=="wardrobe.save")return "wardrobe.outfits";
        if(page=="wardrobe.search"||page=="wardrobe.hair"||page=="wardrobe.outfits"||page.starts_with("wardrobe.range."))return "wardrobe";
        if(page=="wardrobe.transport")return "wardrobe_more";
        if(page=="wardrobe_more"||page=="wardrobe_report"||page=="wardrobe.details"||page=="wardrobe.clear.menu"||page.starts_with("wardrobe.open.")||page.starts_with("wardrobe.family.")||page.starts_with("wardrobe.style.")||page.starts_with("wardrobe.styles."))return "wardrobe";
        if(page=="armor.clothing"||page=="armor.more")return "armor";
        if(page=="weapons.unidentified")return "weapons.advanced";
        if(page=="armor"||page.starts_with("weapons."))return "weapons";
        if(page.starts_with("vehicle."))return "vehicle";
        if(page=="teleport_coords"||page=="teleport.casino"||page=="teleport.bookmarks")return "teleport";
        if(page.starts_with("teleport.bookmark."))return "teleport.bookmarks";
        if(page=="vehicle.controls")return "vehicle";
        if(page.starts_with("vehicle.controls."))return "vehicle.controls";
        if(page=="world.controls.population")return "world";
        if(page=="inspection")return "saves";
        if(page=="saves"||page=="progress"||page=="diagnostics"||page=="about"||page=="legacy.routes")return "tools";
        return "root";
    }
    std::string destination(const Row& row)const{
        if(pages_.contains(row.id)&&(row.kind==Kind::Page||row.id.starts_with("wardrobe.open.")))return row.id;
        if(row.id=="save.review"||row.id=="progress.review")return "inspection";
        if(row.id=="wardrobe.report")return "wardrobe_report";
        if(row.id=="weapons.details"&&pages_.contains("weapons.details.page"))return "weapons.details.page";
        return {};
    }
    std::vector<MenuNavigation::Frame> logical_route(const std::string& page,unsigned depth=0)const{
        if(depth>MenuNavigation::max_depth||!pages_.contains(page))return {};
        std::map<std::string,std::pair<std::string,std::string>> links{{"root",{}}};std::vector<std::string> queue{"root"};
        for(std::size_t i=0;i<queue.size();++i){const auto at=pages_.find(queue[i]);if(at==pages_.end())continue;
            for(const auto& row:at->second){const auto child=destination(row);if(!child.empty()&&!links.contains(child)){links[child]={queue[i],row.id};queue.push_back(child);}}
        }
        if(!links.contains(page)){
            auto route=logical_route(fallback_parent(page),depth+1);if(route.empty())return {};
            route.back().selected=page;route.push_back(MenuNavigation::Frame{page});return route;
        }
        std::vector<std::string> reverse;for(auto current=page;!current.empty();current=links.at(current).first)reverse.push_back(current);
        std::reverse(reverse.begin(),reverse.end());std::vector<MenuNavigation::Frame> route;
        for(std::size_t i=0;i<reverse.size();++i){MenuNavigation::Frame frame{reverse[i]};
            if(i+1<reverse.size()){frame.selected=links.at(reverse[i+1]).second;const auto& choices=pages_.at(frame.page);const auto selected=std::find_if(choices.begin(),choices.end(),[&](const Row& row){return row.id==frame.selected;});frame.cursor=selected==choices.end()?0:static_cast<std::size_t>(selected-choices.begin());}
            route.push_back(std::move(frame));
        }return route;
    }
    void remember_navigation_selection(){const auto at=pages_.find(page_);if(at!=pages_.end()&&cursor_<at->second.size())menu_navigation_.current().selected=at->second[cursor_].id;}
    void reconcile_navigation(){
        if(pages_.empty())return;
        if(!pages_.contains(page_)){const auto parent=fallback_parent(page_);if(!menu_navigation_.ancestor(parent))menu_navigation_.route(logical_route(parent));}
        const auto at=pages_.find(page_);if(at==pages_.end())return;
        menu_navigation_.reconcile(at->second.size(),[&](std::size_t index){return std::string_view(at->second[index].id);});
    }
    std::map<std::string,std::vector<Row>> pages_;
    std::map<std::string,std::string> wardrobe_titles_;
    std::map<std::string,double> numbers_; std::map<std::string,bool> toggles_;
    bool wardrobe_dirty_{};
    MenuNavigation menu_navigation_;
    // Legacy rendering and the future native adapter share this single state.
    std::string& page_{menu_navigation_.current().page};std::size_t& cursor_{menu_navigation_.current().cursor};
    bool open_{},has_saved_{},model_rebuild_lab_{},npc_wardrobe_lab_{};std::string last_{"Project Mandy ready; F4 opens the menu"};
    PlayerHealthSnapshot health_snapshot_{};std::uint64_t health_revision_{};
    Vec3 saved_{};float heading_{};std::vector<std::string> summary_;LocationBookmarks bookmarks_;WorldVehicleControls world_vehicle_{port_};VehicleMods vehicle_mods_{port_};
    SandboxController* sandbox_{};std::function<bool()> sandbox_armed_;std::function<bool(bool)> sandbox_arm_;std::function<std::string(std::string_view)> key_caption_,hint_caption_,hint_description_;std::function<ActionResult(const std::string&,int)> hint_action_;std::function<ActionResult(bool)> gesture_test_;
    static std::vector<Row> control_hint_settings(){
        return {{"hints.file","Hint file",Kind::Info},{"hints.reload","Reload the hint file"},{"hints.contextual","Contextual list",Kind::Toggle},
            {"hints.contextual_limit","Contextual limit",Kind::Number,{},false,{},1,4,1},
            {"hints.one_per_button","One hint per button",Kind::Toggle},{"hints.max","Most hints shown",Kind::Number,{},false,{},1,12,1},
            {"hints.poll","Refresh (ms)",Kind::Number,{},false,{},50,1000,50},{"hints.save","Save these settings to the hint file"},{"hints.defaults","Restore the default hint file"}};
    }std::map<std::string,UserModel> user_models_;std::function<ActionResult(const UserModel&,std::uint64_t)> model_spawn_;
    std::map<std::string,std::string> player_model_titles_;
    std::vector<UserModel> player_model_choices_;std::vector<std::uint64_t> player_model_favorites_;bool model_favorites_configured_{};std::function<void(const std::vector<std::uint64_t>&)> model_favorites_save_;
    std::function<ActionResult()> lightning_;std::function<std::string()> lightning_blocked_;
    std::function<ActionResult()> force_blast_,force_slam_;std::function<std::string()> force_blast_blocked_,force_slam_blocked_;std::function<bool()> super_jump_enabled_;std::function<ActionResult(bool)> super_jump_set_;std::function<std::string()> super_jump_blocked_;
    bool transfer_locked_{};
    std::function<ActionResult()> transfer_heat_;
    std::function<ActionResult(bool)> mark_responders_;
    NpcControl npc_control_;
    std::function<ActionResult(bool,bool)> conflict_;
    std::function<ActionResult(unsigned,bool)> mark_npc_;
    std::function<ActionResult(unsigned)> wanted_level_set_;std::function<std::optional<unsigned>()> wanted_level_read_;std::function<std::string()> wanted_level_blocked_;
    std::function<bool()> animal_intimidation_enabled_;std::function<ActionResult(bool)> animal_intimidation_set_;
    std::function<ActionResult()> animal_attack_action_,animal_attack_cancel_,animal_reaction_action_,animal_charge_action_;
    std::function<ActionResult()> reticle_travel_action_;
    std::function<ActionResult()> sandbox_observe_,live_test_spawn_,player_model_continue_,player_model_attacks_,flight_toggle_;
    static constexpr std::uint32_t lucia_story=0xd058819fu,jason_story=0x072b3ff4u;
    std::function<ActionResult(std::uint32_t)> request_story_;
    bool story_queued_{};
    std::uint32_t story_destination_{},story_confirmations_{};
    std::uint64_t story_deadline_{},story_poll_{};
    std::uint32_t story_persona(){
        auto index=port_.checked_call("GET_PLAYER_INDEX",{});
        if(index.state!=NativeCallState::Returned)return 0;
        auto id=port_.checked_call("VI_GET_PLAYER_CHARACTER_HASH",{index.values[0]});
        auto ped=port_.checked_call("PLAYER_PED_ID",{});
        if(id.state!=NativeCallState::Returned||ped.state!=NativeCallState::Returned)return 0;
        auto actor=slot_value<Entity>(ped.values);
        if(!actor)return 0;
        auto exists=port_.checked_call("DOES_ENTITY_EXIST",{actor.lo,actor.hi});
        if(exists.state!=NativeCallState::Returned||!(exists.values[0]&255))return 0;
        return static_cast<std::uint32_t>(id.values[0]);
    }
    std::uint64_t vehicle_resume_at_{};std::function<std::string(const std::string&)> motion_guard_;
    std::function<bool()> air_steering_enabled_;std::function<ActionResult(bool)> air_steering_set_;std::function<std::string()> air_steering_blocked_;
    std::function<bool()> nearby_doors_enabled_;std::function<ActionResult(bool)> nearby_doors_set_;std::function<std::string()> nearby_doors_blocked_;
    std::function<bool()> air_dash_enabled_;std::function<ActionResult(bool)> air_dash_set_;std::function<std::string()> air_dash_blocked_;
    std::function<ActionResult()> vehicle_hop_;std::function<std::string()> vehicle_hop_blocked_;
    std::map<std::string,std::uint64_t> player_models_;
    std::map<std::string,std::string> player_model_rejections_;
    std::function<ActionResult(std::uint64_t)> player_model_apply_;std::function<ActionResult()> player_model_restore_,player_model_recover_;
    std::function<std::string()> player_model_status_,player_model_blocked_;std::function<bool()> player_model_pending_;
    bool player_model_result_waiting_{};std::uint64_t player_model_result_poll_{};
    std::string player_model_result_label_,player_model_result_footer_;
    ActionResult track_player_model_result(ActionResult reply,std::string label){
        const auto accepted=reply.ok;auto output=accept(std::move(reply));
        if(accepted&&player_model_pending_&&player_model_pending_()){
            player_model_result_waiting_=true;player_model_result_poll_=clock_;
            player_model_result_label_=std::move(label);player_model_result_footer_=last_;
        }
        return output;
    }
    void sync_player_model_result(std::uint64_t now){
        if(!player_model_result_waiting_||!player_model_pending_||now<player_model_result_poll_)return;
        player_model_result_poll_=now+100;
        // Both callbacks expose cached controller state only. A timeout message
        // alone never releases ownership while the controller remains pending.
        if(player_model_pending_())return;
        player_model_result_waiting_=false;
        if(last_!=player_model_result_footer_)return; // A newer unrelated result owns the footer.
        const auto message=player_model_status_?player_model_status_():std::string{};
        if(!message.empty())last_=player_model_result_label_+": "+message;
    }
    void add_world_vehicle_pages(){
        world_vehicle_.configure([this]{return features_.profile().native_profile_verified;});
        pages_["vehicle"].push_back({"vehicle.controls","Current vehicle",Kind::Page});
        pages_["vehicle.controls"]={{"vehicle.fix","Repair vehicle",Kind::Action,{"PLAYER_PED_ID","GET_VEHICLE_PED_IS_USING","SET_VEHICLE_FIXED"},true},
            {"vehicle.clean","Wash vehicle",Kind::Action,{"PLAYER_PED_ID","GET_VEHICLE_PED_IS_USING","SET_VEHICLE_DIRT_LEVEL"},true},
            {"vehicle.controls.doors","Doors & locks",Kind::Page},{"vehicle.controls.lights","Lights",Kind::Page},{"vehicle.controls.motion","Driving & gravity",Kind::Page}};
        for(const auto& row:pages_["vehicle"])if(row.id=="vehicle.read")pages_["vehicle.controls"].push_back(row);
        std::erase_if(pages_["vehicle"],[](const Row& row){return row.id=="vehicle.fix"||row.id=="vehicle.clean"||row.id=="vehicle.read";});
        auto actions=[&](const char* page,std::initializer_list<std::pair<const char*,const char*>> rows){for(const auto& [id,label]:rows)pages_[page].push_back({std::string("vehicle.controls.")+id,label,Kind::Action,{},true});};
        actions("vehicle.controls.doors",{{"doors.open","Open all doors"},{"doors.close","Close all doors"},{"locks.unlock","Unlock doors"},{"locks.lock","Lock doors"},{"tyres.fix","Repair tyres"}});
        actions("vehicle.controls.lights",{{"lights.normal","Normal headlights"},{"lights.on","Headlights on"},{"lights.off","Headlights off"},{"beam.on","High beam on"},{"beam.off","High beam off"},{"interior.on","Interior light on"},{"interior.off","Interior light off"},{"hazards.on","Hazards on"},{"hazards.off","Hazards off"}});
        actions("vehicle.controls.motion",{{"engine.on","Start engine"},{"engine.off","Stop engine"},{"stop","Stop moving"},{"upright","Set upright"},{"gravity.off","Gravity off"},{"gravity.on","Gravity on"}});
        for(const auto& [id,label,initial,maximum]:std::initializer_list<std::tuple<const char*,const char*,double,double>>{{"boost","Forward speed (m/s)",40,60},{"power","Engine power boost (%)",100,300},{"maxspeed","Speed limit (m/s)",80,300}}){
            const auto key=std::string("vehicle.controls.")+id;pages_["vehicle.controls.motion"].push_back({key+".value",label,Kind::Number,{},true,{},0,maximum,5});
            pages_["vehicle.controls.motion"].push_back({key,std::string("Apply ")+label,Kind::Action,{},true});numbers_[key+".value"]=initial;
        }
        pages_["world"].push_back({"world.controls.population","Population",Kind::Page});
        for(const auto& [id,label]:std::initializer_list<std::pair<const char*,const char*>>{{"traffic","Traffic"},{"peds","Pedestrians"},{"ambient","Ambient pedestrians"}}){
            const auto key=std::string("world.controls.")+id;numbers_[key+".value"]=1;
            pages_["world.controls.population"].push_back({key+".value",std::string(label)+" density",Kind::Number,{},true,{},0,3,.1});
            pages_["world.controls.population"].push_back({key+".enabled",std::string("Override ")+label,Kind::Toggle,{},true});
        }
        pages_["world.controls.population"].push_back({"world.controls.note","Overrides stop when turned off; scripts may set their own limits",Kind::Info});
    }
    void refresh_vehicle_mods(){
        std::erase_if(pages_,[](const auto& page){return page.first=="vehicle.mods"||page.first.starts_with("vehicle.mods.");});
        for(const auto& page:vehicle_mods_.pages()){auto& rows=pages_[page.id];presentation_titles_[page.id]=page.title;for(const auto& row:page.rows)rows.push_back({row.id,row.label,static_cast<Kind>(static_cast<int>(row.kind)),{},row.experimental});}
    }
    void refresh_bookmarks(){
        auto& root=pages_["teleport.bookmarks"];root.clear();
        for(std::size_t i=0;i<LocationBookmarks::count;++i){const auto n=std::to_string(i+1),page="teleport.bookmark."+n;
            root.push_back({page,"Place "+n+(bookmarks_.at(i)?" · saved":" · empty"),Kind::Page});
            pages_[page]={{"teleport.bookmark.save."+n,"Save current place",Kind::Action,{"PLAYER_PED_ID","GET_ENTITY_COORDS","GET_ENTITY_HEADING","GET_ENTITY_MODEL"}},
                {"teleport.bookmark.go."+n,"Go to this place",Kind::Action,{},true},
                {"teleport.bookmark.clear."+n,"Remove saved place"},
                {"teleport.bookmark.note."+n,"Position only; facing is retained",Kind::Info}};
        }
    }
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
    ActionResult result(bool ok,std::string message) { last_=message;if(player_model_result_waiting_&&current_user_request_.starts_with("player.model."))player_model_result_footer_=last_;if(user_appearance_result_&&!current_user_request_.empty()){auto id=std::exchange(current_user_request_,{});user_appearance_result_(id,ok);}return {ok,std::move(message)}; }
    ActionResult accept(ActionResult r) {return result(r.ok,std::move(r.message));}
    static std::string position(Vec3 p){char s[140];std::snprintf(s,sizeof(s),"Position %.2f, %.2f, %.2f",p.x,p.y,p.z);return s;}
    static std::string hex32(std::uint32_t v){char s[20];std::snprintf(s,sizeof(s),"0x%08X",v);return s;}
    static std::string hex64(std::uint64_t v){char s[24];std::snprintf(s,sizeof(s),"0x%016llX",static_cast<unsigned long long>(v));return s;}
};
}
