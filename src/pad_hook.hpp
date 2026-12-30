// Keeps controller and keyboard input from the game while you type a plate.
//
// The game reads its input through GameInput, whatever controller or keyboard
// tool feeds it. This patches the function tables of the readings it gets, the way
// Kerosene does (MIT, ACDevkit/Kerosene). The real state is still seen here, so
// the on-screen keyboard can be used.
//
// While DMVI buys a plate for you (shop_buy.hpp), the game sees the buttons it presses
// instead of nothing.
//
// The patches are only in place while you type. The rest of the time the game's
// tables are exactly as they were.
#pragma once
#include <windows.h>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <string>

// The game's own GameInputCreate. The base is the game's image, not the runner's .exe.
void* find_game_input_create_fn(uint64_t image_base);

namespace pad_hook {

struct Gamepad { uint32_t buttons; float lt, rt, lx, ly, rx, ry; };
static_assert(sizeof(Gamepad) == 28);

// Slots of IGameInput and IGameInputReading, and the kinds of reading.
constexpr int kRelease = 2, kCurrentReading = 4, kKeyCount = 14, kKeyState = 15, kGamepadState = 22;
constexpr uint32_t kKeyboard = 0x10u, kPad = 0x00040000u;
constexpr uint64_t kHoldMs = 80;

using ReadingFn = int32_t(WINAPI*)(void*, uint32_t, void*, void**);
using ReleaseFn = uint32_t(WINAPI*)(void*);
using KeyCountFn = uint32_t(WINAPI*)(void*);
using KeyStateFn = uint32_t(WINAPI*)(void*, uint32_t, void*);
using GamepadFn = bool(WINAPI*)(void*, Gamepad*);

inline std::atomic<bool> blocking{false};
inline std::atomic<uint32_t> pad_reads{0}, key_reads{0}; // answered while blocking, for the log
inline std::atomic<uint32_t> given{0}; // buttons the game sees while blocking, as GameInput has them
inline std::atomic<uint64_t> seen_ms[16]{}; // per XInput button bit: last seen held

// One patched function of one table. Entries are never removed, so a call that is
// still inside ours after the patch is taken out finds its way.
struct Patch {
    std::atomic<void**> table{nullptr};
    std::atomic<void*> theirs{nullptr};
    int slot = 0;
    void* ours = nullptr;
};
constexpr int kMax = 16;
inline Patch patches[kMax];
inline std::atomic<int> patch_count{0};
inline std::atomic<uint32_t> strangers{0}; // calls through a table that isn't ours, for the log

// What ours replaced. A tool can hand the game a copy of a table, made while ours was
// in it: such a call still gets the real function for that slot, never a dead end.
inline void* original(void* self, int slot) {
    void** const table = *static_cast<void***>(self);
    void* any = nullptr;
    for (int i = patch_count.load(std::memory_order_acquire) - 1; i >= 0; --i) {
        const Patch& p = patches[i];
        if (p.slot != slot) continue;
        if (p.table.load(std::memory_order_relaxed) == table) return p.theirs.load(std::memory_order_acquire);
        any = p.theirs.load(std::memory_order_acquire);
    }
    strangers.fetch_add(1, std::memory_order_relaxed);
    return any;
}

// GameInput button bits, in the order of XInput's: up down left right, menu view,
// L3 R3, LB RB, (two unused), A B X Y.
constexpr uint32_t kFromGameInput[16] = {0x40, 0x80, 0x100, 0x200, 0x1, 0x2, 0x1000, 0x2000,
                                         0x400, 0x800, 0, 0, 0x4, 0x8, 0x10, 0x20};

// Who is reading. The buttons DMVI presses in the shop are only for the game. Other mods read
// the same controller here: Kerosene, for one, takes a button its own controller reading
// doesn't have for a key of the keyboard and passes it on. It then came back to DMVI as if the
// player had pressed it, which moved the picked plate, and so the shop, again and again.
struct Reader {
    std::atomic<uintptr_t> from{0}; // return address
    std::atomic<void*> module{nullptr}; // null: reads for the game
    std::atomic<uint32_t> reads{0};
};
constexpr int kReaders = 32;
inline Reader readers[kReaders];
inline std::atomic<int> reader_count{0};
inline std::atomic<uintptr_t> game_from{0}, game_to{0};
inline std::atomic<void*> runner{nullptr}; // the module the game's GameInputCreate is in
inline std::atomic<uint64_t> game_read_ms{0}; // the game's last read, or when blocking began

// The module that code is in. Null for all that reads for the game: the game, the runner
// (Tequila's native mode reads in the game's place), and code in no module, which is a hook
// between the game and us.
inline void* module_at(uintptr_t at) {
    if (at >= game_from.load(std::memory_order_relaxed) && at < game_to.load(std::memory_order_relaxed)) return nullptr;
    void* base = nullptr;
    RtlPcToFileHeader(reinterpret_cast<void*>(at), &base);
    return base == runner.load(std::memory_order_relaxed) || base == GetModuleHandleW(nullptr) ? nullptr : base;
}
inline bool from_game(uintptr_t at) {
    const uint64_t t = GetTickCount64();
    void* module = nullptr;
    const int n = reader_count.load(std::memory_order_acquire);
    int i = 0;
    while (i < n && i < kReaders && readers[i].from.load(std::memory_order_relaxed) != at) ++i;
    if (i < n && i < kReaders) {
        module = readers[i].module.load(std::memory_order_relaxed);
        readers[i].reads.fetch_add(1, std::memory_order_relaxed);
    } else {
        module = module_at(at);
        static std::atomic_flag adding = ATOMIC_FLAG_INIT;
        if (n < kReaders && !adding.test_and_set(std::memory_order_acquire)) {
            const int k = reader_count.load();
            if (k < kReaders) {
                readers[k].from.store(at);
                readers[k].module.store(module);
                readers[k].reads.store(1);
                reader_count.store(k + 1, std::memory_order_release);
            }
            adding.clear(std::memory_order_release);
        }
    }
    if (module == nullptr) {
        game_read_ms.store(t, std::memory_order_relaxed);
        return true;
    }
    // Someone else may do the reading here: nothing has read for the game for a second.
    return t - game_read_ms.load(std::memory_order_relaxed) > 1000;
}
// Which modules read the controller, for the log.
inline std::string who_reads() {
    std::string out;
    for (int i = 0; i < reader_count.load(std::memory_order_acquire); ++i) {
        const uint32_t n = readers[i].reads.exchange(0);
        if (n == 0) continue;
        char path[MAX_PATH]{};
        const char* name = "the game";
        if (void* const m = readers[i].module.load()) {
            GetModuleFileNameA(static_cast<HMODULE>(m), path, MAX_PATH - 1);
            const char* cut = std::strrchr(path, '\\');
            name = cut ? cut + 1 : path;
        }
        out += (out.empty() ? "" : ", ") + std::string(name) + " " + std::to_string(n);
    }
    return out;
}

inline void note(const Gamepad& s) {
    uint32_t b = s.buttons;
    if (s.ly > 0.6f) b |= 0x40;
    if (s.ly < -0.6f) b |= 0x80;
    if (s.lx < -0.6f) b |= 0x100;
    if (s.lx > 0.6f) b |= 0x200;
    const uint64_t t = GetTickCount64();
    for (int i = 0; i < 16; ++i)
        if (b & kFromGameInput[i]) seen_ms[i].store(t, std::memory_order_relaxed);
}

// Several devices can take turns answering, so a button counts as held for a
// moment after it was last seen.
inline uint32_t held() {
    const uint64_t t = GetTickCount64();
    uint32_t b = 0;
    for (int i = 0; i < 16; ++i) {
        const uint64_t at = seen_ms[i].load(std::memory_order_relaxed);
        if (at != 0 && t - at < kHoldMs) b |= 1u << i;
    }
    return b;
}

// Presses one button for the game: long enough for it to be read twice, then let go
// for as long.
class Press {
public:
    void down(uint32_t xinput, double now, double seconds) {
        uint32_t b = 0;
        for (int i = 0; i < 16; ++i)
            if (xinput & (1u << i)) b |= kFromGameInput[i];
        given.store(b);
        state_ = 1;
        until_ = now + seconds;
        mark(now);
    }
    void tick(double now) {
        if (state_ == 0) return;
        const uint32_t n = pad_reads.load(std::memory_order_relaxed);
        if (n != last_) last_ = n, read_at_ = now;
        if (now < until_ || n - from_ < 2) return;
        if (state_ == 2) return stop();
        given.store(0);
        state_ = 2;
        until_ = now + 0.05;
        mark(now);
    }
    void stop() {
        given.store(0);
        state_ = 0;
    }
    bool busy() const { return state_ != 0; }
    bool stuck(double now) const { return state_ != 0 && now - read_at_ > 2; } // the game isn't reading
private:
    void mark(double now) {
        from_ = last_ = pad_reads.load(std::memory_order_relaxed);
        read_at_ = now;
    }
    int state_ = 0;
    uint32_t from_ = 0, last_ = 0;
    double until_ = 0, read_at_ = 0;
};

__attribute__((noinline)) inline bool WINAPI on_gamepad(void* self, Gamepad* out) {
    const auto caller = reinterpret_cast<uintptr_t>(__builtin_return_address(0));
    const auto real = reinterpret_cast<GamepadFn>(original(self, kGamepadState));
    const bool ok = real && real(self, out);
    if (ok && out) {
        note(*out);
        if (blocking.load(std::memory_order_relaxed)) {
            std::memset(out, 0, sizeof *out);
            if (from_game(caller)) {
                pad_reads.fetch_add(1, std::memory_order_relaxed);
                out->buttons = given.load(std::memory_order_relaxed);
            }
        }
    }
    return ok;
}
inline uint32_t WINAPI on_key_count(void* self) {
    const auto real = reinterpret_cast<KeyCountFn>(original(self, kKeyCount));
    if (!real) return 0;
    if (!blocking.load(std::memory_order_relaxed)) return real(self);
    key_reads.fetch_add(1, std::memory_order_relaxed);
    return 0;
}
inline uint32_t WINAPI on_key_state(void* self, uint32_t n, void* out) {
    const auto real = reinterpret_cast<KeyStateFn>(original(self, kKeyState));
    return real && !blocking.load(std::memory_order_relaxed) ? real(self, n, out) : 0u;
}

inline bool runnable(void* p) {
    MEMORY_BASIC_INFORMATION m{};
    return p && VirtualQuery(p, &m, sizeof m) != 0 && m.State == MEM_COMMIT &&
           (m.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)) != 0;
}

