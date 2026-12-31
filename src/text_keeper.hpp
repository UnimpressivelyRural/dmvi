// Gives your car its plate text back.
//
// The game writes a car down when it is stored: parked, at the mechanic, in a save. If the
// plate isn't loaded at that moment, it writes "BOB  RU" instead of the text, and that is what
// the car has from then on. (What happens there is known from c4k3ss's GTA VI Plate Fix. None
// of its code is here, and none of the game's code is changed.)
//
// So DMVI remembers what you put on which car, by its model and plate. When a plate that says
// "BOB  RU" is drawn, it looks at the cars around you, and one it knows gets its text back.
#pragma once
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>
#include "letter_strip.hpp"

namespace text_keeper {

inline constexpr const char* kPlaceholder = "BOB  RU";
inline std::atomic<bool> drawn{false}; // such a plate was drawn

// For each plate the game draws, on any thread.
inline void see(const uint8_t* codes) {
    static constexpr uint8_t k[7] = {11, 24, 11, 0xFF, 0xFF, 27, 30};
    for (int i = 0; i < 7; ++i)
        if (k[i] == 0xFF ? codes[i] < 36 : codes[i] != k[i]) return;
    if (codes[7] >= 36) drawn.store(true, std::memory_order_relaxed);
}

struct Id {
    uint64_t lo = 0, hi = 0;
    bool operator==(const Id&) const = default;
};
struct Game {
    virtual ~Game() = default;
    virtual std::vector<Id> cars() = 0; // around the player
    virtual uint64_t model(Id car) = 0;
    virtual uint32_t plate(Id car) = 0;
    virtual std::string text(Id car) = 0; // slow
    virtual bool write(Id car, const std::string& text) = 0;
    virtual void put(Id car, uint32_t old, uint32_t plate) = 0;
    // Front, back or both: whether the car has been fitted like that, and doing it.
    virtual bool sided(Id, uint32_t, int) { return true; }
    virtual void turn(Id, uint32_t, const std::string&, int) {}
    // The plate's holder: whether it is there as wanted, and putting it on or taking it off.
    virtual bool held(Id, int) { return true; }
    virtual void hold(Id, int) {}
};

class Keeper {
public:
    static constexpr size_t kMost = 64;

