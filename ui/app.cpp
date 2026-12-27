#include "ui/app.hpp"
#include "core/text.hpp"
#include "third_party/qrcodegen.hpp"
#include <algorithm>
#include <cmath>
#include <ctime>
#include <map>

namespace ui4 {
namespace {
const Color ACCENT = rgb(0xFF9A4D), DARK = rgb(0x1A0F08), WHITE = rgb(0xF6F1EC), SOFT = rgb(0xB9AEA4);
constexpr float RAIL = 152, LEFT = 200;
constexpr int COLS = 6, ROWS = 3, TILES = 7, PICK_COLS = 3, PICK_ROWS = 11, EPISODES = 5;
const std::map<std::string, std::map<std::string, std::string>> TEXTS = {
    { "en", { { "settings", "Settings" }, { "movies", "Movies" }, { "series", "Series" }, { "live", "Live TV" }, { "cats", "Categories" }, { "continue", "Continue watching" }, { "watch", "Watch" }, { "resume", "Continue" }, { "restart", "From the start" }, { "season", "Season" }, { "empty", "There is nothing here in your playlist" }, { "other", "Other" }, { "setup", "Set up your playlist: on your phone or PC, open" } } },
    { "nl", { { "settings", "Instellingen" }, { "movies", "Films" }, { "series", "Series" }, { "live", "Live TV" }, { "cats", "Categorieën" }, { "continue", "Verder kijken" }, { "watch", "Kijken" }, { "resume", "Verder" }, { "restart", "Vanaf het begin" }, { "season", "Seizoen" }, { "empty", "Hier staat niets in je lijst" }, { "other", "Overig" }, { "setup", "Je lijst instellen: open op je telefoon of pc" } } },
    { "de", { { "settings", "Einstellungen" }, { "movies", "Filme" }, { "series", "Serien" }, { "live", "Live-TV" }, { "cats", "Kategorien" }, { "continue", "Weiterschauen" }, { "watch", "Ansehen" }, { "resume", "Weiter" }, { "restart", "Von Anfang an" }, { "season", "Staffel" }, { "empty", "Hier ist nichts in deiner Liste" }, { "other", "Sonstige" }, { "setup", "Liste einrichten: am Handy oder PC öffnen" } } },
    { "fr", { { "settings", "Réglages" }, { "movies", "Films" }, { "series", "Séries" }, { "live", "TV en direct" }, { "cats", "Catégories" }, { "continue", "Continuer" }, { "watch", "Regarder" }, { "resume", "Reprendre" }, { "restart", "Depuis le début" }, { "season", "Saison" }, { "empty", "Rien ici dans ta liste" }, { "other", "Autres" }, { "setup", "Pour régler ta liste, ouvre sur ton téléphone ou PC" } } },
    { "es", { { "settings", "Ajustes" }, { "movies", "Películas" }, { "series", "Series" }, { "live", "TV en directo" }, { "cats", "Categorías" }, { "continue", "Seguir viendo" }, { "watch", "Ver" }, { "resume", "Continuar" }, { "restart", "Desde el principio" }, { "season", "Temporada" }, { "empty", "No hay nada aquí en tu lista" }, { "other", "Otros" }, { "setup", "Para configurar tu lista, abre en tu móvil o PC" } } } };
void icon(Canvas& c, int which, float x, float y, float s, Color k) {      // 0 movies, 1 series, 2 live; drawn on a 96 grid
    auto L = [&](float a, float b, float d, float e, Color q) { c.line(x + a * s, y + b * s, x + d * s, y + e * s, 6 * s, q); };
    auto B = [&](float a, float b, float w, float h, Color q) { c.border({ x + (a - 3) * s, y + (b - 3) * s, (w + 6) * s, (h + 6) * s }, 10 * s, 6 * s, q); };
    if (which == 0) { B(12, 38, 72, 46, k); L(12, 38, 78, 20, k); L(78, 20, 82, 34, k); L(30, 34, 38, 20, k); L(52, 28, 60, 14, k); c.triangle(x + 41 * s, y + 50 * s, x + 41 * s, y + 74 * s, x + 61 * s, y + 62 * s, k); }
    else if (which == 1) { Color q = k; q.a *= .55f; L(22, 14, 22, 24, q); L(24, 12, 82, 12, q); L(84, 14, 84, 52, q); B(12, 30, 62, 46, k); c.triangle(x + 35 * s, y + 42 * s, x + 35 * s, y + 64 * s, x + 53 * s, y + 53 * s, k); L(24, 88, 62, 88, k); }
    else { B(10, 28, 76, 48, k); L(34, 88, 62, 88, k); L(38, 10, 48, 24, k); L(58, 10, 48, 24, k); c.box({ x + 68 * s, y + 36 * s, 8 * s, 8 * s }, 4 * s, k); }
}
}
static void gear(Canvas& c, float x, float y, Color k) { for (int i = 0; i < 8; i++) { float a = (float)i * .7853982f; c.line(x + std::cos(a) * 11, y + std::sin(a) * 11, x + std::cos(a) * 15, y + std::sin(a) * 15, 5, k); } c.border({ x - 12, y - 12, 24, 24 }, 12, 5, k); }
std::string App::t(const char* k) const { auto l = TEXTS.find(lang); return (l == TEXTS.end() ? TEXTS.at("en") : l->second).at(k); }
void App::setLanguage(const std::string& c) { lang = c; }
void App::setLibrary(Library l) {
    lib = std::move(l);
    groups = lib.liveGroups();
    inGroup.assign(groups.size(), {});
    std::map<std::string, int> at;
    for (int i = 0; i < (int)groups.size(); i++) at[groups[i]] = i;
    for (int i = 0; i < (int)lib.live.size(); i++) inGroup[at[lib.live[i].group]].push_back(i);
    pickGroup(0);
}
void App::setFilms(std::vector<Movie> m, std::vector<Series> s) { lib.movies = std::move(m); lib.series = std::move(s); refresh(); }
void App::pickGroup(int g) { group = g; chan = chanRow = 0; }
void App::open(Screen s) { scr = s; if (s == Movies || s == Shows) { buildRows(s == Shows); row = 0; } if (s == Live) { onGroups = false; picking = false; } }
void App::refresh() {
    Screen now = scr == Options ? beforeOptions : scr; if (now != Movies && now != Shows) return;
    auto old = std::move(rows); std::string at = old.empty() ? "" : old[row].title; buildRows(now == Shows); row = std::min(row, std::max(0, (int)rows.size() - 1));      // the same place in the same row
    for (size_t i = 0, k = 0; i < rows.size(); i++) { for (size_t j = k; j < old.size(); j++) if (old[j].title == rows[i].title) { rows[i].focus = std::min(old[j].focus, (int)rows[i].tiles.size() - 1); rows[i].first = std::min(old[j].first, rows[i].focus); k = j + 1; break; } if (rows[i].title == at) row = (int)i; }
}

void App::buildRows(bool shows) {
    rows.clear();
    Row cw; cw.title = t("continue");
    std::vector<std::pair<long long, Tile>> going;
    if (shows) { for (int i = 0; i < (int)lib.series.size(); i++) { int n = history.nextEpisode(lib.series[i]); if (n >= 0) { Tile x; x.series = i; double p = history.progress(lib.series[i].episodes[n].id); x.progress = p < 1 ? (float)p : 0; going.push_back({ history.lastWatched(lib.series[i]), x }); } } }
    else for (int i = 0; i < (int)lib.movies.size(); i++) if (history.resumeAt(lib.movies[i].id) > 0) { Tile x; x.movie = i; x.progress = (float)history.progress(lib.movies[i].id); going.push_back({ i, x }); }
    std::stable_sort(going.begin(), going.end(), [](auto& a, auto& b) { return a.first > b.first; });
    for (auto& g : going) cw.tiles.push_back(g.second);
    if (!cw.tiles.empty()) rows.push_back(cw);
    std::map<std::string, size_t> at;
    auto add = [&](const std::string& g, Tile x) { auto e = at.emplace(g, rows.size()); if (e.second) { rows.emplace_back(); rows.back().title = g.empty() ? t("other") : g; } rows[e.first->second].tiles.push_back(x); };
    if (shows) for (int i = 0; i < (int)lib.series.size(); i++) { Tile x; x.series = i; add(lib.series[i].group, x); }
    else for (int i = 0; i < (int)lib.movies.size(); i++) { Tile x; x.movie = i; add(lib.movies[i].group, x); }
}
const std::string& App::tileTitle(const Tile& x) const { static const std::string none; return x.movie >= 0 ? lib.movies[x.movie].title : x.series >= 0 ? lib.series[x.series].title : none; }
std::string App::focusedTitle() const {
    if (scr == Live && !groups.empty() && chan < (int)inGroup[group].size()) return picking ? groups[pick] : lib.live[inGroup[group][chan]].name;
    if (scr == Details) return tileTitle(cur);
    if ((scr == Movies || scr == Shows) && !rows.empty()) return tileTitle(rows[row].tiles[rows[row].focus]);
    return "";
}
void App::openDetails(Tile x, Screen from) {
    cur = x; back = from; scr = Details; button = 0; onEpisodes = false; episode = epFirst = 0;
    if (x.series >= 0) {
        Series& s = lib.series[x.series];
        if (!s.loaded && svc.episodes) svc.episodes(s);
        episode = std::max(0, history.nextEpisode(s));
    }
}
Play App::livePlay() const { auto& c = lib.live[inGroup[group][chan]]; return { c.url, c.name, c.url, 0, true, groups[group].empty() ? t("other") : groups[group], c.logo, "", "" }; }
Play App::episodePlay(bool start) const { auto& s = lib.series[cur.series]; auto& e = s.episodes[episode]; return { e.id, s.title, e.url, start ? 0 : history.resumeAt(e.id), false, "S" + std::to_string(e.season) + " E" + std::to_string(e.number) + (e.title.empty() || e.title.find(s.title) != std::string::npos ? "" : " · " + e.title), "", s.title, s.id, s.year, e.season, e.number }; }
void App::playCurrent(bool start) {
    if (!svc.play) return;
    if (cur.movie >= 0) { auto& m = lib.movies[cur.movie]; svc.play({ m.id, m.title, m.url, start ? 0 : history.resumeAt(m.id), false, m.year ? std::to_string(m.year) : "", "", m.title, "", m.year }); }
    else if (cur.series >= 0 && episode < (int)lib.series[cur.series].episodes.size()) svc.play(episodePlay(start));
}
bool App::zap(int step, Play& out) {
    if (scr != Live || groups.empty() || inGroup[group].empty()) return false;
    int n = (int)inGroup[group].size(); chan = ((chan + step) % n + n) % n; chanRow = std::clamp(chanRow, chan / COLS - ROWS + 1, chan / COLS); out = livePlay(); return true;
}
bool App::nextEpisode(Play& out) {
    if (scr != Details || cur.series < 0 || episode + 1 >= (int)lib.series[cur.series].episodes.size()) return false;
    episode++; out = episodePlay(false); return true;
}

void App::openOptions() { if (scr != Options) beforeOptions = scr; scr = Options; section = line = 0; onLines = false; }
void App::keyOptions(Key k) {
    int dx = k == Key::Right ? 1 : k == Key::Left ? -1 : 0, dy = k == Key::Down ? 1 : k == Key::Up ? -1 : 0;
    if (card.on) { if (k == Key::Back || k == Key::Ok) { card.on = false; if (onCardClosed) onCardClosed(); } return; }
    if (!choices.empty()) {
        choiceAt = std::clamp(choiceAt + (k == Key::PageDown ? 8 : k == Key::PageUp ? -8 : dy), 0, (int)choices.size() - 1);
        if (k == Key::Back) choices.clear(); else if (k == Key::Ok) { choices.clear(); if (onChoice) onChoice(choiceId, choiceAt); }
        return;
    }
    if (sections.empty()) { if (k == Key::Back) scr = beforeOptions; return; }
    auto& rows = sections[section].rows; line = std::clamp(line, 0, std::max(0, (int)rows.size() - 1));
    if (!onLines) {
        if (k == Key::Back) { scr = beforeOptions; refresh(); }
        else if (dy) { section = std::clamp(section + dy, 0, (int)sections.size() - 1); line = 0; }
        else if ((dx > 0 || k == Key::Ok) && !rows.empty()) onLines = true;
        return;
    }
    if (k == Key::Back) onLines = false;
    else if (dy) line = std::clamp(line + dy, 0, (int)rows.size() - 1);
    else if (dx < 0) onLines = false;
    else if (k == Key::Ok && onSetting) onSetting(rows[line].id, 0);
}
void App::key(Key k) {
    if (scr == Options) { keyOptions(k); return; }
    if (k == Key::Settings) { picking = false; openOptions(); return; }
    int dx = k == Key::Right ? 1 : k == Key::Left ? -1 : 0, dy = k == Key::Down ? 1 : k == Key::Up ? -1 : 0;
    switch (scr) {
        case Menu:
            if (menuAt == 3) { if (k == Key::Back) quit = true; else if (k == Key::Ok) openOptions(); else if (dy > 0 || dx) menuAt = dx < 0 ? 1 : 2; return; }
            if (dy < 0) menuAt = 3;
            else if (dx) menuAt = std::clamp(menuAt + dx, 0, 2);
            else if (k == Key::Back) quit = true;
            else if (k == Key::Ok && menuAt < 3 && (!lib.live.empty() || !lib.movies.empty() || !lib.series.empty())) open(menuAt == 0 ? Movies : menuAt == 1 ? Shows : Live);
            return;
        case Live: {
            if (k == Key::Back) { if (picking) picking = false; else scr = Menu; return; }
            if (groups.empty()) return;
            if (picking) {
                int n = pick + dx + dy * PICK_COLS, last = (int)groups.size() - 1;
                if (k == Key::Ok) { pickGroup(pick); picking = false; onGroups = false; }
                else if (n >= 0 && (!dx || n / PICK_COLS == pick / PICK_COLS)) pick = std::min(n, last);
                return;
            }
            if (k == Key::Categories) { picking = true; pick = group; return; }
            auto& list = inGroup[group]; int n = (int)list.size();
            if (onGroups) {
                if (dx) { int g = std::clamp(group + dx, 0, (int)groups.size() - 1); if (g != group) pickGroup(g); }
                else if (dy < 0 || k == Key::Ok) onGroups = false;
                else if (dy > 0) { picking = true; pick = group; }
                return;
            }
            if (k == Key::Ok) { if (svc.play) svc.play(livePlay()); }
            else if (dx) chan = std::clamp(chan + dx, 0, n - 1);
            else if (dy > 0 && chan / COLS == (n - 1) / COLS) onGroups = true;
            else if (dy) chan = std::clamp(chan + dy * COLS, chan % COLS, n - 1);
            else if (k == Key::PageDown) chan = std::min(chan + COLS * ROWS, n - 1);
            else if (k == Key::PageUp) chan = std::max(chan - COLS * ROWS, 0);
            chanRow = std::clamp(chanRow, chan / COLS - ROWS + 1, chan / COLS);
            return;
        }
        case Movies: case Shows: {
            if (k == Key::Back) { scr = Menu; return; }
            if (rows.empty()) return;
            row = std::clamp(row + dy, 0, (int)rows.size() - 1);
            Row& r = rows[row]; int n = (int)r.tiles.size();
            int step = k == Key::PageDown ? TILES - 1 : k == Key::PageUp ? 1 - TILES : dx;
            r.focus = std::clamp(r.focus + step, 0, n - 1);
            r.first = std::clamp(r.first, std::max(0, r.focus - TILES + 2), r.focus);
            if (k == Key::Ok) openDetails(r.tiles[r.focus], scr);
            return;
        }
        case Details: {
            if (k == Key::Back) { scr = back; refresh(); return; }
            int eps = cur.series >= 0 ? (int)lib.series[cur.series].episodes.size() : 0;
            if (onEpisodes) {
                if (dx) { episode = std::clamp(episode + dx, 0, eps - 1); }
                else if (dy < 0) onEpisodes = false;
                else if (k == Key::Ok) playCurrent(false);
                return;
            }
            if (dx) button = std::clamp(button + dx, 0, 1);
            else if (dy > 0 && eps) onEpisodes = true;
            else if (k == Key::Ok) playCurrent(button == 1);
            return;
        }
        case Options: return;
    }
}

void App::background(Canvas& c) { c.clear(rgb(0x0F0C0B)); c.glow(1560, 40, 900, rgb(0xE8772E, .42f)); c.glow(150, 1080, 620, rgb(0xE8772E, .10f)); }
void App::clock(Canvas& c, float right) {
    std::time_t n = (std::time_t)(svc.now ? svc.now() : 0); std::tm tm{}; gmtime_r(&n, &tm);
    char b[8]; std::snprintf(b, sizeof b, "%02d:%02d", tm.tm_hour, tm.tm_min);
    c.text(right - c.measure(b, 40, Fonts::SemiBold), 68, b, 40, Fonts::SemiBold, WHITE);
}
void App::drawRail(Canvas& c) {
    c.box({ 0, 0, RAIL, 1080 }, 0, rgb(0x0B0908, .75f)); c.box({ RAIL - 1, 0, 1, 1080 }, 0, rgb(0xFFFFFF, .08f));
    c.box({ 40, 40, 72, 72 }, 20, rgb(0x6B3A1C), rgb(0x1A1210)); c.triangle(67, 62, 67, 90, 90, 76, WHITE);
    int on = scr == Live ? 2 : (scr == Shows || (scr == Details && back == Shows)) ? 1 : 0;
    const char* names[3] = { "movies", "series", "live" };
    for (int i = 0; i < 3; i++) {
        float y = 150 + i * 108.f; bool a = i == on;
        if (a) { c.box({ 20, y, 112, 94 }, 18, rgb(0xFF9A4D, .30f)); c.border({ 20, y, 112, 94 }, 18, 2, rgb(0xFFB27A, .6f)); }
        icon(c, i, 57, y + 14, .4f, a ? WHITE : SOFT);
        std::string n = t(names[i]); int size = c.measure(n, 18, Fonts::SemiBold) > 104 ? 15 : 18;
        c.text(76 - std::min(104.f, c.measure(n, size, Fonts::SemiBold)) / 2, y + 78, n, size, Fonts::SemiBold, a ? WHITE : SOFT, 108);
    }
}
void App::drawMenu(Canvas& c) {
    c.box({ 120, 44, 84, 84 }, 24, rgb(0x7A4320), rgb(0x1A1210)); c.triangle(151, 69, 151, 103, 180, 86, WHITE);
    float x = 230 + c.text(230, 104, "Ultimate ", 48, Fonts::ExtraBold, WHITE); c.text(x, 104, "IPTV", 48, Fonts::ExtraBold, ACCENT);
    clock(c, 1800);
    { std::string n = t("settings"); float w = c.measure(n, 28, Fonts::SemiBold) + 112; Rect b{ 1660 - w, 30, w, 64 }; bool f = menuAt == 3; if (f) c.shadow(b, 32, 26, rgb(0xE8772E, .5f)); c.box(b, 32, f ? ACCENT : rgb(0xFFFFFF, .09f)); c.border(b, 32, 2, rgb(0xFFFFFF, f ? 0.f : .16f)); gear(c, b.x + 46, b.y + 32, f ? DARK : WHITE); c.text(b.x + 78, b.y + 42, n, 28, Fonts::SemiBold, f ? DARK : WHITE); }
    const char* names[3] = { "movies", "series", "live" };
    for (int i = 0; i < 3; i++) {
        bool f = i == menuAt; Rect r{ 120 + i * 580.f, 290, 520, 500 };
        if (f) { r = { r.x - 20, r.y - 20, r.w + 40, r.h + 40 }; c.shadow(r, 44, 46, rgb(0xE8772E, .55f)); c.box(r, 44, rgb(0x1A1310)); }
        c.box(r, 44, rgb(0xFFFFFF, f ? .22f : .13f), rgb(0xFFFFFF, f ? .10f : .04f));
        c.glowIn(r, 44, r.x + r.w - 110, r.y + 70, 250, rgb(0xFF9A4D, f ? .42f : .20f));
        c.border(r, 44, f ? 5.f : 2.f, f ? ACCENT : rgb(0xFFFFFF, .14f));
        Color k = WHITE; k.a = f ? 1 : .85f;
        icon(c, i, r.x + 46, r.y + 60, f ? 1.35f : 1.2f, k);
        c.text(r.x + 50, r.y + r.h - 60, t(names[i]), f ? 74 : 68, Fonts::ExtraBold, k, r.w - 80);
    }
    if (setupStatus.empty() && setupAt.empty()) return;
    c.text(120, 908, setupStatus, 28, Fonts::SemiBold, WHITE, 1680);
    if (!setupAt.empty()) { float w = c.text(120, 962, t("setup") + "  ", 30, Fonts::Regular, SOFT); c.text(120 + w, 962, setupAt, 34, Fonts::ExtraBold, ACCENT); }
}
void App::drawLive(Canvas& c) {
    drawRail(c); clock(c, 1880);
    if (groups.empty()) { c.text(LEFT, 200, t("empty"), 34, Fonts::Regular, SOFT); return; }
    std::string label = t("cats"); float bw = c.measure(label, 27, Fonts::SemiBold) + 86;
    Rect b{ 190, 16, bw, 54 }; c.box(b, 27, rgb(0xFFFFFF, .07f)); c.border(b, 27, 2, picking ? ACCENT : rgb(0xFFFFFF, .14f));
    c.text(b.x + 26, 53, label, 27, Fonts::SemiBold, WHITE); float ax = b.x + bw - 36;
    if (picking) c.triangle(ax - 8, 48, ax + 8, 48, ax, 38, WHITE); else c.triangle(ax - 8, 38, ax + 8, 38, ax, 48, WHITE);
    c.text(b.x + bw + 34, 54, groups[group].empty() ? t("other") : groups[group], 34, Fonts::ExtraBold, WHITE, 1000);
    auto& list = inGroup[group];
    for (int i = chanRow * COLS; i < std::min((int)list.size(), (chanRow + ROWS) * COLS); i++) {
        auto& ch = lib.live[list[i]]; bool f = i == chan && !onGroups && !picking;
        Rect r{ 190 + (i % COLS) * 284.f, 110 + (i / COLS - chanRow) * 284.f, 272, 272 };
        if (f) c.shadow(r, 22, 26, rgb(0xE8772E, .5f));
        c.box(r, 22, rgb(f ? 0x4A2C1A : 0x2A2523), rgb(f ? 0x2A1A12 : 0x171413)); c.border(r, 22, f ? 5.f : 1.f, f ? ACCENT : rgb(0xFFFFFF, .10f));
        c.text(r.x + 16, r.y + 32, std::to_string(list[i] + 1), 19, Fonts::SemiBold, SOFT);
        auto img = svc.image && !ch.logo.empty() ? svc.image(ch.logo) : nullptr;
        if (img) c.image(*img, { r.x + 50, r.y + 36, 172, 104 }, 8, false);
        c.paragraph(r.x + 14, r.y + (img ? 178 : 142), 244, ch.name, 29, Fonts::SemiBold, WHITE, 34, 2, true);
    }
    Rect bar{ 190, 990, 1692, 74 }; c.box(bar, 28, rgb(0xFFFFFF, .05f)); c.border(bar, 28, 1, rgb(0xFFFFFF, .10f));
    c.clip({ bar.x + 10, bar.y, bar.w - 20, bar.h });
    float total = 0, at = 0; for (int i = 0; i < (int)groups.size(); i++) { float w = c.measure(groups[i], 27, Fonts::Regular) + 72; if (i < group) at += w; total += w; if (total > at + 3000 && i > group) break; }
    float x = bar.x + 16 - std::max(0.f, at - 500);
    for (int i = 0; i < (int)groups.size() && x < bar.x + bar.w; i++) {
        float w = c.measure(groups[i], 27, Fonts::Regular) + 72;
        if (x + w > bar.x) { bool on = i == group; if (on) c.box({ x + 4, bar.y + 9, w - 8, 56 }, 28, onGroups ? ACCENT : rgb(0xFF9A4D, .32f)); c.text(x + 36, bar.y + 47, groups[i], 27, on ? Fonts::SemiBold : Fonts::Regular, on && onGroups ? DARK : WHITE); }
        x += w;
    }
    c.unclip();
    if (picking) drawPicker(c);
}
void App::drawPicker(Canvas& c) {
    int total = ((int)groups.size() + PICK_COLS - 1) / PICK_COLS, shown = std::min(total, PICK_ROWS), first = std::clamp(pick / PICK_COLS - PICK_ROWS / 2, 0, std::max(0, total - PICK_ROWS));
    Rect p{ 190, 84, 1692, 36 + shown * 66.f }; c.shadow(p, 22, 50, rgb(0, .8f)); c.box(p, 22, rgb(0x1F1A16)); c.border(p, 22, 2, rgb(0xFFFFFF, .14f));
    float w = (p.w - 48) / PICK_COLS;
    for (int i = first * PICK_COLS; i < std::min((int)groups.size(), (first + shown) * PICK_COLS); i++) {
        Rect r{ p.x + 24 + (i % PICK_COLS) * w + 6, p.y + 21 + (i / PICK_COLS - first) * 66.f, w - 12, 60 }; bool f = i == pick;
        c.box(r, 12, f ? ACCENT : rgb(0xFFFFFF, .06f)); if (i == group && !f) c.box({ r.x, r.y + 12, 5, 36 }, 2, ACCENT);
        std::string n = std::to_string(inGroup[i].size()); float nw = c.measure(n, 20, Fonts::Regular);
        c.text(r.x + 20, r.y + 39, groups[i].empty() ? t("other") : groups[i], 24, Fonts::SemiBold, f ? DARK : WHITE, r.w - 60 - nw); c.text(r.x + r.w - 20 - nw, r.y + 38, n, 20, Fonts::Regular, f ? DARK : SOFT);
    }
}
void App::poster(Canvas& c, const Tile& x, Rect r, bool f) {
    const std::string& url = x.movie >= 0 ? lib.movies[x.movie].poster : lib.series[x.series].poster;
    if (f) c.shadow(r, 20, 30, rgb(0xE8772E, .5f));
    c.box(r, 20, rgb(0x3A2A22), rgb(0x1A1412));
    if (auto img = svc.image && !url.empty() ? svc.image(url) : nullptr) c.image(*img, r, 20, true);
    else c.paragraph(r.x + 16, r.y + r.h / 2, r.w - 32, tileTitle(x), 26, Fonts::SemiBold, SOFT, 32, 4, true);
    bool done = x.movie >= 0 && history.seen(lib.movies[x.movie].id);
    if (done) { c.box({ r.x + r.w - 52, r.y + 12, 40, 40 }, 20, rgb(0x1A1210, .85f)); c.line(r.x + r.w - 42, r.y + 33, r.x + r.w - 35, r.y + 40, 4, ACCENT); c.line(r.x + r.w - 35, r.y + 40, r.x + r.w - 22, r.y + 25, 4, ACCENT); }
    if (x.progress > 0) { c.box({ r.x + 14, r.y + r.h - 22, r.w - 28, 8 }, 4, rgb(0, .6f)); c.box({ r.x + 14, r.y + r.h - 22, (r.w - 28) * x.progress, 8 }, 4, ACCENT); }
    if (f) c.border({ r.x - 5, r.y - 5, r.w + 10, r.h + 10 }, 24, 5, ACCENT);
}
void App::drawRows(Canvas& c) {
    drawRail(c); clock(c, 1862);
    if (rows.empty()) { c.text(LEFT, 200, t("empty"), 34, Fonts::Regular, SOFT); return; }
    const Tile& x = rows[row].tiles[rows[row].focus];
    c.text(LEFT, 132, rows[row].title, 22, Fonts::ExtraBold, ACCENT, 1200);
    c.text(LEFT, 214, tileTitle(x), 76, Fonts::ExtraBold, WHITE, 1400);
    int y = x.movie >= 0 ? lib.movies[x.movie].year : lib.series[x.series].year; if (y) c.text(LEFT, 270, std::to_string(y), 24, Fonts::Regular, SOFT);
    for (int i = row; i < (int)rows.size() && i < row + 2; i++) {
        const Row& r = rows[i]; float top = 350 + (i - row) * 470.f;
        c.text(LEFT, top + 10, r.title, 30, Fonts::ExtraBold, WHITE, 1500);
        for (int k = r.first; k < std::min((int)r.tiles.size(), r.first + TILES + 1); k++) {
            Rect p{ LEFT + (k - r.first) * 244.f, top + 34, 220, 330 }; bool f = i == row && k == r.focus;
            poster(c, r.tiles[k], p, f); c.text(p.x, p.y + 366, tileTitle(r.tiles[k]), 22, Fonts::SemiBold, WHITE, 220);
        }
    }
}
void App::drawDetails(Canvas& c) {
    drawRail(c); clock(c, 1862);
    bool show = cur.series >= 0; float x = show ? LEFT : 700;
    if (!show) { Tile p = cur; poster(c, p, { LEFT, 130, 440, 660 }, false); }
    const std::string& title = tileTitle(cur);
    int year = show ? lib.series[cur.series].year : lib.movies[cur.movie].year;
    c.paragraph(x, 210, 1100, title, 68, Fonts::ExtraBold, WHITE, 78, 2);
    float y = 210 + (c.measure(title, 68, Fonts::ExtraBold) > 1100 ? 78 : 0) + 50;
    std::string meta = year ? std::to_string(year) : ""; const std::string& g = show ? lib.series[cur.series].group : lib.movies[cur.movie].group;
    if (!g.empty()) meta += (meta.empty() ? "" : "  ·  ") + g;
    c.text(x, y, meta, 24, Fonts::Regular, SOFT, 1100); y += 50;
    std::string id; std::string what;
    if (show) { auto& e = lib.series[cur.series].episodes; if (episode < (int)e.size()) { id = e[episode].id; char b[32]; std::snprintf(b, sizeof b, ": S%02dE%02d", e[episode].season, e[episode].number); what = b; } } else id = lib.movies[cur.movie].id;
    std::string names[2] = { t(history.resumeAt(id) > 0 ? "resume" : "watch") + what, t("restart") }; float bx = x;
    for (int i = 0; i < 2; i++) {
        bool f = button == i && !onEpisodes; float w = c.measure(names[i], 26, Fonts::SemiBold) + (i ? 64 : 100); Rect r{ bx, y, w, 64 };
        if (f) c.shadow(r, 32, 26, rgb(0xE8772E, .45f)); c.box(r, 32, f ? ACCENT : rgb(0xFFFFFF, .09f)); float tx = r.x + 32; if (!i) { c.triangle(tx, y + 20, tx, y + 44, tx + 20, y + 32, f ? DARK : WHITE); tx += 36; }
        c.text(tx, y + 41, names[i], 26, Fonts::SemiBold, f ? DARK : WHITE); bx += w + 18;
    }
    if (!show) return;
    auto& s = lib.series[cur.series]; if (s.episodes.empty()) { c.text(LEFT, 700, t("empty"), 28, Fonts::Regular, SOFT); return; }
    int first = std::clamp(epFirst, std::max(0, episode - EPISODES + 1), episode); epFirst = first;
    c.text(LEFT, 610, t("season") + " " + std::to_string(s.episodes[episode].season), 30, Fonts::ExtraBold, WHITE);
    auto img = svc.image && !s.poster.empty() ? svc.image(s.poster) : nullptr;
    for (int i = first; i < std::min((int)s.episodes.size(), first + EPISODES + 1); i++) {
        auto& e = s.episodes[i]; Rect r{ LEFT + (i - first) * 326.f, 650, 300, 169 }; bool f = onEpisodes && i == episode;
        if (f) c.shadow(r, 16, 26, rgb(0xE8772E, .5f)); c.box(r, 16, rgb(0x3A2A22), rgb(0x1A1412)); if (img) { c.image(*img, r, 16, true); c.box(r, 16, rgb(0, .35f)); }
        c.text(r.x + 18, r.y + 46, "E" + std::to_string(e.number), 32, Fonts::ExtraBold, WHITE);
        if (history.seen(e.id)) { c.box({ r.x + 252, r.y + 14, 34, 34 }, 17, ACCENT); c.line(r.x + 261, r.y + 32, r.x + 267, r.y + 38, 4, DARK); c.line(r.x + 267, r.y + 38, r.x + 278, r.y + 25, 4, DARK); }
        else if (double p = history.progress(e.id)) { c.box({ r.x + 14, r.y + 148, 272, 8 }, 4, rgb(0, .6f)); c.box({ r.x + 14, r.y + 148, 272 * (float)p, 8 }, 4, ACCENT); }
        if (f) c.border({ r.x - 5, r.y - 5, 310, 179 }, 20, 5, ACCENT);
        c.text(r.x, r.y + 206, e.title, 22, Fonts::SemiBold, WHITE, 300);
    }
}
void App::draw(Canvas& c) {
    background(c);
    drawScreen(c);
    if (note.empty()) return;
    float w = std::min(1500.f, c.measure(note, 28, Fonts::SemiBold) + 80); Rect r{ 960 - w / 2, 960, w, 72 };
    c.shadow(r, 36, 30, rgb(0, .7f)); c.box(r, 36, rgb(0x2A211B)); c.border(r, 36, 2, rgb(0xFFFFFF, .16f)); c.text(r.x + 40, r.y + 46, note, 28, Fonts::SemiBold, WHITE, w - 80);
}
void App::drawOptions(Canvas& c) {
    c.text(120, 122, t("settings"), 58, Fonts::ExtraBold, WHITE); clock(c, 1800);
    for (int i = 0; i < (int)sections.size(); i++) {
        bool on = i == section, f = on && !onLines; Rect r{ 100, 190 + i * 92.f, 480, 78 };
        if (f) c.shadow(r, 20, 24, rgb(0xE8772E, .45f)); if (on) c.box(r, 20, f ? ACCENT : rgb(0xFF9A4D, .28f));
        c.text(r.x + 32, r.y + 50, sections[i].title, 32, Fonts::SemiBold, f ? DARK : on ? WHITE : SOFT, 420);
    }
    if (section >= (int)sections.size()) return;
    auto& s = sections[section]; Rect p{ 640, 190, 1180, 780 }; c.box(p, 32, rgb(0xFFFFFF, .06f)); c.border(p, 32, 2, rgb(0xFFFFFF, .10f));
    float y = p.y + 34; if (!s.note.empty()) y += c.paragraph(p.x + 50, p.y + 64, p.w - 100, s.note, 26, Fonts::Regular, SOFT, 36, 5) + 26;
    for (int i = 0; i < (int)s.rows.size(); i++) {
        auto& x = s.rows[i]; Rect r{ p.x + 24, y + i * 84.f, p.w - 48, 76 }; bool f = onLines && i == line;
        if (f) c.box(r, 20, ACCENT); float vw = std::min(560.f, c.measure(x.value, 28, Fonts::Regular));
        c.text(r.x + 28, r.y + 49, x.label, 30, Fonts::SemiBold, f ? DARK : WHITE, r.w - 90 - vw); c.text(r.x + r.w - 28 - vw, r.y + 48, x.value, 28, Fonts::Regular, f ? DARK : SOFT, 560);
    }
    if (!choices.empty()) drawChoices(c);
    if (card.on) drawCard(c);
}
void App::drawChoices(Canvas& c) {
    constexpr int SHOWN = 11; int n = (int)choices.size(), first = std::clamp(choiceAt - SHOWN / 2, 0, std::max(0, n - SHOWN)), shown = std::min(n, SHOWN);
    c.box({ 0, 0, 1920, 1080 }, 0, rgb(0, .6f)); float h = 130 + shown * 70.f; Rect p{ 610, 540 - h / 2, 700, h }; c.box(p, 30, rgb(0x1F1A16)); c.border(p, 30, 2, rgb(0xFFFFFF, .16f)); c.text(p.x + 44, p.y + 68, choiceTitle, 34, Fonts::ExtraBold, WHITE, 610);
    for (int i = first; i < first + shown; i++) { Rect r{ p.x + 24, p.y + 104 + (i - first) * 70.f, p.w - 48, 64 }; bool f = i == choiceAt; if (f) c.box(r, 18, ACCENT); c.text(r.x + 26, r.y + 43, choices[i], 29, f ? Fonts::SemiBold : Fonts::Regular, f ? DARK : WHITE, r.w - 50); }
}
void App::drawCard(Canvas& c) {
    c.box({ 0, 0, 1920, 1080 }, 0, rgb(0, .65f)); Rect p{ 330, 210, 1260, 660 }; c.shadow(p, 40, 50, rgb(0, .8f)); c.box(p, 40, rgb(0x1F1A16)); c.border(p, 40, 2, rgb(0xFFFFFF, .16f));
    float w = card.qr.empty() ? 1120 : 700; c.text(p.x + 70, p.y + 110, card.title, 50, Fonts::ExtraBold, WHITE, w);
    float y = p.y + 180 + c.paragraph(p.x + 70, p.y + 180, w, card.text, 28, Fonts::Regular, SOFT, 40, 7);
    if (!card.code.empty()) { int size = 84; while (size > 30 && c.measure(card.code, size, Fonts::ExtraBold) > w) size -= 4; c.text(p.x + 70, y + 70, card.code, size, Fonts::ExtraBold, ACCENT, w); }
    if (!card.status.empty()) c.text(p.x + 70, p.y + 600, card.status, 28, Fonts::SemiBold, WHITE, w);
    if (card.qr.empty()) return;
    auto q = qrcodegen::QrCode::encodeText(card.qr.c_str(), qrcodegen::QrCode::Ecc::MEDIUM); int n = q.getSize(); float k = std::floor(330.f / (float)(n + 4)), side = k * (float)(n + 4); Rect b{ p.x + p.w - 60 - side, p.y + 150, side, side }; c.box(b, 18, rgb(0xFFFFFF));
    for (int j = 0; j < n; j++) for (int i = 0; i < n; i++) if (q.getModule(i, j)) c.box({ b.x + (float)(i + 2) * k, b.y + (float)(j + 2) * k, k, k }, 0, rgb(0));
}
void App::drawScreen(Canvas& c) { switch (scr) { case Menu: drawMenu(c); break; case Live: drawLive(c); break; case Movies: case Shows: drawRows(c); break; case Details: drawDetails(c); break; case Options: drawOptions(c); } }
}
