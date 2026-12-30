// Keeps controller and keyboard from the game while you type, on runners that give the
// game no GameInput (pad_hook.hpp has nothing to patch there).
//
// Hustler and the runners made from it, such as Vodka Continued's native mode, read the
// controllers themselves. They put their own code in the place of the game's function that
// reads a controller, and that code hands each button, trigger and stick to the game's own
// small functions for them. Those are followed here, from the first plate page on.
//
// Where these functions are and what they take are facts from hustler's source
// (crates/hustler-input/src/engine.rs). None of its code is here.
#pragma once
#include <vise.hpp>
#include "pad_hook.hpp"
#include "plate_center.hpp"

namespace engine_pad {

constexpr uint32_t kReadPad = 0x7A4150, kReadKeys = 0x43A1C30; // the runner's code stands here
constexpr uint32_t kUnused = 0x43A0EC4;                        // and nothing (0F 1F 44 00 00) here
constexpr uint32_t kButton = 0x439EEB0, kTrigger = 0x439EEF0, kLeft = 0x1FEC90, kRight = 0x20CD2B0;
constexpr uint32_t kKeys = 0x9AB17E8, kKeysSize = 512; // two tables of 256 keys

// The game's numbers for the buttons, 2 to 15, as GameInput has them.
constexpr uint32_t kBits[16] = {0, 0, 0x400, 0x800, 0x20, 0x8, 0x4, 0x10, 0x2, 0x1000, 0x2000, 0x1, 0x40, 0x200, 0x80, 0x100};

using Button = uint64_t (*)(void*, uint32_t, uint32_t);
using Trigger = uint64_t (*)(void*, uint32_t, float, float, float);
using Stick = uint64_t (*)(void*, float, float);
inline Button button = nullptr;
inline Trigger trigger = nullptr;
inline Stick left = nullptr, right = nullptr;
inline std::atomic<uint8_t*> keys{nullptr};
inline std::atomic<uint32_t> calls{0};     // for the log
inline std::atomic<uint64_t> down_ms{0};   // when any button was last held

inline bool blocking() { return pad_hook::blocking.load(std::memory_order_relaxed); }
inline uint64_t on_button(void* pad, uint32_t number, uint32_t down) {
    calls.fetch_add(1, std::memory_order_relaxed);
    if (down != 0) down_ms.store(GetTickCount64(), std::memory_order_relaxed);
    if (blocking()) {
        if (number == 2) { // the first one of a reading; the keys were read just before
            pad_hook::pad_reads.fetch_add(1, std::memory_order_relaxed);
            if (uint8_t* const k = keys.load(std::memory_order_relaxed)) {
                std::memset(k, 0, kKeysSize);
                pad_hook::key_reads.fetch_add(1, std::memory_order_relaxed);
            }
        }
        down = number < 16 ? pad_hook::given.load(std::memory_order_relaxed) & kBits[number] : 0;
    }
    return button(pad, number, down);
}
inline uint64_t on_trigger(void* pad, uint32_t number, float pull, float rest, float end) {
    return trigger(pad, number, blocking() ? 0.0f : pull, rest, end);
}
inline uint64_t on_left(void* pad, float x, float y) { return blocking() ? left(pad, 0, 0) : left(pad, x, y); }
inline uint64_t on_right(void* pad, float x, float y) { return blocking() ? right(pad, 0, 0) : right(pad, x, y); }

class Hooks {
public:
    // Whether the runner reads the controllers in the way described above.
    template <class Log> bool look(uint64_t base, Log&& log) {
        uint8_t pad[8]{}, key[8]{}, unused[5]{};
        if (base == 0 || !plate_center::get(base + kReadPad, pad) || !plate_center::get(base + kReadKeys, key) || !plate_center::get(base + kUnused, unused)) return false;
        const std::string is = plate_center::hex(pad, 8) + " " + plate_center::hex(key, 8) + " " + plate_center::hex(unused, 5);
        constexpr uint8_t nothing[5] = {0x0F, 0x1F, 0x44, 0, 0};
        ok_ = pad[0] == 0xE9 && key[0] == 0xE9 && std::memcmp(unused, nothing, 5) == 0;
        base_ = base;
        log("who reads the controller: " + is + (ok_ ? ", the runner itself" : ", not known"));
        return ok_;
    }
    bool found() const { return ok_; }
    // From the first plate page on.
    template <class Log> void attach(const vise::Host& host, Log&& log) {
        if (!ok_ || tried_) return;
        tried_ = true;
        const auto put = [&](uint32_t rva, auto* ours, auto& original, int i) {
            uint8_t is[16]{};
            (void)plate_center::get(base_ + rva, is);
            const auto s = host.register_hook(rva, ours, &original, &hooks_[i]);
            const bool done = s == VISE_OK && original != nullptr;
            log("the game's " + std::string(i == 0 ? "buttons" : i == 1 ? "triggers" : i == 2 ? "left stick" : "right stick") + ": " + plate_center::hex(is, 16) +
                (done ? ", followed" : ", can't be followed (" + std::to_string(static_cast<int>(s)) + ")"));
            return done;
        };
        attached_ = put(kButton, &on_button, button, 0);
        if (!attached_) return;
        put(kTrigger, &on_trigger, trigger, 1);
        put(kLeft, &on_left, left, 2);
        put(kRight, &on_right, right, 3);
        MEMORY_BASIC_INFORMATION m{};
        auto* const at = reinterpret_cast<uint8_t*>(base_ + kKeys);
        if (VirtualQuery(at, &m, sizeof m) != 0 && m.State == MEM_COMMIT && (m.Protect & (PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)) != 0)
            keys.store(at);
    }
    // Typing starts. pad_hook::unblock ends it.
    pad_hook::Taken block() const {
        if (!attached_) return {false, false};
        pad_hook::blocking.store(true);
        return {true, keys.load() != nullptr};
    }
    // A button is down, or was a moment ago.
    bool down() const { return attached_ && GetTickCount64() - down_ms.load() < pad_hook::kHoldMs; }
    void remove(const vise::Host& host) {
        for (auto& h : hooks_) {
            if (vise_handle_valid(h)) (void)host.unregister_hook(h);
            h = {};
        }
        attached_ = false;
    }

private:
    uint64_t base_ = 0;
    bool ok_ = false, tried_ = false, attached_ = false;
    vise_handle_t hooks_[4]{};
};

} // namespace engine_pad
