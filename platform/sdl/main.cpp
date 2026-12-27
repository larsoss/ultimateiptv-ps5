// The app on SDL2: PlayStation 5, and a normal PC for trying things out.
#include "core/http.hpp"
#include "core/json.hpp"
#include "core/text.hpp"
#include "core/opensubs.hpp"
#include "core/srt.hpp"
#include "core/trakt.hpp"
#include "media/player.hpp"
#include "platform/sdl/config.hpp"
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

/** Work for the main thread, from another thread. */
class Later {
public:
    std::function<void()> wake;
    void post(std::function<void()> f) { { std::lock_guard l(m); jobs.push_back(std::move(f)); } if (wake) wake(); }
    bool run() { std::deque<std::function<void()>> now; { std::lock_guard l(m); now.swap(jobs); } for (auto& f : now) f(); return !now.empty(); }
private:
    std::mutex m; std::deque<std::function<void()>> jobs;
};
/** One thread that does its jobs one after another. */
class Worker {
public:
    std::atomic<bool> stop{ false };
    Worker() : t([this] { while (true) { std::function<void()> f; { std::unique_lock l(m); cv.wait(l, [&] { return stop || !jobs.empty(); }); if (stop) return; f = std::move(jobs.front()); jobs.pop_front(); } f(); } }) {}
    ~Worker() { { std::lock_guard l(m); stop = true; } cv.notify_all(); t.join(); }
    void post(std::function<void()> f) { { std::lock_guard l(m); jobs.push_back(std::move(f)); } cv.notify_all(); }
    void sleep(int ms) { for (int i = 0; i < ms / 50 && !stop; i++) SDL_Delay(50); }
    Fetch web() { return [this](Request q) {
#ifndef __PROSPERO__
        if (const char* f = std::getenv("ULTIMATEIPTV_WEB")) if (q.url.rfind("https://", 0) == 0) q.url = f + ("/" + q.url.substr(8));       // tests: a server that plays Trakt
#endif
        return mediaRequest(q, 32u << 20, 20, &stop); }; }
private:
    std::mutex m; std::condition_variable cv; std::deque<std::function<void()>> jobs; std::thread t;
};
static std::string say(const std::string& lang, const char* nl, const char* en, const char* de, const char* fr, const char* es) { return lang == "nl" ? nl : lang == "de" ? de : lang == "fr" ? fr : lang == "es" ? es : en; }
#define L5(...) say(lang, __VA_ARGS__)

/** What was chosen in Settings. */
struct Prefs {
    std::string audio, subtitle; bool automatic = true, box = false; int size = 1;                    // languages; empty: the original sound, the language of the app
    static constexpr int SIZES[3] = { 38, 46, 58 };
    void load() { Json j; if (Json::parse(readFile(folder() + "/prefs.json"), j)) { audio = j.str("audio"); subtitle = j.str("subtitle"); automatic = j.num("automatic", 1); box = j.num("box"); size = std::clamp((int)j.num("size", 1), 0, 2); } }
    void save() const { writeFile(folder() + "/prefs.json", "{\"audio\":" + Json::quote(audio) + ",\"subtitle\":" + Json::quote(subtitle) + ",\"automatic\":" + (automatic ? "1" : "0") + ",\"box\":" + (box ? "1" : "0") + ",\"size\":" + std::to_string(size) + "}"); }
    std::string subtitleLang(const std::string& app) const { return subtitle.empty() ? app : subtitle; }
};

