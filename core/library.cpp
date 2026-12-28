#include "core/library.hpp"
#include "core/json.hpp"
#include "core/text.hpp"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <unordered_map>

namespace ui4 {
std::vector<std::string> Library::liveGroups() const {
    std::vector<std::string> r;
    std::unordered_map<std::string, bool> seen;
    for (auto& c : live) if (seen.emplace(c.group, true).second) r.push_back(c.group);
    return r;
}
std::string urlEncode(std::string_view s) {
    static const char* H = "0123456789ABCDEF";
    std::string o;
    for (unsigned char c : s) {
        if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') o += (char)c;
        else { o += '%'; o += H[c >> 4]; o += H[c & 15]; }
    }
    return o;
}

namespace {
/** name="value" or name=value in an #EXTINF line. */
std::string attr(std::string_view line, std::string_view name) {
    size_t p = 0;
    while ((p = line.find(name, p)) != std::string_view::npos) {
        size_t e = p + name.size();
        bool start = p == 0 || line[p - 1] == ' ' || line[p - 1] == ':' || line[p - 1] == '"';
        if (!start || e >= line.size() || line[e] != '=') { p = e; continue; }
        if (++e < line.size() && line[e] == '"') { size_t q = line.find('"', e + 1); return std::string(line.substr(e + 1, (q == std::string_view::npos ? line.size() : q) - e - 1)); }
        size_t q = line.find_first_of(" ,", e);
        return std::string(line.substr(e, (q == std::string_view::npos ? line.size() : q) - e));
    }
    return "";
}
/** The name starts after the first comma that is not inside quotes. */
std::string nameOf(std::string_view line) {
    bool q = false;
    for (size_t i = 0; i < line.size(); i++) {
        if (line[i] == '"') q = !q;
        else if (line[i] == ',' && !q) return trim(line.substr(i + 1));
    }
    size_t p = line.rfind(',');                     // unbalanced quotes
    return p == std::string_view::npos ? "" : trim(line.substr(p + 1));
}
bool isFile(const std::string& url) {
    std::string u = lower(url.substr(0, url.find_first_of("?#")));
    for (auto e : { ".mp4", ".mkv", ".avi", ".mov", ".m4v", ".webm", ".wmv", ".flv", ".mpg" }) if (endsWith(u, e)) return true;
    return u.find("/movie/") != std::string::npos || u.find("/series/") != std::string::npos;
}
}

Library parseM3u(std::string_view text) {
    Library lib;
    std::unordered_map<std::string, size_t> seriesAt;
    std::string info, group;
    for (size_t i = 0; i < text.size();) {
        size_t e = text.find('\n', i);
        if (e == std::string_view::npos) e = text.size();
        std::string line = trim(text.substr(i, e - i));
        i = e + 1;
        if (line.empty()) continue;
        if (line.rfind("#EXTM3U", 0) == 0 || line.rfind("\xEF\xBB\xBF#EXTM3U", 0) == 0) {
            lib.epgUrl = attr(line, "x-tvg-url");
            if (lib.epgUrl.empty()) lib.epgUrl = attr(line, "url-tvg");
            continue;
        }
        if (line.rfind("#EXTINF", 0) == 0) { info = line; group.clear(); continue; }
        if (line.rfind("#EXTGRP:", 0) == 0) { group = trim(line.substr(8)); continue; }
        if (line[0] == '#' || info.empty()) continue;
        std::string g = attr(info, "group-title"), name = nameOf(info), logo = attr(info, "tvg-logo");
        if (g.empty()) g = group;
        if (name.empty()) name = attr(info, "tvg-name");
        Episode ep;
        if (!isFile(line)) lib.live.push_back({ name, g, logo, attr(info, "tvg-id"), line, 0 });
        else if (parseEpisode(name, ep)) {
            auto at = seriesAt.emplace(titleKey(ep.series), lib.series.size());
            if (at.second) lib.series.push_back({ "m3u:" + titleKey(ep.series), withoutYear(ep.series), g, logo, yearOf(ep.series), {}, true });
            lib.series[at.first->second].episodes.push_back({ line, name, line, ep.season, ep.number, "" });
        } else lib.movies.push_back({ line, withoutYear(name), g, logo, line, yearOf(name) });
        info.clear();
    }
    for (auto& s : lib.series) std::stable_sort(s.episodes.begin(), s.episodes.end(), [](auto& a, auto& b) { return a.season != b.season ? a.season < b.season : a.number < b.number; });
    return lib;
}

bool xtreamLink(const std::string& url, std::string& server, std::string& user, std::string& pass) {
    size_t q = url.find('?');
    if (q == std::string::npos || !endsWith(lower(url.substr(0, q)), "/get.php")) return false;
    auto value = [&](const std::string& name) {
        for (size_t i = q + 1; i < url.size();) {
            size_t e = std::min(url.find('&', i), url.size());
            if (url.compare(i, name.size() + 1, name + "=") == 0) {
                std::string r;
                for (size_t k = i + name.size() + 1; k < e; k++) {
                    if (url[k] == '%' && k + 2 < e && std::isxdigit((unsigned char)url[k + 1]) && std::isxdigit((unsigned char)url[k + 2])) { r += (char)std::strtol(url.substr(k + 1, 2).c_str(), nullptr, 16); k += 2; }
                    else r += url[k];
                }
                return r;
            }
            i = e + 1;
        }
        return std::string();
    };
    std::string u = value("username"), p = value("password");
    if (u.empty() || p.empty()) return false;
    server = url.substr(0, q); user = u; pass = p;
    return true;
}

Xtream::Xtream(std::string server, std::string u, std::string p, HttpGet g) : base(trim(server)), user(std::move(u)), pass(std::move(p)), get(std::move(g)) {
    if (base.find("://") == std::string::npos) base = "http://" + base;
    size_t path = base.find('/', base.find("://") + 3);
    if (path != std::string::npos) base.resize(path);           // …/get.php or /player_api.php pasted along
}
std::string Xtream::api(const std::string& action) const {
    return base + "/player_api.php?username=" + urlEncode(user) + "&password=" + urlEncode(pass) + "&action=" + action;
}
bool Xtream::fetch(const std::string& action, Json& out, std::string& error) {
    bool ok = false;
    std::string body = get(api(action), ok);
    if (!ok) { error = "no answer from the server"; return false; }
    if (!Json::parse(body, out)) { error = "the server sent something that is not a list"; return false; }
    return true;
}
std::unordered_map<std::string, std::string> Xtream::names(const char* action) {
    std::unordered_map<std::string, std::string> r; Json j; std::string e;
    if (fetch(action, j, e)) for (auto& c : j.items) r[c.str("category_id")] = c.str("category_name");
    return r;
}
bool Xtream::load(Library& lib, std::string& error) {
    if (!loadLive(lib, error)) return false;
    loadFilms(lib);
    return true;
}
bool Xtream::loadLive(Library& lib, std::string& error) {
    std::string auth = "/" + urlEncode(user) + "/" + urlEncode(pass) + "/";
    Json j;
    if (!fetch("get_live_streams", j, error)) return false;
    auto cats = names("get_live_categories");
    for (auto& x : j.items) lib.live.push_back({ x.str("name"), cats[x.str("category_id")], x.str("stream_icon"), x.str("epg_channel_id"), base + "/live" + auth + x.str("stream_id") + ".ts", x.num("tv_archive") ? std::max(1, (int)x.num("tv_archive_duration", 1)) : 0 });
    lib.epgUrl = base + "/xmltv.php?username=" + urlEncode(user) + "&password=" + urlEncode(pass);
    return true;
}
void Xtream::loadFilms(Library& lib) {
    std::string auth = "/" + urlEncode(user) + "/" + urlEncode(pass) + "/", e;
    Json j;
    if (fetch("get_vod_streams", j, e)) {
        auto cats = names("get_vod_categories");
        for (auto& x : j.items) {
            std::string id = x.str("stream_id"), n = x.str("name");
            int y = yearOf(n);
            lib.movies.push_back({ "x:m" + id, withoutYear(n), cats[x.str("category_id")], x.str("stream_icon"), base + "/movie" + auth + id + "." + x.str("container_extension", "mp4"), y ? y : (int)x.num("year"), x.num("added") });
        }
    }
    if (fetch("get_series", j, e)) {
        auto cats = names("get_series_categories");
        for (auto& x : j.items) { std::string n = x.str("name"); lib.series.push_back({ x.str("series_id"), withoutYear(n), cats[x.str("category_id")], x.str("cover"), yearOf(n), {}, false, x.num("last_modified") }); }
    }
}
std::string wideTmdb(std::string u) { size_t p = u.find("image.tmdb.org/t/p/"); if (p != std::string::npos) { p += 19; size_t e = u.find('/', p); if (e != std::string::npos) u.replace(p, e - p, "w1280"); } return u; }
bool Xtream::loadGuide(const std::string& u, bool all, Programs& out) {
    size_t s = u.rfind('/'), d = u.rfind('.'); if (s == std::string::npos) return false; std::string id = u.substr(s + 1, d != std::string::npos && d > s ? d - s - 1 : std::string::npos), e; Json j;
    if (!fetch(all ? "get_simple_data_table&stream_id=" + id : "get_short_epg&stream_id=" + id + "&limit=4", j, e)) return false;
    out = parseEpg(j); return true;
}
bool Xtream::loadDetails(bool series, const std::string& id, TitleInfo& d) {
    Json j; std::string e; if (!fetch(series ? "get_series_info&series_id=" + urlEncode(id) : "get_vod_info&vod_id=" + urlEncode(id), j, e)) return false;
    auto& i = j["info"]; auto first = [](const Json& x) { std::string u = x.type == Json::Array ? (x.items.empty() ? "" : x.items[0].text) : x.text; return u.rfind("http", 0) == 0 ? u : u.size() > 5 && u[0] == '/' ? "https://image.tmdb.org/t/p/w1280" + u : std::string(); };
    d.plot = i.str("plot", i.str("description")); d.genre = i.str("genre"); d.backdrop = wideTmdb(first(i["backdrop_path"])); d.minutes = (int)i.num("duration_secs") / 60; if (d.minutes <= 0) d.minutes = (int)i.num("episode_run_time");
    double r = std::atof(i.str("rating").c_str()); if (r > 0 && r <= 10) { char b[16]; std::snprintf(b, sizeof b, "%.1f", r); d.rating = b; }
    std::string c = i.str("cast", i.str("actors")); for (size_t k = 0; k < c.size() && d.cast.size() < 8;) { size_t n = std::min(c.find(',', k), c.size()); std::string x = trim(c.substr(k, n - k)); if (!x.empty()) d.cast.push_back({ x, "", "", "" }); k = n + 1; }
    return true;
}
bool Xtream::loadEpisodes(Series& s, std::string& error) {
    Json j;
    if (!fetch("get_series_info&series_id=" + urlEncode(s.id), j, error)) return false;
    s.episodes.clear();
    auto add = [&](const Json& list) {
        for (auto& x : list.items) s.episodes.push_back({ "x:e" + x.str("id"), x.str("title"), base + "/series/" + urlEncode(user) + "/" + urlEncode(pass) + "/" + x.str("id") + "." + x.str("container_extension", "mp4"), (int)x.num("season"), (int)x.num("episode_num"), x["info"].str("movie_image") });
    };
    for (auto& f : j["episodes"].fields) add(f.second);         // {"1": [...]}; some servers send [[...]]
    for (auto& f : j["episodes"].items) add(f);
    std::stable_sort(s.episodes.begin(), s.episodes.end(), [](auto& a, auto& b) { return a.season != b.season ? a.season < b.season : a.number < b.number; });
    s.loaded = true;
    return true;
}
}
