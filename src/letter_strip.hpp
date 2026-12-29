// Lays out a plate's text on a letter sheet of its own, exactly centred.
//
// The game draws a plate as 8 boxes and copies one cell of a letter sheet (16 by 4
// cells) into each, so text with an odd number of letters always sits half a letter
// off. Here the whole text is drawn, centred, over the first 8 cells of a new sheet.
// A plate that shows cells 0 to 7 in order then shows the text centred.
// No game or Windows code.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace letter_strip {

constexpr int kCols = 16, kRows = 4, kBoxes = 8;
constexpr uint8_t kBlank = 0x3F; // the game's code for a space

struct Sheet {
    int width = 0, height = 0;
    const uint8_t* rgba = nullptr;
};

// The game's code for a character: 0-9, then A-Z.
inline uint8_t code_of(char c) {
    if (c >= '0' && c <= '9') return static_cast<uint8_t>(c - '0');
    if (c >= 'A' && c <= 'Z') return static_cast<uint8_t>(c - 'A' + 10);
    if (c >= 'a' && c <= 'z') return static_cast<uint8_t>(c - 'a' + 10);
    return kBlank;
}

// A plate's codes without the spaces around them.
struct Text {
    uint8_t code[kBoxes];
    int first = 0, length = 0;
    bool off_centre() const { return length > 0 && 2 * first + length != kBoxes; }
    uint64_t key() const {
        uint64_t k;
        std::memcpy(&k, code, 8);
        return k;
    }
};
// Everything past Z is empty on the game's sheets, and not every plate style uses the same
// one of those for a space.
inline Text trim(const uint8_t raw[kBoxes]) {
    uint8_t codes[kBoxes];
    for (int i = 0; i < kBoxes; ++i) codes[i] = raw[i] < 36 ? raw[i] : kBlank;
    Text t;
    std::memset(t.code, kBlank, sizeof t.code);
    int a = 0, b = kBoxes;
    while (a < b && codes[a] == kBlank) ++a;
    while (b > a && codes[b - 1] == kBlank) --b;
    t.first = a;
    t.length = b - a;
    std::memcpy(t.code, codes + a, static_cast<size_t>(b - a));
    return t;
}

// Where the rows of letters are, as a share of the sheet's height. Measured from the
// letters, because the material's numbers (4 rows, 0.24 high) allow for two answers.
struct Rows {
    float pitch = 0.25f;
    bool upward = false; // row 0 at the bottom
    int empty = kBlank;  // a cell with nothing in it
    bool usable = false; // which way up is known, so a best guess is there
    bool sure = false;
    float measured = 0;
    int channel = 0, edge = 128, ink = 255; // where the letters are drawn, and from which value on
    float top(int row) const { return (upward ? kRows - 1 - row : row) * pitch; }
};

