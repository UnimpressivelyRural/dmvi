// What the car's plate looks like, for drawing it big on the screen.
//
// While the plate page is open, the plate that carries the car's text is watched where
// the game describes it for drawing (plate_center.hpp). Which background and which letter
// sheet it uses are read there; the pictures themselves come from the game's own texture
// files on this PC and are handed to VISE, so the script can draw them. Nothing of the
// game is shipped with the mod.
#pragma once
#include <vise.hpp>
#include <windows.h>
#include <vise/game_ui.hpp>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <memory>
#include <string>
#include <vector>
#include "fresh_size.hpp"
#include "letter_sheet.h"
#include "letter_strip.hpp"

namespace plate_look {

constexpr size_t kLetters = 0x10, kBackground = 0x18, kBackRelief = 0x28, kCodes = 0x80, kFont = 0x88, kWord = 0xA8, kPlateSize = 0xAC,
                 kRecordSize = 0x30;

// ---- what the game's drawing threads read ----

struct Seen {
    uint8_t plate[kPlateSize]{}, record[kRecordSize]{};
    uint32_t times = 0; // how often the plate was looked at
    template <class T> T at(size_t o) const { T v; std::memcpy(&v, plate + o, sizeof v); return v; }
};
inline std::atomic<bool> watching{false};
inline std::atomic<uint64_t> wanted{0}; // the car's text
inline Seen seen;
inline std::atomic<bool> seen_held{false}; // someone is reading or writing `seen`

// Every plate that is drawn, whatever its text, each picture once: for a style that can't
// be told by the car's own text.
inline Seen others[12];
inline std::atomic<uint32_t> others_n{0};
inline std::atomic<bool> all_wanted{false};
inline void note_other(const uint8_t* plate, const uint8_t* record) {
    if (seen_held.exchange(true, std::memory_order_acquire)) return;
    const uint32_t n = others_n.load(std::memory_order_relaxed);
    uint32_t i = 0;
    while (i < n && std::memcmp(others[i].plate + kBackground, plate + kBackground, 8) != 0) ++i;
    if (i < std::size(others)) {
        std::memcpy(others[i].plate, plate, kPlateSize);
        std::memcpy(others[i].record, record, kRecordSize);
        ++others[i].times;
        if (i == n) others_n.store(n + 1, std::memory_order_relaxed);
    }
    seen_held.store(false, std::memory_order_release);
}
inline void look_at_all(bool on) {
    if (all_wanted.load(std::memory_order_relaxed) == on) return;
    if (on) {
        while (seen_held.exchange(true, std::memory_order_acquire)) YieldProcessor();
        for (Seen& s : others) s = {};
        others_n.store(0, std::memory_order_relaxed);
        seen_held.store(false, std::memory_order_release);
    }
    all_wanted.store(on, std::memory_order_release);
}
inline bool all_seen(std::vector<Seen>& out) {
    if (seen_held.exchange(true, std::memory_order_acquire)) return false;
    out.assign(others, others + others_n.load(std::memory_order_relaxed));
    seen_held.store(false, std::memory_order_release);
    return true;
}

inline void note(const uint8_t* plate, const uint8_t* record) {
    if (!watching.load(std::memory_order_relaxed)) return;
    if (all_wanted.load(std::memory_order_relaxed)) note_other(plate, record);
    if (letter_strip::trim(plate + kCodes).key() != wanted.load(std::memory_order_relaxed)) return;
    if (seen_held.exchange(true, std::memory_order_acquire)) return; // the next one will do
    std::memcpy(seen.plate, plate, kPlateSize);
    std::memcpy(seen.record, record, kRecordSize);
    ++seen.times;
    seen_held.store(false, std::memory_order_release);
}
// The car's plate as last drawn. False when a drawing thread is writing it just now.
inline bool look_at(Seen& out) {
    if (seen_held.exchange(true, std::memory_order_acquire)) return false;
    out = seen;
    seen_held.store(false, std::memory_order_release);
    return true;
}

// ---- pictures ----

struct Picture {
    int width = 0, height = 0;
    std::vector<uint8_t> rgba;
};
struct Color { uint8_t r = 0, g = 0, b = 0; };

// The letters as white shapes with smooth edges, 16 by 3 cells of 128 x 256: 0-9 A-Z.
constexpr int kCellW = 128, kCellH = 256, kMaskRows = 3;
inline Picture mask(const letter_strip::Sheet& s, const letter_strip::Rows& rows) {
    Picture out{letter_strip::kCols * kCellW, kMaskRows * kCellH, {}};
    out.rgba.assign(size_t(out.width) * out.height * 4, 255);
    for (size_t i = 3; i < out.rgba.size(); i += 4) out.rgba[i] = 0;
    const float cw = static_cast<float>(s.width) / letter_strip::kCols, ch = rows.pitch * static_cast<float>(s.height);
    const float sign = rows.ink > rows.edge ? 1.0f : -1.0f;
    for (int code = 0; code < 36; ++code) {
        const int col = code % letter_strip::kCols, row = code / letter_strip::kCols;
        const float x0 = static_cast<float>(col) * cw, y0 = rows.top(row) * static_cast<float>(s.height);
        // Between four pixels, never past the cell: the next letter isn't this one's.
        const auto ink = [&](int px, int py) {
            const float x = std::clamp((static_cast<float>(px) + 0.5f) * cw / kCellW - 0.5f, 0.0f, cw - 1.001f) + x0;
            const float y = std::clamp((static_cast<float>(py) + 0.5f) * ch / kCellH - 0.5f, 0.0f, ch - 1.001f) + y0;
            const int xi = static_cast<int>(x), yi = static_cast<int>(y);
            const int xn = std::min(xi + 1, s.width - 1), yn = std::min(yi + 1, s.height - 1);
            const float fx = x - static_cast<float>(xi), fy = y - static_cast<float>(yi);
            const auto v = [&](int a, int b) { return static_cast<float>(s.rgba[(size_t(b) * s.width + a) * 4 + rows.channel]); };
            return sign * ((v(xi, yi) * (1 - fx) + v(xn, yi) * fx) * (1 - fy) + (v(xi, yn) * (1 - fx) + v(xn, yn) * fx) * fy - rows.edge);
        };
        std::vector<float> f(size_t(kCellW) * kCellH);
        for (int y = 0; y < kCellH; ++y)
            for (int x = 0; x < kCellW; ++x) f[size_t(y) * kCellW + x] = ink(x, y);
        for (int y = 0; y < kCellH; ++y)
            for (int x = 0; x < kCellW; ++x) {
                const float here = f[size_t(y) * kCellW + x];
                const float dx = f[size_t(y) * kCellW + std::min(x + 1, kCellW - 1)] - f[size_t(y) * kCellW + std::max(x - 1, 0)];
                const float dy = f[size_t(std::min(y + 1, kCellH - 1)) * kCellW + x] - f[size_t(std::max(y - 1, 0)) * kCellW + x];
                const float slope = std::max(std::sqrt(dx * dx + dy * dy) / 2, 1.0f); // steps a pixel
                const float a = std::clamp(here / slope / 1.5f + 0.5f, 0.0f, 1.0f);
                out.rgba[(size_t(row * kCellH + y) * out.width + col * kCellW + x) * 4 + 3] = static_cast<uint8_t>(a * 255 + 0.5f);
            }
    }
    return out;
}

// The plate without what is outside its rounded corners.
inline Picture plate(const CPicture& p) {
    Picture out{static_cast<int>(p.width), static_cast<int>(p.height), {}};
    out.rgba.assign(p.rgba, p.rgba + size_t(p.width) * p.height * 4);
    const float w = 2, h = 1, r = 0.085f, px = h / static_cast<float>(out.height); // a plate is twice as wide as high
    for (int y = 0; y < out.height; ++y)
        for (int x = 0; x < out.width; ++x) {
            const float ax = std::abs((static_cast<float>(x) + 0.5f) / static_cast<float>(out.width) - 0.5f) * w - (w / 2 - r);
            const float ay = std::abs((static_cast<float>(y) + 0.5f) / static_cast<float>(out.height) - 0.5f) * h - (h / 2 - r);
            const float d = ax > 0 && ay > 0 ? std::sqrt(ax * ax + ay * ay) - r : -px;
            out.rgba[(size_t(y) * out.width + x) * 4 + 3] = static_cast<uint8_t>(std::clamp(0.5f - d / px, 0.0f, 1.0f) * 255 + 0.5f);
        }
    return out;
}

// The colour a plate prints its own words in: what stands out most from its middle.
inline Color printed(const CPicture& p) {
    const auto at = [&](uint32_t x, uint32_t y) { return p.rgba + (size_t(y) * p.width + x) * 4; };
    struct Bin { uint32_t n = 0, sum[3]{}; };
    const auto gather = [&](float x0, float x1, float y0, float y1) {
        std::vector<Bin> bins(4096);
        for (auto y = static_cast<uint32_t>(y0 * static_cast<float>(p.height)); y < static_cast<uint32_t>(y1 * static_cast<float>(p.height)); ++y)
            for (auto x = static_cast<uint32_t>(x0 * static_cast<float>(p.width)); x < static_cast<uint32_t>(x1 * static_cast<float>(p.width)); ++x) {
                const uint8_t* c = at(x, y);
                Bin& b = bins[size_t(c[0] >> 4) << 8 | size_t(c[1] >> 4) << 4 | size_t(c[2] >> 4)];
                ++b.n;
                for (int k = 0; k < 3; ++k) b.sum[k] += c[k];
            }
        return bins;
    };
    const auto mean = [](const Bin& b) {
        return Color{static_cast<uint8_t>(b.sum[0] / b.n), static_cast<uint8_t>(b.sum[1] / b.n), static_cast<uint8_t>(b.sum[2] / b.n)};
    };
    const auto middle = gather(0.1f, 0.9f, 0.3f, 0.7f);
    const Bin& most = *std::max_element(middle.begin(), middle.end(), [](const Bin& a, const Bin& b) { return a.n < b.n; });
    if (most.n == 0) return {30, 30, 34};
    const Color base = mean(most);
    Color best = base.r + base.g + base.b > 380 ? Color{30, 30, 34} : Color{245, 245, 240};
    double top = 0;
    for (const Bin& b : gather(0.05f, 0.95f, 0.05f, 0.95f)) {
        if (b.n == 0) continue;
        const Color c = mean(b);
        const double d = std::hypot(c.r - base.r, c.g - base.g, c.b - base.b);
        const double score = d < 110 ? 0 : b.n * d * d;
        if (score > top) top = score, best = c;
    }
    return best;
}

// The highest 4 bits of the plate's colour word pick the letters' colour. Two are known
// (white and near black, from VanIty's tests); the rest go by what the plate prints.
inline bool known_ink(uint32_t word, Color& out) {
    if (word >> 28 == 9) out = {240, 240, 236};
    else if (word >> 28 == 13) out = {28, 28, 32};
    else return false;
    return true;
}

// ---- reading and handing over ----

struct Job {
    std::string starts, folder, said;
    uint64_t back = 0, letters = 0; // 0: there already
    Picture back_picture, mask_picture;
    Color ink{30, 30, 34};
    std::atomic<bool> done{false};

