// Buys a plate style in the shop, by working the shop's own menu: to the right group of
// plates, to the plate, BUY. So the shop itself takes the money, puts the plate on and keeps
// it. DMVI never puts a part on the car: a plate put on behind the shop's back is not paid
// for, comes out too small, and the shop doesn't know about it.
//
// The shop puts the plate you look at on the car a moment later, so what the car wears tells
// which one that is. Along a row it counts its steps and doesn't wait for each plate, and then
// checks where it is. BUY is only pressed once the right plate is on the car and has been for
// a moment. No game or Windows code in here.
//
// The shop's own option for the plate mount (up on the D-pad) is worked in the same way, before
// BUY. It is sold together with the plate, and the shop only keeps what was bought.
//
// While you browse in DMVI the shop is led along to the plate you look at (`follow`), with
// the same presses but without BUY. So it is mostly there already when you do buy.
#pragma once
#include <cstdint>
#include <cstdio>
#include <functional>
#include <map>
#include <string>

namespace shop_buy {

// Buttons, as XInput has them.
enum Button : uint32_t { kUp = 0x0001, kLeft = 0x0004, kRight = 0x0008, kPrevGroup = 0x0100, kNextGroup = 0x0200, kBuy = 0x1000 };

// Where a plate is in the shop: which group and which place in it. -1: not known.
struct Place { int group = -1, index = -1; };

// What can be seen each tick.
struct Sees {
    uint32_t worn = 0;   // the plate on the car
    uint32_t status = 0; // the shop's word under the plates ("Applied", "Not owned"), as a number. 0: not found
    int64_t money = -1;  // wallet and bank together. -1: not known
    bool cancel = false; // the player wants to stop
    int mount = -1;      // around the plate: 1 something, 0 nothing, -1 no part at all
};

enum class End { none, bought, cancelled, not_found, not_sold, no_controller };

class Buyer {
public:
    std::function<void(uint32_t button, double seconds)> press;
    std::function<bool()> pressing, stuck; // still busy with a press; the game doesn't read the controller
    std::function<Place(uint32_t item)> place;
    // What the game asks is hidden behind this screen. If it doesn't take the answer like that, it is shown.
    std::function<void()> reveal = [] {};
    // Whether two parts are the same plate. The game has most plates twice, and for some of
    // them (Ambrosia Copperheads) the shop puts the other one on the car.
    std::function<bool(uint32_t, uint32_t)> same = [](uint32_t a, uint32_t b) { return a == b; };
    std::function<void(const std::string&)> log = [](const std::string&) {};

    static constexpr double kLoads = 3.0;  // how long the shop may take to put the next plate on
    static constexpr double kRests = 0.08; // how long a plate has to be on before a press that counts from it
    static constexpr double kLate = 0.7;   // no new plate for this long after a press: this is where it is
    static constexpr double kSure = 0.3;   // after a press before BUY
    static constexpr double kTooLong = 60;

    bool busy() const { return step_ != Step::idle && buying_; } // buying
    bool following() const { return step_ != Step::idle && !buying_; }
    // To this neighbour of the plate and back, so that the shop puts the plate on once more.
    void again(double now, uint32_t neighbour) {
        if (step_ == Step::idle || neighbour == 0 || paying()) return;
        const uint32_t goal = want();
        aim(now, neighbour);
        after_ = goal;
    }
    // Nothing left to do: the shop shows the plate it was led to.
    bool there() const { return following() && after_ == 0 && step_ == Step::look && same(worn_, want_); }
    bool paying() const { return step_ == Step::pay || step_ == Step::settle; }
    int64_t paid() const { return paid_; }
    uint32_t want() const { return after_ != 0 ? after_ : want_; }

    // `applied`: the number the status word has for the plate that is yours already.
    // `worn`, `since`: the plate on the car and since when, if that is known.
    void begin(double now, uint32_t want, uint32_t applied, uint32_t worn = 0, double since = 0) {
        if (following()) { // most of the way is done
            aim(now, want);
            buying_ = true;
            return;
        }
        start(now, want, applied);
        if (worn != 0) worn_ = worn, since_ = since, first_ = false;
        buying_ = true;
    }
    // After begin: with the shop's plate mount on or off. -1: as it is.
    void mount(int on) { mount_ = on, ups_ = 0; }
    // Leads the shop to this plate and stays there. Can be called again with another one.
    void follow(double now, uint32_t want, uint32_t applied) {
        if (busy()) return;
        if (following()) return aim(now, want);
        start(now, want, applied);
        buying_ = false;
    }
    void stop() { step_ = Step::idle; }

