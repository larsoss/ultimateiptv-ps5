// The app on SDL2: PlayStation 5, and a normal PC for trying things out.
#include "core/http.hpp"
#include "core/json.hpp"
#include "core/text.hpp"
#include "media/player.hpp"
#include "platform/sdl/assets.hpp"
#include "ui/app.hpp"
#include "ui/osd.hpp"
#define SDL_MAIN_HANDLED
#include <SDL.h>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <deque>
#include <fstream>
#include <iterator>
#include <mutex>
#include <optional>
#include <set>
#include <algorithm>
#include <cstring>
#include <sys/stat.h>
using namespace ui4;
#ifdef __PROSPERO__
extern "C" { int sceSystemServiceLoadExec(const char*, const char**); void sceSystemServicePowerTick(void); }
#endif

static std::string folder() { const char* d = std::getenv("ULTIMATEIPTV_DATA"); return d ? d : "/data/ultimateiptv"; }
static FILE* logFile = nullptr;
static std::mutex logLock;
#define LOG(...) do { std::lock_guard logGuard(logLock); std::printf(__VA_ARGS__); std::puts(""); std::fflush(stdout); if (logFile) { std::fprintf(logFile, __VA_ARGS__); std::fputs("\n", logFile); std::fflush(logFile); } } while (0)
static std::string readFile(const std::string& p) { std::ifstream f(p, std::ios::binary); return { std::istreambuf_iterator<char>(f), {} }; }
static bool writeFile(const std::string& p, const std::string& d) {          // never leaves half a file behind
    { std::ofstream f(p + ".new", std::ios::binary); f << d; if (!f.flush()) return false; }
    return std::rename((p + ".new").c_str(), p.c_str()) == 0;
}

/** Logos and posters: fetched and decoded on two threads, kept in memory. */
class Pictures {
public:
    explicit Pictures(Uint32 wake) : event(wake) { for (auto& t : threads) t = std::thread([this] { work(); }); }
    ~Pictures() { { std::lock_guard l(m); stop = true; } cv.notify_all(); for (auto& t : threads) t.join(); }
    std::shared_ptr<Image> get(const std::string& url) {
        std::lock_guard l(m);
        auto i = have.find(url);
        if (i != have.end()) return i->second;
        if (asked.insert(url).second) { queue.push_front(url); if (queue.size() > 60) { asked.erase(queue.back()); queue.pop_back(); } cv.notify_one(); }     // newest first
        return nullptr;
    }
private:
    static void shrink(std::shared_ptr<Image>& im) {                          // a 2000 px poster is shown at 440: keep memory low
        int f = im ? std::min(im->w / 440, im->h / 330) : 0;
        if (f < 2) return;
        auto s = std::make_shared<Image>(); s->w = im->w / f; s->h = im->h / f; s->px.resize((size_t)s->w * s->h);
        for (int y = 0; y < s->h; y++) for (int x = 0; x < s->w; x++) {
            unsigned c[4] = {}; for (int j = 0; j < f; j++) for (int i = 0; i < f; i++) { uint32_t p = im->px[(size_t)(y * f + j) * im->w + x * f + i]; for (int k = 0; k < 4; k++) c[k] += p >> (k * 8) & 255; }
            uint32_t p = 0; for (int k = 0; k < 4; k++) p |= c[k] / (f * f) << (k * 8); s->px[(size_t)y * s->w + x] = p;
        }
        im = s;
    }
    void work() {
        while (true) {
            std::string url;
            { std::unique_lock l(m); cv.wait(l, [&] { return stop || !queue.empty(); }); if (stop) return; url = queue.front(); queue.pop_front(); }
            HttpAnswer a = httpGet(url, 12u << 20, 8);
            auto im = a.ok() ? Image::decode(a.body) : nullptr; shrink(im);
            { std::lock_guard l(m); if (have.size() > 500) { have.clear(); asked.clear(); } have[url] = im; asked.insert(url); }
            if (im) { SDL_Event e{}; e.type = event; SDL_PushEvent(&e); }
        }
    }
    Uint32 event; std::mutex m; std::condition_variable cv; bool stop = false;
    std::unordered_map<std::string, std::shared_ptr<Image>> have; std::set<std::string> asked; std::deque<std::string> queue; std::thread threads[2];
};

