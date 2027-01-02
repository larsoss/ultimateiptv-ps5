// The app on SDL2: PlayStation 5, and a normal PC for trying things out.
#include "core/http.hpp"
#include "core/json.hpp"
#include "core/license.hpp"
#include "core/home.hpp"
#include "core/text.hpp"
#include "core/opensubs.hpp"
#include "core/srt.hpp"
#include "core/trakt.hpp"
#include "core/usage.hpp"
#include "core/up-next.hpp"
#include "core/credits.hpp"
#include "core/phone.hpp"
#include "core/provider.hpp"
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
#include <cerrno>
#include <cmath>
#include <ctime>
#include <deque>
#include <fstream>
#include <functional>
#include <iterator>
#include <mutex>
#include <optional>
#include <set>
#include <algorithm>
#include <cstring>
#include <sys/stat.h>
using namespace ui4;
#ifdef __PROSPERO__
extern "C" { int sceSystemServiceLoadExec(const char*, const char**); void sceSystemServicePowerTick(void); int sceSystemServiceParamGetInt(int, int*); int sceKernelGetOpenPsIdForSystem(void*); }
#endif

#ifdef FIRST_START                                                              // a build to try the first start on a console that is in use: settings of its own
#define DATA_NAME "ultimateiptv-first"
#else
#define DATA_NAME "ultimateiptv"
#endif
static std::string folder() {                                                 // the same settings for the payload and the app; /download0: only this app can see it
    static const std::string at = [] () -> std::string {
        if (const char* d = std::getenv("ULTIMATEIPTV_DATA")) return d;
#ifdef NATIVE_APP
        for (std::string d : { "/data/" DATA_NAME, "/download0/" DATA_NAME }) { mkdir(d.c_str(), 0777); std::string p = d + "/.try"; if (FILE* f = std::fopen(p.c_str(), "wb")) { bool ok = std::fputc('1', f) != EOF; ok = !std::fclose(f) && ok; std::remove(p.c_str()); if (ok) return d; } }
#endif
        return "/data/" DATA_NAME; }();
    return at;
}
static FILE* logFile = nullptr;
static std::mutex logLock;
#define LOG(...) do { std::lock_guard logGuard(logLock); std::printf(__VA_ARGS__); std::puts(""); std::fflush(stdout); if (logFile) { std::fprintf(logFile, __VA_ARGS__); std::fputs("\n", logFile); std::fflush(logFile); } } while (0)
static std::string readFile(const std::string& p) { std::ifstream f(p, std::ios::binary); return { std::istreambuf_iterator<char>(f), {} }; }
static bool writeFile(const std::string& p, const std::string& d) {          // never leaves half a file behind
    { std::ofstream f(p + ".new", std::ios::binary); f << d; if (!f.flush()) return false; }
    return std::rename((p + ".new").c_str(), p.c_str()) == 0;
}

/**
 * A list of the provider, kept on the console for a day: fetching everything at every start is slow, and some providers refuse after a few
 * times. A slot holds one answer; the first line says of which address (as a number, never the address itself) and when. When the provider
 * does not give a new one, the old one is still good.
 */
static HttpAnswer kept(const std::string& url, const std::string& slot, char begin, bool anew, const std::function<HttpAnswer(bool mine)>& fetch) {
    const std::string at = folder() + "/kept-" + slot; const unsigned long long id = std::hash<std::string>{}(url); const long long now = std::time(nullptr);
    unsigned long long whose = 0; long long when = 0; if (FILE* f = std::fopen(at.c_str(), "rb")) { if (std::fscanf(f, "%llu %lld", &whose, &when) != 2) whose = when = 0; std::fclose(f); }
    auto old = [&](const char* why) { HttpAnswer r; r.body = readFile(at); size_t n = r.body.find('\n'); r.body.erase(0, n == std::string::npos ? r.body.size() : n + 1); if (!r.body.empty() && r.body[0] == begin) r.status = 200; LOG("%s: kept, %zu bytes%s", slot.c_str(), r.body.size(), why); return r; };
    const bool mine = whose == id && when > 0;
    if (mine && !anew && now >= when && now - when < 86400) if (auto r = old(""); r.ok()) return r;
    HttpAnswer r = fetch(mine);
    if (r.ok() && r.body.size() > 2 && r.body[0] == begin) {
        bool ok = false; { std::ofstream f(at + ".new", std::ios::binary); f << id << ' ' << now << '\n'; f.write(r.body.data(), (std::streamsize)r.body.size()); ok = (bool)f.flush(); }
        if (!ok || std::rename((at + ".new").c_str(), at.c_str())) { std::remove((at + ".new").c_str()); LOG("%s: could not be kept", slot.c_str()); }
    } else if (!r.ok() && mine) if (auto o = old(", the provider gave nothing new"); o.ok()) return o;
    return r;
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
static bool ownPage = true;                                                    // the page for the phone is on the console itself, not on the website
static std::string net(std::string s) {
    if (!ownPage) for (std::string x : { " Je telefoon moet op hetzelfde netwerk zitten.", " Your phone has to be on the same network.", " Das Handy muss im selben Netzwerk sein.", ", connecté au même réseau", " Le téléphone doit être sur le même réseau.", ", en la misma red", " El móvil debe estar en la misma red.", " O celular precisa estar na mesma rede.", " Telefonunuz aynı ağda olmalı.", " يجب أن يكون هاتفك على الشبكة نفسها." }) if (size_t i = s.find(x); i != std::string::npos) s.erase(i, x.size());
    return s;
}
#include "core/more-languages.inc"
static std::string say(const std::string& lang, const char* nl, const char* en, const char* de, const char* fr, const char* es) {
    int col = lang == "pt" ? 1 : lang == "tr" ? 2 : lang == "ar" ? 3 : 0;
    if (col) { static const auto rows = [] { std::unordered_map<std::string, const char* const*> m; for (auto& r : MORE_LANGUAGES) m[r[0]] = r; return m; }(); auto i = rows.find(en); return i == rows.end() ? en : i->second[col]; }
    return lang == "nl" ? nl : lang == "de" ? de : lang == "fr" ? fr : lang == "es" ? es : en;
}
#define L5(...) say(lang, __VA_ARGS__)

/** What was chosen in Settings. */
struct Prefs {
    std::string audio, subtitle, last, offered; bool automatic = true, box = false, clock = true, startLast = false, goOn = true; int size = 1, hours = 0, name = -1, worked = 0; bool told = false, askedOwn = false; GroupFilter live, films; std::string pin;       // pin: its hash. languages; empty: the original sound, the language of the app
    static constexpr int SIZES[3] = { 38, 46, 58 };
    void load() {
        Json j; if (!Json::parse(readFile(folder() + "/prefs.json"), j)) return;
        audio = j.str("audio"); subtitle = j.str("subtitle"); last = j.str("last"); offered = j.str("offered"); automatic = j.num("automatic", 1); box = j.num("box"); clock = j.num("clock", 1); startLast = j.num("startLast"); goOn = j.num("goOn", 1); size = std::clamp((int)j.num("size", 1), 0, 2); hours = std::clamp((int)j.num("hours"), -12, 14);
        name = std::clamp((int)j.num("name", -1), -1, Provider::NAMES - 1); worked = (int)j.num("worked"); told = j.num("told"); askedOwn = j.num("askedOwn"); provider.choose(name, worked);
        live = GroupFilter::parse(j.str("live")); films = GroupFilter::parse(j.str("films")); for (auto& x : j["liveOff"].items) live.hide.insert(x.text); for (auto& x : j["filmsOff"].items) films.hide.insert(x.text); pin = j.str("pin"); for (auto& x : j["liveLock"].items) live.lock.insert(x.text); for (auto& x : j["filmsLock"].items) films.lock.insert(x.text); live.open = films.open = pin.empty();
    }
    void save() const {
        auto q = [](const std::string& x) { return Json::quote(x); }; auto list = [&](const std::set<std::string>& l) { std::string o = "["; for (auto& x : l) o += (o.size() > 1 ? "," : "") + q(x); return o + "]"; }; auto n = [](int x) { return std::to_string(x); };
        writeFile(folder() + "/prefs.json", "{\"audio\":" + q(audio) + ",\"subtitle\":" + q(subtitle) + ",\"last\":" + q(last) + ",\"offered\":" + q(offered) + ",\"automatic\":" + n(automatic) + ",\"box\":" + n(box) + ",\"clock\":" + n(clock) + ",\"startLast\":" + n(startLast) + ",\"goOn\":" + n(goOn) + ",\"size\":" + n(size) + ",\"hours\":" + n(hours) + ",\"name\":" + n(name) + ",\"worked\":" + n(worked) + ",\"told\":" + n(told) + ",\"askedOwn\":" + n(askedOwn) + ",\"live\":" + q(live.text()) + ",\"films\":" + q(films.text()) + ",\"liveOff\":" + list(live.hide) + ",\"filmsOff\":" + list(films.hide) + ",\"pin\":" + q(pin) + ",\"liveLock\":" + list(live.lock) + ",\"filmsLock\":" + list(films.lock) + "}");
    }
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
    std::shared_ptr<Image> wide(const std::string& url) { return get("!" + url); }          // for the whole screen
    std::shared_ptr<Image> get(const std::string& url) {
        std::lock_guard l(m);
        auto i = have.find(url);
        if (i != have.end()) return i->second;
        if (asked.insert(url).second) { queue.push_front(url); if (queue.size() > 60) { asked.erase(queue.back()); queue.pop_back(); } cv.notify_one(); }     // newest first
        return nullptr;
    }
private:
    static void shrink(std::shared_ptr<Image>& im, bool wide) {                          // a 2000 px poster is shown at 440: keep memory low
        int f = im ? wide ? im->w / 1180 : std::min(im->w / 440, im->h / 330) : 0;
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
            bool wide = url[0] == '!'; HttpAnswer a = httpGet(wide ? url.substr(1) : url, 12u << 20, 8);
            auto im = a.ok() ? Image::decode(a.body) : nullptr; shrink(im, wide);
            { std::lock_guard l(m); if (wide) { wides.push_back(url); if (wides.size() > 12) { have.erase(wides.front()); asked.erase(wides.front()); wides.pop_front(); } } if (have.size() > 500) { have.clear(); asked.clear(); } have[url] = im; asked.insert(url); }
            if (im) { SDL_Event e{}; e.type = event; SDL_PushEvent(&e); }
        }
    }
    Uint32 event; std::mutex m; std::condition_variable cv; bool stop = false;
    std::unordered_map<std::string, std::shared_ptr<Image>> have; std::set<std::string> asked; std::deque<std::string> queue, wides; std::thread threads[2];
};

struct Account { std::string url, server, user, pass, lang, osKey; bool langChosen = false; std::string backup; bool demo = false; bool xtream() const { return !server.empty(); } bool empty() const { return url.empty() && server.empty(); } };
static Account readAccount() { Json j; Account a; if (Json::parse(readFile(folder() + "/settings.json"), j)) a = { j.str("url"), j.str("server"), j.str("user"), j.str("pass"), j.str("lang"), j.str("oskey"), j.str("langset") == "1", j.str("backup"), j.str("demo") == "1" }; return a; }
static bool saveAccount(const Account& a) { auto q = [](const std::string& s) { return Json::quote(s); }; return writeFile(folder() + "/settings.json", "{\"url\":" + q(a.url) + ",\"server\":" + q(a.server) + ",\"user\":" + q(a.user) + ",\"pass\":" + q(a.pass) + ",\"lang\":" + q(a.lang) + ",\"oskey\":" + q(a.osKey) + ",\"langset\":" + q(a.langChosen ? "1" : "") + ",\"backup\":" + q(a.backup) + (a.demo && a.empty() ? ",\"demo\":\"1\"" : "") + "}"); }
static const std::string DEMO_LIST = "https://demo.ultimateiptvapp.com/playlist.m3u?lang=";                 // free short films of Blender Studio, for who has no playlist yet
/** The language of the console, as far as the app speaks it; otherwise English. */
static std::string systemLanguage() {
    int n = -1, bad = 0;
#ifdef __PROSPERO__
    bad = sceSystemServiceParamGetInt(1, &n);                                 // 1: the language
#else
    const char* e = std::getenv("ULTIMATEIPTV_SYSTEM_LANGUAGE"); n = e ? std::atoi(e) : 6;
#endif
    std::string l = bad ? "en" : n == 6 ? "nl" : n == 4 ? "de" : n == 2 || n == 22 ? "fr" : n == 3 || n == 20 ? "es" : n == 7 || n == 17 ? "pt" : n == 19 ? "tr" : n == 21 ? "ar" : "en";
    LOG("language of the console: %d%s: %s", n, bad ? " (no answer)" : "", l.c_str()); return l;
}

static std::string page(const std::string& message, bool nl) {
    auto T = [&](const char* n, const char* e) { return std::string(nl ? n : e); };
    return "<!doctype html><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'><title>Ultimate IPTV</title><style>body{font:17px system-ui;background:#0f0c0b;color:#f6f1ec;max-width:520px;margin:0 auto;padding:24px}"
        "h1{font-size:26px}b{color:#ff9a4d}label{display:block;margin:14px 0 6px;color:#b9aea4}input,select{width:100%;box-sizing:border-box;padding:14px;border-radius:12px;border:1px solid #4a3a30;background:#1a1412;color:#fff;font-size:16px}"
        "button{margin-top:22px;width:100%;padding:16px;border:0;border-radius:28px;background:#ff9a4d;color:#1a0f08;font-size:18px;font-weight:700}.m{padding:14px;border-radius:12px;background:#2a211b}hr{border:0;border-top:1px solid #3a2e27;margin:26px 0}</style>"
        "<h1>Ultimate <b>IPTV</b> · PS5</h1>" + (message.empty() ? "" : "<p class=m>" + message + "</p>") +
        "<form method=post action=/search><label>" + T("Zoek een film, serie of zender", "Find a movie, series or channel") + "</label><input name=q autocomplete=off><button>" + T("Toon op de tv", "Show on the TV") + "</button></form><hr>"
        "<form method=post action=/><label>" + T("Link van je M3U-lijst", "Link of your M3U playlist") + "</label><input name=url placeholder=http://… autocapitalize=off autocomplete=off>"
        "<hr><label>" + T("Of Xtream Codes: server", "Or Xtream Codes: server") + "</label><input name=server placeholder=http://… autocapitalize=off autocomplete=off><label>" + T("Gebruikersnaam", "User name") + "</label><input name=user autocapitalize=off autocomplete=off><label>" + T("Wachtwoord", "Password") + "</label><input name=pass type=password autocomplete=off>"
        "<hr><label>" + T("Reserveadressen van je aanbieder (hoeft niet)", "Spare server addresses of your provider (not needed)") + "</label><input name=backup placeholder=http://… autocapitalize=off autocomplete=off>"
        + (*OPENSUBTITLES ? "" : "<hr><label>" + T("Eigen sleutel van OpenSubtitles.com, om online ondertiteling te zoeken (hoeft niet)", "Your own OpenSubtitles.com key, to find subtitles online (not needed)") + "</label><input name=oskey autocapitalize=off autocomplete=off>") +
        "<hr><label>" + T("Taal op de tv", "Language on the TV") + "</label><select name=lang><option value=nl" + (nl ? " selected" : "") + ">Nederlands<option value=en" + (nl ? "" : " selected") + ">English<option value=de>Deutsch<option value=fr>Français<option value=es>Español</select><button>" + T("Bewaren", "Save") + "</button></form>"
        "<hr><form method=post action=/home><label>" + T("Adres van Home Assistant, met de add-on Ultimate IPTV (hoeft niet)", "Address of Home Assistant, with the Ultimate IPTV add-on (not needed)") + "</label><input name=home placeholder=192.168.1.10 autocapitalize=off autocomplete=off><button>" + T("Koppelen", "Link") + "</button></form>";
}

/** The sound and subtitles chosen for a series, movie or channel, for the next time. The file has a number of each, never a name or an address. */
class Choices {
public:
    struct One { std::string audio, subtitle; };
    void load() { Json j; if (Json::parse(readFile(folder() + "/tracks.json"), j)) for (auto& x : j.items) l.push_back({ x.str("k"), { x.str("a"), x.str("s") } }); }
    const One* find(const std::string& key) const { std::string k = id(key); for (auto& x : l) if (x.first == k) return &x.second; return nullptr; }
    void set(const std::string& key, const One& o) {
        std::string k = id(key); l.erase(std::remove_if(l.begin(), l.end(), [&](auto& x) { return x.first == k; }), l.end()); l.push_front({ k, o }); if (l.size() > 400) l.pop_back();
        std::string t = "["; for (auto& x : l) t += (t.size() > 1 ? "," : "") + ("{\"k\":" + Json::quote(x.first)) + ",\"a\":" + Json::quote(x.second.audio) + ",\"s\":" + Json::quote(x.second.subtitle) + "}"; writeFile(folder() + "/tracks.json", t + "]");
    }
private:
    static std::string id(const std::string& key) { return base64url(sha256("tracks|" + key)).substr(0, 16); }
    std::deque<std::pair<std::string, One>> l;
};