    bool empty() const { return cars_.empty(); }
    // True when something changed.
    bool remember(uint64_t model, uint32_t plate, const std::string& text) {
        if (model == 0 || plate == 0) return false;
        const Car* const old = find(model, plate);
        const bool none = text.empty() || text == kPlaceholder;
        const uint32_t shop = old != nullptr ? old->shop : 0;
        const std::string shop_text = old != nullptr ? old->shop_text : "";
        const int side = old != nullptr ? old->side : -1, holder = old != nullptr ? old->holder : -1;
        const uint32_t mount = old != nullptr ? old->mount : 0;
        if (old != nullptr ? old->text == text : none) return false;
        std::erase_if(cars_, [&](const Car& c) { return c.model == model && c.plate == plate; });
        if (!none) cars_.push_back({model, plate, text, shop, shop_text, side, holder, mount});
        if (cars_.size() > kMost) cars_.erase(cars_.begin());
        looked_.clear();
        met_.clear();
        held_.clear();
        return true;
    }
    // What the shop has written down for a car that wears a plate it doesn't sell. A save
    // can bring the car back like that: with the text from when that plate was bought.
    bool under(uint64_t model, uint32_t plate, uint32_t shop, std::string shop_text) {
        if (const Car* const c = find(model, shop)) shop_text = c->text;
        for (Car& c : cars_) {
            if (c.model != model || c.plate != plate || plate == shop || (c.shop == shop && c.shop_text == shop_text)) continue;
            c.shop = shop;
            c.shop_text = shop_text;
            return true;
        }
        return false;
    }
    // Where the plate goes: 0 both, 1 front, 2 back, -1 as the game has it.
    bool side(uint64_t model, uint32_t plate, int side) {
        for (Car& c : cars_) {
            if (c.model != model || c.plate != plate || c.side == side) continue;
            c.side = side;
            turned_.clear();
            return true;
        }
        return false;
    }
    int side_of(uint64_t model, uint32_t plate) const {
        const Car* const c = find(model, plate);
        return c != nullptr ? c->side : -1;
    }
    // The plate's holder: 0 off, 1 on, -1 as the car has it.
    // has: the one in the slot now, to put back the same one later.
    bool holder(uint64_t model, uint32_t plate, int on, uint32_t has = 0) {
        for (Car& c : cars_) {
            if (c.model != model || c.plate != plate || (c.holder == on && (has == 0 || has == c.mount))) continue;
            c.holder = on;
            if (has != 0) c.mount = has;
            held_.clear();
            return true;
        }
        return false;
    }
    uint32_t had_holder(uint64_t model, uint32_t plate) const {
        const Car* const c = find(model, plate);
        return c != nullptr ? c->mount : 0;
    }
    int holder_of(uint64_t model, uint32_t plate) const {
        const Car* const c = find(model, plate);
        return c != nullptr ? c->holder : -1;
    }
    bool any_side() const {
        return std::any_of(cars_.begin(), cars_.end(), [](const Car& c) { return c.side >= 0; });
    }
    uint32_t shop_of(uint64_t model, uint32_t plate) const {
        const Car* const c = find(model, plate);
        return c != nullptr ? c->shop : 0;
    }
    // The shop has sold one for this model: what it had written down before doesn't count.
    bool sold(uint64_t model) {
        bool any = false;
        for (Car& c : cars_)
            if (c.model == model && c.shop != 0) c.shop = 0, any = true;
        return any;
    }
    // A car with this text got another plate since, from the shop itself.
    bool moved(uint64_t model, uint32_t plate, const std::string& text) {
        if (plate == 0 || find(model, plate) != nullptr) return false;
        const auto at = std::find_if(cars_.rbegin(), cars_.rend(), [&](const Car& c) { return c.model == model && c.text == text; });
        if (at == cars_.rend()) return false;
        at->plate = plate;
        return true;
    }
    std::string save() const {
        std::string all;
        char b[80];
        for (const Car& c : cars_) {
            std::snprintf(b, sizeof b, "%016llX %08X %08X ", static_cast<unsigned long long>(c.model), c.plate, c.shop);
            char m[16] = "";
            if (c.mount != 0) std::snprintf(m, sizeof m, ":%08X", c.mount);
            all += b + c.text + "|" + c.shop_text + (c.side < 0 && c.holder < 0 ? "" : "|" + (c.side < 0 ? "-" : std::to_string(c.side))) +
                   (c.holder < 0 ? "" : "|" + std::to_string(c.holder) + m) + "\r\n";
        }
        return all;
    }
    template <class Clean> void load(std::string_view all, Clean&& clean) {
        while (!all.empty()) {
            const auto e = all.find('\n');
            std::string s(all.substr(0, e));
            all.remove_prefix(e == all.npos ? all.size() : e + 1);
            unsigned long long model = 0;
            unsigned plate = 0;
            unsigned shop = 0;
            const bool now = std::sscanf(s.c_str(), "%16llX %8X %8X", &model, &plate, &shop) == 3 && s.size() > 36; // beta 9 had no third
            if (!now && (s.size() <= 26 || std::sscanf(s.c_str(), "%16llX %8X", &model, &plate) != 2)) continue;
            const auto bar = s.find('|');
            const auto more = bar == s.npos ? s.npos : s.find('|', bar + 1);
            const int side = more != s.npos && more + 1 < s.size() && s[more + 1] >= '0' && s[more + 1] <= '2' ? s[more + 1] - '0' : -1;
            const auto last = more == s.npos ? s.npos : s.find('|', more + 1); // beta 3 had none
            const int holder = last != s.npos && last + 1 < s.size() && (s[last + 1] == '0' || s[last + 1] == '1') ? s[last + 1] - '0' : -1;
            unsigned mount = 0;
            if (holder >= 0) (void)std::sscanf(s.c_str() + last + 2, ":%8X", &mount);
            const std::string shop_text = bar == s.npos ? "" : clean(s.substr(bar + 1, more == s.npos ? s.npos : more - bar - 1));
            s.resize(std::min(bar, s.size()));
            (void)remember(model, plate, clean(s.substr(now ? 35 : 26)));
            for (Car& c : cars_)
                if (now && c.model == model && c.plate == plate) c.shop = shop, c.shop_text = shop_text, c.side = side, c.holder = holder, c.mount = mount;
        }
    }

