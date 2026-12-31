// The full screen's side of things that needs the game: the list of styles, the style on
// the car, the pictures, and sending all of that to the script (dmvi.luau).
#pragma once
#include <functional>
#include "part_book.hpp"
#include "plate_sides.hpp"
#include "plate_center.hpp"
#include "plate_styles.hpp"
#include "shop_buy.hpp"

namespace plate_counter {

using plate_look::Picture;
using plate_styles::Keys;
using plate_styles::Style;

inline const uint8_t kFont[] = {
#include "ui_font.inc"
};
constexpr int kFontW = 1024, kFontH = 256;
inline Picture font() {
    Picture p{kFontW, kFontH, std::vector<uint8_t>(size_t(kFontW) * kFontH * 4, 255)};
    size_t at = 3;
    for (size_t i = 0; i < sizeof kFont && at < p.rgba.size(); ++i) {
        const uint8_t v = kFont[i];
        for (int n = v == 0 || v == 255 ? kFont[++i] : 1; n > 0 && at < p.rgba.size(); --n, at += 4) p.rgba[at] = v;
    }
    return p;
}

struct Game : plate_styles::Car {
    virtual uint32_t slot_of(uint32_t item) = 0;
    virtual uint32_t category_of(uint32_t item) = 0;
};

class Counter {
public:
    std::string starts, folder;
    std::function<void(const std::string&)> log;
    std::function<void(const char*, const std::string&)> send;
    std::function<void(const std::string&)> save; // the text of dmvi-styles.txt
    std::string saved;                            // and what it held at the start

    // The plate page opened: the script and VISE may have forgotten everything.
    void opened() {
        merge();
        looks_.again();
        sent_ = told_ = 0;
        rested_ = 0;
        font_up_ = false;
        for (bool& d : dirty_) d = true;
        known_told_ = -1;
        for (bool& u : up_) u = false;
        pick_ = -1;
    }
    // The page closed or the car went.
    void closed() {
        plate_look::Looks::rest();
        plate_look::look_at_all(false);
    }
    void pick(int i) {
        if (i >= 0 && i < static_cast<int>(styles_.size())) pick_ = i;
    }
    // The full screen was opened: which style is on the car.
    int start(Game& car) {
        pick_ = index_of(car.current());
        return pick_;
    }
    // Which style of the list this is, or its twin that traffic wears. -1: none.
    int find(uint32_t item) const { return item == 0 ? -1 : index_of(item); }
    // A plate no shop sells, in the size for this vehicle. 0: the style is one of the shop's.
    uint32_t extra_item(int chosen, bool bike) const {
        const auto* e = chosen >= 0 && chosen < static_cast<int>(styles_.size()) ? styles_[size_t(chosen)].extra : nullptr;
        return e == nullptr ? 0 : bike ? e->bike : e->car;
    }
    part_book::Book book;
    uint64_t image = 0; // where the game is
    // Any plate of the game, also the ones that aren't on the list.
    // The car has a style whose pictures aren't known yet.
    bool unknown_here() const { return on_car_ >= 0 && !styles_[size_t(on_car_)].keys.known(); }
    bool is_plate(uint32_t item) const { return twins_.contains(item); }
    // Which of the shop's groups it is in and which place it has there.
    shop_buy::Place place(uint32_t item) const {
        const int i = find(item);
        if (i < 0) return {};
        const std::string& group = styles_[size_t(i)].group;
        int first = i;
        while (first > 0 && styles_[size_t(first) - 1].group == group) --first;
        const int n = plate_styles::group_order(group);
        return {n < 4 ? n : -1, i - first};
    }
    // The plate and its twin: the shop puts on either.
    std::vector<uint32_t> twins(uint32_t item) const {
        std::vector<uint32_t> all{item};
        if (const int i = find(item); i >= 0)
            for (const auto& [id, name] : twins_)
                if (id != item && index_of(id) == i) all.push_back(id);
        return all;
    }
    // Whether the plate that was drawn last with the car's text looks like this one, and how
    // often one was drawn. False too when that isn't known.
    bool drawn(uint32_t item, uint32_t& times, std::string* what = nullptr) const {
        plate_look::Seen seen;
        const int i = find(item);
        if (!plate_look::look_at(seen)) return false;
        times = seen.times;
        const Keys k = keys_of(seen);
        if (what != nullptr) *what = text_of(k);
        return seen.times != 0 && i >= 0 && styles_[size_t(i)].keys.known() && styles_[size_t(i)].keys.back == k.back;
    }
    // The one beside it in the shop. 0: not one of the shop's.
    uint32_t neighbour(uint32_t item) const {
        const int i = find(item);
        if (i < 0 || place(item).group < 0) return 0;
        for (const int n : {i + 1, i - 1})
            if (n >= 0 && n < static_cast<int>(styles_.size()) && place(styles_[size_t(n)].item).group == place(item).group) return styles_[size_t(n)].item;
        return 0;
    }
    // The style that was chosen, or 0.
    uint32_t chosen_item(int chosen) const {
        return chosen >= 0 && chosen < static_cast<int>(styles_.size()) ? styles_[size_t(chosen)].item : 0;
    }
    std::string name_of(uint32_t item) const {
        const int i = index_of(item);
        char b[16];
        std::snprintf(b, sizeof b, "%08X", item);
        return i < 0 ? b : styles_[size_t(i)].name;
    }

