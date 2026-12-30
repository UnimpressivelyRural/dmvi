// dmvi-report.txt: the one file to send when something goes wrong. It holds DMVI's own log of
// the last sessions, what else was installed, and what VISE's log had to say about problems.
// The names of Windows users are taken out of it. No game or Windows code in here.
#pragma once
#include <string>
#include <string_view>

namespace report {

constexpr std::string_view kStart = "======== DMVI ";
constexpr size_t kKeep = 4, kLongest = 160 << 10; // sessions before this one, and the most of each

inline std::string head() {
    return "DMVI report. If something goes wrong, send this file, and say what you did and what you saw.\r\n"
           "It holds what DMVI did in the last 5 sessions, including the plates you wrote, and which other mods were installed.\r\n"
           "Newest session last.\r\n\r\n";
}

// C:\Users\Name\... becomes C:\Users\...\...
inline std::string no_names(std::string s) {
    const auto low = [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c == '/' ? '\\' : c; };
    constexpr std::string_view users = "\\users\\";
    for (size_t at = 0; at + users.size() <= s.size(); ++at) {
        size_t k = 0;
        while (k < users.size() && low(s[at + k]) == users[k]) ++k;
        if (k < users.size()) continue;
        size_t from = at + users.size(), to = from;
        while (to < s.size() && s[to] != '\\' && s[to] != '/' && s[to] != '\'' && s[to] != '"' && s[to] != '\r' && s[to] != '\n') ++to;
        s.replace(from, to - from, "...");
    }
    return s;
}

// What to keep of the file that is there: the last few sessions, each not too long.
inline std::string keep(std::string_view old) {
    std::string out;
    size_t from = old.size();
    for (size_t n = 0; n < kKeep && from > 0; ++n) {
        const size_t at = old.rfind(kStart, from - 1);
        if (at == old.npos) break;
        const std::string_view one = old.substr(at, from - at);
        if (one.size() <= kLongest) out.insert(0, one);
        else {
            // Its beginning tells the setup, its end what happened last.
            const size_t half = one.find('\n', 16 << 10), rest = one.find('\n', one.size() - (kLongest - (16 << 10)));
            if (half == one.npos || rest == one.npos) out.insert(0, one.substr(0, 16 << 10));
            else out.insert(0, std::string(one.substr(0, half + 1)) + "   (a part was left out here)\r\n" + std::string(one.substr(rest + 1)));
        }
        from = at;
    }
    return out;
}

// Whether a line of vise.log belongs in the report.
inline bool wanted(std::string_view s) {
    const auto has = [&](std::string_view w) { return s.find(w) != s.npos; };
    if (has("dmvi: ")) return false; // it is here already
    return has("[ERROR]") || has("[FATAL]") || has("dmvi") || has("bootstrap started") || has("matched target image") ||
           (has("[WARN]") && !has("game ui ")) || has(" started before the game");
}

} // namespace report
