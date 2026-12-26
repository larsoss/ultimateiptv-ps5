#include "core/srt.hpp"
#include "core/text.hpp"
#include <algorithm>
#include <cctype>
namespace ui4 {
namespace {
bool stamp(std::string_view s, size_t& i, int& ms) {           // [hh:]mm:ss[,.]mmm
    int part[4] = { 0, 0, 0, 0 }, n = 0;
    while (i < s.size() && s[i] == ' ') i++;
    for (; n < 3; n++) {
        size_t b = i; int v = 0;
        while (i < s.size() && std::isdigit((unsigned char)s[i])) v = v * 10 + (s[i++] - '0');
        if (b == i) return false;
        part[n] = v;
        if (i >= s.size() || s[i] != ':') { n++; break; }
        i++;
    }
    if (n < 2) return false;
    int f = 0, d = 0;
    if (i < s.size() && (s[i] == ',' || s[i] == '.')) for (i++; i < s.size() && std::isdigit((unsigned char)s[i]); i++) if (d < 3) { f = f * 10 + (s[i] - '0'); d++; }
    while (d++ < 3) f *= 10;
    ms = ((n == 3 ? part[0] * 3600 + part[1] * 60 + part[2] : part[0] * 60 + part[1]) * 1000) + f;
    return true;
}
}
std::vector<Cue> parseSubtitles(std::string_view t) {
    std::vector<Cue> r;
    bool in = false;
    for (size_t i = 0; i <= t.size();) {
        size_t e = std::min(t.find('\n', i), t.size());
        std::string line = trim(t.substr(i, e - i));
        i = e + 1;
        size_t arrow = line.find("-->"), p = 0;
        Cue c;
        if (arrow != std::string::npos && stamp(line, p, c.from) && (p = arrow + 3, stamp(line, p, c.to))) { r.push_back(c); in = true; continue; }
        if (line.empty()) { in = false; continue; }
        if (!in) continue;
        std::string plain; bool tag = false;
        for (char ch : line) { if (ch == '<' || ch == '{') tag = true; else if ((ch == '>' || ch == '}') && tag) tag = false; else if (!tag) plain += ch; }
        if (!r.back().text.empty()) r.back().text += '\n';
        r.back().text += plain;
    }
    r.erase(std::remove_if(r.begin(), r.end(), [](auto& c) { return trim(c.text).empty() || c.to <= c.from; }), r.end());
    std::stable_sort(r.begin(), r.end(), [](auto& a, auto& b) { return a.from < b.from; });
    return r;
}
const Cue* cueAt(const std::vector<Cue>& c, int ms) {
    auto it = std::upper_bound(c.begin(), c.end(), ms, [](int v, const Cue& x) { return v < x.from; });
    return it != c.begin() && ms < std::prev(it)->to ? &*std::prev(it) : nullptr;
}
}
