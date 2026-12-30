// The game's own button hints in the bottom right corner. The game draws them over
// everything a script can draw, so they are hidden while the full screen is open, and back
// as they were after it.
//
// The game's screen is made of trees of parts, one tree for each thing it shows. The hints
// are a tree by themselves: the one whose words are all in the bottom right corner. It is
// hidden as a whole, with the function the game itself shows and hides parts with. That
// function is also how the trees are found: whatever the game shows or hides goes through
// it, so no address is ever guessed. If the game doesn't look as expected, nothing is
// touched and the hints stay.
#pragma once
#include "plate_center.hpp"
#include <algorithm>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace game_hints {

using plate_center::get;
using plate_center::Sig;

// Shows or hides a part: does nothing if it already is, else writes it down in the part and
// tells the others about it. All of it is checked before it is used.
constexpr uint32_t kSetVisible = 0xB844A0;
constexpr uint8_t kSetVisibleIs[51] = {0x56, 0x48, 0x83, 0xEC, 0x20, 0x38, 0x91, 0x54, 0x01, 0x00, 0x00, 0x75, 0x06, 0x48, 0x83, 0xC4, 0x20,
                                       0x5E, 0xC3, 0x88, 0x91, 0x54, 0x01, 0x00, 0x00, 0xBA, 0xA2, 0x06, 0xA8, 0xE1, 0x48, 0x89, 0xCE, 0xE8,
                                       0x3A, 0x0C, 0x00, 0x00, 0x48, 0x89, 0xF1, 0x48, 0x83, 0xC4, 0x20, 0x5E, 0xE9, 0xED, 0x59, 0xAE, 0xFF};
// What is where in a part (from VISE's notes, MIT, and seen in the game).
constexpr size_t kParent = 0x70, kSize = 0x98, kPlace = 0x120, kVisible = 0x154, kChildCount = 0x16C, kChildren = 0x170, kPartSize = 0x178;
constexpr size_t kWordId = 0x198; // which words of the game it shows, 0 for a name or a number
constexpr uint32_t kWords[] = {0x61A2C90, 0x61A38E0}; // the kinds of part that show words
constexpr uint64_t kKindsBelow = 0x9000000;
using SetVisible = uint64_t(uint64_t part, uint8_t on);
inline SetVisible* original = nullptr;

// ---- what the game's own threads write ----
constexpr uint32_t kRing = 2048, kMaxHeld = 4;
inline std::atomic<uint64_t> ring[kRing]; // parts that were shown or hidden
inline std::atomic<uint32_t> head{0};
struct Held {
    std::atomic<uint64_t> part{0};
    std::atomic<uint8_t> wanted{1}; // what the game wants it to be, for afterwards
};
inline Held held[kMaxHeld];

inline std::atomic<bool> every{false}; // also the calls that change nothing: they lead to trees not known yet

inline uint64_t detour(uint64_t part, uint8_t on) {
    if (part == 0) return original(part, on);
    for (Held& h : held)
        if (h.part.load(std::memory_order_acquire) == part) {
            h.wanted.store(on != 0, std::memory_order_relaxed);
            return 0;
        }
    if (every.load(std::memory_order_relaxed) || *reinterpret_cast<const volatile uint8_t*>(part + kVisible) != on)
        ring[head.fetch_add(1, std::memory_order_relaxed) % kRing].store(part, std::memory_order_relaxed);
    return original(part, on);
}

class Hints {
public:
    std::function<void(const std::string&)> log = [](const std::string&) {};
    std::function<void(bool)> corner = [](bool) {}; // whether the corner is free, each time that changes

    void attach(const vise::Host& host, uint64_t image) {
        base_ = image;
        const auto is = [&](uint64_t rva, const uint8_t* b, size_t n) {
            return base_ != 0 && plate_center::same_code(base_ + rva, b, n);
        };
        const auto sig = [&](const Sig& s) { return is(s.rva, s.bytes, s.len); };
        if (base_ != 0 && is(kSetVisible, kSetVisibleIs, sizeof kSetVisibleIs) && sig(plate_center::kLock) && sig(plate_center::kUnlock)) {
            lock_ = reinterpret_cast<void (*)(void*)>(base_ + plate_center::kLock.rva);
            unlock_ = reinterpret_cast<void (*)(void*)>(base_ + plate_center::kUnlock.rva);
            const auto s = host.register_hook<SetVisible>(kSetVisible, &detour, &original, &hook_, {kSetVisibleIs, 16});
            hooked_ = s == VISE_OK && original != nullptr;
        }
        log(hooked_ ? "the game's hints can be hidden" : "the game's hints can't be hidden: this game is not as expected");
    }
    void remove(const vise::Host& host) {
        show();
        if (vise_handle_valid(hook_)) (void)host.unregister_hook(hook_);
        hook_ = {};
        hooked_ = false;
    }