    // Now and then, on the game's script thread. Costs next to nothing until such a plate
    // is drawn. Then each car is looked at a few times only: reading a text is slow.
    template <class Log> void tick(double t, Game& game, Log&& log) {
        if (cars_.empty() || t < next_) return;
        next_ = t + 1;
        const bool lost = drawn.exchange(false, std::memory_order_relaxed); // the next drawing says so again
        const bool extra = std::any_of(cars_.begin(), cars_.end(), [](const Car& c) { return c.shop != 0; });
        const bool sided = any_side();
        const bool holders = std::any_of(cars_.begin(), cars_.end(), [](const Car& c) { return c.holder >= 0; });
        if (!lost && !extra && !sided && !holders) return;
        const std::vector<Id> all = game.cars();
        if (extra && put_back(t, game, all, log)) return;
        if (sided && sides(t, game, all, log)) return;
        if (holders && hold(t, game, all, log)) return;
        if (lost) texts(t, game, all, log);
    }

private:
    struct Car { uint64_t model; uint32_t plate; std::string text; uint32_t shop = 0; std::string shop_text; int side = -1, holder = -1; uint32_t mount = 0; };
    struct Looked { Id car; int times; double next; };
    struct Met { Id car; int reads = 0, puts = 0; double next = 0; };
    std::vector<Met> met_, turned_, held_;

