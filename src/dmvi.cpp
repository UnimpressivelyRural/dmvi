// DMVI (custom plates), the plugin. Works with dmvi.luau.
//
// Knows when the plate style page is open, opens the keyboard on Y / Triangle,
// keeps the shop from seeing the buttons while you type, writes the plate, has plates
// with an odd number of letters drawn centred, and finds out what the plate looks like.
// It never adds, buys or removes a shop item.
#include <vise.hpp>
#include <vise_game.hpp>
#include <vise_builtins.hpp>
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "tracer_api.h"
#include "plate_page.hpp"
#include "pad_hook.hpp"
#include "plate_center.hpp"
#include "plate_look.hpp"
#include "plate_counter.hpp"
#include <chrono>
#include <string>
#include <tuple>
#include <array>
#include <map>
#include <set>
#include <cstdlib>
#include <utility>
#include <string_view>
#include <vector>

namespace {

constexpr uint64_t kItemsForSlot = 0x0E0FD900737C79F8ull, kItemsOnVehicle = 0xA94B764BC661FD57ull,
                   kShopExit = 0xD7E9B1D714DD08B9ull, kSlotOfItem = 0xAC7E989CA0303B7Aull;
// The button hints the game draws in the corner, on top of everything.
constexpr uint64_t kPromptBegin = vise::natives::HUD::_UI_PROMPT_REGISTER_BEGIN, kPromptEnd = vise::natives::HUD::_UI_PROMPT_END_REGISTRATION,
                   kPromptShow = vise::natives::HUD::_UI_PROMPT_SET_VISIBLE, kPromptDelete = vise::natives::HUD::_UI_PROMPT_DELETE,
                   kPromptText = vise::natives::HUD::UI_PROMPT_SET_TEXT, kPromptValid = vise::natives::HUD::_UI_PROMPT_IS_VALID;
constexpr uint32_t kYButtons[] = {0xD596CFB0u, 0x771D6E13u, 0x7C0162C0u};
constexpr uint32_t kRing = 4096;
constexpr uint16_t kAllButtons = 0xFFFF;

struct RawPad { uint32_t packet; uint16_t buttons; uint8_t lt, rt; int16_t lx, ly, rx, ry; };
static_assert(sizeof(RawPad) == 16);

struct State {
    vise::Host host{nullptr};
    vise_handle_t tick{}, typing{}, done{}, keyed{}, picks{};
    vise_native_tracer_api_v1 tracer{};
    bool tracing = false, y_down = true, masked = false;
    uint64_t seen = 0;
    double typing_until = -1, mask_since = 0;
    uint32_t sent_buttons = 0;
    bool key = false;
    pad_hook::Pad pad = pad_hook::Pad::none;
    double pad_checked = -10;
    bool said_hook = false;
    uint64_t image_base = 0;
    HANDLE file = INVALID_HANDLE_VALUE;
    uint32_t pad_was = 0, keys_was = 0;
    void(WINAPI* block_keys)(uint32_t) = nullptr;
    vise::NativeHandle vehicle{};
    PlatePage page;
    std::string apply;
    plate_center::Centerer center;
    plate_counter::Counter counter;
    int apply_style = -1, picked = -1;
    bool show_styles = false;
    std::map<int32_t, bool> hints; // the game's button hints, and whether it shows them
    std::set<int32_t> hints_away;  // the ones hidden behind the full screen
    double hints_checked = -10;
    bool hints_told = false;
    uint32_t keep = 0, keep_from = 0; // the style chosen here, and the one before it
    double keep_at = -1;
    int keep_left = 0;
    double look_checked = -10;
    std::vector<std::string> centred; // plates to centre, oldest first; kept in a file
    std::wstring folder;              // the plugin's, with a slash at the end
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

// The mod's own log, next to the plugin: dmvi-log.txt, new each start.
void open_file() {
    HMODULE self = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&open_file), &self);
    wchar_t path[MAX_PATH]{};
    const DWORD n = GetModuleFileNameW(self, path, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return;
    g->folder.assign(path, n);
    g->folder.resize(g->folder.find_last_of(L"\\/") + 1);
    const std::wstring p = g->folder + L"dmvi-log.txt";
    g->file = CreateFileW(p.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
}
void line(const std::string& s) {
    if (g->file == INVALID_HANDLE_VALUE) return;
    char at[24];
    std::snprintf(at, sizeof at, "%8.2f ", now());
    const std::string out = at + s + "\r\n";
    DWORD done = 0;
    WriteFile(g->file, out.data(), static_cast<DWORD>(out.size()), &done, nullptr);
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
std::string read_file(const wchar_t* name) {
    const HANDLE f = CreateFileW((g->folder + name).c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return {};
    std::string b(64 << 10, 0);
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
                  : known ? "VISE wouldn't let the plate drawing be followed: no centring, no plate preview"
                          : "the game's plate drawing isn't as expected: no centring, no plate preview");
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
// The style in the middle of the screen changed.
void VISE_CALL on_pick(void*, vise_str_view_t, vise_str_view_t p) {
    try {
        if (g && p.data) g->picked = number({p.data, p.len}, "i", -1);
    } catch (...) {}
}

void VISE_CALL on_done(void*, vise_str_view_t, vise_str_view_t p) {
    try {
        if (!g || !p.data) return;
        const std::string_view s(p.data, p.len);
        const auto k = s.find("\"text\"");
        const auto a = k == s.npos ? k : s.find('"', k + 6);
        const auto b = a == s.npos ? a : s.find('"', a + 1);
        if (b != s.npos) g->apply = clean(s.substr(a + 1, b - a - 1)), g->apply_style = number(s, "i", -1);
    } catch (...) {}
}

const char* pad_name() {
    return g->pad == pad_hook::Pad::sony ? "playstation" : g->pad == pad_hook::Pad::other ? "other" : "none";
}
// Goes up when the plugin and the script change what they tell each other. The script has
// the same number, and says so when they differ: a changed script is read while the game
// runs, a plugin only when it starts.
constexpr int kPair = 4;
void send_page() {
    send("dmvi:page", std::string("{\"open\":") + (g->page.open ? "true" : "false") + ",\"pad\":\"" + pad_name() + "\",\"pair\":" + std::to_string(kPair) + "}");
}
// Which controller is there, looked up each second on the page so plugging one in or
// out changes the button shown.
void watch_pad(double t) {
    if (!g->page.open || t - g->pad_checked < 1.0) return;
    const bool first = g->pad_checked < 0;
    g->pad_checked = t;
    const auto was = g->pad;
    g->pad = pad_hook::connected_pad();
    if (g->pad == was && !first) return;
    line(std::string("controller: ") + pad_name());
    send_page();
}

// Asks for the game's input early on, as Kerosene does, but changes nothing yet.
void find_controls(double t) {
    if (g->said_hook || t < 5.0) return;
    g->said_hook = true;
    say(pad_hook::install(g->image_base) ? "the game's input is found"
                                         : "the game's input wasn't found, so the shop may react while you type");
}

// The game's own hints would show through the full screen's, so they are away while it is
// open, and come back after it.
void follow_hints(const vise_native_trace_event_v1& e) {
    if (e.hash == kPromptBegin) {
        if (const auto h = static_cast<int32_t>(e.result); h > 0) g->hints[h] = true;
    } else if (const auto h = static_cast<int32_t>(e.args[0]); h > 0) {
        if (e.hash == kPromptDelete) g->hints.erase(h), g->hints_away.erase(h);
        else if (e.hash == kPromptShow) g->hints[h] = (e.args[1] & 0xFF) != 0;
        else if (e.hash == kPromptEnd || e.hash == kPromptText) g->hints.emplace(h, true);
    }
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
            else if (e.hash == kShopExit) g->page.shop_exit(), g->keep_at = t + 1.0, g->keep_left = 5;
            else if (e.hash == kSlotOfItem && static_cast<uint32_t>(e.result) == plate_styles::kSlot) g->counter.shop_lists(static_cast<uint32_t>(e.args[0]));
            else follow_hints(e);
        }
    }
    if (g->page.end_tick(t)) {
        say(g->page.open ? "plate page open" : "plate page closed");
        g->look_at_plate = g->page.open;
        g->page_moved = true;
        send_page();
    }
}

std::string plate_text() {
    char text[16]{};
    (void)vise::vehicle::get_plate_text(g->host, g->vehicle, text, sizeof text);
    text[15] = 0;
    return clean(text);
}

// The car on the plate page, for looking at and changing its plate style. Swapping is
// done with the two calls the shop itself makes when you try a style on.
struct ShopCar final : plate_counter::Game {
    vise::game::NativeInvoker inv{g->host};
    uint32_t current() override {
        return inv.call<uint32_t>(vise::natives::VEHICLE::_GET_CURRENT_MOD_ITEM_IN_SLOT_ON_VEHICLE, g->vehicle, plate_styles::kSlot);
    }
    void put(uint32_t old, uint32_t item) override {
        if (old != 0) (void)inv.invoke_void(vise::natives::VEHICLE::_REMOVE_MOD_ITEM_FROM_VEHICLE, g->vehicle, old);
        if (item != 0) (void)inv.invoke_void(vise::natives::VEHICLE::_ADD_MOD_ITEM_TO_VEHICLE, g->vehicle, item, false);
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

void run_counter(double t) {
    if (!follow_plates() || !g->show_styles) return;
    if (t - g->look_checked > 0.5) {
        g->look_checked = t;
        std::array<uint8_t, letter_strip::kBoxes> codes;
        codes.fill(letter_strip::kBlank);
        const std::string text = plate_text();
        for (size_t i = 0; i < text.size() && i < codes.size(); ++i) codes[i] = letter_strip::code_of(text[i]);
        plate_look::Looks::watch(codes);
    }
    if (g->picked >= 0) g->counter.pick(g->picked);
    g->picked = -1;
    ShopCar car;
    g->counter.tick(t, car, t < g->typing_until);
}

// The shop puts the style it knows of back on when its page closes. The one chosen here
// goes on again then, unless you bought another in the meantime.
void keep_style(double t) {
    if (g->keep == 0 || g->keep_left == 0 || t < g->keep_at) return;
    g->keep_at = t + 1.5;
    --g->keep_left;
    ShopCar car;
    if (!car.there()) return;
    const uint32_t on = car.current();
    if (on == g->keep) return;
    if (on == g->keep_from) {
        car.put(on, g->keep);
        line("the shop put the old plate style back, so " + g->counter.name_of(g->keep) + " went on again");
    } else {
        line("another plate style was chosen in the shop: " + g->counter.name_of(on));
        g->keep = 0;
    }
}
void page_changed(double t) {
    if (g->page.open) {
        g->look_checked = -10;
        g->counter.opened();
        ShopCar car;
        g->show_styles = car.there() && !car.inv.call<bool>(vise::natives::VEHICLE::IS_VEHICLE_STOLEN, g->vehicle);
    } else {
        g->counter.closed();
        g->keep_at = t + 1.0;
        g->keep_left = 5;
    }
}

void write_plate() {
    const std::string text = std::move(g->apply);
    g->apply.clear();
    ShopCar car;
    const uint32_t style = g->counter.chosen_item(g->apply_style), on = car.current();
    g->apply_style = -1;
    if (style != 0 && on != 0 && style != on) {
        g->keep_from = on;
        g->keep = style;
        car.put(on, style);
        say("plate style set to " + g->counter.name_of(style) + ", was " + g->counter.name_of(on));
    } else if (style != 0) g->keep = 0;
    const auto ok = vise::vehicle::set_plate_text(g->host, g->vehicle, text.c_str());
    const bool good = ok && *ok;
    say((good ? "plate set to " : "the game refused plate ") + text);
    if (good) centre(text);
    send("dmvi:result", std::string("{\"ok\":") + (good ? "true" : "false") + ",\"text\":\"" + text + "\"}");
}

// Out of the way while the full screen is open, and back after it.
void hide_hints(const vise::game::NativeInvoker& inv, double t, bool away) {
    if (away && t - g->hints_checked < 0.1) return;
    if (!away && g->hints_away.empty()) return;
    g->hints_checked = t;
    const auto valid = [&](int32_t h) { return inv.call<bool>(kPromptValid, h); };
    if (away && !std::exchange(g->hints_told, true)) line("the game's button hints seen so far: " + std::to_string(g->hints.size()));
    if (away) {
        const size_t before = g->hints_away.size();
        for (auto it = g->hints.begin(); it != g->hints.end();) {
            if (!valid(it->first)) {
                g->hints_away.erase(it->first);
                it = g->hints.erase(it);
                continue;
            }
            if (it->second) {
                (void)inv.invoke_void(kPromptShow, it->first, false);
                g->hints_away.insert(it->first);
            }
            ++it;
        }
        if (g->hints_away.size() > before) line("the game's button hints hidden: " + std::to_string(g->hints_away.size()) + " of " + std::to_string(g->hints.size()));
    } else {
        for (int32_t h : g->hints_away)
            if (const auto it = g->hints.find(h); it != g->hints.end() && it->second && valid(h)) (void)inv.invoke_void(kPromptShow, h, true);
        g->hints_away.clear();
        line("the game's button hints are back");
    }
}

void block_buttons(double t) {
    RawPad pad{};
    const bool have_pad = g->raw_state && g->raw_state(0, &pad) == 0;
    const bool typing = t < g->typing_until;
    const uint32_t shared = pad_hook::held();
    if (typing && !g->masked) {
        g->masked = true;
        const auto took = pad_hook::block();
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
        }
        if (b != g->sent_buttons) {
            g->sent_buttons = b;
            send("dmvi:pad", "{\"buttons\":" + std::to_string(b) + "}");
        }
    } else if (g->masked && t - g->mask_since > (((have_pad && pad.buttons != 0) || shared != 0) ? 2.0 : 0.6)) {
        // let go first, so the press that closed the keyboard doesn't reach the shop
        g->masked = false;
        say("typing over. Kept from the game: " + std::to_string(pad_hook::pad_reads.load() - g->pad_was) +
            " controller reads, " + std::to_string(pad_hook::key_reads.load() - g->keys_was) + " keyboard reads, " +
            std::to_string(pad_hook::strangers.load()) + " through a copy");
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
        watch_pad(t);
        block_buttons(t);
        block_keyboard();
        const vise::game::NativeInvoker inv(g->host);
        if (!inv.ready()) return;
        if (std::exchange(g->page_moved, false)) page_changed(t);
        if (!g->apply.empty()) write_plate();
        hide_hints(inv, t, t < g->typing_until);
        draw_centred(t);
        keep_style(t);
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
        run_counter(t);
        if (g->look_at_plate) { // a plate typed before this version
            g->look_at_plate = false;
            if (!inv.call<bool>(vise::natives::VEHICLE::IS_VEHICLE_STOLEN, g->vehicle)) centre(plate_text());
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
        send("dmvi:open", "{\"text\":\"" + plate_text() + "\",\"i\":" + std::to_string(g->counter.start(car)) + "}");
    } catch (...) {}
}

template <class F> F find(HMODULE m, const char* n) {
    return m ? reinterpret_cast<F>(reinterpret_cast<void*>(GetProcAddress(m, n))) : nullptr;
}

void stop() {
    if (!g) return;
    if (g->masked && g->set_mask) g->set_mask(0);
    pad_hook::unblock();
    g->center.remove(g->host);
    g->counter.stop();
    if (g->tracing) {
        g->tracer.set_enabled(g->tracer.ctx, 0);
        g->tracer.clear_filters(g->tracer.ctx);
    }
    for (auto h : {g->typing, g->done, g->keyed, g->picks})
        if (vise_handle_valid(h)) (void)g->host.unsubscribe_event(h);
    if (vise_handle_valid(g->tick)) (void)g->host.unregister_tick(g->tick);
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
        if (const auto s = vise::fill_info(info, "dmvi", "2.0-test3", "UnimpressivelyRural"); s != VISE_OK) return s;
        g = new State;
        g->host = api;
        g->events.resize(kRing);
        open_file();
        line("DMVI 2.0 test 3");
        read_centred();
        g->counter.log = [](const std::string& s) { line(s); };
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
        }
        g->block_keys = find<decltype(g->block_keys)>(GetModuleHandleW(L"ViceHook.dll"), "blockGameInput");
        line(std::string("game image ") + (g->image_base ? "found" : "not found") + ", ViceHook keyboard block " +
             (g->block_keys ? "found" : "not found"));
        const HMODULE pad = GetModuleHandleW(L"xinput1_4.dll");
        g->set_mask = find<decltype(g->set_mask)>(pad, "vise_xinput_set_compat_suppress_mask");
        g->raw_state = find<decltype(g->raw_state)>(pad, "vise_xinput_get_raw_state");
        say(g->set_mask ? "ready" : "ready, but this runner has no button mask: the shop may react while you type");
        for (const auto& [name, fn, handle] : {std::tuple{"dmvi:typing", &on_typing, &g->typing},
                                               std::tuple{"dmvi:done", &on_done, &g->done},
                                               std::tuple{"dmvi:key", &on_key, &g->keyed},
                                               std::tuple{"dmvi:pick", &on_pick, &g->picks}})
            if (const auto s = api.subscribe_event(name, fn, nullptr, handle); s != VISE_OK) { stop(); return s; }
        if (const auto s = api.register_tick(on_tick, nullptr, &g->tick); s != VISE_OK) { stop(); return s; }
        a.clear_filters(a.ctx);
        for (uint64_t h : {kItemsForSlot, kItemsOnVehicle, kShopExit, kSlotOfItem, kPromptBegin, kPromptEnd, kPromptShow,
                           kPromptDelete, kPromptText}) a.add_allow(a.ctx, h);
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
