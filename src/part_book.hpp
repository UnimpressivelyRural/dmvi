// The game's list of vehicle parts, for two things about plates that no call tells:
// - the mark that decides whether the game's own add and remove calls take a part, and
// - which pictures a plate uses, so it can be shown before any car has worn it.
//
// Where the list is and what the mark does: ViceHook (MIT, docs/research/vehicle-parts.md).
// Where a plate's pictures are in its entry isn't known. The 38 plates of the shop have
// known pictures, so the way to those is looked for in one entry, and only used if it leads
// to the right pictures in nearly all of them.
#pragma once
#include <algorithm>
#include <array>
#include <chrono>
#include <functional>
#include <map>
#include <set>
#include <vector>
#include "plate_center.hpp"

namespace part_book {

constexpr uint64_t kList = 0xAB83EB8, kBase = 0xAB83EC0; // global pointers
constexpr size_t kCount = 0x14, kPlaces = 0x18, kId = 0x20, kMark = 0x19;

struct Pictures {
    uint64_t back = 0, letters = 0, relief = 0;
};

class Book {
public:
    std::function<void(const std::string&)> log = [](const std::string&) {};

    // `known`: plates and their pictures. `wanted`: the ones to find out about.
    void open(uint64_t image, std::map<uint32_t, Pictures> known, std::vector<uint32_t> wanted) {
        image_ = image;
        known_ = std::move(known);
        wanted_ = std::move(wanted);
        for (const auto& [item, p] : known_) want_.insert(item);
        want_.insert(wanted_.begin(), wanted_.end());
        stage_ = image == 0 ? Stage::done : Stage::list;
    }
    bool done() const { return stage_ == Stage::done; }
    // A little work each tick, about a millisecond. True once, when it is done.
    bool step() {
        if (stage_ == Stage::done) return false;
        const auto until = std::chrono::steady_clock::now() + std::chrono::microseconds(1000);
        do {
            if (stage_ == Stage::list) list();
            else if (stage_ == Stage::entries) entries();
            else if (stage_ == Stage::search) search();
        } while (stage_ != Stage::done && std::chrono::steady_clock::now() < until);
        return stage_ == Stage::done;
    }
    // What was found for the wanted ones.
    const std::map<uint32_t, Pictures>& found() const { return found_; }

    // Whether the game's calls take this part. -1: not in the list.
    int marked(uint32_t item) const {
        uint8_t v = 0;
        const uint64_t at = entry(item);
        return at != 0 && plate_center::get(at + kMark, v) ? v : -1;
    }
    // The game's calls take these parts as long as this lives.
    class Allow {
    public:
        Allow(const Book& book, std::initializer_list<uint32_t> items) {
            for (uint32_t item : items) {
                const uint64_t at = book.entry(item);
                if (at == 0 || book.marked(item) != 0 || n_ == at_.size()) continue;
                MEMORY_BASIC_INFORMATION m{};
                auto* mark = reinterpret_cast<uint8_t*>(at + kMark);
                if (VirtualQuery(mark, &m, sizeof m) == 0 || m.State != MEM_COMMIT || (m.Protect & (PAGE_READWRITE | PAGE_EXECUTE_READWRITE)) == 0) continue;
                *mark = 1;
                at_[n_++] = mark;
            }
        }
        ~Allow() { while (n_ > 0) *at_[--n_] = 0; }
        Allow(const Allow&) = delete;
        Allow& operator=(const Allow&) = delete;

    private:
        std::array<uint8_t*, 4> at_{};
        size_t n_ = 0;
    };

    // Every part of the game, one after the other. 0: past the end or an empty place.
    uint32_t size() const { return count_; }
    uint64_t at(uint32_t i) const {
        uint32_t place = 0;
        return places_ != 0 && i < count_ && plate_center::get(places_ + uint64_t(i) * 4, place) && place != 0 ? base_ + place : 0;
    }

private:
    enum class Stage { list, entries, search, done };
    // From an entry over at most two pointers to a picture's number.
    struct Way {
        std::array<uint16_t, 3> at{};
        uint8_t depth = 0; // how many of `at` are pointers
        bool operator<(const Way& o) const { return std::tie(depth, at) < std::tie(o.depth, o.at); }
    };
    struct Node { uint64_t at; Way way; };
    static constexpr size_t kBlock = 0x180, kMostNodes = 6000;

    uint64_t image_ = 0, places_ = 0, base_ = 0;
    uint32_t count_ = 0, next_ = 0;
    std::map<uint32_t, Pictures> known_, found_;
    std::vector<uint32_t> wanted_;
    std::set<uint32_t> want_;
    std::map<uint32_t, uint64_t> at_;
    Stage stage_ = Stage::done;
    std::vector<Node> nodes_;
    size_t node_ = 0;
    int tries_ = 0;
    std::set<Way> ways_[3];
    std::vector<uint32_t> samples_;