inline bool patch(void** table, int slot, void* ours) {
    void* const theirs = table[slot];
    if (theirs == ours) return true;
    if (!runnable(theirs)) return false;
    const int n = patch_count.load();
    int i = 0;
    while (i < n && !(patches[i].table.load() == table && patches[i].slot == slot)) ++i;
    if (i >= kMax) return false;
    DWORD old = 0;
    if (!VirtualProtect(table + slot, sizeof(void*), PAGE_READWRITE, &old)) return false;
    Patch& p = patches[i];
    p.slot = slot;
    p.ours = ours;
    p.table.store(table);
    p.theirs.store(theirs, std::memory_order_release);
    if (i == n) patch_count.store(n + 1, std::memory_order_release); // before the game can call ours
    InterlockedExchangePointer(table + slot, ours);
    VirtualProtect(table + slot, sizeof(void*), old, &old);
    return true;
}

inline void* input = nullptr;

// Asks for the game's input object, once.
inline bool install(uint64_t image_base) {
    if (input) return true;
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(image_base);
    using Create = int32_t(WINAPI*)(void**);
    const auto create = reinterpret_cast<Create>(find_game_input_create_fn(image_base));
    void* made = nullptr;
    if (!create || create(&made) < 0 || !made) return false;
    // The game's own header was read to get here, so it is there.
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(image_base + static_cast<uint32_t>(dos->e_lfanew));
    game_to.store(image_base + nt->OptionalHeader.SizeOfImage);
    game_from.store(image_base);
    void* module = nullptr;
    RtlPcToFileHeader(reinterpret_cast<void*>(create), &module);
    runner.store(module);
    HMODULE pinned = nullptr; // the game may be inside our functions at any time: never unload
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                       reinterpret_cast<LPCWSTR>(&on_gamepad), &pinned);
    input = made; // kept: its tables belong to the module that made it
    return true;
}

