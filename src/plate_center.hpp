// Centres plates with an odd number of letters.
//
// When the game draws a plate it writes a small record for the graphics card: the 8
// letter codes, the colour, and which pictures to use. This changes that record for the
// plates you typed, so they use a letter sheet of their own (letter_strip.hpp). The
// plate itself, the save and every other car stay as they are.
//
// Where the record is written, what is in it and that it can be changed safely were
// learned from VanIty by Proper (github.com/properrrr/VanIty), which swaps plate
// backgrounds there. No code of it is used. Making a picture through the game follows
// VISE's notes (docs/ui/pictures.md, MIT).
#pragma once
#include <vise.hpp>
#include <windows.h>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>
#include "fresh_size.hpp"
#include "letter_sheet.h"
#include "letter_strip.hpp"
#include "text_keeper.hpp"

namespace plate_look { inline void note(const uint8_t* plate, const uint8_t* record); } // plate_look.hpp

namespace plate_center {

using Describe = void(void* plate, uint8_t* record);

// Offsets in the plate's data and in the record.
constexpr size_t kPlateContext = 0x08, kPlateLetters = 0x10, kPlateRelief = 0x20, kPlateCodes = 0x80;
constexpr size_t kRecLetters = 0x20, kRecRelief = 0x24, kRecSize = 0x30;

inline bool readable(uint64_t at, size_t n) {
    if (at < 0x10000) return false;
    for (uint64_t p = at; p < at + n;) {
        MEMORY_BASIC_INFORMATION m{};
        if (VirtualQuery(reinterpret_cast<void*>(p), &m, sizeof m) == 0 || m.State != MEM_COMMIT ||
            (m.Protect & (PAGE_NOACCESS | PAGE_GUARD)) != 0 || m.Protect == PAGE_EXECUTE)
            return false;
        p = reinterpret_cast<uint64_t>(m.BaseAddress) + m.RegionSize;
    }
    return true;
}
// Copied by Windows, so a wrong address is a plain "no". (Asking what memory is there first
// takes milliseconds in a game this big.)
template <class T> bool get(uint64_t at, T& out) {
    SIZE_T n = 0;
    return at >= 0x10000 && ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(at), &out, sizeof out, &n) != 0 &&
           n == sizeof out;
}

