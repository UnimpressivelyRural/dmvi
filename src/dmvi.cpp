// DMVI (custom plates), the plugin. Works with dmvi.luau.
//
// Knows when the plate style page is open, opens the keyboard on Y / Triangle,
// keeps the shop from seeing the buttons while you type, writes the plate, has plates
// with an odd number of letters drawn centred, and finds out what the plate looks like.
// A plate the shop sells is bought there, by pressing the shop's own buttons (shop_buy.hpp).
// Only the plates that no shop sells (extra_plates.hpp) are put on the car by DMVI itself.
#include <vise.hpp>
#include <vise_game.hpp>
#include <vise_builtins.hpp>
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "tracer_api.h"
#include "plate_page.hpp"
#include "pad_hook.hpp"
#include "engine_pad.hpp"
#include "plate_center.hpp"
#include "plate_look.hpp"
#include "plate_counter.hpp"
#include "game_hints.hpp"
#include "shop_buy.hpp"
#include "wallet.hpp"
#include "extra_plates.hpp"
#include "part_book.hpp"
#include "text_keeper.hpp"
#include "report.hpp"
#include "plate_sides.hpp"
#include <chrono>
#include <string>
#include <tuple>
#include <array>
#include <map>
#include <cstdlib>
#include <utility>
#include <string_view>
#include <vector>

namespace {

constexpr uint64_t kItemsForSlot = 0x0E0FD900737C79F8ull, kItemsOnVehicle = 0xA94B764BC661FD57ull,
                   kShopExit = 0xD7E9B1D714DD08B9ull;
constexpr uint32_t kYButtons[] = {0xD596CFB0u, 0x771D6E13u, 0x7C0162C0u};
constexpr char kVersion[] = "1.0.0-beta.4";
constexpr uint32_t kRing = 4096;
constexpr uint16_t kAllButtons = 0xFFFF;

struct RawPad { uint32_t packet; uint16_t buttons; uint8_t lt, rt; int16_t lx, ly, rx, ry; };
static_assert(sizeof(RawPad) == 16);

struct State {
    vise::Host host{nullptr};
    vise_handle_t tick{}, typing{}, done{}, keyed{}, picks{}, cancels{};
    vise_native_tracer_api_v1 tracer{};
    bool tracing = false, y_down = true, masked = false;
    uint64_t seen = 0;
    double typing_until = -1, mask_since = 0;
    uint32_t sent_buttons = 0;
    bool key = false;
    pad_hook::Pad pad = pad_hook::Pad::none;
    pad_hook::PadWatch pads;
    double pad_checked = -10;
    bool pad_told = false;
    bool said_hook = false;
    engine_pad::Hooks engine; // for runners without GameInput
    uint64_t image_base = 0;
    HANDLE file = INVALID_HANDLE_VALUE;
    uint32_t pad_was = 0, keys_was = 0;
    void(WINAPI* block_keys)(uint32_t) = nullptr;
    vise::NativeHandle vehicle{};
    PlatePage page;
    std::string apply;
    plate_center::Centerer center;
    plate_counter::Counter counter;
    int apply_style = -1, picked = -1, apply_side = -1;
    // Putting the same plate on once more, so that it goes on the front, the back or both.
    struct Turn {
        vise::NativeHandle car{};
        uint32_t plate = 0;
        int side = -1, step = 0, tries = 0;
        double at = 0;
        std::string text;
    } turn;
    // The plate's holder, put on once more after its plate.
    struct Holder {
        vise::NativeHandle car{};
        uint32_t item = 0, was = 0; // to put on, 0 for none; the one before
        int step = 0, tries = 0;
        double at = 0;
        bool busy = false;
    } holder;
    bool shop_holder = false;              // the shop's own option was used since
    double hold_at = 0;                    // after saving: time to see to the holder
    uint32_t buy_had = 0;                  // the mount before
    bool buy_own = false;                  // only the mount or the side is bought, for the plate you have
    int apply_holder = -1, buy_holder = -1; // as chosen on DMVI's screen
    struct Again { vise::NativeHandle car; std::string text; double from, at; int step; };
    std::vector<Again> again;         // texts to write once more
    bool wrote = false;               // on this visit
    int picked_side = -1, look_side = -1; // for the style in the middle of the screen
    bool look_again = false; // the shop has to put it on once more
    bool in_shop = false;    // the plate page was open, and the car hasn't left since
    int buy_side = -1; // of the plate that is being bought or put on
    bool show_styles = false;
    game_hints::Hints hints;
    int over = 0; // ticks since the script last said that you are typing
    // Buying a style.
    shop_buy::Buyer buyer;
    pad_hook::Press press;
    // Leading the shop along while a style is looked at.
    bool held_back = false;    // the player's controller doesn't reach the game now
    uint32_t look_at = 0;      // the style in the middle of the screen
    double looked_at = 0;      // since when
    bool let = false, lost = false; // the script leaves the game's controls on; the shop couldn't be led
    int let_ticks = 0, heard = 0;   // ticks since the script was told of a purchase
    double after_until = -1;        // the shop is still busy with one
    int64_t bought_money = -1;
    std::string buy_text;
    uint32_t mine = 0;         // the plate that is the player's, not one the shop shows on the car
    int mine_told = -2;
    bool cancel = false, shut_meanwhile = false;
    uint64_t status_at = 0;    // the shop's word under the plates
    uint32_t status = 0, worn = 0;
    double status_looked = -10, steady_since = 0;
    int status_tries = 0;
    bool status_works = false; // it has said "Applied" at least once
    std::string check_text;    // the plate after a purchase, looked at again a few times
    double check_at = 0;
    int check_left = 0;
    double tidy_at = -1;
    // Putting on a plate that no shop sells.
    uint32_t fit = 0, fit_was = 0; // on its way, and what was on the car before
    double fit_until = 0;
    bool put_on = false; // one was, since the page opened
    uint32_t keep = 0, keep_from = 0; // the one that stays on, though the shop puts its own back
    int64_t keep_money = -1;
    int keep_left = 0;
    double keep_at = 0;
    std::string shop_text;            // what the car said when the page opened
    uint32_t shop_plate = 0;          // the one the shop itself has for this car
    double keep_until = -1, keep_slow = 0; // after the page closed
    int keep_puts = 0;
    // What the game draws after that, which can still be the shop's plate.
    double show_at = -1;
    uint32_t show_times = 0;
    int show_step = 0, show_puts = 0;
    double show_turn = -1; // until then the shop's is on for a moment
    double keep_open = -1;            // until then the shop may put its own back because the page opened
    double keep_sure = 0;             // until then whatever the shop puts on isn't what you chose
    text_keeper::Keeper keeper;       // what you wrote on which car
    std::string text;                 // the car's plate, as last read or written
    uint32_t text_for = 0;            // the style it was last read for
    double moved_at = -1;             // the page closed: which plate has the car now?
    int(WINAPI* parts_of)(vise::NativeHandle, uint32_t*, int) = nullptr; // ViceHook's
    double look_checked = -10;
    std::vector<std::string> centred; // plates to centre, oldest first; kept in a file
    std::wstring folder;              // the plugin's, with a slash at the end
    uint64_t vise_read = 0;           // of VISE's log, for the report
    double vise_at = 3;
    int vise_lines = 0;
    bool page_moved = false, look_at_plate = false, hook_tried = false, hooked = false;
    std::vector<vise_native_trace_event_v1> events;
    void(WINAPI* set_mask)(uint16_t) = nullptr;
    DWORD(WINAPI* raw_state)(DWORD, void*) = nullptr;
    std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
};
State* g = nullptr;

double now() { return std::chrono::duration<double>(std::chrono::steady_clock::now() - g->start).count(); }

std::string utf8(const std::wstring& w) {
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(static_cast<size_t>(n > 0 ? n : 0), 0);
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}

void line(const std::string& s);
std::string read_file(const wchar_t* name, size_t most = 64 << 10);
void put(const std::string& s) {
    if (g->file == INVALID_HANDLE_VALUE) return;
    DWORD done = 0;
    WriteFile(g->file, s.data(), static_cast<DWORD>(s.size()), &done, nullptr);
}
// The mod's own log, next to the plugin: dmvi-report.txt, with the last sessions in it.
void open_file() {
    HMODULE self = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&open_file), &self);
    wchar_t path[MAX_PATH]{};
    const DWORD n = GetModuleFileNameW(self, path, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return;
    g->folder.assign(path, n);
    g->folder.resize(g->folder.find_last_of(L"\\/") + 1);
    DeleteFileW((g->folder + L"dmvi-log.txt").c_str()); // from the versions before
    const std::string before = report::keep(read_file(L"dmvi-report.txt", 1 << 20));
    const std::wstring p = g->folder + L"dmvi-report.txt";
    g->file = CreateFileW(p.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    SYSTEMTIME at{};
    GetLocalTime(&at);
    char b[80];
    std::snprintf(b, sizeof b, "%s, %04d-%02d-%02d %02d:%02d ========\r\n", kVersion, at.wYear, at.wMonth, at.wDay, at.wHour, at.wMinute);
    put(report::head() + before + std::string(report::kStart) + b);
}
void line(const std::string& s) {
    char at[24];
    std::snprintf(at, sizeof at, "%8.2f ", now());
    put(at + report::no_names(s) + "\r\n");
}
// The other plugins and scripts, for a report.
void log_mods() {
    for (const auto& [where, kind] : {std::pair{L"", L"*.asi"}, std::pair{L"..\\scripts\\", L"*.luau"}}) {
        std::string all;
        WIN32_FIND_DATAW f{};
        const HANDLE h = FindFirstFileW((g->folder + where + kind).c_str(), &f);
        if (h == INVALID_HANDLE_VALUE) continue;
        do {
            SYSTEMTIME t{};
            char b[24];
            FileTimeToSystemTime(&f.ftLastWriteTime, &t);
            std::snprintf(b, sizeof b, " (%02d-%02d)", t.wMonth, t.wDay);
            all += (all.empty() ? " " : ", ") + utf8(f.cFileName) + b;
        } while (all.size() < 4000 && FindNextFileW(h, &f));
        FindClose(h);
        line((where[0] ? "scripts:" : "plugins:") + all);
    }
}
// What VISE's log says about problems goes in the report too, a piece at a time.
void follow_vise_log(double t) {
    if (t < g->vise_at || g->vise_lines >= 300) return;
    g->vise_at = t + 2;
    const HANDLE f = CreateFileW((g->folder + L"..\\vise.log").c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                 nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) {
        g->vise_at = t + 60;
        return;
    }
    LARGE_INTEGER to{};
    to.QuadPart = static_cast<LONGLONG>(g->vise_read);
    std::string b(32 << 10, 0);
    DWORD n = 0;
    if (!SetFilePointerEx(f, to, nullptr, FILE_BEGIN) || !ReadFile(f, b.data(), static_cast<DWORD>(b.size()), &n, nullptr)) n = 0;
    CloseHandle(f);
    b.resize(n);
    const auto end = b.rfind('\n');
    if (end == b.npos) {
        if (n == 32 << 10) g->vise_read += n; // one endless line
        return;
    }
    if (n == 32 << 10) g->vise_at = t + 0.2;
    g->vise_read += end + 1;
    for (std::string_view s = std::string_view(b).substr(0, end + 1); !s.empty() && g->vise_lines < 300;) {
        const auto e = s.find('\n');
        std::string_view one = s.substr(0, e);
        if (!one.empty() && one.back() == '\r') one.remove_suffix(1);
        if (report::wanted(one)) line("vise.log: " + std::string(one.substr(0, 400))), ++g->vise_lines;
        s.remove_prefix(e + 1);
    }
}
void say(const std::string& s) {
    g->host.log(VISE_LOG_INFO, "dmvi: " + s);
    line(s);
}
void send(std::string_view name, const std::string& json) { (void)g->host.emit_event(name, json, VISE_EVENT_EMIT_EXCLUDE_SELF); }

// Letters, digits and spaces only: the plate lettering shows nothing for the rest.
std::string clean(std::string_view in) {
    std::string out;
    for (char c : in) {
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 32);
        if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == ' ') out += c;
    }
    const auto a = out.find_first_not_of(' ');
    if (a == std::string::npos) return {};
    out = out.substr(a, out.find_last_not_of(' ') - a + 1);
    return out.substr(0, 8);
}