struct Account { std::string url, server, user, pass, lang; bool xtream() const { return !server.empty(); } bool empty() const { return url.empty() && server.empty(); } };
static Account readAccount() { Json j; Account a; if (Json::parse(readFile(folder() + "/settings.json"), j)) a = { j.str("url"), j.str("server"), j.str("user"), j.str("pass"), j.str("lang") }; return a; }
static bool saveAccount(const Account& a) { auto q = [](const std::string& s) { return Json::quote(s); }; return writeFile(folder() + "/settings.json", "{\"url\":" + q(a.url) + ",\"server\":" + q(a.server) + ",\"user\":" + q(a.user) + ",\"pass\":" + q(a.pass) + ",\"lang\":" + q(a.lang) + "}"); }

static std::string page(const std::string& message, bool nl) {
    auto T = [&](const char* n, const char* e) { return std::string(nl ? n : e); };
    return "<!doctype html><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'><title>Ultimate IPTV</title><style>body{font:17px system-ui;background:#0f0c0b;color:#f6f1ec;max-width:520px;margin:0 auto;padding:24px}"
        "h1{font-size:26px}b{color:#ff9a4d}label{display:block;margin:14px 0 6px;color:#b9aea4}input,select{width:100%;box-sizing:border-box;padding:14px;border-radius:12px;border:1px solid #4a3a30;background:#1a1412;color:#fff;font-size:16px}"
        "button{margin-top:22px;width:100%;padding:16px;border:0;border-radius:28px;background:#ff9a4d;color:#1a0f08;font-size:18px;font-weight:700}.m{padding:14px;border-radius:12px;background:#2a211b}hr{border:0;border-top:1px solid #3a2e27;margin:26px 0}</style>"
        "<h1>Ultimate <b>IPTV</b> · PS5</h1>" + (message.empty() ? "" : "<p class=m>" + message + "</p>") +
        "<form method=post action=/><label>" + T("Link van je M3U-lijst", "Link of your M3U playlist") + "</label><input name=url placeholder=http://… autocapitalize=off autocomplete=off>"
        "<hr><label>" + T("Of Xtream Codes: server", "Or Xtream Codes: server") + "</label><input name=server placeholder=http://… autocapitalize=off autocomplete=off><label>" + T("Gebruikersnaam", "User name") + "</label><input name=user autocapitalize=off autocomplete=off><label>" + T("Wachtwoord", "Password") + "</label><input name=pass type=password autocomplete=off>"
        "<hr><label>" + T("Taal op de tv", "Language on the TV") + "</label><select name=lang><option value=nl" + (nl ? " selected" : "") + ">Nederlands<option value=en" + (nl ? "" : " selected") + ">English<option value=de>Deutsch<option value=fr>Français<option value=es>Español</select><button>" + T("Bewaren", "Save") + "</button></form>";
}