    // Every tick: the trees that what changed belongs to.
    void follow(double now) {
        if (!hooked_) return;
        const uint32_t h = head.load(std::memory_order_relaxed);
        if (h - tail_ > kRing) tail_ = h - kRing;
        for (int n = 0, most = quiet_ ? 150 : 24; n < most && tail_ != h; ++tail_) {
            const uint64_t part = ring[tail_ % kRing].load(std::memory_order_relaxed);
            double& last = climbed_[part];
            if (last != 0 && now - last < (quiet_ ? 1 : 5)) continue;
            last = now + 0.001;
            climb(part, now);
            ++n;
        }
        if (climbed_.size() > 4000) climbed_.clear();
    }

    // A line of words that is on the screen at this place, in units of a 3840 x 2160 screen. 0: none.
    uint64_t words_at(float x, float y) {
        uint64_t found = 0;
        for (const auto& [at, changed] : tops_) {
            if (!top(at) || part_.visible != 1) continue;
            const Part screen = part_;
            int parts = 0;
            search(at, screen, x, y, 0, parts, found);
            if (found != 0) break;
        }
        return found;
    }
    // Which words it shows now. 0: they are gone.
    uint32_t words(uint64_t at, float x, float y) const {
        Part p;
        uint32_t id = 0;
        return at != 0 && read(at, p) && words_here(p, x, y) && p.visible == 1 && get(at + kWordId, id) ? id : 0;
    }

    // Every tick, while they should be away.
    void hide(double now) {
        if (!hiding_) {
            hiding_ = true;
            began_ = now;
            looked_ = -10;
            told_ = -1;
        }
        if (hooked_) {
            for (Held& h : held) {
                const uint64_t at = h.part.load();
                if (at == 0) continue;
                if (!top(at)) h.part.store(0), log("the game's hints are gone"); // the game threw them away
                else if (part_.visible == 1) set(at, false);                     // shown by another way
            }
            if (now - looked_ >= (away() != 0 || now - began_ > 0.5 ? 0.5 : 0.1)) {
                looked_ = now;
                look();
            }
        }
        const int free = away() != 0 ? 1 : now - began_ > 0.3 || !hooked_ ? 0 : -1;
        if (free < 0 || free == told_) return;
        told_ = free;
        if (free == 0) log("the game's hints weren't found:" + about_);
        corner(free == 1);
    }
    // While the shop is paid it asks "Buy and change?" over everything. What comes up from now
    // on is hidden too.
    void quiet(bool on) {
        if (on == quiet_) return;
        quiet_ = on;
        before_.clear();
        for (const auto& [at, changed] : tops_)
            if (top(at) && part_.visible == 1) before_.insert(at);
        every.store(on, std::memory_order_relaxed);
        if (!on) give_back(true);
    }
    // The shop didn't take the answer: perhaps it only does while the question can be seen.
    void reveal() {
        if (!quiet_) return;
        give_back(true);
        quiet_ = false;
        every.store(false, std::memory_order_relaxed);
        log("the shop's question may be seen");
    }
    // Every tick, after `follow`.
    void watch() {
        if (!hooked_ || !quiet_) return;
        for (const auto& [at, changed] : tops_) {
            if (before_.contains(at) || !top(at) || part_.visible != 1) continue;
            const auto free = std::find_if(std::begin(held), std::end(held), [](const Held& h) { return h.part.load() == 0; });
            if (free == std::end(held)) return;
            free->wanted.store(1);
            free->part.store(at);
            asks_.push_back(at);
            set(at, false);
            log("the shop's question is out of the way: " + std::to_string(part_.count) + " parts");
        }
    }
    void show() {
        if (!hiding_) return;
        hiding_ = false;
        give_back(false);
    }

private:
    void give_back(bool asks_only) {
        for (Held& h : held) {
            // The question stays away until the shop is done, also when the screen closes first.
            if (asks_only != (std::find(asks_.begin(), asks_.end(), h.part.load()) != asks_.end())) continue;
            const uint64_t at = h.part.exchange(0);
            if (at == 0) continue;
            const bool there = top(at) && part_.visible == 0, wanted = h.wanted.load() != 0;
            if (there && wanted) set(at, true);
            log(std::string(asks_only ? "the shop's question " : "the game's hints ") + (!there ? "are gone" : wanted ? "are back" : "stay away, as the game wants"));
        }
        if (asks_only) asks_.clear();
    }
    struct Part {
        uint64_t type = 0, parent = 0, children = 0;
        float x = 0, y = 0, w = 0, h = 0;
        uint32_t count = 0;
        uint8_t visible = 2;
    };
    struct Found { int corner = 0, elsewhere = 0, parts = 0; };

