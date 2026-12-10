// Load the real .asi behind a synthetic C ABI and Windows fibers. No title or GPU.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "../src/trainer/host_abi.hpp"
#include "../src/trainer/json.hpp"
#include <filesystem>
#include <fstream>
#include <iostream>

namespace {
using namespace mandy;
int checks{},registered{},unregistered{},draw_calls{},native_calls{};bool blocked{},finished{},brand_seen{};
void* main_fiber{};void (*script_fn)(void*){};void* script_arg{};
void (*keyboard_fn)(std::uint32_t,int,void*){};void* keyboard_arg{};
std::uint64_t hash{};std::vector<std::uint64_t> args;Slots returned{};
void check(bool p,const char* text){++checks;if(!p)throw std::runtime_error(text);}
void log(const char*){}
const char* game_name(){return "authored CPU fixture";}
std::uint32_t game_build(){return 0;}
int is_blocked(){return blocked?1:0;}
int script_register(void*,void (*fn)(void*),void* arg){script_fn=fn;script_arg=arg;++registered;return 0;}
void unregister(void*){++unregistered;}
void script_wait(std::uint32_t){SwitchToFiber(main_fiber);}
void native_init(std::uint64_t h){hash=h;args.clear();returned={};}
void native_push(std::uint64_t a){args.push_back(a);}
std::uint64_t* native_call(){
    ++native_calls;
    if(hash==engine_hash("UI_DRAW_RECT"))++draw_calls;
    if(hash==engine_hash("UI_DRAW_TEXT")){++draw_calls;const auto* s=reinterpret_cast<const char*>(args.at(0));if(std::string(s)=="PROJECTMANDY")brand_seen=true;}
    return returned.data();
}
int keyboard_register(void (*fn)(std::uint32_t,int,void*),void* arg){keyboard_fn=fn;keyboard_arg=arg;return 0;}
int native_exists(std::uint64_t){return 1;}
void WINAPI run(void*){script_fn(script_arg);finished=true;SwitchToFiber(main_fiber);}
json::Value read(const std::filesystem::path& p){std::ifstream f(p,std::ios::binary);std::string s((std::istreambuf_iterator<char>(f)),{});return json::parse(s);}
void write(const std::filesystem::path& p,json::Value v){std::ofstream f(p,std::ios::binary|std::ios::trunc);f<<json::dump(v);}
}
int wmain(int argc,wchar_t** argv){
    try{
        if(argc!=3&&argc!=4)throw std::runtime_error("Expected plugin and private fixture folder, optionally --invalid-feature");
        const bool invalid_feature=argc==4&&std::wstring(argv[3])==L"--invalid-feature";
        if(argc==4&&!invalid_feature)throw std::runtime_error("Unknown fixture mode");
        std::filesystem::path folder(argv[2]);std::filesystem::create_directories(folder);SetEnvironmentVariableW(L"SHVI_HOME",folder.c_str());
        auto dll=LoadLibraryW(argv[1]);check(dll!=nullptr,"real .asi loads");
        using Load=int(*)(const HostApi*);using Unload=void(*)();
        auto load=reinterpret_cast<Load>(GetProcAddress(dll,"shvi_plugin_load"));auto unload=reinterpret_cast<Unload>(GetProcAddress(dll,"shvi_plugin_unload"));
        check(load&&unload,"exact C ABI exports");
        using PadInput=int(*)(std::uint32_t,const std::uint32_t*,std::uint32_t*,std::uint32_t);
        auto pad_input=reinterpret_cast<PadInput>(GetProcAddress(dll,"pm_trainer_gamepad_input_v1"));
        check(pad_input!=nullptr,"optional runtime gamepad bridge export");
        std::uint32_t raw_pad[4]{0x3004,0,0,0},mask_pad[4]{1,2,3,4};
        check(pad_input(4,raw_pad,mask_pad,0)==-1&&std::all_of(std::begin(mask_pad),std::end(mask_pad),[](auto n){return n==0;}),"inactive script lease cannot consume gamepad controls");
        check(pad_input(3,raw_pad,mask_pad,0)==-1,"incorrect slot count refused");
        check(pad_input(4,nullptr,mask_pad,0)==-1&&pad_input(4,raw_pad,nullptr,0)==-1,"null gamepad bridge arguments refused");
        check(pad_input(4,raw_pad,mask_pad,2)==-1,"unknown input ownership flags refused");
        HostApi a{};a.size=sizeof(a);a.major=1;a.minor=7;a.log=log;a.game_name=game_name;a.game_build=game_build;a.is_blocked=is_blocked;
        a.script_register=script_register;a.module_unregister=unregister;a.script_wait=script_wait;a.native_init=native_init;a.native_push64=native_push;a.native_call=native_call;a.keyboard_register=keyboard_register;a.native_exists=native_exists;
        check(load(nullptr)==-5,"null API rejected");a.major=2;check(load(&a)==-5,"incompatible major rejected");a.major=1;a.size=offsetof(HostApi,native_exists);check(load(&a)==-5,"truncated API rejected");a.size=sizeof(a);
        SetEnvironmentVariableW(L"SHVI_HOME",nullptr);check(load(&a)==-1,"missing private home rejected");SetEnvironmentVariableW(L"SHVI_HOME",folder.c_str());
        SetEnvironmentVariableW(L"PROJECTMANDY_NATIVE_TRAINER",L"1");
        const auto preparation=folder/L"preparation";std::filesystem::create_directories(preparation);
        const std::wstring nonce(32,L'a');
        SetEnvironmentVariableW(L"PROJECTMANDY_PREPARE_CONTINUE",L"1");
        SetEnvironmentVariableW(L"PROJECTMANDY_CATALOG_MODE",L"prepared");
        SetEnvironmentVariableW(L"PROJECTMANDY_METADATA_PREPARE_DIR",preparation.c_str());
        SetEnvironmentVariableW(L"PROJECTMANDY_METADATA_PREPARE_NONCE",nonce.c_str());
        check(load(&a)==0,"compatible API registered");check(registered==1&&keyboard_fn,"script and keyboard installed");
        main_fiber=ConvertThreadToFiber(nullptr);check(main_fiber!=nullptr,"main test fiber");auto fiber=CreateFiber(0,run,nullptr);check(fiber!=nullptr,"plugin test fiber");
        SwitchToFiber(fiber);check(!finished&&std::filesystem::exists(folder/L"ui_status.json"),"pending catalogs do not prevent trainer initialization");
        check(draw_calls==0&&!read(folder/L"ui_status.json").get("open")->boolean(),"pending catalog starts with closed menu");
        keyboard_fn(VK_F4,1,keyboard_arg);keyboard_fn(VK_F4,0,keyboard_arg);SwitchToFiber(fiber);
        check(!finished&&draw_calls==0&&!read(folder/L"ui_status.json").get("open")->boolean(),"F4 queues behind loading instead of exposing an empty trainer");
        keyboard_fn(VK_F2,1,keyboard_arg);keyboard_fn(VK_F2,0,keyboard_arg);SwitchToFiber(fiber);
        check(pad_input(4,raw_pad,mask_pad,0)==0&&std::all_of(std::begin(mask_pad),std::end(mask_pad),[](auto value){return value==0;}),"pending native gate leaves physical controller confirmation for the runtime filter without dispatching mod actions");
        auto marker=[&](const char* state){return json::Value::Object{{"schema","ProjectMandy.MetadataPreparation"},{"version",1},{"pid",static_cast<double>(GetCurrentProcessId())},{"nonce",std::string(32,'a')},{"state",state}};};
        write(folder/L"ui_request.json",json::Value::Object{{"id","early-action"},{"action","page"},{"value","vehicle"}});Sleep(520);SwitchToFiber(fiber);
        check(!read(folder/L"ui_reply.json").get("ok")->boolean(),"API navigation cannot expose or act on incomplete catalogs");
        const auto failed_draws=draw_calls;
        write(folder/L"wardrobe-prepared.json",json::Value::Object{{"schema","ProjectMandy.PreparedWardrobe"},{"version",1},{"title_sha256","e95020b2fa4a721db3df59fdecf75621730ac559d8835252f6c3b658d5a08993"},{"status","verified_empty"},{"trainer_ready",false},{"coverage_complete",false},{"caps",json::Value::Object{{"browse",false}}},{"catalog_id","invented-generation"},{"total_items",0},{"offset",0},{"has_more",false},{"categories",json::Value::Array{}},{"items",json::Value::Array{}}});
        write(folder/L"user_models.json",json::Value::Object{{"schema","ProjectMandy.UserModels"},{"version",1},{"models",json::Value::Array{json::Value::Object{{"kind","ped"},{"label","Synthetic bird"},{"key","0x1234000000001234"},{"category","Animals / Birds"}}}}});
        auto feature_document=[](bool second){json::Value::Array entries{
            json::Value::Object{{"kind","weapon"},{"key","0x12345678"},{"label","Synthetic launcher"},{"category","Launchers"},{"source","original fixture"}},
            json::Value::Object{{"kind","vehicle"},{"key","0x123456789ABCDEF0"},{"label","Synthetic coupe"},{"category","Coupes"},{"source","original fixture"}}};
            if(second)entries.push_back(json::Value::Object{{"kind","vehicle"},{"key","0x123456789ABCDEF1"},{"label","Synthetic boat"},{"category","Boats"},{"source","original fixture"}});
            return json::Value::Object{{"version",1},{"build",1794606036},{"entries",std::move(entries)}};};
        write(folder/L"feature_catalogue.json",feature_document(false));
        if(invalid_feature)std::ofstream(folder/L"feature_catalogue.json",std::ios::trunc)<<"invalid synthetic catalogue";
        write(preparation/L"continue.json",marker("continue"));Sleep(520);SwitchToFiber(fiber);
        const auto installed_receipt=read(preparation/L"installed.json");
        if(invalid_feature){
            check(installed_receipt.get("state")->text()=="failed"&&installed_receipt.get("nonce")->text()==std::string(32,'a'),"parser failure publishes an explicit launch-bound failure acknowledgement");
            write(folder/L"ui_request.json",json::Value::Object{{"id","failed-status"},{"action","status"}});Sleep(520);SwitchToFiber(fiber);
            const auto state=read(folder/L"ui_status.json");check(!state.get("catalog_display")->get("ready")->boolean()&&state.get("catalog_display")->get("input_blocked")->boolean()&&!state.get("open")->boolean(),"parser failure never releases gameplay or queued F4");
            blocked=true;SwitchToFiber(fiber);unload();DeleteFiber(fiber);ConvertFiberToThread();FreeLibrary(dll);
            std::cout<<checks<<" failure-path DLL / catalog-gate checks passed; no title or GPU\n";return 0;
        }
        check(installed_receipt.get("state")->text()=="installed"&&installed_receipt.get("nonce")->text()==std::string(32,'a')&&installed_receipt.get("pid")->number()==GetCurrentProcessId(),"native installation writes the exact job identity acknowledgement");
        const auto* counts=installed_receipt.get("counts");
        check(counts&&counts->get("wardrobe")->number(-1)==0&&counts->get("models")->number(-1)==1&&counts->get("weapons")->number(-1)==1&&counts->get("vehicles")->number(-1)==1&&counts->get("armor")->number(-1)==0,"installed acknowledgement carries all actual in-memory domain counts");
        write(folder/L"ui_request.json",json::Value::Object{{"id","installed-held-status"},{"action","status"}});Sleep(520);SwitchToFiber(fiber);
        const auto held_status=read(folder/L"ui_status.json");
        check(held_status.get("catalog_display")->get("ready")->boolean()&&held_status.get("catalog_display")->get("input_blocked")->boolean()&&!held_status.get("open")->boolean(),"native installed state remains hidden and input-held until backend validation");
        write(preparation/L"release.json",marker("released"));Sleep(520);SwitchToFiber(fiber);
        write(folder/L"ui_request.json",json::Value::Object{{"id","ready-status"},{"action","page"},{"value","character.playas.search"}});Sleep(520);SwitchToFiber(fiber);
        auto ready_status=read(folder/L"ui_status.json");
        check(!finished&&ready_status.get("catalog_display")->get("ready")->boolean(),"later matching readiness installs read-only metadata in the same trainer fiber");
        const auto* installed=ready_status.get("catalog_display");
        check(ready_status.get("open")->boolean()&&!installed->get("input_blocked")->boolean()&&installed->get("released")->boolean(),"backend release opens one queued F4 only after all catalogs are resident");
        check(!ready_status.get("sandbox_controls")->get("controls_armed")->boolean(),"F2 pressed during loading is discarded rather than replayed as a gameplay mutation");
        check(pad_input(4,raw_pad,mask_pad,0)==0&&std::equal(std::begin(raw_pad),std::end(raw_pad),std::begin(mask_pad)),"after release controller buttons held during loading drain before ordinary gameplay");
        const std::uint32_t neutral_pad[4]{};check(pad_input(4,neutral_pad,mask_pad,0)==0&&std::all_of(std::begin(mask_pad),std::end(mask_pad),[](auto value){return value==0;}),"neutral controller state completes the post-loading hold drain");
        check(installed->get("wardrobe")->number(-1)==0&&installed->get("models")->number(-1)==1&&installed->get("weapons")->number(-1)==1&&installed->get("vehicles")->number(-1)==1,
            "Ready reports actual in-memory wardrobe, model, weapon and vehicle counts together");
        check(json::dump(ready_status).find("Synthetic bird")!=std::string::npos,"late prepared model names enter the existing browser");
        write(folder/L"feature_catalogue.json",feature_document(true));
        write(folder/L"ui_request.json",json::Value::Object{{"id","deferred-feature-status"},{"action","status"}});Sleep(520);SwitchToFiber(fiber);
        check(read(folder/L"ui_status.json").get("catalog_display")->get("vehicles")->number(-1)==1,
            "later feature replacement is deferred while browsing the initial snapshot");
        std::ofstream(folder/L"wardrobe-prepared.json",std::ios::trunc)<<"invalid changed immutable input";
        Sleep(520);SwitchToFiber(fiber);
        write(folder/L"ui_request.json",json::Value::Object{{"id","root-status"},{"action","page"},{"value","root"}});Sleep(520);SwitchToFiber(fiber);
        check(read(folder/L"ui_status.json").get("catalog_display")->get("ready")->boolean(),"installed immutable generation is not reparsed every tick");
        check(draw_calls>failed_draws&&brand_seen&&read(folder/L"ui_status.json").get("open")->boolean(),"F4 stays open on the original Project Mandy interface after catalog readiness");
        auto tap=[&](std::uint32_t key){
            keyboard_fn(key,1,keyboard_arg);keyboard_fn(key,0,keyboard_arg);
            write(folder/L"ui_request.json",json::Value::Object{{"id","keyboard-"+std::to_string(checks)},{"action","status"}});
            Sleep(520);SwitchToFiber(fiber);
        };
        tap(VK_DOWN);check(read(folder/L"ui_status.json").get("selected")->text()=="wardrobe","standalone Down selects Wardrobe despite retired native flag");
        tap(VK_UP);check(read(folder/L"ui_status.json").get("selected")->text()=="character","standalone Up selects Character");
        tap(VK_RETURN);check(read(folder/L"ui_status.json").get("page")->text()=="character","Enter opens standalone Character submenu");
        tap(VK_ESCAPE);check(read(folder/L"ui_status.json").get("page")->text()=="root","Back returns one standalone submenu level");
        auto count=draw_calls;keyboard_fn(VK_F4,1,keyboard_arg);keyboard_fn(VK_F4,0,keyboard_arg);SwitchToFiber(fiber);check(draw_calls==count,"F4 closes without extra drawing");
        write(folder/L"ui_request.json",json::Value::Object{{"id","closed-feature-status"},{"action","status"}});Sleep(520);SwitchToFiber(fiber);
        check(read(folder/L"ui_status.json").get("catalog_display")->get("vehicles")->number(-1)==2,
            "validated later metadata becomes resident once the menu is closed");
        check(json::dump(read(preparation/L"installed.json"))==json::dump(installed_receipt),"startup installation acknowledgement remains immutable after later metadata changes");
        auto request=[&](json::Value q){write(folder/L"ui_request.json",q);Sleep(520);SwitchToFiber(fiber);return read(folder/L"ui_reply.json");};
        auto reply=request(json::Value::Object{{"id","one"},{"action","page"},{"value","saves"}});
        check(reply.get("ok")->boolean()&&reply.get("result")->get("page")->text()=="saves","real file transport changes page");
        reply=request(json::Value::Object{{"id","two"},{"action","set"},{"value","save.money"},{"number",12345}});check(reply.get("ok")->boolean(),"transport numeric value accepted");
        reply=request(json::Value::Object{{"id","three"},{"action","activate"},{"value","save.editmoney"}});check(reply.get("ok")->boolean(),"money edit queues broker request");
        auto research=read(folder/L"research_request.json");check(research.get("op")->text()=="edit_money"&&research.get("value")->number()==12345,"selected account value routed");
        check(research.get("owner")->text()=="lucia"&&research.get("account")->text()=="cash","account and owner explicit");
        const auto id=research.get("id")->text();std::filesystem::remove(folder/L"research_request.json");
        write(folder/L"research_reply.json",json::Value::Object{{"id",id},{"ok",true},{"result",json::Value::Object{{"summary",json::Value::Array{"Synthetic save response; no game data"}}}}});
        Sleep(520);SwitchToFiber(fiber);auto state=read(folder/L"ui_status.json");check(state.get("research_pending")->text().empty(),"matching reply clears pending");
        check(state.get("last")->text()=="Synthetic save response; no game data","save response visible in menu state");
        reply=request(json::Value::Object{{"id","three"},{"action","activate"},{"value","save.editmoney"}});check(!reply.get("ok")->boolean()&&!std::filesystem::exists(folder/L"research_request.json"),"duplicate request cannot repeat edit");
        blocked=true;SwitchToFiber(fiber);check(finished,"online guard stops script");unload();check(unregistered==1,"unload unregisters module");DeleteFiber(fiber);ConvertFiberToThread();FreeLibrary(dll);
        std::cout<<checks<<" actual DLL / fiber / file-transport checks passed; no title or GPU\n";return 0;
    }catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<'\n';return 1;}
}