/** Watching: what the buttons do, and what lies over the picture. */
class Watching {
public:
    Watching(App& a, Pictures& p, Fonts& f, bool blueFirst, Prefs& prefs, Later& later, Worker& web) : prefs(prefs), later(later), web(web), app(a), pictures(p), blueFirst(blueFirst), player(blueFirst, [](const std::string& s) { LOG("player: %s", s.c_str()); }), bar(0, 780, 1920, 300, f), busy(510, 400, 900, 260, f), menu(1260, 90, 640, 900, f), toast(1200, 30, 700, 260, f), sub(0, 720, 1920, 340, f), card(1160, 760, 720, 290, f) { choices.load(); moments.load(readFile(folder() + "/next.json")); }
    std::function<void(Trakt::Action, const Title&, double)> scrobble; std::function<void(bool watched)> onLeft;               // onLeft: after a movie or episode; watched: a minute, or all of it
    std::string osKey;
    bool on() const { return playing; }
    bool running() const { return playing && player.state() == Player::Playing; }
    // ---- from outside: Home Assistant
    const Play& now() const { return play; }
    const char* stateName() const { if (!playing) return "stopped"; if (asking) return "paused"; auto s = player.state(); return s == Player::Playing ? "playing" : s == Player::Paused ? "paused" : s == Player::Failed || s == Player::Ended ? "stopped" : "buffering"; }
    void setPause(bool on) { alone = 0; if (!playing || asking || on == (player.state() == Player::Paused)) return; player.pause(on); if (on) remember(); barUntil = SDL_GetTicks() + 5000; changed = true; }
    bool jumpTo(double sec) { alone = 0; if (!playing || asking || (play.live && play.archive.empty()) || length() <= 0) return false; jump = std::clamp(sec, 0.0, std::max(0.0, length() - 5)); jumpAt = SDL_GetTicks(); barUntil = jumpAt + 4000; return true; }
    int volume = 100; bool muted = false; void loud(float part = 1) { player.volume(muted ? 0 : part * (float)volume / 100); }
    long long sleepUntil() const { return sleepAt ? clock() + (int)(sleepAt - SDL_GetTicks()) / 1000 : 0; }
    void tellPerson(std::string text, int seconds) { said = std::move(text); saidUntil = SDL_GetTicks() + (Uint32)seconds * 1000u; changed = true; }
    /** Somebody goes to the next episode (before the change): remember the moment, and with the credits on this one has been seen. */
    void onByHand() {
        Play n; double d = length(), left = d - place(); alone = 0; if (!playing || asking || play.series.empty() || !app.afterThis(n)) return;
        if (!onCard && moments.learn(play.series, left, d)) { writeFile(folder() + "/next.json", moments.save()); LOG("next episode: from now on %d s before the end", (int)moments.lead(play.series, d)); }
        if (Moments::late(left, d)) finish(d); else remember();
    }
    const Layer* pointer = nullptr; void touch() { changed = true; }
    double length() const { return play.archive.empty() ? player.duration() : (double)(play.program.end - play.program.start); }
    double place() const { return player.position() + shift; }
    void sleepIn(int minutes) { loud(); sleepAt = minutes ? SDL_GetTicks() + (Uint32)minutes * 60000u : 0; if (minutes && !sleepAt) sleepAt = 1; }
    void start(const Play& p, const std::string& language, bool same = false) {
        shift = 0; if (!same) alone = 0; asking = false; if (p.id != play.id) { noCard = false; seenCredits = 0; credits.reset(); }
        tell(Trakt::Stop); if (!same) wish = { prefs.audio, prefs.automatic ? "" : "off" };
        if (auto* c = choices.find(trackKey(p))) { if (!c->audio.empty()) wish.audio = c->audio; if (!c->subtitle.empty() && c->subtitle != "off") wish.subtitle = c->subtitle; }      // off is for this time; the setting decides the next
        onTracks = false;
        online = {}; onlineAt = SDL_GetTicks() + 2500; askedOnline = false; turn++; told = -1; lastPos = p.from; lastDur = 0;
        lang = language; play = p; playing = true; picture = nullptr; changed = true; tracks = false; failed = false; jump = -1; saved = SDL_GetTicks(); barUntil = SDL_GetTicks() + 5000; begun = SDL_GetTicks();
        LOG("play %s%s", p.live ? "channel" : "title", p.from > 0 ? ", continued" : ""); if (p.live && p.archive.empty() && prefs.last != p.url) { prefs.last = p.url; prefs.save(); } std::string url = p.archive.empty() ? p.url : archiveUrl(p.archive, p.program, 0); player.open(url, p.archive.empty() ? p.from : 0, p.live, wish, prefs.subtitleLang(language));
    }
    void stop() { if (!playing) return; remember(); if (onLeft && !play.live) onLeft(SDL_GetTicks() - begun > 60000 || (length() > 0 && place() > length() * .9) || player.state() == Player::Ended); tell(Trakt::Stop); turn++; player.close(); playing = false; picture = nullptr; for (Layer* l : { &bar, &busy, &menu, &toast, &sub, &card }) l->hide(); asking = onCard = false; alone = 0; app.refresh(); }
    void key(Key k) {
        Uint32 now = SDL_GetTicks(); bool shown = (Sint32)(barUntil - now) > 0; changed = true;
        alone = 0; bool fromPicture = std::exchange(onPicture, false);
        if (muted) { muted = false; loud(); }                                                                          // somebody with the controller wants to hear it
        if (sleepAt && (Sint32)(sleepAt - now) < 60000) { sleepIn(0); return; }                                      // the last minute: any button keeps it on
        if (tracks) {
            if (ids[list.at].first == 5 && (k == Key::Left || k == Key::Right)) { online.offset += k == Key::Left ? -500 : 500; list.lines[list.at].text = offsetText(); return; }
            if (k == Key::Back || k == Key::Categories || k == Key::Settings || k == Key::Left) { tracks = false; return; }
            int d = k == Key::Down ? 1 : k == Key::Up ? -1 : 0, n = (int)list.lines.size();
            for (int i = list.at + d; d && i >= 0 && i < n; i += d) if (!list.lines[i].head) { list.at = i; break; }
            if (k == Key::Ok) pick();
            return;
        }
        if (onCard && !fromPicture) {
            if (k == Key::Ok) { answer(cardAt); return; }
            if (k == Key::Back) { answer(1); return; }
            if (k == Key::Left || k == Key::Right) { int to = k == Key::Right; if (asking || cardAt != to) { cardAt = to; return; } }
        }
        if (asking) return;
        if (!shown && player.state() != Player::Paused) onTracks = false;
        if (onTracks) {                                                                                                 // on the button "Sound and subtitles"
            if (k == Key::Ok) { onTracks = false; openTracks(); return; }
            onTracks = false; barUntil = now + 5000; if (k == Key::Back || k == Key::Down || (play.live && k == Key::Left)) return;
        } else if (!failed && k == (play.live ? Key::Right : Key::Up)) { onTracks = true; barUntil = now + 5000; return; }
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
        if (step && length() > 0) {
            if (jump < 0) { jump = place(); presses = 0; }
            if (++presses > 8 && std::abs(step) == 10) step *= presses > 25 ? 6 : 3;                             // held down: faster
            jump = std::clamp(jump + step, 0.0, length() - 5); jumpAt = now + 450;
        }
    }
    /** The pointer. Returns false when it is on nothing special. */
    void point(float x, float y, bool click) {
        Uint32 now = SDL_GetTicks(); bool shown = (Sint32)(barUntil - now) > 500; changed = true;
        if (tracks) {
            int n = (int)list.lines.size(), i = list.first + (int)std::floor((y - 130) / 64); bool in = x >= 1280 && x < 1880 && y >= 130 && i >= 0 && i < std::min(n, list.first + OsdMenu::SHOWN);
            if (in && !list.lines[i].head) { list.at = i; if (click) { if (ids[i].first == 5) key(x < 1580 ? Key::Left : Key::Right); else pick(); } } else if (click && !in) tracks = false;
            return;
        }
        if (onCard && x >= 1204 && x < 1836 && y >= cardTop + 176 && y < cardTop + 236) { cardAt = x >= 1527; if (click) { alone = 0; answer(cardAt); } return; }
        if (asking) return;
        barUntil = now + 4000; if (!click) return;
        bool vod = length() > 0; float ty = vod ? 120.f : 140.f;
        if (failed) { key(Key::Ok); return; }
        if (shown && x >= 1280 && x < 1660 && y >= 780 + ty - 42 && y < 780 + ty + 14) { openTracks(); return; }
        if (shown && vod && x >= 240 && x < 1680 && y >= 970 && y < 1035) { jump = std::clamp((x - 250) / 1420., 0., 1.) * (length() - 5); jumpAt = now; return; }
        if (vod) { onPicture = true; key(Key::Ok); }                                                                    // not for the card
    }
    /** Puts the picture together. False: nothing new to show. */
    bool draw(uint32_t* out, int pitch) {
        Uint32 now = SDL_GetTicks();
        if (jump >= 0 && (Sint32)(now - jumpAt) >= 0) commit();
        if (auto p = player.next()) { if (!picture) LOG("first picture after %u ms, %s", now - begun, player.about().c_str()); picture = p; changed = true; }
        auto st = player.state(); double pos = place(), dur = length();
        if (sleepAt) { int left = (int)(sleepAt - now); if (left <= 0) { sleepIn(0); LOG("sleep timer"); stop(); return false; } if (left < 60000) loud((float)left / 60000); }
        if (st == Player::Failed && !failed) { failed = true; changed = true; }
        if (st == Player::Ended && !play.archive.empty()) { stop(); return false; }
        if (st == Player::Ended && !asking) {
            finish(dur > 0 ? dur : 1); Play p;
            if (!play.series.empty() && prefs.goOn && alone >= Moments::ASK_AFTER && app.afterThis(p)) { LOG("still watching?"); tell(Trakt::Stop); asking = true; askedAt = now; cardAt = 0; player.close(); changed = true; }
            else if (prefs.goOn && app.nextEpisode(p)) { int n = alone + 1; start(p, lang, true); alone = n; return false; } else { player.close(); stop(); return false; }
        }
        if (asking && now - askedAt > 5 * 60000) { stop(); return false; }
        if (now - saved > 15000 && st == Player::Playing) remember();
#ifdef __PROSPERO__
        if (now - tick > 20000) { tick = now; if (st == Player::Playing) sceSystemServicePowerTick(); }         // no screen saver while watching
#endif
        if (dur > 0 && st != Player::Failed) { lastPos = pos; lastDur = dur; }
        if (st == Player::Playing) tell(Trakt::Start); else if (st == Player::Paused) tell(Trakt::Pause);
        if (!askedOnline && picture && (Sint32)(now - onlineAt) > 0) { askedOnline = true; if (!play.live && wish.subtitle.empty() && !osKey.empty() && player.subtitleTrack() < 0 && audioLang() != prefs.subtitleLang(lang)) search(true); }
        bool nl = lang == "nl", wait = !failed && !asking && (st == Player::Opening || st == Player::Buffering) && now - lastPlaying > 500; if (st == Player::Playing || st == Player::Paused) lastPlaying = now;
        Osd o; o.lang = lang; o.title = play.title; o.sub = play.sub; o.live = play.live; o.dur = dur; o.pos = jump >= 0 ? jump : pos; o.paused = st == Player::Paused; o.busy = wait; o.tracks = L5("Geluid en ondertitels", "Sound and subtitles", "Ton und Untertitel", "Son et sous-titres", "Sonido y subtítulos"); o.spin = (int)(now / 90 % 12);
        std::time_t t = std::time(nullptr); std::tm l{}; localtime_r(&t, &l); char c[8]; std::snprintf(c, sizeof c, "%02d:%02d", (l.tm_hour + prefs.hours + 24) % 24, l.tm_min); if (prefs.clock) o.clock = c;
        if (!play.logo.empty()) o.logo = pictures.get(play.logo);
        if (play.live) { Program a, b; if (app.playing(play.url, a, b)) { o.sub = hm(a.start) + " – " + hm(a.end) + "  " + a.title + (b.title.empty() ? "" : "   ·   " + hm(b.start) + "  " + b.title); o.on = (float)(std::time(nullptr) - a.start) / (float)(a.end - a.start); } }
        int asleep = sleepAt ? (int)(sleepAt - now) / 1000 : 9999;
        if (failed) { int h = player.httpStatus(); o.message = nl ? (play.live ? "Deze zender doet het nu niet" : "Afspelen lukt nu niet") : (play.live ? "This channel does not work right now" : "This does not play right now"); if (h) o.message += " (" + std::to_string(h) + ")"; }
        else if (asleep < 60) o.message = L5("Slaaptimer: nog ", "Sleep timer: ", "Einschlafen in ", "Veille dans ", "Se apaga en ") + std::to_string(asleep) + " s" + L5(". Druk op een knop om door te kijken", ". Press a button to keep watching", ". Taste drücken, um weiterzusehen", ". Appuie sur un bouton pour continuer", ". Pulsa un botón para seguir");
        if (onTracks && !tracks && (Sint32)(barUntil - now) <= 0 && !o.paused) onTracks = false;
        o.onTracks = onTracks; bool showBar = !asking && ((Sint32)(barUntil - now) > 0 || o.paused || jump >= 0 || failed || !picture);
        drawCard(now, pos, dur, showBar, st == Player::Playing || st == Player::Paused || st == Player::Buffering, asleep < 60);
        if (showBar) changed |= bar.update(o.title + "|" + o.sub + "|" + o.clock + "|" + timeText(o.pos) + "|" + timeText(o.dur) + (o.paused ? "p" : "") + (o.logo ? "l" : "") + (o.onTracks ? "t" : "") + std::to_string((int)(o.on * 200)), [&](Canvas& v) { drawBar(v, o); }); else changed |= bar.hide();
        if (wait || !o.message.empty()) changed |= busy.update(o.message + std::to_string(wait ? o.spin : -1), [&](Canvas& v) { drawBusy(v, o); }); else changed |= busy.hide();
        if (tracks) { list.show(); std::string k = std::to_string(list.at) + "/" + std::to_string(list.first); for (auto& x : list.lines) k += "|" + x.text + (x.on ? "*" : ""); changed |= menu.update(k, [&](Canvas& v) { drawTracks(v, list); }); } else changed |= menu.hide();
        std::string text = player.subtitleText(); if (online.file) { auto* cue = cueAt(online.cues, (int)(pos * 1000) - online.offset); text = cue ? cue->text : ""; } if (text.empty()) changed |= sub.hide(); else changed |= sub.update(text + (prefs.box ? "#" : "") + std::to_string(prefs.size), [&](Canvas& v) { drawSubtitle(v, text, Prefs::SIZES[prefs.size], prefs.box); });
        if (!said.empty() && (Sint32)(saidUntil - now) > 0) changed |= toast.update(said, [&](Canvas& v) { drawToast(v, said); }); else { said.clear(); changed |= toast.hide(); }
        auto images = player.subtitleImages(); if (images != shownImages) { shownImages = images; changed = true; }
        if (!changed) return false;
        changed = false;
        for (int y = 0; y < 1080; y++) if (picture) std::memcpy(out + (size_t)y * pitch, picture->px.data() + (size_t)y * 1920, 1920 * 4); else std::fill_n(out + (size_t)y * pitch, 1920, 0xFF000000u);
        for (auto& i : images) overlay(out, pitch, blueFirst, i->px.data(), i->x, i->y, i->w, i->h);
        sub.move(showBar && !play.live ? 460 : showBar ? 480 : 720); sub.over(out, pitch, blueFirst); bar.over(out, pitch, blueFirst); card.over(out, pitch, blueFirst); busy.over(out, pitch, blueFirst); menu.over(out, pitch, blueFirst); toast.over(out, pitch, blueFirst); if (pointer) pointer->over(out, pitch, blueFirst);
        return true;
    }
private:
    static long long clock() { return (long long)std::time(nullptr); }
    std::string hm(long long t) const { std::time_t n = (std::time_t)t + prefs.hours * 3600; std::tm l{}; localtime_r(&n, &l); char b[8]; std::snprintf(b, sizeof b, "%02d:%02d", l.tm_hour, l.tm_min); return b; }
    void finish(double d) { app.history.setPosition(play.id, d, d, clock()); follow(); save(); lastPos = lastDur; }
    /** What is chosen on the card: 0 go on, 1 stay (or stop, when it asks). */
    void answer(int i) {
        if (i == 0) { Play p; if (!asking) onByHand(); if (app.nextEpisode(p)) start(p, lang, true); else stop(); return; }
        if (asking) { stop(); return; }
        if (!seenCredits && moments.learned(play.series)) { moments.forget(play.series); writeFile(folder() + "/next.json", moments.save()); }       // too early for this series
        noCard = true;
    }
    void drawCard(Uint32, double pos, double dur, bool low, bool runs, bool busyWithSleep) {
        Play n; double left = dur - pos, lead = std::max(seenCredits, moments.lead(play.series, dur)); bool was = onCard; const Uint32 t = SDL_GetTicks();
        // the last part of an episode: once a second, are the credits there?
        if (picture && runs && !asking && !noCard && seenCredits <= 0 && !play.live && !play.series.empty() && dur > 0 && left > lead && left <= std::min(480.0, dur / 5) && t - lookedAt >= 1000 && std::abs(left - lookedLeft) >= .4) {
            if (std::abs(left - lookedLeft) > 6) credits.reset();
            lookedAt = t; lookedLeft = left; if (credits.look(Credits::grey(picture->px.data()))) { seenCredits = lead = left; LOG("credits seen, %d s before the end", (int)left); }
        }
        onCard = asking || (runs && !noCard && !play.live && play.archive.empty() && !play.series.empty() && dur > 0 && left > 0 && left <= lead && jump < 0 && !tracks && !failed && !busyWithSleep); if (onCard) onCard = app.afterThis(n);
        if (!onCard) { changed |= card.hide(); return; }
        if (!was && !asking) cardAt = 0;
        int s = (int)std::ceil(left); NextCard c; c.number = n.sub; c.title = n.title; c.at = cardAt; if (!n.logo.empty()) c.picture = pictures.get(n.logo); c.done = asking || !prefs.goOn ? 0 : (float)std::clamp(1 - left / lead, 0.0, 1.0);
        c.when = asking ? L5("Kijk je nog?", "Are you still watching?", "Schaust du noch?", "Tu regardes toujours ?", "¿Sigues viendo?") : !prefs.goOn ? L5("Volgende aflevering", "Next episode", "Nächste Folge", "Épisode suivant", "Siguiente episodio")
            : L5("Volgende aflevering over ", "Next episode in ", "Nächste Folge in ", "Épisode suivant dans ", "Siguiente episodio en ") + (s < 60 ? std::to_string(s) + " s" : timeText(s));
        c.yes = asking ? L5("Verder kijken", "Keep watching", "Weiterschauen", "Continuer", "Seguir viendo") : L5("Nu afspelen", "Play now", "Jetzt abspielen", "Lire maintenant", "Ver ahora");
        c.no = asking ? L5("Stoppen", "Stop", "Beenden", "Arrêter", "Parar") : L5("Aftiteling kijken", "Watch credits", "Abspann ansehen", "Voir le générique", "Ver créditos");
        int top = low ? 540 : 760; if (top != cardTop) { cardTop = top; card.move(top); changed = true; }
        changed |= card.update(c.when + "|" + c.title + "|" + c.number + (c.picture ? "p" : "") + std::to_string(c.at) + "|" + std::to_string((int)(c.done * 314)), [&](Canvas& v) { drawNext(v, c); });
    }
    void commit() {
        if (!play.archive.empty()) { shift = std::floor(jump / 60) * 60; player.open(archiveUrl(play.archive, play.program, (int)(shift / 60)), 0, false, wish, prefs.subtitleLang(lang)); jump = -1; barUntil = SDL_GetTicks() + 3000; return; }       // the server cuts it per minute
        player.seek(jump); if (player.state() == Player::Paused) player.pause(false); jump = -1; barUntil = SDL_GetTicks() + 3000; }
    void save() { writeFile(folder() + "/history.json", app.history.save()); }
    void remember() { saved = SDL_GetTicks(); auto st = player.state(); double d = player.duration(); if (play.live || !play.archive.empty() || d <= 0 || (st != Player::Playing && st != Player::Paused && st != Player::Buffering)) return; app.history.setPosition(play.id, player.position(), d, clock()); follow(); save(); }
    void follow() { if (!play.series.empty()) app.history.follow(play.series, clock()); }
    /** Trakt: every change once. */
    void tell(Trakt::Action a) {
        if (!scrobble || play.live || !play.archive.empty() || play.name.empty() || told == (int)a || (told < 0 && a != Trakt::Start) || told == (int)Trakt::Stop) return;
        if (lastDur <= 0) return;
        told = (int)a; Title t = cleanTitle(play.name, play.year); t.season = play.season; t.episode = play.number; scrobble(a, t, lastPos / lastDur * 100);
    }
    std::string audioLang() const { for (auto& t : player.audioTracks()) if (t.index == player.audioTrack()) return t.lang; return ""; }
    std::string offsetText() const { char b[32]; std::snprintf(b, sizeof b, "%+.1f s", online.offset / 1000.0); return L5("Gelijkzetten", "Timing", "Versatz", "Décalage", "Ajuste") + "  " + b; }
    void search(bool use) {
        if (online.busy || osKey.empty()) return;
        online.busy = true; online.error.clear(); online.lang = prefs.subtitleLang(lang); Title t = cleanTitle(play.name, play.year); t.season = play.season; t.episode = play.number; int mine = turn; std::string l = online.lang == "pt" ? "pt-br" : online.lang == "zh" ? "zh-cn" : online.lang;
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
        auto a = player.audioTracks(), s = player.subtitleTracks(); int as = player.audioTrack(), ss = online.file ? -2 : player.subtitleTrack(); int was = tracks ? list.at : -1; if (!tracks) allOf[0] = allOf[1] = false; list = {}; ids.clear();
        auto add = [&](std::string t, bool head, bool on, int kind, int id) { list.lines.push_back({ std::move(t), head, on }); ids.push_back({ kind, id }); };
        auto name = [&](const Track& t, int n) { std::string l = languageName(t.lang); if (l.empty()) l = L5("Spoor ", "Track ", "Spur ", "Piste ", "Pista ") + std::to_string(n); return t.name.empty() || t.name == l ? l : l + " · " + t.name; };
        Play after; if (!play.live && !play.series.empty() && app.afterThis(after)) add(L5("Volgende aflevering", "Next episode", "Nächste Folge", "Épisode suivant", "Siguiente episodio"), false, false, 9, 0);
        int top = (int)list.lines.size(); add(L5("Geluid", "Sound", "Ton", "Son", "Sonido"), true, false, 0, 0); 
        // files with dozens of languages: the ones for you first, the rest behind "More"
        auto tracksOf = [&](const std::vector<Track>& l, int now, const std::string& own, int kind) {
            std::vector<std::pair<std::string, std::string>> x; int chosen = -1; for (auto& t : l) { if (t.index == now) chosen = (int)x.size(); x.push_back({ t.lang, t.name }); }
            auto order = trackOrder(x, chosen, own, lang); bool all = allOf[kind - 1] || order.size() <= 6; int shown = all ? (int)order.size() : 4;
            for (int i = 0; i < shown; i++) add(name(l[order[i]], order[i] + 1), false, l[order[i]].index == now, kind, l[order[i]].index);
            if (!all) add(L5("Meer", "More", "Mehr", "Plus", "Más") + " (" + std::to_string(order.size() - shown) + ")", false, false, 8, kind);
        };
        tracksOf(a, as, wish.audio.empty() ? lang : wish.audio, 1);
        add(L5("Ondertitels", "Subtitles", "Untertitel", "Sous-titres", "Subtítulos"), true, false, 0, 0); add(L5("Uit", "Off", "Aus", "Désactivés", "No"), false, ss == -1, 2, -1); tracksOf(s, ss, prefs.subtitleLang(lang), 2);
        if (!play.live && !osKey.empty()) {
            std::string l = languageName(prefs.subtitleLang(lang)); add("Online · " + l, true, false, 0, 0);
            for (int i = 0; i < (int)online.list.size(); i++) add(online.list[i].name.empty() ? l + " " + std::to_string(i + 1) : online.list[i].name, false, online.file == online.list[i].file, 4, i);
            if (online.busy) add(L5("Zoeken…", "Searching…", "Suche…", "Recherche…", "Buscando…"), false, false, 6, 0);
            else if (online.error == "limit") add(L5("Vandaag geen downloads meer", "No more downloads today", "Heute keine Downloads mehr", "Plus de téléchargements aujourd’hui", "No quedan descargas hoy"), false, false, 6, 0);
            else if (online.searched && online.list.empty()) add(L5("Niets gevonden", "Nothing found", "Nichts gefunden", "Rien trouvé", "Nada encontrado"), false, false, 3, 0);
            else if (!online.searched) add(L5("Online zoeken", "Search online", "Online suchen", "Chercher en ligne", "Buscar en línea"), false, false, 3, 0);
            if (online.file) add(offsetText(), false, false, 5, 0);
        }
        add(L5("Slaaptimer", "Sleep timer", "Schlaftimer", "Minuteur de veille", "Temporizador"), true, false, 0, 0); int left = sleepAt ? ((int)(sleepAt - SDL_GetTicks()) + 59999) / 60000 : 0; add(L5("Uit", "Off", "Aus", "Désactivé", "No"), false, !sleepAt, 7, 0); for (int n : { 15, 30, 45, 60, 90, 120 }) { bool on = sleepAt && left <= n && left > (n <= 60 ? n - 15 : n - 30); add(std::to_string(on ? left : n) + L5(" minuten", " minutes", " Minuten", " minutes", " minutos"), false, on, 7, n); }
        list.at = top + (a.empty() ? 2 : 1); for (int i = 0; i < (int)list.lines.size(); i++) if (list.lines[i].on) { list.at = i; break; }
        if (was >= 0) { was = std::min(was, (int)list.lines.size() - 1); if (!list.lines[was].head) list.at = was; }
        tracks = true; barUntil = SDL_GetTicks();
    }
    void pick() {
        auto [kind, id] = ids[list.at]; auto langOf = [&](const std::vector<Track>& l, int i) { for (auto& t : l) if (t.index == i) return t.lang; return std::string(); };
        if (kind == 9) { tracks = false; answer(0); return; }
        if (kind == 7) { sleepIn(id); openTracks(); return; }
        if (kind == 8) { allOf[id - 1] = true; openTracks(); return; }
        if (kind == 3) { search(true); openTracks(); return; }
        if (kind == 4) { wish.subtitle.clear(); take(id); return; }
        if (kind == 1) { wish.audio = langOf(player.audioTracks(), id); player.chooseAudio(id); } else if (kind == 2) { online.file = 0; online.cues.clear(); wish.subtitle = id < 0 ? "off" : langOf(player.subtitleTracks(), id); player.chooseSubtitle(id); } else return;
        { auto* c = choices.find(trackKey(play)); Choices::One o = c ? *c : Choices::One(); (kind == 1 ? o.audio : o.subtitle) = kind == 1 ? wish.audio : wish.subtitle == "off" ? "" : wish.subtitle; choices.set(trackKey(play), o); }
        for (int i = 0; i < (int)ids.size(); i++) if (ids[i].first == kind || (kind == 2 && ids[i].first == 4)) list.lines[i].on = i == list.at;
    }
    static std::string trackKey(const Play& p) { return p.live ? "c" + p.url : !p.series.empty() ? "s" + p.series : "m" + p.id; }
    Choices choices; Moments moments; Credits credits; double seenCredits = 0, lookedLeft = -1; Uint32 lookedAt = 0; bool onCard = false, noCard = false, asking = false, onPicture = false; int cardAt = 0, cardTop = 760, alone = 0; Uint32 askedAt = 0;       // alone: episodes in a row that nobody touched a button for
    struct Online { std::vector<FoundSubtitle> list; std::vector<Cue> cues; std::string lang, error; long long file = 0; int offset = 0; bool busy = false, searched = false; } online;
    Prefs& prefs; Later& later; Worker& web; int turn = 0, told = -1; double lastPos = 0, lastDur = 0; Uint32 onlineAt = 0, sleepAt = 0; bool askedOnline = true; double shift = 0;
    App& app; Pictures& pictures; bool blueFirst; Player player; Layer bar, busy, menu, toast, sub, card; std::string said; Uint32 saidUntil = 0; Player::Wish wish; Play play; std::string lang;
    std::shared_ptr<Picture> picture; std::vector<std::shared_ptr<SubtitleImage>> shownImages; OsdMenu list; std::vector<std::pair<int, int>> ids;
    bool playing = false, changed = false, tracks = false, failed = false, onTracks = false, allOf[2] = {}; double jump = -1; int presses = 0; Uint32 jumpAt = 0, barUntil = 0, saved = 0, begun = 0, tick = 0, lastPlaying = 0;
};

