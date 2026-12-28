// SPDX-License-Identifier: GPL-3.0-or-later
// Live story-mode money through the game's own inventory code (GTA VI 1.0.2.1).
// The method, the item and bucket hashes and the transaction steps follow
// Kerosene (MIT, (c) 2026 ACDevkit and the Kerosene contributors), src/wallet.cpp,
// which credits KillianG/gta6-mod-sdk and letilav0/VISE (MIT) for the inventory
// walk, worldsmith (GPL-3.0-or-later, research only) for paying an inventory
// through its transaction query, and realKarasu/Storm for the bank deposit. This
// file is original; the engine that touches the game is supplied by the host.
#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <functional>
#include <string_view>
#include <string>

namespace mandy {
enum class WalletResult:int {Ok=0,Unsupported,NoPlayer,NotReady,NoCashItem,Invalid,AtLimit,Faulted,Refused,Unconfirmed,AccountFull,WouldLower,Busy,Changed};
inline const char* wallet_text(WalletResult r){
    switch(r){
        case WalletResult::Ok:return "done";
        case WalletResult::Unsupported:return "not available on this game build or session";
        case WalletResult::NoPlayer:return "no player character right now";
        case WalletResult::NotReady:return "the inventory is not ready yet";
        case WalletResult::NoCashItem:return "the wallet holds no cash item ($0); use Pay cash first";
        case WalletResult::Invalid:return "that amount cannot be applied (the wallet must keep at least $1)";
        case WalletResult::AtLimit:return "already at the trainer's limit";
        case WalletResult::Faulted:return "the game code faulted; live money is off until the game restarts";
        case WalletResult::Refused:return "the game refused the transaction";
        case WalletResult::Unconfirmed:return "the game took the request but the balance did not change in time";
        case WalletResult::AccountFull:return "the bank account is full for now (its limit grows with the story)";
        case WalletResult::WouldLower:return "the bank balance is only raised; the game lowers it when you spend";
        case WalletResult::Busy:return "another money transaction is still being confirmed";
        case WalletResult::Changed:return "the balance changed while it was being written; nothing was changed";
    }
    return "unknown result";
}
inline constexpr std::uint32_t kWalletCashItem=0x7C407083u;  // joaat("currency_cash")
inline constexpr std::array<std::uint32_t,3> kWalletBucketHash{0x96F2DE61u,0x545AA73Au,0xA1768710u};  // wallet, bank, stash
inline constexpr std::uint32_t kWalletPayReason=0xBC9403C8u;
inline constexpr std::int64_t kWalletCashCap=2'000'000'000;
inline constexpr std::int64_t kWalletBankCap=999'999'999;
inline constexpr std::int64_t kWalletPlausible=1'000'000'000'000;
inline constexpr std::array<std::int64_t,7> kWalletSteps{1'000,10'000,100'000,1'000'000,10'000'000,100'000'000,1'000'000'000};
inline constexpr std::uint32_t kWalletMaxStacks=8;
enum class WalletBucket:int {Cash=0,Bank=1,Stash=2};
struct WalletBalances {std::int64_t cash{},bank{},stash{},total{};};

inline std::string wallet_money(std::int64_t value){
    const bool negative=value<0;std::string digits=std::to_string(negative?-value:value),out;
    for(std::size_t i=0;i<digits.size();++i){if(i&&(digits.size()-i)%3==0)out+=',';out+=digits[i];}
    return (negative?"-$":"$")+out;
}

// Engine contract (host: SEH-guarded game calls; tests: fakes). Every method
// returns false when the game faulted or the memory is not readable/writable.
//   bool balance(int which,std::int64_t& out)       0 cash, 1 bank, 2 stash, 3 total
//   bool player(std::uint64_t& inventory)           0 when there is no player
//   int  collect(std::uint64_t inventory,WalletBucket,std::array<std::uint64_t,8>& items,std::uint32_t& count)
//                                                   0 ok, 1 not ready, 2 unknown currency, 3 fault
//   bool stack(std::uint64_t item,std::uint32_t& type,std::int64_t& quantity)
//   bool swap(std::uint64_t item,std::int64_t expected,std::int64_t value,bool& swapped)
//   bool hud(const WalletBalances&)
//   int  pay(std::uint64_t inventory,std::int64_t amount)                    0 taken, 1 not ready, 2 refused, 3 fault
//   int  bank_pay(std::uint64_t inventory,std::int64_t amount,std::int64_t& fits)   as pay, 4 account full
template<class Engine> class WalletCore {
public:
    explicit WalletCore(Engine& engine):engine_(engine){}
    bool faulted()const{return faulted_;}
    WalletResult balances(WalletBalances& out){
        if(faulted_)return WalletResult::Faulted;
        std::int64_t values[4]{};
        for(int i=0;i<4;++i)if(!engine_.balance(i,values[i]))return fault();
        out={values[0],values[1],values[2],values[3]};return WalletResult::Ok;
    }
    // Cash: absolute sets the first stack so the game's cash getter reads
    // value; otherwise value is a signed change. The wallet keeps at least $1:
    // the game may delete an emptied item, leaving nothing to change.
    WalletResult cash(bool absolute,std::int64_t value,std::int64_t& before,std::int64_t& after){
        if(faulted_)return WalletResult::Faulted;
        if(absolute&&value<1)return WalletResult::Invalid;
        if(!absolute&&value==0)return WalletResult::Invalid;
        std::uint64_t inventory{};if(!engine_.player(inventory))return fault();if(!inventory)return WalletResult::NoPlayer;
        std::array<std::uint64_t,kWalletMaxStacks> items{};std::uint32_t count{};
        const int walked=engine_.collect(inventory,WalletBucket::Cash,items,count);
        if(walked==3)return fault();if(walked!=0)return WalletResult::NotReady;
        if(count>kWalletMaxStacks)return WalletResult::Invalid;
        if(!count)return WalletResult::NoCashItem;
        std::array<std::int64_t,kWalletMaxStacks> quantity{};
        for(std::uint32_t k=0;k<count;++k){std::uint32_t type{};if(!engine_.stack(items[k],type,quantity[k])||type!=kWalletCashItem||quantity[k]<0||quantity[k]>kWalletPlausible)return WalletResult::Invalid;}
        std::int64_t now{};if(!engine_.balance(0,now))return fault();
        before=after=now;
        if(now<0||now>kWalletPlausible)return WalletResult::Invalid;
        if(!absolute&&value>0&&now>=kWalletCashCap)return WalletResult::AtLimit;
        const std::int64_t target=std::min(absolute?value:now+value,kWalletCashCap);
        const std::int64_t next=quantity[0]+(target-now);
        if(next<1||target<1)return WalletResult::Invalid;
        if(next==quantity[0])return WalletResult::Ok;
        bool swapped{};if(!engine_.swap(items[0],quantity[0],next,swapped))return fault();
        if(!swapped)return WalletResult::Changed;
        std::uint32_t type{};std::int64_t readback{};
        if(!engine_.stack(items[0],type,readback))return fault();
        WalletBalances game{};if(balances(game)!=WalletResult::Ok)return WalletResult::Faulted;
        after=game.cash;engine_.hud(game);
        return readback==next&&after==target?WalletResult::Ok:WalletResult::Unconfirmed;
    }
    // Pays the story character's own inventory through the game's transaction
    // (works from $0). Booked on the game's own time: the caller confirms.
    WalletResult pay_cash(std::int64_t amount,std::int64_t& before,std::int64_t& paid){
        paid=0;if(faulted_)return WalletResult::Faulted;if(amount<1)return WalletResult::Invalid;
        std::uint64_t inventory{};if(!engine_.player(inventory))return fault();if(!inventory)return WalletResult::NoPlayer;
        if(!engine_.balance(0,before))return fault();
        if(before<0||before>kWalletPlausible)return WalletResult::Invalid;
        if(before>=kWalletCashCap)return WalletResult::AtLimit;
        paid=std::min(amount,kWalletCashCap-before);
        const int result=engine_.pay(inventory,paid);
        if(result==3)return fault();if(result==1)return WalletResult::NotReady;if(result!=0){paid=0;return WalletResult::Refused;}
        return WalletResult::Ok;
    }
    // A deposit into the bank account through the game's own transaction, so it
    // can be spent and moved; writing the number would make the game refuse
    // bank transactions until a reload. Only ever raises the balance.
    WalletResult pay_bank(std::int64_t amount,std::int64_t& before,std::int64_t& paid){
        paid=0;if(faulted_)return WalletResult::Faulted;if(amount<1)return WalletResult::Invalid;
        std::uint64_t inventory{};if(!engine_.player(inventory))return fault();if(!inventory)return WalletResult::NoPlayer;
        if(!engine_.balance(1,before))return fault();
        if(before<0||before>kWalletPlausible)return WalletResult::Invalid;
        if(before>=kWalletBankCap)return WalletResult::AtLimit;
        std::int64_t fits{};const int result=engine_.bank_pay(inventory,std::min(amount,kWalletBankCap-before),fits);
        if(result==3)return fault();if(result==1)return WalletResult::NotReady;if(result==4)return WalletResult::AccountFull;
        if(result!=0||fits<1)return WalletResult::Refused;
        paid=fits;return WalletResult::Ok;
    }
private:
    WalletResult fault(){faulted_=true;return WalletResult::Faulted;}
    Engine& engine_;bool faulted_{};
};

// Host exports, resolved by the plugin. Results are WalletResult values.
struct LiveMoneyPort {
    std::function<std::uint32_t()> capability;  // bit 0 wallet, bit 1 pay cash, bit 2 bank deposit
    std::function<int(WalletBalances&)> balances;
    std::function<int(bool absolute,std::int64_t value,std::int64_t& before,std::int64_t& after)> cash;
    std::function<int(std::int64_t amount,std::int64_t& before,std::int64_t& paid)> pay_cash;
    std::function<int(std::int64_t amount,std::int64_t& before,std::int64_t& paid)> pay_bank;
    std::function<std::string()> blocked;       // e.g. playing as another character
};
struct LiveMoneyQualification {bool wallet{},pay{},bank{};};
struct LiveMoneyResult {bool ok{};std::string message;};
inline constexpr std::uint32_t kLiveMoneyWallet=1,kLiveMoneyPay=2,kLiveMoneyBank=4;

// Menu side of the live Money page. The row IDs it owns all start "money.".
class LiveMoney {
public:
    // Selecting a value never touches the game. All transactions, including
    // deposits, follow the same checks and read-back as the preset amounts.
    bool select_custom(std::string_view digits){
        if(digits.empty()||digits.size()>10)return false;
        std::int64_t value=0;
        for(char c:digits){
            if(c<'0'||c>'9')return false;
            value=value*10+(c-'0');
        }
        if(value<1||value>kWalletCashCap)return false;
        custom_=value;
        return true;
    }
    void select_preset(){custom_=0;}
    std::int64_t selected(std::size_t index)const{return custom_?custom_:amount(index);}
    void configure(LiveMoneyPort port){port_=std::move(port);}
    void qualify(LiveMoneyQualification q){qualification_=q;if(!q.wallet)lock_cash_=false;if(!q.bank)lock_bank_=false;}
    static bool owns(const std::string& id){return id.rfind("money.",0)==0;}
    bool toggled(const std::string& id)const{return id=="money.lock"?lock_cash_:id=="money.lockbank"?lock_bank_:false;}
    bool pending()const{return pending_.kind!=Pending::None;}
    std::uint32_t capability()const{
        std::uint32_t bits=port_.capability?port_.capability():0u;
        if(!qualification_.wallet)bits=0;if(!qualification_.pay)bits&=~kLiveMoneyPay;if(!qualification_.bank)bits&=~kLiveMoneyBank;
        return bits;
    }
    std::string blocked(const std::string& id,bool on)const{
        if(id=="money.amount"||id=="money.custom"||id=="money.saved"||id=="money.note")return {};
        if(on&&(id=="money.lock"||id=="money.lockbank"))return {};
        if(faulted_)return "Live money switched off after a game fault; restart the game to use it again";
        const auto bits=capability();
        if(!port_.balances)return "Live money is not configured for this session";
        if(!(bits&kLiveMoneyWallet))return "Live money is not qualified for this process (wallet code check)";
        if(id=="money.cash"||id=="money.bank"||id=="money.stash"||id=="money.total"||id=="money.read")return {};
        if((id=="money.pay")&&!(bits&kLiveMoneyPay))return "Paying cash through the game is not qualified for this process";
        if((id=="money.deposit"||id=="money.lockbank")&&!(bits&kLiveMoneyBank))return "Bank deposits are not qualified for this process";
        if(pending())return std::string("Waiting for the game to book the last transaction");
        if(port_.blocked){const auto why=port_.blocked();if(!why.empty())return why;}
        return {};
    }
    std::string suffix(const std::string& id,std::size_t amount_index)const{
        auto shown=[&](std::int64_t value){return have_?wallet_money(value):std::string("unread");};
        if(id=="money.cash")return shown(balances_.cash);
        if(id=="money.bank")return shown(balances_.bank);
        if(id=="money.stash")return shown(balances_.stash);
        if(id=="money.total")return shown(balances_.total);
        if(id=="money.amount")return wallet_money(selected(amount_index))+(custom_?" custom":"");
        if(id=="money.lock")return lock_cash_?"ON "+wallet_money(locked_cash_):"OFF";
        if(id=="money.lockbank")return lock_bank_?"ON "+wallet_money(locked_bank_):"OFF";
        return {};
    }
    static std::string description(const std::string& id){
        if(id=="money.custom")return "Type 1 to 2,000,000,000 in whole dollars, then press Enter to select it. Choose an action to spend or change money. Left or Right on Amount returns to presets.";
        if(id=="money.note")return "Live: these rows change the money of the running game now. Save-file money (under Saves) is staged into a snapshot and only applies when that save is reloaded.";
        if(id=="money.cash"||id=="money.bank"||id=="money.stash"||id=="money.total")return "Read live from the game's own balance getters, refreshed every second while the trainer runs.";
        if(id=="money.amount")return "The amount the actions below add, remove, set, pay or deposit (up to $2,000,000,000 cash).";
        if(id=="money.add"||id=="money.remove"||id=="money.set")return "Live: changes the wallet's cash item now and reads it back. The wallet must already hold at least $1; the game's own display catches up after a purchase. GTA VI is reported to cap pocket cash at $20,000; above that shops may refuse purchases.";
        if(id=="money.pay")return "Live: the game pays your story character the amount through its own transaction, as when the story pays you. Works from $0.";
        if(id=="money.deposit")return "Live: the game books the amount into the bank account as a deposit, so it can be spent and moved. Never lowers the balance; the game's account limit applies.";
        if(id=="money.lock")return "Live: keeps the wallet at the amount it holds when switched on; spending and pickups are undone within two seconds.";
        if(id=="money.lockbank")return "Live: tops the bank back up by deposit when it drops below the amount it held when switched on.";
        if(id=="money.saved")return "Applied on reload: stage a money edit in a save snapshot; it takes effect only after that save is loaded again.";
        return {};
    }
    static std::int64_t amount(std::size_t index){return kWalletSteps[std::min(index,kWalletSteps.size()-1)];}
    LiveMoneyResult activate(const std::string& id,std::size_t amount_index,std::uint64_t now){
        if(id=="money.lock"&&lock_cash_){lock_cash_=false;return {true,"Cash lock off"};}
        if(id=="money.lockbank"&&lock_bank_){lock_bank_=false;return {true,"Bank lock off"};}
        if(const auto why=blocked(id,false);!why.empty())return {false,why};
        const auto value=selected(amount_index);
        if(id=="money.cash"||id=="money.bank"||id=="money.stash"||id=="money.total"||id=="money.read"){
            if(!refresh(now))return {false,"Balances not read: "+last_};
            return {true,"Cash "+wallet_money(balances_.cash)+", bank "+wallet_money(balances_.bank)+", stash "+wallet_money(balances_.stash)+", total "+wallet_money(balances_.total)};
        }
        if(id=="money.add"||id=="money.remove"||id=="money.set"){
            if(!port_.cash)return {false,"Live cash editing is not configured"};
            std::int64_t before{},after{};
            const auto r=result(port_.cash(id=="money.set",id=="money.remove"?-value:value,before,after));
            if(r!=WalletResult::Ok)return {false,std::string("Cash not changed: ")+wallet_text(r)};
            if(lock_cash_)locked_cash_=after;
            refresh(now);
            return {true,"Cash "+wallet_money(before)+" -> "+wallet_money(after)+" (live)"};
        }
        if(id=="money.pay"||id=="money.deposit"){
            const bool bank=id=="money.deposit";auto& call=bank?port_.pay_bank:port_.pay_cash;
            if(!call)return {false,"Live payment is not configured"};
            std::int64_t before{},paid{};const auto r=result(call(value,before,paid));
            if(r!=WalletResult::Ok)return {false,std::string(bank?"Bank not changed: ":"Cash not paid: ")+wallet_text(r)};
            pending_={bank?Pending::Bank:Pending::Cash,before,before+paid,now+(bank?3000u:1500u)};
            return {true,(bank?"Depositing ":"Paying ")+wallet_money(paid)+"; waiting for the game to book it"};
        }
        if(id=="money.lock"||id=="money.lockbank"){
            if(!refresh(now))return {false,"Lock not set: "+last_};
            if(id=="money.lock"){if(balances_.cash<1)return {false,"Cash cannot be locked at $0; pay cash first"};lock_cash_=true;locked_cash_=balances_.cash;return {true,"Cash locked at "+wallet_money(locked_cash_)};}
            lock_bank_=true;locked_bank_=balances_.bank;return {true,"Bank locked at "+wallet_money(locked_bank_)};
        }
        return {false,"Unknown money action"};
    }
    // Returns a message when a booking finished. allowed: experimental actions
    // are still enabled; otherwise the locks stop. visible: the Money page is
    // on screen, so the balances are refreshed once a second.
    std::string advance(std::uint64_t now,bool allowed=true,bool visible=false){
        std::string message;
        if(!allowed)lock_cash_=lock_bank_=false;
        if(faulted_||!(capability()&kLiveMoneyWallet)){lock_cash_=lock_bank_=false;pending_={};return message;}
        if(pending()){
            if(now<pending_.next_poll)return message;pending_.next_poll=now+100;
            if(!refresh(now)){pending_={};return "Booking not confirmed: "+last_;}
            const auto value=pending_.kind==Pending::Bank?balances_.bank:balances_.cash;
            if(value>pending_.before){
                const bool bank=pending_.kind==Pending::Bank;
                if(bank&&lock_bank_)locked_bank_=std::max(locked_bank_,value);
                if(!bank&&lock_cash_)locked_cash_=value;
                message=std::string(bank?"Bank ":"Cash ")+wallet_money(pending_.before)+" -> "+wallet_money(value)+" (booked by the game)";
                if(value<pending_.target)message+="; the game took less than asked";
                pending_={};return message;
            }
            if(now>=pending_.deadline){
                message=std::string(pending_.kind==Pending::Bank?"Bank":"Cash")+" stayed at "+wallet_money(value)+": "+wallet_text(WalletResult::Unconfirmed);
                retry_at_=now+10000;pending_={};
            }
            return message;
        }
        if(visible&&now>=refresh_at_)refresh(now);
        if((!lock_cash_&&!lock_bank_)||now<lock_at_||now<retry_at_)return message;
        lock_at_=now+2000;
        if(!refresh(now)||(port_.blocked&&!port_.blocked().empty()))return message;
        if(lock_cash_&&balances_.cash!=locked_cash_&&port_.cash){
            if(balances_.cash>=1){std::int64_t before{},after{};const auto r=result(port_.cash(true,locked_cash_,before,after));if(r!=WalletResult::Ok)retry_at_=now+10000;}
            else if((capability()&kLiveMoneyPay)&&port_.pay_cash){std::int64_t before{},paid{};if(result(port_.pay_cash(locked_cash_,before,paid))==WalletResult::Ok)pending_={Pending::Cash,before,before+paid,now+1500};else retry_at_=now+10000;}
        }
        if(!pending()&&lock_bank_&&balances_.bank<locked_bank_&&(capability()&kLiveMoneyBank)&&port_.pay_bank){
            std::int64_t before{},paid{};const auto r=result(port_.pay_bank(locked_bank_-balances_.bank,before,paid));
            if(r==WalletResult::Ok)pending_={Pending::Bank,before,before+paid,now+3000};
            else{if(r==WalletResult::AccountFull)locked_bank_=balances_.bank;retry_at_=now+10000;}
        }
        return message;
    }
    const WalletBalances& balances()const{return balances_;}
    bool faulted()const{return faulted_;}
private:
    struct Pending {enum Kind{None,Cash,Bank} kind{None};std::int64_t before{},target{};std::uint64_t deadline{},next_poll{};};
    WalletResult result(int code){
        const auto r=code>=0&&code<=static_cast<int>(WalletResult::Changed)?static_cast<WalletResult>(code):WalletResult::Faulted;
        if(r==WalletResult::Faulted){faulted_=true;lock_cash_=lock_bank_=false;pending_={};}
        return r;
    }
    bool refresh(std::uint64_t now){
        refresh_at_=now+1000;
        if(!port_.balances||faulted_||!(capability()&kLiveMoneyWallet)){last_="unavailable";have_=false;return false;}
        WalletBalances value{};const auto r=result(port_.balances(value));
        if(r!=WalletResult::Ok){last_=wallet_text(r);have_=false;return false;}
        balances_=value;have_=true;return true;
    }
    std::int64_t custom_{};
    LiveMoneyPort port_;LiveMoneyQualification qualification_;WalletBalances balances_;Pending pending_;
    bool have_{},faulted_{},lock_cash_{},lock_bank_{};std::int64_t locked_cash_{},locked_bank_{};
    std::uint64_t refresh_at_{},lock_at_{},retry_at_{};std::string last_;
};
}
