// DMVI (custom plates), the plugin. Works with dmvi.luau.
//
// Knows when the plate style page is open, opens the keyboard on Y / Triangle,
// keeps the shop from seeing the buttons while you type, writes the plate, has plates
// with an odd number of letters drawn centred, and finds out what the plate looks like.
// It never puts a part on a car: a new plate style is bought in the shop, by pressing the
// shop's own buttons (shop_buy.hpp).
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
#include "game_hints.hpp"
#include "shop_buy.hpp"
#include "wallet.hpp"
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
    int(WINAPI* parts_of)(vise::NativeHandle, uint32_t*, int) = nullptr; // ViceHook's
    int(WINAPI* part_off)(vise::NativeHandle, uint32_t) = nullptr;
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
constexpr int kPair = 10;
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

// The car on the plate page, for looking at its plate style.
struct ShopCar final : plate_counter::Game {
    vise::game::NativeInvoker inv{g->host};
    uint32_t current() override {
        return inv.call<uint32_t>(vise::natives::VEHICLE::_GET_CURRENT_MOD_ITEM_IN_SLOT_ON_VEHICLE, g->vehicle, plate_styles::kSlot);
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
    // The list and its pictures are there without it too: only centring needs it.
    (void)follow_plates();
    if (!g->show_styles) return;
    if (t - g->look_checked > 0.5) {
        g->look_checked = t;
        std::array<uint8_t, letter_strip::kBoxes> codes;
        codes.fill(letter_strip::kBlank);
        const std::string text = plate_text();
        for (size_t i = 0; i < text.size() && i < codes.size(); ++i) codes[i] = letter_strip::code_of(text[i]);
        plate_look::Looks::watch(codes);
    }
    if (g->picked >= 0) {
        g->counter.pick(g->picked);
        g->look_at = g->counter.chosen_item(g->picked);
        g->looked_at = t;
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
    if (!g->buyer.busy() && worn != 0 && t - g->steady_since > 1.0 && g->status_works && status != 0) {
        if (status == kApplied) g->mine = worn;
        else if (g->mine == worn) g->mine = 0;
    }
    tell_mine();
}

// Every part of the car, with ViceHook's help. Empty: can't tell.
std::vector<uint32_t> parts() {
    std::vector<uint32_t> all(1024);
    const int n = g->parts_of && g->part_off ? g->parts_of(g->vehicle, all.data(), static_cast<int>(all.size())) : 0;
    all.resize(n > 0 && n <= 1024 ? static_cast<size_t>(n) : 0);
    return all;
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
    if (g->tidy_at < 0 || t < g->tidy_at) return;
    g->tidy_at = -1;
    ShopCar car;
    if (!car.there()) return;
    const uint32_t on = car.current();
    if (g->counter.find(on) < 0) return;
    int plates = 0;
    const auto all = parts();
    for (uint32_t p : all) plates += g->counter.is_plate(p);
    if (plates < 2 || std::find(all.begin(), all.end(), on) == all.end()) return;
    for (uint32_t p : all)
        if (p != on && g->counter.is_plate(p)) line("a second plate, " + item_name(p) + (g->part_off(g->vehicle, p) ? ", taken off" : ", stays"));
    log_parts();
}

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
        ShopCar car;
        g->mine = car.there() ? car.current() : 0;
        log_parts();
        g->show_styles = car.there() && !car.inv.call<bool>(vise::natives::VEHICLE::IS_VEHICLE_STOLEN, g->vehicle);
    } else {
        g->counter.closed();
        g->tidy_at = t + 2.0;
    }
}

void write_text(const std::string& text, const std::string& more) {
    const auto ok = vise::vehicle::set_plate_text(g->host, g->vehicle, text.c_str());
    const bool good = ok && *ok;
    say((good ? "plate set to " : "the game refused plate ") + text);
    if (good) centre(text);
    send("dmvi:result", std::string("{\"ok\":") + (good ? "true" : "false") + ",\"text\":\"" + text + "\"" + more + "}");
}