/** Watching: what the buttons do, and what lies over the picture. */
class Watching {
public:
    Watching(App& a, Pictures& p, Fonts& f, bool blueFirst) : app(a), pictures(p), blueFirst(blueFirst), player(blueFirst, [](const std::string& s) { LOG("player: %s", s.c_str()); }), bar(0, 780, 1920, 300, f), busy(510, 400, 900, 260, f), menu(1260, 90, 640, 900, f), sub(0, 800, 1920, 260, f) {
        Json j; if (Json::parse(readFile(folder() + "/player.json"), j)) wish = { j.str("audio"), j.str("subtitle") };
    }
    bool on() const { return playing; }
    void start(const Play& p, const std::string& language) {
        lang = language; play = p; playing = true; picture = nullptr; changed = true; tracks = false; failed = false; jump = -1; saved = SDL_GetTicks(); barUntil = SDL_GetTicks() + 5000; begun = SDL_GetTicks();
        LOG("play %s%s", p.live ? "channel" : "title", p.from > 0 ? ", continued" : ""); player.open(p.url, p.from, p.live, wish, language);
    }
    void stop() { if (!playing) return; remember(); player.close(); playing = false; picture = nullptr; for (Layer* l : { &bar, &busy, &menu, &sub }) l->hide(); app.refresh(); }
    void key(Key k) {
        Uint32 now = SDL_GetTicks(); bool shown = (Sint32)(barUntil - now) > 0; changed = true;
        if (tracks) {
            if (k == Key::Back || k == Key::Categories || k == Key::Left) { tracks = false; return; }
            int d = k == Key::Down ? 1 : k == Key::Up ? -1 : 0, n = (int)list.lines.size();
            for (int i = list.at + d; d && i >= 0 && i < n; i += d) if (!list.lines[i].head) { list.at = i; break; }
            if (k == Key::Ok) pick();
            return;
        }
        if (k == Key::Back) { stop(); return; }
        if (failed) { if (k == Key::Ok) { Play p = play; p.from = p.live ? 0 : app.history.resumeAt(p.id); start(p, lang); return; } if (!play.live) return; }
        if (k == Key::Categories) { openTracks(); return; }
        if (play.live) {
            Play p; int step = k == Key::Up || k == Key::PageDown ? 1 : k == Key::Down || k == Key::PageUp ? -1 : 0;
            if (step && app.zap(step, p)) start(p, lang); else barUntil = shown && k == Key::Ok ? now : now + 5000;
            return;
        }
        barUntil = now + 5000;
        if (k == Key::Ok) { if (jump >= 0) { commit(); return; } bool p = player.state() != Player::Paused; player.pause(p); if (p) remember(); return; }
        int step = k == Key::Right ? 10 : k == Key::Left ? -10 : k == Key::PageDown ? 300 : k == Key::PageUp ? -300 : 0;
        if (step && player.duration() > 0) {
            if (jump < 0) { jump = player.position(); presses = 0; }
            if (++presses > 8 && std::abs(step) == 10) step *= presses > 25 ? 6 : 3;                             // held down: faster
            jump = std::clamp(jump + step, 0.0, player.duration() - 5); jumpAt = now + 450;
        }
    }
    /** Puts the picture together. False: nothing new to show. */
    bool draw(uint32_t* out, int pitch) {
        Uint32 now = SDL_GetTicks();
        if (jump >= 0 && (Sint32)(now - jumpAt) >= 0) commit();
        if (auto p = player.next()) { if (!picture) LOG("first picture after %u ms, %s", now - begun, player.about().c_str()); picture = p; changed = true; }
        auto st = player.state(); double pos = player.position(), dur = player.duration();
        if (st == Player::Failed && !failed) { failed = true; changed = true; }
        if (st == Player::Ended) { app.history.setPosition(play.id, dur > 0 ? dur : 1, dur > 0 ? dur : 1, clock()); save(); Play p; if (app.nextEpisode(p)) start(p, lang); else { player.close(); stop(); } return false; }
        if (now - saved > 15000 && st == Player::Playing) remember();
#ifdef __PROSPERO__
        if (now - tick > 20000) { tick = now; if (st == Player::Playing) sceSystemServicePowerTick(); }         // no screen saver while watching
#endif
        bool nl = lang == "nl", wait = !failed && (st == Player::Opening || st == Player::Buffering) && now - lastPlaying > 500; if (st == Player::Playing || st == Player::Paused) lastPlaying = now;
        Osd o; o.lang = lang; o.title = play.title; o.sub = play.sub; o.live = play.live; o.dur = dur; o.pos = jump >= 0 ? jump : pos; o.paused = st == Player::Paused; o.busy = wait; o.spin = (int)(now / 90 % 12);
        std::time_t t = std::time(nullptr); std::tm l{}; localtime_r(&t, &l); char c[8]; std::snprintf(c, sizeof c, "%02d:%02d", l.tm_hour, l.tm_min); o.clock = c;
        if (!play.logo.empty()) o.logo = pictures.get(play.logo);
        if (failed) { int h = player.httpStatus(); o.message = nl ? (play.live ? "Deze zender doet het nu niet" : "Afspelen lukt nu niet") : (play.live ? "This channel does not work right now" : "This does not play right now"); if (h) o.message += " (" + std::to_string(h) + ")"; }
        bool showBar = (Sint32)(barUntil - now) > 0 || o.paused || jump >= 0 || failed || !picture;
        if (showBar) changed |= bar.update(o.title + "|" + o.sub + "|" + o.clock + "|" + timeText(o.pos) + "|" + timeText(o.dur) + (o.paused ? "p" : "") + (o.logo ? "l" : ""), [&](Canvas& v) { drawBar(v, o); }); else changed |= bar.hide();
        if (wait || failed) changed |= busy.update(o.message + std::to_string(wait ? o.spin : -1), [&](Canvas& v) { drawBusy(v, o); }); else changed |= busy.hide();
        if (tracks) { std::string k = std::to_string(list.at); for (auto& x : list.lines) k += "|" + x.text + (x.on ? "*" : ""); changed |= menu.update(k, [&](Canvas& v) { drawTracks(v, list); }); } else changed |= menu.hide();
        std::string text = player.subtitleText(); if (text.empty()) changed |= sub.hide(); else changed |= sub.update(text, [&](Canvas& v) { drawSubtitle(v, text); });
        auto images = player.subtitleImages(); if (images != shownImages) { shownImages = images; changed = true; }
        if (!changed) return false;
        changed = false;
        for (int y = 0; y < 1080; y++) if (picture) std::memcpy(out + (size_t)y * pitch, picture->px.data() + (size_t)y * 1920, 1920 * 4); else std::fill_n(out + (size_t)y * pitch, 1920, 0xFF000000u);
        for (auto& i : images) overlay(out, pitch, blueFirst, i->px.data(), i->x, i->y, i->w, i->h);
        sub.move(showBar && !play.live ? 540 : showBar ? 560 : 800); sub.over(out, pitch, blueFirst); bar.over(out, pitch, blueFirst); busy.over(out, pitch, blueFirst); menu.over(out, pitch, blueFirst);
        return true;
    }
private:
    static long long clock() { return (long long)std::time(nullptr); }
    void commit() { player.seek(jump); if (player.state() == Player::Paused) player.pause(false); jump = -1; barUntil = SDL_GetTicks() + 3000; }
    void save() { writeFile(folder() + "/history.json", app.history.save()); }
    void remember() { saved = SDL_GetTicks(); auto st = player.state(); double d = player.duration(); if (play.live || d <= 0 || (st != Player::Playing && st != Player::Paused && st != Player::Buffering)) return; app.history.setPosition(play.id, player.position(), d, clock()); save(); }
    void openTracks() {
        bool nl = lang == "nl"; auto a = player.audioTracks(), s = player.subtitleTracks(); int as = player.audioTrack(), ss = player.subtitleTrack(); list = {}; ids.clear();
        auto add = [&](std::string t, bool head, bool on, int kind, int id) { list.lines.push_back({ std::move(t), head, on }); ids.push_back({ kind, id }); };
        auto name = [&](const Track& t, int n) { std::string l = languageName(t.lang); if (l.empty()) l = (nl ? "Spoor " : "Track ") + std::to_string(n); return t.name.empty() || t.name == l ? l : l + " · " + t.name; };
        add(nl ? "Geluid" : "Sound", true, false, 0, 0); int n = 1; for (auto& t : a) add(name(t, n++), false, t.index == as, 1, t.index);
        add(nl ? "Ondertiteling" : "Subtitles", true, false, 0, 0); add(nl ? "Uit" : "Off", false, ss < 0, 2, -1); n = 1; for (auto& t : s) add(name(t, n++), false, t.index == ss, 2, t.index);
        list.at = a.empty() ? 2 : 1; for (int i = 0; i < (int)list.lines.size(); i++) if (list.lines[i].on) { list.at = i; break; }
        tracks = true; barUntil = SDL_GetTicks();
    }
    void pick() {
        auto [kind, id] = ids[list.at]; auto langOf = [&](const std::vector<Track>& l) { for (auto& t : l) if (t.index == id) return t.lang; return std::string(); };
        if (kind == 1) { wish.audio = langOf(player.audioTracks()); player.chooseAudio(id); } else if (kind == 2) { wish.subtitle = id < 0 ? "off" : langOf(player.subtitleTracks()); player.chooseSubtitle(id); }
        for (int i = 0; i < (int)ids.size(); i++) if (ids[i].first == kind) list.lines[i].on = i == list.at;
        writeFile(folder() + "/player.json", "{\"audio\":" + Json::quote(wish.audio) + ",\"subtitle\":" + Json::quote(wish.subtitle) + "}");
    }
    App& app; Pictures& pictures; bool blueFirst; Player player; Layer bar, busy, menu, sub; Player::Wish wish; Play play; std::string lang;
    std::shared_ptr<Picture> picture; std::vector<std::shared_ptr<SubtitleImage>> shownImages; OsdMenu list; std::vector<std::pair<int, int>> ids;
    bool playing = false, changed = false, tracks = false, failed = false; double jump = -1; int presses = 0; Uint32 jumpAt = 0, barUntil = 0, saved = 0, begun = 0, tick = 0, lastPlaying = 0;
};

