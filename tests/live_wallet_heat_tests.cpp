#include "../src/trainer/live_wallet.hpp"
#include "../src/trainer/heat_records.hpp"
#include <cstring>
#include <iostream>
#include <map>
#include <stdexcept>
#include <vector>
using namespace mandy;
namespace {
unsigned checks{};void check(bool yes,const char* why){++checks;if(!yes)throw std::runtime_error(why);}

// ---- wallet engine fake: stacks of the cash item and the game's getters ----
struct FakeEngine {
    struct Stack {std::uint32_t type{kWalletCashItem};std::int64_t quantity{};};
    std::vector<Stack> stacks{{kWalletCashItem,5000}};std::int64_t bank{700},stash{30};
    std::uint64_t inventory{0x1000};int walk{};bool fault_balance{},ignore_write{},change_before_swap{},pay_refused{};int pay_code{},bank_code{};
    std::int64_t fits_cap{-1};unsigned balance_calls{},swaps{},huds{},pays{},bank_pays{};std::int64_t last_pay{},last_bank{};
    std::int64_t cash()const{std::int64_t sum{};for(const auto& s:stacks)sum+=s.quantity;return sum;}
    bool balance(int which,std::int64_t& out){++balance_calls;if(fault_balance)return false;out=which==0?cash():which==1?bank:which==2?stash:cash()+bank+stash;return true;}
    bool player(std::uint64_t& out){out=inventory;return true;}
    int collect(std::uint64_t,WalletBucket,std::array<std::uint64_t,kWalletMaxStacks>& items,std::uint32_t& count){
        if(walk)return walk;count=static_cast<std::uint32_t>(stacks.size());for(std::uint32_t i=0;i<count;++i)items[i]=i+1;return 0;
    }
    bool stack(std::uint64_t item,std::uint32_t& type,std::int64_t& quantity){if(!item||item>stacks.size())return false;type=stacks[item-1].type;quantity=stacks[item-1].quantity;return true;}
    bool swap(std::uint64_t item,std::int64_t expected,std::int64_t value,bool& swapped){
        ++swaps;auto& s=stacks[item-1];if(change_before_swap)s.quantity+=1;
        swapped=s.quantity==expected;if(swapped&&!ignore_write)s.quantity=value;return true;
    }
    bool hud(const WalletBalances&){++huds;return true;}
    int pay(std::uint64_t,std::int64_t amount){++pays;last_pay=amount;return pay_code;}
    int bank_pay(std::uint64_t,std::int64_t amount,std::int64_t& fits){++bank_pays;last_bank=amount;fits=fits_cap<0?amount:std::min(amount,fits_cap);return bank_code;}
};

void wallet_core(){
    {FakeEngine e;WalletCore<FakeEngine> w(e);std::int64_t before{},after{};
        check(w.cash(false,1000,before,after)==WalletResult::Ok&&before==5000&&after==6000&&e.stacks[0].quantity==6000,"add changes the first stack and reads the game's getter back");
        check(e.swaps==1&&e.huds==1,"one compare-and-swap write, then the wallet-updated message");
        check(w.cash(false,-5999,before,after)==WalletResult::Ok&&after==1,"remove may leave exactly $1");
        check(w.cash(false,-1,before,after)==WalletResult::Invalid&&e.stacks[0].quantity==1,"remove never empties the item (the game may delete it)");
        check(w.cash(true,0,before,after)==WalletResult::Invalid,"set needs at least $1");
        check(w.cash(true,2'500'000'000,before,after)==WalletResult::Ok&&after==kWalletCashCap,"set is capped at 2e9");
        check(w.cash(false,1000,before,after)==WalletResult::AtLimit&&e.stacks[0].quantity==kWalletCashCap,"add at the cap is refused");
        check(w.cash(true,kWalletCashCap,before,after)==WalletResult::Ok&&e.swaps==3,"setting the current value writes nothing");}
    {FakeEngine e;e.stacks.clear();WalletCore<FakeEngine> w(e);std::int64_t before{},after{};
        check(w.cash(false,1000,before,after)==WalletResult::NoCashItem&&e.swaps==0,"an empty wallet has no item to change");}
    {FakeEngine e;e.stacks[0].type=0x1234;WalletCore<FakeEngine> w(e);std::int64_t before{},after{};
        check(w.cash(false,1000,before,after)==WalletResult::Invalid&&e.swaps==0,"a stack that is not the cash item is never written");}
    {FakeEngine e;e.stacks[0].quantity=-5;WalletCore<FakeEngine> w(e);std::int64_t before{},after{};
        check(w.cash(false,1000,before,after)==WalletResult::Invalid&&e.swaps==0,"implausible quantities are refused before any write");}
    {FakeEngine e;e.walk=1;WalletCore<FakeEngine> w(e);std::int64_t before{},after{};
        check(w.cash(false,1000,before,after)==WalletResult::NotReady,"inventory not ready");e.walk=3;
        check(w.cash(false,1000,before,after)==WalletResult::Faulted&&w.faulted(),"a fault in the walk switches the wallet off");
        const auto calls=e.balance_calls;WalletBalances b{};
        check(w.balances(b)==WalletResult::Faulted&&e.balance_calls==calls,"after a fault no further game call is made");}
    {FakeEngine e;e.change_before_swap=true;WalletCore<FakeEngine> w(e);std::int64_t before{},after{};
        check(w.cash(false,1000,before,after)==WalletResult::Changed&&e.stacks[0].quantity==5001,"a value the game changed meanwhile is not overwritten");}
    {FakeEngine e;e.ignore_write=true;WalletCore<FakeEngine> w(e);std::int64_t before{},after{};
        check(w.cash(false,1000,before,after)==WalletResult::Unconfirmed,"a write the read-back does not show is reported unconfirmed");}
    {FakeEngine e;e.fault_balance=true;WalletCore<FakeEngine> w(e);WalletBalances b{};
        check(w.balances(b)==WalletResult::Faulted&&w.faulted(),"a getter fault switches the wallet off");}
    {FakeEngine e;e.stacks[0].quantity=kWalletCashCap-10;WalletCore<FakeEngine> w(e);std::int64_t before{},paid{};
        check(w.pay_cash(1000,before,paid)==WalletResult::Ok&&e.last_pay==10&&paid==10,"paying cash is capped at 2e9");
        e.pay_code=2;check(w.pay_cash(5,before,paid)==WalletResult::Refused&&paid==0,"a refused transaction pays nothing");
        e.pay_code=1;check(w.pay_cash(5,before,paid)==WalletResult::NotReady,"pay waits for the inventory");
        check(w.pay_cash(0,before,paid)==WalletResult::Invalid&&e.pays==3,"no zero payment");
        e.pay_code=3;check(w.pay_cash(5,before,paid)==WalletResult::Faulted&&w.faulted(),"a fault in the payment switches it off");}
    {FakeEngine e;e.bank=kWalletBankCap-100;WalletCore<FakeEngine> w(e);std::int64_t before{},paid{};
        check(w.pay_bank(1000,before,paid)==WalletResult::Ok&&e.last_bank==100&&paid==100,"bank deposits stay under the bank cap");
        e.bank=50;e.fits_cap=20;check(w.pay_bank(1000,before,paid)==WalletResult::Ok&&paid==20,"the deposit reports what the account took");
        e.bank_code=4;check(w.pay_bank(1000,before,paid)==WalletResult::AccountFull,"a full account is reported");
        e.bank=kWalletBankCap;e.bank_code=0;check(w.pay_bank(1,before,paid)==WalletResult::AtLimit,"no deposit past the cap");}
    check(wallet_money(1234567)=="$1,234,567"&&wallet_money(-1000)=="-$1,000"&&wallet_money(0)=="$0","money formatting");
}

// ---- trainer controller: host exports faked ----
struct FakePort {
    std::uint32_t bits{7};WalletBalances b{5000,700,30,5730};int cash_code{},pay_code{},bank_code{};std::string blocked;
    std::vector<std::pair<bool,std::int64_t>> cash_calls;std::vector<std::int64_t> pays,deposits;unsigned reads{};
    LiveMoneyPort port(){
        LiveMoneyPort p;
        p.capability=[this]{return bits;};
        p.balances=[this](WalletBalances& out){++reads;out=b;return 0;};
        p.cash=[this](bool absolute,std::int64_t value,std::int64_t& before,std::int64_t& after){cash_calls.push_back({absolute,value});before=b.cash;if(cash_code)return cash_code;b.cash=absolute?value:b.cash+value;after=b.cash;return 0;};
        p.pay_cash=[this](std::int64_t amount,std::int64_t& before,std::int64_t& paid){pays.push_back(amount);before=b.cash;paid=amount;return pay_code;};
        p.pay_bank=[this](std::int64_t amount,std::int64_t& before,std::int64_t& paid){deposits.push_back(amount);before=b.bank;paid=amount;return bank_code;};
        p.blocked=[this]{return blocked;};
        return p;
    }
};
void live_money(){
    FakePort f;LiveMoney m;
    check(!m.blocked("money.add",false).empty(),"unconfigured live money is blocked");
    m.configure(f.port());
    check(!m.blocked("money.add",false).empty()&&!m.activate("money.add",0,0).ok&&f.cash_calls.empty(),"unqualified live money never calls the host");
    m.qualify({true,false,false});
    check(m.blocked("money.add",false).empty()&&!m.blocked("money.pay",false).empty()&&!m.blocked("money.deposit",false).empty(),"each transaction path has its own qualification");
    m.qualify({true,true,true});f.bits=1;
    check(!m.blocked("money.pay",false).empty(),"the host's signature check also gates paying");f.bits=7;
    check(m.select_custom("1347")&&m.suffix("money.amount",3)=="$1,347 custom"&&f.cash_calls.empty(),"Typing a custom amount does not submit a transaction");
    for(const char* invalid:{"","-1","+2","0","100.2"," 5","5x","1,234","2000000001","9999999999999999999999999"})
        check(!m.select_custom(invalid)&&m.selected(3)==1347,"Invalid input cannot alter the previous amount");
    check(m.activate("money.remove",0,0).ok&&f.cash_calls.back().second==-1347,"Remove uses the exact custom value");
    check(m.select_custom("2000000000")&&m.selected(1)==kWalletCashCap&&m.select_custom("1")&&m.selected(1)==1,"Both custom bounds accepted");
    f.b.cash=5000;m.select_preset();
    check(m.activate("money.add",0,0).ok&&f.cash_calls.back()==std::pair<bool,std::int64_t>{false,1000},"add sends the selected step");
    check(m.activate("money.remove",1,0).ok&&f.cash_calls.back()==std::pair<bool,std::int64_t>{false,-10000}&&f.b.cash==-4000,"remove sends a negative change");
    check(m.activate("money.set",6,0).ok&&f.cash_calls.back()==std::pair<bool,std::int64_t>{true,1'000'000'000},"set sends the absolute amount (largest step 1B)");
    check(LiveMoney::amount(99)==1'000'000'000&&LiveMoney::amount(0)==1000,"steps run from 1K to 1B");
    check(m.suffix("money.cash",0)=="$1,000,000,000"&&m.suffix("money.amount",3)=="$1,000,000","balances and steps are shown in dollars");
    f.cash_code=static_cast<int>(WalletResult::NoCashItem);
    const auto refused=m.activate("money.add",0,10);check(!refused.ok&&refused.message.find("no cash item")!=std::string::npos,"the host's reason is reported");f.cash_code=0;
    // a payment is confirmed by reading the balance back on later frames
    f.b.cash=0;check(m.activate("money.pay",2,100).ok&&f.pays.back()==100000&&m.pending(),"pay cash waits for the game to book it");
    check(!m.blocked("money.add",false).empty(),"no second transaction while one is being confirmed");
    check(m.advance(150).empty(),"not booked yet");f.b.cash=100000;
    const auto booked=m.advance(300);check(booked.find("booked by the game")!=std::string::npos&&!m.pending(),"the booking is confirmed by read-back");
    check(m.activate("money.deposit",3,400).ok&&f.deposits.back()==1'000'000,"deposit goes through the bank transaction");
    std::string late;for(std::uint64_t t=500;t<=3500&&late.empty();t+=100)late=m.advance(t);
    check(late.find("did not change in time")!=std::string::npos&&!m.pending(),"an unbooked deposit times out as unconfirmed");
    // lock cash: put back to the locked amount, or paid back in from $0
    check(m.activate("money.lock",0,20000).ok&&m.toggled("money.lock"),"lock cash");
    f.b.cash=90000;m.advance(23000);check(f.cash_calls.back()==std::pair<bool,std::int64_t>{true,100000}&&f.b.cash==100000,"spent cash is set back");
    f.b.cash=0;const auto pays=f.pays.size();m.advance(26000);check(f.pays.size()==pays+1&&f.pays.back()==100000,"an emptied wallet is paid back in");
    f.b.cash=100000;m.advance(26200);
    f.blocked="playing as someone else";f.b.cash=1;const auto calls=f.cash_calls.size();m.advance(29000);
    check(f.cash_calls.size()==calls,"the lock waits while the story character is not controlled");
    check(!m.blocked("money.add",false).empty()&&m.blocked("money.cash",false).empty(),"mutations are blocked, reads are not");f.blocked.clear();
    m.advance(32000,false);check(!m.toggled("money.lock"),"disabling experimental actions stops the locks");
    check(m.activate("money.lockbank",0,33000).ok&&m.toggled("money.lockbank"),"lock bank");
    f.b.bank=500;m.advance(36000);check(f.deposits.back()==200,"the bank is topped back up by deposit");
    // a fault switches everything off
    f.b.bank=700;m.advance(36500);f.cash_code=static_cast<int>(WalletResult::Faulted);m.activate("money.add",0,40000);
    check(m.faulted()&&!m.toggled("money.lockbank")&&!m.blocked("money.cash",false).empty(),"a game fault switches live money off");
    check(LiveMoney::description("money.saved").find("reload")!=std::string::npos&&LiveMoney::description("money.add").find("Live")==0,"live and reload-staged money are labelled");
}

// ---- heat: records in a fake memory buffer ----
struct FakeMemory {
    std::vector<std::uint8_t> data;std::uintptr_t base{};std::uint64_t clock{};unsigned scans{},swaps{};bool fault_swap{},fault_scan{};std::uintptr_t corrupt_at{};
    explicit FakeMemory(std::size_t bytes):data(bytes+0x1000){base=(reinterpret_cast<std::uintptr_t>(data.data())+0xFFF)&~std::uintptr_t{0xFFF};}
    std::uintptr_t end()const{return base+data.size()-0x1000;}
    bool region(std::uintptr_t at,std::uintptr_t& out,bool& searchable){if(at>=end())return false;if(at<base){out=base;searchable=false;return true;}out=end();searchable=true;return true;}
    int scan(std::uintptr_t at,std::size_t bytes,std::uint32_t* hits,int max){
        ++scans;clock+=10;if(fault_scan)return -1;int n=0;const auto* d=reinterpret_cast<const std::uint32_t*>(at);
        for(std::size_t i=0;i+1<bytes/4&&n<max;i+=2)if(d[i+1]==kHeatTierTag&&heat_tier(d[i]))hits[n++]=static_cast<std::uint32_t>(i*4);
        return n;
    }
    bool peek(std::uintptr_t at,void* out,std::size_t bytes){if(at<base||at+bytes>end())return false;std::memcpy(out,reinterpret_cast<const void*>(at),bytes);return true;}
    int swap32(std::uintptr_t at,std::uint32_t want,std::uint32_t put){
        ++swaps;if(fault_swap)return 2;auto* p=reinterpret_cast<std::uint32_t*>(at);if(corrupt_at==at)*p^=0x55;if(*p!=want)return 1;*p=put;return 0;
    }
    std::uint64_t now_us(){return clock;}
    std::uint32_t& u32(std::uintptr_t at){return *reinterpret_cast<std::uint32_t*>(at);}
    std::uintptr_t put_record(std::size_t offset,int tier){
        const auto r=base+offset;u32(r)=1;u32(r+4)=1;u32(r+kHeatPairOffset)=6;u32(r+kHeatPairOffset+4)=6;
        for(std::size_t k=0x10;k<0x3C;k+=4)u32(r+k)=0xA0000000u+static_cast<std::uint32_t>(k);
        u32(r+0x70)=0xCAFE0001u;u32(r+0x74)=0xCAFE0002u;u32(r+kHeatTierOffset)=kHeatTiers[static_cast<std::size_t>(tier-1)];u32(r+kHeatTierOffset+4)=kHeatTierTag;return r;
    }
};
template<class H> void run(H& heat){for(int i=0;i<10000&&heat.status().scanning;++i)heat.step(0);}
void heat_records(){
    {FakeMemory m(0x40000);m.put_record(0x2000,4);HeatRecords<FakeMemory> h(m,m.base,m.end());
     check(h.request(HeatOp::Observe)==0,"read-only red-star observation begins");h.step(10000);
     check(!h.status().scanning&&h.status().level==4&&m.swaps==0,"observe measures a tier without clearing or hiding it");
     check(h.request(HeatOp::Clear)==0,"clear after observation");h.step(10000);
     check(h.status().cleared==1&&h.status().level==0&&m.swaps==1,"one confirmed tier deletion after discovery");}
    {FakeMemory m(0x80000);const auto a=m.put_record(0x1000,3),b=m.put_record(0x41230,5);
        const auto decoy=m.base+0x60000;m.u32(decoy+kHeatTierOffset)=kHeatTiers[0];m.u32(decoy+kHeatTierOffset+4)=kHeatTierTag;  // tier and tag, but no record head
        HeatRecords<FakeMemory> h(m,m.base,m.end());
        check(h.request(HeatOp::Clear)==0&&h.status().scanning,"clear starts a search");
        const auto before=m.scans;h.step(0);check(m.scans==before+1,"a zero budget searches one 64 KiB chunk per frame");
        check(h.request(HeatOp::Icons,kHeatHideClothing)==1,"a switch during the search is queued");
        run(h);const auto s=h.status();
        check(!s.scanning&&s.outcome==HeatOutcome::Cleared&&s.cleared==2&&s.top==5,"both records cleared, highest level reported");
        check(m.u32(a+kHeatTierOffset)==0&&m.u32(b+kHeatTierOffset)==0&&m.u32(decoy+kHeatTierOffset)==kHeatTiers[0],"only validated records are written");
        check(s.records==0&&s.mask==0,"cleared records are forgotten and the icons are the game's again");}
    {FakeMemory m(0x40000);const auto a=m.put_record(0x2000,2);HeatRecords<FakeMemory> h(m,m.base,m.end());
        h.request(HeatOp::Icons,kHeatHideClothing|kHeatHideVehicle);run(h);auto s=h.status();
        check(s.outcome==HeatOutcome::IconsApplied&&s.records==1&&s.level==2&&s.mask==(kHeatHideClothing|kHeatHideVehicle),"icons applied to the record found");
        check(m.u32(a+0x30)==0&&m.u32(a+0x38)==0&&m.u32(a+0x70)==0&&m.u32(a+0x74)==0&&m.u32(a+0x10)!=0,"clothing and vehicle erased, appearance kept");
        const auto scans=m.scans;h.request(HeatOp::Icons,kHeatHideVehicle);s=h.status();
        check(m.scans==scans&&!s.scanning&&m.u32(a+0x30)==0xA0000030u&&m.u32(a+0x70)==0,"a known record is switched at once, and shown values written back");
        m.u32(a+0x70)=0x12345678u;h.request(HeatOp::Icons,0);
        check(m.u32(a+0x70)==0x12345678u&&m.u32(a+0x74)==0xCAFE0002u,"showing never overwrites a value the game wrote meanwhile");
        m.corrupt_at=a+0x14;h.request(HeatOp::Icons,kHeatHideAppearance);m.corrupt_at=0;
        check(m.u32(a+0x10)==0&&m.u32(a+0x14)==(0xA0000014u^0x55u),"hiding is a compare-and-swap: a value changed meanwhile is left alone");
        m.u32(a+kHeatTierOffset)=0;h.step(0);s=h.status();
        check(s.records==0&&s.mask==0,"a heat the game ended is dropped and the switches reset");
        const auto writes=m.swaps;h.request(HeatOp::Icons,0);run(h);
        check(m.swaps==writes&&h.status().outcome==HeatOutcome::NoHeat,"an ended record is never written again");}
    {FakeMemory m(0x40000);m.put_record(0x2000,1);HeatRecords<FakeMemory> h(m,m.base,m.end());m.fault_swap=true;
        h.request(HeatOp::Clear);run(h);auto s=h.status();
        check(s.faulted&&s.outcome==HeatOutcome::Faulted&&h.request(HeatOp::Clear)==2,"a write fault switches heat off");}
    {FakeMemory m(0x40000);m.put_record(0x2000,1);HeatRecords<FakeMemory> h(m,m.base,m.end());m.fault_scan=true;
        h.request(HeatOp::Clear);run(h);check(h.status().outcome==HeatOutcome::NothingToClear&&!h.status().faulted,"a faulting region is skipped, not fatal");}
    {FakeMemory m(0x400000);HeatRecords<FakeMemory> h(m,m.base,m.end());h.request(HeatOp::Clear);
        for(int i=0;i<5&&h.status().scanning;++i){h.step(0);m.clock+=20'000'000;}
        check(!h.status().scanning&&h.status().outcome==HeatOutcome::GaveUp,"a search that runs too long gives up");}
    {FakeMemory m(0x1000);HeatRecords<FakeMemory> h(m);check(h.status().scanned==0,"the default range is the bounded 8 GB search");}
}

struct FakeHeatPort {
    FakeMemory memory{0x40000};HeatRecords<FakeMemory> engine{memory,memory.base,memory.end()};std::uint32_t capability{1};std::vector<std::uint64_t> budgets;
    LiveHeatPort port(){
        LiveHeatPort p;p.capability=[this]{return capability;};
        p.request=[this](HeatOp op,std::uint32_t mask){return engine.request(op,mask);};
        p.step=[this](std::uint64_t budget){budgets.push_back(budget);engine.step(budget);};
        p.status=[this](HeatStatus& out){out=engine.status();return true;};
        return p;
    }
};
void live_heat(){
    FakeHeatPort f;f.memory.put_record(0x3000,4);LiveHeat h;h.configure(f.port());
    check(!h.blocked("wanted.heat.clear").empty()&&!h.activate("wanted.heat.clear").ok,"heat is blocked until qualified");
    h.qualify(true);f.capability=0;check(!h.blocked("wanted.heat.clear").empty(),"the host's build check also gates heat");f.capability=1;
    check(h.activate("wanted.heat.clothing").ok&&h.suffix("wanted.heat.level")=="searching","a switch starts the search");
    std::string done;for(std::uint64_t t=0;t<200000&&done.empty();t+=16)done=h.advance(t);
    check(done.find("Clothing hidden")!=std::string::npos&&h.toggled("wanted.heat.clothing")&&h.suffix("wanted.heat.level")=="4","the outcome is reported once and the switch follows the host");
    check(!f.budgets.empty()&&f.budgets.front()==4000,"the search is driven about 4 ms per frame");
    check(h.advance(300000).empty(),"nothing more to report");
    const auto r=h.activate("wanted.heat.identity");check(r.ok&&h.toggled("wanted.heat.appearance")&&h.toggled("wanted.heat.vehicle"),"clear identification hides all three at once on a known record");
    const auto c=h.activate("wanted.heat.clear");std::string cleared=c.message;for(std::uint64_t t=400000;t<800000&&cleared.find("Heat cleared")==std::string::npos;t+=16)cleared=h.advance(t);
    check(cleared.find("Heat cleared")!=std::string::npos&&!h.toggled("wanted.heat.clothing"),"clear heat ends the search and returns the icons to the game");
    check(LiveHeat::description("wanted.heat.clear").find("bounded")!=std::string::npos,"the bounded search is described");
}
}
int main(){try{
    wallet_core();live_money();heat_records();live_heat();
    std::cout<<checks<<" live wallet/heat CPU checks passed\n";return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