    // Finding the plates takes a few seconds, so it is done while you drive, a little each
    // tick, and the first visit doesn't wait for it. If the game doesn't give everything yet,
    // the plate page asks again, as if this never ran. True while there is something left.
    bool ahead(Game& car) {
        if (gave_up_) return false;
        if (stage_ == 0) {
            if (!finder_.step(40, [&](uint32_t i) { return car.slot_of(i); }, [&](uint32_t i) { return car.category_of(i); })) return true;
            const auto there = std::count_if(std::begin(plate_styles::kShop), std::end(plate_styles::kShop), [&](uint32_t i) {
                return std::any_of(finder_.found.begin(), finder_.found.end(), [&](const Style& s) { return s.item == i; }); });
            const auto extras = std::count_if(std::begin(extra_plates::kAll), std::end(extra_plates::kAll), [&](const extra_plates::Plate& e) { return car.slot_of(e.car) == plate_styles::kSlot; });
            if (there != std::ssize(plate_styles::kShop) || extras != std::ssize(extra_plates::kAll)) {
                log("before the shop: only " + std::to_string(there) + " and " + std::to_string(extras) + " plates, the plate page asks again");
                finder_ = {};
                gave_up_ = true;
                return false;
            }
            arrange(car);
            stage_ = 2;
            return true;
        }
        if (book.step()) {
            if (book.found().empty()) ask_book_ = true;
            else read_book();
            log("the plates are ready before the shop");
        }
        return !book.done();
    }