    // One look at a part. False if it isn't one.
    bool read(uint64_t at, Part& p) const {
        uint8_t b[kPartSize];
        if ((at & 7) != 0 || !get(at, b)) return false;
        const auto take = [&](size_t from, auto& to) { std::memcpy(&to, b + from, sizeof to); };
        take(0, p.type), take(kParent, p.parent), take(kVisible, p.visible), take(kChildCount, p.count), take(kChildren, p.children);
        take(kPlace, p.x), take(kPlace + 4, p.y), take(kSize, p.w), take(kSize + 4, p.h);
        return p.type > base_ && p.type < base_ + kKindsBelow && p.visible <= 1;
    }
    bool top(uint64_t at) { return read(at, part_) && part_.parent == 0 && part_.w >= 1000 && part_.h >= 1000; }

    void climb(uint64_t at, double now) {
        for (int n = 0; n < 48; ++n) {
            Part p;
            if (!read(at, p)) return;
            if (p.parent == 0) {
                tops_[at] = now;
                if (tops_.size() > 200) std::erase_if(tops_, [&](const auto& t) { return !top(t.first); });
                return;
            }
            at = p.parent;
        }
    }

    // The words in a tree that are on the screen, in the bottom right corner and elsewhere.
    void count(uint64_t at, const Part& p, const Part& screen, int depth, Found& f) const {
        if (p.visible == 0 || depth > 24 || f.elsewhere != 0 || ++f.parts > 3000) return;
        if (p.type == base_ + kWords[0] || p.type == base_ + kWords[1]) {
            if (!(p.w >= 1 && p.h >= 1 && p.w < 1e6f && p.h < 1e6f)) return;
            ++(p.x > screen.w * 0.5f && p.y > screen.h * 0.85f ? f.corner : f.elsewhere);
            return;
        }
        if (p.count == 0 || p.count > 512 || p.children < 0x10000) return;
        for (uint32_t i = 0; i < p.count; ++i) {
            uint64_t child = 0;
            Part c;
            if (!get(p.children + i * 8ull, child)) return;
            if (child == 0) continue;
            // Not every kind of part has a list there. A real child knows its parent.
            if (!read(child, c) || c.parent != at) return;
            count(child, c, screen, depth + 1, f);
        }
    }

    bool words_here(const Part& p, float x, float y) const {
        return (p.type == base_ + kWords[0] || p.type == base_ + kWords[1]) && p.x > x - 8 && p.x < x + 8 && p.y > y - 8 && p.y < y + 8;
    }
    void search(uint64_t at, const Part& p, float x, float y, int depth, int& parts, uint64_t& found) const {
        if (p.visible == 0 || depth > 24 || found != 0 || ++parts > 3000) return;
        if (words_here(p, x, y)) {
            uint32_t id = 0;
            if (get(at + kWordId, id) && id != 0) found = at;
            return;
        }
        if (p.count == 0 || p.count > 512 || p.children < 0x10000) return;
        for (uint32_t i = 0; i < p.count && found == 0; ++i) {
            uint64_t child = 0;
            Part c;
            if (!get(p.children + i * 8ull, child)) return;
            if (child == 0) continue;
            if (!read(child, c) || c.parent != at) return;
            search(child, c, x, y, depth + 1, parts, found);
        }
    }

    size_t away() const {
        return static_cast<size_t>(std::count_if(std::begin(held), std::end(held), [](const Held& h) { return h.part.load() != 0; }));
    }
    void look() {
        std::erase_if(tops_, [&](const auto& t) { return !top(t.first); });
        about_ = " " + std::to_string(tops_.size()) + " trees";
        for (const auto& [at, changed] : tops_) {
            if (!top(at) || part_.visible != 1) continue;
            Found f;
            count(at, part_, part_, 0, f);
            char b[60];
            std::snprintf(b, sizeof b, ", %d+%d of %d", f.corner, f.elsewhere, f.parts);
            about_ += b;
            if (f.corner == 0 || f.elsewhere != 0) continue;
            for (Held& h : held) {
                if (h.part.load() != 0) continue;
                h.wanted.store(1);
                h.part.store(at);
                set(at, false);
                log("the game's hints are away: " + std::to_string(f.corner) + " in the corner, " + std::to_string(f.parts) + " parts");
                break;
            }
        }
    }
    void set(uint64_t at, bool on) const {
        void* const l = reinterpret_cast<void*>(base_ + plate_center::kUiLock);
        lock_(l);
        original(at, on ? 1 : 0);
        unlock_(l);
    }

    uint64_t base_ = 0;
    void (*lock_)(void*) = nullptr;
    void (*unlock_)(void*) = nullptr;
    vise_handle_t hook_{};
    bool hooked_ = false, hiding_ = false, quiet_ = false;
    std::vector<uint64_t> asks_;
    std::set<uint64_t> before_; // trees that were on the screen before
    uint32_t tail_ = 0;
    int told_ = -1;
    double began_ = 0, looked_ = -10;
    Part part_;
    std::string about_;
    std::map<uint64_t, double> climbed_, tops_;
};

} // namespace game_hints
