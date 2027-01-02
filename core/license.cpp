#include "core/license.hpp"
#include "core/library.hpp"
#include <algorithm>
#include <cstdio>
namespace ui4 {
static const std::string SITE = "https://ultimateiptvapp.com";
static bool yes(const Json& j, const char* k) { return j[k].text == "true" || j[k].text == "1"; }
static void price(const Json& p, License& l) { if (p.type != Json::Object) return; l.price6 = p.str("6m", l.price6); l.price12 = p.str("1y", l.price12); l.priceLife = p.str("life", l.priceLife); }
bool License::take(const std::string& a, long long now) {
    Json j; if (!Json::parse(a, j) || j.str("code").empty()) return false;
    if (code != j.str("code")) url.clear();
    code = j.str("code"); status = j.str("status"); ended = j.str("ended"); trialEnds = j.num("trialEnds"); paidUntil = j.num("paidUntil"); tester = yes(j, "tester"); free = yes(j, "free"); waits = yes(j, "trialWaits"); notice = j.num("notice"); if (!j.str("latest").empty()) latest = j.str("latest"); url = j.str("activateUrl", url.empty() ? SITE + "/activate?code=" + code : url);
    price(j["prices"], *this); long long t = j.num("serverTime"); offset = t ? t - now : 0; checked = now; return true;
}
std::string License::save() const {
    auto q = [](const std::string& s) { return Json::quote(s); };
    return "{\"code\":" + q(code) + ",\"status\":" + q(status) + ",\"ended\":" + q(ended) + ",\"activateUrl\":" + q(url) + ",\"trialEnds\":" + std::to_string(trialEnds) + ",\"paidUntil\":" + std::to_string(paidUntil) + ",\"tester\":" + (tester ? "true" : "false") + ",\"free\":" + (free ? "true" : "false") + ",\"trialWaits\":" + (waits ? "true" : "false") + ",\"offset\":" + std::to_string(offset)
        + ",\"prices\":{\"6m\":" + q(price6) + ",\"1y\":" + q(price12) + ",\"life\":" + q(priceLife) + "}}";
}
bool License::load(const std::string& s) { Json j; if (!take(s, 0) || !Json::parse(s, j)) return false; offset = j.num("offset"); checked = 0; return true; }
License::Status License::state(long long now) const {
    if (code.empty()) return Unknown;
    now += offset;
    if (status == "active") return paidUntil && now >= paidUntil ? Expired : Active;
    if (status == "trial") return !free && !waits && now >= trialEnds ? Expired : Trial;
    return Expired;
}
int License::daysLeft(long long now) const { long long to = status == "active" ? paidUntil : trialEnds; return to ? (int)std::max(1LL, (to - now - offset + 86399999) / 86400000) : 0; }
bool laterVersion(const std::string& a, const std::string& b) {
    int x[3] = {}, y[3] = {}; if (std::sscanf(a.c_str(), "%d.%d.%d", x, x + 1, x + 2) != 3 || std::sscanf(b.c_str(), "%d.%d.%d", y, y + 1, y + 2) != 3) return false;
    return std::lexicographical_compare(y, y + 3, x, x + 3);
}
Request paidRequest(const License& l) { return { "GET", SITE + "/api/v1/status?code=" + urlEncode(l.code), "", {} }; }
Request useRequest(const std::string& id, int step, bool trakt) { return { "POST", SITE + "/api/v1/use", "{\"deviceId\":" + Json::quote(id) + ",\"platform\":\"ps5\",\"step\":" + std::to_string(step) + ",\"trakt\":" + (trakt ? "true" : "false") + "}", { { "Content-Type", "application/json" } } }; }
Request noticeRequest(const std::string& id, long long read) { return { "POST", SITE + "/api/v1/notice", "{\"deviceId\":" + Json::quote(id) + ",\"platform\":\"ps5\"" + (read ? ",\"read\":" + std::to_string(read) : "") + "}", { { "Content-Type", "application/json" } } }; }
Request licenseRequest(const License& l, const std::string& id, const std::string& version, bool hasList, bool demo) {
    if (!l.code.empty() && l.status == "active" && !l.paidUntil) return { "GET", SITE + "/api/v1/status?code=" + urlEncode(l.code) + "&v=" + urlEncode(version) + (hasList ? "&list=1" : ""), "", {} };
    return { "POST", SITE + "/api/v1/register", "{\"deviceId\":" + Json::quote(id) + ",\"platform\":\"ps5\",\"kind\":\"ps5\",\"model\":\"PlayStation 5\",\"list\":" + (hasList ? "true" : "false") + (demo ? ",\"demo\":true" : "") + ",\"appVersion\":" + Json::quote(version) + "}", { { "Content-Type", "application/json" } } };
}
}
