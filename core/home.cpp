#include "core/home.hpp"
#include "core/groups.hpp"
#include "core/json.hpp"
#include "core/text.hpp"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <set>
#include <unordered_map>

namespace ui4 {
bool Home::load(const std::string& s) { Json j; if (!Json::parse(s, j)) return false; address = j.str("address"); token = j.str("token"); id = j.str("id"); name = j.str("name"); return true; }
std::string Home::save() const { auto q = [](const std::string& x) { return Json::quote(x); }; return "{\"address\":" + q(address) + ",\"token\":" + q(token) + ",\"id\":" + q(id) + ",\"name\":" + q(name) + "}"; }

std::vector<std::string> homeHosts(const std::string& own) {
    std::vector<std::string> l; size_t dot = own.rfind('.'); if (dot == std::string::npos) return l;
    const std::string net = own.substr(0, dot + 1); const int me = std::atoi(own.c_str() + dot + 1);
    for (int i = 1; i < 255; i++) if (i != me) l.push_back(net + std::to_string(i));
    return l;
}
std::string homeAddress(std::string a) {
    a = trim(a); while (!a.empty() && a.back() == '/') a.pop_back();
    if (lower(a.substr(0, 8)) == "https://") a = a.substr(8); else if (lower(a.substr(0, 7)) == "http://") a = a.substr(7);
    a = a.substr(0, a.find('/')); if (a.empty() || a.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-:") != std::string::npos) return "";
    size_t c = a.rfind(':'); if (c != std::string::npos && a.substr(c) == ":8123") a = a.substr(0, c);       // the address of Home Assistant itself
    return "http://" + a + (a.find(':') == std::string::npos ? ":8765" : "");
}

std::string findHome(const std::string& own, int port, const std::atomic<bool>* stop) {
    // first the own network, then the usual ones: a router can keep the console and the rest of the house apart
    std::vector<std::string> nets{ own }; if (own.rfind("127.", 0)) for (const char* n : { "192.168.1.0", "192.168.0.0", "192.168.2.0", "192.168.178.0" }) if (own.substr(0, own.rfind('.')) != std::string(n).substr(0, std::string(n).rfind('.'))) nets.push_back(n);
    for (auto& net : nets) for (auto& h : openPorts(homeHosts(net), port, 700, stop)) {
        const std::string at = "http://" + h + ":" + std::to_string(port); auto a = httpAsk({ "GET", at + "/status", "", {} }, 4, stop); Json j;
        if (a.ok() && Json::parse(a.body, j) && j.str("app") == "ultimateiptv") return at;
    }
    return "";
}
static std::vector<std::pair<std::string, std::string>> heads(const Home& h) { std::vector<std::pair<std::string, std::string>> l{ { "Content-Type", "application/json" } }; if (!h.token.empty()) l.push_back({ "Authorization", "Bearer " + h.token }); return l; }
Request homeRegister(const Home& h, const std::string& device, const std::string& version) {
    auto q = [](const std::string& x) { return Json::quote(x); };
    return { "POST", h.address + "/tvs/register", "{\"duid\":" + q(device) + ",\"model\":\"PlayStation 5\",\"platform\":\"ps5\",\"pairing\":1,\"app_version\":" + q(version) + (h.token.empty() ? "" : ",\"token\":" + q(h.token)) + "}", heads(h) };
}
HomeAnswer homeRegistered(const std::string& body, Home& h) {
    HomeAnswer a; Json j; if (!Json::parse(body, j)) return a;
    a.code = j["pairing"].str("code"); if (!a.code.empty() || j.str("tv_id").empty()) return a;
    h.id = j.str("tv_id"); h.name = j.str("name"); if (!j.str("token").empty()) h.token = j.str("token");
    a.linked = h.linked(); return a;
}
Request homeLink(const Home& h, const std::vector<HomeOrder>& say, int wait, bool bye) {
    std::string b = "{\"publish\":["; for (size_t i = 0; i < say.size(); i++) b += (i ? "," : "") + std::string("{\"t\":") + Json::quote(say[i].topic) + ",\"p\":" + say[i].text + "}";
    return { "POST", h.address + "/link", b + "],\"wait\":" + std::to_string(wait) + (bye ? ",\"bye\":true}" : "}"), heads(h) };
}
std::vector<HomeOrder> homeOrders(const std::string& body, std::string* name) {
    std::vector<HomeOrder> l; Json j; if (!Json::parse(body, j)) return l; if (name && !j.str("name").empty()) *name = j.str("name");
    for (auto& x : j["messages"].items) if (!x.str("t").empty()) l.push_back({ x.str("t"), x["p"].type == Json::String ? x["p"].text : x["p"].dump() });
    return l;
}
HomeCommand homeCommand(const std::string& text) {
    HomeCommand c; Json j; std::string t = trim(text);
    if (!t.empty() && t[0] == '{') { if (Json::parse(t, j)) { c.name = lower(j.str("command")); c.value = j.str("value"); } }
    else { size_t s = t.find(' '); c.name = lower(t.substr(0, s)); if (s != std::string::npos) c.value = trim(t.substr(s)); }
    char* end = nullptr; c.number = std::strtod(c.value.c_str(), &end); c.has = !c.value.empty() && end && !*end && std::isfinite(c.number); return c;
}

// ---- names
namespace {
const char* plain(uint32_t c) {                                   // the letters without their accents, as far as channels have them
    switch (c) {
        case 0xE0: case 0xE1: case 0xE2: case 0xE3: case 0xE4: case 0xE5: return "a"; case 0xE7: return "c"; case 0xE8: case 0xE9: case 0xEA: case 0xEB: return "e";
        case 0xEC: case 0xED: case 0xEE: case 0xEF: case 0x131: return "i"; case 0xF1: return "n"; case 0xF2: case 0xF3: case 0xF4: case 0xF5: case 0xF6: case 0xF8: return "o";
        case 0xF9: case 0xFA: case 0xFB: case 0xFC: return "u"; case 0xDF: return "ss"; case 0x11F: return "g"; case 0x15F: return "s"; default: return nullptr; }
}
struct Name { std::string joined, plain; std::vector<std::string> words; std::multiset<std::string> numbers; };
Name nameOf(const std::string& s) {
    static const std::set<std::string> SKIP = { "hd", "fhd", "uhd", "sd", "4k", "8k", "hdr", "hevc", "h265", "h264", "raw", "fps", "50fps", "60fps", "hq", "lq", "vip", "orig", "de", "the", "le", "la", "zender", "channel", "tv" };
    static const std::unordered_map<std::string, std::string> NUMBERS = { { "een", "1" }, { "one", "1" }, { "eins", "1" }, { "uno", "1" }, { "un", "1" }, { "twee", "2" }, { "two", "2" }, { "zwei", "2" }, { "deux", "2" }, { "dos", "2" }, { "drie", "3" }, { "three", "3" }, { "drei", "3" }, { "trois", "3" }, { "tres", "3" },
        { "vier", "4" }, { "four", "4" }, { "quatre", "4" }, { "cuatro", "4" }, { "vijf", "5" }, { "five", "5" }, { "fuenf", "5" }, { "funf", "5" }, { "cinq", "5" }, { "cinco", "5" }, { "zes", "6" }, { "six", "6" }, { "sechs", "6" }, { "seis", "6" }, { "zeven", "7" }, { "seven", "7" }, { "sieben", "7" }, { "sept", "7" }, { "siete", "7" },
        { "acht", "8" }, { "eight", "8" }, { "huit", "8" }, { "ocho", "8" }, { "negen", "9" }, { "nine", "9" }, { "neun", "9" }, { "neuf", "9" }, { "nueve", "9" }, { "tien", "10" }, { "ten", "10" }, { "zehn", "10" }, { "dix", "10" }, { "diez", "10" } };
    std::string t = s; if (std::string c = groupCode(s); !c.empty()) { size_t a = lower(t).find(lower(c)); if (a != std::string::npos && a < 4) t = t.substr(a + c.size()); }        // "NL | NPO 1", "|NL| NPO 1"
    Name n; std::string w; bool digit = false;
    auto flush = [&] { if (w.empty()) return; if (auto i = NUMBERS.find(w); i != NUMBERS.end()) w = i->second; n.plain += w; if (!SKIP.count(w)) { n.words.push_back(w); n.joined += w; if (std::isdigit((unsigned char)w[0])) n.numbers.insert(w); } w.clear(); };
    const std::string l = lower(t); for (size_t i = 0; i < l.size();) {
        uint32_t c = nextCodepoint(l, i); std::string add; if (c < 0x80) { if (std::isalnum((int)c)) add = std::string(1, (char)c); else if (c == '+') add = "plus"; else if (c == '&') add = "and"; } else if (const char* p = plain(c)) add = p; else if (c >= 0x370 && (c < 0x2000 || c >= 0x3000) && c != 0xFFFD) { if (c < 0x800) add = { (char)(0xC0 | c >> 6), (char)(0x80 | (c & 63)) }; else add = { (char)(0xE0 | c >> 12), (char)(0x80 | (c >> 6 & 63)), (char)(0x80 | (c & 63)) }; }
        if (add.empty()) { if (c == '\'' || c == 0x2019) continue; flush(); continue; }
        bool d = c < 0x80 && std::isdigit((int)c); if (!w.empty() && d != digit && w != "h" && w != "50" && w != "60" && !(w == "4" || w == "8")) flush(); digit = d; w += add;                   // "RTL4" is "RTL 4"; "4K" and "H265" stay
    }
    flush(); if (n.joined.empty()) n.joined = n.plain; return n;
}
int distance(const std::string& a, const std::string& b) {
    std::vector<int> d(b.size() + 1); for (size_t j = 0; j <= b.size(); j++) d[j] = (int)j;
    for (size_t i = 1; i <= a.size(); i++) { int prev = d[0]; d[0] = (int)i; for (size_t j = 1; j <= b.size(); j++) { int t = d[j]; d[j] = a[i - 1] == b[j - 1] ? prev : 1 + std::min({ prev, d[j], d[j - 1] }); prev = t; } }
    return d[b.size()];
}
double same(const std::string& a, const std::string& b) { size_t n = std::max(a.size(), b.size()); return n ? 1 - (double)distance(a, b) / (double)n : 1; }
double compare(const Name& q, const Name& n) {
    if (q.joined.empty() || n.joined.empty()) return 0;
    if (q.joined == n.joined) return q.plain == n.plain ? 1 : .99;
    if (q.numbers != n.numbers) { if (!q.numbers.empty() || q.words.empty()) return 0; }                          // "RTL 4" never gives RTL 5
    double whole = same(q.joined, n.joined);
    double hit = 0; for (auto& w : q.words) { double best = 0; for (auto& x : n.words) best = std::max(best, same(w, x)); hit += best >= .75 ? best : 0; } hit /= (double)std::max<size_t>(1, q.words.size());
    double part = hit * (.72 + .24 * (double)std::min(q.words.size(), n.words.size()) / (double)std::max(q.words.size(), n.words.size()));        // every word is there, and the name has more
    double r = std::max(whole, part); return q.numbers == n.numbers ? r : r * .9;
}
}
double likeness(const std::string& a, const std::string& b) { return compare(nameOf(a), nameOf(b)); }
int findName(const std::string& asked, const std::vector<const std::string*>& names, std::vector<int>* like) {
    const Name q = nameOf(asked); int best = -1; double most = 0; std::vector<std::pair<double, int>> l;
    for (int i = 0; i < (int)names.size(); i++) { double s = compare(q, nameOf(*names[i])); if (s > most + 1e-9) { most = s; best = i; } if (like && s >= .5) l.push_back({ -s, i }); }
    if (like) { std::stable_sort(l.begin(), l.end(), [](auto& a, auto& b) { return a.first < b.first; }); std::set<std::string> had; for (auto& x : l) { if (x.second == best && most >= .75) continue; if (had.insert(nameOf(*names[x.second]).joined).second) like->push_back(x.second); if (like->size() == 5) break; } }
    return most >= .75 ? best : -1;
}
}