int main(int, char**) {
    mkdir(folder().c_str(), 0755);
    logFile = std::fopen((folder() + "/log.txt").c_str(), "w");
    LOG("Ultimate IPTV for PS5 " APP_VERSION);
    secureGet = mediaGet;
    SDL_SetMainReady();
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_JOYSTICK | SDL_INIT_EVENTS)) { LOG("SDL_Init: %s", SDL_GetError()); return 1; }
    SDL_Window* win = SDL_CreateWindow("Ultimate IPTV", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 1920, 1080, SDL_WINDOW_SHOWN);
    SDL_Surface* out = win ? SDL_GetWindowSurface(win) : nullptr;
    if (!out) { LOG("picture: %s", SDL_GetError()); return 1; }
    LOG("picture %dx%d, driver %s, %d controller(s)", out->w, out->h, SDL_GetCurrentVideoDriver(), SDL_NumJoysticks());
    SDL_ShowCursor(SDL_DISABLE);
    const Uint32 WAKE = SDL_RegisterEvents(1);
    auto wake = [&] { SDL_Event e{}; e.type = WAKE; SDL_PushEvent(&e); };
    Fonts fonts;
    for (auto& f : FONT_FILES) if (!fonts.add((Fonts::Weight)f.weight, std::string(f.begin, f.end))) { LOG("font %d missing", f.weight); return 1; }

    std::mutex m;                                                             // everything below up to "threads"
    Account account = readAccount(), viaApi; std::string status; std::unique_ptr<Library> fresh, films; int job = 0; bool loadingFilms = false; std::atomic<bool> giveUp{ false };
    if (account.lang.empty()) account.lang = "nl";
    std::thread loader;
    Pictures pictures(WAKE);
    std::string message; Uint32 messageUntil = 0;
    std::unique_ptr<Xtream> xtream; std::optional<Play> wanted;
    App app({ [&](const std::string& u) { return pictures.get(u); },
              [&](const Play& p) { wanted = p; },
              [&](Series& s) { std::string e; bool ok = xtream && xtream->loadEpisodes(s, e); if (!ok) { message = e; messageUntil = SDL_GetTicks() + 5000; } return ok; },
              [] { std::time_t n = std::time(nullptr); std::tm l{}; localtime_r(&n, &l); return (long long)n + l.tm_gmtoff; } });
    app.history.load(readFile(folder() + "/history.json"));
    const bool blueFirst = out->format->format != SDL_PIXELFORMAT_ABGR8888;
    auto watching = std::make_unique<Watching>(app, pictures, fonts, blueFirst);

    auto load = [&] {                                                         // on its own thread: the screens keep working
        giveUp = true; if (loader.joinable()) loader.join(); giveUp = false;
        Account a; int mine; { std::lock_guard l(m); a = account; mine = ++job; loadingFilms = false; films.reset(); status = a.empty() ? "" : a.lang == "nl" ? "Je lijst wordt geladen…" : "Loading your playlist…"; }
        if (a.empty()) return;
        loader = std::thread([&, a, mine] {
            auto lib = std::make_unique<Library>(); std::string error; Uint32 t = SDL_GetTicks();
            Account x = a; bool link = !a.xtream() && xtreamLink(a.url, x.server, x.user, x.pass), api = false;
            Xtream server(x.server, x.user, x.pass, [&](const std::string& u, bool& ok) {
                std::string what = u.substr(std::min(u.size(), u.rfind("&action=") + 8));                  // never the account
                for (int again = 0;; again++) {                                                              // some servers refuse now and then
                    Uint32 from = SDL_GetTicks(); auto r = httpGet(u, 256u << 20, 90, &giveUp); ok = r.ok();
                    LOG("%s: %d, %zu bytes in %u ms %s", what.c_str(), r.status, r.body.size(), SDL_GetTicks() - from, r.error.c_str());
                    if (ok || again == 2 || giveUp) return r.body;
                    for (int i = 0; i < 10 * (again + 1) && !giveUp; i++) SDL_Delay(200);
                } });
            if (x.xtream()) { api = server.loadLive(*lib, error); if (api && link && lib->live.empty()) api = false; }
            if (!api && link) { LOG("the API did not answer, reading the playlist: %s", error.c_str()); error.clear(); *lib = Library(); }
            if (!api && !a.xtream()) { auto r = httpGet(a.url, 256u << 20, 90, &giveUp); if (r.ok()) { *lib = parseM3u(r.body); if (lib->live.empty() && lib->movies.empty() && lib->series.empty()) error = "no channels in this list"; } else error = r.error; }
            LOG("list: %zu channels, %zu movies, %zu series in %u ms %s", lib->live.size(), lib->movies.size(), lib->series.size(), SDL_GetTicks() - t, error.c_str());
            { std::lock_guard l(m); if (mine != job) return; status = error.empty() ? "" : (a.lang == "nl" ? "Je lijst laden lukt niet: " : "Your playlist did not load: ") + error; if (error.empty()) { fresh = std::move(lib); viaApi = api ? x : Account(); loadingFilms = api; } }
            wake();
            if (!api) return;
            auto more = std::make_unique<Library>(); server.loadFilms(*more);
            LOG("list: %zu movies, %zu series after %u ms", more->movies.size(), more->series.size(), SDL_GetTicks() - t);
            { std::lock_guard l(m); if (mine != job) return; films = std::move(more); loadingFilms = false; }
            wake();
        });
    };
    bool reload = true;
    HttpServer server; const int port = 8686;
    bool serving = server.start(port, [&](const std::string& method, const std::string& path, const std::string& body) {
        std::lock_guard l(m); bool nl = account.lang == "nl"; HttpAnswer r; r.status = 200;
        if (method == "POST" && path == "/") {
            Account a{ formValue(body, "url"), formValue(body, "server"), formValue(body, "user"), formValue(body, "pass"), formValue(body, "lang") };
            if (a.empty()) { a.url = account.url; a.server = account.server; a.user = account.user; a.pass = account.pass; }                     // only the language
            if (!a.url.empty() && !formValue(body, "url").empty()) a.server.clear();
            bool ok = saveAccount(a); account = a; reload = true; wake(); nl = a.lang == "nl";
            r.body = page(ok ? (nl ? "Bewaard. Kijk op de tv." : "Saved. Look at the TV.") : (nl ? "Bewaren op de PS5 lukt niet." : "Could not save on the PS5."), nl);
        } else if (path == "/") r.body = page("", nl);
        else r.status = 404;
        return r; });
    std::string address = serving && !localAddress().empty() ? "http://" + localAddress() + ":" + std::to_string(port) : "";
    LOG("setup page: %s", address.empty() ? "not available" : address.c_str());

    Canvas canvas(1920, 1080, fonts);
    std::set<SDL_JoystickID> open; bool dirty = true, run = true, have = false, waiting = false; int minute = -1;
    Key held = Key::Ok; bool repeat = false; Uint32 next = 0; int axis[2] = { 0, 0 };
    auto send = [&](Key k) { if (watching->on()) { watching->key(k); if (!watching->on()) dirty = true; } else { app.key(k); dirty = true; } };
    auto press = [&](Key k, bool moves) { send(k); held = k; repeat = moves; next = SDL_GetTicks() + 420; };
    while (run && !app.wantsQuit()) {
        SDL_Event e;
        for (int got = SDL_WaitEventTimeout(&e, watching->on() ? 1 : repeat ? 15 : 100); got; got = SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT) run = false;
            else if (e.type == WAKE) dirty = true;
            else if (e.type == SDL_JOYDEVICEADDED) { if (SDL_Joystick* j = SDL_JoystickOpen(e.jdevice.which)) { open.insert(SDL_JoystickInstanceID(j)); LOG("controller: %d buttons", SDL_JoystickNumButtons(j)); } else LOG("controller: %s", SDL_GetError()); }
            else if (e.type == SDL_JOYBUTTONDOWN) switch (e.jbutton.button) {     // order of the PS5 driver
                case 0: press(Key::Ok, false); break; case 1: press(Key::Back, false); break; case 3: press(Key::Categories, false); break;
                case 9: press(Key::PageUp, true); break; case 10: press(Key::PageDown, true); break;
                case 11: press(Key::Up, true); break; case 12: press(Key::Down, true); break; case 13: press(Key::Left, true); break; case 14: press(Key::Right, true); break; }
            else if (e.type == SDL_JOYBUTTONUP || e.type == SDL_KEYUP) repeat = false;
            else if (e.type == SDL_JOYAXISMOTION && e.jaxis.axis < 2) {
                int was = axis[e.jaxis.axis], now = e.jaxis.value > 20000 ? 1 : e.jaxis.value < -20000 ? -1 : std::abs(e.jaxis.value) < 12000 ? 0 : was;
                axis[e.jaxis.axis] = now;
                if (now != was) { if (!now) repeat = false; else press(e.jaxis.axis ? (now > 0 ? Key::Down : Key::Up) : (now > 0 ? Key::Right : Key::Left), true); }
            } else if (e.type == SDL_KEYDOWN && !e.key.repeat) switch (e.key.keysym.sym) {          // TV remote over HDMI, keyboard
                case SDLK_UP: press(Key::Up, true); break; case SDLK_DOWN: press(Key::Down, true); break; case SDLK_LEFT: press(Key::Left, true); break; case SDLK_RIGHT: press(Key::Right, true); break;
                case SDLK_RETURN: press(Key::Ok, false); break; case SDLK_ESCAPE: press(Key::Back, false); break; case SDLK_MENU: case SDLK_TAB: press(Key::Categories, false); break;
                case SDLK_PAGEUP: press(Key::PageUp, true); break; case SDLK_PAGEDOWN: press(Key::PageDown, true); break; default: break; }
        }
