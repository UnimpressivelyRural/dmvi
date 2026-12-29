// How much money the player has, asked with the game's own functions for it. Only read,
// never changed: it tells whether the shop took its money.
//
// Where they are: Kerosene (MIT, ACDevkit/Kerosene).
#pragma once
#include "plate_center.hpp"

namespace wallet {

constexpr uint32_t kCash = 0xB7C9E0, kBank = 0xB7C910; // int64 ()
constexpr uint8_t kCashIs[] = {0x48, 0x83, 0xEC, 0x28, 0x48, 0x8B, 0x05, 0x4D, 0xA4, 0xFD, 0x09, 0x48},
                  kBankIs[] = {0x48, 0x83, 0xEC, 0x28, 0x48, 0x8B, 0x05, 0x1D, 0xA5, 0xFD, 0x09, 0x48};
using Balance = int64_t (*)();
inline Balance cash = nullptr, bank = nullptr;

inline bool find(uint64_t image) {
    const auto is = [&](uint32_t rva, const uint8_t* b, size_t n) {
        return plate_center::readable(image + rva, n) && std::memcmp(reinterpret_cast<const void*>(image + rva), b, n) == 0;
    };
    if (image == 0 || !is(kCash, kCashIs, sizeof kCashIs) || !is(kBank, kBankIs, sizeof kBankIs)) return false;
    cash = reinterpret_cast<Balance>(image + kCash);
    bank = reinterpret_cast<Balance>(image + kBank);
    return true;
}
inline int64_t all() { return cash != nullptr ? cash() + bank() : -1; }

} // namespace wallet