#include "platform/sdl/home-desk.inc"

#ifdef NATIVE_APP
extern "C" { extern size_t native_heap; extern int native_heap_kind; size_t sceKernelGetDirectMemorySize(void); void native_note(const char*); void native_stop(const char*); void native_tell(const char*); int native_console(unsigned char*); }
#define FAIL(...) do { char t[400]; std::snprintf(t, sizeof t, "Ultimate IPTV: " __VA_ARGS__); LOG("%s", t); native_stop(t); } while (0)
#define STEP(x) native_note(x "\n")
#else
#define STEP(x)
#define FAIL(...) LOG(__VA_ARGS__)
#endif
int main(int, char**) { STEP("main");
    mkdir(folder().c_str(), 0755);
    logFile = std::fopen((folder() + "/log.txt").c_str(), "w");
    LOG("Ultimate IPTV for PS5 " APP_VERSION);
#ifdef NATIVE_DEBUG
    std::thread([] { for (int k = 0; k < 3; k++) { SDL_Delay(k ? 9000 : 6000); std::string t = readFile(folder() + "/log.txt"); native_tell(t.substr(t.size() > 700 ? t.size() - 700 : 0).c_str()); } }).detach();
#endif
    secureGet = mediaGet;
    SDL_SetMainReady();
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_JOYSTICK | SDL_INIT_EVENTS)) { FAIL("SDL_Init: %s", SDL_GetError()); return 1; }
    SDL_Window* win = SDL_CreateWindow("Ultimate IPTV", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 1920, 1080, SDL_WINDOW_SHOWN);
    SDL_Surface* out = win ? SDL_GetWindowSurface(win) : nullptr;
    if (!out) { FAIL("picture: %s", SDL_GetError()); return 1; }
    LOG("picture %dx%d, driver %s, %d controller(s)", out->w, out->h, SDL_GetCurrentVideoDriver(), SDL_NumJoysticks());
#ifdef NATIVE_APP
    LOG("memory: %zu MB of %zu MB, kind %d; settings in %s", native_heap >> 20, sceKernelGetDirectMemorySize() >> 20, native_heap_kind, folder().c_str());