// Whether the game's function at `at` is the one these are the first bytes of.
//
// LMB (larp-more-better) puts a jump of its own over the first five bytes of some functions
// and leaves the rest alone: to `jmp [pointer]` and ten times CC, and from there to its own
// version. Calling the function still works then, so that is fine too when everything after
// the jump is as it should be. (How to tell is from VISE, MIT.)
inline bool lmb_jump(uint64_t at) {
    uint8_t jump[5], stub[16], first = 0;
    int32_t d = 0;
    uint64_t to = 0;
    if (!get(at, jump) || jump[0] != 0xE9) return false;
    std::memcpy(&d, jump + 1, 4);
    const uint64_t s = at + 5 + static_cast<uint64_t>(static_cast<int64_t>(d));
    if (!get(s, stub) || stub[0] != 0xFF || stub[1] != 0x25) return false;
    for (int i = 6; i < 16; ++i)
        if (stub[i] != 0xCC) return false;
    std::memcpy(&d, stub + 2, 4);
    const uint64_t pointer = s + 6 + static_cast<uint64_t>(static_cast<int64_t>(d));
    if (pointer % 8 != 0 || !get(pointer, to) || to == at || to == s || !get(to, first)) return false;
    MEMORY_BASIC_INFORMATION m{};
    return VirtualQuery(reinterpret_cast<void*>(to), &m, sizeof m) != 0 && m.State == MEM_COMMIT &&
           (m.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)) != 0;
}
// Tequila puts its jump over whole instructions and fills what is left of them with CC. What
// comes after that has to be the game's, at least three bytes of it, and the jump has to go to
// code outside the game's function.
inline bool runs(uint64_t at) {
    MEMORY_BASIC_INFORMATION m{};
    return VirtualQuery(reinterpret_cast<void*>(at), &m, sizeof m) != 0 && m.State == MEM_COMMIT &&
           (m.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)) != 0;
}
inline bool filled_jump(uint64_t at, const uint8_t* bytes, size_t n) {
    const auto* is = reinterpret_cast<const uint8_t*>(at);
    if (n < 9 || is[0] != 0xE9) return false;
    size_t k = 5;
    while (k < n && is[k] == 0xCC) ++k;
    if (k == 5 || n - k < 3 || std::memcmp(is + k, bytes + k, n - k) != 0) return false;
    int32_t d = 0;
    std::memcpy(&d, is + 1, 4);
    const uint64_t to = at + 5 + static_cast<uint64_t>(static_cast<int64_t>(d));
    uint8_t first[6];
    if ((to >= at && to < at + n) || !get(to, first) || !runs(to)) return false;
    if (first[0] != 0xFF || first[1] != 0x25) return first[0] != 0xCC && first[0] != 0x00;
    std::memcpy(&d, first + 2, 4); // on from there through a pointer
    uint64_t end = 0;
    return get(to + 6 + static_cast<uint64_t>(static_cast<int64_t>(d)), end) && end != at && end != to && runs(end);
}
inline bool same_code(uint64_t at, const uint8_t* bytes, size_t n) {
    if (!readable(at, n)) return false;
    const auto* is = reinterpret_cast<const uint8_t*>(at);
    if (std::memcmp(is, bytes, n) == 0) return true;
    return (n >= 13 && std::memcmp(is + 5, bytes + 5, n - 5) == 0 && lmb_jump(at)) || filled_jump(at, bytes, n);
}

inline std::string hex(const void* bytes, size_t n) {
    std::string out;
    char b[4];
    for (size_t i = 0; i < n; ++i) std::snprintf(b, sizeof b, "%02X", static_cast<const uint8_t*>(bytes)[i]), out += b;
    return out;
}

// Logs a text line by line.
template <class Log> inline void lines(const std::string& s, Log&& log) {
    for (size_t a = 0; a < s.size();) {
        const size_t b = std::min(s.find('\n', a), s.size());
        if (b > a) log(s.substr(a, b - a));
        a = b + 1;
    }
}

// ---- what the game's drawing threads read ----

// The plates to centre, by text (letter_strip::Text::key). The oldest makes room.
constexpr uint32_t kMaxWanted = 32, kMaxSwaps = 32;
inline std::atomic<uint64_t> wanted[kMaxWanted];
inline std::atomic<uint32_t> wanted_count{0};

// A sheet that is ready. Entries never change once counted.
struct Swap {
    uint64_t text = 0, letters = 0, relief = 0;
    uint32_t letters_index = 0, relief_index = 0;
    bool ok = false; // false: this one can't be done, leave the plate alone
};
inline Swap swaps[kMaxSwaps];
inline std::atomic<uint32_t> swap_count{0};

// A wanted plate that is drawn but has no sheet yet. One at a time.
struct Seen {
    uint64_t text = 0, letters = 0, relief = 0, plate_codes = 0;
    uint32_t context = 0;
    uint8_t record[kRecSize]{};
};
inline Seen seen;
inline std::atomic<int> seen_state{0}; // 0 free, 1 being written, 2 ready

inline std::atomic<uint32_t> drawn{0}, held{0}; // plates centred, and left alone because the codes differ
inline std::atomic<uint64_t> held_codes{0};
inline std::atomic<uint32_t> passed{0};    // every plate drawn, and the last one's codes, for the log
inline std::atomic<uint64_t> last_codes{0};
inline Describe* original = nullptr;

