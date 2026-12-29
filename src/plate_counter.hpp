// The full screen's side of things that needs the game: the list of styles, the style on
// the car, the pictures, and sending all of that to the script (dmvi.luau).
#pragma once
#include <functional>
#include "plate_center.hpp"
#include "plate_styles.hpp"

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
        font_up_ = false;
        for (bool& d : dirty_) d = true;
        known_told_ = -1;
        for (bool& u : up_) u = false;
        pick_ = -1;
    }
    // The page closed or the car went.
    void closed() { plate_look::Looks::rest(); }
    void pick(int i) {
        if (i >= 0 && i < static_cast<int>(styles_.size())) pick_ = i;
    }
    // The full screen was opened: which style is on the car.
    int start(Game& car) {
        pick_ = index_of(car.current());
        return pick_;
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
    // The shop asked for this part's slot right after asking for the styles, so it lists it.
    void shop_lists(uint32_t item) {
        if (stage_ != 2 && listed_.size() < 400) listed_.push_back(item);
    }

    // Once a tick on the plate page. `screen`: the full screen is open.
    void tick(double now, Game& car, bool screen) {
        if (stage_ == 0) {
            if (!finder_.step(250, [&](uint32_t i) { return car.slot_of(i); }, [&](uint32_t i) { return car.category_of(i); })) return;
            arrange();
            stage_ = 2;
        }
        plate_look::Seen seen;
        if (plate_look::look_at(seen) && seen.times != 0) {
            on_plate_ = {seen.at<uint64_t>(plate_look::kBackground), seen.at<uint64_t>(plate_look::kLetters),
                         seen.at<uint64_t>(plate_look::kBackRelief), seen.at<uint32_t>(plate_look::kWord)};
            times_ = seen.times;
        }
        if (!font_up_) {
            if (font_.rgba.empty()) font_ = font();
            font_up_ = plate_look::hand_picture("dmvi_font", font_, font_key_, log);
            if (font_up_) send("dmvi:font", "{\"key\":\"" + hex(font_key_) + "\"}");
            return;
        }
        if (told_ == 0) {
            send("dmvi:styles", "{\"n\":" + std::to_string(styles_.size()) + "}");
            told_ = 1;
        }
        for (int k = 0; k < 10 && sent_ < styles_.size(); ++k, ++sent_) {
            const Style& s = styles_[sent_];
            std::string name = s.name;
            std::replace(name.begin(), name.end(), (char)34, (char)39);
            send("dmvi:style", "{\"i\":" + std::to_string(sent_) + ",\"name\":\"" + name + "\",\"group\":\"" + s.group + "\"}");
            if (sent_ + 1 == styles_.size()) send("dmvi:on", "{\"i\":" + std::to_string(index_of(car.current())) + "}");
        }
        if (!screen) {
            const int on = index_of(car.current());
            learn(now, on);
            pick_ = on;
        }
        if (unsaved_) { // at once, so nothing is lost whatever happens next
            unsaved_ = false;
            std::vector<Style> all = styles_;
            all.insert(all.end(), doubles_.begin(), doubles_.end());
            save(plate_styles::to_text(all));
            log("looks of " + std::to_string(known()) + " of " + std::to_string(styles_.size()) + " styles known");
        }
        tell_known();
        big(car);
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
    std::vector<uint32_t> listed_;
    int stage_ = 0, pick_ = -1, on_car_ = -1;
    size_t sent_ = 0, told_ = 0;
    Keys on_plate_, steady_;
    uint32_t times_ = 0, times_then_ = 0;
    int known_told_ = -1;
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
        return static_cast<size_t>(std::count_if(styles_.begin(), styles_.end(), [](const Style& s) { return s.keys.known(); }));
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
    void arrange() {
        styles_ = std::move(finder_.found);
        for (Style& s : styles_) {
            s.listed = std::find(listed_.begin(), listed_.end(), s.item) != listed_.end();
            char b[40];
            std::snprintf(b, sizeof b, "style %08X group %08X ", s.item, s.category);
            log(b + s.name + (s.listed ? ", in the shop" : ""));
            twins_[s.item] = s.name;
        }
        const size_t all = styles_.size();
        plate_styles::drop_twins(styles_);
        plate_styles::name_groups(styles_);
        plate_styles::sort(styles_);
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
    }
    // Browsing in the shop tells what a style looks like. The plate is drawn anew a moment
    // after the car has the style, so its pictures have to change and then stay a while.
    void learn(double now, int on) {
        if (on != on_car_) on_car_ = on, moved_ = !on_plate_.same(steady_), steady_ = on_plate_, since_ = now, times_then_ = times_;
        else if (!on_plate_.same(steady_)) moved_ = true, steady_ = on_plate_, since_ = now, times_then_ = times_;
        if (on < 0 || !on_plate_.known() || times_ == times_then_ || styles_[size_t(on)].keys.known()) return;
        const bool taken = std::any_of(styles_.begin(), styles_.end(), [&](const Style& s) {
            return s.name != styles_[size_t(on)].name && s.keys.same(on_plate_); });
        if (taken && !moved_) return; // still the plate before this one
        if (now - since_ < (moved_ && !taken ? 0.5 : 2.5)) return;
        styles_[size_t(on)].keys = on_plate_;
        unsaved_ = true;
        log("learned " + styles_[size_t(on)].name);
    }
    // For the count on the shop page.
    void tell_known() {
        const bool here = on_car_ >= 0 && styles_[size_t(on_car_)].keys.known();
        const int now = static_cast<int>(known()) * 2 + here;
        if (now == known_told_ || styles_.empty()) return;
        known_told_ = now;
        send("dmvi:known", "{\"n\":" + std::to_string(known()) + ",\"all\":" + std::to_string(styles_.size()) + ",\"here\":" + (here ? "1" : "0") + "}");
    }
    void big(Game&) {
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
        if (looks_.tick(log, json)) send("dmvi:look", json);
    }
    void small_ones(double now, bool screen) {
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
        // A sheet is handed over whole, once all its plates are drawn. One that the full
        // screen shows stays as it is: changing pictures in use may be what crashed the game.
        if (job_ || now - uploaded_ < 0.5) return;
        for (int n = 0; n < plate_styles::kSheets; ++n) {
            if (!dirty_[n] || sheets_[n].rgba.empty() || (screen && up_[n])) continue;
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