// SAVE was pressed: with the plate you have, only the text changes. Another one is bought.
void write_plate(double t) {
    const std::string text = std::move(g->apply);
    g->apply.clear();
    g->check_left = 0;
    const int chosen = std::exchange(g->apply_style, -1);
    const uint32_t style = g->counter.chosen_item(chosen);
    if (g->buyer.busy()) return;
    if (style == 0 || chosen == g->counter.find(g->mine)) return write_text(text, "");
    say("to buy: " + item_name(style) + ", now " + item_name(g->mine) + ", money " + std::to_string(wallet::all()));
    g->buy_text = text;
    g->cancel = g->shut_meanwhile = false;
    g->status_tries = 0;
    if (!g->buyer.following()) g->press.stop(); // else a press on its way gets to its end
    g->buyer.begin(t, style, kApplied, g->worn, g->steady_since);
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
    if (g->buyer.following() ? g->buyer.want() != g->look_at : !same_plate(g->look_at, g->worn)) {
        if (t - g->looked_at < 0.1 || !known(g->look_at) || (g->worn != 0 && !known(g->worn))) return;
        let_controls(true);
        if (++g->let_ticks < 3) return; // the script hears of it first
        if (!g->buyer.following()) line("the shop follows: " + item_name(g->look_at));
        g->buyer.follow(t, g->look_at, kApplied);
    }
    if (!g->buyer.following()) return;
    const uint32_t before = g->worn;
    const auto end = g->buyer.tick(t, {g->worn, g->status, -1, false});
    if (end != shop_buy::End::none) {
        g->lost = true;
        g->press.stop();
        line(std::string("the shop doesn't follow: ") + shop_buy::word(end));
        let_controls(false);
    } else if (g->buyer.there() && same_plate(before, g->look_at) && !g->press.busy()) {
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
    lead_shop(t);
    if (!g->buyer.busy()) return after_buying(t);
    const uint32_t before = g->worn;
    watch_status(t);
    if (++g->heard < 4) return; // by then the script leaves the game's controls on
    if (g->worn != before) line("on the car: " + item_name(g->worn));
    const auto end = g->buyer.tick(t, {g->worn, g->status, wallet::all(), std::exchange(g->cancel, false)});
    if (end == shop_buy::End::none) return;
    g->press.stop();
    say(std::string("buying: ") + shop_buy::word(end) + ", paid " + std::to_string(g->buyer.paid()) + ", money " + std::to_string(wallet::all()));
    if (end == shop_buy::End::bought) {
        g->mine = same_plate(g->worn, g->buyer.want()) ? g->worn : g->buyer.want(); // as the shop has it
        tell_mine();
        write_text(g->buy_text, ",\"bought\":true,\"paid\":" + std::to_string(g->buyer.paid()));
        g->check_text = g->buy_text;
        g->check_at = t + 0.5;
        g->check_left = 4;
        g->after_until = t + 1.5;
        g->bought_money = wallet::all();
        g->tidy_at = t + 2;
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
    if (!car.there() || plate_text() == g->check_text) return;
    line("the plate said " + plate_text() + " again");
    (void)vise::vehicle::set_plate_text(g->host, g->vehicle, g->check_text.c_str());
}

// The game's own hints are out of the way while the full screen is open.
void hide_hints(double t) {
    g->hints.follow(t);
    g->over = t < g->typing_until ? 0 : g->over + 1;
    if (g->over == 0) g->hints.hide(t);
    else if (g->over >= 3) g->hints.show(); // one long frame is not the end
}

void block_buttons(double t) {
    RawPad pad{};
    const bool have_pad = g->raw_state && g->raw_state(0, &pad) == 0;
    const bool typing = t < g->typing_until;
    const uint32_t shared = pad_hook::held();
    if (typing && !g->masked) {
        g->masked = true;
        const auto took = pad_hook::block();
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
        }
        if (b != g->sent_buttons) {
            g->sent_buttons = b;
            send("dmvi:pad", "{\"buttons\":" + std::to_string(b) + "}");
        }
    } else if (g->masked && t - g->mask_since > (((have_pad && pad.buttons != 0) || shared != 0) ? 2.0 : 0.6)) {
        // let go first, so the press that closed the keyboard doesn't reach the shop
        g->masked = g->held_back = false;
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
        if (!g->apply.empty()) write_plate(t);
        run_buyer(t);
        check_text(t);
        tidy(t);
        hide_hints(t);
        draw_centred(t);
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
        if (!g->buyer.busy() && g->show_styles) watch_status(t);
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
    g->hints.remove(g->host);
    g->center.remove(g->host);
    g->counter.stop();
    if (g->tracing) {
        g->tracer.set_enabled(g->tracer.ctx, 0);
        g->tracer.clear_filters(g->tracer.ctx);
    }
    for (auto h : {g->typing, g->done, g->keyed, g->picks, g->cancels})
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
        if (const auto s = vise::fill_info(info, "dmvi", "1.0.0-beta.2", "UnimpressivelyRural"); s != VISE_OK) return s;
        g = new State;
        g->host = api;
        g->events.resize(kRing);
        open_file();
        line("DMVI 1.0.0-beta.2");
        read_centred();
        g->counter.log = [](const std::string& s) { line(s); };
        g->hints.log = g->counter.log;
        g->buyer.log = g->counter.log;
        g->buyer.press = [](uint32_t button, double seconds) { g->press.down(button, now(), seconds); };
        g->buyer.pressing = [] { return g->press.busy(); };
        g->buyer.stuck = [] { return g->press.stuck(now()); };
        g->buyer.place = [](uint32_t item) { return g->counter.place(item); };
        g->buyer.same = &same_plate;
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
            line(wallet::find(g->image_base) ? "the money can be read" : "the money can't be read");
        }
        const HMODULE vicehook = GetModuleHandleW(L"ViceHook.dll");
        g->block_keys = find<decltype(g->block_keys)>(vicehook, "blockGameInput");
        g->parts_of = find<decltype(g->parts_of)>(vicehook, "getVehicleParts");
        g->part_off = find<decltype(g->part_off)>(vicehook, "removeVehiclePart");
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