// Shows boxes 0 to 7 of the plate's own sheet. The record keeps the codes either in
// order or turned around in each half, so ours are written the way the game's are.
inline bool redraw(uint8_t* record, const uint8_t* codes, const Swap& s) {
    constexpr uint8_t in_order[8] = {0, 1, 2, 3, 4, 5, 6, 7}, turned[8] = {3, 2, 1, 0, 7, 6, 5, 4};
    uint8_t is[8], flipped[8];
    std::memcpy(is, record, 8);
    for (int i = 0; i < 8; ++i) flipped[i] = codes[turned[i]];
    const uint8_t* put = std::memcmp(is, flipped, 8) == 0 ? turned : std::memcmp(is, codes, 8) == 0 ? in_order : nullptr;
    if (put == nullptr) {
        uint64_t c;
        std::memcpy(&c, is, 8);
        held_codes.store(c, std::memory_order_relaxed);
        return false;
    }
    std::memcpy(record, put, 8);
    std::memcpy(record + kRecLetters, &s.letters_index, 4);
    std::memcpy(record + kRecRelief, &s.relief_index, 4);
    return true;
}

inline void detour(void* plate, uint8_t* record) {
    original(plate, record);
    if (plate == nullptr || record == nullptr) return;
    const auto* p = static_cast<const uint8_t*>(plate);
    plate_look::note(p, record);
    text_keeper::see(p + kPlateCodes);
    const uint32_t n = wanted_count.load(std::memory_order_acquire);
    if (n == 0) return;
    uint8_t codes[8];
    std::memcpy(codes, p + kPlateCodes, 8);
    passed.fetch_add(1, std::memory_order_relaxed);
    uint64_t raw;
    std::memcpy(&raw, codes, 8);
    last_codes.store(raw, std::memory_order_relaxed);
    const letter_strip::Text text = letter_strip::trim(codes);
    if (!text.off_centre()) return;
    const uint64_t key = text.key();
    bool ours = false;
    for (uint32_t i = 0; i < n && i < kMaxWanted; ++i) ours = ours || wanted[i].load(std::memory_order_relaxed) == key;
    if (!ours) return;
    uint64_t letters, relief;
    std::memcpy(&letters, p + kPlateLetters, 8);
    std::memcpy(&relief, p + kPlateRelief, 8);
    const uint32_t have = swap_count.load(std::memory_order_acquire);
    for (uint32_t i = 0; i < have; ++i) {
        const Swap& s = swaps[i];
        if (s.text != key || s.letters != letters || s.relief != relief) continue;
        if (s.ok) (redraw(record, codes, s) ? drawn : held).fetch_add(1, std::memory_order_relaxed);
        return;
    }
    int free = 0;
    if (!seen_state.compare_exchange_strong(free, 1, std::memory_order_acquire)) return;
    seen.text = key;
    seen.letters = letters;
    seen.relief = relief;
    std::memcpy(&seen.context, p + kPlateContext, 4);
    std::memcpy(&seen.plate_codes, codes, 8);
    std::memcpy(seen.record, record, kRecSize);
    seen_state.store(2, std::memory_order_release);
}

// ---- the game's own functions ----

struct Sig { uint32_t rva; uint8_t bytes[16]; uint32_t len; };
constexpr Sig kDescribe{0x52E5430, {0x41, 0x57, 0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x85, 0xD2}, 14},
    kCreate{0x34BEB0, {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x68}, 16},
    kLock{0x4B40, {0x41, 0x57, 0x41, 0x56, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x28, 0x8B, 0x69, 0x1C}, 15},
    kUnlock{0x4D9DAB0, {0x48, 0x8B, 0x01, 0xFF, 0x49, 0x10, 0x75, 0x2A, 0x49, 0xB8, 0, 0, 0, 0, 0xFF, 0xFF}, 16},
    kLookup{0x2E7220, {0x56, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x89, 0xD6, 0xE8, 0xC3, 0x08, 0xD5, 0xFF, 0x8B, 0x08}, 15},
    kReady{0x4E3EE00, {0x48, 0x8B, 0x05, 0xC1, 0xD4, 0xA8, 0x04, 0x48, 0x85, 0xC0, 0x0F, 0x94, 0xC2, 0x81, 0xE1}, 15};
