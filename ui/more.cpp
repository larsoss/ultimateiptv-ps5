// More screens: search, TV guide, what somebody plays in, reviews, PIN.
#include "core/text.hpp"
#include "ui/app.hpp"
#include <algorithm>
#include <cmath>
#include <ctime>
namespace ui4 {
namespace {
const Color ACCENT = rgb(0xFF9A4D), DARK = rgb(0x1A0F08), WHITE = rgb(0xF6F1EC), SOFT = rgb(0xB9AEA4);
constexpr float LEFT = 200, TIME_X = 560, TIME_W = 1320; constexpr int RAILS = 6, GUIDE = 8, FOUND = 5, SPAN = 9000;       // 2.5 hours
const std::string KEYS = "abcdefghijklmnopqrstuvwxyz0123456789";          // then: space, one back, clear
static char keyLetter(int i, bool rtl) { return KEYS[(size_t)(rtl ? i / 6 * 6 + 5 - i % 6 : i)]; }          // the letters stay a b c from left to right
static int pinDigit(int i, bool rtl) { return rtl && i < 9 ? i / 3 * 3 + 3 - i % 3 : i + 1; }
/** For searching: small letters, no accents, no marks. */
std::string fold(std::string_view s) {
    static const char* A = "aaaaaaaceeeeiiiidnooooo ouuuuyty";            // U+00E0…
    std::string l = lower(s), o; for (size_t i = 0; i < l.size(); i++) { unsigned char c = (unsigned char)l[i]; if (c == 0xC3 && i + 1 < l.size()) { unsigned char d = (unsigned char)l[++i]; o += d >= 0xA0 ? A[(d - 0xA0) & 31] : ' '; } else if (c >= 0x80 || std::isalnum(c)) o += (char)c; else if (c != '\'' && !o.empty() && o.back() != ' ') o += ' '; } return o;
}
std::string hhmm(long long t) { std::time_t n = (std::time_t)t; std::tm l{}; localtime_r(&n, &l); char b[8]; std::snprintf(b, sizeof b, "%02d:%02d", l.tm_hour, l.tm_min); return b; }
}
long long App::unixNow() const { return svc.unixTime ? svc.unixTime() : clockNow(); }
void App::heart(Canvas& c, float x, float y, float s, Color k) { c.box({ x - 12 * s, y - 10 * s, 13 * s, 13 * s }, 6.5f * s, k); c.box({ x - 1 * s, y - 10 * s, 13 * s, 13 * s }, 6.5f * s, k); c.triangle(x - 11.4f * s, y, x + 11.4f * s, y, x, y + 12 * s, k); c.box({ x - 6 * s, y - 5 * s, 12 * s, 7 * s }, 0, k); }
bool App::heartOn(const Tile& x) const { return liked.count(x.channel >= 0 ? lib.live[x.channel].url : x.movie >= 0 ? lib.movies[x.movie].id : x.series >= 0 ? lib.series[x.series].id : ""); }
void App::favoritesChanged() { std::string g = groups.empty() ? "" : groups[group], u = groups.empty() || inGroup[group].empty() ? "" : lib.live[inGroup[group][std::min(chan, (int)inGroup[group].size() - 1)]].url; liked.clear(); for (auto& f : favorites) liked.insert(f.id); index(); group = 0; for (int i = 0; i < (int)groups.size(); i++) if (groups[i] == g) group = i; chan = 0; if (!groups.empty()) for (int i = 0; i < (int)inGroup[group].size(); i++) if (lib.live[inGroup[group][i]].url == u) chan = i; chanRow = std::max(0, std::min(chanRow, chan / 6)); refresh(); }
void App::toggleFavorite(const Tile& x) {
    Favorite f; if (x.channel >= 0) f = { Favorite::Channel, lib.live[x.channel].url, lib.live[x.channel].name, 0 }; else if (x.movie >= 0) f = { Favorite::Movie, lib.movies[x.movie].id, lib.movies[x.movie].title, lib.movies[x.movie].year }; else if (x.series >= 0) f = { Favorite::Show, lib.series[x.series].id, lib.series[x.series].title, lib.series[x.series].year }; else return;
    auto i = std::find_if(favorites.begin(), favorites.end(), [&](auto& y) { return y.id == f.id; }); if (i != favorites.end()) favorites.erase(i); else favorites.push_back(f);
    favoritesChanged(); if (onFavorites) onFavorites();
}
std::vector<std::pair<int, std::string>> App::buttons() const {
    std::string id; if (cur.movie >= 0) id = lib.movies[cur.movie].id; else if (cur.series >= 0 && episode < (int)lib.series[cur.series].episodes.size()) id = lib.series[cur.series].episodes[episode].id;
    bool going = history.resumeAt(id) > 0; std::vector<std::pair<int, std::string>> b{ { 0, t(going ? "resume" : "watch") } }; if (going) b.push_back({ 1, t("restart") }); b.push_back({ 2, t("favorite") }); b.push_back({ 3, t("reviews") });
    if (cur.movie >= 0 ? going : cur.series >= 0 && history.nextEpisode(lib.series[cur.series]) >= 0 && !history.dismissed(lib.series[cur.series])) b.push_back({ 4, t("forget") }); return b;
}
// ---- left bar
void App::go(int i) {
    picking = false;
    switch (i) { case 0: if (scr != Search) beforeSearch = scr; scr = Search; onFound = false; break; case 1: open(Movies); break; case 2: open(Shows); break; case 3: open(Live); break;
        case 4: if (scr != Guide) beforeGuide = scr == Live ? Live : Menu; scr = Guide; guideAt = guideFirst = groups.empty() ? 0 : std::min(chan, std::max(0, (int)inGroup[group].size() - 1)); guideTime = unixNow(); guideFrom = guideTime / 1800 * 1800 - 1800; break; default: openOptions(); }
}
bool App::keyRail(Key k) {
    if (onRail) {
        if (k == Key::Up || k == Key::Down) railAt = std::clamp(railAt + (k == Key::Down ? 1 : -1), 0, RAILS - 1);
        else if (k == Key::Ok) { onRail = false; go(railAt); } else if (k == Key::Right) onRail = false; else if (k == Key::Back) { onRail = false; scr = Menu; }
        return true;
    }
    if (k != Key::Left) return false;
    bool edge = scr == Live ? !picking && !onGroups && (groups.empty() || chan % 6 == 0) : (scr == Movies || scr == Shows) ? rows.empty() || rows[row].focus == 0 : scr == Search ? !onFound && keyAt % 6 == 0 : scr == Details ? onSeasons ? lib.series[cur.series].episodes[episode].season == seasons().front() : onEpisodes ? episode == 0 || lib.series[cur.series].episodes[episode - 1].season != lib.series[cur.series].episodes[episode].season : onCast ? cur.movie >= 0 && castAt == 0 : button == 0 : scr == People ? roles.empty() || roles[rolesRow].focus == 0 : false;
    if (!edge) return false;
    onRail = true; railMouse = false; railAt = scr == Search ? 0 : scr == Live ? 3 : scr == Shows || (scr == Details && back == Shows) ? 2 : 1; return true;
}
void App::moveRow(Row& r, int step, int tiles) { int n = (int)r.tiles.size(); r.focus = std::clamp(r.focus + step, 0, n - 1); r.first = std::clamp(r.first, std::max(0, r.focus - tiles + 2), r.focus); }
void App::drawRowList(Canvas& c, std::vector<Row>& l, int at, float left, float y, int tiles, bool focused) {
    for (int i = at; i < (int)l.size() && i < at + 2; i++) {
        const Row& r = l[i]; float top = y + (i - at) * 470.f; c.text(left, top + 10, r.title, 30, Fonts::ExtraBold, WHITE, 1500);
        for (int k = r.first; k < std::min((int)r.tiles.size(), r.first + tiles + 1); k++) { Rect p{ left + (k - r.first) * 244.f, top + 34, 220, 330 }; bool f = focused && i == at && k == r.focus; hit(p, HTile, i, k); poster(c, r.tiles[k], p, f); c.text(p.x, p.y + 366, tileTitle(r.tiles[k]), 22, Fonts::SemiBold, WHITE, 220); }
    }
}
// ---- seasons of a series: a row of buttons above the episodes; moving along it takes the episodes with it
std::vector<int> App::seasons() const { std::vector<int> l; for (auto& e : lib.series[cur.series].episodes) if (l.empty() || l.back() != e.season) l.push_back(e.season); return l; }
void App::toSeason(int season) {
    auto& e = lib.series[cur.series].episodes; int first = -1, next = -1;
    for (int i = 0; i < (int)e.size(); i++) if (e[i].season == season) { if (first < 0) first = i; if (next < 0 && !history.seen(e[i].id)) next = i; }
    if (first < 0) return;
    episode = next < 0 ? first : next; epFirst = std::max(first, episode - 1); onSeasons = true; onEpisodes = onCast = false;
}
void App::stepSeason(int step) {
    bool below = onEpisodes, row = onSeasons, cast = onCast; auto l = seasons(); int at = (int)(std::find(l.begin(), l.end(), lib.series[cur.series].episodes[episode].season) - l.begin()), to = std::clamp(at + step, 0, (int)l.size() - 1);
    if (to != at) toSeason(l[to]); onEpisodes = below; onSeasons = row; onCast = cast;
}
void App::drawSeasons(Canvas& c) {
    auto l = seasons(); int now = lib.series[cur.series].episodes[episode].season, at = (int)(std::find(l.begin(), l.end(), now) - l.begin()); auto name = [&](int n) { return n ? t("season") + " " + std::to_string(n) : t("specials"); };
    if (l.size() < 2) { c.text(LEFT, 610, name(now), 30, Fonts::ExtraBold, WHITE); return; }
    std::vector<float> w; for (int n : l) w.push_back(c.measure(name(n), 22, Fonts::SemiBold) + 44);
    // the chosen season is always in view, with the one before it
    const float RIGHT = 1880; int first = 0; auto end = [&](int from) { float x = LEFT; for (int i = from; i <= std::min(at + 1, (int)l.size() - 1); i++) x += w[i] + 12; return x; }; while (first < at && end(first) > RIGHT) first++;
    float x = LEFT;
    for (int i = first; i < (int)l.size() && x + w[i] <= RIGHT; i++) {
        Rect r{ x, 582, w[i], 46 }; hit(r, HSeason, l[i]); bool on = i == at, f = on && onSeasons && !onRail;
        if (f) c.shadow(r, 23, 22, rgb(0xE8772E, .45f)); c.box(r, 23, f ? ACCENT : rgb(0xFFFFFF, on ? .22f : .08f)); if (on && !f) c.border(r, 23, 2, ACCENT);
        c.text(x + 22, 612, name(l[i]), 22, Fonts::SemiBold, f ? DARK : on ? WHITE : SOFT); x += w[i] + 12;
    }
}
// ---- search
void App::search(const std::string& q) { if (scr != Search) beforeSearch = scr; scr = Search; onRail = false; query = q; find(); onFound = !found.empty(); }
void App::type(const std::string& x) { if (scr != Search || x.empty()) return; query += x; onFound = false; find(); }
void App::find() {
    found.clear(); foundRow = 0; std::string q = fold(query); while (!q.empty() && q.back() == ' ') q.pop_back(); if (q.size() < 2) return;
    std::vector<std::string> words; for (size_t i = 0; i < q.size();) { size_t e = std::min(q.find(' ', i), q.size()); if (e > i) words.push_back(q.substr(i, e - i)); i = e + 1; }
    if (foldLive.size() != lib.live.size()) { foldLive.clear(); for (auto& x : lib.live) foldLive.push_back(fold(x.name)); }
    if (foldMovies.size() != lib.movies.size()) { foldMovies.clear(); for (auto& x : lib.movies) foldMovies.push_back(fold(x.title)); }
    if (foldSeries.size() != lib.series.size()) { foldSeries.clear(); for (auto& x : lib.series) foldSeries.push_back(fold(x.title)); }
    auto row = [&](const char* title, const std::vector<std::string>& names, const GroupFilter& f, auto groupAt, auto tileAt) {
        std::vector<std::pair<int, int>> hit; std::unordered_map<std::string, bool> keep;
        for (int i = 0; i < (int)names.size(); i++) {
            auto& n = names[i]; bool ok = true; for (auto& w : words) if (n.find(w) == std::string::npos) { ok = false; break; } if (!ok) continue;
            auto k = keep.emplace(groupAt(i), false); if (k.second) k.first->second = f.keep(groupAt(i)); if (!k.first->second) continue;
            size_t p = n.find(q); hit.push_back({ n == q ? 0 : p == 0 ? 1 : p != std::string::npos && n[p - 1] == ' ' ? 2 : 3, i });
        }
        std::stable_sort(hit.begin(), hit.end(), [](auto& a, auto& b) { return a.first < b.first; }); if (hit.size() > 60) hit.resize(60);
        if (hit.empty()) return; Row r; r.title = t(title); for (auto& h : hit) r.tiles.push_back(tileAt(h.second)); found.push_back(std::move(r)); };
    row("movies", foldMovies, filmFilter, [&](int i) -> const std::string& { return lib.movies[i].group; }, [](int i) { Tile x; x.movie = i; return x; });
    row("series", foldSeries, filmFilter, [&](int i) -> const std::string& { return lib.series[i].group; }, [](int i) { Tile x; x.series = i; return x; });
    row("channels", foldLive, liveFilter, [&](int i) -> const std::string& { return lib.live[i].group; }, [](int i) { Tile x; x.channel = i; return x; });
}
void App::keySearch(Key k) {
    int dx = k == Key::Right ? 1 : k == Key::Left ? -1 : 0, dy = k == Key::Down ? 1 : k == Key::Up ? -1 : 0;
    if (onFound && !found.empty()) {
        Row& r = found[foundRow];
        if (k == Key::Back) onFound = false; else if (dx < 0 && !r.focus) onFound = false; else if (dx) moveRow(r, dx, FOUND); else if (dy) foundRow = std::clamp(foundRow + dy, 0, (int)found.size() - 1); else if (k == Key::PageDown || k == Key::PageUp) moveRow(r, k == Key::PageDown ? 4 : -4, FOUND);
        else if (k == Key::Favorite) toggleFavorite(r.tiles[r.focus]);
        else if (k == Key::Ok) { Tile x = r.tiles[r.focus]; if (x.channel < 0) openDetails(x, Search); else { Play p; if (openChannel(lib.live[x.channel].url, p) && svc.play) svc.play(p); } }
        return;
    }
    if (k == Key::Back) { if (query.empty()) scr = beforeSearch == Search || beforeSearch == Details || beforeSearch == People ? Menu : beforeSearch; else { query.clear(); find(); } return; }
    if (k == Key::Categories) { if (!query.empty()) { do query.pop_back(); while (!query.empty() && ((unsigned char)query.back() & 0xC0) == 0x80); find(); } return; }
    int last = 36 + 2;                                                                       // six in a row; the last row has three wide ones
    if (dx) { if (keyAt >= 36) { if (dx > 0 && keyAt == last) onFound = !found.empty(); else keyAt = std::clamp(keyAt + dx, 36, last); } else if (dx > 0 && keyAt % 6 == 5) onFound = !found.empty(); else keyAt += dx; }
    else if (dy > 0) keyAt = keyAt >= 36 ? keyAt : keyAt >= 30 ? 36 + (keyAt - 30) / 2 : keyAt + 6; else if (dy < 0) keyAt = keyAt >= 36 ? 30 + (keyAt - 36) * 2 : std::max(keyAt - 6, keyAt % 6);
    else if (k == Key::Ok) { if (keyAt < 36) query += keyLetter(keyAt, rtl()); else if (keyAt == 36) { if (!query.empty() && query.back() != ' ') query += ' '; } else if (keyAt == 37) { keySearch(Key::Categories); return; } else query.clear(); find(); }
}
void App::drawSearch(Canvas& c) {
    drawRail(c); clock(c, 1862); Rect b{ LEFT, 60, 500, 76 }; c.box(b, 24, rgb(0xFFFFFF, .08f)); c.border(b, 24, 2, rgb(0xFFFFFF, .16f)); if (query.empty()) c.text(b.x + 26, b.y + 48, t("typehere"), 25, Fonts::Regular, SOFT, 450); else { float w = c.measure(query, 34, Fonts::SemiBold), o = std::max(0.f, w - 430); c.clip({ b.x + 20, b.y, 460, b.h }); c.text(b.x + 26 - o, b.y + 50, query, 34, Fonts::SemiBold, WHITE); c.box({ b.x + 32 + w - o, b.y + 18, 3, 40 }, 1, ACCENT); c.unclip(); }
    for (int i = 0; i < 39; i++) {
        Rect r = i < 36 ? Rect{ LEFT + (i % 6) * 84.f, 170 + (i / 6) * 84.f, 76, 76 } : Rect{ LEFT + (i - 36) * 168.f, 674, 160, 76 }; bool f = !onFound && !onRail && i == keyAt; hit(r, HKey, i); if (f) c.shadow(r, 18, 18, rgb(0xE8772E, .5f)); c.box(r, 18, f ? ACCENT : rgb(0xFFFFFF, .07f));
        std::string s = i < 36 ? std::string(1, keyLetter(i, rtl())) : i == 36 ? t("space") : i == 37 ? "" : t("clear"); int z = i < 36 ? 32 : 23; Color k = f ? DARK : WHITE; float x = r.x + r.w / 2; if (i == 37) { c.line(x - 18, r.y + 38, x + 18, r.y + 38, 4, k); c.line(x - 18, r.y + 38, x - 6, r.y + 26, 4, k); c.line(x - 18, r.y + 38, x - 6, r.y + 50, 4, k); } else c.text(x - c.measure(s, z, Fonts::SemiBold) / 2, r.y + (i < 36 ? 49 : 46), s, z, Fonts::SemiBold, k);
    }
    if (found.empty()) { if (fold(query).size() > 1) c.text(780, 200, t("nothing"), 30, Fonts::Regular, SOFT, 1000); return; }
    c.clip({ 750, 0, 1170, 1080 }); drawRowList(c, found, foundRow, 780, 130, FOUND, onFound && !onRail); c.unclip();
}
// ---- guide
const Program* App::guideProgram() const { if (groups.empty() || guideAt >= (int)inGroup[group].size() || !svc.guide) return nullptr; auto* l = svc.guide(inGroup[group][guideAt], true); return l ? programAt(*l, guideTime) : nullptr; }
bool App::playing(const std::string& url, Program& now, Program& next) const {
    if (!svc.guide || groups.empty()) return false; int i = chan < (int)inGroup[group].size() ? inGroup[group][chan] : -1; if (i < 0 || lib.live[i].url != url) return false; auto* l = svc.guide(i, false); if (!l) return false; long long t = unixNow(); bool ok = false;
    for (auto& p : *l) if (p.start <= t && t < p.end) { now = p; ok = true; } else if (p.start > t && next.title.empty()) next = p; return ok;
}
void App::keyGuide(Key k) {
    if (keyPicking(k)) return;
    int dx = k == Key::Right ? 1 : k == Key::Left ? -1 : 0, dy = k == Key::Down ? 1 : k == Key::Up ? -1 : 0; if (k == Key::Back) { scr = beforeGuide; return; } if (groups.empty() || inGroup[group].empty()) return; int n = (int)inGroup[group].size(); auto* p = guideProgram();
    if (k == Key::Categories || (dy < 0 && !guideAt)) { picking = true; pick = group; }
    else if (dy) guideAt = std::clamp(guideAt + dy, 0, n - 1);
    else if (dx) guideTime = p ? (dx > 0 ? p->end : p->start - 60) : guideTime + dx * 1800;
    else if (k == Key::PageUp || k == Key::PageDown) guideTime += (k == Key::PageDown ? 1 : -1) * 86400;
    else if (k == Key::Favorite) { Tile x; x.channel = inGroup[group][guideAt]; std::string u = lib.live[x.channel].url; toggleFavorite(x); for (int i = 0; !groups.empty() && i < (int)inGroup[group].size(); i++) if (lib.live[inGroup[group][i]].url == u) guideAt = i; }
    else if (k == Key::Ok && svc.play) {
        auto& ch = lib.live[inGroup[group][guideAt]]; long long t = unixNow(); chan = guideAt;
        if (!p || (p->start <= t && t < p->end)) svc.play(livePlay());
        else if (p->end <= t && (p->archive || (ch.archiveDays && t - p->start < ch.archiveDays * 86400LL))) { Play a = livePlay(); a.live = false; a.archive = ch.url; a.program = *p; a.title = p->title; a.sub = ch.name + " · " + hhmm(p->start) + " – " + hhmm(p->end); svc.play(a); }
    }
    long long t = unixNow(); guideTime = std::clamp(guideTime, t - 8 * 86400, t + 8 * 86400); if (guideTime < guideFrom + 60 || guideTime >= guideFrom + SPAN - 900) guideFrom = (guideTime - (dx > 0 ? 3600 : 1800)) / 1800 * 1800;
}
void App::drawGuide(Canvas& c) {
    drawRail(c); clock(c, 1880); if (groups.empty() || inGroup[group].empty()) { c.text(LEFT, 200, t("empty"), 34, Fonts::Regular, SOFT); return; }
    auto& list = inGroup[group]; int n = (int)list.size(); guideAt = std::min(guideAt, n - 1); guideFirst = std::clamp(guideFirst, std::max(0, guideAt - GUIDE + 1), guideAt); long long now = unixNow(); auto* p = guideProgram(); auto& ch = lib.live[list[guideAt]];
    drawCats(c);
    if (p) { std::string when = hhmm(p->start) + " – " + hhmm(p->end); c.text(LEFT, 128, p->title, 46, Fonts::ExtraBold, WHITE, 1500); bool past = p->end <= now && (p->archive || (ch.archiveDays && now - p->start < ch.archiveDays * 86400LL)); c.text(LEFT, 170, when + "   ·   " + ch.name + (past ? "   ·   " + t("back") : p->start <= now && now < p->end ? "   ·   " + t("nowon") : ""), 24, Fonts::SemiBold, past ? ACCENT : SOFT, 1500); c.paragraph(LEFT, 208, 1500, p->text, 23, Fonts::Regular, rgb(0xD9CFC6), 32, 2); }
    else { c.text(LEFT, 128, ch.name, 46, Fonts::ExtraBold, WHITE, 1500); c.text(LEFT, 170, t("noguide"), 24, Fonts::Regular, SOFT); }
    auto X = [&](long long t) { return TIME_X + (float)(t - guideFrom) / SPAN * TIME_W; }; std::time_t d = (std::time_t)guideFrom; std::tm l{}; localtime_r(&d, &l); char day[16]; std::snprintf(day, sizeof day, "%02d-%02d", l.tm_mday, l.tm_mon + 1); c.text(LEFT, 288, day, 24, Fonts::SemiBold, WHITE);
    for (long long t = guideFrom; t < guideFrom + SPAN; t += 1800) { c.text(X(t) + 6, 288, hhmm(t), 22, Fonts::SemiBold, SOFT); c.box({ X(t), 300, 1, 768 }, 0, rgb(0xFFFFFF, .07f)); }
    for (int i = guideFirst; i < std::min(n, guideFirst + GUIDE); i++) {
        auto& h = lib.live[list[i]]; float y = 306 + (i - guideFirst) * 95.f; bool on = i == guideAt; hit({ LEFT, y, TIME_X - LEFT - 10, 88 }, HGuideRow, i); c.box({ LEFT, y, TIME_X - LEFT - 10, 88 }, 14, rgb(0xFFFFFF, on ? .14f : .05f));
        auto im = svc.image && !h.logo.empty() ? svc.image(h.logo) : nullptr; if (im) c.image(*im, { LEFT + 10, y + 14, 92, 60 }, 6, false); c.paragraph(LEFT + (im ? 114 : 18), y + 38, im ? 220 : 320, h.name, 22, Fonts::SemiBold, WHITE, 28, 2);
        auto* g = svc.guide ? svc.guide(list[i], true) : nullptr; c.clip({ TIME_X, y - 4, TIME_W, 96 });
        if (!g || g->empty()) c.text(TIME_X + 16, y + 52, t(g ? "noguide" : "loading"), 21, Fonts::Regular, SOFT);
        else for (int q = 0; q < (int)g->size(); q++) {
            auto& e = (*g)[q]; if (e.end <= guideFrom || e.start >= guideFrom + SPAN) continue; float a = std::max(TIME_X, X(e.start)), b = std::min(TIME_X + TIME_W, X(e.end)); Rect r{ a + 2, y, b - a - 4, 88 }; if (r.w < 3) continue; bool f = on && &e == p && !onRail, live = e.start <= now && now < e.end; hit(r, HProgram, i, q);
            c.box(r, 12, f ? ACCENT : live ? rgb(0xFF9A4D, .22f) : rgb(0xFFFFFF, e.end <= now ? .04f : .08f)); if (r.w > 50) { c.text(r.x + 14, r.y + 37, e.title, 22, Fonts::SemiBold, f ? DARK : e.end <= now ? SOFT : WHITE, r.w - 24); if (r.w > 90) c.text(r.x + 14, r.y + 67, hhmm(e.start), 18, Fonts::Regular, f ? DARK : SOFT, r.w - 24); }
        }
        c.unclip();
    }
    if (now > guideFrom && now < guideFrom + SPAN) c.box({ X(now) - 1, 300, 3, 768 }, 1, ACCENT);
    if (picking) drawPicker(c);
}
// ---- what somebody plays in
void App::showPerson(const std::string& name, const std::vector<int>& movies, const std::vector<int>& series) { if (scr != Details || name != personName) return; roles.clear(); rolesRow = 0; for (bool m : { true, false }) { Row r; r.title = t(m ? "movies" : "series"); for (int i : m ? movies : series) { Tile x; (m ? x.movie : x.series) = i; r.tiles.push_back(x); } if (!r.tiles.empty()) roles.push_back(r); } scr = People; }
void App::keyPeople(Key k) {
    int dx = k == Key::Right ? 1 : k == Key::Left ? -1 : 0, dy = k == Key::Down ? 1 : k == Key::Up ? -1 : 0; if (k == Key::Back) { Tile x = personOf; int c = castAt; openDetails(x, personBack); castAt = c; onCast = true; return; } if (roles.empty()) return; Row& r = roles[rolesRow];
    if (dy) rolesRow = std::clamp(rolesRow + dy, 0, (int)roles.size() - 1); else if (dx) moveRow(r, dx, 7); else if (k == Key::PageDown || k == Key::PageUp) moveRow(r, k == Key::PageDown ? 6 : -6, 7); else if (k == Key::Favorite) toggleFavorite(r.tiles[r.focus]); else if (k == Key::Ok) openDetails(r.tiles[r.focus], People);
}
void App::drawPeople(Canvas& c) { drawRail(c); clock(c, 1862); c.text(LEFT, 214, personName, 76, Fonts::ExtraBold, WHITE, 1400); if (roles.empty()) { c.text(LEFT, 300, t("nothing"), 30, Fonts::Regular, SOFT); return; } const Tile& x = roles[rolesRow].tiles[roles[rolesRow].focus]; c.text(LEFT, 270, tileTitle(x), 28, Fonts::SemiBold, SOFT, 1100); drawRowList(c, roles, rolesRow, LEFT, 350, 7, !onRail); }
void App::drawReviews(Canvas& c) {
    hits.clear(); hit({ 0, 0, 1920, 1080 }, HBack); c.box({ 0, 0, 1920, 1080 }, 0, rgb(0, .7f)); Rect p{ 300, 120, 1320, 840 }; hit(p, HNothing); c.shadow(p, 40, 50, rgb(0, .8f)); c.box(p, 40, rgb(0x1F1A16)); c.border(p, 40, 2, rgb(0xFFFFFF, .16f)); c.text(p.x + 60, p.y + 86, t("reviews"), 42, Fonts::ExtraBold, WHITE);
    if (reviews.empty()) { c.text(p.x + 60, p.y + 180, t(reviewsBusy ? "loading" : "noreviews"), 28, Fonts::Regular, SOFT); return; }
    std::string n = std::to_string(reviewAt + 1) + " / " + std::to_string(reviews.size()); c.text(p.x + p.w - 60 - c.measure(n, 26, Fonts::SemiBold), p.y + 84, n, 26, Fonts::SemiBold, SOFT); auto& r = reviews[reviewAt]; float x = p.x + 60 + c.text(p.x + 60, p.y + 150, r.who, 28, Fonts::SemiBold, ACCENT, 700) + 24; if (r.rating) c.text(x, p.y + 150, std::to_string(r.rating) + " / 10", 26, Fonts::SemiBold, WHITE); c.paragraph(p.x + 60, p.y + 210, p.w - 120, r.text, 27, Fonts::Regular, rgb(0xE2D9D0), 40, 15);
}
// ---- PIN
void App::keyPin(Key k) {
    int dx = k == Key::Right ? 1 : k == Key::Left ? -1 : 0, dy = k == Key::Down ? 1 : k == Key::Up ? -1 : 0; if (k == Key::Back) { pinOpen = false; return; }                // 1 2 3 / 4 5 6 / 7 8 9 / back 0
    if (dx) { int n = pinAt + dx; if (n >= 0 && n < 11 && n / 3 == pinAt / 3) pinAt = n; } else if (dy) { int n = pinAt + dy * 3; if (n >= 0 && n < 11) pinAt = n; else if (n == 11) pinAt = 10; }
    else if (k == Key::Ok) { if (pinAt == 9) { if (!pin.empty()) pin.pop_back(); } else pin += pinAt == 10 ? '0' : (char)('0' + pinDigit(pinAt, rtl())); if (pin.size() == 4) { pinOpen = false; std::string p = pin, i = pinId; pin.clear(); if (onPin) onPin(i, p); } }
}
void App::drawPin(Canvas& c) {
    hits.clear(); hit({ 0, 0, 1920, 1080 }, HBack); c.box({ 0, 0, 1920, 1080 }, 0, rgb(0, .7f)); Rect p{ 690, 170, 540, 740 }; hit(p, HNothing); c.shadow(p, 40, 50, rgb(0, .8f)); c.box(p, 40, rgb(0x1F1A16)); c.border(p, 40, 2, rgb(0xFFFFFF, .16f)); c.paragraph(p.x + 40, p.y + 70, p.w - 80, pinTitle, 32, Fonts::ExtraBold, WHITE, 40, 2, true);
    for (int i = 0; i < 4; i++) { Rect d{ 960 - 124 + i * 68.f, p.y + 140, 44, 44 }; if (i < (int)pin.size()) c.box(d, 22, ACCENT); c.border(d, 22, 3, i < (int)pin.size() ? ACCENT : SOFT); }
    for (int i = 0; i < 11; i++) { Rect r{ 960 - 192 + (i % 3) * 132.f, p.y + 230 + (i / 3) * 120.f, 120, 104 }; bool f = i == pinAt; hit(r, HPin, i); c.box(r, 24, f ? ACCENT : rgb(0xFFFFFF, .08f)); Color k = f ? DARK : WHITE; float x = r.x + 60, y = r.y + 52; if (i == 9) { c.line(x - 18, y, x + 18, y, 4, k); c.line(x - 18, y, x - 6, y - 12, 4, k); c.line(x - 18, y, x - 6, y + 12, 4, k); } else { std::string s = i == 10 ? "0" : std::to_string(pinDigit(i, rtl())); c.text(x - c.measure(s, 40, Fonts::ExtraBold) / 2, r.y + 66, s, 40, Fonts::ExtraBold, k); } }
}
}
