/**
 * The link with the add-on for Home Assistant. Two threads: one waits at the add-on for an order, one tells what is on. Everything else
 * happens here, on the main thread. Without the add-on none of this does anything.
 */
class HomeDesk {
public:
    App& app; Watching& watching; Prefs& prefs; Later& later;
    std::function<void(const Play&)> play; std::function<void(const std::string&, int)> tell; std::function<const Account&()> account; std::function<const Index*()> index;
    std::function<bool()> trakt; std::function<void()> needAddress; std::function<std::string()> device;
    HomeDesk(App& a, Watching& w, Prefs& p, Later& l) : app(a), watching(w), prefs(p), later(l), in(std::make_unique<Worker>()), out(std::make_unique<Worker>()) { home.load(readFile(folder() + "/home.json")); }
    bool linked() const { return home.linked(); }
    bool online() const { return there; }
    std::string name() const { return home.name; }
    std::string shown() const { std::string a = home.address; if (a.rfind("http://", 0) == 0) a.erase(0, 7); return a.substr(0, a.find(':')); }

    /** Looks for the add-on, asks for a code, and waits until somebody confirms it in Home Assistant. address: empty, look for it. */
    void pair(const std::string& address) {
        const std::string lang = account().lang; Card c; c.on = true; c.title = L5("Koppelen met Home Assistant", "Link with Home Assistant", "Mit Home Assistant verbinden", "Associer Home Assistant", "Vincular con Home Assistant");
        c.status = L5("Zoeken op je netwerk…", "Looking on your network…", "Suche im Netzwerk…", "Recherche sur ton réseau…", "Buscando en tu red…"); app.setCard(c); int mine = ++pairing;
        in->post([this, c, lang, mine, address, id = device()]() mutable {
            auto show = [&](Card k) { later.post([this, k, mine] { if (mine == pairing) app.setCard(k); }); }; auto stop = [&] { return mine != pairing || in->stop; };
            Home h; h.address = address.empty() ? findHome(ownAddress(), PORT, &in->stop) : address; LOG("home assistant: %s", h.address.empty() ? "add-on not found" : "add-on found"); if (stop()) return;
            if (h.address.empty()) { later.post([this, mine] { if (mine == pairing && needAddress) needAddress(); }); return; }
            for (int again = 0; !stop() && again < 200; again++) {                                                     // ten minutes
                auto r = httpAsk(homeRegister(h, id, APP_VERSION), 10, &in->stop); auto a = homeRegistered(r.body, h); if (stop()) return;
                if (a.linked) { later.post([this, h, c, lang, mine]() mutable { if (mine != pairing) return; home = h; keep(); hello = true; next = 0; LOG("home assistant: linked"); c.title = L5("Gekoppeld met Home Assistant", "Linked with Home Assistant", "Mit Home Assistant verbunden", "Associé à Home Assistant", "Vinculado con Home Assistant"); c.code.clear(); c.status.clear();
                    c.text = L5("Zolang de app open is, kun je vanuit Home Assistant een zender of film starten, pauzeren en zien wat er speelt.", "While the app is open you can start a channel or movie from Home Assistant, pause it and see what is on.", "Solange die App offen ist, kannst du in Home Assistant Sender und Filme starten, pausieren und sehen, was läuft.", "Quand l’app est ouverte, tu peux lancer une chaîne ou un film depuis Home Assistant, mettre en pause et voir ce qui passe.", "Con la app abierta puedes iniciar un canal o una película desde Home Assistant, pausar y ver qué se reproduce."); app.setCard(c); }); return; }
                if (!a.code.empty()) { c.code = a.code; c.text = L5("Open Ultimate IPTV in Home Assistant en bevestig daar dit apparaat. Je ziet er dezelfde code:", "Open Ultimate IPTV in Home Assistant and confirm this device there. You see the same code:", "Öffne Ultimate IPTV in Home Assistant und bestätige dort dieses Gerät. Dort steht derselbe Code:", "Ouvre Ultimate IPTV dans Home Assistant et confirme cet appareil. Tu y vois le même code :", "Abre Ultimate IPTV en Home Assistant y confirma este dispositivo. Verás el mismo código:"); c.status = L5("Wachten op Home Assistant…", "Waiting for Home Assistant…", "Warten auf Home Assistant…", "En attente de Home Assistant…", "Esperando a Home Assistant…"); }
                else { c.code.clear(); c.text.clear(); c.status = L5("De add-on antwoordt niet", "The add-on does not answer", "Das Add-on antwortet nicht", "Le module ne répond pas", "El complemento no responde") + (r.status ? " (" + std::to_string(r.status) + ")" : ""); }
                show(c); for (int i = 0; i < 30 && !stop(); i++) SDL_Delay(100);
            }
            if (!stop()) { c.code.clear(); c.text.clear(); c.status = L5("De code is verlopen. Probeer het opnieuw.", "The code has expired. Try again.", "Der Code ist abgelaufen. Versuche es noch einmal.", "Le code a expiré. Réessaie.", "El código ha caducado. Inténtalo de nuevo."); show(c); }
        });
    }
    void cancel() { ++pairing; }
    void unlink() { ++pairing; if (linked()) out->post([this, h = home] { httpAsk(homeLink(h, {}, 0, true), 4, &out->stop); }); forget(); }