constexpr uint64_t kUiLock = 0xAAD44E0, kStore = 0xAB42E88, kStoreType = 0x61CF7C0, kDescriptors = 0xA943AA8;

struct PictureDesc { uint16_t width, height, mips; uint8_t one, format, all, zero, also_one, rest[5]; };
struct PictureSource { const void* pixels; uint64_t size, none[3]; };
static_assert(sizeof(PictureDesc) == 16 && sizeof(PictureSource) == 40);

struct Game {
    uint64_t base = 0;
    uint64_t (*create)(uint64_t, const void*, uint32_t, uint32_t, const void*, uint32_t, uint8_t, void*, uint64_t, void*) = nullptr;
    void (*lock)(void*) = nullptr;
    void (*unlock)(void*) = nullptr;
    uint64_t (*lookup)(uint32_t, uint64_t) = nullptr;
    uint8_t (*ready)(uint32_t) = nullptr;

    // Finds the functions, each checked by its first bytes. The last two only help to
    // check the pictures, so the rest works without them.
    template <class Log> bool bind(uint64_t at, Log&& log) {
        base = at;
        const auto find = [&]<class F>(F& f, const Sig& s) {
            uint8_t is[16]{};
            const bool there = readable(base + s.rva, s.len);
            if (there) std::memcpy(is, reinterpret_cast<void*>(base + s.rva), s.len);
            const bool ok = there && same_code(base + s.rva, s.bytes, s.len);
            if (ok) f = reinterpret_cast<F>(base + s.rva);
            char b[48];
            std::snprintf(b, sizeof b, "the game's code at %07X starts with ", s.rva);
            if (!ok) log(b + hex(is, s.len));
            else if (is[0] == 0xE9) log(b + hex(is, 5) + ", a jump of the runner: fine");
            return ok;
        };
        Describe* describe = nullptr;
        const bool all = find(describe, kDescribe) & find(create, kCreate) & find(lock, kLock) & find(unlock, kUnlock);
        find(lookup, kLookup);
        find(ready, kReady);
        return all;
    }
    // Where a picture is in the graphics card's list.
    bool index(uint64_t picture, uint32_t& out, std::string* about = nullptr) const {
        uint64_t holder = 0, at = 0, start = 0;
        uint8_t entry[32];
        if (picture == 0 || !get(picture + 0x28, holder) || !get(holder + 0x18, at) || !get(base + kDescriptors, start) ||
            start == 0 || at < start || (at - start) % 32 != 0 || (at - start) / 32 >= 1u << 20 || !get(at, entry))
            return false;
        out = static_cast<uint32_t>((at - start) / 32);
        if (about != nullptr) *about = hex(entry, sizeof entry);
        return true;
    }
    bool can_create() const {
        uint64_t type = 0;
        return get(base + kStore, type) && type == base + kStoreType;
    }
    // `pixels` has to stay where it is for good. The game keeps the picture.
    uint64_t make(int w, int h, uint8_t format, const uint8_t* pixels) const {
        const PictureDesc d{static_cast<uint16_t>(w), static_cast<uint16_t>(h), 1, 1, format, 0xFF, 0, 1, {}};
        const PictureSource s{pixels, uint64_t(w) * uint64_t(h) * 4, {}};
        alignas(16) uint8_t extra[0x30]{};
        lock(reinterpret_cast<void*>(base + kUiLock));
        const uint64_t p = create(0, &d, 0, 2, &s, 8, 0, extra, 0, nullptr);
        unlock(reinterpret_cast<void*>(base + kUiLock));
        return p;
    }
};

// ---- making the sheets ----