#ifndef __PROSPERO__
        if (const char* f = std::getenv("ULTIMATEIPTV_KEYS")) {                                            // tests: u d l r o b c < >, s = picture to a file
            std::string k = readFile(f);
            if (!k.empty()) { std::remove(f); for (char x : k) { size_t i = std::string("udlrobc<>").find(x); if (i != std::string::npos) press((Key)i, false); if (x == 's') { std::ofstream o(folder() + "/screen.raw", std::ios::binary); for (int y = 0; y < 1080; y++) o.write((char*)out->pixels + y * out->pitch, 1920 * 4); LOG("screen"); } } }
        }
#endif
        Uint32 now = SDL_GetTicks();
        if (repeat && (Sint32)(now - next) >= 0) { send(held); next = now + (watching->on() ? 160 : 90); }
        if (wanted) { watching->start(*wanted, account.lang); wanted.reset(); }
        bool again; { std::lock_guard l(m); again = std::exchange(reload, false); }
        if (again) { load(); dirty = true; }
        {
            std::lock_guard l(m);
            if (fresh) { app.setLibrary(std::move(*fresh)); fresh.reset(); have = true; xtream = viaApi.xtream() ? std::make_unique<Xtream>(viaApi.server, viaApi.user, viaApi.pass, [](const std::string& u, bool& ok) { auto r = httpGet(u, 32u << 20, 10); ok = r.ok(); return r.body; }) : nullptr; }
            if (films && have) { app.setFilms(std::move(films->movies), std::move(films->series)); films.reset(); }
            waiting = loadingFilms;
            app.setLanguage(account.lang); app.setSetup(have && status.empty() ? "" : address, status);
        }
        if (watching->on()) {
            SDL_LockSurface(out); bool show = watching->draw((uint32_t*)out->pixels, out->pitch / 4); SDL_UnlockSurface(out);
            if (!watching->on()) dirty = true;
            else { if (show && SDL_UpdateWindowSurface(win)) { LOG("showing the picture: %s", SDL_GetError()); return 1; } if (!show) SDL_Delay(2); continue; }
        }
        if (messageUntil && (Sint32)(now - messageUntil) >= 0) { message.clear(); messageUntil = 0; dirty = true; }
        app.notice(message.empty() && waiting ? (account.lang == "nl" ? "Films en series worden geladen…" : "Loading movies and series…") : message);
        int mi = (int)(std::time(nullptr) / 60); if (mi != minute) { minute = mi; dirty = true; }
        if (!dirty) continue;
        dirty = false; app.draw(canvas);
        SDL_LockSurface(out);
        for (int y = 0; y < std::min(1080, out->h); y++) {
            auto* d = (uint32_t*)((uint8_t*)out->pixels + y * out->pitch); const uint32_t* s = canvas.pixels() + y * 1920;
            if (out->format->format == SDL_PIXELFORMAT_ABGR8888) for (int x = 0; x < 1920; x++) d[x] = (s[x] & 0xFF00FF00) | (s[x] >> 16 & 255) | (s[x] & 255) << 16;
            else for (int x = 0; x < 1920; x++) d[x] = s[x];
        }
        SDL_UnlockSurface(out);
        if (SDL_UpdateWindowSurface(win)) { LOG("showing the picture: %s", SDL_GetError()); return 1; }
    }
    LOG("closing"); watching->stop(); writeFile(folder() + "/history.json", app.history.save());
    server.stop(); { std::lock_guard l(m); job++; } giveUp = true; if (loader.joinable()) loader.join();
    watching.reset(); SDL_Quit();
    LOG("closed");
#ifdef __PROSPERO__
    sceSystemServiceLoadExec("exit", nullptr);                                  // back to the home screen
#endif
    return 0;
}