    // Once a tick on the plate page. `screen`: the full screen is open.
    void tick(double now, Game& car, bool screen) {
        if (stage_ == 0) {
            if (!finder_.step(250, [&](uint32_t i) { return car.slot_of(i); }, [&](uint32_t i) { return car.category_of(i); })) return;
            arrange(car);
            stage_ = 2;
        }
        if (std::exchange(ask_book_, false)) open_book();
        if (book.step()) read_book();
        plate_look::Seen seen;
        if (plate_look::look_at(seen) && seen.times != 0) {
            on_plate_ = keys_of(seen);
            times_ = seen.times;
        }
        // First of all: with this the script stops drawing every picture it has of us.
        if (told_ == 0) {
            opened_ = now;
            send("dmvi:styles", "{\"n\":" + std::to_string(styles_.size()) + "}");
            told_ = 1;
            cleared_ = now;
        }
        for (int k = 0; k < 10 && sent_ < styles_.size(); ++k, ++sent_) {
            const Style& s = styles_[sent_];
            std::string name = s.name;
            std::replace(name.begin(), name.end(), (char)34, (char)39);
            send("dmvi:style", "{\"i\":" + std::to_string(sent_) + ",\"name\":\"" + name + "\",\"group\":\"" + s.group + "\",\"side\":" + std::to_string(plate_sides::by_itself(s.item)) + (s.extra == nullptr ? "" : s.extra->blank() ? ",\"extra\":1,\"blank\":1" : ",\"extra\":1") + "}");
            if (sent_ + 1 == styles_.size()) send("dmvi:on", "{\"i\":" + std::to_string(index_of(car.current())) + "}");
        }
        if (!screen) {
            const int on = index_of(car.current());
            learn(now, on);
            pick_ = on;
        } else plate_look::look_at_all(false);
        if (unsaved_) { // at once, so nothing is lost whatever happens next
            unsaved_ = false;
            std::vector<Style> all = styles_;
            all.insert(all.end(), doubles_.begin(), doubles_.end());
            save(plate_styles::to_text(all));
            log("looks of " + std::to_string(known()) + " of the shop's " + std::to_string(sold()) + " styles known");
        }
        tell_known();
        draw_small();
        // No picture is handed over until the old ones are surely out of use.
        if (++rested_ < plate_look::kRestTicks || now - cleared_ < plate_look::kRest) return;
        if (!font_up_) {
            if (font_.rgba.empty()) font_ = font();
            font_up_ = plate_look::hand_picture("dmvi_font", font_, font_key_, log);
            if (font_up_) send("dmvi:font", "{\"key\":\"" + hex(font_key_) + "\"}");
            return;
        }
        // Handing pictures over takes the game a moment, so not while you browse the shop.
        if (screen) big(now);
        small_ones(now, screen);
    }
    void stop() {
        looks_.stop();
        if (thread_ != nullptr) {
            WaitForSingleObject(thread_, INFINITE);
            CloseHandle(thread_);
            thread_ = nullptr;
        }
    }

private:
    plate_styles::Finder finder_;
    plate_look::Looks looks_;
    std::vector<Style> styles_;
    bool gave_up_ = false, ask_book_ = false; // what was found before the shop wasn't enough
    int stage_ = 0, pick_ = -1, on_car_ = -1;
    size_t sent_ = 0, told_ = 0;
    uint64_t rested_ = 0; // ticks since the script was told to forget its pictures
    double cleared_ = 0;
    Keys on_plate_, steady_;
    uint32_t times_ = 0, times_then_ = 0;
    int known_told_ = -1;
    double opened_ = 0;
    double arrived_ = 0;
    bool noted_ = false;
    bool moved_ = false, up_[plate_styles::kSheets]{};
    double since_ = 0, uploaded_ = -10;
    bool font_up_ = false, unsaved_ = false;
    Picture font_, sheets_[plate_styles::kSheets];
    uint64_t font_key_ = 0, sheet_key_[plate_styles::kSheets]{};
    bool dirty_[plate_styles::kSheets]{};
    std::vector<int> cells_; // which style is on each place of the sheets
    std::unique_ptr<plate_styles::ThumbJob> job_;
    HANDLE thread_ = nullptr;

    static std::string hex(uint64_t v) {
        char b[24];
        std::snprintf(b, sizeof b, "0x%016llX", static_cast<unsigned long long>(v));
        return b;
    }
    size_t known() const {
        return static_cast<size_t>(std::count_if(styles_.begin(), styles_.end(), [](const Style& s) { return s.keys.known() && !s.extra; }));
    }
    size_t sold() const {
        return static_cast<size_t>(std::count_if(styles_.begin(), styles_.end(), [](const Style& s) { return !s.extra; }));
    }
    int index_of(uint32_t item) const {
        for (size_t i = 0; i < styles_.size(); ++i)
            if (styles_[i].item == item) return static_cast<int>(i);
        // the same plate as traffic wears it
        const auto twin = twins_.find(item);
        for (size_t i = 0; twin != twins_.end() && i < styles_.size(); ++i)
            if (styles_[i].name == twin->second) return static_cast<int>(i);
        return -1;
    }
    std::map<uint32_t, std::string> twins_;