// ---- plates with an odd number of letters ----

// dmvi-centred.txt: one plate per line, so they are centred from the start
// of the game on.
std::string read_file(const wchar_t* name, size_t most) {
    const HANDLE f = CreateFileW((g->folder + name).c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return {};
    std::string b(most, 0);
    DWORD n = 0;
    if (!ReadFile(f, b.data(), static_cast<DWORD>(b.size()), &n, nullptr)) n = 0;
    CloseHandle(f);
    b.resize(n);
    return b;
}
void write_file(const wchar_t* name, const std::string& all) {
    const HANDLE f = CreateFileW((g->folder + name).c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return;
    DWORD done = 0;
    WriteFile(f, all.data(), static_cast<DWORD>(all.size()), &done, nullptr);
    CloseHandle(f);
}
void read_centred() {
    const std::string all = read_file(L"dmvi-centred.txt");
    for (std::string_view s = all; !s.empty();) {
        const auto e = s.find('\n');
        const std::string plate = clean(s.substr(0, e));
        if (plate_center::Centerer::want(plate)) g->centred.push_back(plate);
        s.remove_prefix(e == s.npos ? s.size() : e + 1);
    }
}
void centre(const std::string& plate) {
    if (!plate_center::Centerer::want(plate)) return;
    line("to centre: " + plate);
    g->centred.push_back(plate);
    if (g->centred.size() > plate_center::kMaxWanted) g->centred.erase(g->centred.begin());
    std::string all;
    for (const auto& p : g->centred) all += p + "\r\n";
    write_file(L"dmvi-centred.txt", all);
}

// Follows the plates the game draws, from the first time there is a reason to.
bool follow_plates() {
    if (g->hook_tried) return g->hooked;
    g->hook_tried = true;
    wchar_t exe[MAX_PATH]{};
    const std::wstring runner(exe, GetModuleFileNameW(nullptr, exe, MAX_PATH));
    const std::wstring pictures = g->folder + L"dmvi-pictures\\";
    CreateDirectoryW(pictures.c_str(), nullptr);
    g->center.folder = g->counter.folder = utf8(pictures);
    g->center.starts = g->counter.starts = utf8(g->folder) + "\n" + utf8(runner) + "\n";
    const bool known = g->image_base != 0 && g->center.game.bind(g->image_base, line);
    g->hooked = known && g->center.hook(g->host);
    say(g->hooked ? "the game's plate drawing is followed"
                  : known ? "VISE wouldn't let the plate drawing be followed: no centring"
                          : "the game's plate drawing isn't as expected: no centring");
    return g->hooked;
}
void draw_centred(double t) {
    if (!g->centred.empty() && follow_plates()) g->center.tick(t, line);
}

// The keyboard is open: the script says so every tick, so a script that stops
// can't leave the buttons switched off.
void VISE_CALL on_typing(void*, vise_str_view_t, vise_str_view_t) {
    if (g) g->typing_until = now() + 0.4;
}

// The keyboard key for "Edit Text" was pressed (the script watches it).
void VISE_CALL on_key(void*, vise_str_view_t, vise_str_view_t) {
    if (g) g->key = true;
}

int number(std::string_view json, std::string_view name, int otherwise) {
    const auto k = json.find("\"" + std::string(name) + "\":");
    if (k == json.npos) return otherwise;
    return std::atoi(std::string(json.substr(k + name.size() + 3, 12)).c_str());
}
void VISE_CALL on_cancel(void*, vise_str_view_t, vise_str_view_t) {
    if (g) g->cancel = true;
}
// The style in the middle of the screen changed.
void VISE_CALL on_pick(void*, vise_str_view_t, vise_str_view_t p) {
    try {
        if (g && p.data) g->picked = number({p.data, p.len}, "i", -1), g->picked_side = number({p.data, p.len}, "side", -1);
    } catch (...) {}
}

void VISE_CALL on_done(void*, vise_str_view_t, vise_str_view_t p) {
    try {
        if (!g || !p.data) return;
        const std::string_view s(p.data, p.len);
        const auto k = s.find("\"text\"");
        const auto a = k == s.npos ? k : s.find('"', k + 6);
        const auto b = a == s.npos ? a : s.find('"', a + 1);
        if (b != s.npos) g->apply = clean(s.substr(a + 1, b - a - 1)), g->apply_style = number(s, "i", -1), g->apply_side = number(s, "side", -1), g->apply_holder = number(s, "mount", -1);
    } catch (...) {}
}

const char* pad_name() {
    return g->pad == pad_hook::Pad::sony ? "playstation" : g->pad == pad_hook::Pad::other ? "other" : "none";
}
// Goes up when the plugin and the script change what they tell each other. The script has
// the same number, and says so when they differ: a changed script is read while the game
// runs, a plugin only when it starts.
constexpr int kPair = 14;
void send_page() {
    send("dmvi:page", std::string("{\"open\":") + (g->page.open ? "true" : "false") + ",\"pad\":\"" + pad_name() + "\",\"pair\":" + std::to_string(kPair) + "}");
}
// Which controller is there, looked up once early on and then each second on the page, so
// plugging one in or out changes the button shown.
void watch_pad(double t) {
    const bool look = g->page.open ? t - g->pad_checked >= 1.0 : g->pad_checked < 0 && t > 5.0;
    if (look && !g->pads.busy()) g->pad_checked = t;
    g->pads.tick(look);
    if (!g->page.open || !g->pads.known()) return;
    const auto was = std::exchange(g->pad, g->pads.pad());
    if (g->pad == was && std::exchange(g->pad_told, true)) return;
    g->pad_told = true;
    line(std::string("controller: ") + pad_name());
    send_page();
}

// Asks for the game's input early on, as Kerosene does, but changes nothing yet.
void find_controls(double t) {
    if (g->said_hook || t < 5.0) return;
    g->said_hook = true;
    if (pad_hook::install(g->image_base)) return say("the game's input is found");
    // Hooked once a plate page is open, not before.
    say(g->engine.look(g->image_base, line) ? "the runner reads the controller itself, DMVI follows it there"
                                            : "the game's input wasn't found, so the shop may react while you type");
}

void read_shop(double t) {
    vise_native_trace_stats_v1 st{};
    g->tracer.stats(g->tracer.ctx, &st);
    if (st.recorded_events > g->seen) {
        const uint64_t fresh = st.recorded_events - g->seen;
        const uint32_t n = g->tracer.snapshot_recent(g->tracer.ctx, g->events.data(),
                                                     static_cast<uint32_t>(fresh < kRing ? fresh : kRing));
        for (uint32_t i = 0; i < n; ++i) {
            const auto& e = g->events[i];
            if (e.seq <= g->seen) continue;
            g->seen = e.seq;
            if (e.hash == kItemsForSlot) {
                const auto slot = static_cast<uint32_t>(e.args[2]);
                g->page.slot_query(slot);
                if (slot == PlatePage::kStyle) g->vehicle = {e.args[0], e.args[1]};
            } else if (e.hash == kItemsOnVehicle) g->page.vehicle_query();
            else if (e.hash == kShopExit) g->page.shop_exit();
        }
    }
    const bool changed = g->page.end_tick(t);
    // Buying makes the shop ask about other things too, which looks like leaving the page.
    if (changed && !g->page.open && (g->buyer.busy() || t < g->after_until)) {
        g->page.open = g->shut_meanwhile = true;
        return;
    }
    if (changed) {
        say(g->page.open ? "plate page open" : "plate page closed");
        if (g->page.open) g->in_shop = true;
        g->look_at_plate = g->page.open;
        g->page_moved = true;
        send_page();
    }
}

// Slow: VISE looks up each piece of memory first, which takes about 19 ms in the game.
std::string text_on(vise::NativeHandle car) {
    char text[16]{};
    (void)vise::vehicle::get_plate_text(g->host, car, text, sizeof text);
    text[15] = 0;
    return clean(text);
}
std::string plate_text() { return g->text = text_on(g->vehicle); }

// Notes what holds up the game, for the log.
struct Lap {
    const char* what;
    std::chrono::steady_clock::time_point from = std::chrono::steady_clock::now();
    ~Lap() {
        static int left = 60;
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count();
        static const char* last = nullptr;
        static double said = -10;
        if (ms < 6 || left == 0 || (what == last && now() - said < 2)) return;
        --left;
        last = what;
        said = now();
        char b[80];
        std::snprintf(b, sizeof b, "slow: %s, %.0f ms", what, ms);
        line(b);
    }
};

// The car on the plate page, for looking at its plate style.
struct ShopCar final : plate_counter::Game {
    vise::game::NativeInvoker inv{g->host};
    uint32_t current() override {
        return inv.call<uint32_t>(vise::natives::VEHICLE::_GET_CURRENT_MOD_ITEM_IN_SLOT_ON_VEHICLE, g->vehicle, plate_styles::kSlot);
    }
    // Swaps plates the way the game's scripts do. Its calls leave some parts alone, so the
    // two are opened up for them first.
    void put(uint32_t old, uint32_t item) { put(old, item, g->vehicle); }
    void put(uint32_t old, uint32_t item, vise::NativeHandle on) {
        const part_book::Book::Allow allow(g->counter.book, {old, item});
        if (old != 0) (void)inv.invoke_void(vise::natives::VEHICLE::_REMOVE_MOD_ITEM_FROM_VEHICLE, on, old);
        if (item != 0) (void)inv.invoke_void(vise::natives::VEHICLE::_ADD_MOD_ITEM_TO_VEHICLE, on, item, false);
    }
    // Whether it takes the small plates. The one it has tells, else its model.
    bool bike(uint32_t worn) {
        const int size = extra_plates::bike_size(worn, g->counter.is_plate(worn));
        if (size >= 0) return size == 1;
        const auto model = inv.call<uint64_t>(vise::natives::ENTITY::GET_ENTITY_MODEL, g->vehicle);
        return inv.call<bool>(vise::natives::VEHICLE::IS_THIS_MODEL_A_BIKE, model);
    }
    uint32_t slot_of(uint32_t item) override { return inv.call<uint32_t>(vise::natives::VEHICLE::_GET_VEHICLE_MOD_ITEM_SLOT, item); }
    uint32_t category_of(uint32_t item) override {
        return inv.call<uint32_t>(vise::natives::VEHICLE::_GET_VEHICLE_MOD_CATEGORY_FROM_ITEM, item);
    }
    bool there() {
        const vise::game::Vehicle v(inv, g->vehicle);
        return v.valid() && v.exists();
    }
};

uint64_t model_of(vise::NativeHandle car);
void save_cars();
void look_drawn(double t);
std::string item_name(uint32_t item);
bool same_plate(uint32_t a, uint32_t b);
void set_side(uint32_t plate, int side);
void run_counter(double t) {
    // The list and its pictures are there without it too: only centring needs it.
    (void)follow_plates();
    if (!g->show_styles) return;
    if (t - g->look_checked > 0.5) {
        g->look_checked = t;
        std::array<uint8_t, letter_strip::kBoxes> codes;
        codes.fill(letter_strip::kBlank);
        // DMVI knows what the plate says. Only to learn a style's pictures it makes sure, once.
        if (g->counter.unknown_here() && ShopCar().current() != g->text_for) g->text_for = ShopCar().current(), (void)plate_text();
        const std::string& text = g->text;
        for (size_t i = 0; i < text.size() && i < codes.size(); ++i) codes[i] = letter_strip::code_of(text[i]);
        plate_look::Looks::watch(codes);
    }
    if (g->picked >= 0) {
        g->counter.pick(g->picked);
        g->look_at = g->counter.chosen_item(g->picked);
        g->looked_at = t;
        // Told before the shop puts it on, so it goes on right the first time.
        g->look_side = g->picked_side;
        const int side = g->look_side >= 0 ? g->look_side : g->keeper.side_of(model_of(g->vehicle), g->look_at);
        if (g->look_at != 0 && g->counter.place(g->look_at).group >= 0) set_side(g->look_at, side);
        g->look_again = g->look_side >= 0;
    }
    g->picked = -1;
    ShopCar car;
    g->counter.tick(t, car, t < g->typing_until);
}

// ---- buying a style ----

// The word under the plates, "Applied" or "Not owned": where it is on a 3840 x 2160 screen,
// and the game's number for "Applied". Seen in the game (1.0.2.1).
constexpr float kStatusX = 144, kStatusY = 2031;
constexpr uint32_t kApplied = 0x638A4C19;

void tell_mine() {
    const int i = g->counter.find(g->mine);
    if (i == g->mine_told) return;
    g->mine_told = i;
    send("dmvi:mine", "{\"i\":" + std::to_string(i) + "}");
}
// What the shop says about the plate that is looked at, and so which one is the player's.
void watch_status(double t) {
    ShopCar car;
    const uint32_t worn = car.current();
    uint32_t status = g->hints.words(g->status_at, kStatusX, kStatusY);
    if (status == 0) {
        g->status_at = 0;
        if (t - g->status_looked > 0.5 && g->status_tries < 8) {
            g->status_looked = t;
            ++g->status_tries;
            g->status_at = g->hints.words_at(kStatusX, kStatusY);
            status = g->hints.words(g->status_at, kStatusX, kStatusY);
        }
    }
    if (status != g->status) {
        char b[60];
        std::snprintf(b, sizeof b, "the shop's word: %08X%s", status, status == kApplied ? " (applied)" : "");
        line(b);
    }
    if (worn != g->worn || status != g->status) g->steady_since = t;
    g->worn = worn;
    g->status = status;
    g->status_works = g->status_works || status == kApplied;
    // The word changes at once, the plate on the car a moment later: both have to rest.
    if (!g->buyer.busy() && g->keep == 0 && worn != 0 && t - g->steady_since > 1.0 && g->status_works && status != 0) {
        if (status == kApplied) g->mine = worn;
        else if (g->mine == worn) g->mine = 0;
    }
    tell_mine();
}

// ---- front, back or both ----

void remember_side(uint32_t plate, int side) {
    if (g->keeper.side(model_of(g->vehicle), plate, side)) save_cars();
}
const char* side_name(int side) { return side == 0 ? "front and back" : side == 1 ? "front" : side == 2 ? "back" : "as the game has it"; }
// The shop puts on either of a plate's two parts.
bool sided(uint32_t plate, int side) {
    if (side < 0 || !plate_sides::works()) return true;
    const uint32_t on = ShopCar().current();
    return plate_sides::is(g->vehicle, g->counter.find(on) >= 0 && g->counter.find(on) == g->counter.find(plate) ? on : plate, side);
}
void set_side(uint32_t plate, int side) {
    if (!plate_sides::works()) return;
    for (uint32_t p : g->counter.twins(plate))
        if (!plate_sides::set(g->vehicle, p, side) && side >= 0) line("this car can't be told where the plate goes");
}
// With a plate on both ends, one of them can still be loading when the text is written. It
// then shows the old text, though the car says the new one. So the text is written again a
// few times: the game gives it to every piece that is there by then.
constexpr double kAgain[] = {1.2, 3, 6};
void say_again(vise::NativeHandle car, const std::string& text) {
    std::erase_if(g->again, [&](const auto& a) { return a.car == car; });
    if (g->again.size() < 8) g->again.push_back({car, text, now(), now() + kAgain[0], 0});
}
void write_again(double t) {
    if (g->fit != 0 || g->turn.plate != 0 || g->holder.busy || g->buyer.paying()) return;
    const auto a = std::find_if(g->again.begin(), g->again.end(), [&](const auto& x) { return t >= x.at; });
    if (a == g->again.end()) return;
    const vise::game::NativeInvoker inv(g->host);
    const vise::game::Vehicle v(inv, a->car);
    const bool there = v.valid() && v.exists();
    if (there) (void)vise::vehicle::set_plate_text(g->host, a->car, a->text.c_str());
    if (!there || ++a->step >= static_cast<int>(std::size(kAgain))) g->again.erase(a);
    else a->at = std::max(t + 0.5, a->from + kAgain[a->step]);
}
// The game only chooses the pieces when a plate goes on. So another plate goes on for a moment
// and then this one again. Never no plate at all, and never while you are in the shop with a
// plate of its own: the shop writes down what it sees, and keeps that.
constexpr uint32_t kBetween[2] = {0xF6F10845, 0x6FC679EE}; // Leonida Oranges, Leonida Flamingo
uint32_t between(uint32_t plate) { return kBetween[plate == kBetween[0]]; }
void turn_to(double t, vise::NativeHandle car, uint32_t plate, const std::string& text, int side) {
    if (plate == 0 || side < 0 || !plate_sides::works()) return;
    if (plate_sides::is(car, plate, side)) return;
    if (!plate_sides::set(car, plate, side)) return line("this car can't be told where the plate goes");
    g->turn = {car, plate, side, 0, 0, t, text};
    line("the plate goes on again: " + item_name(plate) + ", " + side_name(side));
}
void turn_plate(double t) {
    auto& u = g->turn;
    if (u.plate == 0 || t < u.at) return;
    ShopCar car;
    const vise::game::Vehicle v(car.inv, u.car);
    if (!v.valid() || !v.exists()) return void(u.plate = 0);
    const uint32_t on = car.inv.call<uint32_t>(vise::natives::VEHICLE::_GET_CURRENT_MOD_ITEM_IN_SLOT_ON_VEHICLE, u.car, plate_styles::kSlot);
    if (u.step == 0) {
        car.put(u.plate, between(u.plate), u.car);
        u.step = 1, u.at = t + 0.05, u.tries = 0;
    } else if (u.step == 1) {
        if (on == u.plate && ++u.tries < 20) return void(u.at = t + 0.05);
        car.put(on == u.plate ? 0 : on, u.plate, u.car);
        u.step = 2, u.at = t + 0.1, u.tries = 0;
    } else if (u.step == 2) {
        const bool done = plate_sides::is(u.car, u.plate, u.side);
        if ((on != u.plate || !done) && ++u.tries < 20) return void(u.at = t + 0.1);
        line("the plate is " + item_name(on) + ", " + (done ? side_name(u.side) : "not put on again by the game (" + plate_sides::seen(u.car) + ")"));
        if (on != u.plate) car.put(on, u.plate, u.car);
        u.step = 3, u.tries = 0;
    } else {
        const auto ok = vise::vehicle::set_plate_text(g->host, u.car, u.text.c_str());
        if ((!ok || !*ok) && ++u.tries < 20) return void(u.at = t + 0.1);
        if (!ok || !*ok) line("the game refused the text after that");
        else say_again(u.car, u.text);
        if (u.car == g->vehicle && g->page.open) g->check_text = u.text, g->check_at = t + 0.5, g->check_left = 3;
        u.plate = 0;
    }
}

// ---- the plate's holder, which the shop calls plate mount ----

// The slot takes frames and mounts of many kinds. The shop's own "off" is one too: "Basic Plate
// Mount", for cars and for motorcycles, which has nothing around the plate. The others count as
// on. kHolders are for a car that isn't known to have had one: "Basic Plate Frame", as the game
// itself puts on cars, and the other one of that name, which should be the one for motorcycles.
constexpr uint32_t kHolders[] = {0xFAE7257C, 0xB7494FF0}, kBare[] = {0x00D34C67, 0xFF32A607};
bool is_holder(uint32_t item) { return item != 0 && item != kBare[0] && item != kBare[1]; }
uint32_t in_slot(vise::NativeHandle car, uint32_t slot) {
    return vise::game::NativeInvoker(g->host).call<uint32_t>(vise::natives::VEHICLE::_GET_CURRENT_MOD_ITEM_IN_SLOT_ON_VEHICLE, car, slot);
}
// had: the one that was there before.
void remember_holder(uint32_t plate, int on, uint32_t had = 0) {
    const uint32_t has = in_slot(g->vehicle, plate_sides::kHolderSlot);
    if (on >= 0 && g->keeper.holder(model_of(g->vehicle), plate, on, is_holder(has) ? has : is_holder(had) ? had : 0)) save_cars();
}
// on: 1 puts it on, 0 the bare one, as the shop does, 2 puts on once more what is there.
void turn_to_holder(double t, vise::NativeHandle car, int on) {
    const uint32_t has = in_slot(car, plate_sides::kHolderSlot);
    const uint32_t plate = in_slot(car, plate_styles::kSlot), had = g->keeper.had_holder(model_of(car), plate);
    const bool bike = extra_plates::bike_size(plate, true) == 1;
    if (on == 0 && !is_holder(has)) return;
    g->holder = {car, on == 0 ? kBare[bike] : on == 2 || is_holder(has) ? has : had != 0 ? had : kHolders[bike], has, 0, 0, t, true};
}
// The game keeps the holder's front piece when the plate there goes, and doesn't put one there
// for a plate that came by your choice. So the holder goes on again after its plate. In the
// shop, which writes down what it sees, only a while after you saved.
// The shop's own option changes the car at once, but the shop only keeps it when it is bought
// there. So DMVI's screen shows what is on the car, and it becomes your choice for that plate
// when you save there, when it is bought, or when it is still like that after the page closed.
// The shop also puts back the mount it has written down, when the page opens and with each
// plate you look at: that alone is not a choice.
void holder_from_shop(uint32_t plate, bool on) {
    const int was = g->keeper.holder_of(model_of(g->vehicle), plate);
    if (was < 0 || was == int(on)) return;
    line(std::string("the plate mount was turned ") + (on ? "on" : "off") + " in the shop, that counts now");
    remember_holder(plate, on);
}
void watch_holder(double t) {
    static double next = 0, calm = 0, closed = 0;
    static uint32_t last = 0, last_plate = 0;
    static int64_t money = -1;
    static bool known = false, opened = false;
    if (g->holder.busy) return void((known = g->shop_holder = false)); // that is DMVI itself
    const auto plate_on = [] { const uint32_t on = in_slot(g->vehicle, plate_styles::kSlot); return on != 0 ? on : g->mine; };
    if (!g->page.open) {
        if (closed == 0) closed = t;
        known = false;
        if (!opened || (g->in_shop && t < closed + 0.6)) return;
        opened = false;
        const uint32_t has = in_slot(g->vehicle, plate_sides::kHolderSlot), plate = g->keep != 0 ? g->keep : plate_on();
        if (std::exchange(g->shop_holder, false) && has == last) return holder_from_shop(plate, is_holder(has));
        // The shop has put its own on again. Yours follows at once, not only when you drive.
        if (const int want = g->keeper.holder_of(model_of(g->vehicle), plate); g->in_shop && want >= 0 && is_holder(has) != (want != 0)) {
            line(std::string("the shop turned the plate mount ") + (want != 0 ? "off" : "on") + ", yours goes on again");
            turn_to_holder(t, g->vehicle, want);
        }
        return;
    }
    opened = true;
    if (closed != 0) closed = 0, calm = t + 0.6, known = false;
    if (g->fit != 0 || g->turn.plate != 0 || g->buyer.busy()) return void((known = false, calm = t + 0.6));
    if (t < next) return;
    next = t + 0.1;
    const uint32_t has = in_slot(g->vehicle, plate_sides::kHolderSlot), plate = plate_on();
    const int64_t have = wallet::all();
    if (plate != last_plate) known = false, calm = t + 0.6;
    last_plate = plate;
    if (t < calm) return void(last = has);
    if (known && has != last) {
        line("the shop changed the plate mount: " + (last != 0 ? item_name(last) : "none") + ", now " + (has != 0 ? item_name(has) : "none"));
        g->shop_holder = true;
        g->status_tries = 0; // the shop's word may be another one now
    } else if (known && have >= 0 && money >= 0 && have < money) {
        line("paid in the shop: " + std::to_string(money - have) + ", the plate mount is " + (has != 0 ? item_name(has) : "none"));
        if (g->shop_holder) holder_from_shop(plate, is_holder(has));
    }
    last = has, known = true, money = have;
}
void turn_holder(double t) {
    auto& u = g->holder;
    if (g->fit != 0 || g->turn.plate != 0 || g->buyer.busy() || g->buyer.following()) return;
    if (!u.busy) {
        const bool saved = g->hold_at > 0 && t >= g->hold_at;
        if (saved) {
            g->hold_at = 0;
            if (const int want = g->keeper.holder_of(model_of(g->vehicle), in_slot(g->vehicle, plate_styles::kSlot));
                want >= 0 && is_holder(in_slot(g->vehicle, plate_sides::kHolderSlot)) != (want != 0))
                return turn_to_holder(t, g->vehicle, want);
        }
        static double next = 0;
        const bool shop = g->page.open || g->in_shop;
        if (shop ? !saved : t < next) return;
        next = t + 0.5;
        vise::NativeHandle car{};
        if (!plate_sides::works() || !plate_sides::holder_due(car)) return;
        if (in_slot(car, plate_sides::kHolderSlot) == 0) return plate_sides::no_holder(car);
        return turn_to_holder(t, car, 2);
    }
    if (t < u.at) return;
    ShopCar car;
    const vise::game::Vehicle v(car.inv, u.car);
    if (!v.valid() || !v.exists()) return void(u.busy = false);
    const uint32_t on = in_slot(u.car, plate_sides::kHolderSlot);
    if (u.step == 0) {
        if (on != 0) car.put(on, 0, u.car);
        u.was = on, u.step = 1, u.at = t + 0.05;
    } else if (u.step == 1) {
        if (on != 0 && on == u.was) {
            if (++u.tries < 20) return void(u.at = t + 0.05);
            line("the game keeps the plate mount " + item_name(on));
            plate_sides::no_holder(u.car);
            u.busy = false;
            return;
        }
        if (on == 0) car.put(0, u.item, u.car); // else it has got another one meanwhile
        u.step = 2, u.at = t + 0.1, u.tries = 0;
    } else {
        const bool done = on != 0 && plate_sides::holder_done(u.car);
        if (!done && ++u.tries < 20) {
            if (on == 0 && u.tries % 5 == 0) car.put(0, u.item, u.car);
            return void(u.at = t + 0.1);
        }
        line("the plate mount " + item_name(on) + (done ? " is on, as its plate" : " was not put on again by the game"));
        u.busy = false;
    }
}

// Every part of the car, from VISE or else ViceHook. Empty: can't tell.
std::vector<uint32_t> parts() {
    if (const auto count = vise::vehicle::get_part_count(g->host, g->vehicle); count && *count > 0 && *count <= 1024) {
        std::vector<uint32_t> all;
        for (int i = 0; i < *count; ++i)
            if (const auto id = vise::vehicle::get_part_id_at(g->host, g->vehicle, i); id && *id != 0) all.push_back(*id);
        return all;
    }
    std::vector<uint32_t> all(1024);
    const int n = g->parts_of ? g->parts_of(g->vehicle, all.data(), static_cast<int>(all.size())) : 0;
    all.resize(n > 0 && n <= 1024 ? static_cast<size_t>(n) : 0);
    return all;
}
// The plate on the car. One that the game's own call doesn't tell about is among its parts.
uint32_t worn_plate() {
    ShopCar car;
    if (const uint32_t on = car.current(); on != 0) return on;
    for (uint32_t p : parts())
        if (extra_plates::find(p) != nullptr) return p;
    return 0;
}
std::string item_name(uint32_t item) {
    char b[16];
    std::snprintf(b, sizeof b, "%08X ", item);
    return b + g->counter.name_of(item);
}
void log_parts() {
    ShopCar car;
    const auto all = parts();
    std::string s = "the car has " + std::to_string(all.size()) + " parts";
    for (uint32_t p : all) {
        const uint32_t slot = car.slot_of(p);
        if (slot == plate_styles::kSlot) s += ", plate " + item_name(p);
        else if (slot == PlatePage::kPart) s += ", mount " + item_name(p);
    }
    line(s + "; the shop's plate: " + item_name(car.current()));
}
// Tests up to 7 put plates on behind the shop's back. Such a one stays on the car next to
// the plate you buy. Takes those off, once the car has a plate of the shop.
void tidy(double t) {
    if (g->tidy_at < 0 || t < g->tidy_at || g->fit != 0 || g->turn.plate != 0 || (g->page.open && g->keep_left > 0)) return;
    g->tidy_at = -1;
    ShopCar car;
    if (!car.there()) return;
    const uint32_t on = car.current();
    if (g->counter.find(on) < 0) return;
    int plates = 0; // (going through all parts takes a quarter of a second)
    const auto all = parts();
    for (uint32_t p : all) plates += g->counter.is_plate(p);
    if (plates < 2 || std::find(all.begin(), all.end(), on) == all.end()) return;
    for (uint32_t p : all)
        if (p != on && g->counter.is_plate(p)) car.put(p, 0), line("a second plate, " + item_name(p) + ", taken off");
    log_parts();
}

uint64_t model_of(vise::NativeHandle car);
void page_changed(double t) {
    if (g->page.open) {
        g->look_checked = -10;
        g->counter.opened();
        g->mine_told = -2;
        g->status_at = 0;
        g->status = 0;
        g->status_tries = 0;
        g->status_looked = t - 0.2; // the page slides in first
        g->steady_since = t;
        g->moved_at = -1;
        g->wrote = false;
        ShopCar car;
        g->shop_text = plate_text();
        g->text_for = 0;
        g->mine = car.there() ? worn_plate() : 0;
        g->fit = 0;
        g->keep_left = 0;
        g->keep = extra_plates::find(g->mine) ? g->mine : 0; // from an earlier visit
        g->keep_from = 0;
        g->keep_money = wallet::all();
        g->keep_until = g->show_at = -1;
        g->shop_plate = g->keep != 0 ? g->keeper.shop_of(model_of(g->vehicle), g->keep) : car.current();
        line("the shop's plate: " + item_name(car.current()));
        // The shop starts at the plate it sold you and puts that on. Yours comes back until
        // you go to another one in the shop.
        g->keep_open = -1;
        if (g->keep != 0) g->keep_left = 40, g->keep_at = t + 0.1, g->keep_open = t + 3.5, g->keep_sure = -1;
        g->show_styles = car.there() && !car.inv.call<bool>(vise::natives::VEHICLE::IS_VEHICLE_STOLEN, g->vehicle);
    } else {
        g->counter.closed();
        if (std::exchange(g->wrote, false)) say_again(g->vehicle, g->text);
        if (std::exchange(g->put_on, false)) g->tidy_at = t + 2.0;
        g->keep_left = 0;
        if (g->keep != 0) g->keep_until = t + 60, g->keep_at = g->keep_slow = t, g->keep_puts = g->show_puts = 0, look_drawn(t);
        g->moved_at = t + 4;
    }
}

// What you wrote stays known by the car's model and plate, so the text can come back.
void save_cars() { write_file(L"dmvi-cars.txt", g->keeper.save()); }
uint64_t model_of(vise::NativeHandle car) {
    return vise::game::NativeInvoker(g->host).call<uint64_t>(vise::natives::ENTITY::GET_ENTITY_MODEL, car);
}
void write_text(const std::string& text, const std::string& more) {
    const auto ok = vise::vehicle::set_plate_text(g->host, g->vehicle, text.c_str());
    const bool good = ok && *ok;
    say((good ? "plate set to " : "the game refused plate ") + text);
    if (good) {
        centre(text);
        g->text = text;
        g->wrote = true;
        say_again(g->vehicle, text);
        if (g->keeper.remember(model_of(g->vehicle), g->mine != 0 ? g->mine : worn_plate(), text)) save_cars();
    }
    send("dmvi:result", std::string("{\"ok\":") + (good ? "true" : "false") + ",\"text\":\"" + text + "\"" + more + "}");
}

// Cars that come back as "BOB  RU" (text_keeper.hpp).
struct Around final : text_keeper::Game {
    vise::game::NativeInvoker inv{g->host};
    static vise::NativeHandle handle(text_keeper::Id c) { return {c.lo, c.hi}; }
    std::vector<text_keeper::Id> cars() override {
        std::vector<text_keeper::Id> all;
        const auto add = [&](vise::NativeHandle h) {
            const text_keeper::Id id{h.lo, h.hi};
            if (h.valid() && std::find(all.begin(), all.end(), id) == all.end()) all.push_back(id);
        };
        const auto me = inv.call<vise::NativeHandle>(vise::natives::PLAYER::PLAYER_PED_ID);
        if (!me.valid()) return all;
        add(inv.call<vise::NativeHandle>(vise::natives::PLAYER::GET_PLAYERS_LAST_VEHICLE));
        // The game writes the place of a list of its own: how many at +8, 16 bytes each from
        // +0x28 on. It is only there during this tick.
        alignas(16) uint64_t list[2]{};
        (void)inv.invoke_void(vise::natives::PED::GET_PED_NEARBY_VEHICLES, me, static_cast<void*>(list));
        struct { uint32_t count, room, each, none; } head{};
        if (!peek(list[0] + 8, &head, sizeof head) || head.each != 16 || head.count > 64) return all;
        std::vector<vise::NativeHandle> near_by(head.count);
        if (head.count != 0 && peek(list[0] + 0x28, near_by.data(), near_by.size() * 16))
            for (const auto& h : near_by) add(h);
        return all;
    }
    uint64_t model(text_keeper::Id car) override {
        const vise::game::Vehicle v(inv, handle(car));
        return v.valid() && v.exists() ? model_of(handle(car)) : 0;
    }
    uint32_t plate(text_keeper::Id car) override {
        return inv.call<uint32_t>(vise::natives::VEHICLE::_GET_CURRENT_MOD_ITEM_IN_SLOT_ON_VEHICLE, handle(car), plate_styles::kSlot);
    }
    std::string text(text_keeper::Id car) override { return text_on(handle(car)); }
    bool write(text_keeper::Id car, const std::string& text) override {
        const auto ok = vise::vehicle::set_plate_text(g->host, handle(car), text.c_str());
        if (ok && *ok && handle(car) == g->vehicle) g->text = text;
        if (ok && *ok) say_again(handle(car), text);
        return ok && *ok;
    }
    void put(text_keeper::Id car, uint32_t old, uint32_t plate) override {
        const int side = g->keeper.side_of(model_of(handle(car)), plate);
        if (side >= 0) (void)plate_sides::set(handle(car), plate, side);
        plate_sides::follow(handle(car), plate);
        ShopCar().put(old, plate, handle(car));
    }
    bool sided(text_keeper::Id car, uint32_t plate, int side) override { return !plate_sides::works() || g->in_shop || plate_sides::is(handle(car), plate, side); }
    void turn(text_keeper::Id car, uint32_t plate, const std::string& text, int side) override { turn_to(now(), handle(car), plate, text, side); }
    bool held(text_keeper::Id car, int on) override { return g->in_shop || is_holder(in_slot(handle(car), plate_sides::kHolderSlot)) == (on != 0); }
    void hold(text_keeper::Id car, int on) override { turn_to_holder(now(), handle(car), on); }
    static bool peek(uint64_t at, void* to, size_t n) {
        SIZE_T got = 0;
        return at >= 0x10000 && ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(at), to, n, &got) != 0 && got == n;
    }
};
void keep_texts(double t) {
    if (g->keeper.empty() || g->page.open || t < g->show_turn || g->fit != 0 || g->turn.plate != 0 || g->holder.busy || g->check_left > 0 || g->buyer.busy() || t < g->typing_until) return;
    if (g->moved_at >= 0 && t > g->moved_at) {
        g->moved_at = -1;
        ShopCar car;
        if (car.there() && g->keeper.moved(model_of(g->vehicle), worn_plate(), g->text)) save_cars();
    }
    (void)follow_plates();
    Around game;
    g->keeper.tick(t, game, line);
}

// The list of plates is made while you drive, some seconds after you have a car. It only asks
// the game about its parts, the same questions as on the plate page.
void look_ahead(double t) {
    static double from = -1, next = 0;
    static bool over = false;
    if (over || g->page.open || g->fit != 0 || g->turn.plate != 0 || g->buyer.busy()) return;
    ShopCar car;
    if (from < 0) {
        if (t < next) return;
        next = t + 1;
        if (car.inv.call<vise::NativeHandle>(vise::natives::PLAYER::GET_PLAYERS_LAST_VEHICLE).valid()) from = t + 10;
        return;
    }
    if (t >= from) over = !g->counter.ahead(car);
}

// ---- a plate that no shop sells ----

bool wears(uint32_t item) {
    ShopCar car;
    if (car.current() == item) return true;
    const auto all = parts();
    return std::find(all.begin(), all.end(), item) != all.end();
}
void start_fit(double t, uint32_t item, const std::string& text) {
    ShopCar car;
    g->fit = item;
    g->fit_was = worn_plate();
    g->fit_until = t + 1.5;
    g->buy_text = text;
    if (g->buyer.following()) g->buyer.stop();
    g->press.stop();
    g->keep_money = wallet::all();
    char mark[60];
    std::snprintf(mark, sizeof mark, " (marks %d and %d)", g->counter.book.marked(g->fit_was), g->counter.book.marked(item));
    say("to put on: " + item_name(item) + (extra_plates::bike_size(item, true) == 1 ? ", for motorcycles" : ", for cars") + ", was " + item_name(g->fit_was) + mark);
    if (!plate_sides::set(g->vehicle, item, g->buy_side) && g->buy_side >= 0) line("this car can't be told where the plate goes");
    plate_sides::follow(g->vehicle, item);
    car.put(g->fit_was, item);
}
// The new plate shows on the car a frame or more later.
void finish_fit(double t) {
    if (g->fit == 0) return;
    ShopCar car;
    if (!car.there()) {
        g->fit = 0;
        return;
    }
    // Going through all parts takes a fifth of a second, so only when the game's own call
    // still doesn't tell of it at the end.
    const bool told = car.current() == g->fit;
    if (!told && t < g->fit_until) return;
    const bool on = told || wears(g->fit);
    const uint32_t item = std::exchange(g->fit, 0u);
    g->put_on = true;
    if (!on) {
        log_parts();
        say("the game didn't take " + item_name(item));
        if (g->fit_was != 0 && !wears(g->fit_was)) car.put(0, g->fit_was);
        send("dmvi:result", R"({"ok":false,"why":"not fitted"})");
        return;
    }
    g->mine = g->keep = item;
    g->keep_from = g->fit_was;
    g->keep_left = 8;
    g->keep_open = -1;
    g->keep_at = t + 0.3;
    g->keep_sure = t + 1.5;
    g->after_until = -1;
    tell_mine();
    write_text(g->buy_text, ",\"fitted\":true");
    remember_side(item, g->buy_side);
    remember_holder(item, g->buy_holder);
    g->hold_at = t + 0.8;
    turn_to(t, g->vehicle, item, g->buy_text, g->buy_side);
    g->check_text = g->buy_text;
    g->check_at = t + 0.5;
    g->check_left = 4;
}
// The game can say that this plate is on while the car still shows the shop's: seen on a
// motorcycle, where the shop's own went on just before. So for a while after the page closed
// DMVI looks at what is drawn. If that is the shop's, it goes on for a moment, and then this one
// again, now that nothing is on its way any more.
void look_drawn(double t) {
    std::array<uint8_t, letter_strip::kBoxes> codes;
    codes.fill(letter_strip::kBlank);
    for (size_t i = 0; i < g->text.size() && i < codes.size(); ++i) codes[i] = letter_strip::code_of(g->text[i]);
    plate_look::Looks::watch(codes);
    g->show_at = t + 0.5, g->show_step = 0;
}
void check_drawn(double t) {
    if (g->show_at < 0 || t < g->show_at || g->holder.busy) return;
    uint32_t times = 0;
    std::string what;
    const bool ours = g->counter.drawn(g->keep, times, &what), shops = !ours && g->counter.drawn(g->shop_plate, times);
    if (g->show_step++ == 0) return void((g->show_times = times, g->show_at = t + 0.3)); // from here on
    const bool fresh = times != g->show_times;
    if (!fresh && g->show_step < 20) return void(g->show_at = t + 0.3); // out of view
    if (g->show_step <= 21 && (ours || shops || !fresh)) line("the car shows " + (!fresh ? "no plate" : ours ? item_name(g->keep) : item_name(g->shop_plate)) + ", it has " + item_name(g->keep));
    else if (g->show_step <= 21) line("the car shows another plate: " + what);
    if (fresh && shops && g->show_puts < 3) {
        ++g->show_puts;
        g->keep_at = t + 0.3, g->show_turn = t + 0.6;
        return ShopCar().put(g->keep, g->shop_plate);
    }
    g->show_at = -1;
    plate_look::Looks::rest();
}
// The shop doesn't know about this plate, so it puts its own back on: a moment later, and
// again when its page closes. This one goes on again then, unless another was bought.
void keep_plate(double t) {
    if (g->keep == 0 || g->fit != 0 || g->turn.plate != 0 || g->buyer.busy() || t < g->keep_at) return;
    const bool after = !g->page.open; // the page closed
    if (after ? t > g->keep_until || g->keep_puts >= 8 : g->keep_left == 0) return;
    // One that the shop was still loading comes right after ours.
    const bool sure = !after && t < g->keep_sure;
    ShopCar car;
    uint32_t on;
    if (after) {
        // The game may write the car down as soon as you leave, so ours has to be back at
        // once. Asking for the plate costs nothing, going through all parts does.
        g->keep_at = t + (t < g->keep_until - 50 ? 0.05 : 0.5);
        on = car.current();
        if (on == g->keep) return check_drawn(t);
        if (!car.there()) {
            g->keep_until = -1;
            return;
        }
        if (on == 0) {
            if (t < g->keep_slow) return;
            g->keep_slow = t + 2;
            on = worn_plate();
        }
    } else {
        const bool opened = t < g->keep_open;
        g->keep_at = t + (opened ? 0.1 : sure ? 0.3 : 1.5);
        --g->keep_left;
        if (!car.there()) return;
        on = opened ? car.current() : worn_plate();
        if (opened && on == 0) return; // between two plates
        // Where the shop starts, which it does at once. Later on it is one you went to.
        if (opened && on != g->keep && g->keep_from == 0) g->keep_from = t < g->keep_open - 2.5 ? g->shop_plate = on : g->shop_plate;
    }
    if (on == g->keep) return;
    if (g->page.open && !sure && !same_plate(on, g->keep_from)) { // you are looking at others
        g->keep_left = 0; // until the page closes
        return;
    }
    const int64_t money = wallet::all();
    // Something else may have been bought too: the shop's own plate stays the shop's own.
    if (on != 0 && on != g->shop_plate && money >= 0 && money < g->keep_money) {
        line("another plate was bought in the shop: " + item_name(on));
        g->keep = 0;
        g->keep_left = 0;
        if (g->keeper.sold(model_of(g->vehicle))) save_cars();
        return;
    }
    if (after) {
        ++g->keep_puts;
        if (on != 0) {
            g->shop_plate = on;
            if (g->keeper.under(model_of(g->vehicle), g->keep, on, g->shop_text)) save_cars();
        }
    }
    plate_sides::follow(g->vehicle, g->keep);
    car.put(on, g->keep);
    if (after || t < g->keep_open) g->hold_at = t + 0.5; // the mount was put on for the shop's plate
    if (after) look_drawn(t);
    line("the shop had " + item_name(on) + " on, so " + item_name(g->keep) + " went on again");
}

// SAVE was pressed: with the plate you have, only the text changes. Another one is bought.
void write_plate(double t) {
    const std::string text = std::move(g->apply);
    g->apply.clear();
    g->check_left = 0;
    const int chosen = std::exchange(g->apply_style, -1);
    const uint32_t style = g->counter.chosen_item(chosen);
    const int side = std::exchange(g->apply_side, -1);
    int holder = std::exchange(g->apply_holder, -1);
    if (holder < 0 && g->shop_holder) holder = is_holder(in_slot(g->vehicle, plate_sides::kHolderSlot)); // you save what you see
    if (g->buyer.busy() || g->fit != 0) return;
    const uint32_t mount = in_slot(g->vehicle, plate_sides::kHolderSlot);
    g->buy_side = side, g->buy_holder = holder, g->buy_had = mount;
    const bool yours = style == 0 || chosen == g->counter.find(g->mine);
    ShopCar car;
    const uint32_t extra = style == 0 ? 0 : g->counter.extra_item(chosen, car.bike(g->mine != 0 ? g->mine : car.current()));
    // One that no shop sells may be yours and still not be on the car: the shop puts its own
    // on when you look at them, and doesn't put yours back.
    if (extra != 0 && !(yours && same_plate(worn_plate(), g->mine))) return start_fit(t, extra, text);
    const uint32_t have = g->mine != 0 ? g->mine : car.current();
    const uint32_t want = yours ? have : style;
    const bool again = !sided(want, side);
    if (extra == 0 && side >= 0) set_side(want, side);
    if (extra == 0 && !yours)
        for (uint32_t p : g->counter.twins(want)) plate_sides::follow(g->vehicle, p, p == car.current());
    // A plate of the shop is put on again by the shop, on the way that buys one. It costs nothing.
    // The mount is bought with the plate, or the shop puts the old one back.
    const bool refit = holder >= 0 && style != 0 && (g->shop_holder || is_holder(mount) != (holder != 0));
    g->buy_own = yours;
    if (yours && (extra != 0 || ((!again || g->counter.neighbour(have) == 0) && !refit))) {
        write_text(text, "");
        if (side >= 0) remember_side(have, side);
        remember_holder(have, holder);
        g->hold_at = t + 0.8;
        if (extra != 0) turn_to(t, g->vehicle, have, text, side);
        return;
    }
    say("to buy: " + item_name(want) + ", now " + item_name(g->mine) + ", money " + std::to_string(wallet::all()));
    g->buy_text = text;
    g->cancel = g->shut_meanwhile = false;
    g->status_tries = 0;
    if (!g->buyer.following()) g->press.stop(); // else a press on its way gets to its end
    g->buyer.begin(t, want, kApplied, g->worn, g->steady_since);
    g->buyer.mount(holder);
    if (again && same_plate(g->worn, want)) g->buyer.again(t, g->counter.neighbour(want));
    g->heard = 0;
    send("dmvi:buying", "{\"i\":" + std::to_string(chosen) + "}");
}
// The game has most plates twice: the same plate, as another part.
bool same_plate(uint32_t a, uint32_t b) {
    return a == b || (a != 0 && b != 0 && g->counter.find(a) >= 0 && g->counter.find(a) == g->counter.find(b));
}
// The script switches the game's controls off while you type. The shop needs them to be led.
void let_controls(bool on) {
    if (g->let == on) return;
    g->let = on;
    g->let_ticks = 0;
    send("dmvi:let", on ? "{\"on\":true}" : "{\"on\":false}");
}
// While you look at a style, the shop goes to it behind the screen, so buying it is quick.
// Only with the player's own controller held back, and only between plates whose places are
// known. If it doesn't work out, buying does all of the way itself.
void lead_shop(double t) {
    const bool screen = t < g->typing_until;
    if (!screen) {
        if (g->buyer.following()) g->buyer.stop(), g->press.stop();
        g->look_at = 0;
        g->lost = false;
        return let_controls(false);
    }
    if (g->buyer.busy() || g->check_left > 0 || !g->held_back || g->lost || g->look_at == 0 || !g->page.open) return;
    const auto known = [](uint32_t item) { return g->counter.place(item).group >= 0; };
    // The shop is still at its own plate, whatever is on the car. It is led from there.
    if (g->keep != 0 && g->worn == g->keep && !known(g->worn) && known(g->look_at) && known(g->shop_plate) && t - g->looked_at >= 0.1) {
        ShopCar().put(g->worn, g->shop_plate);
        g->keep_left = 0;
        g->worn = g->shop_plate, g->steady_since = t;
    }
    if (g->buyer.following() ? g->buyer.want() != g->look_at : !same_plate(g->look_at, g->worn)) {
        if (t - g->looked_at < 0.1 || !known(g->look_at) || (g->worn != 0 && !known(g->worn))) return;
        let_controls(true);
        if (++g->let_ticks < 3) return; // the script hears of it first
        if (!g->buyer.following()) line("the shop follows: " + item_name(g->look_at));
        g->buyer.follow(t, g->look_at, kApplied);
    }
    else if (g->look_again && t - g->looked_at >= 0.25 && (!g->buyer.following() || g->buyer.there())) {
        if (sided(g->look_at, g->look_side)) g->look_again = false;
        else {
            let_controls(true);
            if (++g->let_ticks < 3) return;
            g->look_again = false;
            line(std::string("the shop puts it on again: ") + side_name(g->look_side));
            g->buyer.follow(t, g->look_at, kApplied);
            g->buyer.again(t, g->counter.neighbour(g->look_at));
        }
    }
    if (!g->buyer.following()) return;
    const uint32_t before = g->worn;
    const auto end = g->buyer.tick(t, {g->worn, g->status, -1, false});
    if (end != shop_buy::End::none) {
        g->lost = true;
        g->press.stop();
        line(std::string("the shop doesn't follow: ") + shop_buy::word(end));
        let_controls(false);
    } else if (!g->look_again && g->buyer.there() && same_plate(before, g->look_at) && !g->press.busy()) {
        g->buyer.stop();
        line("the shop is there");
        let_controls(false);
    }
}
void page_after(double) {
    // Did the page really close meanwhile? If its word is still there, no.
    if (g->shut_meanwhile && g->status == 0) {
        g->page.close();
        g->page_moved = true;
        say("plate page closed");
        send_page();
    }
    g->shut_meanwhile = false;
}
// DMVI is done as soon as the money is gone. The shop needs a moment more.
void after_buying(double t) {
    if (g->after_until < 0 || t < g->after_until) return;
    g->after_until = -1;
    if (wallet::all() != g->bought_money) line("money a moment later: " + std::to_string(wallet::all()));
    page_after(t);
}
void run_buyer(double t) {
    g->press.tick(t);
    if (g->fit == 0 && g->turn.plate == 0) lead_shop(t);
    if (!g->buyer.busy()) {
        if (t > g->after_until) g->hints.quiet(false);
        return after_buying(t);
    }
    const uint32_t before = g->worn;
    watch_status(t);
    if (++g->heard < 4) return; // by then the script leaves the game's controls on
    if (g->worn != before) line("on the car: " + item_name(g->worn));
    const bool paid_before = g->buyer.paying();
    static uint32_t mount = 0;
    if (const uint32_t has = in_slot(g->vehicle, plate_sides::kHolderSlot); has != mount) mount = has, g->status_tries = 0;
    const auto end = g->buyer.tick(t, {g->worn, g->status, wallet::all(), std::exchange(g->cancel, false), mount == 0 ? -1 : is_holder(mount)});
    if (g->buyer.paying() && !paid_before) g->hints.quiet(true);
    if (end == shop_buy::End::none) return;
    g->press.stop();
    say(std::string("buying: ") + shop_buy::word(end) + ", paid " + std::to_string(g->buyer.paid()) + ", money " + std::to_string(wallet::all()));
    if (end == shop_buy::End::bought) {
        g->keep = 0;
        g->keep_left = 0;
        g->mine = same_plate(g->worn, g->buyer.want()) ? g->worn : g->buyer.want(); // as the shop has it
        g->shop_plate = g->mine;
        if (g->keeper.sold(model_of(g->vehicle))) save_cars();
        tell_mine();
        const uint32_t on = worn_plate();
        remember_side(on, g->buy_side);
        if (!sided(on, g->buy_side)) line("the shop didn't put it on " + std::string(side_name(g->buy_side)) + " (" + plate_sides::seen(g->vehicle) + ")");
        g->shop_holder = false;
        write_text(g->buy_text, ",\"bought\":true,\"paid\":" + std::to_string(g->buyer.paid()) +
                                    (g->buy_own && g->buy_holder >= 0 ? ",\"mount\":" + std::to_string(g->buy_holder) : ""));
        remember_holder(on, g->buy_holder, g->buy_had);
        g->hold_at = t + 2;
        g->check_text = g->buy_text;
        g->check_at = t + 0.5;
        g->check_left = 4;
        g->after_until = t + 1.5;
        g->bought_money = wallet::all();
        g->tidy_at = t + 2;
    } else if (g->buy_own && end != shop_buy::End::cancelled) {
        // It is your plate already. So it is done without the shop, as with a plate it doesn't sell.
        g->lost = true;
        const uint32_t on = worn_plate();
        write_text(g->buy_text, "");
        if (g->buy_side >= 0) remember_side(on, g->buy_side);
        remember_holder(on, g->buy_holder, g->buy_had);
        g->shop_holder = false;
        g->hold_at = t + 0.8;
    } else {
        g->lost = true; // no second try on its own
        send("dmvi:result", std::string("{\"ok\":false,\"why\":\"") + shop_buy::word(end) + "\"}");
    }
    if (end != shop_buy::End::bought) page_after(t);
}
// The shop may write the plate once more after a purchase, with the old text.
void check_text(double t) {
    if (g->check_left == 0 || t < g->check_at) return;
    g->check_at = t + 1;
    --g->check_left;
    ShopCar car;
    if (!car.there()) return;
    const std::string is = plate_text();
    if (is == g->check_text) {
        if (g->check_left > 1) g->check_left = 1, g->check_at = t + 2; // once more, later
        return;
    }
    line("the plate said " + is + " again");
    g->text = g->check_text;
    (void)vise::vehicle::set_plate_text(g->host, g->vehicle, g->check_text.c_str());
}

// The game's own hints are out of the way while the full screen is open.
void hide_hints(double t) {
    g->hints.follow(t);
    g->hints.watch();
    g->over = t < g->typing_until ? 0 : g->over + 1;
    if (g->over == 0) g->hints.hide(t);
    else if (g->over >= 3) g->hints.show(); // one long frame is not the end
}

// For the screen: whether there is a choice, and how it is now.
std::string sides_now(ShopCar& car) {
    const uint32_t plate = g->mine != 0 ? g->mine : car.current();
    const uint32_t has = in_slot(g->vehicle, plate_sides::kHolderSlot);
    const int holder = g->keeper.holder_of(model_of(g->vehicle), plate);
    line("the car's plate mount: " + item_name(has) + (holder < 0 ? "" : holder != 0 ? ", on by your choice" : ", off by your choice"));
    const std::string mount = ",\"mount\":" + std::to_string(holder >= 0 && !g->shop_holder ? holder : is_holder(has) ? 1 : 0);
    if (!plate_sides::works() || car.bike(plate)) return mount;
    const int side = g->keeper.side_of(model_of(g->vehicle), plate);
    return mount + ",\"sides\":true,\"side\":" + std::to_string(side >= 0 ? side : plate_sides::by_itself(plate));
}

void block_buttons(double t) {
    RawPad pad{};
    const bool have_pad = g->raw_state && g->raw_state(0, &pad) == 0;
    const bool typing = t < g->typing_until;
    const uint32_t shared = pad_hook::held();
    if (typing && !g->masked) {
        g->masked = true;
        const auto took = pad_hook::input ? pad_hook::block() : g->engine.block();
        g->held_back = took.pad && took.keys;
        line(std::string("typing: controller ") + (took.pad ? "held back" : "not held back") + ", keyboard " +
             (took.keys ? "held back" : "not held back"));
        g->pad_was = pad_hook::pad_reads.load();
        g->keys_was = pad_hook::key_reads.load();
        if (g->set_mask) g->set_mask(kAllButtons);
    } else if (typing) {
        g->mask_since = t;
        // The mask hides the pad from the script too, so tell it what is held.
        uint32_t b = (have_pad ? pad.buttons : 0u) | shared;
        if (have_pad) {
            constexpr int tilt = 20000;
            if (pad.ly > tilt) b |= 1u;
            if (pad.ly < -tilt) b |= 2u;
            if (pad.lx < -tilt) b |= 4u;
            if (pad.lx > tilt) b |= 8u;
            if (pad.rt > 120) b |= 0x10000u; // R2, which has no bit of its own
        }
        if (b != g->sent_buttons) {
            if (const uint32_t fresh = b & ~g->sent_buttons) {
                constexpr const char* names[17] = {"up", "down", "left", "right", "menu", "view", "L3", "R3",
                                                   "L1", "R1", "", "", "A/cross", "B/circle", "X/square", "Y/triangle", "R2"};
                std::string s = "you pressed:";
                for (int i = 0; i < 17; ++i)
                    if (fresh & (1u << i)) s += std::string(" ") + names[i];
                line(s);
            }
            g->sent_buttons = b;
            send("dmvi:pad", "{\"buttons\":" + std::to_string(b) + "}");
        }
    } else if (g->masked && t - g->mask_since > (((have_pad && pad.buttons != 0) || shared != 0 || g->engine.down()) ? 2.0 : 0.6)) {
        // let go first, so the press that closed the keyboard doesn't reach the shop
        g->masked = g->held_back = false;
        say("typing over. Kept from the game: " + std::to_string(pad_hook::pad_reads.load() - g->pad_was) +
            " controller reads, " + std::to_string(pad_hook::key_reads.load() - g->keys_was) + " keyboard reads, " +
            std::to_string(pad_hook::strangers.load()) + " through a copy, " + std::to_string(engine_pad::calls.load()) + " buttons from the runner");
        line("controller read by: " + pad_hook::who_reads());
        line(pad_hook::unblock() ? "controls given back" : "controls given back, under another tool's hook");
        g->sent_buttons = 0;
        if (g->set_mask) g->set_mask(0);
    }
}

// ViceHook hides the keyboard from the runner, which turns keys such as Q and E into
// controller buttons. It has to be asked every tick.
void block_keyboard() {
    if (g->masked && g->block_keys) g->block_keys(1u);
}

void VISE_CALL on_tick(void*, double) {
    try {
        if (!g || !g->tracing) return;
        const double t = now();
        read_shop(t);
        find_controls(t);
        if (g->page.open) g->engine.attach(g->host, line);
        watch_pad(t);
        block_buttons(t);
        block_keyboard();
        follow_vise_log(t);
        plate_sides::tick(line);
        if (static double next = 0; t >= next) {
            next = t + 1;
            plate_sides::forget();
            // A car that drives, or is gone, is not in the shop.
            if (g->in_shop && !g->page.open) {
                const vise::game::NativeInvoker inv(g->host);
                const vise::game::Vehicle veh(inv, g->vehicle);
                if (!veh.valid() || !veh.exists() || inv.call<float>(vise::natives::ENTITY::GET_ENTITY_SPEED, g->vehicle) > 2.0f) g->in_shop = false, line("out of the shop");
            }
        }
        const vise::game::NativeInvoker inv(g->host);
        if (!inv.ready()) return;
        if (std::exchange(g->page_moved, false)) { const Lap lap{"the page opens or closes"}; page_changed(t); }
        if (!g->apply.empty()) { const Lap lap{"saving"}; write_plate(t); }
        { const Lap lap{"leading the shop"}; run_buyer(t); }
        { const Lap lap{"putting a plate on"}; finish_fit(t); }
        { const Lap lap{"turning a plate"}; turn_plate(t); }
        { const Lap lap{"turning a holder"}; watch_holder(t), turn_holder(t); }
        { const Lap lap{"keeping a plate on"}; keep_plate(t); }
        { const Lap lap{"the plate after saving"}; check_text(t); }
        { const Lap lap{"the text once more"}; write_again(t); }
        { const Lap lap{"a second plate"}; tidy(t); }
        { const Lap lap{"cars that come back"}; keep_texts(t); }
        { const Lap lap{"the plates before the shop"}; look_ahead(t); }
        { const Lap lap{"the game's hints"}; hide_hints(t); }
        { const Lap lap{"centring"}; draw_centred(t); }
        if (!g->page.open) {
            g->y_down = true;
            g->key = false;
            return;
        }
        // The page's closing can be missed. A car that drives is not in the shop.
        const vise::game::Vehicle veh(inv, g->vehicle);
        if (!veh.valid() || !veh.exists() ||
            inv.call<float>(vise::natives::ENTITY::GET_ENTITY_SPEED, g->vehicle) > 2.0f) {
            g->page.close();
            g->page_moved = true;
            say("plate page closed (car gone or moving)");
            send_page();
            return;
        }
        { const Lap lap{"the styles"}; run_counter(t); }
        if (!g->buyer.busy() && g->show_styles) { const Lap lap{"the shop's word"}; watch_status(t); }
        if (g->look_at_plate) { // a plate typed before this version
            g->look_at_plate = false;
            if (!inv.call<bool>(vise::natives::VEHICLE::IS_VEHICLE_STOLEN, g->vehicle)) centre(g->text);
        }
        bool y = false;
        for (uint32_t c : kYButtons) y = y || inv.call<bool>(vise::natives::PAD::IS_CONTROL_PRESSED, int32_t{0}, c);
        const bool pressed = (y && !g->y_down) || g->key;
        g->key = false;
        g->y_down = y || g->masked;
        if (!pressed || g->masked) return;
        if (inv.call<bool>(vise::natives::VEHICLE::IS_VEHICLE_STOLEN, g->vehicle)) {
            say("stolen vehicle, plate left alone");
            send("dmvi:open", R"({"stolen":true})");
            return;
        }
        ShopCar car;
        send("dmvi:open", "{\"text\":\"" + plate_text() + "\",\"i\":" + std::to_string(g->counter.start(car)) + sides_now(car) + "}");
    } catch (...) {}
}

template <class F> F find(HMODULE m, const char* n) {
    return m ? reinterpret_cast<F>(reinterpret_cast<void*>(GetProcAddress(m, n))) : nullptr;
}

void stop() {
    if (!g) return;
    if (g->masked && g->set_mask) g->set_mask(0);
    pad_hook::unblock();
    g->engine.remove(g->host);
    g->pads.stop();
    g->hints.remove(g->host);
    plate_sides::remove(g->host);
    g->center.remove(g->host);
    g->counter.stop();
    if (g->tracing) {
        g->tracer.set_enabled(g->tracer.ctx, 0);
        g->tracer.clear_filters(g->tracer.ctx);
    }
    for (auto h : {g->typing, g->done, g->keyed, g->picks, g->cancels})
        if (vise_handle_valid(h)) (void)g->host.unsubscribe_event(h);
    if (vise_handle_valid(g->tick)) (void)g->host.unregister_tick(g->tick);
    line("DMVI stopped, as it should");
    if (g->file != INVALID_HANDLE_VALUE) CloseHandle(g->file);
    delete g;
    g = nullptr;
}

} // namespace