// Typing starts: takes one reading of each kind and patches its table.
struct Taken { bool pad, keys; };
inline Taken block() {
    if (!input) return {false, false};
    game_read_ms.store(GetTickCount64());
    blocking.store(true);
    const auto read = reinterpret_cast<ReadingFn>((*static_cast<void***>(input))[kCurrentReading]);
    const auto take = [&](uint32_t kind, auto&& apply) {
        void* r = nullptr;
        if (read(input, kind, nullptr, &r) < 0 || !r) return false;
        void** const table = *static_cast<void***>(r);
        const bool ok = apply(table);
        reinterpret_cast<ReleaseFn>(table[kRelease])(r);
        return ok;
    };
    Taken t{};
    t.pad = take(kPad, [](void** v) { return patch(v, kGamepadState, reinterpret_cast<void*>(&on_gamepad)); });
    t.keys = take(kKeyboard, [](void** v) {
        const bool state = patch(v, kKeyState, reinterpret_cast<void*>(&on_key_state));
        return patch(v, kKeyCount, reinterpret_cast<void*>(&on_key_count)) && state;
    });
    return t;
}

// Typing is over: puts the tables back. False: another tool patched on top of ours,
// which then only passes calls on.
inline bool unblock() {
    given.store(0);
    blocking.store(false);
    bool clean = true;
    for (int i = patch_count.load() - 1; i >= 0; --i) {
        Patch& p = patches[i];
        void** const at = p.table.load() + p.slot;
        if (*at == p.theirs.load()) continue;
        DWORD old = 0;
        if (*at != p.ours || !VirtualProtect(at, sizeof(void*), PAGE_READWRITE, &old)) {
            clean = false;
            continue;
        }
        InterlockedCompareExchangePointer(at, p.theirs.load(), p.ours);
        VirtualProtect(at, sizeof(void*), old, &old);
    }
    return clean;
}

