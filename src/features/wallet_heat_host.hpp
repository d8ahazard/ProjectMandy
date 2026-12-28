#pragma once
#include <cstdint>
#include "../trainer/heat_records.hpp"
namespace pm::features::wallet_heat {
// Records the mapped title; every game address is signature-checked before its
// first use and nothing runs without experimental consent.
bool configure(void* title,std::uint64_t image_bytes,bool experimental) noexcept;
}
// Script callback only. Results are mandy::WalletResult values.
extern "C" {
__declspec(dllexport) std::uint32_t pm_wallet_capability() noexcept;  // bit 0 wallet, 1 pay cash, 2 bank deposit
__declspec(dllexport) int pm_wallet_balances(std::int64_t* cash_bank_stash_total4) noexcept;
__declspec(dllexport) int pm_wallet_cash(std::uint32_t absolute,std::int64_t value,std::int64_t* before,std::int64_t* after) noexcept;
__declspec(dllexport) int pm_wallet_pay_cash(std::int64_t amount,std::int64_t* before,std::int64_t* paid) noexcept;
__declspec(dllexport) int pm_wallet_pay_bank(std::int64_t amount,std::int64_t* before,std::int64_t* paid) noexcept;
__declspec(dllexport) std::uint32_t pm_heat_capability() noexcept;
__declspec(dllexport) int pm_heat_request(std::uint32_t op,std::uint32_t mask) noexcept;
__declspec(dllexport) void pm_heat_step(std::uint64_t budget_us) noexcept;
__declspec(dllexport) std::uint32_t pm_heat_status(mandy::HeatStatus* out,std::uint32_t bytes) noexcept;
}