    std::vector<Style> doubles_;
    void merge() {
        if (job_) return; // it counts styles as they are now
        const size_t before = styles_.size();
        const auto to = plate_styles::merge_same(styles_, doubles_);
        if (styles_.size() == before) return;
        for (int& i : cells_) i = to[size_t(i)];
        on_car_ = -1;
        log(std::to_string(before - styles_.size()) + " styles left out, the same as another");
    }
    void arrange(Game& car) {
        styles_ = std::move(finder_.found);
        for (Style& s : styles_) {
            s.listed = plate_styles::is_known(s.item);
            char b[40];
            std::snprintf(b, sizeof b, "style %08X group %08X ", s.item, s.category);
            log(b + s.name + (s.listed ? ", in the shop" : ""));
            twins_[s.item] = s.name;
        }
        const size_t all = styles_.size();
        plate_styles::drop_twins(styles_);
        plate_styles::name_groups(styles_);
        plate_styles::sort(styles_);
        add_extras(car);
        plate_styles::from_text(plate_styles::built_in, styles_, true);
        plate_styles::from_text(saved, styles_);
        merge();
        log(std::to_string(all) + " plate styles found, " + std::to_string(styles_.size()) + " without doubles, looks of " +
            std::to_string(known()) + " known");
        std::string group;
        for (const Style& s : styles_) {
            if (s.group != group) log("-- " + s.group);
            group = s.group;
            log("   " + s.name);
        }
        open_book();
    }
    void open_book() {
        std::map<uint32_t, part_book::Pictures> have;
        std::vector<uint32_t> want;
        for (const Style& s : styles_) {
            if (s.extra) {
                want.push_back(s.extra->car);
                want.push_back(s.extra->bike);
            } else if (s.keys.known()) have[s.item] = {s.keys.back, s.keys.letters, s.keys.relief};
        }
        for (const auto& [item, name] : twins_) // the other size of the shop's plates, for its mark
            if (!have.contains(item) && !extra_plates::find(item)) want.push_back(item);
        book = {};
        book.log = log;
        if (!want.empty()) book.open(image, std::move(have), std::move(want));
    }
    // The plates no shop sells come after the shop's, each asked for its slot first.
    void add_extras(Game& car) {
        size_t n = 0;
        for (const auto& e : extra_plates::kAll) {
            if (car.slot_of(e.car) != plate_styles::kSlot || twins_.contains(e.car)) continue;
            Style s;
            s.item = e.car;
            s.name = e.name;
            s.group = e.group;
            s.extra = &e;
            styles_.push_back(std::move(s));
            twins_[e.car] = twins_[e.bike] = e.name;
            ++n;
        }
        log(std::to_string(n) + " of " + std::to_string(std::size(extra_plates::kAll)) + " plates that no shop sells are in the game");
    }
    void read_book() {
        size_t n = 0, closed = 0;
        for (Style& s : styles_) {
            if (!s.extra) continue;
            closed += book.marked(s.item) == 0;
            const auto at = book.found().find(s.item);
            if (s.keys.known() || at == book.found().end()) continue;
            Keys k{at->second.back, at->second.letters, at->second.relief, 0};
            // A dealer's sign has no text, so its picture is in the place of the letters.
            if (s.extra->blank() && !plate_styles::sound(k)) k = {k.letters, 0, 0, 0};
            if (!plate_styles::sound(k)) continue;
            s.keys = k;
            ++n;
        }
        log("pictures for " + std::to_string(n) + " more plates; the game's calls refuse " + std::to_string(closed) + " of them as they are");
        unsaved_ = unsaved_ || n != 0;
    }
    // Browsing in the shop tells what a style looks like. The plate is drawn anew a moment
    // after the car has the style, so its pictures have to change and then stay a while.
    void learn(double now, int on) {
        if (on != on_car_) on_car_ = on, moved_ = !on_plate_.same(steady_), steady_ = on_plate_, since_ = arrived_ = now, times_then_ = times_, noted_ = false;
        else if (!on_plate_.same(steady_)) moved_ = true, steady_ = on_plate_, since_ = now, times_then_ = times_;
        if (on < 0) return plate_look::look_at_all(false);
        Style& s = styles_[size_t(on)];
        const auto other = std::find_if(styles_.begin(), styles_.end(), [&](const Style& o) { return o.name != s.name && o.keys.same(on_plate_); });
        const bool taken = other != styles_.end();
        const bool stuck = !s.keys.known() && now - arrived_ > 2; // it should be known by now
        plate_look::look_at_all(stuck);
        if (stuck && !noted_ && now - arrived_ > 5) {
            std::vector<plate_look::Seen> all;
            if (!plate_look::all_seen(all)) return;
            noted_ = true;
            const char* why = !on_plate_.known() ? "its plate has no picture" : times_ == times_then_ ? "no plate with the car's text is drawn" : "the car's plate looks the same";
            log("not learned yet: " + s.name + ", " + why + (taken ? " (" + other->name + ")" : "") + ", " + text_of(on_plate_) + ". All plates drawn now:");
            std::vector<Keys> fresh;
            for (const plate_look::Seen& o : all) {
                const Keys k = keys_of(o);
                const auto like = std::find_if(styles_.begin(), styles_.end(), [&](const Style& x) { return x.keys.known() && x.keys.back == k.back; });
                log("  " + std::to_string(o.times) + " times " + (like != styles_.end() ? like->name : "something new") + ": " + bytes(o.plate, sizeof o.plate) + " |" + bytes(o.record, sizeof o.record));
                if (k.known() && like == styles_.end()) fresh.push_back(k);
            }
            if (fresh.size() == 1) { // the only plate around that no other style has
                s.keys = fresh[0];
                s.cell = -1, s.failed = false;
                unsaved_ = true;
                log("learned " + s.name + " from all plates drawn");
                return;
            }
        }
        if (!on_plate_.known() || times_ == times_then_) return;
        // Long enough for a plate like none before it: half a second. When it looks like
        // another one, that may still be the plate before this one: it has to have changed
        // since, and it takes longer. A style learned wrongly is put right.
        const double wait = s.keys.known() ? (moved_ && !taken ? 2.5 : 1e9) : moved_ ? (taken ? 2.5 : 0.5) : taken ? 1e9 : 2.5;
        if (now - since_ < wait || s.keys.same(on_plate_)) return;
        const bool again = s.keys.known();
        if (again) log("before: " + text_of(s.keys));
        s.keys = on_plate_;
        s.cell = -1, s.failed = false;
        unsaved_ = true;
        log(std::string(again ? "learned again: " : "learned ") + s.name + (taken ? ", looks like " + other->name : ""));
    }
    static std::string text_of(const Keys& k) {
        char b[80];
        std::snprintf(b, sizeof b, "%016llX %016llX %08X", static_cast<unsigned long long>(k.back), static_cast<unsigned long long>(k.letters), k.word);
        return b;
    }
    static std::string bytes(const uint8_t* p, size_t n) {
        std::string l;
        for (size_t i = 0; i < n; ++i) {
            char b[4];
            std::snprintf(b, sizeof b, i % 4 == 0 ? " %02X" : "%02X", p[i]);
            l += b;
        }
        return l;
    }
    static Keys keys_of(const plate_look::Seen& s) {
        return {s.at<uint64_t>(plate_look::kBackground), s.at<uint64_t>(plate_look::kLetters), s.at<uint64_t>(plate_look::kBackRelief), s.at<uint32_t>(plate_look::kWord)};
    }
    // For the count on the shop page.
    void tell_known() {
        const bool here = on_car_ >= 0 && styles_[size_t(on_car_)].keys.known();
        const int now = static_cast<int>(known()) * 2 + here;
        if (now == known_told_ || styles_.empty()) return;
        known_told_ = now;
        send("dmvi:known", "{\"n\":" + std::to_string(known()) + ",\"all\":" + std::to_string(sold()) + ",\"here\":" + (here ? "1" : "0") + "}");
    }
    void big(double now) {
        const bool own = pick_ >= 0 && styles_[size_t(pick_)].keys.known();
        if (pick_ >= 0) {
            // Not written down yet, but it is on the car: what is drawn there is it.
            const Keys k = own ? styles_[size_t(pick_)].keys : pick_ == on_car_ ? on_plate_ : Keys{};
            looks_.show(pick_, k.back, k.letters, k.word);
        } else { // a style that isn't on the list: as it is on the car
            looks_.show(-1, on_plate_.back, on_plate_.letters, on_plate_.word);
        }
        looks_.starts = starts;
        looks_.folder = folder;
        std::string json;
        if (looks_.tick(now, log, json)) send("dmvi:look", json);
    }
    // Reads and draws the small plates. Nothing of it is on the screen yet.
    void draw_small() {
        if (job_ && job_->done.load(std::memory_order_acquire)) {
            if (thread_ != nullptr) CloseHandle(thread_);
            thread_ = nullptr;
            plate_center::lines(job_->said, log);
            for (size_t k = 0; k < job_->index.size(); ++k) {
                Style& s = styles_[size_t(job_->index[k])];
                if (job_->pictures.size() <= k || job_->pictures[k].rgba.empty()) {
                    s.failed = true;
                    continue;
                }
                s.cell = static_cast<int>(cells_.size());
                cells_.push_back(job_->index[k]);
                const int n = s.cell / plate_styles::kPerSheet;
                Picture& sheet = sheets_[n];
                if (sheet.rgba.empty())
                    sheet = {plate_styles::kThumbW * plate_styles::kSheetCols, plate_styles::kThumbH * plate_styles::kSheetRows,
                             std::vector<uint8_t>(size_t(plate_styles::kThumbW) * plate_styles::kSheetCols * plate_styles::kThumbH * plate_styles::kSheetRows * 4)};
                plate_styles::draw_thumb(job_->pictures[k], sheet, s.cell % plate_styles::kPerSheet);
                dirty_[n] = true;
            }
            job_.reset();
        }
        if (!job_) {
            const int around = std::max(pick_, 0);
            std::vector<int> want;
            for (int i = 0; i < static_cast<int>(styles_.size()); ++i)
                if (const Style& s = styles_[size_t(i)]; s.keys.known() && s.cell < 0 && !s.failed) want.push_back(i);
            std::stable_sort(want.begin(), want.end(), [&](int a, int b) { return std::abs(a - around) < std::abs(b - around); });
            const size_t room = size_t(plate_styles::kSheets * plate_styles::kPerSheet) - cells_.size();
            want.resize(std::min({want.size(), size_t{12}, room}));
            if (!want.empty()) {
                job_ = std::make_unique<plate_styles::ThumbJob>();
                job_->starts = starts;
                job_->folder = folder;
                job_->index = want;
                for (int i : want) job_->keys.push_back(styles_[size_t(i)].keys.back);
                thread_ = CreateThread(nullptr, 8 << 20, &plate_styles::thumb_thread, job_.get(), STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr);
                if (thread_ == nullptr) plate_styles::thumb_thread(job_.get());
            }
        }
    }
    void small_ones(double now, bool screen) {
        // A sheet is handed over whole, once all its plates are drawn. One that the full
        // screen shows stays as it is: changing pictures in use may be what crashed the game.
        // So first all plates have to be known, also those from the game's part list.
        // A sheet with no place left is done, whatever comes after it.
        const bool all = !job_ && (book.done() || now - opened_ >= 6);
        if (!screen || now - uploaded_ < 0.5) return;
        for (int n = 0; n < plate_styles::kSheets; ++n) {
            if (!dirty_[n] || sheets_[n].rgba.empty() || (screen && up_[n])) continue;
            if (!all && cells_.size() < size_t(n + 1) * plate_styles::kPerSheet) continue;
            uploaded_ = now;
            if (!plate_look::hand_picture(n == 0 ? "dmvi_small1" : "dmvi_small2", sheets_[n], sheet_key_[n], log)) return;
            dirty_[n] = false;
            up_[n] = true;
            std::string list;
            for (size_t c = size_t(n) * plate_styles::kPerSheet; c < cells_.size() && c < size_t(n + 1) * plate_styles::kPerSheet; ++c)
                list += (list.empty() ? "" : ",") + std::to_string(cells_[c]);
            send("dmvi:small", "{\"n\":" + std::to_string(n + 1) + ",\"key\":\"" + hex(sheet_key_[n]) + "\",\"styles\":\"" + list + "\"}");
            return;
        }
    }
};

} // namespace plate_counter