    End tick(double now, const Sees& s) {
        if (step_ == Step::idle) return End::none;
        if (s.worn != worn_ || first_) worn_ = s.worn, since_ = now, first_ = false;
        if (stuck()) return over(End::no_controller);
        if (s.cancel && buying_ && !paying()) return over(End::cancelled);
        if (buying_ && now - began_ > kTooLong) return over(paying() ? End::not_sold : End::not_found);
        if (pressing()) return End::none;
        switch (step_) {
        case Step::look: return look(now, s);
        case Step::moved:
            // Between two plates the car has none for a moment.
            if (s.worn != 0 && s.worn != before_) misses_ = 0, step_ = Step::look;
            else if (now - pressed_ > kLoads) missed();
            return End::none;
        case Step::row: return row(now, s);
        case Step::mount:
            if (s.mount == mount_ || now - pressed_ > 1) {
                if (s.mount == mount_) pressed_ = now; // the word under the plates changes too
                step_ = Step::look;
            }
            return End::none;
        case Step::tabs: return tabs(now, s);
        case Step::pay:
            if (sold(s)) {
                paid_ = s.money >= 0 && money_ >= 0 ? money_ - s.money : 0;
                if (paid_ > 0) return over(End::bought); // the money is gone, so it is yours
                sold_at_ = now;
                step_ = Step::settle;
            } else if (now - pressed_ > (tries_ == 1 ? 0.4 : tries_ == 2 ? 1.0 : 2.5)) {
                // On a car that has a text of its own, the shop asks "Buy and change?". The second press says yes.
                if (tries_ == 1) buy(now);
                else if (tries_ == 2) reveal(), buy(now);
                // Without a word or an amount to go by, the presses are all there is.
                else if (s.status == 0 && s.money < 0) return over(End::bought);
                else return over(End::not_sold);
            }
            return End::none;
        case Step::settle: // the shop gets a moment to put the plate on for good
            if (now - sold_at_ < (s.status != 0 && s.status == applied_ ? 0.1 : s.status == 0 ? 0.4 : 1.0)) return End::none;
            if (s.money >= 0 && money_ > s.money) paid_ = money_ - s.money;
            return over(End::bought);
        default: return End::none;
        }
    }

private:
    enum class Step { idle, look, moved, row, tabs, mount, pay, settle };