    // The game can bring a car back with the plate its shop had written down, in place of the
    // one no shop sells. The text tells that it is this car.
    template <class Log> bool put_back(double t, Game& game, const std::vector<Id>& all, Log&& log) {
        for (const Id id : all) {
            const uint64_t model = game.model(id);
            if (std::none_of(cars_.begin(), cars_.end(), [&](const Car& c) { return c.model == model && c.shop != 0; })) continue;
            const uint32_t on = game.plate(id);
            // The newest one counts.
            const auto car = std::find_if(cars_.rbegin(), cars_.rend(), [&](const Car& c) { return c.model == model && c.shop == on && on != 0; });
            if (car == cars_.rend()) continue;
            auto met = std::find_if(met_.begin(), met_.end(), [&](const Met& m) { return m.car == id; });
            if (met == met_.end()) {
                if (met_.size() >= 64) met_.erase(met_.begin());
                met = met_.insert(met_.end(), Met{id});
                met->next = t + 1; // it may still be loading
            }
            if (t < met->next || met->reads >= 3 || met->puts >= 3) continue;
            met->next = t + 2;
            ++met->reads;
            const std::string is = game.text(id);
            if (is.empty()) return true;
            if (is != car->text && is != car->shop_text && is != kPlaceholder) {
                met->reads = 3;
                log("a car of a model you wrote a plate for has the shop's " + hex(on) + " and says " + is + ": left alone");
                return true;
            }
            ++met->puts;
            met->reads = 0;
            game.put(id, on, car->plate);
            (void)game.write(id, car->text);
            log("a car came back with the shop's " + hex(on) + " and " + is + ": " + hex(car->plate) + " goes on again");
            return true;
        }
        return false;
    }
    // The game puts a car it brings back together its own way, so the plate goes on once more.
    template <class Log> bool sides(double t, Game& game, const std::vector<Id>& all, Log&& log) {
        for (const Id id : all) {
            const uint64_t model = game.model(id);
            if (std::none_of(cars_.begin(), cars_.end(), [&](const Car& c) { return c.model == model && c.side >= 0; })) continue;
            const uint32_t on = game.plate(id);
            const Car* const car = find(model, on);
            if (car == nullptr || car->side < 0) continue;
            auto met = std::find_if(turned_.begin(), turned_.end(), [&](const Met& m) { return m.car == id; });
            if (met == turned_.end()) {
                if (turned_.size() >= 64) turned_.erase(turned_.begin());
                met = turned_.insert(turned_.end(), Met{id});
                met->next = t + 1;
            }
            if (t < met->next || met->reads >= 6 || met->puts >= 4 || game.sided(id, on, car->side)) continue;
            met->next = t + 2;
            ++met->reads;
            const std::string is = game.text(id);
            if (is != car->text) return true; // another one, or its text isn't back yet
            ++met->puts;
            met->reads = 0;
            log("a car came back with " + hex(on) + " and " + is + ": the plate goes " + (car->side == 0 ? "front and back" : car->side == 1 ? "on the front" : "on the back") + " again");
            game.turn(id, on, car->text, car->side);
            return true;
        }
        return false;
    }
    // The shop and the game put the holder back as they had written it down.
    template <class Log> bool hold(double t, Game& game, const std::vector<Id>& all, Log&& log) {
        for (const Id id : all) {
            const uint64_t model = game.model(id);
            if (std::none_of(cars_.begin(), cars_.end(), [&](const Car& c) { return c.model == model && c.holder >= 0; })) continue;
            const uint32_t on = game.plate(id);
            const Car* const car = find(model, on);
            if (car == nullptr || car->holder < 0) continue;
            auto met = std::find_if(held_.begin(), held_.end(), [&](const Met& m) { return m.car == id; });
            if (met == held_.end()) {
                if (held_.size() >= 64) held_.erase(held_.begin());
                met = held_.insert(held_.end(), Met{id});
                met->next = t + 1;
            }
            if (t < met->next || met->reads >= 6 || met->puts >= 4 || game.held(id, car->holder)) continue;
            met->next = t + 2;
            ++met->reads;
            if (game.text(id) != car->text) return true; // another one, or its text isn't back yet
            ++met->puts;
            met->reads = 0;
            log("a car with " + hex(on) + " and " + car->text + ": the plate mount goes " + (car->holder != 0 ? "on" : "off") + " again");
            game.hold(id, car->holder);
            return true;
        }
        return false;
    }
    template <class Log> void texts(double t, Game& game, const std::vector<Id>& all, Log&& log) {
        for (const Id car : all) {
            auto seen = std::find_if(looked_.begin(), looked_.end(), [&](const Looked& l) { return l.car == car; });
            if (seen == looked_.end()) {
                if (looked_.size() >= 64) looked_.erase(looked_.begin());
                seen = looked_.insert(looked_.end(), {car, 0, 0});
            }
            if (seen->times >= 12 || t < seen->next) continue;
            const uint64_t model = game.model(car);
            if (std::none_of(cars_.begin(), cars_.end(), [&](const Car& c) { return c.model == model; })) {
                seen->times = 99;
                continue;
            }
            seen->next = t + (++seen->times < 6 ? 1 : 10);
            const uint32_t plate = game.plate(car);
            const Car* const known = find(model, plate);
            if (known == nullptr) {
                if (seen->times == 3) log("a car of a model you wrote a plate for has another plate, " + hex(plate));
                continue;
            }
            const std::string is = game.text(car);
            if (is != kPlaceholder) {
                if (!is.empty()) seen->times += 3; // it's another car whose plate was drawn
                continue;
            }
            const std::string text = known->text;
            const bool did = game.write(car, text);
            log(std::string("a car came back as BOB RU, ") + (did ? "it says " : "the game doesn't take ") + text + (did ? " again" : " yet"));
            return; // one slow thing at a time
        }
    }

    std::vector<Car> cars_; // oldest first
    std::vector<Looked> looked_;
    double next_ = 0;

    const Car* find(uint64_t model, uint32_t plate) const {
        const auto at = std::find_if(cars_.begin(), cars_.end(), [&](const Car& c) { return c.model == model && c.plate == plate; });
        return at == cars_.end() ? nullptr : &*at;
    }
    static std::string hex(uint32_t v) {
        char b[12];
        std::snprintf(b, sizeof b, "%08X", v);
        return b;
    }
};

} // namespace text_keeper