VISE_PLUGIN_ENTRY(const vise_host_api_v1* host, vise_plugin_info_v1* info) {
    try {
        const vise::Host api(host);
        if (const auto s = api.check(); s != VISE_OK) return s;
        if (g) return VISE_ERR_ALREADY_REGISTERED;
        if (const auto s = vise::fill_info(info, "dmvi", kVersion, "UnimpressivelyRural"); s != VISE_OK) return s;
        g = new State;
        g->host = api;
        g->events.resize(kRing);
        open_file();
        log_mods();
        read_centred();
        g->keeper.load(read_file(L"dmvi-cars.txt"), clean);
        g->counter.log = [](const std::string& s) { line(s); };
        g->hints.log = g->counter.log;
        g->buyer.log = g->counter.log;
        g->buyer.press = [](uint32_t button, double seconds) { g->press.down(button, now(), seconds); };
        g->buyer.pressing = [] { return g->press.busy(); };
        g->buyer.stuck = [] { return g->press.stuck(now()); };
        g->buyer.place = [](uint32_t item) { return g->counter.place(item); };
        g->buyer.same = &same_plate;
        g->buyer.reveal = [] { g->hints.reveal(); };
        g->hints.corner = [](bool free) { send("dmvi:corner", std::string("{\"free\":") + (free ? "true" : "false") + "}"); };
        g->counter.send = [](const char* name, const std::string& json) { send(name, json); };
        g->counter.save = [](const std::string& all) { write_file(L"dmvi-styles.txt", all); };
        g->counter.saved = read_file(L"dmvi-styles.txt");
        using Get = int(VISE_CALL*)(void*, uint32_t);
        const auto get = find<Get>(GetModuleHandleW(L"vise_core.dll"), "vise_core_get_native_tracer_bridge");
        auto& a = g->tracer;
        if (!get || !get(&a, sizeof a) || a.version != VISE_NATIVE_TRACER_API_VERSION || a.size < sizeof a) {
            say("this VISE has no call tracer, so the shop can't be followed: update VISE");
            stop();
            return VISE_ERR_NOT_SUPPORTED;
        }
        vise_target_image_info_v1 image{};
        image.size = sizeof image;
        if (api.target_image(&image) == VISE_OK) {
            g->image_base = image.base_address;
            g->hints.attach(api, g->image_base);
            g->counter.image = g->image_base;
            plate_sides::attach(api, g->image_base, line);
            line(wallet::find(g->image_base) ? "the money can be read" : "the money can't be read");
        }
        const HMODULE vicehook = GetModuleHandleW(L"ViceHook.dll");
        g->block_keys = find<decltype(g->block_keys)>(vicehook, "blockGameInput");
        g->parts_of = find<decltype(g->parts_of)>(vicehook, "getVehicleParts");
        line(std::string("game image ") + (g->image_base ? "found" : "not found") + ", ViceHook keyboard block " +
             (g->block_keys ? "found" : "not found"));
        const HMODULE pad = GetModuleHandleW(L"xinput1_4.dll");
        g->set_mask = find<decltype(g->set_mask)>(pad, "vise_xinput_set_compat_suppress_mask");
        g->raw_state = find<decltype(g->raw_state)>(pad, "vise_xinput_get_raw_state");
        say(g->set_mask ? "ready" : "ready, but this runner has no button mask: the shop may react while you type");
        for (const auto& [name, fn, handle] : {std::tuple{"dmvi:typing", &on_typing, &g->typing},
                                               std::tuple{"dmvi:done", &on_done, &g->done},
                                               std::tuple{"dmvi:key", &on_key, &g->keyed},
                                               std::tuple{"dmvi:cancel", &on_cancel, &g->cancels},
                                               std::tuple{"dmvi:pick", &on_pick, &g->picks}})
            if (const auto s = api.subscribe_event(name, fn, nullptr, handle); s != VISE_OK) { stop(); return s; }
        if (const auto s = api.register_tick(on_tick, nullptr, &g->tick); s != VISE_OK) { stop(); return s; }
        a.clear_filters(a.ctx);
        // Only calls the shop makes seldom. Following one it makes thousands of times
        // slows the whole shop down.
        for (uint64_t h : {kItemsForSlot, kItemsOnVehicle, kShopExit}) a.add_allow(a.ctx, h);
        a.set_flags(a.ctx, 0, 1, 0, 0);
        a.clear_records(a.ctx);
        a.set_enabled(a.ctx, 1);
        g->tracing = true;
        return VISE_OK;
    } catch (...) {
        stop();
        return VISE_ERR_INTERNAL;
    }
}

VISE_PLUGIN_SHUTDOWN(const vise_host_api_v1*) {
    try { stop(); } catch (...) {}
}
