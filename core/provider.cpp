#include "core/provider.hpp"
#include "core/text.hpp"
#include <algorithm>

namespace ui4 {
Provider provider;
static const struct { const char *shown, *agent; } NAME[Provider::NAMES] = { { "Ultimate IPTV", "UltimateIPTV/1.0 (PlayStation 5)" }, { "IPTV Smarters", "IPTVSmartersPro" }, { "VLC", "VLC/3.0.21 LibVLC/3.0.21" } };
const char* Provider::shown(int i) { return NAME[std::clamp(i, 0, NAMES - 1)].shown; }
std::string Provider::agent() const { std::lock_guard l(m); return NAME[now].agent; }
std::string baseOf(std::string u) {
    u = trim(u); if (u.empty()) return "";
    if (u.find("://") == std::string::npos) u = "http://" + u;
    size_t h = u.find("://") + 3, e = u.find_first_of("/?#", h); std::string scheme = lower(u.substr(0, h)), host = u.substr(h, e == std::string::npos ? e : e - h);
    if ((scheme != "http://" && scheme != "https://") || host.size() < 3 || host.find('@') != std::string::npos) return "";
    return scheme + host;
}
void Provider::servers(const std::string& main, const std::string& spare) {
    std::vector<std::string> b; auto add = [&](const std::string& x) { std::string s = baseOf(x); if (!s.empty() && b.size() < 6 && std::find(b.begin(), b.end(), s) == b.end()) b.push_back(s); };
    add(main); std::string w; if (b.empty()) w.clear(); else for (char c : spare + " ") { if (c == ' ' || c == ',' || c == ';' || c == '\n' || c == '\r' || c == '\t') { add(w); w.clear(); } else w += c; }
    std::lock_guard l(m); if (b != bases) { bases = b; at = 0; }
}
std::string Provider::route(const std::string& url) const {
    std::lock_guard l(m); if (!at || bases.empty()) return url; auto& b = bases[0];
    return url.compare(0, b.size(), b) == 0 && (url.size() == b.size() || url[b.size()] == '/' || url[b.size()] == '?') ? bases[at] + url.substr(b.size()) : url;
}
}
