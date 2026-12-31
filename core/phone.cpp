#include "core/phone.hpp"
#include "core/json.hpp"
#include "core/text.hpp"
namespace ui4 {
#include "core/phone-labels.inc"
// What the page shows instead of the playlist that is already there: a link often has the password in it, and who sees the QR code sees the page.
static const struct { const char *lang, *same, *link; } KEPT[] = {
    { "en", "https://unchanged", "M3U link — a playlist is set already; replace this only to use another one" },
    { "nl", "https://ongewijzigd", "M3U-link — er is al een lijst ingesteld; vervang dit alleen voor een andere" },
    { "de", "https://unveraendert", "M3U-Link — es ist schon eine Playlist eingestellt; nur für eine andere ersetzen" },
    { "fr", "https://inchange", "Lien M3U — une liste est déjà configurée ; remplacez ceci seulement pour une autre" },
    { "es", "https://sin-cambios", "Enlace M3U — ya hay una lista; cambia esto solo para usar otra" },
    { "pt", "https://sem-alteracao", "Link M3U — já há uma lista; troque isto só para usar outra" },
    { "tr", "https://degismedi", "M3U bağlantısı — zaten bir liste var; yalnızca başka bir liste için değiştirin" },
    { "ar", "https://unchanged", "رابط M3U — توجد قائمة بالفعل؛ غيّر هذا فقط لاستخدام قائمة أخرى" } };
std::string phoneRequest(const std::string& lang, bool hasList, bool hasKey, bool hasBackup, const std::string& home) {
    std::string labels = PHONE_LABELS[0].json, url; for (auto& l : PHONE_LABELS) if (lang == l.lang) labels = l.json;
    if (hasList) { auto k = KEPT[0]; for (auto& x : KEPT) if (lang == x.lang) k = x; url = k.same; const std::string at = "\"url\": \""; size_t b = labels.find(at) + at.size(); labels.replace(b, labels.find('"', b) - b, k.link); }
    return "{\"labels\":" + labels + ",\"prefill\":{\"type\":\"m3u\",\"url\":" + Json::quote(url) + ",\"hasOsKey\":" + (hasKey ? "true" : "false") + ",\"hasBackup\":" + (hasBackup ? "true" : "false") + "},\"settings\":[" + (home.empty() ? "" : "{\"key\":\"home\",\"type\":\"text\",\"section\":\"Home Assistant\",\"label\":" + Json::quote(home) + ",\"value\":\"\"}") + "]}";
}
bool phonePage(const std::string& a, PhonePage& p) { Json j; if (!Json::parse(a, j)) return false; p = { j.str("id"), j.str("secret"), j.str("url") }; return !p.id.empty() && !p.secret.empty() && p.url.rfind("https://", 0) == 0; }
std::vector<PhoneAnswer> phoneAnswers(const std::string& a) {
    std::vector<PhoneAnswer> l; Json j; if (!Json::parse(a, j)) return l;
    for (auto& x : j["items"].items) { PhoneAnswer p; p.url = trim(x.str("url")); p.home = trim(x["settings"].str("home")); if (p.url.empty()) { if (!p.home.empty()) { p.same = true; l.push_back(p); } continue; } for (auto& k : KEPT) if (p.url == k.same) p.same = true; p.xtream = x.str("type") == "xtream"; p.user = x.str("user"); p.pass = x.str("pass"); p.groups = x.str("groups"); p.backup = trim(x.str("backup")); p.osKey = x["sub"].str("key"); l.push_back(p); }
    return l;
}
}