    void start(double now, uint32_t want, uint32_t applied) {
        want_ = want;
        applied_ = applied;
        step_ = Step::look;
        began_ = since_ = now;
        pressed_ = -10;
        worn_ = before_ = 0;
        first_ = true;
        turn_ = misses_ = presses_ = tries_ = 0;
        after_ = 0;
        mount_ = -1, ups_ = 0;
        visits_.clear();
        paid_ = 0;
    }
    void aim(double now, uint32_t want) {
        if (want != want_) turn_ = 0;
        want_ = want;
        after_ = 0;
        began_ = now;
        misses_ = presses_ = 0;
        visits_.clear();
    }
    End over(End e) {
        step_ = Step::idle;
        return e;
    }
    bool sold(const Sees& s) const {
        return (s.status != 0 && s.status == applied_) || (money_ >= 0 && s.money >= 0 && s.money < money_);
    }
    // On a plate that is yours already it does nothing.
    void buy(double now) {
        ++tries_;
        pressed_ = now;
        step_ = Step::pay;
        log(tries_ == 1 ? "shop: BUY" : "shop: BUY again");
        press(kBuy, 0.08);
    }
    void move(double now, uint32_t button, const char* name) {
        ++presses_;
        before_ = worn_;
        pressed_ = now;
        step_ = Step::moved;
        log(std::string("shop: ") + name);
        press(button, 0.05);
    }
    // Along a row whose places are known, one press after the other.
    End row(double now, const Sees& s) {
        const Place to = place(want_);
        if (to.group == group_ && to.index != at_) {
            const bool right = to.index > at_;
            at_ += right ? 1 : -1;
            move(now, right ? kRight : kLeft, right ? "right" : "left");
            step_ = Step::row;
            return End::none;
        }
        if (s.worn == 0) {
            if (now - pressed_ > kLoads) missed();
            return End::none;
        }
        const Place is = place(s.worn);
        const bool here = same(s.worn, want_) || (is.group == group_ && is.index == at_); // the plate has caught up
        if (here || now - (since_ > pressed_ ? since_ : pressed_) > kLate) step_ = Step::look;
        return End::none;
    }
    // To another group, over the ones between.
    End tabs(double now, const Sees& s) {
        if (at_ != 0) {
            const bool next = at_ > 0;
            at_ -= next ? 1 : -1;
            move(now, next ? kNextGroup : kPrevGroup, next ? "next group" : "group before");
            step_ = Step::tabs;
            return End::none;
        }
        const int is = s.worn != 0 ? place(s.worn).group : -1;
        if (is >= 0 && is == goal_) misses_ = 0, step_ = Step::look;
        else if (s.worn != 0 && s.worn != before_ && now - (since_ > pressed_ ? since_ : pressed_) > 1.0) step_ = Step::look;
        else if (now - pressed_ > kLoads) missed();
        return End::none;
    }
    // Nothing happened: the end of the row, on that side.
    void missed() {
        ++misses_;
        turn_ = turn_ != 0 ? -turn_ : last_ > 0 ? -1 : 1;
        log("shop: nothing changed");
        step_ = Step::look;
    }
    End look(double now, const Sees& s) {
        const double on = now - since_;
        if (same(s.worn, want_)) {
            if (after_ != 0) {
                if (on >= 0.12) aim(now, after_);
                return End::none;
            }
            if (!buying_) return End::none; // only led here
            if (on < 0.12 || now - pressed_ < (ups_ > 0 ? 0.7 : kSure)) return End::none;
            if (mount_ >= 0 && s.mount != mount_ && (s.mount >= 0 || mount_ == 1 || ups_ > 0)) {
                if (ups_ < 3) {
                    ++ups_;
                    pressed_ = now;
                    step_ = Step::mount;
                    log("shop: plate mount");
                    press(kUp, 0.05);
                    return End::none;
                }
                log("shop: the plate mount doesn't change");
                mount_ = -1;
            }
            if (s.status != 0 && s.status == applied_) { // it is yours already
                log("shop: this plate is on the car already");
                return over(End::bought);
            }
            money_ = s.money;
            buy(now);
            return End::none;
        }
        if (on < kRests || now - pressed_ < kRests) return End::none;
        if (misses_ >= 4 || presses_ > 60) return over(End::not_found);
        // Back at the same plate again and again: the way there isn't what it seems.
        if (s.worn != 0 && ++visits_[s.worn] > 3) {
            log("shop: going back and forth");
            return over(End::not_found);
        }
        const Place is = place(s.worn), to = place(want_);
        if (is.group != group_) group_ = is.group, turn_ = 0;
        if (is.group >= 0 && to.group >= 0 && is.group != to.group) {
            last_ = to.group > is.group ? 1 : -1;
            if (turn_ == 0) {
                at_ = to.group - is.group, goal_ = to.group;
                return tabs(now, s);
            }
            last_ = turn_;
            move(now, last_ > 0 ? kNextGroup : kPrevGroup, last_ > 0 ? "next group" : "group before");
        } else {
            if (turn_ == 0 && is.index >= 0 && to.index >= 0 && is.group == to.group && is.index != to.index) {
                at_ = is.index;
                return row(now, s);
            }
            last_ = turn_ != 0 ? turn_ : is.index >= 0 && to.index >= 0 && to.index < is.index ? -1 : 1;
            move(now, last_ > 0 ? kRight : kLeft, last_ > 0 ? "right" : "left");
        }
        return End::none;
    }

    Step step_ = Step::idle;
    uint32_t want_ = 0, after_ = 0, applied_ = 0, worn_ = 0, before_ = 0;
    double began_ = 0, since_ = 0, pressed_ = -10, sold_at_ = 0;
    bool first_ = true, buying_ = false;
    int mount_ = -1, ups_ = 0; // how the plate mount should be, and the presses for it
    int turn_ = 0, last_ = 1, misses_ = 0, presses_ = 0, tries_ = 0, group_ = -2;
    int at_ = 0, goal_ = 0; // where in the row it should be by now; groups still to go, and to which
    int64_t money_ = -1, paid_ = 0;
    std::map<uint32_t, int> visits_; // how often it stopped at each plate
};

inline const char* word(End e) {
    switch (e) {
    case End::bought: return "bought";
    case End::cancelled: return "cancelled";
    case End::not_found: return "not found";
    case End::not_sold: return "not sold";
    case End::no_controller: return "no controller";
    default: return "";
    }
}

} // namespace shop_buy
