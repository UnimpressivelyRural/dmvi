// A size for each picture that no picture of ours had before.
//
// Some runners (Vodka-Continued since its native renderer) remember the pictures a mod makes
// by where they are in memory and what they are: size, format. When a picture is thrown away
// and the next one of the same size gets its memory, such a runner may go on showing the
// first one. So the letters on the car showed a plate looked at earlier, and the big plate
// another one than chosen. A picture is only ever drawn as a whole or by shares of it, so a
// few lines more make no difference to see, and then it can't be taken for another.
// No game or Windows code.
#pragma once
#include <algorithm>
#include <cstdint>
#include <mutex>
#include <set>
#include <utility>
#include <vector>

namespace fresh_size {

struct Size { int width = 0, height = 0; };

inline std::mutex guard;
inline std::set<std::pair<int, int>> used;

// A little bigger than asked for. Wide pictures only grow in height, which is quicker to draw.
inline Size take(int width, int height) {
    constexpr int kStep = 4, kMost = 48;
    const std::lock_guard lock(guard);
    for (int round = 0; round < 2; ++round) {
        for (int more = 1; more <= kMost; ++more)
            for (int w = width >= 1024 ? 0 : more; w >= 0; --w) {
                const Size s{width + w * kStep, height + (more - w) * kStep};
                if (used.emplace(s.width, s.height).second) return s;
            }
        // More than a thousand pictures: the first ones are long forgotten.
        std::erase_if(used, [&](const auto& s) { return s.first >= width && s.first <= width + kMost * kStep && s.second >= height && s.second <= height + kMost * kStep; });
    }
    return {width, height};
}

// The picture wasn't made after all.
inline void give_back(Size s) {
    const std::lock_guard lock(guard);
    used.erase({s.width, s.height});
}

// The same picture in another size, RGBA8, blended between its pixels.
#if defined(__GNUC__) && !defined(__clang__)
__attribute__((optimize("O3")))
#endif
inline std::vector<uint8_t> resized(const uint8_t* from, int w, int h, Size to) {
    std::vector<uint8_t> out(size_t(to.width) * to.height * 4);
    struct Mix { int a, b; uint32_t part; }; // between a and b, in 256ths
    const auto mix = [](int i, int is, int was) {
        const float at = std::clamp((static_cast<float>(i) + 0.5f) * static_cast<float>(was) / static_cast<float>(is) - 0.5f, 0.0f, static_cast<float>(was - 1));
        const int a = static_cast<int>(at);
        return Mix{a, std::min(a + 1, was - 1), static_cast<uint32_t>((at - static_cast<float>(a)) * 256)};
    };
    std::vector<Mix> across(static_cast<size_t>(to.width));
    for (int x = 0; x < to.width; ++x) across[size_t(x)] = mix(x, to.width, w);
    std::vector<uint32_t> line(size_t(w) * 4); // one line between two of the picture, times 256
    for (int y = 0; y < to.height; ++y) {
        const Mix m = mix(y, to.height, h);
        const uint8_t *p = from + size_t(m.a) * w * 4, *q = from + size_t(m.b) * w * 4;
        uint8_t* o = out.data() + size_t(y) * to.width * 4;
        if (to.width == w) { // small numbers only, for the compiler to do many at once
            const auto pp = static_cast<uint16_t>(256 - m.part), qq = static_cast<uint16_t>(m.part);
            for (size_t i = 0; i < line.size(); ++i) o[i] = static_cast<uint8_t>(static_cast<uint16_t>(p[i] * pp + q[i] * qq + 128) >> 8);
            continue;
        }
        for (size_t i = 0; i < line.size(); ++i) line[i] = p[i] * (256 - m.part) + q[i] * m.part;
        for (int x = 0; x < to.width; ++x) {
            const Mix& c = across[size_t(x)];
            for (size_t k = 0; k < 4; ++k)
                o[size_t(x) * 4 + k] = static_cast<uint8_t>((line[size_t(c.a) * 4 + k] * (256 - c.part) + line[size_t(c.b) * 4 + k] * c.part + 32768) >> 16);
        }
    }
    return out;
}

} // namespace fresh_size
