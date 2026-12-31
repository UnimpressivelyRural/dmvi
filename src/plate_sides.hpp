// Front, back or both: where the plate goes on the car.
//
// Every plate of the game brings the pieces for both ends. Which of them go on the car is
// chosen when the plate is put on: the one for the back always, the one for the front only if
// the car carries a certain mark. (A few cars carry another one that says: no front plate.) The plates of other states (United States Yellow and four
// more) bring that mark along, Leonida's don't. So when the game chooses for a car of yours,
// it is told of the mark or not, and the choice itself, such as which shape fits, stays the
// game's. Nothing in the game's lists is changed, and no other car either.
//
// The holder is a part of its own with pieces for both ends, chosen in the same way. So it is
// told the same as the plate that is on the car, or the front one would stay on without its
// plate. If the game doesn't fit it again after the plate, the plugin has to make it.
//
// Found by reading the game's own code (1.0.2.1), with VISE's notes (MIT) on parts and what
// they are made of. If the game doesn't look like that, there is no choice, as before.
#pragma once
#include "part_book.hpp"
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

namespace plate_sides {

using plate_center::get;
using Log = std::function<void(const std::string&)>;
enum Side : int { kAsItIs = -1, kBoth = 0, kFront = 1, kBack = 2 }; // the game's own numbers

// Puts a part on a car, chooses one piece of it, and two to find a car's list of parts.
constexpr uint32_t kFit = 0x3812EC0, kChoose = 0x32EB620, kVehicle = 0xD35050, kParts = 0x4E68150;
constexpr uint8_t kFitIs[27] = {0x55, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x53, 0x48, 0x81, 0xEC, 0x28, 0x02, 0x00, 0x00, 0x48, 0x8D, 0xAC, 0x24, 0x80, 0x00, 0x00, 0x00};
constexpr uint8_t kChooseIs[28] = {0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x89, 0xCF, 0x48, 0x8B, 0x49, 0x20, 0x4C, 0x89, 0xC3, 0x48, 0x89, 0xD6, 0xE8, 0x77, 0x5E, 0xC1, 0x01, 0x8B, 0x50, 0x1C};
constexpr uint8_t kVehicleIs[45] = {0x56, 0x48, 0x83, 0xEC, 0x20, 0xE8, 0x76, 0x22, 0x70, 0xFF, 0x48, 0x85, 0xC0, 0x74, 0x1E, 0x48, 0x89, 0xC6, 0x48, 0x8B, 0x00, 0xBA, 0xA9, 0xAA, 0x20, 0xF8, 0x48, 0x89, 0xF1, 0xFF, 0x50, 0x08, 0x84, 0xC0, 0x74, 0x09, 0x48, 0x89, 0xF0, 0x48, 0x83, 0xC4, 0x20, 0x5E, 0xC3};
constexpr uint8_t kPartsIs[75] = {0x89, 0xC8, 0x25, 0x00, 0x00, 0x3E, 0x00, 0x3D, 0x00, 0x00, 0x04, 0x00, 0x75, 0x3A, 0x81, 0xE1, 0xFF, 0xFF, 0x01, 0x00, 0x0F, 0xAF, 0x0D, 0x79, 0x5E, 0xD5, 0x05, 0x48, 0x8B, 0x05, 0x7E, 0x5E, 0xD5, 0x05, 0x83, 0xC1, 0x1E, 0x0F, 0xB7, 0x04, 0x48, 0x48, 0x3D, 0xFF, 0xFF, 0x00, 0x00, 0x74, 0x17, 0x48, 0x8B, 0x0D, 0x78, 0x5E, 0xD5, 0x05, 0x48, 0x0F, 0xAF, 0x81, 0xE8, 0x01, 0x00, 0x00, 0x48, 0x03, 0x81, 0xE0, 0x01, 0x00, 0x00, 0xC3, 0x31, 0xC0, 0xC3};
constexpr uint32_t kTag = 0x0B;                      // the kind of trait that gives a car a mark
constexpr uint32_t kMarked[] = {0xFB4FAD78, 0x53053264, 0xC50BCB75, 0xF37E8423, 0x1116D187}; // plates that go on both ends
constexpr uint32_t kPlateSlot = 0xA239AC32, kHolderSlot = 0xE6190438;
constexpr uint32_t kNoFront = 0x8B99F1D5;            // the one plate without a front piece

// Where the game puts this plate by itself.
inline int by_itself(uint32_t plate) { return std::find(std::begin(kMarked), std::end(kMarked), plate) != std::end(kMarked) ? kBoth : kBack; }

using U = uint64_t;
using Fit = U(U, U, U, U, U, U, U, U, U, U, U);
using Choose = void(U, uint32_t*, U);
inline Fit* fit = nullptr;
inline Choose* choose = nullptr;
inline vise_handle_t hooks[2]{};
inline U base = 0;
inline U (*vehicle_of)(const vise::NativeHandle*) = nullptr;
inline U (*parts_of)(uint32_t) = nullptr;

// ---- what the game's threads read ----
struct Mine {
    std::atomic<U> car{0}; // its list of parts
    std::atomic<uint32_t> plate{0};
    std::atomic<int> side{kAsItIs};
    std::atomic<int> done{0}; // the game has put it on like that since
    std::atomic<bool> worn{false};   // the last plate that was put on this car
    std::atomic<bool> holder{false}; // the holder was put on since, so it goes with it
    std::atomic<int> tries{0};       // how often the plugin had it put on again
    vise::NativeHandle whose{}; // only for the plugin's side
};
inline Mine mine[48];
inline std::atomic<uint32_t> marks[8];
inline std::atomic<uint32_t> mark_count{0};
inline std::atomic<uint32_t> elsewhere{0}, others{0}; // for the log: put on a car being built, on another car
inline std::atomic<U> other{0};
struct Choice { std::atomic<uint32_t> plate{0}, plain{0}, marked{0}, piece{0}; std::atomic<int> side{0}; };
inline Choice choices[32];
inline std::atomic<uint32_t> choice_head{0};
inline thread_local Mine* now_on = nullptr;
inline thread_local uint32_t now_part = 0; // the plate or the holder
inline thread_local bool front_on = false;
inline uint32_t slot_of(U item) {
    U what = 0;
    uint32_t slot = 0;
    return get(item + 0x10, what) && what != 0 && get(what + 0x0C, slot) ? slot : 0;
}

inline U on_fit(U car, U b, U item, U d, U e, U f, U g, U h, U i, U j, U k) {
    Mine* const was = now_on;
    const uint32_t part_was = now_part;
    const bool front_was = front_on;
    now_on = nullptr, now_part = 0, front_on = false;
    bool known = false, holder = false;
    if (item != 0) {
        const uint32_t id = *reinterpret_cast<const uint32_t*>(item + 0x20);
        for (Mine& m : mine) {
            const bool here = car != 0 && m.car.load(std::memory_order_acquire) == car;
            known = known || here;
            if (m.plate.load(std::memory_order_relaxed) != id) continue;
            if (here) now_on = &m;
            else if (car == 0) elsewhere.fetch_add(1, std::memory_order_relaxed);
            else if (m.car.load(std::memory_order_relaxed) != 0) others.fetch_add(1, std::memory_order_relaxed), other.store(car, std::memory_order_relaxed);
        }
        const uint32_t slot = !known ? 0 : now_on != nullptr ? kPlateSlot : slot_of(item);
        if (slot == kPlateSlot) {
            for (Mine& m : mine) {
                if (m.car.load(std::memory_order_acquire) != car) continue;
                const bool on = &m == now_on;
                if (m.worn.exchange(on) != on) m.holder.store(false), m.tries.store(0);
            }
        } else if (slot == kHolderSlot) {
            for (Mine& m : mine)
                if (m.car.load(std::memory_order_acquire) == car && m.worn.load()) now_on = &m, holder = true;
        }
        if (now_on != nullptr) now_part = id;
    }
    const U r = fit(car, b, item, d, e, f, g, h, i, j, k);
    if (now_on != nullptr) {
        if (holder) now_on->holder.store(true);
        else now_on->done.fetch_add(1);
    }
    now_on = was, now_part = part_was, front_on = front_was;
    return r;
}
struct Tags {
    uint32_t room = 0, count = 0;
    const uint32_t* at = nullptr;
};
static_assert(sizeof(Tags) == 16);
inline void on_choose(U trait, uint32_t* out, U tags) {
    if (now_on == nullptr || tags == 0) return choose(trait, out, tags);
    const int side = now_on->side.load(std::memory_order_relaxed);
    const uint32_t n = mark_count.load(std::memory_order_acquire);
    if (side < 0 || n == 0) return choose(trait, out, tags);
    const auto& is = *reinterpret_cast<const Tags*>(tags);
    uint32_t list[72], count = 0;
    for (uint32_t i = 0; i < is.count && i < 64; ++i) {
        bool mark = false;
        for (uint32_t k = 0; k < n; ++k) mark = mark || marks[k].load(std::memory_order_relaxed) == is.at[i];
        if (!mark) list[count++] = is.at[i];
    }
    uint32_t marked = 0, plain = 0;
    Tags told{72, count, list};
    choose(trait, &plain, reinterpret_cast<U>(&told));
    // The plates that go on both ends bring all of the marks, and the game asks for them as a pair.
    for (uint32_t k = 0; k < n; ++k) list[count + k] = marks[k].load(std::memory_order_relaxed);
    told.count = count + n;
    if (plain == 0) choose(trait, &marked, reinterpret_cast<U>(&told));
    told.count = count + 1;
    for (uint32_t k = 0; k < n && marked == 0 && plain == 0; ++k) {
        list[count] = marks[k].load(std::memory_order_relaxed);
        choose(trait, &marked, reinterpret_cast<U>(&told));
    }
    const auto tell = [&](uint32_t piece) {
        Choice& c = choices[choice_head.fetch_add(1) % std::size(choices)];
        c.plate = now_part, c.side = side, c.plain = plain, c.marked = marked, c.piece = piece;
    };
    if (marked != 0 && plain == 0) { // this is about the front one
        front_on = side != kBack;
        *out = front_on ? marked : 0;
        return tell(*out);
    }
    // The back one stays if there is none for the front.
    choose(trait, out, tags);
    if (side == kFront && front_on) *out = 0;
    tell(*out);
}

// ---- the plugin's side ----
inline bool hooked = false;
inline bool works() { return hooked && mark_count.load() != 0; }
inline void attach(const vise::Host& host, U image, const Log& log) {
    base = image;
    const auto is = [](uint32_t rva, const uint8_t* b, size_t n) { return base != 0 && plate_center::same_code(base + rva, b, n); };
    if (is(kFit, kFitIs, sizeof kFitIs) && is(kChoose, kChooseIs, sizeof kChooseIs) && is(kVehicle, kVehicleIs, sizeof kVehicleIs) && is(kParts, kPartsIs, sizeof kPartsIs)) {
        vehicle_of = reinterpret_cast<decltype(vehicle_of)>(base + kVehicle);
        parts_of = reinterpret_cast<decltype(parts_of)>(base + kParts);
        hooked = host.register_hook<Choose>(kChoose, &on_choose, &choose, &hooks[0], {kChooseIs, 16}) == VISE_OK && choose != nullptr &&
                 host.register_hook<Fit>(kFit, &on_fit, &fit, &hooks[1], {kFitIs, 16}) == VISE_OK && fit != nullptr;
    }
    log(hooked ? "front and back plates can be chosen" : "front and back plates can't be chosen: this game is not as expected");
}
inline void remove(const vise::Host& host) {
    for (auto& h : {&hooks[1], &hooks[0]}) {
        if (vise_handle_valid(*h)) (void)host.unregister_hook(*h);
        *h = {};
    }
    hooked = false;
}

// A car's list of parts. Only on the game's script thread. 0: it isn't there.
inline U car_of(vise::NativeHandle car) {
    uint32_t id = 0;
    if (!hooked || !car.valid()) return 0;
    const U v = vehicle_of(&car);
    return v != 0 && get(v + 0x9C, id) ? parts_of(id) : 0;
}
inline Mine* entry(U at, uint32_t plate) {
    for (Mine& m : mine)
        if (at != 0 && m.car.load() == at && m.plate.load() == plate) return &m;
    return nullptr;
}
// From now on this plate goes on this car like that. kAsItIs: as the game has it.
// follow: no choice, but its holder has to go on again after it. The game doesn't do that: it
// keeps the one that was put on for the plate before, front piece or not.
inline bool set(vise::NativeHandle car, uint32_t plate, int side, bool follow = false) {
    static uint32_t next = 0;
    const U at = car_of(car);
    if (at == 0 || plate == 0) return false;
    Mine* m = entry(at, plate);
    if (side < 0 && !follow) {
        if (m != nullptr && m->side.load() >= 0) m->car.store(0);
        return true;
    }
    if (m != nullptr && (m->side.load() == side || follow)) return true;
    if (m == nullptr)
        for (Mine& o : mine)
            if (m == nullptr && o.car.load() == 0) m = &o;
    if (m == nullptr) m = &mine[next++ % std::size(mine)];
    m->car.store(0, std::memory_order_release);
    m->plate.store(plate);
    m->side.store(side);
    m->done.store(0);
    m->worn.store(false);
    m->holder.store(false);
    m->tries.store(0);
    m->whose = car;
    m->car.store(at, std::memory_order_release);
    return true;
}
// on: it is on the car already.
inline void follow(vise::NativeHandle car, uint32_t plate, bool on = false) {
    if (!works() || entry(car_of(car), plate) != nullptr || !set(car, plate, -1, true) || !on) return;
    if (Mine* const m = entry(car_of(car), plate)) m->done.store(1), m->worn.store(true);
}
// Whether it is on like that. Without a choice of yours, it is as the game has it.
inline bool is(vise::NativeHandle car, uint32_t plate, int side) {
    const U at = car_of(car);
    if (at == 0) return false;
    const Mine* m = entry(at, plate);
    return m != nullptr && m->side.load() >= 0 ? m->side.load() == side && m->done.load() > 0 : side == by_itself(plate);
}
// A car whose plate was put on your way, but not yet its holder. False: none.
inline bool holder_due(vise::NativeHandle& car) {
    for (Mine& m : mine) {
        const U at = m.car.load();
        if (at == 0 || !m.worn.load() || m.holder.load() || m.done.load() == 0 || m.tries.load() >= 3 || car_of(m.whose) != at) continue;
        m.tries.fetch_add(1);
        car = m.whose;
        return true;
    }
    return false;
}
// There is nothing to put on again, or it can't be: until another plate goes on.
inline void no_holder(vise::NativeHandle car) {
    const U at = car_of(car);
    for (Mine& m : mine)
        if (at != 0 && m.car.load() == at && m.worn.load()) m.tries.store(3);
}
inline bool holder_done(vise::NativeHandle car) {
    const U at = car_of(car);
    for (const Mine& m : mine)
        if (at != 0 && m.car.load() == at && m.worn.load()) return m.holder.load();
    return true; // nothing was chosen for this one
}
// For the log, when it didn't work.
inline std::string seen(vise::NativeHandle car) {
    char b[120];
    std::snprintf(b, sizeof b, "car %llX, last other %llX, %u on others, %u on cars being built", static_cast<unsigned long long>(car_of(car)),
                  static_cast<unsigned long long>(other.load()), others.load(), elsewhere.load());
    return b;
}
// Now and then: another car may get the place of one that is gone.
inline void forget() {
    for (Mine& m : mine)
        if (m.car.load() != 0 && car_of(m.whose) != m.car.load()) m.car.store(0);
}

// Every tick until it is known: the mark, from the plates that bring it along.
inline void tick(const Log& log) {
    static uint32_t told = 0, lines = 0;
    const uint32_t to = choice_head.load();
    if (to - told > std::size(choices)) told = to - static_cast<uint32_t>(std::size(choices));
    for (; told != to; ++told) {
        const Choice& c = choices[told % std::size(choices)];
        char b[120];
        std::snprintf(b, sizeof b, "%08X, side %d: %08X without the marks, %08X with them, so %08X", c.plate.load(), c.side.load(), c.plain.load(), c.marked.load(), c.piece.load());
        if (++lines <= 100) log(b);
    }
    static uint32_t next = 0, waits = 0;
    static bool looked = false;
    static std::vector<std::pair<uint32_t, int>> found; // and how many plates bring it
    static uint32_t from = 0;
    if (!hooked || looked) return;
    U list = 0, items = 0, places = 0;
    uint32_t count = 0;
    if (!get(base + part_book::kList, list) || list == 0 || !get(base + part_book::kBase, items) || items == 0 ||
        !get(list + part_book::kCount, count) || !get(list + part_book::kPlaces, places) || count == 0 || count > 1u << 20) return;
    if (++waits < 120) return; // the game may still be filling it
    uint32_t place[64];
    for (int n = 0; n < 4 && next < count; ++n) {
        const uint32_t k = std::min<uint32_t>(64, count - next);
        for (uint32_t i = 0; i < k; ++i)
            if (!get(places + U(next + i) * 4, place[i])) place[i] = 0;
        next += k;
        for (uint32_t i = 0; i < k; ++i) {
            uint32_t id = 0, total = 0;
            const U at = items + place[i];
            if (place[i] == 0 || !get(at + part_book::kId, id)) continue;
            if (std::find(std::begin(kMarked), std::end(kMarked), id) == std::end(kMarked)) continue;
            uint8_t s[2]{}; // how many pieces come before the traits
            U all = 0, kinds = 0;
            if (!get(at + 0x2C, total) || !get(at + 0x70, s) || !get(at + 0x30, all) || !get(at + 0x50, kinds) || total <= s[0] || total - s[0] > 64) continue;
            ++from;
            for (uint32_t t = 0; t < total - s[0]; ++t) {
                uint32_t kind = 0, tag = 0;
                U trait = 0, what = 0; // the trait, and what it says
                if (!get(kinds + (s[1] + t) * 4ull, kind) || kind != kTag || !get(all + (s[0] + t) * 8ull, trait) || !get(trait + 0x10, what) || !get(what + 0x10, tag) || tag == 0) continue;
                const auto known = std::find_if(found.begin(), found.end(), [&](const auto& f) { return f.first == tag; });
                if (known == found.end()) found.emplace_back(tag, 1);
                else ++known->second;
            }
        }
    }
    if (next < count) return;
    looked = true;
    std::stable_sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.second > b.second; }); // the usual one first
    std::string s;
    for (uint32_t i = 0; i < found.size() && i < std::size(marks); ++i) {
        char b[24];
        std::snprintf(b, sizeof b, " %08X x%d", found[i].first, found[i].second);
        s += b;
        marks[i].store(found[i].first);
    }
    mark_count.store(static_cast<uint32_t>(std::min(found.size(), std::size(marks))), std::memory_order_release);
    log("the mark for a front plate:" + (s.empty() ? " not found" : s) + ", from " + std::to_string(from) + " plates");
}

} // namespace plate_sides
