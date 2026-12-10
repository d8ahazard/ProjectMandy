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
        if(argc!=3)throw std::runtime_error("Expected plugin and private fixture folder");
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
        check(!finished&&draw_calls>0&&brand_seen,"F4 works while item catalogs are pending");
        auto marker=[&](const char* state){return json::Value::Object{{"schema","ProjectMandy.MetadataPreparation"},{"version",1},{"pid",static_cast<double>(GetCurrentProcessId())},{"nonce",std::string(32,'a')},{"state",state}};};
        write(preparation/L"continue.json",marker("failed"));Sleep(520);SwitchToFiber(fiber);
        check(!finished,"catalog failure does not return from the trainer script");
        write(folder/L"ui_request.json",json::Value::Object{{"id","failed-status"},{"action","status"}});Sleep(520);SwitchToFiber(fiber);
        const auto failed_status=read(folder/L"ui_status.json");
        check(!failed_status.get("catalog_display")->get("ready")->boolean()&&failed_status.get("catalog_display")->get("message")->text().find("unavailable")!=std::string::npos,"failed catalog is explicit without disabling core menu");
        auto failed_draws=draw_calls;keyboard_fn(VK_F4,1,keyboard_arg);keyboard_fn(VK_F4,0,keyboard_arg);SwitchToFiber(fiber);
        check(draw_calls==failed_draws,"F4 closes after catalog failure");
        write(folder/L"wardrobe-prepared.json",json::Value::Object{{"schema","ProjectMandy.PreparedWardrobe"},{"version",1},{"title_sha256","e95020b2fa4a721db3df59fdecf75621730ac559d8835252f6c3b658d5a08993"},{"status","available"},{"catalog_id","invented-generation"},{"total_items",0},{"offset",0},{"has_more",false},{"categories",json::Value::Array{}},{"items",json::Value::Array{}}});
        write(folder/L"user_models.json",json::Value::Object{{"schema","ProjectMandy.UserModels"},{"version",1},{"models",json::Value::Array{json::Value::Object{{"kind","ped"},{"label","Synthetic bird"},{"key","0x1234000000001234"},{"category","Animals / Birds"}}}}});
        write(preparation/L"continue.json",marker("continue"));Sleep(520);SwitchToFiber(fiber);
        write(folder/L"ui_request.json",json::Value::Object{{"id","ready-status"},{"action","page"},{"value","character.playas.search"}});Sleep(520);SwitchToFiber(fiber);
        auto ready_status=read(folder/L"ui_status.json");
        check(!finished&&ready_status.get("catalog_display")->get("ready")->boolean(),"later matching readiness installs read-only metadata in the same trainer fiber");
        check(json::dump(ready_status).find("Synthetic bird")!=std::string::npos,"late prepared model names enter the existing browser");
        std::ofstream(folder/L"wardrobe-prepared.json",std::ios::trunc)<<"invalid changed immutable input";
        Sleep(520);SwitchToFiber(fiber);
        write(folder/L"ui_request.json",json::Value::Object{{"id","root-status"},{"action","page"},{"value","root"}});Sleep(520);SwitchToFiber(fiber);
        check(read(folder/L"ui_status.json").get("catalog_display")->get("ready")->boolean(),"installed immutable generation is not reparsed every tick");
        keyboard_fn(VK_F4,1,keyboard_arg);keyboard_fn(VK_F4,0,keyboard_arg);SwitchToFiber(fiber);check(draw_calls>failed_draws&&brand_seen,"F4 still draws original Project Mandy interface after catalog readiness");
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
