// Original bounded dynamic clothing controller. No VM code or default provider.
#pragma once
#include "composition.hpp"
namespace mandy {
// The gameplay deadline and the native lease lifetime are independent.
// Only a new finite step can start a fresh wait. Polls, retries, new messages
// and user input cannot renew the deadline or revive a stopped sequence.
class WardrobeWait {
public:
    static constexpr std::uint64_t limit_ms=5000;
    bool update(std::uint64_t now,bool busy,unsigned step){
        if(!busy){*this={};return false;}
        if(expired_)return false;
        if(!armed_||step>step_){armed_=true;step_=step;start_=now;return false;}
        if(now-start_<limit_ms)return false;
        expired_=true;
        return true;
    }
    bool expired()const{return expired_;}
private:
    std::uint64_t start_{};
    unsigned step_{};
    bool armed_{},expired_{};
};
enum class LeafRecoveryState {Pending,Restored,Refused,Uncertain};
struct ClothingLeafPreparation {GarmentSubmission result{GarmentSubmission::Refused};OutfitDescriptor descriptor{};bool already_selected{};int code{-1};};
struct ClothingLeafBackend {
    std::function<bool()> qualified;
    std::function<ClothingLeafPreparation(std::uint64_t,std::uint32_t,std::uint32_t)> prepare;
    std::function<bool(OutfitDescriptor)> owned;
    std::function<std::uint32_t(OutfitDescriptor)> definitions;
    std::function<GarmentSubmission(std::uint64_t,OutfitDescriptor)> merge;
    std::function<std::uint32_t(OutfitDescriptor)> verified;
    std::function<std::uint32_t(OutfitDescriptor)> attached;
    std::function<GarmentSubmission(OutfitDescriptor)> release;
    std::function<GarmentSubmission(OutfitDescriptor)> abandon;
    std::function<bool()> start_recovery;
    std::function<LeafRecoveryState()> recovery;
};
class ClothingLeafController {
public:
    explicit ClothingLeafController(ClothingLeafBackend backend):api_(std::move(backend)){}
    bool begin(std::uint64_t ped,std::uint32_t key,std::uint32_t state,std::uint64_t now){
        if(active_||held_||uncertain_||recovery_pending_)return false;
        if(!qualified()||!ped||!key||!state)return fail("Dynamic clothing backend/subject is not qualified");
        ClothingLeafPreparation result;try{result=api_.prepare(ped,key,state);}catch(...){result.result=GarmentSubmission::Uncertain;}
        if(result.result==GarmentSubmission::Uncertain){held_=uncertain_=active_=true;return unresolved("Native leaf acquisition is uncertain; no repeated acquire or blind release");}
        if(result.already_selected&&result.result==GarmentSubmission::Accepted){finished_=true;stage_="already-selected";message_="Requested clothing state is already selected; no additional native owner acquired";return true;}
        if(result.result!=GarmentSubmission::Accepted){
            if(result.code==3)return fail("Garment or current outfit metadata is unavailable. Try another style");
            if(result.code==9)return fail("Clothing attachment limit reached. Remove an item first");
            return fail("Clothing preparation refused (code "+std::to_string(result.code)+")");
        }
        descriptor_=result.descriptor;ped_=ped;held_=active_=true;finished_=submitted_=cancel_=false;stable_=ack_=0;
        const auto expected=(static_cast<std::uint64_t>(state)<<32)|key;
        if(descriptor_.low!=expected||descriptor_.high!=0xff0f0401||!api_.owned(descriptor_)){uncertain_=true;return unresolved("Prepared leaf descriptor/ownership contract refused; native lease retained");}
        next_poll_=now;deadline_=now+WardrobeWait::limit_ms;stage_="waiting-leaf-assets";message_="Native clothing leaf held; checking full readiness and exact single definition";return true;
    }
    void advance(std::uint64_t now){
        if(!active_||uncertain_||now<next_poll_)return;
        next_poll_=now+60;
        try{
            if(!qualified()){stage_="qualification-pending";message_="Runtime profile unavailable; no mutation or uncertain lease release";return;}
            if(recovering_){const auto state=api_.recovery();if(state==LeafRecoveryState::Pending)return;
                if(state==LeafRecoveryState::Restored){active_=recovering_=recovery_pending_=false;stage_="rolled-back";message_=failure_+"; exact prior wardrobe/identity restored";return;}
                active_=recovering_=false;recovery_pending_=true;stage_="recovery-pending";message_="Exact restoration remains required; new clothing changes stay blocked";return;
            }
            if(!submitted_){
                if(cancel_){stop("Clothing request canceled before application");return;}
                if(now>=deadline_){stop("Native leaf readiness timed out before application");return;}
                const auto definitions=api_.definitions(descriptor_);
                if(definitions==2){stop("Native leaf has no drawable definition in this context; conditional/empty item was not applied");return;}
                if(definitions==UINT32_MAX){stop("Native leaf did not resolve to the exact single clothing key/state/category");return;}
                if(definitions!=1)return;
                const auto result=api_.merge(ped_,descriptor_);
                if(result==GarmentSubmission::Refused){stop("Native clothing merge refused before enqueue");return;}
                if(result==GarmentSubmission::Uncertain){uncertain_=true;unresolved("Native merge ownership is uncertain; no repeat or blind cleanup");return;}
                submitted_=true;deadline_=now+WardrobeWait::limit_ms;stage_="checking-leaf-selection";message_="One clothing merge submitted; checking target and every protected identity/body state";return;
            }
            const auto selected=api_.verified(descriptor_);
            if(cancel_||selected!=1){
                stable_=0;
                if(!cancel_&&now<deadline_)return;
                if(!held_){active_=false;finished_=false;stage_="post-release-mismatch";message_="Appearance changed after confirmed cleanup; no blind overwrite";return;}
                const auto ack=api_.attached(descriptor_);if(ack!=1){ack_=0;stage_="actor-cleanup-only";message_="Clothing stopped. Retaining the lease until actor ownership is confirmed";return;}
                if(++ack_<2)return;
                const auto result=api_.abandon(descriptor_);if(result!=GarmentSubmission::Accepted){if(result==GarmentSubmission::Uncertain)uncertain_=true;unresolved("Acknowledged leaf cleanup/recovery authority is not confirmed");return;}
                held_=false;recovery_pending_=true;failure_=cancel_?"Clothing change canceled after enqueue":"Clothing/identity readback did not match";
                start_recovery();return;
            }
            if(++stable_<2)return;
            if(held_){const auto result=api_.release(descriptor_);if(result!=GarmentSubmission::Accepted){if(result==GarmentSubmission::Uncertain)uncertain_=true;unresolved("Confirmed target could not release its caller lease safely");return;}
                held_=false;stable_=0;deadline_=now+WardrobeWait::limit_ms;stage_="checking-leaf-after-release";return;}
            active_=false;finished_=true;stage_="states-confirmed";message_="Clothing state and protected identity coexist after caller release; visual fit remains unverified";
        }catch(...){uncertain_=true;unresolved("Dynamic clothing transport failed; ownership retained");}
    }
    void cancel(){if(!active_)return;cancel_=true;}
    bool recover(){if(active_||held_||uncertain_||!recovery_pending_)return false;next_poll_=0;return start_recovery();}
    bool active()const{return active_;}bool held()const{return held_||uncertain_;}bool verified()const{return finished_;}bool recovery_pending()const{return recovery_pending_;}
    const std::string& stage()const{return stage_;}const std::string& message()const{return message_;}
private:
    ClothingLeafBackend api_;OutfitDescriptor descriptor_{};std::uint64_t ped_{},deadline_{},next_poll_{};unsigned stable_{},ack_{};
    bool active_{},held_{},uncertain_{},submitted_{},cancel_{},finished_{},recovering_{},recovery_pending_{};std::string stage_{"idle"},message_,failure_;
    bool qualified()const{return api_.qualified&&api_.qualified()&&api_.prepare&&api_.owned&&api_.definitions&&api_.merge&&api_.verified&&api_.attached&&api_.release&&api_.abandon&&api_.start_recovery&&api_.recovery;}
    bool fail(std::string why){stage_="refused";message_=std::move(why);return false;}
    bool unresolved(std::string why){stage_="cleanup-unresolved";message_=std::move(why);return false;}
    void stop(std::string why){if(held_){const auto result=api_.release(descriptor_);if(result!=GarmentSubmission::Accepted){if(result==GarmentSubmission::Uncertain)uncertain_=true;unresolved("Unapplied leaf release is not confirmed; no repeated decrement");return;}held_=false;}
        active_=false;finished_=false;stage_="stopped";message_=std::move(why);}
    bool start_recovery(){const bool accepted=api_.start_recovery();
        // A child can return false after accepting acquisition but retaining an
        // uncertain descriptor. Its Pending state still owns that exact work;
        // supervise it instead of exposing a false idle/retryable outer state.
        if(accepted||api_.recovery()==LeafRecoveryState::Pending){active_=recovering_=true;stage_="restoring-exact-wardrobe";message_="Exact restoration owns pending work; waiting for independent recovery and resource cleanup";return true;}
        active_=false;stage_="recovery-pending";message_=failure_+"; exact before snapshot retained for Reset";return false;}
};
}