    /** Every turn of the main loop. */
    void run(Uint32 now, bool haveList) {
        if (!linked()) return;
        if (!waiting && (Sint32)(now - next) >= 0) ask(now);
        if (there && haveList && app.liveVersion() != toldLive && !hello) { toldLive = app.liveVersion(); news.push_back({ "channels", channelsJson() }); }
        if (there && (Sint32)(now - stateAt) >= 0) { stateAt = now + 300; tellState(now); }
        if (!there) { if (news.size() > 20) news.clear(); return; }
        if (!telling && !news.empty()) { telling = true; out->post([this, h = home, l = std::exchange(news, {})] { auto r = httpAsk(homeLink(h, l, 0), 8, &out->stop); later.post([this, ok = r.ok()] { telling = false; if (!ok) sent.clear(); }); }); }
    }
    void listChanged() { ownTold = false; }
    void close() { ++pairing; in->stop = true; if (linked() && there) httpAsk(homeLink(home, {}, 0, true), 2); in.reset(); out.reset(); }

private:
    static constexpr int PORT = 8765;
    static std::string ownAddress() {
#ifndef __PROSPERO__
        if (const char* a = std::getenv("ULTIMATEIPTV_OWN_ADDRESS")) return a;
#endif
        return localAddress(); }
    Home home; std::atomic<int> pairing{ 0 }; bool there = false, waiting = false, telling = false, hello = true, ownTold = false; int fails = 0, toldLive = -1; Uint32 next = 0, stateAt = 0, searched = 0;
    std::vector<HomeOrder> news; std::string sent, sentChannel; double sentPos = 0; Uint32 sentAt = 0; std::unique_ptr<Worker> in, out;