/** Where every title is in the playlist. The same title can be there more than once. */
struct Index { std::unordered_map<std::string, std::vector<int>> movies, series; };
static std::unique_ptr<Index> indexOf(const Library& l) {
    auto x = std::make_unique<Index>();
    for (int i = 0; i < (int)l.movies.size(); i++) x->movies[titleKey(cleanTitle(l.movies[i].title).name)].push_back(i);
    for (int i = 0; i < (int)l.series.size(); i++) x->series[titleKey(cleanTitle(l.series[i].title).name)].push_back(i);
    return x;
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

struct Account { std::string url, server, user, pass, lang, osKey; bool xtream() const { return !server.empty(); } bool empty() const { return url.empty() && server.empty(); } };
static Account readAccount() { Json j; Account a; if (Json::parse(readFile(folder() + "/settings.json"), j)) a = { j.str("url"), j.str("server"), j.str("user"), j.str("pass"), j.str("lang"), j.str("oskey") }; return a; }
static bool saveAccount(const Account& a) { auto q = [](const std::string& s) { return Json::quote(s); }; return writeFile(folder() + "/settings.json", "{\"url\":" + q(a.url) + ",\"server\":" + q(a.server) + ",\"user\":" + q(a.user) + ",\"pass\":" + q(a.pass) + ",\"lang\":" + q(a.lang) + ",\"oskey\":" + q(a.osKey) + "}"); }

static std::string page(const std::string& message, bool nl) {
    auto T = [&](const char* n, const char* e) { return std::string(nl ? n : e); };
    return "<!doctype html><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'><title>Ultimate IPTV</title><style>body{font:17px system-ui;background:#0f0c0b;color:#f6f1ec;max-width:520px;margin:0 auto;padding:24px}"
        "h1{font-size:26px}b{color:#ff9a4d}label{display:block;margin:14px 0 6px;color:#b9aea4}input,select{width:100%;box-sizing:border-box;padding:14px;border-radius:12px;border:1px solid #4a3a30;background:#1a1412;color:#fff;font-size:16px}"
        "button{margin-top:22px;width:100%;padding:16px;border:0;border-radius:28px;background:#ff9a4d;color:#1a0f08;font-size:18px;font-weight:700}.m{padding:14px;border-radius:12px;background:#2a211b}hr{border:0;border-top:1px solid #3a2e27;margin:26px 0}</style>"
        "<h1>Ultimate <b>IPTV</b> · PS5</h1>" + (message.empty() ? "" : "<p class=m>" + message + "</p>") +
        "<form method=post action=/><label>" + T("Link van je M3U-lijst", "Link of your M3U playlist") + "</label><input name=url placeholder=http://… autocapitalize=off autocomplete=off>"
        "<hr><label>" + T("Of Xtream Codes: server", "Or Xtream Codes: server") + "</label><input name=server placeholder=http://… autocapitalize=off autocomplete=off><label>" + T("Gebruikersnaam", "User name") + "</label><input name=user autocapitalize=off autocomplete=off><label>" + T("Wachtwoord", "Password") + "</label><input name=pass type=password autocomplete=off>"
        + (*OPENSUBTITLES ? "" : "<hr><label>" + T("Eigen sleutel van OpenSubtitles.com, om online ondertiteling te zoeken (hoeft niet)", "Your own OpenSubtitles.com key, to find subtitles online (not needed)") + "</label><input name=oskey autocapitalize=off autocomplete=off>") +
        "<hr><label>" + T("Taal op de tv", "Language on the TV") + "</label><select name=lang><option value=nl" + (nl ? " selected" : "") + ">Nederlands<option value=en" + (nl ? "" : " selected") + ">English<option value=de>Deutsch<option value=fr>Français<option value=es>Español</select><button>" + T("Bewaren", "Save") + "</button></form>";
}

/** Watching: what the buttons do, and what lies over the picture. */
class Watching {
public:
    Watching(App& a, Pictures& p, Fonts& f, bool blueFirst, Prefs& prefs, Later& later, Worker& web) : prefs(prefs), later(later), web(web), app(a), pictures(p), blueFirst(blueFirst), player(blueFirst, [](const std::string& s) { LOG("player: %s", s.c_str()); }), bar(0, 780, 1920, 300, f), busy(510, 400, 900, 260, f), menu(1260, 90, 640, 900, f), sub(0, 720, 1920, 340, f) {}
    std::function<void(Trakt::Action, const Title&, double)> scrobble; std::string osKey;
    bool on() const { return playing; }
    void start(const Play& p, const std::string& language, bool same = false) {
        tell(Trakt::Stop); if (!same) wish = { prefs.audio, prefs.automatic ? "" : "off" };
        online = {}; onlineAt = SDL_GetTicks() + 2500; askedOnline = false; turn++; told = -1; lastPos = p.from; lastDur = 0;
        lang = language; play = p; playing = true; picture = nullptr; changed = true; tracks = false; failed = false; jump = -1; saved = SDL_GetTicks(); barUntil = SDL_GetTicks() + 5000; begun = SDL_GetTicks();
        LOG("play %s%s", p.live ? "channel" : "title", p.from > 0 ? ", continued" : ""); player.open(p.url, p.from, p.live, wish, prefs.subtitleLang(language));
    }
    void stop() { if (!playing) return; remember(); tell(Trakt::Stop); turn++; player.close(); playing = false; picture = nullptr; for (Layer* l : { &bar, &busy, &menu, &sub }) l->hide(); app.refresh(); }
    void key(Key k) {
        Uint32 now = SDL_GetTicks(); bool shown = (Sint32)(barUntil - now) > 0; changed = true;
        if (tracks) {
            if (ids[list.at].first == 5 && (k == Key::Left || k == Key::Right)) { online.offset += k == Key::Left ? -500 : 500; list.lines[list.at].text = offsetText(); return; }
            if (k == Key::Back || k == Key::Categories || k == Key::Settings || k == Key::Left) { tracks = false; return; }
            int d = k == Key::Down ? 1 : k == Key::Up ? -1 : 0, n = (int)list.lines.size();
            for (int i = list.at + d; d && i >= 0 && i < n; i += d) if (!list.lines[i].head) { list.at = i; break; }
            if (k == Key::Ok) pick();
            return;
        }
        if (k == Key::Back) { stop(); return; }
        if (failed) { if (k == Key::Ok) { Play p = play; p.from = p.live ? 0 : app.history.resumeAt(p.id); start(p, lang, true); return; } if (!play.live) return; }
        if (k == Key::Categories || k == Key::Settings) { openTracks(); return; }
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
        if (st == Player::Ended) { app.history.setPosition(play.id, dur > 0 ? dur : 1, dur > 0 ? dur : 1, clock()); follow(); save(); lastPos = lastDur; Play p; if (app.nextEpisode(p)) start(p, lang, true); else { player.close(); stop(); } return false; }
        if (now - saved > 15000 && st == Player::Playing) remember();
#ifdef __PROSPERO__
        if (now - tick > 20000) { tick = now; if (st == Player::Playing) sceSystemServicePowerTick(); }         // no screen saver while watching
#endif
        if (dur > 0 && st != Player::Failed) { lastPos = pos; lastDur = dur; }
        if (st == Player::Playing) tell(Trakt::Start); else if (st == Player::Paused) tell(Trakt::Pause);
        if (!askedOnline && picture && (Sint32)(now - onlineAt) > 0) { askedOnline = true; if (!play.live && wish.subtitle.empty() && !osKey.empty() && player.subtitleTrack() < 0 && audioLang() != prefs.subtitleLang(lang)) search(true); }
        bool nl = lang == "nl", wait = !failed && (st == Player::Opening || st == Player::Buffering) && now - lastPlaying > 500; if (st == Player::Playing || st == Player::Paused) lastPlaying = now;
        Osd o; o.lang = lang; o.title = play.title; o.sub = play.sub; o.live = play.live; o.dur = dur; o.pos = jump >= 0 ? jump : pos; o.paused = st == Player::Paused; o.busy = wait; o.spin = (int)(now / 90 % 12);
        std::time_t t = std::time(nullptr); std::tm l{}; localtime_r(&t, &l); char c[8]; std::snprintf(c, sizeof c, "%02d:%02d", l.tm_hour, l.tm_min); o.clock = c;
        if (!play.logo.empty()) o.logo = pictures.get(play.logo);
        if (failed) { int h = player.httpStatus(); o.message = nl ? (play.live ? "Deze zender doet het nu niet" : "Afspelen lukt nu niet") : (play.live ? "This channel does not work right now" : "This does not play right now"); if (h) o.message += " (" + std::to_string(h) + ")"; }
        bool showBar = (Sint32)(barUntil - now) > 0 || o.paused || jump >= 0 || failed || !picture;
        if (showBar) changed |= bar.update(o.title + "|" + o.sub + "|" + o.clock + "|" + timeText(o.pos) + "|" + timeText(o.dur) + (o.paused ? "p" : "") + (o.logo ? "l" : ""), [&](Canvas& v) { drawBar(v, o); }); else changed |= bar.hide();
        if (wait || failed) changed |= busy.update(o.message + std::to_string(wait ? o.spin : -1), [&](Canvas& v) { drawBusy(v, o); }); else changed |= busy.hide();
        if (tracks) { std::string k = std::to_string(list.at); for (auto& x : list.lines) k += "|" + x.text + (x.on ? "*" : ""); changed |= menu.update(k, [&](Canvas& v) { drawTracks(v, list); }); } else changed |= menu.hide();
        std::string text = player.subtitleText(); if (online.file) { auto* cue = cueAt(online.cues, (int)(pos * 1000) - online.offset); text = cue ? cue->text : ""; } if (text.empty()) changed |= sub.hide(); else changed |= sub.update(text + (prefs.box ? "#" : "") + std::to_string(prefs.size), [&](Canvas& v) { drawSubtitle(v, text, Prefs::SIZES[prefs.size], prefs.box); });
        auto images = player.subtitleImages(); if (images != shownImages) { shownImages = images; changed = true; }
        if (!changed) return false;
        changed = false;
        for (int y = 0; y < 1080; y++) if (picture) std::memcpy(out + (size_t)y * pitch, picture->px.data() + (size_t)y * 1920, 1920 * 4); else std::fill_n(out + (size_t)y * pitch, 1920, 0xFF000000u);
        for (auto& i : images) overlay(out, pitch, blueFirst, i->px.data(), i->x, i->y, i->w, i->h);
        sub.move(showBar && !play.live ? 460 : showBar ? 480 : 720); sub.over(out, pitch, blueFirst); bar.over(out, pitch, blueFirst); busy.over(out, pitch, blueFirst); menu.over(out, pitch, blueFirst);
        return true;
    }
private:
    static long long clock() { return (long long)std::time(nullptr); }
    void commit() { player.seek(jump); if (player.state() == Player::Paused) player.pause(false); jump = -1; barUntil = SDL_GetTicks() + 3000; }
    void save() { writeFile(folder() + "/history.json", app.history.save()); }
    void remember() { saved = SDL_GetTicks(); auto st = player.state(); double d = player.duration(); if (play.live || d <= 0 || (st != Player::Playing && st != Player::Paused && st != Player::Buffering)) return; app.history.setPosition(play.id, player.position(), d, clock()); follow(); save(); }
    void follow() { if (!play.series.empty()) app.history.follow(play.series, clock()); }
    /** Trakt: every change once. */
    void tell(Trakt::Action a) {
        if (!scrobble || play.live || play.name.empty() || told == (int)a || (told < 0 && a != Trakt::Start) || told == (int)Trakt::Stop) return;
        if (lastDur <= 0) return;
        told = (int)a; Title t = cleanTitle(play.name, play.year); t.season = play.season; t.episode = play.number; scrobble(a, t, lastPos / lastDur * 100);
    }
    std::string audioLang() const { for (auto& t : player.audioTracks()) if (t.index == player.audioTrack()) return t.lang; return ""; }
    std::string offsetText() const { char b[32]; std::snprintf(b, sizeof b, "%+.1f s", online.offset / 1000.0); return L5("Gelijkzetten", "Timing", "Versatz", "Décalage", "Ajuste") + "  " + b; }
    void search(bool use) {
        if (online.busy || osKey.empty()) return;
        online.busy = true; online.error.clear(); online.lang = prefs.subtitleLang(lang); Title t = cleanTitle(play.name, play.year); t.season = play.season; t.episode = play.number; int mine = turn; std::string l = online.lang == "pt" ? "pt-pt" : online.lang == "zh" ? "zh-cn" : online.lang;
        web.post([this, t, l, mine, use, key = osKey] {
            std::string e; auto found = findSubtitles(web.web(), key, t, l, e); LOG("subtitles online: %zu found %s", found.size(), e.c_str());
            later.post([this, found, e, mine, use] { if (mine != turn) return; online.busy = false; online.searched = true; online.list = found; online.error = e; if (use && !found.empty()) take(0); if (tracks) openTracks(); changed = true; });
        });
    }
    void take(int i) {
        long long file = online.list[i].file; int mine = turn; std::string at = folder() + "/subs", path = at + "/" + std::to_string(file) + ".srt";
        web.post([this, file, mine, at, path, key = osKey] {
            std::string e, text = readFile(path); if (text.empty()) { text = getSubtitle(web.web(), key, file, e); if (!text.empty()) { mkdir(at.c_str(), 0755); writeFile(path, text); } } LOG("subtitle: %zu bytes %s", text.size(), e.c_str());
            later.post([this, text, e, file, mine] { if (mine != turn) return; online.error = e; if (!text.empty()) { online.cues = parseSubtitles(text); online.file = file; online.offset = 0; player.chooseSubtitle(-1); } if (tracks) openTracks(); changed = true; });
        });
    }
    void openTracks() {
        auto a = player.audioTracks(), s = player.subtitleTracks(); int as = player.audioTrack(), ss = online.file ? -2 : player.subtitleTrack(); int was = tracks ? list.at : -1; list = {}; ids.clear();
        auto add = [&](std::string t, bool head, bool on, int kind, int id) { list.lines.push_back({ std::move(t), head, on }); ids.push_back({ kind, id }); };
        auto name = [&](const Track& t, int n) { std::string l = languageName(t.lang); if (l.empty()) l = L5("Spoor ", "Track ", "Spur ", "Piste ", "Pista ") + std::to_string(n); return t.name.empty() || t.name == l ? l : l + " · " + t.name; };
        add(L5("Geluid", "Sound", "Ton", "Son", "Sonido"), true, false, 0, 0); int n = 1; for (auto& t : a) add(name(t, n++), false, t.index == as, 1, t.index);
        add(L5("Ondertiteling", "Subtitles", "Untertitel", "Sous-titres", "Subtítulos"), true, false, 0, 0); add(L5("Uit", "Off", "Aus", "Désactivés", "No"), false, ss == -1, 2, -1); n = 1; for (auto& t : s) add(name(t, n++), false, t.index == ss, 2, t.index);
        if (!play.live && !osKey.empty()) {
            std::string l = languageName(prefs.subtitleLang(lang)); add("Online · " + l, true, false, 0, 0);
            for (int i = 0; i < (int)online.list.size(); i++) add(online.list[i].name.empty() ? l + " " + std::to_string(i + 1) : online.list[i].name, false, online.file == online.list[i].file, 4, i);
            if (online.busy) add(L5("Zoeken…", "Searching…", "Suche…", "Recherche…", "Buscando…"), false, false, 6, 0);
            else if (online.error == "limit") add(L5("Vandaag geen downloads meer", "No more downloads today", "Heute keine Downloads mehr", "Plus de téléchargements aujourd’hui", "No quedan descargas hoy"), false, false, 6, 0);
            else if (online.searched && online.list.empty()) add(L5("Niets gevonden", "Nothing found", "Nichts gefunden", "Rien trouvé", "Nada encontrado"), false, false, 3, 0);
            else if (!online.searched) add(L5("Online zoeken", "Search online", "Online suchen", "Chercher en ligne", "Buscar en línea"), false, false, 3, 0);
            if (online.file) add(offsetText(), false, false, 5, 0);
        }
        list.at = a.empty() ? 2 : 1; for (int i = 0; i < (int)list.lines.size(); i++) if (list.lines[i].on) { list.at = i; break; }
        if (was >= 0) { was = std::min(was, (int)list.lines.size() - 1); if (!list.lines[was].head) list.at = was; }
        tracks = true; barUntil = SDL_GetTicks();
    }
    void pick() {
        auto [kind, id] = ids[list.at]; auto langOf = [&](const std::vector<Track>& l, int i) { for (auto& t : l) if (t.index == i) return t.lang; return std::string(); };
        if (kind == 3) { search(true); openTracks(); return; }
        if (kind == 4) { wish.subtitle.clear(); take(id); return; }
        if (kind == 1) { wish.audio = langOf(player.audioTracks(), id); player.chooseAudio(id); } else if (kind == 2) { online.file = 0; online.cues.clear(); wish.subtitle = id < 0 ? "off" : langOf(player.subtitleTracks(), id); player.chooseSubtitle(id); } else return;
        for (int i = 0; i < (int)ids.size(); i++) if (ids[i].first == kind || (kind == 2 && ids[i].first == 4)) list.lines[i].on = i == list.at;
    }
    struct Online { std::vector<FoundSubtitle> list; std::vector<Cue> cues; std::string lang, error; long long file = 0; int offset = 0; bool busy = false, searched = false; } online;
    Prefs& prefs; Later& later; Worker& web; int turn = 0, told = -1; double lastPos = 0, lastDur = 0; Uint32 onlineAt = 0; bool askedOnline = true;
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
    bool reload = true; std::unique_ptr<Xtream> xtream; std::optional<Play> wanted;
    Prefs prefs; prefs.load(); Later later; later.wake = wake; std::unique_ptr<Index> index, nextIndex;
    // Trakt lives on its own thread; the screens only see these
    bool traktLinked = false; std::string traktUser; Trakt::Watched seenThere; std::atomic<int> linking{ 0 };
    std::function<void(Series&)> markShow;
    auto web = std::make_unique<Worker>(), traktWork = std::make_unique<Worker>();
    App app({ [&](const std::string& u) { return pictures.get(u); },
              [&](const Play& p) { wanted = p; },
              [&](Series& s) { std::string e; bool ok = xtream && xtream->loadEpisodes(s, e); if (!ok) { message = e; messageUntil = SDL_GetTicks() + 5000; } else if (markShow) markShow(s); return ok; },
              [] { std::time_t n = std::time(nullptr); std::tm l{}; localtime_r(&n, &l); return (long long)n + l.tm_gmtoff; } });
    app.history.load(readFile(folder() + "/history.json"));
    const bool blueFirst = out->format->format != SDL_PIXELFORMAT_ABGR8888;
    auto watching = std::make_unique<Watching>(app, pictures, fonts, blueFirst, prefs, later, *web);
    Trakt trakt(TRAKT_ID, traktWork->web(), [] { return (long long)std::time(nullptr); }); if (trakt.load(readFile(folder() + "/trakt.json"))) { traktLinked = true; traktUser = trakt.user(); }

    // ---- what was watched elsewhere, matched with the titles in the playlist
    auto best = [&](const std::vector<int>& l, int year, auto yearAt, auto idAt, auto nameAt) {                // the copy already in use, or in the language of the app
        int hit = -1, points = -1; for (int i : l) { int y = yearAt(i); if (year && y && std::abs(year - y) > 1) continue; std::string raw = lower(nameAt(i)).substr(0, 5); int p = app.history.knows(idAt(i)) ? 9 : raw.find(account.lang) != std::string::npos ? 4 : year && y == year ? 2 : 1; if (p > points) { points = p; hit = i; } } return hit; };
    markShow = [&](Series& s) {
        std::string k = titleKey(cleanTitle(s.title).name); for (auto& h : seenThere.shows) if (titleKey(h.title) == k && (!s.year || !h.year || std::abs(s.year - h.year) <= 1)) for (auto& e : s.episodes) if (h.episodes.count({ e.season, e.number })) app.history.setSeen(e.id, h.at);
        for (auto& h : seenThere.half) if (h.title.season >= 0 && titleKey(h.title.name) == k) for (auto& e : s.episodes) if (e.season == h.title.season && e.number == h.title.episode) app.history.setElsewhere(e.id, h.percent * h.minutes * .6, h.minutes * 60, h.at); };
    auto loadEpisodes = [&](const std::vector<int>& which) {                                                     // so "continue watching" knows the next one
        std::vector<std::pair<int, Series>> todo; auto& all = app.library().series; for (int i : which) if (i >= 0 && !all[i].loaded) todo.push_back({ i, all[i] });
        if (todo.empty() || !viaApi.xtream()) return;
        web->post([&, todo, a = viaApi, mine = job]() mutable {
            Xtream x(a.server, a.user, a.pass, [&](const std::string& u, bool& ok) { auto r = httpGet(u, 32u << 20, 15, &web->stop); ok = r.ok(); return r.body; }); int n = 0;
            for (auto& [i, s] : todo) { std::string e; if (web->stop) return; if (x.loadEpisodes(s, e)) n++; }
            LOG("series to continue: %d of %zu", n, todo.size());
            later.post([&, todo, mine] { std::lock_guard l(m); auto& all = app.library().series; if (mine != job) return; for (auto& [i, s] : todo) if (i < (int)all.size() && all[i].id == s.id && s.loaded) { all[i].episodes = s.episodes; all[i].loaded = true; markShow(all[i]); } app.refresh(); });
        }); };
    auto match = [&] {                                                                                           // main thread; m not needed for app and index
        auto& lib = app.library(); if (!index) return;
        std::vector<int> open; std::unordered_map<std::string, int> at; for (int i = 0; i < (int)lib.series.size(); i++) at[lib.series[i].id] = i;
        for (auto& id : app.history.followed()) if (auto i = at.find(id); i != at.end() && open.size() < 25) open.push_back(i->second);
        int films = 0, shows = 0;
        for (auto& [k, when] : seenThere.movies) { size_t b = k.rfind('|'); int y = std::atoi(k.c_str() + b + 1); auto i = index->movies.find(k.substr(0, b)); if (i == index->movies.end()) continue; for (int n : i->second) if (auto& f = lib.movies[n]; !y || !f.year || std::abs(y - f.year) <= 1) app.history.setSeen(f.id, when); films++; }
        for (auto& h : seenThere.half) if (h.title.season < 0) if (auto i = index->movies.find(titleKey(h.title.name)); i != index->movies.end()) { int n = best(i->second, h.title.year, [&](int q) { return lib.movies[q].year; }, [&](int q) { return lib.movies[q].id; }, [&](int q) { return lib.movies[q].title; }); if (n >= 0) app.history.setElsewhere(lib.movies[n].id, h.percent * h.minutes * .6, h.minutes * 60, h.at); }
        for (size_t q = 0; q < seenThere.shows.size() && q < 25; q++) { auto& h = seenThere.shows[q]; auto i = index->series.find(titleKey(h.title)); if (i == index->series.end()) continue; int n = best(i->second, h.year, [&](int z) { return lib.series[z].year; }, [&](int z) { return "show:" + lib.series[z].id; }, [&](int z) { return lib.series[z].title; }); if (n < 0) continue; shows++; app.history.follow(lib.series[n].id, h.at); if (lib.series[n].loaded) markShow(lib.series[n]); open.push_back(n); }
        if (!seenThere.movies.empty() || !seenThere.shows.empty()) LOG("trakt: %d movies and %d series in this playlist", films, shows);
        std::sort(open.begin(), open.end()); open.erase(std::unique(open.begin(), open.end()), open.end()); loadEpisodes(open); app.refresh(); };
    auto keepTrakt = [&] { writeFile(folder() + "/trakt.json", trakt.save()); };                                 // on the thread of Trakt
    auto syncTrakt = [&] { traktWork->post([&] { if (!trakt.linked()) return; Trakt::Watched w; bool ok = trakt.watched(w); keepTrakt(); LOG("trakt: %s, %zu movies, %zu series, %zu paused", ok ? "read" : "no answer", w.movies.size(), w.shows.size(), w.half.size()); bool still = trakt.linked(); later.post([&, w, ok, still] { traktLinked = still; if (ok) { seenThere = w; match(); } }); }); };
    watching->scrobble = [&](Trakt::Action a, const Title& t, double p) { if (traktLinked) traktWork->post([&, a, t, p] { bool ok = trakt.scrobble(a, t, p); LOG("trakt: %s %.0f%% %s", a == Trakt::Start ? "start" : a == Trakt::Pause ? "pause" : "stop", p, ok ? "ok" : "not placed"); }); };
    if (traktLinked) syncTrakt();
    Uint32 synced = SDL_GetTicks();

    // ---- settings
    static const std::vector<std::string> LANGS = { "nl", "en", "de", "fr", "es", "it", "pt", "pl", "tr", "ar", "ru", "uk", "sv", "da", "no", "fi", "ro", "hu", "cs", "el", "bg", "hr", "sr", "he", "ja", "ko", "zh" };
    static const std::vector<std::string> APP = { "nl", "en", "de", "fr", "es" };
    std::string setupAddress;
    auto settings = [&] {
        const std::string lang = account.lang; auto yes = [&](bool b) { return b ? L5("Aan", "On", "An", "Activé", "Sí") : L5("Uit", "Off", "Aus", "Désactivé", "No"); }; auto& l = app.library(); auto num = [&](size_t n) { std::string s = std::to_string(n); for (int i = (int)s.size() - 3; i > 0; i -= 3) s.insert((size_t)i, lang == "en" ? "," : lang == "fr" ? " " : "."); return s; };
        std::vector<Section> v;
        v.push_back({ L5("Afspeellijst", "Playlist", "Playlist", "Liste", "Lista"), num(l.live.size()) + L5(" zenders · ", " channels · ", " Sender · ", " chaînes · ", " canales · ") + num(l.movies.size()) + L5(" films · ", " movies · ", " Filme · ", " films · ", " películas · ") + num(l.series.size()) + L5(" series", " series", " Serien", " séries", " series"),
            { { "reload", L5("Opnieuw laden", "Load again", "Neu laden", "Recharger", "Volver a cargar"), "" }, { "list", L5("Andere lijst instellen", "Set up another playlist", "Andere Playlist einrichten", "Configurer une autre liste", "Configurar otra lista"), "" } } });
        v.push_back({ L5("Taal", "Language", "Sprache", "Langue", "Idioma"), "", { { "lang", L5("Taal van de app", "Language of the app", "Sprache der App", "Langue de l’app", "Idioma de la app"), languageName(lang) } } });
        std::string osNote = !watching->osKey.empty() ? L5("Staat er geen ondertiteling in de film, dan zoekt de app online bij OpenSubtitles.com.", "When a movie has no subtitles, the app looks for them on OpenSubtitles.com.", "Hat ein Film keine Untertitel, sucht die App online bei OpenSubtitles.com.", "Si un film n’a pas de sous-titres, l’app les cherche sur OpenSubtitles.com.", "Si una película no tiene subtítulos, la app los busca en OpenSubtitles.com.")
            : L5("De app gebruikt nu de ondertiteling die in de film zit. Online zoeken kan met een eigen sleutel van OpenSubtitles.com.", "The app uses the subtitles inside the movie. Searching online is possible with your own OpenSubtitles.com key.", "Die App nutzt die Untertitel im Film. Online suchen geht mit einem eigenen Schlüssel von OpenSubtitles.com.", "L’app utilise les sous-titres du film. La recherche en ligne est possible avec ta propre clé OpenSubtitles.com.", "La app usa los subtítulos de la película. Buscar en línea es posible con tu propia clave de OpenSubtitles.com.");
        Section s{ L5("Ondertiteling", "Subtitles", "Untertitel", "Sous-titres", "Subtítulos"), osNote, { { "auto", L5("Vanzelf aanzetten", "Turn on by themselves", "Automatisch einschalten", "Activer automatiquement", "Activar automáticamente"), yes(prefs.automatic) }, { "sublang", L5("Taal", "Language", "Sprache", "Langue", "Idioma"), prefs.subtitle.empty() ? L5("Als de app", "Same as the app", "Wie die App", "Comme l’app", "Como la app") + " (" + languageName(lang) + ")" : languageName(prefs.subtitle) },
            { "size", L5("Grootte", "Size", "Größe", "Taille", "Tamaño"), prefs.size == 0 ? L5("Klein", "Small", "Klein", "Petite", "Pequeño") : prefs.size == 1 ? L5("Normaal", "Normal", "Normal", "Normale", "Normal") : L5("Groot", "Large", "Groß", "Grande", "Grande") }, { "box", L5("Donker vlak achter de tekst", "Dark box behind the text", "Dunkler Kasten hinter dem Text", "Fond sombre derrière le texte", "Fondo oscuro detrás del texto"), yes(prefs.box) } } };
        if (!*OPENSUBTITLES) s.rows.push_back({ "oskey", L5("Sleutel van OpenSubtitles.com", "OpenSubtitles.com key", "Schlüssel von OpenSubtitles.com", "Clé OpenSubtitles.com", "Clave de OpenSubtitles.com"), account.osKey.empty() ? L5("Niet ingevuld", "Not set", "Nicht gesetzt", "Non renseignée", "Sin configurar") : L5("Ingevuld", "Set", "Gesetzt", "Renseignée", "Configurada") });
        v.push_back(s);
        v.push_back({ L5("Geluid", "Sound", "Ton", "Son", "Sonido"), L5("Heeft een film meer talen, dan kiest de app deze.", "When a movie has more languages, the app picks this one.", "Hat ein Film mehrere Sprachen, wählt die App diese.", "Si un film a plusieurs langues, l’app choisit celle-ci.", "Si una película tiene varios idiomas, la app elige este."), { { "audio", L5("Taal", "Language", "Sprache", "Langue", "Idioma"), prefs.audio.empty() ? L5("Zoals in de film", "As in the movie", "Wie im Film", "Comme dans le film", "Como en la película") : languageName(prefs.audio) } } });
        v.push_back({ "Trakt", L5("Trakt houdt bij wat je kijkt, ook op je andere apparaten. Gezien krijgt een vinkje, en je kijkt overal verder waar je was.", "Trakt keeps track of what you watch, on your other devices too. What you have seen gets a check mark, and you continue where you were.", "Trakt merkt sich, was du schaust, auch auf anderen Geräten.", "Trakt retient ce que tu regardes, aussi sur tes autres appareils.", "Trakt recuerda lo que ves, también en tus otros dispositivos."),
            { { "trakt", traktLinked ? L5("Ontkoppelen", "Unlink", "Trennen", "Dissocier", "Desvincular") : L5("Koppelen", "Link", "Verbinden", "Associer", "Vincular"), traktLinked ? L5("Gekoppeld als ", "Linked as ", "Verbunden als ", "Associé à ", "Vinculado como ") + (traktUser.empty() ? "Trakt" : traktUser) : L5("Niet gekoppeld", "Not linked", "Nicht verbunden", "Non associé", "Sin vincular") } } });
        if (traktLinked) v.back().rows.push_back({ "traktsync", L5("Nu bijwerken", "Update now", "Jetzt aktualisieren", "Mettre à jour", "Actualizar ahora"), "" });
        v.push_back({ L5("Over", "About", "Über", "À propos", "Acerca de"), "Ultimate IPTV for PS5 " APP_VERSION "\nultimateiptvapp.com", {} });
        app.setSettings(v); };
    auto phone = [&](std::string text) { const std::string lang = account.lang; Card c; c.on = true; c.title = L5("Open op je telefoon of pc", "Open on your phone or PC", "Am Handy oder PC öffnen", "Ouvre sur ton téléphone ou PC", "Abre en tu móvil o PC"); c.text = std::move(text); c.code = setupAddress; if (c.code.rfind("http://", 0) == 0) c.code.erase(0, 7); c.qr = setupAddress; app.setCard(c); };
    auto link = [&] {
        const std::string lang = account.lang; Card c; c.on = true; c.title = L5("Koppelen met Trakt", "Link with Trakt", "Mit Trakt verbinden", "Associer Trakt", "Vincular con Trakt"); c.status = L5("Code opvragen…", "Asking for a code…", "Code wird geholt…", "Demande du code…", "Pidiendo el código…"); app.setCard(c); int mine = ++linking;
        traktWork->post([&, c, lang, mine]() mutable {
            Trakt::Login l; std::string e; auto show = [&](Card k) { later.post([&, k, mine] { if (mine == linking) app.setCard(k); }); };
            if (!trakt.begin(l, e)) { LOG("trakt: %s", e.c_str()); c.status = L5("Trakt antwoordt niet: ", "Trakt does not answer: ", "Trakt antwortet nicht: ", "Trakt ne répond pas : ", "Trakt no responde: ") + e; show(c); return; }
            std::string site = l.url.substr(l.url.find("//") == std::string::npos ? 0 : l.url.find("//") + 2); c.text = L5("1. Scan de QR-code, of ga op je telefoon of pc naar ", "1. Scan the QR code, or on your phone or PC go to ", "1. QR-Code scannen oder am Handy oder PC öffnen: ", "1. Scanne le QR code, ou va sur ", "1. Escanea el código QR, o ve a ") + site + L5(".\n2. Log in bij Trakt en vul deze code in:", ".\n2. Sign in to Trakt and enter this code:", ".\n2. Bei Trakt anmelden und diesen Code eingeben:", ".\n2. Connecte-toi à Trakt et saisis ce code :", ".\n2. Entra en Trakt y escribe este código:"); c.code = l.code; c.qr = l.url; c.status = L5("Wachten op Trakt…", "Waiting for Trakt…", "Warten auf Trakt…", "En attente de Trakt…", "Esperando a Trakt…"); show(c);
            while (mine == linking && !traktWork->stop) {
                for (int i = 0; i < l.every * 10 && mine == linking && !traktWork->stop; i++) SDL_Delay(100);
                if (mine != linking || traktWork->stop) return;
                auto p = trakt.poll(l); if (p == Trakt::Wait || p == Trakt::Retry) continue;
                if (p == Trakt::Linked) { keepTrakt(); LOG("trakt: linked"); later.post([&, u = trakt.user()] { traktLinked = true; traktUser = u; ++linking; app.setCard({}); const std::string lang = account.lang; message = L5("Gekoppeld met Trakt", "Linked with Trakt", "Mit Trakt verbunden", "Trakt associé", "Vinculado con Trakt"); messageUntil = SDL_GetTicks() + 4000; syncTrakt(); }); return; }
                c.status = p == Trakt::Expired ? L5("De code is verlopen. Open dit scherm opnieuw.", "The code has expired. Open this screen again.", "Der Code ist abgelaufen.", "Le code a expiré.", "El código ha caducado.") : L5("Trakt weigerde de koppeling.", "Trakt refused.", "Trakt hat abgelehnt.", "Trakt a refusé.", "Trakt lo ha rechazado."); show(c); return;
            } }); };
    app.onCardClosed = [&] { ++linking; };
    std::vector<std::string> codes;
    auto languages = [&](const std::string& id, const std::string& title, const std::vector<std::string>& l, const std::string& now, const std::string& first) { codes = l; std::vector<std::string> n; if (!first.empty()) { codes.insert(codes.begin(), ""); n.push_back(first); } int at = 0; for (size_t i = 0; i < codes.size(); i++) { if (!codes[i].empty()) n.push_back(languageName(codes[i])); if (codes[i] == now) at = (int)i; } app.choose(id, title, n, at); };
    app.onSetting = [&](const std::string& id, int) {
        const std::string lang = account.lang;
        if (id == "reload") { std::lock_guard l(m); reload = true; }
        else if (id == "list") phone(L5("Vul daar de link van je M3U-lijst in, of je Xtream-gegevens. Je telefoon moet op hetzelfde netwerk zitten.", "Enter the link of your M3U playlist there, or your Xtream account. Your phone has to be on the same network.", "Dort den Link deiner M3U-Playlist oder deine Xtream-Daten eingeben. Das Handy muss im selben Netzwerk sein.", "Saisis-y le lien de ta liste M3U ou ton compte Xtream. Le téléphone doit être sur le même réseau.", "Escribe ahí el enlace de tu lista M3U o tu cuenta Xtream. El móvil debe estar en la misma red."));
        else if (id == "oskey") phone(L5("Vul daar je sleutel van OpenSubtitles.com in. Je telefoon moet op hetzelfde netwerk zitten.", "Enter your OpenSubtitles.com key there. Your phone has to be on the same network.", "Dort deinen Schlüssel von OpenSubtitles.com eingeben.", "Saisis-y ta clé OpenSubtitles.com.", "Escribe ahí tu clave de OpenSubtitles.com."));
        else if (id == "lang") languages(id, L5("Taal van de app", "Language of the app", "Sprache der App", "Langue de l’app", "Idioma de la app"), APP, lang, "");
        else if (id == "sublang") languages(id, L5("Taal van de ondertiteling", "Language of the subtitles", "Sprache der Untertitel", "Langue des sous-titres", "Idioma de los subtítulos"), LANGS, prefs.subtitle, L5("Als de app", "Same as the app", "Wie die App", "Comme l’app", "Como la app"));
        else if (id == "audio") languages(id, L5("Taal van het geluid", "Language of the sound", "Sprache des Tons", "Langue du son", "Idioma del sonido"), LANGS, prefs.audio, L5("Zoals in de film", "As in the movie", "Wie im Film", "Comme dans le film", "Como en la película"));
        else if (id == "auto") prefs.automatic = !prefs.automatic; else if (id == "box") prefs.box = !prefs.box; else if (id == "size") prefs.size = (prefs.size + 1) % 3;
        else if (id == "trakt" && !traktLinked) link();
        else if (id == "trakt") { traktLinked = false; traktUser.clear(); seenThere = {}; traktWork->post([&] { trakt.unlink(); keepTrakt(); }); }
        else if (id == "traktsync") { syncTrakt(); message = L5("Trakt wordt bijgewerkt", "Updating Trakt", "Trakt wird aktualisiert", "Mise à jour de Trakt", "Actualizando Trakt"); messageUntil = SDL_GetTicks() + 3000; }
        prefs.save(); };
    app.onChoice = [&](const std::string& id, int i) { if (i >= (int)codes.size()) return; if (id == "lang") { std::lock_guard l(m); account.lang = codes[i]; saveAccount(account); } else if (id == "sublang") prefs.subtitle = codes[i]; else if (id == "audio") prefs.audio = codes[i]; prefs.save(); };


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
            { std::lock_guard l(m); if (mine != job) return; status = error.empty() ? "" : (a.lang == "nl" ? "Je lijst laden lukt niet: " : "Your playlist did not load: ") + error; if (error.empty()) { nextIndex = api ? nullptr : indexOf(*lib); fresh = std::move(lib); viaApi = api ? x : Account(); loadingFilms = api; } }
            wake();
            if (!api) return;
            auto more = std::make_unique<Library>(); server.loadFilms(*more);
            LOG("list: %zu movies, %zu series after %u ms", more->movies.size(), more->series.size(), SDL_GetTicks() - t);
            auto found = indexOf(*more);
            { std::lock_guard l(m); if (mine != job) return; films = std::move(more); nextIndex = std::move(found); loadingFilms = false; }
            wake();
        });
    };
    HttpServer server; const int port = 8686;
    bool serving = server.start(port, [&](const std::string& method, const std::string& path, const std::string& body) {
        std::lock_guard l(m); bool nl = account.lang == "nl"; HttpAnswer r; r.status = 200;
        if (method == "POST" && path == "/") {
            Account a{ formValue(body, "url"), formValue(body, "server"), formValue(body, "user"), formValue(body, "pass"), formValue(body, "lang"), formValue(body, "oskey") };
            if (a.osKey.empty()) a.osKey = account.osKey;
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
                case 0: press(Key::Ok, false); break; case 1: press(Key::Back, false); break; case 3: press(Key::Categories, false); break; case 6: press(Key::Settings, false); break;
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
            if (!k.empty()) { std::remove(f); for (char x : k) { size_t i = std::string("udlrobc<>m").find(x); if (i != std::string::npos) press((Key)i, false); if (x == 's') { std::ofstream o(folder() + "/screen.raw", std::ios::binary); for (int y = 0; y < 1080; y++) o.write((char*)out->pixels + y * out->pitch, 1920 * 4); LOG("screen"); } } }
        }
#endif
        Uint32 now = SDL_GetTicks();
        if (repeat && (Sint32)(now - next) >= 0) { send(held); next = now + (watching->on() ? 160 : 90); }
        if (wanted) { watching->start(*wanted, account.lang); wanted.reset(); }
        bool again; { std::lock_guard l(m); again = std::exchange(reload, false); }
        if (again) { load(); dirty = true; }
        if (later.run()) dirty = true;
        bool changedFilms = false;
        {
            std::lock_guard l(m);
            if (fresh) changedFilms = true;
            if (films && have) changedFilms = true;
            if (fresh) { app.setLibrary(std::move(*fresh)); fresh.reset(); have = true; xtream = viaApi.xtream() ? std::make_unique<Xtream>(viaApi.server, viaApi.user, viaApi.pass, [](const std::string& u, bool& ok) { auto r = httpGet(u, 32u << 20, 10); ok = r.ok(); return r.body; }) : nullptr; }
            if (films && have) { app.setFilms(std::move(films->movies), std::move(films->series)); films.reset(); }
            if (changedFilms && nextIndex) index = std::move(nextIndex); else changedFilms = false;
            watching->osKey = *OPENSUBTITLES ? OPENSUBTITLES : account.osKey; setupAddress = address;
            waiting = loadingFilms;
            app.setLanguage(account.lang); app.setSetup(have && status.empty() ? "" : address, status);
        }
        if (changedFilms) { match(); dirty = true; }
        if (traktLinked && !watching->on() && now - synced > 15u * 60000) { synced = now; syncTrakt(); }
        if (watching->on()) {
            SDL_LockSurface(out); bool show = watching->draw((uint32_t*)out->pixels, out->pitch / 4); SDL_UnlockSurface(out);
            if (!watching->on()) dirty = true;
            else { if (show && SDL_UpdateWindowSurface(win)) { LOG("showing the picture: %s", SDL_GetError()); return 1; } if (!show) SDL_Delay(2); continue; }
        }
        if (messageUntil && (Sint32)(now - messageUntil) >= 0) { message.clear(); messageUntil = 0; dirty = true; }
        app.notice(message.empty() && waiting ? (account.lang == "nl" ? "Films en series worden geladen…" : "Loading movies and series…") : message);
        int mi = (int)(std::time(nullptr) / 60); if (mi != minute) { minute = mi; dirty = true; }
        if (!dirty) continue;
        if (app.screen() == App::Options) settings();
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
    ++linking; traktWork.reset(); web.reset(); later.run(); watching.reset(); SDL_Quit();
    LOG("closed");
#ifdef __PROSPERO__
    sceSystemServiceLoadExec("exit", nullptr);                                  // back to the home screen
#endif
    return 0;
}