inline Rows measure(const Sheet& s) {
    Rows out;
    const int cw = s.width / kCols;
    if (cw < 4 || s.height < 16) return out;
    const auto px = [&](int x, int y, int ch) { return static_cast<int>(s.rgba[(size_t(y) * s.width + x) * 4 + ch]); };
    int channel = 0, best = -1;
    for (int ch = 0; ch < 4; ++ch) {
        int lo = 255, hi = 0;
        for (int y = 0; y < s.height; ++y)
            for (int x = 0; x < s.width; ++x) lo = std::min(lo, px(x, y, ch)), hi = std::max(hi, px(x, y, ch));
        if (hi - lo > best) best = hi - lo, channel = ch;
    }
    if (best < 40) return out;
    // How much there is to see in a cell, by its place on the picture.
    const auto spread = [&](int col, int line) {
        int lo = 255, hi = 0;
        for (int y = line * s.height / 4 + s.height / 32; y < (line + 1) * s.height / 4 - s.height / 32; ++y)
            for (int x = col * cw + cw / 8; x < (col + 1) * cw - cw / 8; ++x)
                lo = std::min(lo, px(x, y, channel)), hi = std::max(hi, px(x, y, channel));
        return hi - lo;
    };
    const int last_down = spread(15, 3), last_up = spread(15, 0); // code 0x3F is a space, 0x0F is F
    if (last_down * 3 < last_up) out.upward = false;
    else if (last_up * 3 < last_down) out.upward = true;
    else return out;
    out.usable = true;
    const int blank = px(15 * cw + cw / 2, (out.upward ? 0 : 3) * s.height / 4 + s.height / 8, channel);
    int ink = blank;
    for (int y = 0; y < s.height; ++y)
        for (int x = 0; x < s.width; ++x)
            if (std::abs(px(x, y, channel) - blank) > std::abs(ink - blank)) ink = px(x, y, channel);
    const int edge = (blank < 128) != (ink < 128) ? 128 : (blank + ink) / 2;
    out.channel = channel;
    out.edge = edge;
    out.ink = ink;
    // The top line of a letter: up from its middle to the first line without ink. Not down
    // from the cell's top, where a tall letter of the row above can still show. Only for
    // letters with ink on every line and a flat top.
    const auto top_of = [&](int code) -> float {
        const int row = code / kCols, line = out.upward ? kRows - 1 - row : row;
        const auto has_ink = [&](int y) {
            for (int x = (code % kCols) * cw; x < (code % kCols + 1) * cw; ++x)
                if ((px(x, y, channel) < edge) != (blank < edge)) return true;
            return false;
        };
        int y = static_cast<int>((static_cast<float>(line) + 0.5f) * 0.245f * static_cast<float>(s.height));
        if (!has_ink(y)) return -1;
        while (y > 0 && has_ink(y - 1)) --y;
        return static_cast<float>(y);
    };
    const auto row_top = [&](const char* letters) {
        float sum = 0;
        int n = 0;
        for (const char* c = letters; *c; ++c)
            if (const float y = top_of(code_of(*c)); y >= 0) sum += y, ++n;
        return n == 0 ? -1.0f : sum / static_cast<float>(n);
    };
    const float a = row_top("BDEF"), b = row_top("HIKLMNPRTUV"), c = row_top("WXYZ");
    if (a < 0 || b < 0 || c < 0) return out;
    out.measured = std::abs(c - a) / 2 / static_cast<float>(s.height);
    if (std::abs(std::abs(b - a) / static_cast<float>(s.height) - out.measured) > 0.02f) return out;
    out.pitch = std::abs(out.measured - 0.24f) < std::abs(out.measured - 0.25f) ? 0.24f : 0.25f;
    out.sure = std::abs(out.measured - out.pitch) < 0.006f;
    return out;
}

// The new sheet: same size as the game's, the text over the first 8 cells of row 0, the
// rest empty.
inline std::vector<uint8_t> make(const Sheet& s, const Rows& rows, const Text& text) {
    std::vector<uint8_t> out(size_t(s.width) * s.height * 4);
    const int cw = s.width / kCols;
    const float h = static_cast<float>(s.height);
    const auto at = [&](int x, float y) { // between two lines of the sheet
        const float v = std::clamp(y, 0.0f, h - 1);
        const int y0 = static_cast<int>(v), y1 = std::min(y0 + 1, s.height - 1);
        const float f = v - static_cast<float>(y0);
        const uint8_t *p = s.rgba + (size_t(y0) * s.width + x) * 4, *q = s.rgba + (size_t(y1) * s.width + x) * 4;
        uint32_t c = 0;
        for (int k = 0; k < 4; ++k)
            c |= static_cast<uint32_t>(static_cast<float>(p[k]) * (1 - f) + static_cast<float>(q[k]) * f + 0.5f) << (8 * k);
        return c;
    };
    const uint32_t empty = at((rows.empty % kCols) * cw + cw / 2, (rows.top(rows.empty / kCols) + rows.pitch / 2) * h);
    for (size_t i = 0; i < out.size(); i += 4) std::memcpy(&out[i], &empty, 4);

    const int start = (kBoxes - text.length) * cw / 2; // where the text begins, in pixels
    const int y0 = static_cast<int>(std::lround(rows.top(0) * h)), lines = static_cast<int>(rows.pitch * h);
    for (int y = 0; y < lines && y0 + y < s.height; ++y)
        for (int x = 0; x < text.length * cw; ++x) {
            const int code = text.code[x / cw];
            if (code == kBlank) continue;
            const uint32_t c = at((code % kCols) * cw + x % cw, rows.top(code / kCols) * h + static_cast<float>(y));
            std::memcpy(&out[(size_t(y0 + y) * s.width + start + x) * 4], &c, 4);
        }
    return out;
}

} // namespace letter_strip
