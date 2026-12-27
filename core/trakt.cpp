#include "core/trakt.hpp"
#include "core/library.hpp"
#include "core/text.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace ui4 {
static const std::string API = "https://api.trakt.tv", AUTH = "https://auth.trakt.tv";

std::string sha256(const std::string& s) {
    static const uint32_t K[64] = { 0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
        0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2 };
    uint32_t h[8] = { 0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19 };
    std::string d = s; d += (char)0x80; while (d.size() % 64 != 56) d += (char)0;
    for (int i = 7; i >= 0; i--) d += (char)((uint64_t)s.size() * 8 >> (i * 8));
    auto r = [](uint32_t x, int n) { return x >> n | x << (32 - n); };
    for (size_t o = 0; o < d.size(); o += 64) {
        uint32_t w[64], v[8]; std::memcpy(v, h, sizeof v);
        for (int i = 0; i < 16; i++) w[i] = (uint32_t)(uint8_t)d[o + i * 4] << 24 | (uint32_t)(uint8_t)d[o + i * 4 + 1] << 16 | (uint32_t)(uint8_t)d[o + i * 4 + 2] << 8 | (uint8_t)d[o + i * 4 + 3];
        for (int i = 16; i < 64; i++) w[i] = w[i - 16] + (r(w[i - 15], 7) ^ r(w[i - 15], 18) ^ w[i - 15] >> 3) + w[i - 7] + (r(w[i - 2], 17) ^ r(w[i - 2], 19) ^ w[i - 2] >> 10);
        for (int i = 0; i < 64; i++) {
            uint32_t a = v[7] + (r(v[4], 6) ^ r(v[4], 11) ^ r(v[4], 25)) + ((v[4] & v[5]) ^ (~v[4] & v[6])) + K[i] + w[i], b = (r(v[0], 2) ^ r(v[0], 13) ^ r(v[0], 22)) + ((v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2]));
            for (int k = 7; k > 0; k--) v[k] = v[k - 1];
            v[4] += a; v[0] = a + b;
        }
        for (int i = 0; i < 8; i++) h[i] += v[i];
    }
    std::string out; for (uint32_t x : h) for (int i = 24; i >= 0; i -= 8) out += (char)(x >> i);
    return out;
}
std::string base64url(const std::string& s) {
    static const char* C = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_"; std::string o;
    for (size_t i = 0; i < s.size(); i += 3) { uint32_t v = 0; int n = (int)std::min<size_t>(3, s.size() - i); for (int k = 0; k < 3; k++) v = v << 8 | (k < n ? (uint8_t)s[i + k] : 0); for (int k = 0; k <= n; k++) o += C[v >> (18 - k * 6) & 63]; }
    return o;
}
long long isoTime(const std::string& s) {
    int y, mo, d, h, mi, se; if (std::sscanf(s.c_str(), "%d-%d-%dT%d:%d:%d", &y, &mo, &d, &h, &mi, &se) != 6) return 0;
    y -= mo <= 2; long long era = y / 400, yoe = y - era * 400, doy = (153 * (mo + (mo > 2 ? -3 : 9)) + 2) / 5 + d - 1, doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return (era * 146097 + doe - 719468) * 86400 + h * 3600 + mi * 60 + se;
}
Title cleanTitle(const std::string& n, int year) {
    std::string s = trim(n); Title t; t.year = year ? year : yearOf(s);
    auto code = [&](size_t a, size_t b) { if (b <= a || b - a > 5) return false; for (size_t i = a; i < b; i++) if (!std::isalnum((unsigned char)s[i]) || std::islower((unsigned char)s[i])) return false; return true; };
    for (int again = 0; again < 3; again++) {                                    // "|NL| ", "[ALL] ", "NL - ", "EN: "
        size_t e = std::string::npos;
        if (!s.empty() && (s[0] == '|' || s[0] == '[')) { size_t c = s.find(s[0] == '|' ? '|' : ']', 1); if (c != std::string::npos && code(1, c)) e = c + 1; }
        else { size_t c = 0; while (c < s.size() && std::isupper((unsigned char)s[c])) c++; size_t k = c; while (k < s.size() && s[k] == ' ') k++; if (c >= 2 && c <= 3 && k < s.size() && (s[k] == '|' || s[k] == ':' || (s[k] == '-' && k > c))) e = k + 1; }
        if (e == std::string::npos || trim(s.substr(e)).empty()) break;
        s = trim(s.substr(e));
    }
    s = withoutYear(s); size_t b; while ((b = s.rfind('[')) != std::string::npos && b > 0 && s.find(']', b) != std::string::npos) s = trim(s.substr(0, b));
    for (auto x : { " 4K", " UHD", " FHD", " HQ", " HD" }) if (endsWith(s, x)) { s = trim(s.substr(0, s.size() - std::strlen(x))); break; }
    t.name = s; return t;
}