    void run() {
        const uint64_t keys[2] = {back, letters};
        const uint32_t widest[2] = {1024, 1024};
        CPicture got[2]{};
        std::vector<char> b(4096);
        for (int i = 0; i < 2; ++i) {
            if (keys[i] == 0) continue;
            letter_sheet_load(starts.data(), starts.size(), &keys[i], &widest[i], &got[i], 1, b.data(), b.size());
            said += b.data();
            if (got[i].rgba == nullptr) continue;
            char name[64];
            std::snprintf(name, sizeof name, "%s-%016llX.png", i == 0 ? "plate" : "letters", static_cast<unsigned long long>(keys[i]));
            const std::string f = folder + name;
            letter_sheet_save(f.data(), f.size(), got[i].rgba, got[i].width, got[i].height);
        }
        if (got[0].rgba != nullptr && got[0].width >= 32 && got[0].height >= 16) {
            back_picture = plate(got[0]);
            ink = printed(got[0]);
        }
        if (got[1].rgba != nullptr) {
            const letter_strip::Sheet s{static_cast<int>(got[1].width), static_cast<int>(got[1].height), got[1].rgba};
            const letter_strip::Rows rows = letter_strip::measure(s);
            if (rows.usable) mask_picture = mask(s, rows);
            else said += "the letters aren't laid out as expected\n";
        }
        for (const CPicture& p : got) letter_sheet_free(p.rgba, size_t(p.width) * p.height * 4);
    }
};
inline DWORD WINAPI job_thread(void* p) {
    Job* j = static_cast<Job*>(p);
    try { j->run(); } catch (...) { j->said += "out of memory\n"; }
    j->done.store(true, std::memory_order_release);
    return 0;
}

// A picture must not be handed over under a name that the script still draws, or drew a
// moment ago: VISE throws the old one away at once, and the game may still have to draw it.
// That is what crashed the game (at +0x4D9F055, on its drawing thread). So a name has to be
// out of use for this long first, in time and in ticks.
constexpr double kRest = 0.5;
constexpr uint64_t kRestTicks = 20;

// Gives VISE a picture for the script to draw, in a size of its own (fresh_size.hpp). Its
// key stays the same for a name. The script draws it by shares, so it needs no word of that.
template <class Log> bool hand_picture(const char* name, const Picture& p, uint64_t& key, Log&& log) {
    using Get = int(VISE_CALL*)(void*, uint32_t);
    const HMODULE core = GetModuleHandleW(L"vise_core.dll");
    const auto get = core ? reinterpret_cast<Get>(reinterpret_cast<void*>(GetProcAddress(core, "vise_core_get_gameui_api"))) : nullptr;
    static vise_gameui_api_v1 api; // big, and only used here
    static bool told = false;
    std::memset(static_cast<void*>(&api), 0, sizeof api);
    constexpr size_t need = offsetof(vise_gameui_api_v1, picture_rgba) + sizeof api.picture_rgba;
    const bool there = get != nullptr && get(&api, sizeof api) != 0 && api.size >= need && api.picture_rgba != nullptr;
    vise_status_t did = VISE_ERR_NOT_SUPPORTED;
    if (there) {
        const fresh_size::Size size = fresh_size::take(p.width, p.height);
        const std::vector<uint8_t> pixels = fresh_size::resized(p.rgba.data(), p.width, p.height, size);
        did = api.picture_rgba(api.ctx, name, static_cast<uint32_t>(size.width), static_cast<uint32_t>(size.height), pixels.data(), pixels.size(), &key);
        if (did == VISE_OK) log(std::string("picture ") + name + ": " + std::to_string(size.width) + " x " + std::to_string(size.height));
        else fresh_size::give_back(size);
    }
    if (did == VISE_OK) return true;
    if (!told) log(there ? "VISE didn't take a picture yet: " + std::to_string(did) : "this VISE takes no pictures: update VISE");
    told = true;
    return false;
}

// The big plate: one style at a time.
class Looks {
public:
    std::string starts, folder; // where to look for the game, and where to save the pictures

