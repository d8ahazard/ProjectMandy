// Original actor-lifetime guard. Reading the actor remains on the gameplay thread.
#pragma once
#include "host_abi.hpp"
#include <cstdint>
#include <optional>

namespace mandy {
struct PowerIdentity { Entity entity;std::uint64_t model{},process{};bool alive{}; };
class PowerSession {
public:
    // An interrupted session must disarm before any new physical operation.
    bool interrupted(const std::optional<PowerIdentity>& current){
        if(!current||!current->entity||!current->model||!current->process||!current->alive){owner_.reset();return true;}
        if(owner_&&(owner_->entity.lo!=current->entity.lo||owner_->entity.hi!=current->entity.hi||
                    owner_->model!=current->model||owner_->process!=current->process)){owner_.reset();return true;}
        owner_=current;return false;
    }
    void clear(){owner_.reset();}
private:
    std::optional<PowerIdentity> owner_;
};
}
