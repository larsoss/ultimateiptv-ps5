#include <cstring>
#include "core/text.hpp"
#include <vector>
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

static void put(std::string& o, uint32_t c) {
    if (c < 0x80) o += (char)c; else if (c < 0x800) { o += (char)(0xC0 | c >> 6); o += (char)(0x80 | (c & 63)); }
    else if (c < 0x10000) { o += (char)(0xE0 | c >> 12); o += (char)(0x80 | (c >> 6 & 63)); o += (char)(0x80 | (c & 63)); } else { o += (char)(0xF0 | c >> 18); o += (char)(0x80 | (c >> 12 & 63)); o += (char)(0x80 | (c >> 6 & 63)); o += (char)(0x80 | (c & 63)); }
}
std::string drawOrder(std::string_view s, bool fromRight) {
    bool any = false; for (unsigned char c : s) if (c >= 0xD8 && c <= 0xDB) { any = true; break; }
    if (!any) return std::string(s);
    // first drawn form and how many: alone, end, begin, middle
    static const struct { uint16_t c, form; uint8_t n; } F[] = { {0x621,0xFE80,1},{0x622,0xFE81,2},{0x623,0xFE83,2},{0x624,0xFE85,2},{0x625,0xFE87,2},{0x626,0xFE89,4},{0x627,0xFE8D,2},{0x628,0xFE8F,4},{0x629,0xFE93,2},{0x62A,0xFE95,4},{0x62B,0xFE99,4},{0x62C,0xFE9D,4},{0x62D,0xFEA1,4},{0x62E,0xFEA5,4},{0x62F,0xFEA9,2},{0x630,0xFEAB,2},{0x631,0xFEAD,2},{0x632,0xFEAF,2},{0x633,0xFEB1,4},{0x634,0xFEB5,4},{0x635,0xFEB9,4},{0x636,0xFEBD,4},{0x637,0xFEC1,4},{0x638,0xFEC5,4},{0x639,0xFEC9,4},{0x63A,0xFECD,4},{0x640,0x640,5},{0x641,0xFED1,4},{0x642,0xFED5,4},{0x643,0xFED9,4},{0x644,0xFEDD,4},{0x645,0xFEE1,4},{0x646,0xFEE5,4},{0x647,0xFEE9,4},{0x648,0xFEED,2},{0x649,0xFEEF,2},{0x64A,0xFEF1,4},{0x67E,0xFB56,4},{0x686,0xFB7A,4},{0x698,0xFB8A,2},{0x6A9,0xFB8E,4},{0x6AF,0xFB92,4},{0x6CC,0xFBFC,4} };
    auto find = [](uint32_t c) -> decltype(&F[0]) { for (auto& f : F) if (f.c == c) return &f; return nullptr; };
    std::vector<uint32_t> v; for (size_t i = 0; i < s.size();) { uint32_t c = nextCodepoint(s, i); if (c < 0x64B || c > 0x65F) v.push_back(c); }      // without vowel marks
    auto ar = [](uint32_t c) { return c >= 0x600 && c <= 0x6FF; }; std::string o;
    auto latin = [&](uint32_t c) { return c < 0x80 ? std::isalnum((int)c) != 0 : c >= 0xC0 && c != 0xD7 && c != 0xF7 && !ar(c) && !(c >= 0x2000 && c <= 0x2BFF); };
    if (!fromRight) for (uint32_t c : v) if (ar(c) || latin(c)) { fromRight = ar(c); break; }
    std::vector<std::string> parts;                                                            // from the right: the parts are put down in reverse
    auto done = [&] { if (fromRight) { parts.push_back(o); o.clear(); } };
    for (size_t i = 0; i < v.size();) {
        if (!ar(v[i]) && fromRight) {
            if (!latin(v[i])) { put(o, v[i] == '(' ? ')' : v[i] == ')' ? '(' : v[i]); i++; done(); continue; }
            size_t e = i + 1; for (size_t k = e; k < v.size() && !ar(v[k]); k++) if (latin(v[k])) e = k + 1;
            while (i < e) put(o, v[i++]);
            done(); continue;
        }
        if (!ar(v[i])) { put(o, v[i++]); continue; }
        size_t e = i + 1; for (size_t k = e; k < v.size(); k++) { if (ar(v[k])) e = k + 1; else if (v[k] != ' ' && v[k] != '-' && v[k] != '.' && v[k] != ',' && v[k] != ':') break; }
        std::vector<uint32_t> d;
        for (size_t k = i; k < e; k++) {
            auto f = find(v[k]); if (!f) { d.push_back(v[k]); continue; }
            auto p = k > i ? find(v[k - 1]) : nullptr; auto n = k + 1 < e ? find(v[k + 1]) : nullptr; bool before = p && p->n >= 4 && f->n >= 2, after = n && f->n >= 4 && n->n >= 2;
            if (v[k] == 0x644 && n && (v[k + 1] == 0x622 || v[k + 1] == 0x623 || v[k + 1] == 0x625 || v[k + 1] == 0x627)) { uint32_t a = v[k + 1]; d.push_back((a == 0x622 ? 0xFEF5 : a == 0x623 ? 0xFEF7 : a == 0x625 ? 0xFEF9 : 0xFEFB) + before); k++; continue; }
            d.push_back(f->n == 5 ? f->form : f->form + (before && after ? 3 : after ? 2 : before ? 1 : 0));
        }
        for (size_t k = d.size(); k--;) put(o, d[k] == '(' ? ')' : d[k] == ')' ? '(' : d[k]);
        i = e; done();
    }
    for (size_t k = parts.size(); k--;) o += parts[k];
    return o;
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
std::string episodeName(std::string_view title, std::string_view series) {
    std::string t = trim(title), own = trim(series); Episode ep; bool number = parseEpisode(t, ep); size_t from = 0;
    if (number) {       // after S01E02
        for (size_t i = ep.series.size(); i + 3 < t.size(); i++) {
            size_t p = i; if ((t[p] | 32) != 's' || !std::isdigit((unsigned char)t[++p])) continue;
            while (p < t.size() && std::isdigit((unsigned char)t[p])) p++;
            while (p < t.size() && t[p] == ' ') p++;
            if (p >= t.size() || (t[p] | 32) != 'e') continue;
            p++; while (p < t.size() && std::isdigit((unsigned char)t[p])) p++;
            from = p; break;
        }
    } else if (!own.empty() && lower(t).rfind(lower(own), 0) == 0 && (t.size() == own.size() || !std::isalnum((unsigned char)t[own.size()]))) from = own.size();
    t = t.substr(from); size_t a = 0; while (from && a < t.size() && std::strchr(" -:.|_", t[a])) a++;
    return trim(t.substr(a));
}
}