    static void watch(const std::array<uint8_t, letter_strip::kBoxes>& codes) {
        wanted.store(letter_strip::trim(codes.data()).key(), std::memory_order_relaxed);
        watching.store(true, std::memory_order_release);
    }
    static void rest() { watching.store(false, std::memory_order_release); }
    // VISE forgets its pictures when a save is loaded, so they are handed over again. The
    // script has to have stopped drawing the old ones a while ago (see kRest).
    void again() { places_ = {}, told_.clear(), on_[0] = on_[1] = nullptr; }

    // The style to show, by its number in the list. No pictures known yet: all 0.
    void show(int style, uint64_t back, uint64_t letters, uint32_t word) {
        style_ = style, back_ = back, letters_ = letters, word_ = word;
        have_ = true;
    }

    // Once a tick, on the game's script thread. `json` gets the look when it has changed.
    template <class Log> bool tick(double now, Log&& log, std::string& json) {
        ++ticks_;
        for (Place* p : on_) // what the script draws now
            if (p != nullptr) p->drawn = now, p->drawn_tick = ticks_;
        if (job_ && job_->done.load(std::memory_order_acquire)) finish(log);
        if (!have_) return false;
        if (!job_) begin();
        const Side* sides[2] = {find(backs_, back_), find(masks_, letters_)};
        if (job_) return false; // the script shows the small picture until then
        for (int i = 0; i < 2; ++i) { // one picture a tick
            if (sides[i] == nullptr || sides[i]->picture.rgba.empty()) continue;
            if (Place* p = place(i, sides[i]->key)) { p->used = ++clock_; continue; }
            // The one that was shown the longest ago makes room: never the one on screen.
            Place* p = &places_[i == 0 ? 0 : kBacks];
            for (Place* q = p; q != p_end(i); ++q)
                if (q->used < p->used) p = q;
            if (p->drawn_tick != 0 && (now - p->drawn < kRest || ticks_ - p->drawn_tick < kRestTicks)) return false; // the next ticks
            if (hand_picture(name_of(p).c_str(), sides[i]->picture, p->vise_key, log)) p->key = sides[i]->key, p->used = ++clock_;
            return false;
        }
        Color ink = sides[0] != nullptr ? sides[0]->ink : Color{30, 30, 34};
        (void)known_ink(word_, ink);
        char b[260];
        Place* at[2] = {place(0, sides[0] ? sides[0]->key : 0), place(1, sides[1] ? sides[1]->key : 0)};
        std::snprintf(b, sizeof b, R"({"i":%d,"plate":"0x%016llX","letters":"0x%016llX","r":%d,"g":%d,"b":%d,"pn":"%s","ln":"%s"})", style_,
                      static_cast<unsigned long long>(at[0] ? at[0]->vise_key : 0), static_cast<unsigned long long>(at[1] ? at[1]->vise_key : 0),
                      ink.r, ink.g, ink.b, at[0] ? name_of(at[0]).c_str() : "", at[1] ? name_of(at[1]).c_str() : "");
        if (told_ == b) return false;
        json = told_ = b;
        on_[0] = at[0];
        if (at[1] != nullptr) on_[1] = at[1]; // without new letters the script keeps the old ones
        return true;
    }
    void stop() {
        rest();
        if (thread_ != nullptr) {
            WaitForSingleObject(thread_, INFINITE);
            CloseHandle(thread_);
        }
        thread_ = nullptr;
        job_.reset();
    }

private:
    struct Side { uint64_t key; Picture picture; Color ink; };
    std::vector<Side> backs_, masks_; // newest last
    int style_ = -1;
    uint64_t back_ = 0, letters_ = 0;
    uint32_t word_ = 0;
    bool have_ = false;
    std::unique_ptr<Job> job_;
    HANDLE thread_ = nullptr;
    // VISE's pictures: the last 10 plates and 3 letter sheets.
    struct Place { uint64_t key = 0, vise_key = 0, used = 0, drawn_tick = 0; double drawn = 0; };
    static constexpr int kBacks = 10, kMasks = 3;
    std::array<Place, kBacks + kMasks> places_{};
    uint64_t clock_ = 0, ticks_ = 0;
    Place* on_[2]{}; // the ones the script was told to draw
    Place* p_end(int i) { return places_.data() + (i == 0 ? kBacks : kBacks + kMasks); }
    Place* place(int i, uint64_t key) {
        for (Place* p = places_.data() + (i == 0 ? 0 : kBacks); p != p_end(i); ++p)
            if (key != 0 && p->key == key) return p;
        return nullptr;
    }
    std::string name_of(const Place* p) const {
        const auto n = p - places_.data();
        return n < kBacks ? "dmvi_plate" + std::to_string(n) : "dmvi_letters" + std::to_string(n - kBacks);
    }
    std::string told_;