    void keep() { writeFile(folder() + "/home.json", home.save()); }
    void forget() { home = {}; there = false; hello = true; ownTold = false; fails = 0; news.clear(); sent.clear(); sentChannel.clear(); toldLive = -1; keep(); }
    /** First a short question with everything the add-on has to know, after that it may keep every question for twenty seconds. */
    void ask(Uint32 now) {
        waiting = true; const bool first = hello; std::vector<HomeOrder> l; if (first) { sent.clear(); sentChannel.clear(); toldLive = -1; }
        const bool look = fails >= 3 && !watching.on() && (!searched || now - searched > 300000); if (look) searched = now ? now : 1;                                      // the add-on got another address?
        const Account& a = account(); std::string own; if (first && !ownTold && !a.empty()) { auto q = [](const std::string& s) { return Json::quote(s); }; own = "{\"own\":{\"type\":" + q(a.xtream() ? "xtream" : "m3u") + ",\"name\":\"PlayStation 5\",\"url\":" + q(a.xtream() ? a.server : a.url) + ",\"user\":" + q(a.user) + ",\"pass\":" + q(a.pass) + "}}"; }
        in->post([this, h = home, first, look, own]() mutable {
            if (look) { std::string at = findHome(ownAddress(), PORT, &in->stop); if (!at.empty()) h.address = at; }
            auto r = httpAsk(homeLink(h, {}, first ? 0 : 20), 32, &in->stop); std::string name = h.name; auto orders = r.ok() ? homeOrders(r.body, &name) : std::vector<HomeOrder>();
            bool shared = false; if (r.ok() && first && !own.empty()) { Request q = homeLink(h, {}, 0); q.url = h.address + "/own-playlist"; q.body = own; shared = httpAsk(q, 10, &in->stop).ok(); }
            later.post([this, h, r, orders, name, first, shared] {
                waiting = false; if (!linked() || home.token != h.token) return; Uint32 t = SDL_GetTicks();
                if (r.status == 401) { LOG("home assistant: no longer linked"); forget(); const std::string lang = account().lang; tell(L5("Home Assistant heeft dit apparaat losgekoppeld", "Home Assistant has unlinked this device", "Home Assistant hat dieses Gerät getrennt", "Home Assistant a dissocié cet appareil", "Home Assistant ha desvinculado este dispositivo"), 6); return; }
                if (!r.ok()) { if (there) LOG("home assistant: gone (%s)", r.error.c_str()); there = false; hello = true; fails++; next = t + (Uint32)std::min(60000, 4000 << std::min(fails, 4)); return; }
                if (!there) LOG("home assistant: there"); there = true; fails = 0; next = t; if (first) { hello = false; if (shared) ownTold = true; stateAt = t; }
                if (h.address != home.address || name != home.name) { home.address = h.address; home.name = name; keep(); }
                for (auto& o : orders) take(o);
            }); });
    }
    static std::string text(const std::string& s) { return s.empty() ? "null" : Json::quote(s); }
    static std::string names(const std::vector<std::string>& l) { std::string o = "["; for (auto& x : l) o += (o.size() > 1 ? "," : "") + Json::quote(x); return o + "]"; }
    std::string channelsJson() const {
        auto list = app.channels(); auto& live = const_cast<App&>(app).library().live; const size_t most = 200 * 1024;                         // more than that a broker does not take
        for (bool logos : { true, false }) { std::string o; size_t n = 0; for (int i : list) { std::string x = "[" + Json::quote(live[i].name) + "," + Json::quote(live[i].group) + "," + Json::quote(logos ? live[i].logo : "") + "]"; if (o.size() + x.size() > most) break; o += (n++ ? "," : "") + x; }
            if (n == list.size() || !logos) return "{\"updatedAt\":" + std::to_string((long long)std::time(nullptr)) + ",\"playlist\":null" + (n < list.size() ? ",\"truncated\":" + std::to_string(list.size()) : "") + ",\"channels\":[" + o + "]}"; }
        return "";
    }
    void tellState(Uint32 now) {
        const bool on = watching.on(); const Play& p = watching.now(); const bool live = on && p.live, film = on && !p.live; auto num = [](long long n) { return std::to_string(n); };
        double pos = film ? watching.place() : 0, dur = film ? watching.length() : 0; int number = 0; if (live) { auto l = app.channels(); auto& ch = app.library().live; for (int i = 0; i < (int)l.size() && !number; i++) if (ch[l[i]].url == p.url) number = i + 1; }
        Program a, b; bool know = live && p.archive.empty() && app.playing(p.url, a, b); if (live && !p.archive.empty()) { a = p.program; know = true; }
        long long sleep = watching.sleepUntil(); if (sleep) sleep -= sleep % 60;
        std::string s = "{\"channel\":" + text(live ? p.title : "") + ",\"number\":" + (number ? num(number) : "null") + ",\"group\":" + text(live ? p.sub : "") + ",\"logo\":" + text(live ? p.logo : "") + ",\"state\":\"" + watching.stateName() + "\",\"programme\":" + text(know ? a.title : "")
            + ",\"programme_start\":" + (know ? num(a.start) : "null") + ",\"programme_stop\":" + (know ? num(a.end) : "null") + ",\"volume\":" + num(watching.volume) + ",\"muted\":" + (watching.muted ? "true" : "false") + ",\"playlist\":null,\"vod_id\":null,\"vod_title\":" + text(film ? p.title + (p.series.empty() || p.sub.empty() ? "" : " · " + p.sub) : "")
            + ",\"vod_is_series\":" + (film && !p.series.empty() ? "true" : "false") + ",\"vod_duration\":" + (film ? num((long long)dur) : "null") + ",\"seekable\":" + (film && dur > 0 ? "true" : "false") + ",\"archive\":" + (live && !p.archive.empty() ? "true" : "false") + ",\"sleep_until\":" + (sleep ? num(sleep) : "null") + (trakt() ? ",\"trakt_own\":true" : "");
        const double was = sentPos + (now - sentAt) / 1000.0; const bool far = film && (std::abs(pos - was) > 3 && now - sentAt > 1000), late = film && watching.running() && now - sentAt >= 5000;
        if (s == sent && !far && !late) return;
        sent = s; sentPos = pos; sentAt = now; news.push_back({ "state", s + ",\"vod_position\":" + (film ? num((long long)pos) : "null") + "}" });
        if (live && p.title != sentChannel) { sentChannel = p.title; news.push_back({ "current_channel", Json::quote(p.title) }); }
    }

