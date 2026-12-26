#include "core/text.hpp"
#include <cctype>

namespace ui4 {
std::string trim(std::string_view s) {
    size_t a = 0, b = s.size();
    while (a < b && std::isspace((unsigned char)s[a])) a++;
    while (b > a && std::isspace((unsigned char)s[b - 1])) b--;
    return std::string(s.substr(a, b - a));
}
std::string lower(std::string_view s) {
    std::string r(s);
    for (size_t i = 0; i < r.size(); i++) {
        unsigned char c = r[i];
        if (c < 0x80) r[i] = (char)std::tolower(c);
        else if (c == 0xC3 && i + 1 < r.size()) {            // À..Þ -> à..þ
            unsigned char d = r[i + 1];
            if (d >= 0x80 && d <= 0x9E && d != 0x97) r[i + 1] = (char)(d + 0x20);
            i++;
        }
    }
    return r;
}
bool endsWith(std::string_view s, std::string_view e) { return s.size() >= e.size() && s.substr(s.size() - e.size()) == e; }

uint32_t nextCodepoint(std::string_view s, size_t& i) {
    unsigned char c = s[i++];
    if (c < 0x80) return c;
    int n = c >= 0xF0 && c < 0xF5 ? 3 : c >= 0xE0 ? 2 : c >= 0xC2 ? 1 : 0;
    if (!n || c >= 0xF5) return 0xFFFD;
    uint32_t cp = c & (0x3F >> n);
    while (n--) {
        if (i >= s.size() || ((unsigned char)s[i] & 0xC0) != 0x80) return 0xFFFD;
        cp = cp << 6 | ((unsigned char)s[i++] & 0x3F);
    }
    return cp;
}

int yearOf(std::string_view t) {
    for (size_t i = 0; i + 5 < t.size(); i++)
        if (t[i] == '(' && (t.substr(i + 1, 2) == "19" || t.substr(i + 1, 2) == "20") && std::isdigit((unsigned char)t[i + 3]) &&
            std::isdigit((unsigned char)t[i + 4]) && (t[i + 5] == ')' || t[i + 5] == '-')) return std::stoi(std::string(t.substr(i + 1, 4)));
    return 0;
}
std::string withoutYear(std::string_view t) {
    if (!yearOf(t)) return trim(t);
    size_t i = 0;
    while (true) {
        i = t.find('(', i);
        if (i == std::string_view::npos) return trim(t);
        if (yearOf(t.substr(i, 6))) { size_t e = t.find(')', i); return trim(std::string(t.substr(0, i)) + (e == std::string_view::npos ? "" : std::string(t.substr(e + 1)))); }
        i++;
    }
}
std::string titleKey(std::string_view title) {
    std::string t = lower(withoutYear(title)), r;
    if (t.rfind("the ", 0) == 0) t.erase(0, 4);
    bool gap = false;
    for (unsigned char c : t) {
        if (c >= 0x80 || std::isalnum(c)) { if (gap && !r.empty()) r += ' '; r += (char)c; gap = false; }
        else if (c != '\'') gap = true;
    }
    return r;
}
bool parseEpisode(std::string_view t, Episode& out) {
    auto digits = [&](size_t& i, int max) { int n = 0, v = 0; while (i < t.size() && n < max && std::isdigit((unsigned char)t[i])) { v = v * 10 + (t[i++] - '0'); n++; } return n ? v : -1; };
    for (size_t i = 0; i + 3 < t.size(); i++) {
        if ((t[i] | 32) != 's' || (i && std::isalnum((unsigned char)t[i - 1]))) continue;
        size_t p = i + 1;
        int s = digits(p, 2);
        while (p < t.size() && t[p] == ' ') p++;
        if (s < 0 || p >= t.size() || (t[p] | 32) != 'e') continue;
        int e = digits(++p, 4);
        if (e < 0) continue;
        std::string name = trim(t.substr(0, i));
        while (!name.empty() && (name.back() == '-' || name.back() == ' ' || name.back() == ':')) name.pop_back();
        if (name.empty()) return false;
        out = { s, e, name };
        return true;
    }
    return false;
}
}