    static const Side* find(const std::vector<Side>& in, uint64_t key) {
        for (const Side& s : in)
            if (key != 0 && s.key == key) return &s;
        return nullptr;
    }
    void begin() {
        const bool need_back = back_ != 0 && find(backs_, back_) == nullptr, need_mask = letters_ != 0 && find(masks_, letters_) == nullptr;
        if (!need_back && !need_mask) return;
        job_ = std::make_unique<Job>();
        job_->starts = starts;
        job_->folder = folder;
        job_->back = need_back ? back_ : 0;
        job_->letters = need_mask ? letters_ : 0;
        thread_ = CreateThread(nullptr, 8 << 20, &job_thread, job_.get(), STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr);
        if (thread_ == nullptr) job_thread(job_.get());
    }
    template <class Log> void finish(Log&& log) {
        if (thread_ != nullptr) CloseHandle(thread_);
        thread_ = nullptr;
        plate_center::lines(job_->said, log);
        const auto keep = [](std::vector<Side>& in, size_t most, Side s) {
            if (in.size() == most) in.erase(in.begin());
            in.push_back(std::move(s));
        };
        if (job_->back != 0) keep(backs_, 24, {job_->back, std::move(job_->back_picture), job_->ink});
        if (job_->letters != 0) keep(masks_, 4, {job_->letters, std::move(job_->mask_picture), {}});
        job_.reset();
    }
};

} // namespace plate_look
