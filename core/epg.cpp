#include "core/epg.hpp"
#include "core/text.hpp"
#include "core/trakt.hpp"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
namespace ui4 {
std::string base64(const std::string& s) {
    std::string o; uint32_t v = 0; int bits = 0;
    for (unsigned char c : s) { int k = c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52 : c == '+' || c == '-' ? 62 : c == '/' || c == '_' ? 63 : -1; if (k < 0) { if (c == '=') break; continue; } v = v << 6 | (uint32_t)k; bits += 6; if (bits >= 8) { bits -= 8; o += (char)(v >> bits & 255); } }
    return o;
}
static void tidy(Programs& l) {
    std::stable_sort(l.begin(), l.end(), [](auto& a, auto& b) { return a.start < b.start; });
    Programs o; for (auto& p : l) if (p.end > p.start && !p.title.empty() && (o.empty() || p.start >= o.back().end - 60)) { if (!o.empty() && p.start < o.back().end) o.back().end = p.start; o.push_back(std::move(p)); }
    l = std::move(o);
}
Programs parseEpg(const Json& j) {
    Programs l;
    for (auto& x : j["epg_listings"].items) {
        Program p; std::string s = x.str("start"); if (s.size() > 10) s[10] = 'T';
        p.local = isoTime(s); p.start = x.num("start_timestamp"); p.end = x.num("stop_timestamp"); p.title = trim(base64(x.str("title"))); p.text = trim(base64(x.str("description"))); p.archive = x.num("has_archive") > 0; l.push_back(std::move(p));
    }
    tidy(l); return l;
}
static std::string unescape(std::string_view s) {
    std::string o; for (size_t i = 0; i < s.size(); i++) {
        if (s[i] != '&') { o += s[i]; continue; }
        size_t e = s.find(';', i); if (e == std::string_view::npos || e - i > 8) { o += '&'; continue; }
        auto n = s.substr(i + 1, e - i - 1); uint32_t c = n == "amp" ? '&' : n == "lt" ? '<' : n == "gt" ? '>' : n == "quot" ? '"' : n == "apos" ? '\'' : n.size() > 1 && n[0] == '#' ? (uint32_t)std::strtoul(std::string(n.substr(n[1] == 'x' ? 2 : 1)).c_str(), nullptr, n[1] == 'x' ? 16 : 10) : 0;
        if (!c) { o += '&'; continue; } i = e;
        if (c < 0x80) o += (char)c; else if (c < 0x800) { o += (char)(0xC0 | c >> 6); o += (char)(0x80 | (c & 63)); } else { o += (char)(0xE0 | (c >> 12 & 15)); o += (char)(0x80 | (c >> 6 & 63)); o += (char)(0x80 | (c & 63)); }
    }
    return trim(o);
}
static long long xmlTime(std::string_view s) {                                               // 20261227143000 +0100
    if (s.size() < 12) return 0; std::string d(s.substr(0, 14)); d.resize(14, '0'); char b[24]; std::snprintf(b, sizeof b, "%.4s-%.2s-%.2sT%.2s:%.2s:%.2s", d.c_str(), d.c_str() + 4, d.c_str() + 6, d.c_str() + 8, d.c_str() + 10, d.c_str() + 12);
    long long t = isoTime(b); size_t z = s.find_first_of("+-", 12); if (z != std::string_view::npos && s.size() >= z + 5) { int h = std::atoi(std::string(s.substr(z + 1, 2)).c_str()), m = std::atoi(std::string(s.substr(z + 3, 2)).c_str()); t -= (s[z] == '-' ? -1 : 1) * (h * 3600 + m * 60); } return t;
}
void parseXmltv(std::string_view x, const std::set<std::string>& ids, long long from, long long to, std::map<std::string, Programs>& out) {
    for (size_t i = 0; (i = x.find("<programme", i)) != std::string_view::npos;) {
        size_t h = x.find('>', i), e = x.find("</programme>", i); if (h == std::string_view::npos || e == std::string_view::npos) break;
        auto head = x.substr(i, h - i), body = x.substr(h + 1, e - h - 1); i = e;
        auto attr = [&](const char* n) { std::string k = std::string(n) + "=\""; size_t a = head.find(k); if (a == std::string_view::npos) return std::string_view(); a += k.size(); return head.substr(a, head.find('"', a) - a); };
        auto tag = [&](const std::string& n) { size_t a = body.find("<" + n); if (a == std::string_view::npos || (a = body.find('>', a)) == std::string_view::npos || body[a - 1] == '/') return std::string(); size_t b = body.find("</" + n, a); return b == std::string_view::npos ? std::string() : unescape(body.substr(a + 1, b - a - 1)); };
        std::string id = lower(unescape(attr("channel"))); if (!ids.count(id)) continue;
        Program p; p.start = xmlTime(attr("start")); p.end = xmlTime(attr("stop")); if (p.end < from || p.start > to) continue;
        p.title = tag("title"); p.text = tag("desc"); out[id].push_back(std::move(p));
    }
    for (auto& o : out) tidy(o.second);
}
const Program* programAt(const Programs& l, long long t) { for (auto& p : l) if (p.start <= t && t < p.end) return &p; return nullptr; }
std::string archiveUrl(const std::string& u, const Program& p, int skip) {
    size_t a = u.find("/live/"), dot = u.rfind('.'), s = u.rfind('/'); if (a == std::string::npos || s < a + 6 || !p.local) return "";
    std::string account = u.substr(a + 6, s - a - 6), id = u.substr(s + 1, dot != std::string::npos && dot > s ? dot - s - 1 : std::string::npos); long long t = p.local + skip * 60LL, days = t / 86400, sec = t % 86400;
    long long z = days + 719468, era = z / 146097, doe = z - era * 146097, yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365, doy = doe - (365 * yoe + yoe / 4 - yoe / 100), mp = (5 * doy + 2) / 153, d = doy - (153 * mp + 2) / 5 + 1, m = mp + (mp < 10 ? 3 : -9), y = yoe + era * 400 + (m <= 2);
    char b[120]; std::snprintf(b, sizeof b, "%04lld-%02lld-%02lld:%02lld-%02lld", y, m, d, sec / 3600, sec / 60 % 60); int left = std::max(1, (int)((p.end - p.start + 59) / 60) - skip);
    return u.substr(0, a) + "/timeshift/" + account + "/" + std::to_string(left) + "/" + b + "/" + id + ".ts";
}
}
