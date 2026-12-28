#include "core/groups.hpp"
#include "core/text.hpp"
#include <algorithm>
namespace ui4 {
static const char* COUNTRY[][3] = { { "NL", "Nederland", "Netherlands" }, { "BE", "België", "Belgium" }, { "DE", "Duitsland", "Germany" }, { "UK", "Verenigd Koninkrijk", "United Kingdom" }, { "US", "Verenigde Staten", "United States" }, { "FR", "Frankrijk", "France" }, { "ES", "Spanje", "Spain" }, { "IT", "Italië", "Italy" }, { "PT", "Portugal", "Portugal" }, { "TR", "Turkije", "Turkey" },
    { "PL", "Polen", "Poland" }, { "AT", "Oostenrijk", "Austria" }, { "CH", "Zwitserland", "Switzerland" }, { "SE", "Zweden", "Sweden" }, { "NO", "Noorwegen", "Norway" }, { "DK", "Denemarken", "Denmark" }, { "FI", "Finland", "Finland" }, { "IS", "IJsland", "Iceland" }, { "IE", "Ierland", "Ireland" }, { "RO", "Roemenië", "Romania" }, { "BG", "Bulgarije", "Bulgaria" }, { "GR", "Griekenland", "Greece" }, { "HU", "Hongarije", "Hungary" }, { "CZ", "Tsjechië", "Czechia" }, { "SK", "Slowakije", "Slovakia" },
    { "HR", "Kroatië", "Croatia" }, { "RS", "Servië", "Serbia" }, { "BA", "Bosnië", "Bosnia" }, { "SI", "Slovenië", "Slovenia" }, { "MK", "Noord-Macedonië", "North Macedonia" }, { "AL", "Albanië", "Albania" }, { "XK", "Kosovo", "Kosovo" }, { "RU", "Rusland", "Russia" }, { "UA", "Oekraïne", "Ukraine" }, { "LT", "Litouwen", "Lithuania" }, { "LV", "Letland", "Latvia" }, { "EE", "Estland", "Estonia" }, { "LU", "Luxemburg", "Luxembourg" },
    { "AR", "Arabisch", "Arabic" }, { "MA", "Marokko", "Morocco" }, { "DZ", "Algerije", "Algeria" }, { "TN", "Tunesië", "Tunisia" }, { "EG", "Egypte", "Egypt" }, { "IL", "Israël", "Israel" }, { "IR", "Iran", "Iran" }, { "KU", "Koerdisch", "Kurdish" }, { "AZ", "Azerbeidzjan", "Azerbaijan" }, { "AM", "Armenië", "Armenia" }, { "IN", "India", "India" }, { "PK", "Pakistan", "Pakistan" }, { "CA", "Canada", "Canada" }, { "BR", "Brazilië", "Brazil" }, { "MX", "Mexico", "Mexico" }, { "LAT", "Latijns-Amerika", "Latin America" },
    { "SR", "Suriname", "Suriname" }, { "AU", "Australië", "Australia" }, { "CN", "China", "China" }, { "JP", "Japan", "Japan" }, { "KR", "Korea", "Korea" }, { "PH", "Filipijnen", "Philippines" }, { "AF", "Afrika", "Africa" }, { "EN", "Engels", "English" }, { "ASIA", "Azië", "Asia" }, { "EX", "Ex-Joegoslavië", "Ex-Yugoslavia" }, { "KO", "Koreaans", "Korean" }, { "NZ", "Nieuw-Zeeland", "New Zealand" }, { "GE", "Georgië", "Georgia" }, { "CY", "Cyprus", "Cyprus" }, { "KZ", "Kazachstan", "Kazakhstan" }, { "INT", "Internationaal", "International" }, { "AFG", "Afghanistan", "Afghanistan" }, { "NP", "Nepal", "Nepal" }, { "SW", "Zweden", "Sweden" }, { "SO", "Somalië", "Somalia" }, { "ALL", "Alle talen", "All languages" }, { "MULTI", "Alle talen", "All languages" }, { "XXX", "18+", "18+" } };
static const char* WORD[][2] = { { "GB", "UK" }, { "USA", "US" }, { "SRB", "RS" }, { "EXYU", "EX" }, { "AUS", "AU" }, { "RUS", "RU" }, { "IND", "IN" }, { "LA", "LAT" }, { "NEDERLAND", "NL" }, { "NETHERLANDS", "NL" }, { "DUTCH", "NL" }, { "BELGIE", "BE" }, { "BELGIË", "BE" }, { "BELGIUM", "BE" }, { "VLAANDEREN", "BE" }, { "DEUTSCHLAND", "DE" }, { "GERMANY", "DE" }, { "FRANCE", "FR" }, { "ESPAÑA", "ES" }, { "SPAIN", "ES" }, { "ITALY", "IT" }, { "ITALIA", "IT" }, { "TURKEY", "TR" }, { "TURKIYE", "TR" }, { "POLAND", "PL" }, { "PORTUGAL", "PT" } };
static std::string upper(const std::string& s) { std::string r = s; for (size_t i = 0; i < r.size(); i++) { unsigned char c = (unsigned char)r[i]; if (c < 0x80) r[i] = (char)std::toupper(c); else if (c == 0xC3 && i + 1 < r.size()) { unsigned char d = (unsigned char)r[++i]; if (d >= 0xA0 && d <= 0xBE && d != 0xB7) r[i] = (char)(d - 0x20); } } return r; }
static bool alnum(unsigned char c) { return c >= 0x80 ? false : std::isalnum(c) != 0; }
std::string countryName(const std::string& c, bool nl) { for (auto& x : COUNTRY) if (c == x[0]) return x[nl ? 1 : 2]; return ""; }
static std::string firstCode(const std::string& g);
/** "EU | DE | SPORTS", "AM | USA | NEWS": a part of the world or a package comes first, the country after it. */
std::string groupCode(const std::string& g) {
    static const std::set<std::string> REGION{ "EU", "AM", "NA", "SA", "AS", "AF", "OC", "ME", "LA", "LAT", "LATAM", "ASIA", "AFRICA", "EUROPE", "AMERICA", "WORLD", "WW", "INT", "VIP", "UHD", "FHD", "HD", "SD", "4K", "8K" };
    size_t i = 0; while (i < g.size() && !alnum((unsigned char)g[i])) i++;
    size_t e = i; while (e < g.size() && alnum((unsigned char)g[e])) e++;
    size_t n = e; while (n < g.size() && g[n] == ' ') n++;
    if (e > i && n < g.size() && std::string("|:]-").find(g[n]) != std::string::npos && REGION.count(upper(g.substr(i, e - i)))) { std::string c = firstCode(g.substr(n + 1)); if (!countryName(c, true).empty()) return c; }
    return firstCode(g);
}
static std::string firstCode(const std::string& g) {
    size_t i = 0; while (i < g.size() && !alnum((unsigned char)g[i])) i++;            // "|", "[", stars, flags
    size_t e = i; while (e < g.size()) { if (alnum((unsigned char)g[e])) e++; else if ((unsigned char)g[e] == 0xC3 && e + 1 < g.size()) e += 2; else break; }
    std::string w = g.substr(i, e - i), up = upper(w);
    if (w.empty()) return "";
    for (auto& x : WORD) if (up == x[0]) return x[1];
    if (w != up || w.size() < 2 || w.size() > 5) return "";
    size_t n = e; while (n < g.size() && g[n] == ' ') n++;
    bool mark = n >= g.size() ? false : (unsigned char)g[n] >= 0x80 || std::string("|:-]).•/").find(g[n]) != std::string::npos, known = !countryName(up, true).empty();
    if (known && (mark || n > e || n >= g.size())) return up;
    return mark && w.size() <= 4 && !std::isdigit((unsigned char)w[0]) ? up : "";
}
bool GroupFilter::adult(const std::string& g) { std::string u = upper(g); for (auto w : { "ADULT", "XXX", "18+", "PORN", "EROTI", "+18" }) if (u.find(w) != std::string::npos) return true; return false; }
bool GroupFilter::country(const std::string& g) const {
    if (want.empty()) return true;
    std::string c = groupCode(g); if (want.count(c.empty() ? "-" : c)) return true;
    if (!c.empty() && !countryName(c, true).empty()) return false;
    std::string up; for (char x : g) up += (char)std::toupper((unsigned char)x);        // whole words only: "nl" is not in "FINLAND"
    for (auto& w : want) for (size_t p = 0; w != "-" && (p = up.find(w, p)) != std::string::npos; p++) if ((!p || !alnum((unsigned char)up[p - 1])) && (p + w.size() >= up.size() || !alnum((unsigned char)up[p + w.size()]))) return true;
    return false;
}
GroupFilter GroupFilter::parse(const std::string& s) { GroupFilter f; for (size_t i = 0; i <= s.size();) { size_t e = std::min(s.find_first_of(",;", i), s.size()); std::string w = trim(s.substr(i, e - i)), up; for (char c : w) up += (char)std::toupper((unsigned char)c); if (!up.empty()) f.want.insert(up); i = e + 1; } return f; }
std::string GroupFilter::text() const { std::string o; for (auto& w : want) o += (o.empty() ? "" : ", ") + w; return o; }
}
