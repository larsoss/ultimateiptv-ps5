#include "core/opensubs.hpp"
#include "core/library.hpp"
#include "core/text.hpp"
#include <algorithm>
namespace ui4 {
static const std::string API = "https://api.opensubtitles.com/api/v1";
static Request request(const std::string& method, const std::string& path, const std::string& body, const std::string& key) { return { method, API + path, body, { { "Api-Key", key }, { "User-Agent", "Ultimate IPTV v1" }, { "Accept", "application/json" }, { "Content-Type", "application/json" } } }; }
std::vector<FoundSubtitle> findSubtitles(const Fetch& f, const std::string& key, const Title& t, const std::string& lang, std::string& error) {
    // names in the order of the alphabet and in small letters: otherwise the server answers with a redirect
    std::string q = "/subtitles?"; bool show = t.season >= 0;
    if (show) q += "episode_number=" + std::to_string(t.episode) + "&";
    q += "languages=" + urlEncode(lang) + "&query=" + urlEncode(lower(t.name)); if (show) q += "&season_number=" + std::to_string(t.season); q += show ? "&type=episode" : "&type=movie"; if (t.year && !show) q += "&year=" + std::to_string(t.year);
    auto r = f(request("GET", q, "", key)); Json j; std::vector<FoundSubtitle> out;
    if (!r.ok()) { error = r.error.empty() ? "HTTP " + std::to_string(r.status) : r.error; return out; }
    if (!Json::parse(r.body, j)) { error = "no list"; return out; }
    std::string want = titleKey(t.name); struct Row { int rank; long long count; FoundSubtitle s; }; std::vector<Row> rows;
    for (auto& d : j["data"].items) {
        auto& a = d["attributes"]; if (a["files"].items.empty()) continue;
        auto& w = a["feature_details"]; std::string title = w.str(show ? "parent_title" : "title");
        if (!title.empty() && titleKey(title) != want) continue;                                    // another movie with the word in its name
        if (a["foreign_parts_only"].text == "true") continue;
        FoundSubtitle s{ a["files"].items[0].num("file_id"), a.str("release") }; if (!s.file) continue;
        rows.push_back({ (a["from_trusted"].text == "true" ? 0 : 1) + (a["hearing_impaired"].text == "true" ? 2 : 0) + (a["ai_translated"].text == "true" || a["machine_translated"].text == "true" ? 4 : 0), a.num("download_count"), s });
    }
    std::stable_sort(rows.begin(), rows.end(), [](auto& a, auto& b) { return a.rank != b.rank ? a.rank < b.rank : a.count > b.count; });
    for (auto& r2 : rows) if (out.size() < 8) out.push_back(r2.s);
    return out;
}
std::string getSubtitle(const Fetch& f, const std::string& key, long long file, std::string& error) {
    auto r = f(request("POST", "/download", "{\"file_id\":" + std::to_string(file) + "}", key)); Json j;
    if (r.status == 406 || r.status == 429 || r.status == 499) { error = "limit"; return ""; }
    if (!r.ok() || !Json::parse(r.body, j) || j.str("link").empty()) { error = r.error.empty() ? "HTTP " + std::to_string(r.status) : r.error; return ""; }
    auto t = f({ "GET", j.str("link"), "", {} }); if (!t.ok()) { error = t.error; return ""; }
    return t.body;
}
}