#endif
    SDL_ShowCursor(SDL_DISABLE);
    const Uint32 WAKE = SDL_RegisterEvents(1);
    auto wake = [&] { SDL_Event e{}; e.type = WAKE; SDL_PushEvent(&e); };
    Fonts fonts;
    for (auto& f : FONT_FILES) if (!fonts.add((Fonts::Weight)f.weight, std::string(f.begin, f.end))) { FAIL("font %d missing", f.weight); return 1; }

    bool dirty = true;
    std::mutex m;                                                             // everything below up to "threads"
    Account account = readAccount(), viaApi; std::string status; std::unique_ptr<Library> fresh, films; int job = 0; bool loadingFilms = false, freshDemo = false; std::atomic<bool> giveUp{ false };
    // Follows the console until somebody chooses a language in the settings. Up to 0.6.6 the app wrote down "nl" by itself, so that is not a choice.
    if (!account.langChosen && !account.lang.empty() && account.lang != "nl") account.langChosen = true;
    if (!account.langChosen) account.lang = systemLanguage();
    std::thread loader;
    Pictures pictures(WAKE);
    std::string message; Uint32 messageUntil = 0; bool libDemo = false;          // what is on the screen is the demo
    bool reload = true, renew = false; std::string epgAt; std::set<std::string> epgIds; std::unique_ptr<Xtream> xtream; std::optional<Play> wanted;
    Prefs prefs; prefs.load(); Later later; later.wake = wake; std::unique_ptr<Index> index, nextIndex;
    // Trakt lives on its own thread; the screens only see these
    bool traktLinked = false; std::string traktUser; Trakt::Watched seenThere; std::atomic<int> linking{ 0 };
    std::function<void(Series&)> markShow;
    auto web = std::make_unique<Worker>(), info = std::make_unique<Worker>(), guideWork = std::make_unique<Worker>(), phoneWork = std::make_unique<Worker>(), traktWork = std::make_unique<Worker>();
    std::unordered_map<std::string, TitleInfo> details; struct Want { std::string key; bool series = false, full = false; int index = 0; Uint32 at = 0; } want; bool asking = false; App* self = nullptr;
    struct Guide { Programs l; Uint32 at = 0; }; std::unordered_map<std::string, Guide> guides; std::deque<std::pair<std::string, std::string>> guideAsk; bool guideBusy = false; std::shared_ptr<std::map<std::string, Programs>> xmltv, nextXmltv;
    App app({ [&](const std::string& u) { return pictures.get(u); },
              [&](const Play& p) { wanted = p; },
              [&](Series& s) { std::string e; bool ok = xtream && xtream->loadEpisodes(s, e); if (!ok) { message = e; messageUntil = SDL_GetTicks() + 5000; } else if (markShow) markShow(s); return ok; },
              [&](bool series, int i, bool full) -> const TitleInfo* {                                          // asked while drawing; fetched when the focus stays there
                  auto& l = self->library(); std::string k = series ? "s:" + l.series[i].id : l.movies[i].id; auto d = details.find(k); if (d != details.end() && (!full || d->second.full)) return &d->second;
                  if (want.key != k || want.full != full) want = { k, series, full, i, SDL_GetTicks() + (full ? 0 : 350) }; return d == details.end() ? nullptr : &d->second; },
              [&](const std::string& u) { return pictures.wide(u); },
              [&](int i, bool all) -> const Programs* {                                                       // guide: fetched for what is on the screen, the last one asked first
                  auto& ch = self->library().live[i]; if (xmltv) { auto g = xmltv->find(lower(ch.epgId)); static const Programs none; return g != xmltv->end() ? &g->second : &none; }
                  std::string k = (all ? "a" : "s") + ch.url; auto g = guides.find(k); bool old = g == guides.end() || SDL_GetTicks() - g->second.at > (all ? 3600000u : 600000u);
                  if (old) { if (std::none_of(guideAsk.begin(), guideAsk.end(), [&](auto& x) { return x.first == k; }) && guideAsk.size() < 60) guideAsk.push_back({ k, ch.url }); }
                  if (g != guides.end()) return &g->second.l; auto f = guides.find((all ? "s" : "a") + ch.url); return f != guides.end() && !f->second.l.empty() ? &f->second.l : nullptr; },
              [] { std::time_t n = std::time(nullptr); std::tm l{}; localtime_r(&n, &l); long long off = (l.tm_hour * 60 + l.tm_min) - (long long)n / 60 % 1440; if (off > 840) off -= 1440; if (off < -720) off += 1440; return (long long)n + off * 60; },
              [] { return (long long)std::time(nullptr); } });
    self = &app; Image::other = mediaPicture; app.history.load(readFile(folder() + "/history.json"));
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
            Xtream x(a.server, a.user, a.pass, [&](const std::string& u, bool& ok) { auto r = kept(u, "series" + std::to_string(std::hash<std::string>{}(u) % 48), '{', false, [&](bool) { return httpGet(u, 32u << 20, 15, &web->stop); }); ok = r.ok(); return r.body; }); int n = 0;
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
    watching->scrobble = [&](Trakt::Action a, const Title& t, double p) { if (traktLinked && !libDemo) traktWork->post([&, a, t, p] { bool ok = trakt.scrobble(a, t, p); LOG("trakt: %s %.0f%% %s", a == Trakt::Start ? "start" : a == Trakt::Pause ? "pause" : "stop", p, ok ? "ok" : "not placed"); }); };
    if (traktLinked) syncTrakt();
    Uint32 synced = SDL_GetTicks();

    Trakt facts(TRAKT_ID, info->web(), [] { return (long long)std::time(nullptr); });                            // only on the thread "info"
    auto askDetails = [&] {
        if (want.key.empty() || asking || (Sint32)(SDL_GetTicks() - want.at) < 0) return;
        auto& l = app.library(); Want w = want; want = {}; if (w.index >= (int)(w.series ? l.series.size() : l.movies.size())) return;
        std::string raw = w.series ? l.series[w.index].id : l.movies[w.index].id; Title t = cleanTitle(w.series ? l.series[w.index].title : l.movies[w.index].title, w.series ? l.series[w.index].year : l.movies[w.index].year); t.season = w.series ? 1 : -1; TitleInfo have; if (auto d = details.find(w.key); d != details.end()) have = d->second; asking = true; if (details.size() > 600) details.clear();
        info->post([&, w, raw, t, have, a = viaApi, lang = account.lang]() mutable {
            TitleInfo d = have; auto show = [&](bool last) { later.post([&, d, w, last] { details[w.key] = d; if (last) asking = false; }); };
            if (d.plot.empty() && d.backdrop.empty() && a.xtream() && (w.series || raw.rfind("x:m", 0) == 0)) { Xtream x(a.server, a.user, a.pass, [&](const std::string& u, bool& ok) { auto r = httpGet(u, 32u << 20, 12, &info->stop); ok = r.ok(); return r.body; }); if (x.loadDetails(w.series, w.series ? raw : raw.substr(3), d) && w.full) show(false); }
            if (w.full || d.backdrop.empty()) facts.details(t, lang, d, !w.full); if (w.full) d.full = true;
            show(true); }); };

    auto askGuide = [&] {
        if (guideBusy || guideAsk.empty() || !viaApi.xtream()) { if (!viaApi.xtream()) guideAsk.clear(); return; }
        auto q = guideAsk.front(); guideAsk.pop_front(); guideBusy = true; if (guides.size() > 1500) guides.clear();
        guideWork->post([&, q, a = viaApi] { Xtream x(a.server, a.user, a.pass, [&](const std::string& u, bool& ok) { auto r = httpGet(u, 16u << 20, 10, &guideWork->stop); ok = r.ok(); return r.body; }); Programs l; x.loadGuide(q.second, q.first[0] == 'a', l); later.post([&, q, l] { guides[q.first] = { l, SDL_GetTicks() }; guideBusy = false; }); }); };

    // ---- favourites
    app.favorites = loadFavorites(readFile(folder() + "/favorites.json")); app.favoritesChanged(); bool favStored = !readFile(folder() + "/favorites.json").empty(), favBusy = false, favAgain = false; Uint32 favAt = SDL_GetTicks() + 20000; FavoriteState favState; favState.load(readFile(folder() + "/favorites-trakt.json"));
    auto saveFav = [&] { favStored = true; writeFile(folder() + "/favorites.json", saveFavorites(app.favorites)); };
    app.onFavorites = [&] { saveFav(); favAt = SDL_GetTicks() + 1500; if (!favAt) favAt = 1; favAgain = favBusy; };
    auto syncFav = [&] {
        favAt = SDL_GetTicks() + 15 * 60000; if (!traktLinked || favBusy || !index) return; favBusy = true;
        traktWork->post([&, l = app.favorites, st = favState, stored = favStored]() mutable { FavoriteChange c; bool ok = syncFavorites(trakt, l, stored, st, c); keepTrakt(); LOG("favourites with trakt: %s, %zu new here, %zu gone", ok ? "ok" : "no answer", c.find.size(), c.remove.size());
            later.post([&, st, c, ok] {
                favBusy = false; if (!ok) return; favState = st; auto& lib = app.library(); bool change = false;
                for (auto& id : c.remove) { auto i = std::find_if(app.favorites.begin(), app.favorites.end(), [&](auto& f) { return f.id == id; }); if (i != app.favorites.end()) { app.favorites.erase(i); change = true; } }
                if (index) for (auto& t : c.find) { auto& w = t.movie ? index->movies : index->series; auto i = w.find(titleKey(t.title)); if (i == w.end()) continue; int n = t.movie ? best(i->second, t.year, [&](int q) { return lib.movies[q].year; }, [&](int q) { return lib.movies[q].id; }, [&](int q) { return lib.movies[q].title; }) : best(i->second, t.year, [&](int q) { return lib.series[q].year; }, [&](int q) { return "show:" + lib.series[q].id; }, [&](int q) { return lib.series[q].title; }); if (n < 0) continue;
                    Favorite f = t.movie ? Favorite{ Favorite::Movie, lib.movies[n].id, lib.movies[n].title, lib.movies[n].year } : Favorite{ Favorite::Show, lib.series[n].id, lib.series[n].title, lib.series[n].year }; favState.ids[f.id] = t.id; favState.known.insert((t.movie ? "movie" : "show") + std::to_string(t.id)); if (!app.isFavorite(f.id)) { app.favorites.push_back(f); change = true; } }
                writeFile(folder() + "/favorites-trakt.json", favState.save()); if (change || !favStored) { saveFav(); app.favoritesChanged(); } if (c.full) { const std::string lang = account.lang; message = L5("Je favorietenlijst op Trakt is vol", "Your favourites list on Trakt is full", "Deine Favoritenliste bei Trakt ist voll", "Ta liste de favoris Trakt est pleine", "Tu lista de favoritos de Trakt está llena"); messageUntil = SDL_GetTicks() + 6000; }
                if (favAgain) { favAgain = false; favAt = SDL_GetTicks() + 1500; } }); }); };

    // ---- actors and reviews
    app.onPerson = [&](const std::string& id, const std::string& name) { info->post([&, id, name] { auto r = facts.roles(id); LOG("roles: %zu", r.size()); later.post([&, r, name] {
        if (!index) return; auto& lib = app.library(); std::vector<int> mv, sh; for (auto& t : r) { auto& w = t.movie ? index->movies : index->series; auto i = w.find(titleKey(t.title)); if (i == w.end()) continue; auto keepM = [&](int n) { return prefs.films.keep(t.movie ? lib.movies[n].group : lib.series[n].group); }; std::vector<int> l; for (int n : i->second) if (keepM(n)) l.push_back(n);
            int n = t.movie ? best(l, t.year, [&](int q) { return lib.movies[q].year; }, [&](int q) { return lib.movies[q].id; }, [&](int q) { return lib.movies[q].title; }) : best(l, t.year, [&](int q) { return lib.series[q].year; }, [&](int q) { return "show:" + lib.series[q].id; }, [&](int q) { return lib.series[q].title; }); auto& to = t.movie ? mv : sh; if (n >= 0 && std::find(to.begin(), to.end(), n) == to.end()) to.push_back(n); }
        app.showPerson(name, mv, sh); }); }); };
    app.onReviews = [&](bool series, int i) { auto& l = app.library(); Title t = cleanTitle(series ? l.series[i].title : l.movies[i].title, series ? l.series[i].year : l.movies[i].year); t.season = series ? 1 : -1; info->post([&, t] { auto r = facts.reviews(t); LOG("reviews: %zu", r.size()); later.post([&, r] { std::vector<App::Review> v; const std::string lang = account.lang; for (auto& x : r) v.push_back({ x.who, (x.spoiler ? L5("(Let op: verklapt iets) ", "(Spoiler) ", "(Achtung, Spoiler) ", "(Attention, spoiler) ", "(Ojo, spoiler) ") : "") + x.text, x.rating, x.likes }); app.setReviews(v); }); }); };
    watching->onLeft = [&](bool watched) { if (!libDemo || !watched || prefs.askedOwn) return; prefs.askedOwn = true; prefs.save(); app.askOwn(); };
    app.onForget = [&](const std::string&) { writeFile(folder() + "/history.json", app.history.save()); };

    // ---- Home Assistant
    HomeDesk home(app, *watching, prefs, later); bool askHome = false; std::string lastList;
    home.play = [&](const Play& p) { wanted = p; dirty = true; }; home.tell = [&](const std::string& t, int s) { if (watching->on()) watching->tellPerson(t, s); else { message = t; messageUntil = SDL_GetTicks() + (Uint32)s * 1000u; } };
    home.account = [&]() -> const Account& { return account; }; home.index = [&]() -> const Index* { return index.get(); }; home.trakt = [&] { return traktLinked; };

    // ---- settings
    static const std::vector<std::string> LANGS = { "nl", "en", "de", "fr", "es", "it", "pt", "pl", "tr", "ar", "ru", "uk", "sv", "da", "no", "fi", "ro", "hu", "cs", "el", "bg", "hr", "sr", "he", "ja", "ko", "zh" };
    static const std::vector<std::string> APP = { "nl", "en", "de", "fr", "es", "pt", "tr", "ar" };
    std::string setupAddress; License license; std::string deviceId; long long licenseAt = 0, paidAt = 0, noticeSeen = 0, noticeAt = 0; bool toldUpdate = false, askingPaid = false, askingNotice = false; Card noticeCard; auto nowMs = [] { return (long long)std::time(nullptr) * 1000; };
    license.load(readFile(folder() + "/license.json"));
    auto count = [&](size_t n) { std::string s = std::to_string(n); for (int i = (int)s.size() - 3; i > 0; i -= 3) s.insert((size_t)i, account.lang == "en" || account.lang == "ar" ? "," : account.lang == "fr" ? " " : "."); return s; };
    auto day = [&](long long ms) { std::time_t t = (std::time_t)(ms / 1000); std::tm l{}; localtime_r(&t, &l); char b[40]; std::snprintf(b, sizeof b, "%02d-%02d-%04d", l.tm_mday, l.tm_mon + 1, l.tm_year + 1900); return std::string(b); };
    auto euro = [&](std::string v) { if (account.lang != "en") std::replace(v.begin(), v.end(), '.', ','); return "€ " + v; };
    auto licenseText = [&] {
        const std::string lang = account.lang; long long n = nowMs(); switch (license.state(n)) {
            case License::Active: return license.tester ? L5("Tester: voor altijd gratis op deze PS5", "Tester: free forever on this PS5", "Tester: auf dieser PS5 für immer kostenlos", "Testeur : gratuit pour toujours sur cette PS5", "Tester: gratis para siempre en esta PS5") : license.paidUntil ? L5("Actief tot ", "Active until ", "Aktiv bis ", "Active jusqu’au ", "Activa hasta el ") + day(license.paidUntil) : L5("Geactiveerd, levenslang", "Activated, for life", "Aktiviert, lebenslang", "Activée à vie", "Activada de por vida");
            case License::Trial: if (license.waits && !license.free) return L5("3 dagen gratis, vanaf je eerste lijst", "3 days free, from your first playlist", "3 Tage kostenlos, ab deiner ersten Playlist", "3 jours gratuits, dès ta première liste", "3 días gratis, desde tu primera lista"); return license.free ? L5("Gratis testversie", "Free test version", "Kostenlose Testversion", "Version de test gratuite", "Versión de prueba gratuita") : L5("Gratis proef, nog ", "Free trial, days left: ", "Kostenlos testen, Tage übrig: ", "Essai gratuit, jours restants : ", "Prueba gratuita, días restantes: ") + std::to_string(license.daysLeft(n)) + (lang == "nl" ? " dagen" : "");
            case License::Expired: return license.ended == "plan" ? L5("Abonnement afgelopen", "Plan ended", "Abo abgelaufen", "Abonnement terminé", "Plan terminado") : L5("Proefperiode voorbij", "Trial ended", "Testphase vorbei", "Essai terminé", "Prueba terminada");
            default: return L5("Nog niet gecontroleerd", "Not checked yet", "Noch nicht geprüft", "Pas encore vérifiée", "Aún sin comprobar"); } };
    // what can be ticked: countries, and the groups themselves
    auto groupsOf = [&](bool live) { std::vector<std::pair<std::string, int>> v; std::unordered_map<std::string, size_t> at; auto add = [&](const std::string& g) { auto e = at.emplace(g, v.size()); if (e.second) v.push_back({ g, 0 }); v[e.first->second].second++; }; auto& l = app.library(); if (live) for (auto& c : l.live) add(c.group); else { for (auto& c : l.movies) add(c.group); for (auto& c : l.series) add(c.group); } return v; };
    auto chosen = [&](const GroupFilter& f) { const std::string lang = account.lang; std::string o; int n = 0; for (auto& w : f.want) if (++n <= 4) { std::string c = countryName(w, lang == "nl"); o += (o.empty() ? "" : ", ") + (w == "-" ? L5("Overig", "Other", "Sonstige", "Autres", "Otros") : c.empty() ? w : c); } return f.want.empty() ? L5("Alles", "All", "Alle", "Tout", "Todo") : n > 4 ? std::to_string(n) + L5(" gekozen", " chosen", " gewählt", " choisis", " elegidos") : o; };
    auto settings = [&] {
        const std::string lang = account.lang; auto yes = [&](bool b) { return b ? L5("Aan", "On", "An", "Activé", "Sí") : L5("Uit", "Off", "Aus", "Désactivé", "No"); }; auto& l = app.library(); using S = Setting; std::vector<Section> v(7);
        auto off = [&](const GroupFilter& f) { return f.hide.empty() ? L5("Alles aan", "All on", "Alle an", "Tout activé", "Todo activado") : std::to_string(f.hide.size()) + L5(" uit", " off", " aus", " désactivés", " desactivados"); };
        Section& p = v[0]; p.icon = 0; p.title = L5("Afspeellijst", "Playlist", "Playlist", "Liste", "Lista"); p.qr = setupAddress; p.qrText = setupAddress.empty() || setupAddress.rfind("https", 0) == 0 ? "" : setupAddress.substr(7);
        p.rows = { { "list", L5("Instellen met je telefoon", "Set up with your phone", "Mit dem Handy einrichten", "Configurer avec ton téléphone", "Configurar con tu móvil"), net(L5("Scan de QR-code en vul alles in op je telefoon. Je telefoon moet op hetzelfde netwerk zitten.", "Scan the QR code and fill in everything on your phone. Your phone has to be on the same network.", "QR-Code scannen und alles am Handy eingeben. Das Handy muss im selben Netzwerk sein.", "Scanne le QR code et remplis tout sur ton téléphone, connecté au même réseau.", "Escanea el código QR y rellena todo en tu móvil, en la misma red.")), S::Button },
            { "livefrom", L5("Live tv: landen", "Live TV: countries", "Live-TV: Länder", "TV en direct : pays", "TV en directo: países"), chosen(prefs.live) }, { "livegroups", L5("Live tv: groepen", "Live TV: groups", "Live-TV: Gruppen", "TV en direct : groupes", "TV en directo: grupos"), off(prefs.live) },
            { "filmfrom", L5("Films en series: landen", "Movies and series: countries", "Filme und Serien: Länder", "Films et séries : pays", "Películas y series: países"), chosen(prefs.films) }, { "filmgroups", L5("Films en series: groepen", "Movies and series: groups", "Filme und Serien: Gruppen", "Films et séries : groupes", "Películas y series: grupos"), off(prefs.films) },
            { "name", L5("Naam voor je aanbieder", "Name for your provider", "Name für deinen Anbieter", "Nom pour ton fournisseur", "Nombre para tu proveedor"), prefs.name < 0 ? L5("Automatisch", "Automatic", "Automatisch", "Automatique", "Automático") + " (" + Provider::shown(provider.worked()) + ")" : std::string(Provider::shown(prefs.name)), S::Cycle },
            { "backup", L5("Reserveadressen", "Spare addresses", "Ersatzadressen", "Adresses de secours", "Direcciones de reserva"), account.backup.empty() ? L5("Niet ingesteld", "Not set", "Nicht gesetzt", "Non renseignée", "Sin configurar") : L5("Ingesteld", "Set", "Gesetzt", "Renseignée", "Configurada") },
            { "reload", L5("Afspeellijst opnieuw laden", "Load the playlist again", "Playlist neu laden", "Recharger la liste", "Volver a cargar la lista"), "" } };
        if (!l.live.empty() || !l.movies.empty() || !l.series.empty()) p.status = count(l.live.size()) + L5(" zenders, ", " channels, ", " Sender, ", " chaînes, ", " canales, ") + count(l.movies.size()) + L5(" films en ", " movies and ", " Filme und ", " films et ", " películas y ") + count(l.series.size()) + L5(" series geladen", " series loaded", " Serien geladen", " séries chargés", " series cargadas");
        Section& w = v[1]; w.icon = 1; w.title = L5("Weergave", "Display", "Anzeige", "Affichage", "Pantalla"); char h[16]; std::snprintf(h, sizeof h, "%+d", prefs.hours);
        w.rows = { { "lang", L5("Taal van de app", "Language of the app", "Sprache der App", "Langue de l’app", "Idioma de la app"), languageName(lang), S::Cycle }, { "start", L5("Beginscherm", "Start screen", "Startbildschirm", "Écran d’accueil", "Pantalla de inicio"), prefs.startLast ? L5("Laatste zender", "Last channel", "Letzter Sender", "Dernière chaîne", "Último canal") : L5("Hoofdmenu", "Main menu", "Hauptmenü", "Menu principal", "Menú principal"), S::Cycle },
            { "clock", L5("Klok", "Clock", "Uhr", "Horloge", "Reloj"), yes(prefs.clock), S::Cycle }, { "hours", L5("Tijdverschil", "Time difference", "Zeitverschiebung", "Décalage horaire", "Diferencia horaria"), prefs.hours ? h + L5(" u", " h", " Std.", " h", " h") : L5("geen", "none", "keine", "aucun", "ninguna"), S::Cycle },
            { "goon", L5("Volgende aflevering vanzelf starten", "Start the next episode by itself", "Nächste Folge automatisch starten", "Lancer l’épisode suivant tout seul", "Iniciar solo el siguiente episodio"), yes(prefs.goOn), S::Cycle } };
        Section& s = v[2]; s.icon = 2; s.title = L5("Ondertitels", "Subtitles", "Untertitel", "Sous-titres", "Subtítulos");
        s.note = !watching->osKey.empty() ? L5("Zitten er geen ondertitels in de film, dan zoekt de app online bij OpenSubtitles.com.", "When a movie has no subtitles, the app looks for them on OpenSubtitles.com.", "Hat ein Film keine Untertitel, sucht die App online bei OpenSubtitles.com.", "Si un film n’a pas de sous-titres, l’app les cherche sur OpenSubtitles.com.", "Si una película no tiene subtítulos, la app los busca en OpenSubtitles.com.")
            : L5("De app gebruikt de ondertitels die in de film zitten. Online zoeken kan met een eigen sleutel van OpenSubtitles.com.", "The app uses the subtitles inside the movie. Searching online is possible with your own OpenSubtitles.com key.", "Die App nutzt die Untertitel im Film. Online suchen geht mit einem eigenen Schlüssel von OpenSubtitles.com.", "L’app utilise les sous-titres du film. La recherche en ligne est possible avec ta propre clé OpenSubtitles.com.", "La app usa los subtítulos de la película. Buscar en línea es posible con tu propia clave de OpenSubtitles.com.");
        s.rows = { { "sublang", L5("Taal", "Language", "Sprache", "Langue", "Idioma"), prefs.subtitle.empty() ? languageName(lang) : languageName(prefs.subtitle) }, { "auto", L5("Automatisch", "Automatic", "Automatisch", "Automatique", "Automático"), prefs.automatic ? L5("Bij elke film en aflevering", "With every movie and episode", "Bei jedem Film und jeder Folge", "Pour chaque film et épisode", "En cada película y episodio") : L5("Alleen met de knop", "Only with the button", "Nur mit der Taste", "Seulement avec le bouton", "Solo con el botón"), S::Cycle },
            { "size", L5("Grootte", "Size", "Größe", "Taille", "Tamaño"), prefs.size == 0 ? L5("Klein", "Small", "Klein", "Petite", "Pequeño") : prefs.size == 1 ? L5("Normaal", "Normal", "Normal", "Normale", "Normal") : L5("Groot", "Large", "Groß", "Grande", "Grande"), S::Cycle }, { "box", L5("Donker vlak achter de tekst", "Dark box behind the text", "Dunkler Kasten hinter dem Text", "Fond sombre derrière le texte", "Fondo oscuro detrás del texto"), yes(prefs.box), S::Cycle },
            { "audio", L5("Taal van het geluid", "Language of the sound", "Sprache des Tons", "Langue du son", "Idioma del sonido"), prefs.audio.empty() ? L5("Zoals in de film", "As in the movie", "Wie im Film", "Comme dans le film", "Como en la película") : languageName(prefs.audio) } };
        if (!*OPENSUBTITLES) s.rows.push_back({ "oskey", L5("OpenSubtitles-sleutel", "OpenSubtitles key", "OpenSubtitles-Schlüssel", "Clé OpenSubtitles", "Clave de OpenSubtitles"), account.osKey.empty() ? L5("Niet ingesteld", "Not set", "Nicht gesetzt", "Non renseignée", "Sin configurar") : L5("Ingesteld", "Set", "Gesetzt", "Renseignée", "Configurada") });
        Section& t = v[3]; t.icon = 3; t.title = "Trakt"; t.note = L5("Houdt bij wat je kijkt, ook op je andere apparaten.", "Keeps track of what you watch, on your other devices too.", "Merkt sich, was du schaust, auch auf anderen Geräten.", "Retient ce que tu regardes, aussi sur tes autres appareils.", "Recuerda lo que ves, también en tus otros dispositivos.");
        t.rows = { { "trakt", "Trakt: " + (traktLinked ? L5("gekoppeld als ", "linked as ", "verbunden als ", "associé à ", "vinculado como ") + (traktUser.empty() ? "Trakt" : traktUser) : L5("niet gekoppeld", "not linked", "nicht verbunden", "non associé", "sin vincular")), traktLinked ? L5("Kies dit om te ontkoppelen", "Choose this to unlink", "Auswählen, um zu trennen", "Choisis ceci pour dissocier", "Elige esto para desvincular") : L5("Koppel met een QR-code op je telefoon", "Link with a QR code on your phone", "Mit QR-Code am Handy verbinden", "Associe avec un QR code", "Vincula con un código QR"), S::Button } };
        if (traktLinked) t.rows.push_back({ "traktsync", L5("Nu bijwerken", "Update now", "Jetzt aktualisieren", "Mettre à jour", "Actualizar ahora"), "" });
        Section& o = v[4]; o.icon = 6; o.title = "Home Assistant"; o.note = L5("Start zenders en films vanuit Home Assistant en zie daar wat er speelt. Hiervoor is de add-on Ultimate IPTV nodig. Zonder werkt de app net zo goed.", "Start channels and movies from Home Assistant and see there what is on. This needs the Ultimate IPTV add-on. Without it the app works just as well.", "Starte Sender und Filme aus Home Assistant und sieh dort, was läuft. Dafür braucht es das Add-on Ultimate IPTV. Ohne funktioniert die App genauso gut.", "Lance des chaînes et des films depuis Home Assistant et vois ce qui passe. Il faut le module Ultimate IPTV. Sans lui, l’app marche tout aussi bien.", "Inicia canales y películas desde Home Assistant y mira qué se reproduce. Necesita el complemento Ultimate IPTV. Sin él, la app funciona igual de bien.");
        o.rows = { { "home", home.linked() ? "Home Assistant: " + (home.online() ? L5("verbonden", "connected", "verbunden", "connecté", "conectado") : L5("niet bereikbaar", "not reachable", "nicht erreichbar", "injoignable", "no disponible")) : L5("Koppelen met Home Assistant", "Link with Home Assistant", "Mit Home Assistant verbinden", "Associer Home Assistant", "Vincular con Home Assistant"), home.linked() ? L5("Kies dit om te ontkoppelen", "Choose this to unlink", "Auswählen, um zu trennen", "Choisis ceci pour dissocier", "Elige esto para desvincular") : L5("De app zoekt de add-on zelf op je netwerk", "The app looks for the add-on on your network by itself", "Die App sucht das Add-on selbst im Netzwerk", "L’app cherche le module sur ton réseau", "La app busca el complemento en tu red"), S::Button } };
        if (home.linked()) { o.rows.push_back({ "", L5("Naam in Home Assistant", "Name in Home Assistant", "Name in Home Assistant", "Nom dans Home Assistant", "Nombre en Home Assistant"), home.name(), S::Info }); o.rows.push_back({ "", L5("Adres", "Address", "Adresse", "Adresse", "Dirección"), home.shown(), S::Info }); }
        Section& k = v[5]; k.icon = 5; k.title = L5("Pincode", "PIN", "PIN", "Code PIN", "PIN"); k.note = L5("Verberg groepen achter een pincode. Ze staan dan nergens in de app, ook niet bij zoeken, tot je de code invult.", "Hide groups behind a PIN. They are nowhere in the app then, also not when searching, until you enter the code.", "Gruppen hinter einer PIN verstecken. Sie sind dann nirgends in der App zu sehen, bis der Code eingegeben wird.", "Cache des groupes derrière un code PIN. Ils n’apparaissent nulle part sans le code.", "Oculta grupos tras un PIN. No aparecen en la app hasta que lo introduzcas.");
        if (prefs.pin.empty()) k.rows = { { "pinset", L5("Pincode instellen", "Set a PIN", "PIN einrichten", "Définir un code PIN", "Configurar un PIN"), L5("Groepen voor volwassenen worden dan meteen beveiligd", "Groups for adults are protected at once", "Gruppen für Erwachsene werden sofort geschützt", "Les groupes pour adultes sont protégés aussitôt", "Los grupos para adultos quedan protegidos"), S::Button } };
        else { bool open = prefs.live.open; auto some = [&](const GroupFilter& f) { return f.lock.size() == 1 ? L5("1 groep", "1 group", "1 Gruppe", "1 groupe", "1 grupo") : std::to_string(f.lock.size()) + L5(" groepen", " groups", " Gruppen", " groupes", " grupos"); }; k.rows = { { "pinopen", open ? L5("Nu weer verbergen", "Hide again now", "Jetzt wieder verstecken", "Cacher à nouveau", "Volver a ocultar") : L5("Tonen tot de app sluit", "Show until the app closes", "Anzeigen, bis die App schließt", "Afficher jusqu’à la fermeture", "Mostrar hasta cerrar la app"), open ? L5("De beveiligde groepen zijn nu te zien", "The protected groups are visible now", "Die geschützten Gruppen sind jetzt sichtbar", "Les groupes protégés sont visibles", "Los grupos protegidos están visibles") : L5("Vraagt om je pincode", "Asks for your PIN", "Fragt nach der PIN", "Demande le code PIN", "Pide el PIN"), S::Button }, { "pinlive", L5("Beveiligd bij live tv", "Protected in live TV", "Geschützt bei Live-TV", "Protégés en direct", "Protegidos en directo"), some(prefs.live) }, { "pinfilms", L5("Beveiligd bij films en series", "Protected in movies and series", "Geschützt bei Filmen und Serien", "Protégés dans films et séries", "Protegidos en películas y series"), some(prefs.films) }, { "pinoff", L5("Pincode uitzetten", "Turn the PIN off", "PIN ausschalten", "Désactiver le code PIN", "Quitar el PIN"), "" } }; }
        Section& a = v[6]; a.icon = 4; a.title = L5("Over", "About", "Über", "À propos", "Acerca de"); a.note = L5("Mediaspeler voor je eigen afspeellijst. Verkoopt geen zenders, films of abonnementen: je koppelt je eigen bronnen.", "Media player for your own playlist. Sells no channels, movies or subscriptions: you connect your own sources.", "Mediaplayer für deine eigene Playlist. Verkauft keine Sender, Filme oder Abos.", "Lecteur multimédia pour ta propre liste. Ne vend ni chaînes, ni films, ni abonnements.", "Reproductor para tu propia lista. No vende canales, películas ni suscripciones.");
        a.rows = { { "license", L5("Licentie: ", "Licence: ", "Lizenz: ", "Licence : ", "Licencia: ") + licenseText(), license.code.empty() ? L5("Kies dit om opnieuw te controleren", "Choose this to check again", "Auswählen, um erneut zu prüfen", "Choisis ceci pour vérifier", "Elige esto para comprobar") : L5("Activatiecode ", "Activation code ", "Aktivierungscode ", "Code d’activation ", "Código de activación ") + license.code, S::Button } };
        a.rows.push_back({ "getapps", L5("Download voor Android en Windows", "Download for Android and Windows", "Download für Android und Windows", "Télécharger pour Android et Windows", "Descargar para Android y Windows"), L5("Scan de QR-code met je telefoon.", "Scan the QR code with your phone.", "Scanne den QR-Code mit dem Handy.", "Scanne le QR code avec ton téléphone.", "Escanea el código QR con el móvil."), S::Button });
        a.rows.push_back({ "discord", L5("Praat mee op Discord", "Join us on Discord", "Rede mit auf Discord", "Rejoins-nous sur Discord", "Únete en Discord"), L5("Vragen, ideeën en nieuws. Scan de QR-code met je telefoon.", "Questions, ideas and news. Scan the QR code with your phone.", "Fragen, Ideen und Neues. Scanne den QR-Code mit dem Handy.", "Questions, idées et nouveautés. Scanne le QR code avec ton téléphone.", "Preguntas, ideas y novedades. Escanea el código QR con el móvil."), S::Button });
        std::string soon = L5("binnenkort", "coming soon", "bald", "bientôt", "próximamente"), only = L5("alleen via ", "only from ", "nur über ", "uniquement sur ", "solo en ") + "ultimateiptvapp.com"; auto also = [&](const char* n) { return L5("Ook voor ", "Also for ", "Auch für ", "Aussi pour ", "También para ") + n; };
        for (auto& x : std::vector<std::pair<std::string, std::string>>{ { also("Android"), only }, { also("Windows"), only }, { also("LG"), soon }, { also("Samsung"), soon },
            { L5("Website en support", "Website and support", "Website und Support", "Site et assistance", "Web y soporte"), "ultimateiptvapp.com" }, { L5("Versie", "Version", "Version", "Version", "Versión"), laterVersion(license.latest, APP_VERSION) ? APP_VERSION " · " + license.latest + L5(" is beschikbaar", " is available", " ist verfügbar", " est disponible", " está disponible") : std::string(APP_VERSION) } }) a.rows.push_back({ "", x.first, x.second, S::Info });
        app.setSettings(v); };
    auto showLicense = [&] {
        const std::string lang = account.lang; auto st = license.state(nowMs()); Card c; c.on = true; c.code = license.code; c.qr = license.url; std::string buy = license.price6.empty() ? "" : "\n" + L5("6 maanden ", "6 months ", "6 Monate ", "6 mois ", "6 meses ") + euro(license.price6) + L5(", 1 jaar ", ", 1 year ", ", 1 Jahr ", ", 1 an ", ", 1 año ") + euro(license.price12) + L5(" of levenslang ", " or for life ", " oder lebenslang ", " ou à vie ", " o de por vida ") + euro(license.priceLife) + ".";
        if (st == License::Expired) { c.title = license.ended == "plan" ? L5("Je abonnement is afgelopen", "Your plan has ended", "Dein Abo ist abgelaufen", "Ton abonnement est terminé", "Tu plan ha terminado") : L5("Je gratis proef is voorbij", "Your free trial has ended", "Deine Testphase ist vorbei", "Ton essai est terminé", "Tu prueba ha terminado"); c.text = L5("Scan de QR-code en kies een abonnement voor deze PS5. Je betaalt één keer, niets verlengt automatisch.", "Scan the QR code and choose a plan for this PS5. You pay once, nothing renews by itself.", "QR-Code scannen und einen Tarif für diese PS5 wählen. Du zahlst einmal, nichts verlängert sich.", "Scanne le QR code et choisis une formule pour cette PS5. Tu paies une fois.", "Escanea el código QR y elige un plan para esta PS5. Pagas una sola vez.") + buy; c.status = L5("We wachten op je betaling…", "Waiting for your payment…", "Warten auf deine Zahlung…", "En attente du paiement…", "Esperando tu pago…"); return c; }
        c.title = licenseText(); c.text = st == License::Active ? L5("Deze PS5 is geactiveerd. Bedankt!", "This PS5 is activated. Thank you!", "Diese PS5 ist aktiviert. Danke!", "Cette PS5 est activée. Merci !", "Esta PS5 está activada. ¡Gracias!") : license.free ? L5("De app is nu een gratis testversie. Later wordt hij betaald; jij beslist dan zelf. Scan de QR-code voor de licentie van deze PS5.", "The app is a free test version now. Later it becomes paid; you decide then. Scan the QR code for the licence of this PS5.", "Die App ist jetzt eine kostenlose Testversion. Später wird sie kostenpflichtig; du entscheidest dann.", "L’app est une version de test gratuite. Plus tard elle deviendra payante ; tu décideras alors.", "La app es ahora una versión de prueba gratuita. Más adelante será de pago; tú decidirás.") : L5("Scan de QR-code om deze PS5 te activeren.", "Scan the QR code to activate this PS5.", "QR-Code scannen, um diese PS5 zu aktivieren.", "Scanne le QR code pour activer cette PS5.", "Escanea el código QR para activar esta PS5.") + buy; return c; };
    std::function<void()> seeLicense = [&] {                                                                      // main thread: after every answer
        const std::string lang = account.lang; auto st = license.state(nowMs()); bool shut = st == License::Expired; if (shut) { watching->stop(); app.setWall(showLicense()); } else app.setWall({});
        app.setLicenseText(st == License::Trial ? licenseText() : "", st == License::Trial ? (license.free ? L5("Later wordt de app betaald", "Later the app becomes paid", "Später wird die App kostenpflichtig", "Plus tard l’app deviendra payante", "Más adelante la app será de pago") : L5("Activeren op ultimateiptvapp.com", "Activate on ultimateiptvapp.com", "Aktivieren auf ultimateiptvapp.com", "Activer sur ultimateiptvapp.com", "Actívala en ultimateiptvapp.com")) + " · code " + license.code : ""); };
    bool listLoaded = false; long long trialAt = 0;
    auto checkLicense = [&] { licenseAt = nowMs(); web->post([&, l = license, id = deviceId, list = listLoaded, demo = account.demo && account.empty()]() mutable { auto a = web->web()(licenseRequest(l, id, APP_VERSION, list, demo)); bool ok = a.ok() && l.take(a.body, (long long)std::time(nullptr) * 1000); LOG("licence: %s", ok ? (l.status + (l.free ? ", free test" : l.tester ? ", tester" : "")).c_str() : ("no answer " + a.error).c_str()); later.post([&, l, ok, list] { if (ok) { if (list && !prefs.told) { prefs.told = true; prefs.save(); } license = l; writeFile(folder() + "/license.json", license.save()); } else licenseAt = nowMs() - 6 * 3600000 + 60000; seeLicense(); }); }); };
    app.onDemo = [&] { { std::lock_guard l(m); if (!account.empty()) return; account.demo = true; saveAccount(account); reload = true; } LOG("the demo"); licenseAt = 0; };      // licenseAt: tell the website, as a number of devices
    // Paying happens on the phone: ask every few seconds while the code is on the screen, every minute in the menus, now and then during a film.
    auto checkPaid = [&](long long now) {
        auto st = license.state(now); if (askingPaid || license.code.empty() || license.free || (st != License::Trial && st != License::Expired)) return;
        if (now - paidAt < (st == License::Expired || app.showsCard(license.code) ? 6000 : watching->on() ? 300000 : 60000)) return;
        askingPaid = true; paidAt = now;
        phoneWork->post([&, l = license, st]() mutable {
            auto a = phoneWork->web()(paidRequest(l)); bool ok = a.ok() && l.take(a.body, (long long)std::time(nullptr) * 1000);
            later.post([&, l, ok, st] {
                askingPaid = false; if (!ok || l.code != license.code) return;
                license.notice = l.notice; license.latest = l.latest; if (l.status == license.status && l.paidUntil == license.paidUntil && l.trialEnds == license.trialEnds) return;
                bool card = app.showsCard(license.code); license = l; writeFile(folder() + "/license.json", license.save()); seeLicense(); LOG("licence: %s, seen at once", l.status.c_str());
                if (license.state(nowMs()) == License::Active) { const std::string lang = account.lang; if (card) app.setCard(showLicense()); message = L5("Betaling ontvangen. Bedankt! Deze PS5 is geactiveerd.", "Payment received. Thank you! This PS5 is activated.", "Zahlung erhalten. Danke! Diese PS5 ist aktiviert.", "Paiement reçu. Merci ! Cette PS5 est activée.", "Pago recibido. ¡Gracias! Esta PS5 está activada."); messageUntil = SDL_GetTicks() + 8000; }
                wake(); }); }); };
    // Totals for the website: how long is watched on a day and whether Trakt is linked. Not kept with the console, and never what is watched.
    Usage usage; usage.load(readFile(folder() + "/usage.json")); long long useAt = 0, useAsk = 0, useKept = 0; bool telling = false;
    auto countUse = [&](long long now) {
        if (now - useAt < 1000 && now >= useAt) return;
        char today[24]; std::time_t t = (std::time_t)(now / 1000); std::tm l{}; localtime_r(&t, &l); std::strftime(today, sizeof today, "%Y-%m-%d", &l);
        usage.add(today, useAt && watching->running() ? (double)(now - useAt) / 1000 : 0, traktLinked); useAt = now;
        if (now - useKept > 60000) { useKept = now; writeFile(folder() + "/usage.json", usage.save()); }
        int step = usage.step(traktLinked); if (step < 0 || telling || !listLoaded || (now >= useAsk && now - useAsk < 60000 && useAsk)) return;
        telling = true; phoneWork->post([&, step, id = deviceId, linked = step == 5 || usage.trakt, day = usage.day] {
            auto a = phoneWork->web()(useRequest(id, step, linked));
            later.post([&, step, day, ok = a.ok()] { telling = false; useAsk = ok ? 0 : nowMs(); if (ok && usage.day == day) { usage.told(step); writeFile(folder() + "/usage.json", usage.save()); } }); });
    };
    // A message from the maker (support, not advertising): fetched once, shown in the menus, never over a film.
    auto askNotice = [&](long long now) {                                                                         // true: there is something to show
        if (noticeCard.on && !watching->on() && !app.hasLetter()) { app.setLetter(noticeCard); noticeCard = {}; return true; }
        if (askingNotice || !license.notice || license.notice == noticeSeen || now - noticeAt < 60000) return false;
        askingNotice = true; noticeAt = now;
        phoneWork->post([&, id = deviceId] {
            auto a = phoneWork->web()(noticeRequest(id)); Json j; bool ok = a.ok() && Json::parse(a.body, j) && j.num("id") && !j.str("text").empty();
            later.post([&, ok, at = ok ? j.num("id") : 0, text = ok ? j.str("text") : ""] {
                askingNotice = false; if (!ok) return; const std::string lang = account.lang; license.notice = noticeSeen = at; LOG("a message from the maker");
                noticeCard = {}; noticeCard.on = true; noticeCard.title = L5("Bericht van Ultimate IPTV", "Message from Ultimate IPTV", "Nachricht von Ultimate IPTV", "Message d’Ultimate IPTV", "Mensaje de Ultimate IPTV"); noticeCard.text = text;
                noticeCard.status = L5("Sluiten", "Close", "Schließen", "Fermer", "Cerrar"); wake(); }); });
        return false; };
    app.onLetterClosed = [&] { if (noticeSeen) phoneWork->post([&, id = deviceId, at = noticeSeen] { phoneWork->web()(noticeRequest(id, at)); }); };
    app.onWallCheck = [&] { checkLicense(); };
    {                                                                                                             // the same PS5 keeps the same licence, also after installing again
        deviceId = trim(readFile(folder() + "/device"));
        if (deviceId.size() < 12) { std::string raw(16, 0);
#ifdef __PROSPERO__
#ifdef NATIVE_APP
            bool ok = native_console((unsigned char*)raw.data()) != 0;
#else
            bool ok = sceKernelGetOpenPsIdForSystem(raw.data()) == 0 && raw != std::string(16, 0);
#endif
            LOG("number of the console: %s", ok ? "yes" : "not available");
#else
            bool ok = false;
#endif
            if (ok) raw = "ultimateiptv|" + raw; else if (FILE* f = std::fopen("/dev/urandom", "rb")) { raw.resize(32); ok = std::fread(raw.data(), 1, 32, f) == 32; std::fclose(f); }
            if (ok) { deviceId = "ps5-" + base64url(sha256(raw)).substr(0, 32); writeFile(folder() + "/device", deviceId); } }
    }
    bool licensed =