// The game's letter sheet and its relief, as read from the texture files.
struct Source {
    uint64_t letters = 0, relief = 0;
    CPicture picture[2]{};
    letter_strip::Rows rows;
};

// Runs on its own thread: reading and drawing takes longer than a frame.
struct Job {
    Seen plate;
    std::string starts, folder, note;
    Source source;
    bool read_source = false;
    std::vector<uint8_t>* strip[2]{};
    fresh_size::Size size[2]{}; // of the strips: never the same twice
    std::atomic<bool> done{false};

    letter_strip::Sheet sheet(int i) const {
        return {static_cast<int>(source.picture[i].width), static_cast<int>(source.picture[i].height), source.picture[i].rgba};
    }
    void run() {
        if (read_source) {
            const uint64_t keys[2] = {source.letters, source.relief};
            constexpr uint32_t widest[2] = {1024, 512}; // our sheets hold one size of the letters only, so not finer than needed
            std::vector<char> said(4096);
            letter_sheet_load(starts.data(), starts.size(), keys, widest, source.picture, 2, said.data(), said.size());
            note += said.data();
            if (source.picture[0].rgba == nullptr || source.picture[1].rgba == nullptr) return;
            for (int i = 0; i < 2 && !source.rows.sure; ++i) {
                const letter_strip::Rows rows = letter_strip::measure(sheet(i));
                if (rows.sure || !source.rows.usable) source.rows = rows;
                char b[120];
                std::snprintf(b, sizeof b, "sheet %d: rows %.4f high (measured %.4f)%s, %s\n", i + 1, rows.pitch,
                              rows.measured, rows.upward ? " from the bottom" : "",
                              rows.sure ? "as expected" : rows.usable ? "a guess" : "not as expected");
                note += b;
            }
            for (int i = 0; i < 2; ++i) {
                const std::string f = folder + "sheet-" + std::to_string(i + 1) + ".png";
                letter_sheet_save(f.data(), f.size(), source.picture[i].rgba, source.picture[i].width, source.picture[i].height);
            }
        }
        if (!source.rows.usable) return;
        const letter_strip::Text text = letter_strip::trim(reinterpret_cast<const uint8_t*>(&plate.plate_codes));
        for (int i = 0; i < 2; ++i) {
            const letter_strip::Sheet from = sheet(i);
            size[i] = fresh_size::take(from.width, from.height);
            strip[i] = new std::vector<uint8_t>(fresh_size::resized(letter_strip::make(from, source.rows, text).data(), from.width, from.height, size[i]));
            if (source.picture[i].is_signed) // read as 0..255, the game's is -127..127
                for (uint8_t& v : *strip[i]) v = static_cast<uint8_t>(static_cast<int8_t>((v * 254 + 127) / 255 - 127));
        }
    }
};
inline DWORD WINAPI job_thread(void* p) {
    Job* j = static_cast<Job*>(p);
    try { j->run(); } catch (...) { j->note += "out of memory\n"; }
    j->done.store(true, std::memory_order_release);
    return 0;
}

inline uint8_t picture_format(const CPicture& p) {
    if (p.is_signed) return 0x1F;                                    // RGBA8, signed
    return p.dxgi == 72 || p.dxgi == 78 || p.dxgi == 99 ? 0x1D : 0x1C; // RGBA8, sRGB or plain
}

class Centerer {
public:
    Game game;
    std::string starts, folder; // where to look for the game, and where to save the sheets

    bool hook(const vise::Host& host) {
        const auto s = host.register_hook<Describe>(kDescribe.rva, &detour, &original, &hook_, {kDescribe.bytes, kDescribe.len});
        return s == VISE_OK && original != nullptr;
    }
    void remove(const vise::Host& host) {
        wanted_count.store(0, std::memory_order_release);
        if (vise_handle_valid(hook_)) (void)host.unregister_hook(hook_);
        if (thread_ != nullptr) {
            WaitForSingleObject(thread_, INFINITE);
            CloseHandle(thread_);
        }
        thread_ = nullptr;
        hook_ = {};
    }

