#include "core/phone.hpp"
#include "core/json.hpp"
#include "core/text.hpp"
namespace ui4 {
#include "core/phone-labels.inc"
std::string phoneRequest(const std::string& lang, const std::string& url, const std::string& user, bool xtream, bool hasPass, bool hasKey) {
    std::string labels = PHONE_LABELS[0].json; for (auto& l : PHONE_LABELS) if (lang == l.lang) labels = l.json;
    auto b = [](bool x) { return x ? "true" : "false"; };
    return "{\"labels\":" + labels + ",\"prefill\":{\"type\":\"" + (xtream ? "xtream" : "m3u") + "\",\"url\":" + Json::quote(url) + ",\"user\":" + Json::quote(user) + ",\"hasPass\":" + b(hasPass) + ",\"hasOsKey\":" + b(hasKey) + "},\"settings\":[]}";
}
bool phonePage(const std::string& a, PhonePage& p) { Json j; if (!Json::parse(a, j)) return false; p = { j.str("id"), j.str("secret"), j.str("url") }; return !p.id.empty() && !p.secret.empty() && p.url.rfind("https://", 0) == 0; }
std::vector<PhoneAnswer> phoneAnswers(const std::string& a) {
    std::vector<PhoneAnswer> l; Json j; if (!Json::parse(a, j)) return l;
    for (auto& x : j["items"].items) { PhoneAnswer p; p.url = trim(x.str("url")); if (p.url.empty()) continue; p.xtream = x.str("type") == "xtream"; p.user = x.str("user"); p.pass = x.str("pass"); p.groups = x.str("groups"); p.osKey = x["sub"].str("key"); p.keepPass = x["keepPass"].text == "true"; l.push_back(p); }
    return l;
}
}