// The controllers Windows has: a PlayStation one, any other one, or none.
enum class Pad { none, other, sony };
inline Pad connected_pad() {
    const HMODULE user = GetModuleHandleW(L"user32.dll");
    using List = UINT(WINAPI*)(RAWINPUTDEVICELIST*, UINT*, UINT);
    using Info = UINT(WINAPI*)(HANDLE, UINT, void*, UINT*);
    const auto list = user ? reinterpret_cast<List>(reinterpret_cast<void*>(GetProcAddress(user, "GetRawInputDeviceList"))) : nullptr;
    const auto info = user ? reinterpret_cast<Info>(reinterpret_cast<void*>(GetProcAddress(user, "GetRawInputDeviceInfoW"))) : nullptr;
    if (!list || !info) return Pad::none;
    RAWINPUTDEVICELIST d[256];
    UINT n = 256;
    const UINT got = list(d, &n, sizeof d[0]);
    if (got == static_cast<UINT>(-1)) return Pad::none;
    Pad found = Pad::none;
    for (UINT i = 0; i < got; ++i) {
        RID_DEVICE_INFO x{};
        x.cbSize = sizeof x;
        UINT size = sizeof x;
        if (d[i].dwType != RIM_TYPEHID || info(d[i].hDevice, RIDI_DEVICEINFO, &x, &size) == static_cast<UINT>(-1) ||
            x.hid.usUsagePage != 1 || (x.hid.usUsage != 5 && x.hid.usUsage != 4))
            continue;
        if (x.hid.dwVendorId == 0x054C) return Pad::sony;
        if (x.hid.usUsage == 5) found = Pad::other; // 4 is a joystick or wheel: no Y to press
    }
    return found;
}
// Asking Windows takes about 20 ms, a stutter if the game has to wait for it. So this looks
// on a thread of its own and tells what it found last.
class PadWatch {
public:
    // Once a tick. `again`: it is time for another look.
    void tick(bool again) {
        if (thread_ != nullptr && WaitForSingleObject(thread_, 0) == WAIT_OBJECT_0) {
            CloseHandle(thread_);
            thread_ = nullptr;
            known_ = true;
        }
        if (thread_ == nullptr && again) thread_ = CreateThread(nullptr, 0, &look, this, 0, nullptr);
    }
    bool known() const { return known_; }
    bool busy() const { return thread_ != nullptr; }
    Pad pad() const { return found_.load(); }
    void stop() {
        if (thread_ == nullptr) return;
        WaitForSingleObject(thread_, INFINITE);
        CloseHandle(thread_);
        thread_ = nullptr;
    }

private:
    static DWORD WINAPI look(void* self) {
        static_cast<PadWatch*>(self)->found_.store(connected_pad());
        return 0;
    }
    std::atomic<Pad> found_{Pad::none};
    HANDLE thread_ = nullptr;
    bool known_ = false;
};

} // namespace pad_hook