    // Centre this plate wherever it is drawn. False when it is centred as it is, or listed.
    static bool want(const std::string& plate) {
        const letter_strip::Text text = codes(plate);
        if (text.length == 0 || text.length % 2 == 0) return false;
        const uint32_t n = wanted_count.load();
        for (uint32_t i = 0; i < n && i < kMaxWanted; ++i)
            if (wanted[i].load() == text.key()) return false;
        wanted[next_++ % kMaxWanted].store(text.key());
        wanted_count.store(n < kMaxWanted ? n + 1 : n, std::memory_order_release);
        return true;
    }
    static letter_strip::Text codes(const std::string& plate) {
        uint8_t c[letter_strip::kBoxes];
        std::memset(c, letter_strip::kBlank, sizeof c);
        for (size_t i = 0; i < plate.size() && i < sizeof c; ++i) c[i] = letter_strip::code_of(plate[i]);
        return letter_strip::trim(c);
    }

    // Once a tick, on the game's script thread. Does at most one slow thing.
    template <class Log> void tick(double now, Log&& log) {
        report(now, log);
        if (full_ || seen_state.load(std::memory_order_acquire) != 2) return;
        if (!job_) {
            start(log);
        } else if (job_->done.load(std::memory_order_acquire)) {
            finish(log);
        }
    }

private:
    vise_handle_t hook_{};
    HANDLE thread_ = nullptr;
    std::unique_ptr<Job> job_;
    std::vector<Source> sources_;
    uint64_t made_[2]{};
    int step_ = 0;
    bool full_ = false;
    uint32_t said_drawn_ = 0, said_held_ = 0, asked_ = 0, drawn_then_ = 0;
    int quiet_ = 0;
    double next_report_ = 0;
    static inline uint32_t next_ = 0;

    template <class Log> void start(Log&& log) {
        job_ = std::make_unique<Job>();
        Job& j = *job_;
        j.plate = seen;
        j.starts = starts;
        j.folder = folder;
        j.read_source = true;
        j.source.letters = seen.letters;
        j.source.relief = seen.relief;
        for (const Source& s : sources_)
            if (s.letters == seen.letters && s.relief == seen.relief) j.source = s, j.read_source = false;
        step_ = 0;
        char b[64];
        std::snprintf(b, sizeof b, ", sheets %016llX and %016llX", static_cast<unsigned long long>(seen.letters),
                      static_cast<unsigned long long>(seen.relief));
        log("off-centre plate drawn: codes " + hex(&seen.plate_codes, 8) + b + ", record " + hex(seen.record, kRecSize));
        thread_ = CreateThread(nullptr, 8 << 20, &job_thread, job_.get(), STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr);
        if (thread_ == nullptr) job_thread(job_.get());
    }

    template <class Log> void finish(Log&& log) {
        Job& j = *job_;
        if (step_ == 0) {
            if (thread_ != nullptr) CloseHandle(thread_);
            thread_ = nullptr;
            lines(j.note, log);
            if (j.read_source) sources_.push_back(j.source);
            compare(log);
            if (j.strip[0] == nullptr || j.strip[1] == nullptr) return publish(false, "the letter sheet couldn't be used", log);
            step_ = 1;
        }
        if (!game.can_create()) return; // the game isn't up yet
        const int i = step_ - 1;
        made_[i] = game.make(j.size[i].width, j.size[i].height, picture_format(j.source.picture[i]), j.strip[i]->data());
        if (made_[i] == 0) return publish(false, "the game refused the new sheet", log);
        if (++step_ <= 2) return; // the other one next tick
        Swap& s = swaps[swap_count.load()];
        std::string about[2];
        if (!game.index(made_[0], s.letters_index, &about[0]) || !game.index(made_[1], s.relief_index, &about[1]))
            return publish(false, "the new sheet has no place in the picture list", log);
        if (crossed_) std::swap(s.letters_index, s.relief_index);
        log("ours: " + about[0] + ", " + about[1]);
        publish(true, "sheet ready at " + std::to_string(s.letters_index) + " and " + std::to_string(s.relief_index) + ", " +
                          std::to_string(j.size[0].width) + " x " + std::to_string(j.size[0].height) + " and " + std::to_string(j.size[1].width) + " x " +
                          std::to_string(j.size[1].height), log);
    }