    uint64_t entry(uint32_t item) const {
        const auto i = at_.find(item);
        uint32_t id = 0;
        return i != at_.end() && plate_center::get(i->second + kId, id) && id == item ? i->second : 0;
    }
    void end(const std::string& why) {
        log("part list: " + why);
        stage_ = Stage::done;
        nodes_.clear();
    }
    void list() {
        uint64_t list = 0;
        if (!plate_center::get(image_ + kList, list) || !plate_center::get(image_ + kBase, base_) || base_ == 0 ||
            !plate_center::get(list + kCount, count_) || !plate_center::get(list + kPlaces, places_) || count_ == 0 || count_ > 1u << 20)
            return end("not where it was expected");
        stage_ = Stage::entries;
    }
    void entries() {
        std::array<uint32_t, 64> places{};
        const uint32_t n = std::min<uint32_t>(64, count_ - next_);
        for (uint32_t i = 0; i < n; ++i)
            if (!plate_center::get(places_ + uint64_t(next_ + i) * 4, places[i])) return end("can't be read");
        for (uint32_t i = 0; i < n; ++i) {
            uint32_t id = 0;
            if (places[i] != 0 && plate_center::get(base_ + places[i] + kId, id) && want_.contains(id)) at_[id] = base_ + places[i];
        }
        next_ += n;
        if (next_ < count_) return;
        log("part list: " + std::to_string(count_) + " parts, " + std::to_string(at_.size()) + " of " + std::to_string(want_.size()) + " plates in it");
        for (const auto& [item, p] : known_)
            if (entry(item) != 0) samples_.push_back(item);
        if (samples_.size() < 10) return end("too few known plates in it");
        stage_ = Stage::search;
        begin();
    }
    void begin() {
        nodes_.assign(1, {entry(samples_[size_t(tries_) * samples_.size() / 3]), {}});
        node_ = 0;
    }
    static size_t block(uint64_t at, std::array<uint8_t, kBlock>& out) {
        // The end may be past what is there: then a shorter piece.
        for (size_t n = kBlock; n >= 0x40; n /= 2) {
            SIZE_T got = 0;
            if (at >= 0x10000 && ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(at), out.data(), n, &got) != 0 && got == n) return n;
        }
        return 0;
    }
    void search() {
        const Pictures want = known_.at(samples_[size_t(tries_) * samples_.size() / 3]);
        const uint64_t keys[3] = {want.back, want.letters, want.relief};
        if (node_ < nodes_.size()) {
            const Node node = nodes_[node_++];
            std::array<uint8_t, kBlock> b;
            const size_t n = block(node.at, b);
            for (size_t o = 0; o + 8 <= n; o += 4) {
                uint64_t v;
                std::memcpy(&v, b.data() + o, 8);
                Way way = node.way;
                way.at[way.depth] = static_cast<uint16_t>(o);
                for (int k = 0; k < 3; ++k)
                    if (keys[k] != 0 && v == keys[k]) ways_[k].insert(way);
                if (way.depth < 2 && o % 8 == 0 && v >= 0x10000 && v < 1ull << 47 && v % 4 == 0 && nodes_.size() < kMostNodes) {
                    ++way.depth;
                    nodes_.push_back({v, way});
                }
            }
            return;
        }
        // Everything near this entry was looked at.
        Way best[3];
        size_t right[3]{};
        for (int k = 0; k < 3; ++k)
            for (const Way& w : ways_[k]) {
                size_t good = 0;
                for (uint32_t item : samples_) good += follow(item, w) == key(known_.at(item), k);
                if (good > right[k]) right[k] = good, best[k] = w;
            }
        const auto sure = [&](int k) { return right[k] * 10 >= samples_.size() * 9; };
        if (!sure(0) && ++tries_ < 3) return begin();
        std::string s;
        for (int k = 0; k < 3; ++k) {
            char t[80];
            std::snprintf(t, sizeof t, "%s%zu of %zu at %u:%X:%X:%X", k ? ", " : "", right[k], samples_.size(), best[k].depth, best[k].at[0], best[k].at[1], best[k].at[2]);
            s += t;
        }
        log("part list: pictures right for " + s);
        if (!sure(0)) return end("the plates' pictures weren't found in it");
        for (uint32_t item : wanted_) {
            Pictures p;
            p.back = follow(item, best[0]);
            if (sure(1)) p.letters = follow(item, best[1]);
            if (sure(2)) p.relief = follow(item, best[2]);
            if (p.back != 0 || p.letters != 0) found_[item] = p;
        }
        end("pictures of " + std::to_string(found_.size()) + " of " + std::to_string(wanted_.size()) + " other plates");
    }
    static uint64_t key(const Pictures& p, int k) { return k == 0 ? p.back : k == 1 ? p.letters : p.relief; }
    uint64_t follow(uint32_t item, const Way& w) const {
        uint64_t at = entry(item), v = 0;
        for (int i = 0; i <= w.depth && at != 0; ++i) {
            if (!plate_center::get(at + w.at[size_t(i)], v)) return 0;
            at = v;
        }
        return at;
    }
};

} // namespace part_book
