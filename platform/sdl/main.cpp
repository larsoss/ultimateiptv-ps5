// The app on SDL2: PlayStation 5, and a normal PC for trying things out.
#include "core/http.hpp"
#include "core/json.hpp"
#include "core/text.hpp"
#include "platform/sdl/assets.hpp"
#include "ui/app.hpp"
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
#include <set>
#include <sys/stat.h>
using namespace ui4;
#ifdef __PROSPERO__
extern "C" int sceSystemServiceLoadExec(const char*, const char**);
#endif

static std::string folder() { const char* d = std::getenv("ULTIMATEIPTV_DATA"); return d ? d : "/data/ultimateiptv"; }
static FILE* logFile = nullptr;
#define LOG(...) do { std::printf(__VA_ARGS__); std::puts(""); std::fflush(stdout); if (logFile) { std::fprintf(logFile, __VA_ARGS__); std::fputs("\n", logFile); std::fflush(logFile); } } while (0)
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

int main(int, char**) {
    mkdir(folder().c_str(), 0755);
    logFile = std::fopen((folder() + "/log.txt").c_str(), "w");
    LOG("Ultimate IPTV for PS5 " APP_VERSION);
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
    std::unique_ptr<Xtream> xtream;
    App app({ [&](const std::string& u) { return pictures.get(u); },
              [&](const Play& p) { message = p.title + (account.lang == "nl" ? ": afspelen komt in de volgende versie" : ": playing comes in the next version"); messageUntil = SDL_GetTicks() + 4000; LOG("play %s", p.live ? "channel" : "title"); },
              [&](Series& s) { std::string e; bool ok = xtream && xtream->loadEpisodes(s, e); if (!ok) { message = e; messageUntil = SDL_GetTicks() + 5000; } return ok; },
              [] { std::time_t n = std::time(nullptr); std::tm l{}; localtime_r(&n, &l); return (long long)n + l.tm_gmtoff; } });
    app.history.load(readFile(folder() + "/history.json"));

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
    auto press = [&](Key k, bool moves) { app.key(k); dirty = true; held = k; repeat = moves; next = SDL_GetTicks() + 420; };
    while (run && !app.wantsQuit()) {
        SDL_Event e;
        for (int got = SDL_WaitEventTimeout(&e, repeat ? 15 : 100); got; got = SDL_PollEvent(&e)) {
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
        Uint32 now = SDL_GetTicks();
        if (repeat && (Sint32)(now - next) >= 0) { app.key(held); dirty = true; next = now + 90; }
        bool again; { std::lock_guard l(m); again = std::exchange(reload, false); }
        if (again) { load(); dirty = true; }
        {
            std::lock_guard l(m);
            if (fresh) { app.setLibrary(std::move(*fresh)); fresh.reset(); have = true; xtream = viaApi.xtream() ? std::make_unique<Xtream>(viaApi.server, viaApi.user, viaApi.pass, [](const std::string& u, bool& ok) { auto r = httpGet(u, 32u << 20, 10); ok = r.ok(); return r.body; }) : nullptr; }
            if (films && have) { app.setFilms(std::move(films->movies), std::move(films->series)); films.reset(); }
            waiting = loadingFilms;
            app.setLanguage(account.lang); app.setSetup(have && status.empty() ? "" : address, status);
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
    LOG("closing"); writeFile(folder() + "/history.json", app.history.save());
    server.stop(); { std::lock_guard l(m); job++; } giveUp = true; if (loader.joinable()) loader.join();
    SDL_Quit();
    LOG("closed");
#ifdef __PROSPERO__
    sceSystemServiceLoadExec("exit", nullptr);                                  // back to the home screen
#endif
    return 0;
}