HttpAnswer Trakt::call(const std::string& method, const std::string& url, const std::string& body, bool auth) {
    Request r{ method, url, body, { { "Content-Type", "application/json" }, { "trakt-api-version", "2" }, { "trakt-api-key", id } } };
    if (auth && !access.empty()) r.headers.push_back({ "Authorization", "Bearer " + access });
    return fetch(r);
}
void Trakt::keep(const Json& j) { access = j.str("access_token"); refresh = j.str("refresh_token"); long long at = j.num("created_at"); expires = (at ? at : now()) + j.num("expires_in"); }
bool Trakt::load(const std::string& s) { Json j; if (!Json::parse(s, j) || j.str("client") != id) return false; access = j.str("access"); refresh = j.str("refresh"); name = j.str("user"); expires = j.num("expires"); return linked(); }
std::string Trakt::save() const { return "{\"client\":" + Json::quote(id) + ",\"access\":" + Json::quote(access) + ",\"refresh\":" + Json::quote(refresh) + ",\"user\":" + Json::quote(name) + ",\"expires\":" + std::to_string(expires) + "}"; }
bool Trakt::begin(Login& l, std::string& error) {
    std::string raw(48, 0); FILE* f = std::fopen("/dev/urandom", "rb"); bool ok = f && std::fread(raw.data(), 1, raw.size(), f) == raw.size(); if (f) std::fclose(f);
    if (!ok) { error = "no random numbers"; return false; }
    l.verifier = base64url(raw);
    auto r = call("POST", AUTH + "/oauth/device/code", "{\"client_id\":" + Json::quote(id) + ",\"code_challenge\":" + Json::quote(base64url(sha256(l.verifier))) + ",\"code_challenge_method\":\"S256\"}", false); Json j;
    if (!r.ok() || !Json::parse(r.body, j) || j.str("user_code").empty()) { error = r.error.empty() ? "HTTP " + std::to_string(r.status) : r.error; return false; }
    l.code = j.str("user_code"); l.device = j.str("device_code"); l.url = j.str("verification_url", "https://trakt.tv/activate"); l.every = std::max(1, (int)j.num("interval", 5)); l.until = now() + j.num("expires_in", 600); return true;
}
Trakt::Poll Trakt::poll(const Login& l) {
    if (now() > l.until) return Expired;
    auto r = call("POST", AUTH + "/oauth/device/token", "{\"code\":" + Json::quote(l.device) + ",\"client_id\":" + Json::quote(id) + ",\"code_verifier\":" + Json::quote(l.verifier) + "}", false); Json j;
    if (r.ok() && Json::parse(r.body, j) && !j.str("access_token").empty()) {
        keep(j); auto w = call("GET", API + "/users/settings", "", true); Json u; name = w.ok() && Json::parse(w.body, u) ? u["user"].str("username") : ""; return Linked;
    }
    return r.status == 400 ? Wait : r.status == 0 || r.status == 429 || r.status >= 500 ? Retry : r.status == 410 ? Expired : Denied;
}
void Trakt::unlink() { if (linked()) call("POST", AUTH + "/oauth/revoke", "{\"token\":" + Json::quote(access) + ",\"client_id\":" + Json::quote(id) + "}", false); access.clear(); refresh.clear(); name.clear(); expires = 0; }
bool Trakt::fresh() {
    if (!linked()) return false;
    if (refresh.empty() || expires - now() > 2 * 86400) return true;
    auto r = call("POST", AUTH + "/oauth/token", "{\"refresh_token\":" + Json::quote(refresh) + ",\"client_id\":" + Json::quote(id) + ",\"grant_type\":\"refresh_token\"}", false); Json j;
    if (r.ok() && Json::parse(r.body, j) && !j.str("access_token").empty()) keep(j);
    else if (r.status == 400 || r.status == 401) { access.clear(); refresh.clear(); name.clear(); }
    return linked();
}
/** Trakt's own number of a title: it only counts what comes with a number. */
long long Trakt::find(const Title& t) {
    std::string kind = t.season < 0 ? "movie" : "show", want = titleKey(t.name), key = kind + "|" + want + "|" + std::to_string(t.year);
    if (want.empty()) return 0;
    if (auto k = known.find(key); k != known.end()) return k->second;
    auto same = [&](const Json& x) { int y = (int)x.num("year"); return titleKey(x.str("title")) == want && (!t.year || !y || std::abs(y - t.year) <= 1); };
    auto number = [](const Json& x) { return x["ids"].num("trakt"); };
    long long hit = 0; Json j;
    if (t.year) {
        std::string slug; for (char c : lower(t.name)) if (std::isalnum((unsigned char)c)) slug += c; else if (c != '\'' && !slug.empty() && slug.back() != '-') slug += '-';
        while (!slug.empty() && slug.back() == '-') slug.pop_back();
        auto r = call("GET", API + "/" + kind + "s/" + slug + "-" + std::to_string(t.year), "", false); if (r.ok() && Json::parse(r.body, j) && same(j)) hit = number(j);
    }
    if (!hit) {
        auto r = call("GET", API + "/search/" + kind + "?query=" + urlEncode(t.name) + (t.year ? "&years=" + std::to_string(t.year) : "") + "&limit=50", "", false);
        if (!r.ok()) return 0;                                                   // no connection: ask again next time
        int n = 0, best = 99; if (Json::parse(r.body, j)) for (auto& x : j.items) if (same(x[kind])) { n++; int d = std::abs((int)x[kind].num("year") - t.year); if (d < best || !hit) { best = d; hit = number(x[kind]); } }
        if (!t.year && n != 1) hit = 0;                                          // better nothing than the wrong movie
    }
    return known[key] = hit;
}
bool Trakt::scrobble(Action a, const Title& t, double percent) {
    if (!fresh()) return false;
    long long n = find(t); if (!n) return false;
    std::string what = "{\"ids\":{\"trakt\":" + std::to_string(n) + "}}", b = "{\"progress\":" + std::to_string(std::clamp(percent, 0.0, 100.0)) + ",";
    b += t.season < 0 ? "\"movie\":" + what + "}" : "\"show\":" + what + ",\"episode\":{\"season\":" + std::to_string(t.season) + ",\"number\":" + std::to_string(t.episode) + "}}";
    auto r = call("POST", API + "/scrobble/" + (a == Start ? "start" : a == Pause ? "pause" : "stop"), b, true); return r.ok() || r.status == 409;
}
bool Trakt::details(const Title& t, const std::string& lang, TitleInfo& d, bool pictures) {
    long long n = find(t); if (!n) return false;
    std::string at = API + (t.season < 0 ? "/movies/" : "/shows/") + std::to_string(n); Json j; auto https = [](const std::string& u) { return u.empty() || u.rfind("http", 0) == 0 ? u : "https://" + u; };
    auto r = call("GET", at + "?extended=full,images", "", false); if (!r.ok() || !Json::parse(r.body, j)) return false;
    if (d.backdrop.empty() && !j["images"]["fanart"].items.empty()) d.backdrop = https(j["images"]["fanart"].items[0].text);
    if (d.plot.empty()) d.plot = j.str("overview");
    if (!d.minutes) d.minutes = (int)j.num("runtime");
    if (d.genre.empty()) for (auto& g : j["genres"].items) { if (std::count(d.genre.begin(), d.genre.end(), ',') >= 2) break; std::string x = g.text; if (!x.empty()) x[0] = (char)std::toupper((unsigned char)x[0]); d.genre += (d.genre.empty() ? "" : ", ") + x; }
    if (pictures) return true;
    if (lang != "en") if (auto q = call("GET", at + "/translations/" + lang, "", false); q.ok() && Json::parse(q.body, j)) for (auto& x : j.items) if (!x.str("overview").empty()) { d.plot = x.str("overview"); break; }
    if (auto q = call("GET", at + "/ratings?extended=all", "", false); q.ok() && Json::parse(q.body, j)) {
        double im = std::atof(j["imdb"].str("rating").c_str()), tr = j["trakt"].num("votes") >= 20 ? std::atof(j["trakt"].str("rating").c_str()) : 0, v = im > 0 ? im : tr;
        if (v > 0) { char b[16]; std::snprintf(b, sizeof b, "%.1f", v); d.rating = b; d.ratingFrom = im > 0 ? "IMDb" : "Trakt"; } }
    if (auto q = call("GET", at + "/people?extended=images", "", false); q.ok() && Json::parse(q.body, j) && !j["cast"].items.empty()) {
        d.cast.clear(); for (auto& x : j["cast"].items) { if (d.cast.size() >= 8) break; auto& p = x["person"]; auto& h = p["images"]["headshot"].items; std::string u = h.empty() ? "" : https(h[0].text); if (size_t m = u.find("/medium/"); m != std::string::npos) u.replace(m, 8, "/thumb/"); d.cast.push_back({ p.str("name"), x["characters"].items.empty() ? x.str("character") : x["characters"].items[0].text, u, p["ids"].str("slug", p["ids"].str("trakt")) }); } }
    d.full = true; return true;
}
bool Trakt::favorites(std::vector<Liked>& out) {
    if (!fresh()) return false; out.clear();
    for (bool movie : { true, false }) { Json j; auto r = call("GET", API + "/sync/favorites/" + (movie ? "movies" : "shows") + "?limit=1000", "", true); if (!r.ok() || !Json::parse(r.body, j) || j.type != Json::Array) return false; for (auto& x : j.items) { auto& t = x[movie ? "movie" : "show"]; if (long long n = t["ids"].num("trakt")) out.push_back({ movie, n, t.str("title"), (int)t.num("year") }); } }
    return true;
}
int Trakt::like(bool on, const std::vector<Liked>& l) {
    if (!fresh()) return 0; std::string m, s; for (auto& x : l) { auto& o = x.movie ? m : s; o += (o.empty() ? "" : ",") + std::string("{\"ids\":{\"trakt\":") + std::to_string(x.id) + "}}"; }
    return call("POST", API + "/sync/favorites" + (on ? "" : "/remove"), "{\"movies\":[" + m + "],\"shows\":[" + s + "]}", true).status;
}
std::vector<Trakt::Role> Trakt::roles(const std::string& p) {
    std::vector<Role> o; for (bool movie : { true, false }) { Json j; auto r = call("GET", API + "/people/" + urlEncode(p) + (movie ? "/movies" : "/shows"), "", false); if (r.ok() && Json::parse(r.body, j)) for (auto& x : j["cast"].items) { auto& t = x[movie ? "movie" : "show"]; if (!t.str("title").empty()) o.push_back({ movie, t.str("title"), (int)t.num("year") }); } }
    return o;
}
std::vector<Trakt::Review> Trakt::reviews(const Title& t) {
    std::vector<Review> o; long long n = find(t); Json j; if (!n) return o;
    auto r = call("GET", API + (t.season < 0 ? "/movies/" : "/shows/") + std::to_string(n) + "/comments/likes?limit=30", "", false);
    if (r.ok() && Json::parse(r.body, j)) for (auto& x : j.items) { Review v{ x["user"].str("name", x["user"].str("username")), trim(x.str("comment")), (int)x.num("user_rating", x["user_stats"].num("rating")), (int)x.num("likes"), x["spoiler"].text == "true" }; if (v.who.empty()) v.who = x["user"].str("username"); if (!v.text.empty()) o.push_back(v); }
    return o;
}
bool Trakt::watched(Watched& w, int limit) {
    if (!fresh()) return false;
    Json m, s, p; auto a = call("GET", API + "/sync/watched/movies", "", true), b = call("GET", API + "/sync/watched/shows", "", true), c = call("GET", API + "/sync/playback?extended=full&limit=40", "", true);
    if (!a.ok() || !b.ok() || !Json::parse(a.body, m) || !Json::parse(b.body, s)) return false;
    w = {};
    for (auto& x : m.items) w.movies[titleKey(x["movie"].str("title")) + "|" + std::to_string(x["movie"].num("year"))] = isoTime(x.str("last_watched_at"));
    for (auto& x : s.items) {
        Watched::Show h; h.title = x["show"].str("title"); h.year = (int)x["show"].num("year"); h.id = x["show"]["ids"].num("trakt"); h.at = isoTime(x.str("last_watched_at"));
        for (auto& q : x["seasons"].items) for (auto& e : q["episodes"].items) h.episodes.insert({ (int)q.num("number"), (int)e.num("number") });
        w.shows.push_back(std::move(h));
    }
    std::sort(w.shows.begin(), w.shows.end(), [](auto& x, auto& y) { return x.at > y.at; });
    for (size_t i = 0; i < w.shows.size() && (int)i < limit; i++) if (auto& h = w.shows[i]; h.episodes.empty() && h.id) {            // Trakt leaves the episodes out of the list
        auto r = call("GET", API + "/shows/" + std::to_string(h.id) + "/progress/watched?hidden=false&specials=false&count_specials=false", "", true); Json j;
        if (r.ok() && Json::parse(r.body, j)) for (auto& q : j["seasons"].items) for (auto& e : q["episodes"].items) if (e["completed"].text == "true") h.episodes.insert({ (int)q.num("number"), (int)e.num("number") });
    }
    if (c.ok() && Json::parse(c.body, p)) for (auto& x : p.items) {
        bool movie = x.str("type") == "movie"; const Json& o = movie ? x["movie"] : x["show"]; Watched::Half h; h.title = { o.str("title"), (int)o.num("year"), movie ? -1 : (int)x["episode"].num("season"), movie ? 0 : (int)x["episode"].num("number") };
        h.percent = std::atof(x.str("progress").c_str()); h.minutes = (int)(movie ? o : x["episode"]).num("runtime"); if (h.minutes <= 0) h.minutes = (int)o.num("runtime"); h.at = isoTime(x.str("paused_at")); if (h.percent > 1 && h.percent < 95 && h.minutes > 0) w.half.push_back(h);
    }
    return true;
}
}
