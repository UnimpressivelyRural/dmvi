// Every license plate style of the game: which there are, their names and groups, and
// what each looks like.
//
// The shop's parts are looked up by number: the known part numbers (style_names.inc) are
// each asked for their slot, as the shop does, and those in the plate style slot are the
// styles. Which pictures a style uses is only known once a plate wears it, so the first
// time each is put on the car for a moment, behind the full screen, and what the game
// draws is written down in dmvi-styles.txt. After that nothing needs to be tried on.
#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>
#include "plate_look.hpp"

namespace plate_styles {

constexpr uint32_t kSlot = 0xA239AC32;

inline const char kNames[] =
#include "style_names.inc"
    ;

struct Keys {
    uint64_t back = 0, letters = 0, relief = 0;
    uint32_t word = 0;
    bool known() const { return back != 0; }
    bool same(const Keys& o) const { return back == o.back && letters == o.letters && word == o.word; }
};
struct Style {
    uint32_t item = 0, category = 0;
    std::string name, group;
    Keys keys;
    int cell = -1;       // its place on the picture of small plates, -1: not drawn yet
    bool failed = false; // couldn't be tried on, or its picture couldn't be read
    bool listed = false; // the shop itself offers it
};

// ---- names and groups ----

// The plates the shop sells under "Standard" (from a logged visit), in its order.
constexpr uint32_t kStandard[] = {0xF6F10845, 0x65BFE5E1, 0x6FC679EE, 0x2D08D0F8, 0x403F7765, 0x7A19EB1D,
                                  0x362A596F, 0x484CFDB4, 0x51E510E0, 0xB5873D43, 0x618C954F, 0x9349F8C9};

inline const char* group_by_name(std::string_view n) {
    const auto has = [&](std::initializer_list<const char*> words) {
        return std::any_of(words.begin(), words.end(), [&](const char* w) { return n.find(w) != n.npos; });
    };
    if (has({"Leonida Classic", "Gloriana ", "Leonida Oranges", "Leonida Bass", "Leonida Flamingo"})) return "STANDARD";
    if (has({"College", "UVC", "University", "Institute"})) return "SCHOOL";
    if (has({"Jackals", "Copperheads", "Narcos", "Flamingos", "Race"})) return "SPORT";
    if (has({"Protect", "Pollinated", "Endangered", "Marine", "Swamps", "Gators", "Oceanarium"})) return "WILDLIFE";
    return "";
}

// Groups follow the game's own category numbers where those tell the plates apart: each
// takes the name most of its plates have by their own names.
inline void name_groups(std::vector<Style>& all) {
    std::map<uint32_t, std::map<std::string, int>> votes;
    for (const Style& s : all) ++votes[s.category][group_by_name(s.name)];
    std::map<uint32_t, std::string> names;
    std::map<std::string, int> used;
    for (auto& [category, by] : votes) {
        std::string best;
        int most = 0;
        for (const auto& [name, n] : by)
            if (!name.empty() && n > most) best = name, most = n;
        names[category] = best;
        if (!best.empty()) ++used[best];
    }
    const bool apart = votes.size() > 1 && used.size() > 1;
    int extra = 0;
    for (auto& [category, name] : names)
        if (name.empty()) name = ++extra == 1 ? "SPECIAL" : "SPECIAL " + std::to_string(extra);
    for (Style& s : all) {
        s.group = apart ? names[s.category] : group_by_name(s.name);
        if (s.group.empty()) s.group = "SPECIAL";
    }
}
inline int group_order(const std::string& g) {
    const char* order[] = {"STANDARD", "SCHOOL", "SPORT", "WILDLIFE"};
    for (int i = 0; i < 4; ++i)
        if (g == order[i]) return i;
    return 4;
}

// Most plates are there twice: one the shop sells, one that traffic wears. The known shop
// plates tell which is which: by category if that differs, else by the order they are in.
inline void drop_twins(std::vector<Style>& all) {
    const auto sold = [](const Style& s) { return s.listed || std::find(std::begin(kStandard), std::end(kStandard), s.item) != std::end(kStandard); };
    std::vector<uint32_t> traffic, shop;
    std::map<std::string, std::vector<size_t>> by_name;
    for (size_t i = 0; i < all.size(); ++i) by_name[all[i].name].push_back(i);
    for (const auto& [name, at] : by_name) {
        if (at.size() < 2 || std::none_of(at.begin(), at.end(), [&](size_t i) { return sold(all[i]); })) continue;
        for (size_t i : at) (sold(all[i]) ? shop : traffic).push_back(all[i].category);
    }
    const auto in = [](const std::vector<uint32_t>& v, uint32_t c) { return std::find(v.begin(), v.end(), c) != v.end(); };
    const bool apart = std::any_of(traffic.begin(), traffic.end(), [&](uint32_t c) { return !in(shop, c); });
    std::vector<bool> drop(all.size());
    for (const auto& [name, at] : by_name) {
        if (at.size() < 2) continue;
        // The shop has two different plates of the same name now and then: both stay.
        const auto score = [&](size_t i) { return (sold(all[i]) ? 2 : 0) + (in(traffic, all[i].category) && !in(shop, all[i].category) ? 0 : 1); };
        int best = 0;
        for (size_t i : at) best = std::max(best, score(i));
        bool one = false;
        for (size_t i : at) {
            drop[i] = best >= 2 ? !sold(all[i]) : score(i) != best || (one && !apart);
            one = one || !drop[i];
        }
    }
    std::vector<Style> kept;
    for (size_t i = 0; i < all.size(); ++i)
        if (!drop[i]) kept.push_back(std::move(all[i]));
    all = std::move(kept);
}
// Two plates with the same name and the same picture are one to look at: the second goes.
// Gives where each one is afterwards. Those taken out are kept in `out`, to be written
// down with the rest, so they aren't tried on again.
inline std::vector<int> merge_same(std::vector<Style>& all, std::vector<Style>& out) {
    std::vector<int> to(all.size());
    std::vector<Style> kept;
    for (size_t i = 0; i < all.size(); ++i) {
        const auto same = std::find_if(kept.begin(), kept.end(), [&](const Style& s) {
            return s.keys.known() && s.keys.back == all[i].keys.back && s.name == all[i].name; });
        to[i] = static_cast<int>(same - kept.begin());
        if (same == kept.end()) kept.push_back(all[i]);
        else out.push_back(all[i]);
    }
    all = std::move(kept);
    return to;
}
inline void sort(std::vector<Style>& all) {
    const auto place = [](const Style& s) { return std::find(std::begin(kStandard), std::end(kStandard), s.item) - std::begin(kStandard); };
    std::stable_sort(all.begin(), all.end(), [&](const Style& a, const Style& b) {
        const int ga = group_order(a.group), gb = group_order(b.group);
        if (ga != gb) return ga < gb;
        if (a.group != b.group) return a.group < b.group;
        if (place(a) != place(b)) return place(a) < place(b);
        return a.name < b.name;
    });
}

// ---- finding them ----

class Finder {
public:
    // Asks the game about some more parts. True when all are done.
    template <class SlotOf, class CategoryOf> bool step(int count, SlotOf&& slot_of, CategoryOf&& category_of) {
        for (; count > 0 && at_ + 9 < sizeof kNames; --count) {
            char hash[9]{};
            std::memcpy(hash, kNames + at_, 8);
            const char* name = kNames + at_ + 8;
            const char* end = std::strchr(name, '\n');
            const auto item = static_cast<uint32_t>(std::strtoul(hash, nullptr, 16));
            if (slot_of(item) == kSlot) {
                Style s;
                s.item = item;
                s.category = category_of(item);
                s.name.assign(name, end);
                found.push_back(std::move(s));
            }
            at_ = static_cast<size_t>(end + 1 - kNames);
        }
        return at_ + 9 >= sizeof kNames;
    }
    std::vector<Style> found;

private:
    size_t at_ = 0;
};

// ---- the file of what each style uses ----

inline std::string to_text(const std::vector<Style>& all) {
    std::string out = "DMVI plate styles for GTA VI 1.0.2.1: item, background, letters, relief, colour\r\n";
    for (const Style& s : all) {
        if (!s.keys.known()) continue;
        char b[120];
        std::snprintf(b, sizeof b, "%08X %016llX %016llX %016llX %08X ", s.item, static_cast<unsigned long long>(s.keys.back),
                      static_cast<unsigned long long>(s.keys.letters), static_cast<unsigned long long>(s.keys.relief), s.keys.word);
        out += b + s.name + "\r\n";
    }
    return out;
}
inline void from_text(std::string_view text, std::vector<Style>& all) {
    for (size_t a = 0; a < text.size();) {
        const size_t e = std::min(text.find('\n', a), text.size());
        const std::string l(text.substr(a, e - a));
        a = e + 1;
        unsigned item, word;
        unsigned long long back, letters, relief;
        if (std::sscanf(l.c_str(), "%8x %16llx %16llx %16llx %8x", &item, &back, &letters, &relief, &word) != 5 || back == 0) continue;
        for (Style& s : all)
            if (s.item == item) s.keys = {back, letters, relief, word};
    }
}

// ---- the small plates ----

constexpr int kThumbW = 256, kThumbH = 128, kSheetCols = 8, kSheetRows = 8, kSheets = 2, kPerSheet = kSheetCols * kSheetRows;

inline void draw_thumb(const plate_look::Picture& p, plate_look::Picture& sheet, int cell) {
    const int x0 = cell % kSheetCols * kThumbW, y0 = cell / kSheetCols * kThumbH;
    for (int y = 0; y < kThumbH; ++y)
        for (int x = 0; x < kThumbW; ++x) {
            const int ax = x * p.width / kThumbW, bx = std::max(ax + 1, (x + 1) * p.width / kThumbW);
            const int ay = y * p.height / kThumbH, by = std::max(ay + 1, (y + 1) * p.height / kThumbH);
            uint32_t sum[4]{}, n = 0;
            for (int v = ay; v < by; ++v)
                for (int u = ax; u < bx; ++u, ++n)
                    for (int k = 0; k < 4; ++k) sum[k] += p.rgba[(size_t(v) * p.width + u) * 4 + k];
            for (int k = 0; k < 4; ++k) sheet.rgba[(size_t(y0 + y) * sheet.width + x0 + x) * 4 + k] = static_cast<uint8_t>(sum[k] / n);
        }
}

struct ThumbJob {
    std::string starts, folder, said;
    std::vector<int> index;
    std::vector<uint64_t> keys;
    std::vector<plate_look::Picture> pictures;
    std::atomic<bool> done{false};
    void run() {
        std::vector<uint32_t> widest(keys.size(), 512);
        std::vector<CPicture> got(keys.size());
        std::vector<char> note(8192);
        letter_sheet_load(starts.data(), starts.size(), keys.data(), widest.data(), got.data(), keys.size(), note.data(), note.size());
        said = note.data();
        pictures.resize(keys.size());
        for (size_t i = 0; i < keys.size(); ++i) {
            if (got[i].rgba == nullptr) continue;
            pictures[i] = plate_look::plate(got[i]);
            char name[48];
            std::snprintf(name, sizeof name, "plate-%016llX.png", static_cast<unsigned long long>(keys[i]));
            const std::string f = folder + name;
            letter_sheet_save(f.data(), f.size(), got[i].rgba, got[i].width, got[i].height);
            letter_sheet_free(got[i].rgba, size_t(got[i].width) * got[i].height * 4);
        }
    }
};
inline DWORD WINAPI thumb_thread(void* p) {
    ThumbJob* j = static_cast<ThumbJob*>(p);
    try { j->run(); } catch (...) { j->said += "out of memory\n"; }
    j->done.store(true, std::memory_order_release);
    return 0;
}

// What the tick can do with the car.
struct Car {
    virtual uint32_t current() = 0;                     // the style on it
    virtual void put(uint32_t old, uint32_t item) = 0;  // swaps styles, as the shop does
    virtual ~Car() = default;
};

// ---- trying styles on ----

// One style at a time: put it on, wait for the plate to be drawn with it, write down what
// it uses. The style that was on the car goes back at the end, or as soon as it is asked for.
class Fitting {
public:
    bool busy() const { return original_ != 0; }
    uint32_t original() const { return original_; }
    // Seen: the keys on the car's plate now, and how many times that was looked at.
    template <class Log> void tick(double now, Car& car, std::vector<Style>& all, int around, const Keys& on_plate, uint32_t looks, Log&& log) {
        if (gave_up_) return;
        if (trying_ >= 0) {
            Style& s = all[static_cast<size_t>(trying_)];
            const bool changed = !on_plate.same(before_) && looks != looks_;
            if (changed && !on_plate.same(last_)) last_ = on_plate, steady_ = now; // may still be settling
            // No change is what a twin of the style before it looks like.
            const bool twin = std::any_of(all.begin(), all.end(), [&](const Style& a) { return a.name == s.name && a.keys.known() && a.keys.same(on_plate); });
            const bool late = now - since_ > (twin ? 0.35 : 0.8);
            // Pictures another style has too may be that style's, still on its way off. Its twin has them by right.
            const bool taken = std::any_of(all.begin(), all.end(), [&](const Style& a) { return a.name != s.name && a.keys.same(on_plate); });
            const bool settled = changed && now - steady_ > 0.05 && (!taken || late);
            if (!settled && !late) return;
            // The same pictures as the style before it, or it never got on the car.
            if (settled) {
                s.keys = on_plate;
                misses_ = 0;
                sure(all);
            } else if (looks != looks_ && car.current() == s.item) {
                s.failed = true; // until the plate is seen to change again
                maybe_.push_back({trying_, on_plate});
                ++misses_;
            } else {
                s.failed = true;
                ++misses_;
                log("couldn't try on " + s.name);
            }
            trying_ = -1;
            if (misses_ >= 4) { // the plate isn't being drawn, so nothing can be learned now
                log("trying on styles stopped: the plate doesn't change");
                for (Style& a : all) a.failed = a.failed && a.keys.known();
                maybe_.clear();
                gave_up_ = true;
                return stop(car);
            }
        }
        int next = -1;
        for (int i = 0; i < static_cast<int>(all.size()); ++i)
            if (!all[size_t(i)].keys.known() && !all[size_t(i)].failed && (next < 0 || std::abs(i - around) < std::abs(next - around))) next = i;
        if (next < 0) {
            sure(all);
            return stop(car);
        }
        const uint32_t on = car.current();
        if (original_ == 0) original_ = on;
        if (original_ == 0) return void(gave_up_ = true); // a car without a plate style
        if (on == all[size_t(next)].item) { // it is on already, so what is drawn is it
            if (on_plate.known()) all[size_t(next)].keys = on_plate;
            else all[size_t(next)].failed = true;
            return;
        }
        trying_ = next;
        before_ = last_ = on_plate;
        looks_ = looks;
        since_ = steady_ = now;
        car.put(on, all[size_t(next)].item);
    }
    void stop(Car& car) {
        trying_ = -1;
        if (original_ == 0) return;
        const uint32_t on = car.current();
        if (on != original_) car.put(on, original_);
        original_ = 0;
    }
    void again() { gave_up_ = false; misses_ = 0; }

private:
    void sure(std::vector<Style>& all) {
        for (const auto& [i, keys] : maybe_) all[size_t(i)].keys = keys, all[size_t(i)].failed = false;
        maybe_.clear();
    }
    std::vector<std::pair<int, Keys>> maybe_;
    uint32_t original_ = 0, looks_ = 0;
    int trying_ = -1, misses_ = 0;
    bool gave_up_ = false;
    double since_ = 0, steady_ = 0;
    Keys before_, last_;
};

} // namespace plate_styles