#ifdef __PROSPERO__
        true;
#else
        std::getenv("ULTIMATEIPTV_WEB");                                                                          // trying out on a PC: not in the real list
#endif
    seeLicense(); if (licensed) checkLicense();
    std::vector<std::string> pickCodes; std::vector<std::string> pickNames;
    auto applyFilter = [&] { app.setFilter(prefs.live, prefs.films); app.setClock(prefs.clock, prefs.hours); };
    applyFilter();
    auto pickCountries = [&](bool live) {
        const std::string lang = account.lang; std::unordered_map<std::string, int> n; for (auto& g : groupsOf(live)) { std::string c = groupCode(g.first); n[c.empty() ? "-" : c]++; } auto& f = live ? prefs.live : prefs.films;
        std::vector<std::pair<std::string, int>> l(n.begin(), n.end()); std::string own = lang == "en" ? "UK" : lang == "nl" ? "NL" : lang == "de" ? "DE" : lang == "fr" ? "FR" : lang == "pt" ? "BR" : lang == "tr" ? "TR" : lang == "ar" ? "AR" : "ES"; auto rank = [&](const std::string& c) { return f.want.count(c) ? 0 : c == own ? 1 : c == "BE" && lang == "nl" ? 2 : c == "ALL" ? 3 : c == "-" ? 9 : 5; };
        std::sort(l.begin(), l.end(), [&](auto& a, auto& b) { int x = rank(a.first), y = rank(b.first); return x != y ? x < y : a.second != b.second ? a.second > b.second : a.first < b.first; });
        pickCodes = { "" }; std::vector<std::string> names{ L5("Alles tonen", "Show all", "Alle anzeigen", "Tout afficher", "Mostrar todo") }; std::vector<bool> on{ f.want.empty() };
        for (auto& [c, k] : l) { std::string x = countryName(c, lang == "nl"); names.push_back((c == "-" ? L5("Overig, zonder land", "Other, without a country", "Sonstige, ohne Land", "Autres, sans pays", "Otros, sin país") : x.empty() ? c : x + "  (" + c + ")") + "  ·  " + std::to_string(k) + (k == 1 ? L5(" groep", " group", " Gruppe", " groupe", " grupo") : L5(" groepen", " groups", " Gruppen", " groupes", " grupos"))); pickCodes.push_back(c); on.push_back(f.want.count(c)); }
        app.choose(live ? "livefrom" : "filmfrom", live ? L5("Live tv: welke landen?", "Live TV: which countries?", "Live-TV: welche Länder?", "TV en direct : quels pays ?", "TV en directo: ¿qué países?") : L5("Films en series: welke landen?", "Movies and series: which countries?", "Filme und Serien: welche Länder?", "Films et séries : quels pays ?", "Películas y series: ¿qué países?"), names, 0, on); };
    auto pickGroups = [&](bool live) {
        const std::string lang = account.lang; auto& f = live ? prefs.live : prefs.films; pickCodes = { "" }; std::vector<std::string> names{ L5("Alles aan", "All on", "Alle an", "Tout activer", "Activar todo") }; std::vector<bool> on{ f.hide.empty() };
        for (auto& [g, k] : groupsOf(live)) if (f.country(g) && (f.open || !f.lock.count(g))) { pickCodes.push_back(g); names.push_back((g.empty() ? L5("Overig", "Other", "Sonstige", "Autres", "Otros") : g) + "  ·  " + count((size_t)k)); on.push_back(!f.hide.count(g)); }
        app.choose(live ? "livegroups" : "filmgroups", live ? L5("Live tv: welke groepen?", "Live TV: which groups?", "Live-TV: welche Gruppen?", "TV en direct : quels groupes ?", "TV en directo: ¿qué grupos?") : L5("Films en series: welke groepen?", "Movies and series: which groups?", "Filme und Serien: welche Gruppen?", "Films et séries : quels groupes ?", "Películas y series: ¿qué grupos?"), names, 0, on); };
    auto phone = [&](std::string text) { const std::string lang = account.lang; Card c; c.on = true; c.title = L5("Open op je telefoon of pc", "Open on your phone or PC", "Am Handy oder PC öffnen", "Ouvre sur ton téléphone ou PC", "Abre en tu móvil o PC"); c.text = net(std::move(text)); c.code = setupAddress; if (c.code.rfind("http://", 0) == 0) c.code.erase(0, 7); else c.code.clear(); c.qr = setupAddress; app.setCard(c); };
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
    app.onCardClosed = [&] { ++linking; home.cancel(); askHome = false; };
    home.device = [&] { return "ha-" + base64url(sha256("ha|" + deviceId)).substr(0, 22); };                    // the add-on never gets the number of the licence
    std::vector<std::string> codes;
    auto languages = [&](const std::string& id, const std::string& title, const std::vector<std::string>& l, const std::string& now, const std::string& first) { codes = l; std::vector<std::string> n; if (!first.empty()) { codes.insert(codes.begin(), ""); n.push_back(first); } int at = 0; for (size_t i = 0; i < codes.size(); i++) { if (!codes[i].empty()) n.push_back(languageName(codes[i])); if (codes[i] == now) at = (int)i; } app.choose(id, title, n, at); };
    auto pinHash = [&](const std::string& p) { return base64url(sha256("pin|" + deviceId + "|" + p)); }; std::string pinFirst;
    auto pickLocks = [&](bool live) { const std::string lang = account.lang; auto& f = live ? prefs.live : prefs.films; pickCodes = { "" }; std::vector<std::string> names{ L5("Niets beveiligen", "Protect nothing", "Nichts schützen", "Ne rien protéger", "No proteger nada") }; std::vector<bool> on{ f.lock.empty() }; auto l = groupsOf(live); std::stable_sort(l.begin(), l.end(), [&](auto& a, auto& b) { return f.lock.count(a.first) > f.lock.count(b.first); }); for (auto& [g, k] : l) { pickCodes.push_back(g); names.push_back(g.empty() ? L5("Overig", "Other", "Sonstige", "Autres", "Otros") : g); on.push_back(f.lock.count(g)); } app.choose(live ? "locklive" : "lockfilms", L5("Welke groepen beveiligen?", "Which groups to protect?", "Welche Gruppen schützen?", "Quels groupes protéger ?", "¿Qué grupos proteger?"), names, 0, on); };
    auto pinDone = [&](const std::string& id) { if (id == "pinopen") { prefs.live.open = prefs.films.open = true; applyFilter(); } else if (id == "pinlive" || id == "pinfilms") pickLocks(id == "pinlive"); else if (id == "pinoff") { prefs.pin.clear(); prefs.live.open = prefs.films.open = true; prefs.save(); applyFilter(); } };
    app.onPin = [&](const std::string& id, const std::string& p) {
        const std::string lang = account.lang; if (id == "pinset") { pinFirst = p; app.askPin("pinset2", L5("Nog een keer, ter controle", "Once more, to be sure", "Noch einmal zur Kontrolle", "Encore une fois pour vérifier", "Otra vez, para comprobar")); return; }
        if (id == "pinset2") { if (p != pinFirst) { message = L5("De codes zijn niet gelijk", "The codes are not the same", "Die Codes stimmen nicht überein", "Les codes ne correspondent pas", "Los códigos no coinciden"); messageUntil = SDL_GetTicks() + 4000; return; } prefs.pin = pinHash(p); for (bool live : { true, false }) for (auto& g : groupsOf(live)) if (GroupFilter::adult(g.first)) (live ? prefs.live : prefs.films).lock.insert(g.first); prefs.live.open = prefs.films.open = false; prefs.save(); applyFilter(); return; }
        if (pinHash(p) != prefs.pin) { message = L5("Verkeerde pincode", "Wrong PIN", "Falsche PIN", "Code PIN incorrect", "PIN incorrecto"); messageUntil = SDL_GetTicks() + 4000; return; }
        pinDone(id); };
    app.onSetting = [&](const std::string& id, int dir) {
        const std::string lang = account.lang; int step = dir < 0 ? -1 : 1;
        if (id == "reload") { std::lock_guard l(m); reload = renew = true; message = L5("Je lijst wordt opnieuw geladen", "Loading your playlist again", "Playlist wird neu geladen", "Rechargement de la liste", "Cargando la lista de nuevo"); messageUntil = SDL_GetTicks() + 3000; }
        else if (id == "list") phone(L5("Vul daar de link van je M3U-lijst in, of je Xtream-gegevens. Je telefoon moet op hetzelfde netwerk zitten.", "Enter the link of your M3U playlist there, or your Xtream account. Your phone has to be on the same network.", "Dort den Link deiner M3U-Playlist oder deine Xtream-Daten eingeben. Das Handy muss im selben Netzwerk sein.", "Saisis-y le lien de ta liste M3U ou ton compte Xtream. Le téléphone doit être sur le même réseau.", "Escribe ahí el enlace de tu lista M3U o tu cuenta Xtream. El móvil debe estar en la misma red."));
        else if (id == "backup") phone(L5("Heeft je aanbieder meer serveradressen? Vul ze in op je telefoon. Werkt het eerste adres niet, dan pakt de app vanzelf het volgende.", "Does your provider have more server addresses? Enter them on your phone. When the first one does not answer, the app takes the next by itself.", "Hat dein Anbieter mehrere Serveradressen? Gib sie am Handy ein. Antwortet die erste nicht, nimmt die App von selbst die nächste.", "Ton fournisseur a plusieurs adresses ? Saisis-les sur ton téléphone. Si la première ne répond pas, l’app prend la suivante.", "¿Tu proveedor tiene más direcciones? Escríbelas en tu móvil. Si la primera no responde, la app usa la siguiente."));
        else if (id == "name") { prefs.name = prefs.name + step >= Provider::NAMES ? -1 : prefs.name + step < -1 ? Provider::NAMES - 1 : prefs.name + step; provider.choose(prefs.name, prefs.worked); if (!listLoaded) { std::lock_guard l(m); reload = true; } }
        else if (id == "oskey") phone(L5("Vul daar je sleutel van OpenSubtitles.com in. Je telefoon moet op hetzelfde netwerk zitten.", "Enter your OpenSubtitles.com key there. Your phone has to be on the same network.", "Dort deinen Schlüssel von OpenSubtitles.com eingeben.", "Saisis-y ta clé OpenSubtitles.com.", "Escribe ahí tu clave de OpenSubtitles.com."));
        else if (id == "livefrom" || id == "filmfrom") pickCountries(id == "livefrom"); else if (id == "livegroups" || id == "filmgroups") pickGroups(id == "livegroups");
        else if (id == "lang" && !dir) languages(id, L5("Taal van de app", "Language of the app", "Sprache der App", "Langue de l’app", "Idioma de la app"), APP, lang, "");
        else if (id == "lang") { int n = (int)APP.size(), at = (int)(std::find(APP.begin(), APP.end(), lang) - APP.begin()); { std::lock_guard l(m); account.lang = APP[(at + step + n) % n]; account.langChosen = true; saveAccount(account); if (account.demo && account.empty()) reload = true; } seeLicense(); }
        else if (id == "goon") prefs.goOn = !prefs.goOn; else if (id == "start") prefs.startLast = !prefs.startLast; else if (id == "clock") prefs.clock = !prefs.clock; else if (id == "hours") prefs.hours = prefs.hours + step > 14 ? -12 : prefs.hours + step < -12 ? 14 : prefs.hours + step;
        else if (id == "sublang") languages(id, L5("Taal van de ondertitels", "Language of the subtitles", "Sprache der Untertitel", "Langue des sous-titres", "Idioma de los subtítulos"), LANGS, prefs.subtitle, L5("Als de app", "Same as the app", "Wie die App", "Comme l’app", "Como la app"));
        else if (id == "audio") languages(id, L5("Taal van het geluid", "Language of the sound", "Sprache des Tons", "Langue du son", "Idioma del sonido"), LANGS, prefs.audio, L5("Zoals in de film", "As in the movie", "Wie im Film", "Comme dans le film", "Como en la película"));
        else if (id == "auto") prefs.automatic = !prefs.automatic; else if (id == "box") prefs.box = !prefs.box; else if (id == "size") prefs.size = (prefs.size + step + 3) % 3;
        else if (id == "discord") { const std::string lang = account.lang; Card c; c.on = true; c.title = L5("Praat mee op Discord", "Join us on Discord", "Rede mit auf Discord", "Rejoins-nous sur Discord", "Únete en Discord"); c.text = L5("Scan de QR-code met je telefoon, of ga naar het adres hieronder. Iedereen kan daar meelezen: deel dus nooit je afspeellijst, wachtwoord of activatiecode.", "Scan the QR code with your phone, or go to the address below. Everyone can read along there: never share your playlist, password or activation code.", "Scanne den QR-Code mit dem Handy oder öffne die Adresse unten. Dort lesen alle mit: Teile nie deine Playlist, dein Passwort oder deinen Aktivierungscode.", "Scanne le QR code avec ton téléphone ou va à l’adresse ci-dessous. Tout le monde peut y lire : ne partage jamais ta liste, ton mot de passe ou ton code d’activation.", "Escanea el código QR con el móvil o ve a la dirección de abajo. Allí todos pueden leer: no compartas nunca tu lista, tu contraseña ni tu código de activación."); c.status = "ultimateiptvapp.com/discord"; c.qr = "https://ultimateiptvapp.com/discord"; app.setCard(c); }
        else if (id == "getapps") { const std::string lang = account.lang; Card c; c.on = true; c.title = L5("Download voor Android en Windows", "Download for Android and Windows", "Download für Android und Windows", "Télécharger pour Android et Windows", "Descargar para Android y Windows"); c.text = L5("Scan de QR-code met je telefoon, of ga naar de website. Eén licentie geldt voor één toestel.", "Scan the QR code with your phone, or go to the website. One licence is for one device.", "Scanne den QR-Code mit dem Handy oder öffne die Website. Eine Lizenz gilt für ein Gerät.", "Scanne le QR code avec ton téléphone ou va sur le site. Une licence vaut pour un appareil.", "Escanea el código QR con el móvil o ve a la web. Una licencia vale para un dispositivo."); c.status = "ultimateiptvapp.com/download"; c.qr = "https://ultimateiptvapp.com/download"; app.setCard(c); }
        else if (id == "license") { if (license.code.empty()) checkLicense(); else app.setCard(showLicense()); }
        else if (id == "pinset") app.askPin(id, L5("Kies een pincode", "Choose a PIN", "PIN wählen", "Choisis un code PIN", "Elige un PIN"));
        else if (id == "pinopen" && prefs.live.open) prefs.live.open = prefs.films.open = false;
        else if (id.rfind("pin", 0) == 0) { if (id != "pinopen" && id != "pinoff" && prefs.live.open) pinDone(id); else app.askPin(id, L5("Vul je pincode in", "Enter your PIN", "PIN eingeben", "Saisis ton code PIN", "Introduce tu PIN")); }
        else if (id == "home") { if (home.linked()) home.unlink(); else home.pair(""); }
        else if (id == "trakt" && !traktLinked) link();
        else if (id == "trakt") { traktLinked = false; traktUser.clear(); seenThere = {}; traktWork->post([&] { trakt.unlink(); keepTrakt(); }); }
        else if (id == "traktsync") { syncTrakt(); message = L5("Trakt wordt bijgewerkt", "Updating Trakt", "Trakt wird aktualisiert", "Mise à jour de Trakt", "Actualizando Trakt"); messageUntil = SDL_GetTicks() + 3000; }
        prefs.save(); applyFilter(); };
    app.onChoice = [&](const std::string& id, int i) {
        bool live = id[0] == 'l'; if (id == "livefrom" || id == "filmfrom" || id == "livegroups" || id == "filmgroups") {
            auto& f = live ? prefs.live : prefs.films; bool country = id.find("from") != std::string::npos; auto& set = country ? f.want : f.hide;
            if (i < 0) { prefs.save(); applyFilter(); return; }
            if (i == 0) { set.clear(); if (country) pickCountries(live); else pickGroups(live); return; }                 // everything
            if (i < (int)pickCodes.size()) { if (app.isTicked(i) == country) set.insert(pickCodes[i]); else set.erase(pickCodes[i]); app.tick(0, set.empty()); }
            return; }
        if (id == "locklive" || id == "lockfilms") { bool lv = id == "locklive"; auto& f = lv ? prefs.live : prefs.films; if (i < 0) { prefs.save(); applyFilter(); } else if (i == 0) { f.lock.clear(); pickLocks(lv); } else if (i < (int)pickCodes.size()) { if (app.isTicked(i)) f.lock.insert(pickCodes[i]); else f.lock.erase(pickCodes[i]); app.tick(0, f.lock.empty()); } return; }
        if (i < 0 || i >= (int)codes.size()) return;
        if (id == "lang") { { std::lock_guard l(m); account.lang = codes[i]; account.langChosen = true; saveAccount(account); if (account.demo && account.empty()) reload = true; } seeLicense(); } else if (id == "sublang") prefs.subtitle = codes[i]; else if (id == "audio") prefs.audio = codes[i]; prefs.save(); };

    auto load = [&] {                                                         // on its own thread: the screens keep working
        giveUp = true; if (loader.joinable()) loader.join(); giveUp = false;
        Account a; int mine; bool anew; { std::lock_guard l(m); anew = std::exchange(renew, false); a = account; mine = ++job; loadingFilms = false; films.reset(); status = a.empty() ? a.demo ? say(a.lang, "De demo wordt geladen…", "Loading the demo…", "Die Demo wird geladen…", "Chargement de la démo…", "Cargando la demo…") : "" : say(a.lang, "Je lijst wordt geladen…", "Loading your playlist…", "Deine Playlist wird geladen…", "Chargement de ta liste…", "Cargando tu lista…"); }
        const bool demo = a.empty() && a.demo; if (!demo && a.empty()) return;
        if (demo) { a.url = DEMO_LIST + a.lang; a.backup.clear(); }
#ifndef __PROSPERO__
        if (const char* f = std::getenv("ULTIMATEIPTV_DEMO"); f && demo) a.url = f + a.lang;                       // tests: a server that plays the demo
#endif
        loader = std::thread([&, a, mine, anew, demo] {
            auto lib = std::make_unique<Library>(); std::string error; Uint32 t = SDL_GetTicks();
            Account x = a; bool link = !a.xtream() && xtreamLink(a.url, x.server, x.user, x.pass), api = false; int refused = 0;
            provider.servers(x.xtream() ? x.server : a.url, a.backup); if (provider.count() > 1) LOG("%d spare addresses", provider.count() - 1);
            // Three ways in when the provider does not answer or does not want us: a spare address, another name, and simply again. A provider
            // that gave a list before is not asked with other names: then it is a pause, and the kept list is good enough.
            auto ask = [&](const std::string& u, const std::string& what, char begin, bool mine) {
                const int hosts = provider.count(), server = provider.server(), name = provider.name(); int host = 0, names = 0;
                for (int again = 0;; again++) {                                                              // some servers fail now and then; a refusal is an answer
                    Uint32 from = SDL_GetTicks(); auto r = httpGet(u, 256u << 20, host + 1 < hosts ? 30 : 90, &giveUp);
                    LOG("%s: %d, %zu bytes in %u ms %s", what.c_str(), r.status, r.body.size(), SDL_GetTicks() - from, r.error.c_str());
                    size_t b = r.body.find_first_not_of("\xEF\xBB\xBF \r\n\t"); const bool wrong = r.ok() && hosts > 1 && (b == std::string::npos || r.body[b] != begin);      // a page of somebody else at that address
                    if (r.ok() && !wrong) { provider.works(); return r; }
                    if (giveUp) return r;
                    const bool no = r.status >= 400 && r.status < 500 && r.status != 404;
                    if (turnedAway(r.status) && !mine && provider.automatic() && ++names < Provider::NAMES) { provider.name(name + names); LOG("asking as %s", Provider::shown(provider.name())); SDL_Delay(500); again--; continue; }
                    provider.name(name);
                    if (++host < hosts) { names = 0; provider.server(server + host); LOG("trying spare address %d", host); again--; continue; }
                    provider.server(server); if (no) { refused = r.status; return r; }
                    if (again == 2 || wrong) return r;
                    host = names = 0;
                    for (int i = 0; i < 10 * (again + 1) && !giveUp; i++) SDL_Delay(200);
                } };
            Xtream server(x.server, x.user, x.pass, [&](const std::string& u, bool& ok) {
                std::string what = u.substr(std::min(u.size(), u.rfind("&action=") + 8));                  // never the account
                auto r = kept(u, what, '[', anew, [&](bool mine) { return ask(u, what, '[', mine); }); ok = r.ok(); return r.body; });
            if (x.xtream()) { api = server.loadLive(*lib, error); if (api && link && lib->live.empty()) api = false; }
            if (!api && link && !refused) { LOG("the API did not answer, reading the playlist: %s", error.c_str()); error.clear(); *lib = Library(); }
            if (!api && !a.xtream() && !refused) { auto r = kept(a.url, "playlist", '#', anew, [&](bool mine) { return ask(a.url, "playlist", '#', mine); }); if (r.ok()) { *lib = parseM3u(r.body); if (lib->live.empty() && lib->movies.empty() && lib->series.empty()) error = "no channels in this list"; } else error = r.error; }
            const std::string lang = a.lang, no = std::to_string(refused); std::string sorry = L5("Je lijst laden lukt niet: ", "Your playlist did not load: ", "Deine Playlist lädt nicht: ", "Ta liste ne se charge pas : ", "Tu lista no se carga: ") + error;
            if (demo) sorry = L5("De demo laden lukt nu niet. Probeer het later opnieuw, of vul je eigen lijst in.", "The demo does not load right now. Try again later, or fill in your own playlist.", "Die Demo lädt gerade nicht. Versuche es später noch einmal oder trage deine eigene Playlist ein.", "La démo ne se charge pas pour le moment. Réessaie plus tard, ou saisis ta propre liste.", "La demo no se carga ahora. Inténtalo más tarde o rellena tu propia lista.");
            if (!api && refused && !demo) { error = "refused with " + no; sorry = L5("Je provider weigert de lijst (%). Probeer het later opnieuw of controleer je link.", "Your provider refuses the playlist (%). Try again later or check your link.", "Dein Anbieter verweigert die Playlist (%). Später erneut versuchen oder Link prüfen.", "Ton fournisseur refuse la liste (%). Réessaie plus tard ou vérifie le lien.", "Tu proveedor rechaza la lista (%). Inténtalo más tarde o revisa el enlace."); sorry.replace(sorry.find('%'), 1, no); }
            LOG("list: %zu channels, %zu movies, %zu series in %u ms %s", lib->live.size(), lib->movies.size(), lib->series.size(), SDL_GetTicks() - t, error.c_str());
            { std::lock_guard l(m); if (mine != job) return; status = error.empty() ? "" : sorry; if (error.empty()) { nextIndex = api ? nullptr : indexOf(*lib); epgAt = lib->epgUrl; epgIds.clear(); if (!api) for (auto& c : lib->live) if (!c.epgId.empty()) epgIds.insert(lower(c.epgId)); fresh = std::move(lib); freshDemo = demo; viaApi = api ? x : Account(); loadingFilms = api; } }
            wake();
            if (!api) {                                                                                          // a playlist with a guide of its own
                std::string g; std::set<std::string> ids; { std::lock_guard l(m); if (mine != job || !fresh) { if (mine != job) return; } g = epgAt; ids = epgIds; } if (g.empty() || ids.empty()) return;
                auto r = httpGet(g, 200u << 20, 90, &giveUp); auto x = std::make_shared<std::map<std::string, Programs>>(); long long n = std::time(nullptr); if (r.ok() && r.body.compare(0, 2, "\x1f\x8b") != 0) parseXmltv(r.body, ids, n - 86400, n + 3 * 86400, *x); LOG("guide: %zu channels %s", x->size(), r.ok() ? r.body.compare(0, 2, "\x1f\x8b") == 0 ? "(packed, not possible yet)" : "" : r.error.c_str());
                { std::lock_guard l(m); if (mine != job) return; nextXmltv = x; } wake(); return; }
            auto more = std::make_unique<Library>(); server.loadFilms(*more);
            LOG("list: %zu movies, %zu series after %u ms", more->movies.size(), more->series.size(), SDL_GetTicks() - t);
            auto found = indexOf(*more);
            { std::lock_guard l(m); if (mine != job) return; films = std::move(more); nextIndex = std::move(found); loadingFilms = false; }
            wake();
        });
    };
    Card homeCard; bool newPage = false;
    HttpServer server; const int port = 8686;
    bool serving =