    // Which of the record's two pictures is the letters and which the relief.
    bool crossed_ = false;
    template <class Log> void compare(Log&& log) {
        const Seen& p = job_->plate;
        uint32_t in_record[2], is[2]{};
        std::memcpy(&in_record[0], p.record + kRecLetters, 4);
        std::memcpy(&in_record[1], p.record + kRecRelief, 4);
        std::string about[2];
        bool found = game.lookup != nullptr && game.ready != nullptr && game.ready(p.context) != 0;
        found = found && game.index(game.lookup(p.context, p.letters), is[0], &about[0]) &&
                game.index(game.lookup(p.context, p.relief), is[1], &about[1]);
        crossed_ = found && is[0] == in_record[1] && is[1] == in_record[0];
        log("the game's: " + std::to_string(in_record[0]) + " and " + std::to_string(in_record[1]) + ", by name " +
            (found ? std::to_string(is[0]) + " and " + std::to_string(is[1]) : "not found") + (crossed_ ? ", crossed" : ""));
        if (found) log("the game's: " + about[0] + ", " + about[1]);
        if (found && job_->strip[0] == nullptr) look(about[0], log);
    }

    // The files didn't do: is the sheet there to read in memory? For a next version.
    template <class Log> static void look(const std::string& entry, Log&& log) {
        uint64_t at = 0; // the first 40 bits of the entry, in units of 256 bytes
        for (int i = 4; i >= 0; --i) at = at << 8 | std::stoul(entry.substr(static_cast<size_t>(i) * 2, 2), nullptr, 16);
        uint8_t first[32];
        log("in memory: " + (get(at << 8, first) ? hex(first, sizeof first) : std::string("not readable")));
    }

    template <class Log> void publish(bool ok, const std::string& why, Log&& log) {
        const uint32_t n = swap_count.load();
        Swap& s = swaps[n];
        s.text = job_->plate.text;
        s.letters = job_->plate.letters;
        s.relief = job_->plate.relief;
        s.ok = ok;
        log((ok ? "centring: " : "not centred: ") + why);
        job_.reset();
        swap_count.store(n + 1, std::memory_order_release);
        full_ = n + 1 == kMaxSwaps; // then the last request stays, so nothing more is asked for
        if (!full_) seen_state.store(0, std::memory_order_release);
    }

    template <class Log> void report(double now, Log&& log) {
        if (now < next_report_) return;
        next_report_ = now + 5;
        const uint32_t d = drawn.load(), h = held.load();
        if (d != 0 && said_drawn_ == 0) log("a plate is drawn centred");
        if (h != said_held_ && (d == said_drawn_ || said_held_ == 0)) {
            const uint64_t c = held_codes.load();
            log("left alone " + std::to_string(h) + " times, as the codes drawn were " + hex(&c, 8));
        }
        said_drawn_ = d;
        said_held_ = h;
        // A plate was added two reports ago and none has been drawn since.
        if (asked_ != next_) {
            asked_ = next_;
            quiet_ = 0;
            drawn_then_ = d + swap_count.load();
        } else if (quiet_ < 3 && ++quiet_ == 2 && drawn_then_ == d + swap_count.load() && seen_state.load() == 0) {
            const uint64_t c = last_codes.load();
            log("none of the plates to centre is in view: " + std::to_string(passed.load()) + " drawn, the last with codes " + hex(&c, 8));
        }
    }
};

} // namespace plate_center