    // ---- orders
    void take(const HomeOrder& o) {
        LOG("home assistant: %s", o.topic.c_str()); stateAt = SDL_GetTicks();
        if (o.topic == "set_channel") channel(o.text); else if (o.topic == "command") command(homeCommand(o.text)); else if (o.topic == "vod/play") title(o.text);
        else if (o.topic == "notify") { Json j; std::string t = o.text; int s = 8; if (!t.empty() && t[0] == '{' && Json::parse(o.text, j)) { t = j.str("text"); s = std::clamp((int)j.num("seconds", 8), 3, 60); } t = trim(t); if (t.size() > 300) { size_t n = 300; while (n && ((unsigned char)t[n] & 0xC0) == 0x80) n--; t = t.substr(0, n) + "…"; } if (!t.empty() && !app.walled()) tell(t, s); }
    }
    void start(const Play& p) { if (watching.on()) watching.stop(); play(p); }
    void channel(const std::string& order) {
        Json j; std::string asked = trim(order); if (!asked.empty() && asked[0] == '{' && Json::parse(order, j)) asked = j.str("name");
        auto list = app.channels(); auto& live = app.library().live; std::vector<const std::string*> n; for (int i : list) n.push_back(&live[i].name); std::vector<int> like; int hit = findName(asked, n, &like); std::vector<std::string> other; for (int i : like) other.push_back(*n[i]);
        const char* why = nullptr; Play p; if (app.walled()) why = "licence"; else if (hit < 0) { why = "not_found"; auto& f = app.shownLive(); std::vector<const std::string*> shut; for (auto& c : live) if (f.locked(c.group)) shut.push_back(&c.name); if (findName(asked, shut) >= 0) why = "locked"; } else if (!app.openChannel(live[list[hit]].url, p)) why = "not_found";
        std::string is = hit < 0 ? asked : *n[hit]; char score[16]; std::snprintf(score, sizeof score, "%.2f", hit < 0 ? 0 : likeness(asked, is));
        news.push_back({ "set_channel/result", std::string("{\"ok\":") + (why ? "false" : "true") + ",\"channel\":" + Json::quote(is) + ",\"query\":" + Json::quote(asked) + ",\"score\":" + score + ",\"alternatives\":" + names(other) + (why ? std::string(",\"error\":\"") + why + "\"}" : "}") });
        if (!why && !(watching.on() && watching.now().live && watching.now().archive.empty() && watching.now().url == p.url && std::string(watching.stateName()) != "stopped")) start(p);
    }
    void title(const std::string& order) {
        Json j; if (!Json::parse(order, j)) return; const std::string asked = trim(j.str("title")), kind = j.str("kind"), id = j.str("request_id"); const int year = (int)j.num("year"), season = j.str("season").empty() && !j.num("season") ? -1 : (int)j.num("season", -1), number = (int)j.num("episode");
        auto& lib = app.library(); auto& f = app.shownFilms(); auto* x = index(); std::vector<std::string> other; const char* why = nullptr; int hit = -1; bool series = false;
        auto pick = [&](bool sh, const std::vector<int>& l) { int best = -1, points = 0; for (int i : l) { const int y = sh ? lib.series[i].year : lib.movies[i].year; const std::string& g = sh ? lib.series[i].group : lib.movies[i].group; if (!f.keep(g) || (year && y && std::abs(y - year) > 1)) continue; std::string raw = lower(sh ? lib.series[i].title : lib.movies[i].title).substr(0, 5); int p = app.history.knows(sh ? "show:" + lib.series[i].id : lib.movies[i].id) ? 9 : raw.find(account().lang) != std::string::npos ? 4 : year && y == year ? 2 : 1; if (p > points) { points = p; best = i; } } return best; };
        const bool wantShow = kind == "series" || season >= 0 || number > 0; std::vector<bool> kinds; if (wantShow) kinds = { true }; else if (kind == "movie") kinds = { false }; else kinds = { false, true };
        if (app.walled()) why = "licence";
        if (!why && x) for (bool sh : kinds) { auto& m = sh ? x->series : x->movies; if (auto i = m.find(titleKey(cleanTitle(asked).name)); i != m.end() && hit < 0) { hit = pick(sh, i->second); series = sh; } }
        if (!why && hit < 0) {                                                                                    // said or typed a little differently
            std::vector<std::string> plain; std::vector<std::pair<bool, int>> of; for (bool sh : kinds) { int n = (int)(sh ? lib.series.size() : lib.movies.size()); for (int i = 0; i < n; i++) if (f.keep(sh ? lib.series[i].group : lib.movies[i].group)) { plain.push_back(cleanTitle(sh ? lib.series[i].title : lib.movies[i].title).name); of.push_back({ sh, i }); } }
            std::vector<const std::string*> n; for (auto& s : plain) n.push_back(&s); std::vector<int> like; int at = findName(asked, n, &like); if (at >= 0) { series = of[at].first; hit = of[at].second; } else why = "not_found"; for (int i : like) other.push_back(plain[i]);
        }
        Play p; if (!why) { if (watching.on()) watching.stop(); if (!app.openTitle(series, hit, j.str("from_start") == "true" || j.num("from_start"), season, number, p)) why = "no_episode"; }
        std::string is = why ? asked : cleanTitle(series ? lib.series[hit].title : lib.movies[hit].title).name + (series ? " " + p.sub.substr(0, p.sub.find(" · ")) : "");
        news.push_back({ "vod/play/result", "{\"request_id\":" + Json::quote(id) + ",\"ok\":" + (why ? "false" : "true") + ",\"title\":" + Json::quote(is) + ",\"alternatives\":" + names(other) + (why ? std::string(",\"error\":\"") + why + "\"}" : "}") });
        if (!why) play(p);
    }
    void command(const HomeCommand& c) {
        const std::string lang = account().lang, &n = c.name; const char* why = nullptr; std::string value; const bool on = watching.on(); Play p; const bool film = on && !watching.now().live;
        auto level = [&](double v) { watching.volume = (int)std::clamp(v, 0.0, 100.0); watching.muted = false; watching.loud(); value = std::to_string(watching.volume); if (on) watching.tellPerson(L5("Volume ", "Volume ", "Lautstärke ", "Volume ", "Volumen ") + value + "%", 2); };
        auto mute = [&](bool m) { watching.muted = m; watching.loud(); value = m ? "true" : "false"; if (on) watching.tellPerson(m ? L5("Geluid uit", "Sound off", "Ton aus", "Son coupé", "Sin sonido") : L5("Geluid aan", "Sound on", "Ton an", "Son activé", "Con sonido"), 2); };
        if (app.walled()) why = "licence";
        else if (n == "play" || (!on && (n == "play_pause" || n == "toggle"))) { if (on) watching.setPause(false); else if (prefs.last.empty() || !app.openChannel(prefs.last, p)) why = "not_playing"; else play(p); }
        else if (n == "volume" || n == "volume_up" || n == "volume_down") { if (n == "volume" ? !c.has : !c.value.empty() && (!c.has || c.number <= 0)) why = "bad_value"; else level(n == "volume" ? c.number : watching.volume + (n == "volume_up" ? 1 : -1) * (c.has ? c.number : 5)); }
        else if (n == "mute" || n == "unmute" || n == "mute_toggle") mute(n == "mute" || (n == "mute_toggle" && !watching.muted));
        else if (n == "stop") { if (on) watching.stop(); }
        else if (!on) why = "not_playing";
        else if (n == "pause") watching.setPause(true);
        else if (n == "play_pause" || n == "toggle") watching.setPause(std::string(watching.stateName()) != "paused");
        else if (n == "next" || n == "channel_up" || n == "prev" || n == "previous" || n == "channel_down") { int d = n == "next" || n == "channel_up" ? 1 : -1; if (film && d > 0) watching.onByHand(); if (film ? app.stepEpisode(d, p) : app.zap(d, p)) start(p); else why = film ? "no_next_episode" : "not_playing"; }
        else if (n == "next_episode" || n == "prev_episode" || n == "previous_episode") { bool f = n == "next_episode"; if (film && f) watching.onByHand(); if (film && app.stepEpisode(f ? 1 : -1, p)) start(p); else why = f ? "no_next_episode" : "no_previous_episode"; }
        else if (n == "from_start" || n == "restart") { if (!film) why = "no_archive"; else watching.jumpTo(0); }
        else if (n == "seek" || n == "seek_to") { if (!c.has || (n == "seek_to" && c.number < 0)) why = "bad_value"; else if (!watching.jumpTo(n == "seek" ? watching.place() + c.number : c.number)) why = "seek_unavailable"; }
        else if (n == "sleep") { if (!c.has || c.number < 0 || c.number > 1440) why = "bad_value"; else { watching.sleepIn((int)c.number); value = std::to_string((int)c.number); watching.tellPerson(L5("Slaaptimer", "Sleep timer", "Schlaftimer", "Minuteur de veille", "Temporizador") + ": " + (c.number > 0 ? value + L5(" minuten", " minutes", " Minuten", " minutes", " minutos") : L5("Uit", "Off", "Aus", "Désactivé", "No")), 4); } }
        else why = "unknown_command";
        news.push_back({ "command/result", std::string("{\"ok\":") + (why ? "false" : "true") + ",\"command\":" + Json::quote(n) + (value.empty() ? "" : ",\"value\":" + value) + (why ? std::string(",\"error\":\"") + why + "\"}" : "}") });
    }
};