#ifndef __PROSPERO__
        !std::getenv("ULTIMATEIPTV_RELAY") &&
#endif
        server.start(port, [&](const std::string& method, const std::string& path, const std::string& body) {
        std::lock_guard l(m); bool nl = account.lang == "nl"; HttpAnswer r; r.status = 200;
        if (method == "POST" && path == "/") {
            Account a{ formValue(body, "url"), formValue(body, "server"), formValue(body, "user"), formValue(body, "pass"), formValue(body, "lang"), formValue(body, "oskey") };
            a.langChosen = account.langChosen || (!a.lang.empty() && a.lang != account.lang); if (a.lang.empty()) a.lang = account.lang;
            if (a.osKey.empty()) a.osKey = account.osKey;
            a.backup = formValue(body, "backup"); if (a.backup.empty() && a.empty()) a.backup = account.backup;
            if (a.empty()) { a.url = account.url; a.server = account.server; a.user = account.user; a.pass = account.pass; a.demo = account.demo; }                     // only the language
            if (!a.url.empty() && !formValue(body, "url").empty()) a.server.clear();
            bool ok = saveAccount(a); account = a; reload = true; wake(); nl = a.lang == "nl";
            r.body = page(ok ? (nl ? "Bewaard. Kijk op de tv." : "Saved. Look at the TV.") : (nl ? "Bewaren op de PS5 lukt niet." : "Could not save on the PS5."), nl);
        } else if (method == "POST" && path == "/search") { std::string q = formValue(body, "q"); if (!q.empty()) later.post([&, q] { if (!watching->on() && !app.walled()) app.search(q); }); r.body = page(nl ? "Kijk op de tv." : "Look at the TV.", nl); }
        else if (method == "POST" && path == "/home") { std::string at = homeAddress(formValue(body, "home")); if (!at.empty()) later.post([&, at] { askHome = false; home.pair(at); }); r.body = page(nl ? "Kijk op de tv." : "Look at the TV.", nl); }
        else if (path == "/") r.body = page("", nl);
        else r.status = 404;
        return r; });
    home.needAddress = [&] {                                                                                       // not found by itself: ask for the address, on the phone
        const std::string lang = account.lang; Card c; c.on = true; c.title = L5("Add-on niet gevonden", "Add-on not found", "Add-on nicht gefunden", "Module introuvable", "Complemento no encontrado");
        c.text = L5("Staat de add-on Ultimate IPTV aan in Home Assistant, en zit deze PS5 op hetzelfde netwerk? Is alles goed, scan dan de QR-code en vul het adres van Home Assistant in, bijvoorbeeld 192.168.1.10.", "Is the Ultimate IPTV add-on running in Home Assistant, and is this PS5 on the same network? If so, scan the QR code and enter the address of Home Assistant, for example 192.168.1.10.", "Läuft das Add-on Ultimate IPTV in Home Assistant, und ist diese PS5 im selben Netzwerk? Wenn ja, scanne den QR-Code und gib die Adresse von Home Assistant ein, zum Beispiel 192.168.1.10.", "Le module Ultimate IPTV est-il lancé dans Home Assistant, et cette PS5 est-elle sur le même réseau ? Si oui, scanne le QR code et saisis l’adresse de Home Assistant, par exemple 192.168.1.10.", "¿Está en marcha el complemento Ultimate IPTV en Home Assistant y esta PS5 en la misma red? Si es así, escanea el código QR y escribe la dirección de Home Assistant, por ejemplo 192.168.1.10.");
        if (serving) c.qr = setupAddress; else c.status = L5("Pagina openen…", "Opening a page…", "Seite wird geöffnet…", "Ouverture de la page…", "Abriendo la página…"); homeCard = c; app.setCard(c); askHome = true; newPage = !serving; wake(); };
    std::string address = serving && !localAddress().empty() ? "http://" + localAddress() + ":" + std::to_string(port) : "";
    if (!serving) LOG("port %d: %s", port, std::strerror(errno));
    LOG("setup page: %s", address.empty() ? "not available" : address.c_str());
    ownPage = serving;
    // No page of our own (a title of the console may not listen on the network): then over the website.
    struct { PhonePage page; Uint32 next = 0; bool busy = false; } relay;
    auto askPhone = [&](Uint32 now) {
        if (serving || relay.busy || !licensed) return; if (newPage) { newPage = false; relay.page = {}; relay.next = now; }
        if ((Sint32)(now - relay.next) < 0) return;
        relay.busy = true; relay.next = now + 3000; Account a = account; const std::string site = "https://ultimateiptvapp.com/api/v1/setup";
        const std::string lang = account.lang, ask = askHome ? L5("Adres van Home Assistant, bijvoorbeeld 192.168.1.10", "Address of Home Assistant, for example 192.168.1.10", "Adresse von Home Assistant, zum Beispiel 192.168.1.10", "Adresse de Home Assistant, par exemple 192.168.1.10", "Dirección de Home Assistant, por ejemplo 192.168.1.10") : "";
        phoneWork->post([&, a, site, ask, p = relay.page]() mutable {
            std::vector<PhoneAnswer> got; bool fresh = false;
            if (p.id.empty()) { auto r = phoneWork->web()({ "POST", site, phoneRequest(a.lang, !a.empty(), !a.osKey.empty(), !a.backup.empty(), ask), { { "Content-Type", "application/json" } } }); fresh = r.ok() && phonePage(r.body, p); LOG("setup over the website: %s", fresh ? "ready" : r.error.empty() ? std::to_string(r.status).c_str() : r.error.c_str()); }
            else { auto r = phoneWork->web()({ "GET", site + "/" + p.id + "?k=" + p.secret, "", {} }); if (r.ok()) got = phoneAnswers(r.body); if (!got.empty()) { phoneWork->web()({ "DELETE", site + "/" + p.id + "?k=" + p.secret, "", {} }); p = {}; }      // nothing of it stays on the website
                else if (r.status >= 400 && r.status < 500) p = {}; }
            later.post([&, p, got, fresh] {
                relay.busy = false; bool other = p.id != relay.page.id; relay.page = p; if (other) { std::lock_guard l(m); address = p.url; wake(); } if (other && askHome && !p.url.empty()) { homeCard.qr = p.url + "/more"; homeCard.status.clear(); app.setCard(homeCard); } if (fresh) relay.next = SDL_GetTicks() + 3000;
                for (auto& x : got) {
                    if (!x.home.empty()) { std::string at = homeAddress(x.home); askHome = false; if (!at.empty()) home.pair(at); if (x.url.empty()) continue; }
                    { std::lock_guard l(m); Account n = account; if (!x.osKey.empty()) n.osKey = x.osKey; if (!x.same) { n.url = x.xtream ? "" : x.url; n.server = x.xtream ? x.url : ""; n.user = x.xtream ? x.user : ""; n.pass = x.xtream ? x.pass : ""; n.backup = x.backup; reload = true; } else if (!x.backup.empty() && x.backup != n.backup) { n.backup = x.backup; reload = true; } account = n; saveAccount(n); }
                    std::set<std::string> want; std::string w; for (char c : x.groups + ",") if (c == ',' || c == ';' || c == ' ') { if (w.size() >= 2 && w.size() <= 3) want.insert(w); w.clear(); } else w += (char)std::toupper((unsigned char)c);
                    if (!want.empty()) { prefs.live.want = prefs.films.want = want; prefs.save(); applyFilter(); }
                    const std::string lang = account.lang; message = L5("Ontvangen van je telefoon", "Received from your phone", "Vom Handy empfangen", "Reçu de ton téléphone", "Recibido del móvil"); messageUntil = SDL_GetTicks() + 5000; wake(); LOG("setup: received from the phone"); } }); }); };

    Canvas canvas(1920, 1080, fonts);
    std::set<SDL_JoystickID> open; bool started = false; bool run = true, have = false, waiting = false; int minute = -1;
    Key held = Key::Ok; bool repeat = false; Uint32 next = 0; int axis[2] = { 0, 0 };
    auto send = [&](Key k) { if (watching->on()) { watching->key(k); if (!watching->on()) dirty = true; } else { app.key(k); dirty = true; } };
    Layer arrow(0, 0, 60, 60, fonts); float px = 960, py = 560; int stick[2] = { 0, 0 }; bool pointing = false, moved = false; Uint32 pointAt = 0, stickAt = 0;
    auto movePointer = [&](float x, float y) { px = std::clamp(x, 0.f, 1919.f); py = std::clamp(y, 0.f, 1079.f); arrow.place((int)px - 6, (int)py - 6); if (!pointing) { pointing = true; arrow.update("arrow", [](Canvas& c) { drawPointer(c); }); watching->pointer = &arrow; } pointAt = SDL_GetTicks(); moved = true; if (watching->on()) watching->point(px, py, false); else if (app.point(px, py)) dirty = true; };
    auto hidePointer = [&] { if (!pointing) return; pointing = false; app.pointerGone(); arrow.hide(); watching->pointer = nullptr; watching->touch(); moved = true; };
    auto clickPointer = [&] { pointAt = SDL_GetTicks(); if (watching->on()) { watching->point(px, py, true); if (!watching->on()) dirty = true; } else { app.click(px, py); dirty = true; } };
    auto press = [&](Key k, bool moves) { if (pointing && k == Key::Ok) { clickPointer(); return; } hidePointer(); send(k); held = k; repeat = moves; next = SDL_GetTicks() + 420; };
    while (run && !app.wantsQuit()) {
        SDL_Event e;
        for (int got = SDL_WaitEventTimeout(&e, watching->on() ? 1 : repeat || stick[0] || stick[1] ? 12 : 100); got; got = SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT) run = false;
            else if (e.type == WAKE) dirty = true;
            else if (e.type == SDL_JOYDEVICEADDED) { if (SDL_Joystick* j = SDL_JoystickOpen(e.jdevice.which)) { open.insert(SDL_JoystickInstanceID(j)); LOG("controller: %d buttons", SDL_JoystickNumButtons(j)); } else LOG("controller: %s", SDL_GetError()); }
            else if (e.type == SDL_JOYBUTTONDOWN) switch (e.jbutton.button) {     // order of the PS5 driver
                case 0: press(Key::Ok, false); break; case 1: press(Key::Back, false); break; case 3: press(Key::Categories, false); break; case 6: press(Key::Settings, false); break; case 4: if (pointing) clickPointer(); break; case 2: press(Key::Favorite, false); break;
                case 9: press(Key::PageUp, true); break; case 10: press(Key::PageDown, true); break;
                case 11: press(Key::Up, true); break; case 12: press(Key::Down, true); break; case 13: press(Key::Left, true); break; case 14: press(Key::Right, true); break; }
            else if (e.type == SDL_JOYBUTTONUP || e.type == SDL_KEYUP) repeat = false;
            else if (e.type == SDL_JOYAXISMOTION && e.jaxis.axis < 2) stick[e.jaxis.axis] = std::abs(e.jaxis.value) < 5000 ? 0 : e.jaxis.value;          // left stick: the pointer
            else if (e.type == SDL_MOUSEMOTION) movePointer((float)e.motion.x, (float)e.motion.y);
            else if (e.type == SDL_MOUSEBUTTONDOWN) { movePointer((float)e.button.x, (float)e.button.y); if (e.button.button == 1) clickPointer(); else press(Key::Back, false); }
            else if (e.type == SDL_MOUSEWHEEL) press(e.wheel.y > 0 ? Key::Up : Key::Down, false);
            else if (e.type == SDL_JOYAXISMOTION && e.jaxis.axis < 4) {                       // right stick: as the arrows
                e.jaxis.axis -= 2; int was = axis[e.jaxis.axis], now = e.jaxis.value > 20000 ? 1 : e.jaxis.value < -20000 ? -1 : std::abs(e.jaxis.value) < 12000 ? 0 : was;
                axis[e.jaxis.axis] = now;
                if (now != was) { if (!now) repeat = false; else press(e.jaxis.axis ? (now > 0 ? Key::Down : Key::Up) : (now > 0 ? Key::Right : Key::Left), true); }
            } else if (e.type == SDL_TEXTINPUT && app.screen() == App::Search && !watching->on()) { app.type(e.text.text); dirty = true; }
            else if (e.type == SDL_KEYDOWN && !e.key.repeat) switch (e.key.keysym.sym) {          // TV remote over HDMI, keyboard
                case SDLK_UP: press(Key::Up, true); break; case SDLK_DOWN: press(Key::Down, true); break; case SDLK_LEFT: press(Key::Left, true); break; case SDLK_RIGHT: press(Key::Right, true); break;
                case SDLK_RETURN: press(Key::Ok, false); break; case SDLK_ESCAPE: press(Key::Back, false); break; case SDLK_MENU: case SDLK_TAB: press(Key::Categories, false); break;
                case SDLK_PAGEUP: press(Key::PageUp, true); break; case SDLK_PAGEDOWN: press(Key::PageDown, true); break; default: break; }
        }
