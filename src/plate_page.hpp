// Tells when the mod shop's plate style page is open, from the calls the shop makes.
// Worked out from one logged shop visit. No game or Windows code.
#pragma once
#include <cstdint>

struct PlatePage {
    static constexpr uint32_t kStyle = 0xA239AC32u; // plate style slot
    static constexpr uint32_t kPart = 0xE6190438u;  // always asked for with it
    // Trying on a style ends with one more vehicle query up to half a second
    // later. It looks like the one made on leaving, so it is ignored.
    static constexpr double kFollowUp = 1.0;
    static constexpr double kSettle = 0.1;

    bool open = false;

    // During a tick:
    void slot_query(uint32_t slot) {
        if (slot == kStyle) style_ = true;
        else if (slot == kPart) part_ = true;
        else other_ = true;
    }
    void vehicle_query() { vehicle_ = true; }
    void shop_exit() { exit_ = true; }

    // At the end of it. True when `open` changed.
    bool end_tick(double now) {
        const bool was = open;
        if (other_ || exit_) { // another page, or every slot at once on arrival
            open = false;
            leaving_ = -1;
        } else if (style_ || part_) {
            if (style_) open = true;
            last_plate_ = now;
            leaving_ = -1;
        } else if (vehicle_ && open && leaving_ < 0 && now - last_plate_ > kFollowUp) {
            leaving_ = now;
        }
        if (open && leaving_ >= 0 && now - leaving_ >= kSettle) {
            open = false;
            leaving_ = -1;
        }
        style_ = part_ = other_ = vehicle_ = exit_ = false;
        return open != was;
    }
    void close() { open = false; leaving_ = -1; }

private:
    bool style_ = false, part_ = false, other_ = false, vehicle_ = false, exit_ = false;
    double last_plate_ = -1e9, leaving_ = -1;
};