#ifndef __PROSPERO__
        if (const char* f = std::getenv("ULTIMATEIPTV_KEYS")) {                                            // tests: u d l r o b c < >, s = picture to a file
            std::string k = readFile(f); float mx, my;
            if (std::sscanf(k.c_str(), "@%f,%f", &mx, &my) == 2) { std::remove(f); movePointer(mx, my); if (k.back() == '!') clickPointer(); }
            else if (!k.empty()) { std::remove(f); for (char x : k) { size_t i = std::string("udlrobc<>mf").find(x); if (i != std::string::npos) press((Key)i, false); if (x == 's') { std::ofstream o(folder() + "/screen.raw", std::ios::binary); for (int y = 0; y < 1080; y++) o.write((char*)out->pixels + y * out->pitch, 1920 * 4); LOG("screen"); } } }
        }
#endif
        Uint32 now = SDL_GetTicks();
        if (stick[0] || stick[1]) {
            float dt = std::min(.05f, (float)(now - stickAt) / 1000), v[2]; for (int i = 0; i < 2; i++) { float x = (float)stick[i] / 32768; v[i] = x * std::abs(x) * 1900 + x * 250; }
            if (stickAt && now != stickAt) movePointer(px + v[0] * dt, py + v[1] * dt); stickAt = now;
        } else { stickAt = 0; if (pointing && now - pointAt > 4000) hidePointer(); }
        if (repeat && (Sint32)(now - next) >= 0) { send(held); next = now + (watching->on() ? 160 : 90); }
        home.run(now, have); if (std::string l = account.url + "|" + account.server + "|" + account.user + "|" + account.pass + (libDemo ? "|demo" : ""); l != lastList) { if (!lastList.empty()) home.listChanged(); lastList = l; }
        if (wanted && app.walled()) wanted.reset();
        if (wanted) { watching->start(*wanted, account.lang); wanted.reset(); }
        bool again; { std::lock_guard l(m); again = std::exchange(reload, false); }
        if (again) { load(); dirty = true; }
        if (later.run()) dirty = true;
        bool changedFilms = false, freshNow = false;
        {
            std::lock_guard l(m);
            if (fresh) changedFilms = freshNow = true;
            if (films && have) changedFilms = true;
            if (fresh) { app.setLibrary(std::move(*fresh)); fresh.reset(); have = true; libDemo = freshDemo; if (!libDemo) app.ownAdded(); xtream = viaApi.xtream() ? std::make_unique<Xtream>(viaApi.server, viaApi.user, viaApi.pass, [](const std::string& u, bool& ok) { auto r = httpGet(u, 32u << 20, 10); ok = r.ok(); return r.body; }) : nullptr; }
            if (films && have) { app.setFilms(std::move(films->movies), std::move(films->series)); films.reset(); }
            if (changedFilms && nextIndex) index = std::move(nextIndex); else changedFilms = false;
            watching->osKey = *OPENSUBTITLES ? OPENSUBTITLES : account.osKey; setupAddress = address;
            if (freshNow) xmltv.reset();
            if (nextXmltv) { xmltv = nextXmltv; nextXmltv.reset(); dirty = true; }
            waiting = loadingFilms;
            app.setLanguage(account.lang); app.setWelcome(account.empty() && !have); if (!account.empty()) app.ownAdded(); app.setDemo(libDemo && account.empty()); app.setSetup(have && status.empty() && !app.welcoming() && !app.asksOwn() ? "" : address, status);
        }
        if (freshNow && !started) { started = true; Play p; if (prefs.startLast && !app.walled() && !prefs.last.empty() && app.screen() == App::Menu && app.openChannel(prefs.last, p)) wanted = p; }
        if (!toldUpdate && have && !waiting && !watching->on() && !app.walled() && !app.hasLetter() && message.empty() && laterVersion(license.latest, APP_VERSION)) {      // once per start, in the menus
            const std::string lang = account.lang; toldUpdate = dirty = true; messageUntil = SDL_GetTicks() + 12000; LOG("a new version: %s", license.latest.c_str());
            if (prefs.offered != license.latest) {                                                                  // the first time of every version: a whole window
                prefs.offered = license.latest; prefs.save(); Card c; c.on = true; c.title = L5("Nieuwe versie: ", "New version: ", "Neue Version: ", "Nouvelle version : ", "Nueva versión: ") + license.latest; c.text = L5("Werk de app bij in je homebrew-store, bijvoorbeeld ProsperoStore of RecompStore. Sluit de app eerst. Je lijst, favorieten en instellingen blijven bewaard.", "Update the app in your homebrew store, for example ProsperoStore or RecompStore. Close the app first. Your playlist, favourites and settings are kept.", "Aktualisiere die App in deinem Homebrew-Store, zum Beispiel ProsperoStore oder RecompStore. Schließe vorher die App. Playlist, Favoriten und Einstellungen bleiben erhalten.", "Mets l’app à jour dans ton store homebrew, par exemple ProsperoStore ou RecompStore. Ferme d’abord l’app. Ta liste, tes favoris et tes réglages sont conservés.", "Actualiza la app en tu tienda homebrew, por ejemplo ProsperoStore o RecompStore. Cierra antes la app. Tu lista, tus favoritos y tus ajustes se conservan.") + "\n\n" + L5("Jij hebt nu ", "You have ", "Du hast ", "Tu as ", "Tienes ") + APP_VERSION + ".\n\n" + L5("Scan de QR-code met je telefoon voor uitleg en de stores.", "Scan the QR code with your phone for help and the stores.", "Scanne den QR-Code mit dem Handy: Hilfe und die Stores.", "Scanne le QR code avec ton téléphone pour l’aide et les stores.", "Escanea el código QR con el móvil para ver la ayuda y las tiendas."); c.status = L5("Sluiten", "Close", "Schließen", "Fermer", "Cerrar"); c.qr = "https://ultimateiptvapp.com/ps5"; app.setLetter(c); }
            else message = L5("Er is een nieuwe versie: ", "There is a new version: ", "Es gibt eine neue Version: ", "Une nouvelle version est disponible : ", "Hay una nueva versión: ") + license.latest + L5(". Werk de app bij in je homebrew-store.", ". Update the app in your homebrew store.", ". Aktualisiere die App in deinem Homebrew-Store.", ". Mets l’app à jour dans ton store homebrew.", ". Actualiza la app en tu tienda homebrew."); }
        if (prefs.name < 0 && prefs.worked != provider.worked()) { prefs.worked = provider.worked(); prefs.save(); LOG("the provider wants the name %s", Provider::shown(prefs.worked)); }
        listLoaded = have && !libDemo; if (licensed && listLoaded && (license.waits || !prefs.told) && nowMs() - trialAt > 60000) { trialAt = nowMs(); checkLicense(); }  // there is something to watch: now the trial starts; told once, also when it runs already
        if (licensed && nowMs() - licenseAt > 6 * 3600000LL) checkLicense();
        if (licensed) countUse(nowMs());
        if (licensed) { checkPaid(nowMs()); if (askNotice(nowMs())) dirty = true; }
        if (changedFilms) { match(); dirty = true; }
        if (traktLinked && !watching->on() && now - synced > 15u * 60000) { synced = now; syncTrakt(); }
        if (watching->on()) {
            SDL_LockSurface(out); bool show = watching->draw((uint32_t*)out->pixels, out->pitch / 4); SDL_UnlockSurface(out);
            if (!watching->on()) dirty = true;
            else { if (show && SDL_UpdateWindowSurface(win)) { LOG("showing the picture: %s", SDL_GetError()); return 1; } if (!show) SDL_Delay(2); continue; }
        }
        if (!watching->on()) askDetails();
        if (!have || app.screen() == App::Options || app.welcoming() || app.asksOwn()) askPhone(now);
        askGuide(); if ((Sint32)(now - favAt) >= 0) syncFav();
        if (messageUntil && (Sint32)(now - messageUntil) >= 0) { message.clear(); messageUntil = 0; dirty = true; }
        app.notice(message.empty() && waiting ? say(account.lang, "Films en series worden geladen…", "Loading movies and series…", "Filme und Serien werden geladen…", "Chargement des films et séries…", "Cargando películas y series…") : message);
        int mi = (int)(std::time(nullptr) / 60); if (mi != minute) { minute = mi; dirty = true; }
        if (!dirty && !moved) continue;
        moved = false; if (dirty) { if (app.screen() == App::Options) settings(); guideAsk.clear(); app.draw(canvas); if (pointing && app.point(px, py)) app.draw(canvas); } dirty = false;
        SDL_LockSurface(out);
        for (int y = 0; y < std::min(1080, out->h); y++) {
            auto* d = (uint32_t*)((uint8_t*)out->pixels + y * out->pitch); const uint32_t* s = canvas.pixels() + y * 1920;
            if (out->format->format == SDL_PIXELFORMAT_ABGR8888) for (int x = 0; x < 1920; x++) d[x] = (s[x] & 0xFF00FF00) | (s[x] >> 16 & 255) | (s[x] & 255) << 16;
            else for (int x = 0; x < 1920; x++) d[x] = s[x];
        }
        arrow.over((uint32_t*)out->pixels, out->pitch / 4, blueFirst); SDL_UnlockSurface(out);
        static bool first = true; if (first) LOG("first screen");
        if (SDL_UpdateWindowSurface(win)) { FAIL("showing the picture: %s", SDL_GetError()); return 1; }
        if (first) { LOG("on the screen"); first = false; }
    }
    LOG("closing"); watching->stop(); writeFile(folder() + "/history.json", app.history.save());
    home.close(); server.stop(); { std::lock_guard l(m); job++; } giveUp = true; if (loader.joinable()) loader.join();
    ++linking; traktWork.reset(); guideWork.reset(); phoneWork.reset(); info.reset(); web.reset(); later.run(); watching.reset(); SDL_Quit();
    LOG("closed");
#ifdef __PROSPERO__
    sceSystemServiceLoadExec("exit", nullptr);                                  // back to the home screen
#endif
    return 0;
}
