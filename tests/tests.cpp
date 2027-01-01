#include "ui/osd.hpp"
// Host tests: make test
#include "core/epg.hpp"
#include "core/favorites.hpp"
#include "core/groups.hpp"
#include "core/home.hpp"
#include "core/phone.hpp"
#include "core/license.hpp"
#include "core/usage.hpp"
#include "core/opensubs.hpp"
#include "core/history.hpp"
#include "core/json.hpp"
#include "core/library.hpp"
#include "core/srt.hpp"
#include "core/text.hpp"
#include "core/up-next.hpp"
#include "core/credits.hpp"
#include "ui/app.hpp"
#include <cstdio>
using namespace ui4;
static int bad = 0;
#define CHECK(x) do { if (!(x)) { bad++; std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #x); } } while (0)

int main() {
    // text
    CHECK(titleKey("The Matrix (1999)") == "matrix"); CHECK(titleKey("Matrix") == "matrix"); CHECK(yearOf("Fire Country (2022-)") == 2022); CHECK(withoutYear("Fire Country (2022-)") == "Fire Country");
    CHECK(lower("ÉCOLE Été") == "école été"); CHECK(yearOf("Blade Runner 2049") == 0);
    Episode e; CHECK(parseEpisode("MobLand (2025) S02E10 Finale", e) && e.season == 2 && e.number == 10 && e.series == "MobLand (2025)");
    CHECK(parseEpisode("Dark - s1 e3", e) && e.series == "Dark" && e.number == 3); CHECK(!parseEpisode("Heroes E2", e)); CHECK(!parseEpisode("Class 1E2", e));
    size_t i = 0; CHECK(nextCodepoint("\xF0\x9F\x8E\xAC", i) == 0x1F3AC && i == 4); i = 0; CHECK(nextCodepoint("\xC3", i) == 0xFFFD && i == 1);
    // Home Assistant: names as somebody says them, orders, the network
    CHECK(likeness("npo een", "NL | NPO 1 HD") >= .99); CHECK(likeness("RTL vier", "RTL4 FHD") >= .99); CHECK(likeness("RTL 4", "RTL 5") < .75); CHECK(likeness("RTL 4", "RTL 4") > likeness("RTL 4", "RTL 4 HD")); CHECK(likeness("ziggo sport", "NL: Ziggo Sport Docu HD") > .75); CHECK(likeness("discovery", "Discovry") > .75); CHECK(likeness("één", "BE | EEN") >= .99);
    CHECK(likeness("dune", "Dune: Part Two") < likeness("dune", "Dune")); CHECK(likeness("eurosport", "Eurosport 2") < likeness("eurosport", "Eurosport 1 HD") + .01); CHECK(likeness("", "x") == 0); CHECK(likeness("مسلسل", "مسلسل") >= .99); CHECK(likeness("film", "News") < .5);
    { std::string a = "NL | RTL 5", b = "NL | RTL 4 4K", c = "NL | RTL 4", d = "SBS6", e2 = "SBS 9"; std::vector<const std::string*> l{ &a, &b, &c, &d, &e2 }; std::vector<int> like; CHECK(findName("rtl vier", l, &like) == 2); CHECK(findName("SBS zes", l) == 3); CHECK(findName("sbs", l, &like) >= 3); CHECK(findName("Canvas", l) == -1); }
    CHECK(homeAddress(" 192.168.1.5/ ") == "http://192.168.1.5:8765"); CHECK(homeAddress("http://homeassistant.local:8123/lovelace") == "http://homeassistant.local:8765"); CHECK(homeAddress("10.0.0.2:9000") == "http://10.0.0.2:9000"); CHECK(homeAddress("a b").empty()); CHECK(homeHosts("192.168.1.20").size() == 253); CHECK(homeHosts("").empty());
    CHECK(homeCommand("volume 40").number == 40 && homeCommand("volume 40").has); CHECK(homeCommand("{\"command\":\"Seek\",\"value\":-30}").name == "seek"); CHECK(homeCommand("{\"command\":\"seek\",\"value\":-30}").number == -30); CHECK(!homeCommand("pause").has);
    { auto o = homeOrders("{\"name\":\"Game\",\"messages\":[{\"t\":\"set_channel\",\"p\":\"NPO 1\"},{\"t\":\"vod/play\",\"p\":\"{\\\"title\\\":\\\"Dune\\\"}\"}]}"); CHECK(o.size() == 2 && o[0].text == "NPO 1" && o[1].text == "{\"title\":\"Dune\"}"); Home h; h.address = "http://x:1"; CHECK(homeRegistered("{\"pairing\":{\"code\":\"012345\"}}", h).code == "012345"); CHECK(homeRegistered("{\"tv_id\":\"ps5_1\",\"name\":\"PS5\",\"token\":\"T\"}", h).linked); Home k; CHECK(k.load(h.save()) && k.token == "T" && k.linked()); CHECK(homeLink(h, { { "state", "{}" } }, 20).body == "{\"publish\":[{\"t\":\"state\",\"p\":{}}],\"wait\":20}"); }
    // json
    Json j; CHECK(Json::parse("{\"a\":[1,\"\\u00e9\\ud83c\\udfac\",null,true],\"b\":{\"c\":-2.5}}", j)); CHECK(j["a"].items[1].text == "é🎬"); CHECK(j["b"].str("c") == "-2.5"); CHECK(j["zz"]["y"].type == Json::Null);
    for (auto s : { "{", "[1,]", "{\"a\"1}", "nul", "\"x", "[1] x", "{\"a\":\"\\u12\"}", "" }) CHECK(!Json::parse(s, j));
    CHECK(!Json::parse(std::string(100000, '['), j));
    CHECK(Json::parse(Json::quote("a\"\\\n"), j) && j.text == "a\"\\\n");
    // m3u
    Library l = parseM3u("\xEF\xBB\xBF#EXTM3U x-tvg-url=\"http://e/x.xml\"\r\n#EXTINF:-1 tvg-id=\"npo1\" tvg-logo=\"http://l/1.png\" group-title=\"NL, basis\",NPO 1, HD\r\nhttp://s/live/1.ts\r\n"
        "#EXTINF:-1,Zonder groep\n#EXTGRP:Extra\n#EXTVLCOPT:x=y\nhttp://s/2\n#EXTINF:-1 group-title=\"Films\",Heat (1995)\nhttp://s/movie/u/p/3.mkv\n"
        "#EXTINF:-1 group-title=\"S\",MobLand S01E02\nhttp://s/series/u/p/12.mp4\n#EXTINF:-1 group-title=\"S\",Mobland S01E01\nhttp://s/series/u/p/11.mp4\nhttp://loose\n");
    CHECK(l.epgUrl == "http://e/x.xml"); CHECK(l.live.size() == 2 && l.live[0].name == "NPO 1, HD" && l.live[0].group == "NL, basis" && l.live[0].epgId == "npo1"); CHECK(l.live[1].group == "Extra");
    CHECK(l.movies.size() == 1 && l.movies[0].title == "Heat" && l.movies[0].year == 1995); CHECK(l.series.size() == 1 && l.series[0].episodes.size() == 2 && l.series[0].episodes[0].number == 1);
    // xtream, with a server that sends ids as text and as numbers
    auto server = [](const std::string& u, bool& ok) -> std::string {
        ok = u.rfind("http://srv:80/player_api.php?username=a%20b&password=p%26w&action=", 0) == 0; auto has = [&](const char* a) { return u.find(std::string("action=") + a) != std::string::npos; };
        if (has("get_live_streams")) return R"J([{"name":"NPO 1","stream_id":7,"category_id":"1","stream_icon":null,"epg_channel_id":"npo1"}])J";
        if (has("get_live_categories")) return R"J([{"category_id":"1","category_name":"NL"}])J";
        if (has("get_vod_streams")) return R"J([{"name":"Dune (2021)","stream_id":"9","category_id":2,"container_extension":"mkv"}])J";
        if (has("get_vod_categories")) return R"J([{"category_id":"2","category_name":"Films"}])J";
        if (has("get_series_info&series_id=5")) return R"J({"episodes":{"2":[{"id":"21","episode_num":1,"title":"x","season":2}],"1":[{"id":"12","episode_num":"2","season":1},{"id":"11","episode_num":"1","season":1,"container_extension":"mkv"}]}})J";
        if (has("get_series")) return R"J([{"name":"Dark","series_id":5,"category_id":"3"}])J";
        return "[]"; };
    Xtream x("srv:80/get.php?x=1", "a b", "p&w", server); Library xl; std::string err;
    CHECK(x.load(xl, err)); CHECK(xl.live[0].group == "NL" && xl.live[0].url == "http://srv:80/live/a%20b/p%26w/7.ts"); CHECK(xl.movies[0].url == "http://srv:80/movie/a%20b/p%26w/9.mkv" && xl.movies[0].group == "Films");
    CHECK(x.loadEpisodes(xl.series[0], err)); CHECK(xl.series[0].episodes.size() == 3 && xl.series[0].episodes[0].id == "x:e11" && xl.series[0].episodes[2].season == 2);
    { std::string S, U, P; CHECK(xtreamLink("http://h:80/get.php?username=a%20b&password=p+w&type=m3u_plus&output=ts", S, U, P) && S == "http://h:80/get.php" && U == "a b" && P == "p+w"); CHECK(!xtreamLink("http://h/list.m3u?username=a&password=b", S, U, P) && !xtreamLink("http://h/get.php?username=a", S, U, P)); }
    Xtream down("srv", "a", "b", [](const std::string&, bool& ok) { ok = false; return std::string(); }); CHECK(!down.load(xl, err) && !err.empty());
    // watched
    History h; Series s; s.title = "MobLand"; for (int n = 1; n <= 3; n++) s.episodes.push_back({ "e" + std::to_string(n), "", "", 1, n });
    CHECK(h.nextEpisode(s) == -1); h.setPosition("e1", 2600, 2700, 100); CHECK(h.seen("e1") && h.nextEpisode(s) == 1); h.setPosition("e2", 600, 2700, 200); CHECK(h.nextEpisode(s) == 1 && h.resumeAt("e2") == 600);
    h.setPosition("e2", 2690, 2700, 300); h.setPosition("e3", 2690, 2700, 400); CHECK(h.nextEpisode(s) == -1);                      // all seen: gone
    s.episodes.push_back({ "sp", "", "", 0, 1 }); CHECK(h.nextEpisode(s) == -1); s.episodes.push_back({ "n1", "", "", 2, 1 }); CHECK(h.nextEpisode(s) == 4);   // a new season: back
    h.setPosition("zap", 5, 2700, 500); CHECK(h.progress("zap") == 0); History h2; CHECK(h2.load(h.save()) && h2.seen("e3") && h2.lastWatched(s) == 400); CHECK(!h2.load("kapot"));
    { Moments m; CHECK(m.lead("dark", 2700) == 30 && m.lead("dark", 80) == 10 && !m.learn("dark", 700, 2700) && !m.learn("dark", 20, 2700)); CHECK(m.learn("dark", 80, 2700) && m.lead("dark", 2700) == 83 && m.lead("other", 2700) == 30);
      Moments n; n.load(m.save()); CHECK(n.learned("dark") && n.lead("dark", 2700) == 83 && m.save().find("dark") == std::string::npos); n.forget("dark"); CHECK(n.lead("dark", 2700) == 30); n.load("kapot"); CHECK(!n.learned("dark")); }
    { std::vector<uint8_t> b((size_t)Credits::W * Credits::H, 0), t = b, film((size_t)Credits::W * Credits::H, 90); for (int y = 40; y < 100; y += 6) for (int x = 60; x < 190; x += 3) t[(size_t)y * Credits::W + x] = 200;
      CHECK(Credits::judge(b) == 0 && Credits::judge(t) == 1 && Credits::judge(film) == -1); auto moon = b; for (int y = 20; y < 40; y++) for (int x = 20; x < 40; x++) moon[(size_t)y * Credits::W + x] = 230; CHECK(Credits::judge(moon) == -1);
      Credits c; for (int i = 0; i < 4; i++) CHECK(!c.look(t)); c.look(film); CHECK(!c.look(t) && !c.look(t) && !c.look(b)); bool on = false; for (int i = 0; i < 3; i++) on = c.look(t); CHECK(on); }
    // Trakt
    CHECK(base64url(sha256("dBjftJeZ4CVP-mB92K27uhbUJU1p1r_wW1gFWFOEjXk")) == "E9Melhoa2OwvFrEMTJguCHaoeK1t8URWbuGJSstw-cM"); CHECK(isoTime("2026-12-27T13:00:00.000Z") == 1798376400);
    auto T = [](const char* s) { Title t = cleanTitle(s); return t.name + "|" + std::to_string(t.year); };
    CHECK(T("[ALL] The Grim Lover (2026)") == "The Grim Lover|2026" && T("|NL| Dune (2021) 4K") == "Dune|2021" && T("NL - Het Diner") == "Het Diner|0" && T("EN: Heat") == "Heat|0" && T("IT") == "IT|0" && T("X-Men (2000)") == "X-Men|2000" && T("UP - Oben (2009)") == "Oben|2009" && T("M3GAN") == "M3GAN|0");
    {
        std::vector<Request> asked; long long clock = 1000; int polls = 0;
        Trakt tr("cid", [&](const Request& r) {
            asked.push_back(r); auto has = [&](const char* x) { return r.url.find(x) != std::string::npos; }; HttpAnswer a; a.status = 200;
            if (has("device/code")) a.body = R"({"device_code":"D","user_code":"AB12","verification_url":"https://trakt.tv/activate","expires_in":600,"interval":5})";
            else if (has("device/token")) { if (!polls++) a.status = 400; else a.body = R"({"access_token":"A1","refresh_token":"R1","expires_in":7776000,"created_at":1000})"; }
            else if (has("oauth/token")) a.body = R"({"access_token":"A2","refresh_token":"R2","expires_in":7776000,"created_at":90000000})";
            else if (has("users/settings")) a.body = R"({"user":{"username":"lars"}})";
            else if (has("/movies/the-fix-2026")) a.status = 404; else if (has("/search/movie")) a.body = R"([{"movie":{"title":"The Holiday Fix","year":2026,"ids":{"trakt":1}}},{"movie":{"title":"The Fix","year":2026,"ids":{"trakt":2}}}])";
            else if (has("/shows/")) a.body = has("progress") ? R"({"seasons":[{"number":1,"episodes":[{"number":1,"completed":true},{"number":2,"completed":false}]}]})" : R"({"title":"MobLand","year":2025,"ids":{"trakt":9}})";
            else if (has("watched/movies")) a.body = R"([{"last_watched_at":"2026-12-01T00:00:00Z","movie":{"title":"Heat","year":1995}}])";
            else if (has("watched/shows")) a.body = R"([{"last_watched_at":"2026-12-02T00:00:00Z","show":{"title":"MobLand","year":2025,"ids":{"trakt":9}}}])";
            else if (has("playback")) a.body = R"([{"type":"movie","progress":40.5,"paused_at":"2026-12-03T00:00:00Z","movie":{"title":"Dune","year":2021,"runtime":150}}])";
            else if (has("scrobble")) a.body = "{}"; else a.status = 500;
            return a; }, [&] { return clock; });
        Trakt::Login l; std::string e; CHECK(tr.begin(l, e) && l.code == "AB12" && asked[0].body.find("code_challenge") != std::string::npos && l.verifier.size() == 64);
        CHECK(tr.poll(l) == Trakt::Wait && tr.poll(l) == Trakt::Linked && tr.user() == "lars"); Trakt again("cid", nullptr, nullptr), other("x", nullptr, nullptr); CHECK(again.load(tr.save()) && again.user() == "lars" && !other.load(tr.save()));
        CHECK(tr.scrobble(Trakt::Stop, { "The Fix", 2026 }, 91) && asked.back().body.find("{\"trakt\":2}") != std::string::npos); CHECK(tr.scrobble(Trakt::Start, { "MobLand", 2025, 1, 3 }, 2) && asked.back().body.find("\"number\":3") != std::string::npos);
        Trakt::Watched w; CHECK(tr.watched(w) && w.movies.count("heat|1995") && w.shows[0].episodes.count({ 1, 1 }) && !w.shows[0].episodes.count({ 1, 2 }) && w.half.size() == 1 && w.half[0].minutes == 150);
        clock = 90000000; tr.scrobble(Trakt::Start, { "The Fix", 2026 }, 1); CHECK(tr.save().find("A2") != std::string::npos); tr.unlink(); CHECK(!tr.linked());
    }
    { std::string e; Fetch f = [](const Request& r) { HttpAnswer a; a.status = 200; if (r.method == "POST") a.body = R"({"link":"https://x/y.srt"})"; else if (r.url == "https://x/y.srt") a.body = "1\n00:00:01,000 --> 00:00:02,000\nHoi\n"; else a.body = R"({"data":[{"attributes":{"release":"A","from_trusted":false,"download_count":5,"files":[{"file_id":11}],"feature_details":{"title":"Heat"}}},{"attributes":{"release":"B","from_trusted":true,"files":[{"file_id":12}],"feature_details":{"title":"Heat"}}},{"attributes":{"release":"C","files":[{"file_id":13}],"feature_details":{"title":"Heat Wave"}}}]})"; return a; };
        auto l = findSubtitles(f, "k", { "Heat", 1995 }, "nl", e); CHECK(l.size() == 2 && l[0].file == 12); CHECK(parseSubtitles(getSubtitle(f, "k", 12, e)).size() == 1); }
    CHECK(base64("SGFsbG8gd2VyZWxk") == "Hallo wereld" && base64("SGk=") == "Hi");
    { Json j; CHECK(Json::parse(R"({"epg_listings":[{"title":"QmVlcg==","description":"","start":"2026-12-27 15:30:00","start_timestamp":"1798381800","stop_timestamp":"1798385700","has_archive":1},{"title":"QWFw","description":"QmVlcg==","start":"2026-12-27 14:25:00","start_timestamp":"1798377900","stop_timestamp":"1798381800"}]})", j)); auto l = parseEpg(j);
      CHECK(l.size() == 2 && l[0].title == "Aap" && programAt(l, 1798381800) == &l[1] && !programAt(l, 5) && l[1].archive); CHECK(archiveUrl("http://h:80/live/a%20b/p/77.ts", l[1], 10) == "http://h:80/timeshift/a%20b/p/55/2026-12-27:15-40/77.ts" && archiveUrl("http://h/x.m3u8", l[1], 0).empty());
      std::map<std::string, Programs> g; parseXmltv("<tv><programme start=\"20261227153000 +0100\" stop=\"20261227160000 +0100\" channel=\"NPO1.nl\"><title lang=\"nl\">Tom &amp; Jerry &#233;</title><desc>x</desc></programme><programme start=\"20261227153000 +0100\" stop=\"20261227160000 +0100\" channel=\"b\"><title>n</title></programme></tv>", { "npo1.nl" }, 0, 1e12, g); CHECK(g.size() == 1 && g["npo1.nl"][0].title == "Tom & Jerry é" && g["npo1.nl"][0].start == 1798381800); }
    {   // favourites: three ways
        std::vector<std::string> there{ "movie1", "show5" }; std::vector<std::string> sent; Trakt tr("cid", [&](const Request& r) { HttpAnswer a; a.status = 200; auto has = [&](const char* x) { return r.url.find(x) != std::string::npos; }; auto in = [&](const char* k) { return std::find(there.begin(), there.end(), k) != there.end(); };
            if (r.method == "POST") { sent.push_back((has("remove") ? "-" : "+") + r.body); a.status = 201; } else if (has("favorites/movies")) a.body = in("movie1") ? R"([{"movie":{"title":"Heat","year":1995,"ids":{"trakt":1}}}])" : "[]"; else if (has("favorites/shows")) a.body = in("show5") ? R"([{"show":{"title":"Dark","year":2017,"ids":{"trakt":5}}}])" : "[]"; else if (has("/movies/dune-2021")) a.body = R"({"title":"Dune","year":2021,"ids":{"trakt":9}})"; else a.status = 404; return a; }, [] { return 1000LL; });
        tr.load(R"({"client":"cid","access":"A","refresh":"","user":"u","expires":0})"); FavoriteState st; std::vector<Favorite> mine{ { Favorite::Movie, "m1", "Heat (1995)", 1995 }, { Favorite::Movie, "m9", "NL - Dune", 2021 }, { Favorite::Channel, "c", "NPO", 0 } }; FavoriteChange ch;
        CHECK(syncFavorites(tr, mine, true, st, ch) && ch.find.size() == 1 && ch.find[0].id == 5 && sent.size() == 1 && sent[0].find("+{\"movies\":[{\"ids\":{\"trakt\":9}}]") == 0 && st.known == std::set<std::string>({ "movie1", "movie9" }));
        there = { "show5" }; st.known.insert("show5"); FavoriteState st2; st2.load(st.save()); ch = {}; sent.clear(); CHECK(syncFavorites(tr, mine, true, st2, ch) && ch.remove == std::vector<std::string>({ "m1", "m9" }) && sent.size() == 1 && sent[0][0] == '-'); ch = {}; sent.clear(); st2.known = { "show5" }; CHECK(syncFavorites(tr, {}, false, st2, ch) && ch.find.size() == 1 && sent.empty()); CHECK(loadFavorites(saveFavorites(mine)).size() == 3 && loadFavorites(saveFavorites(mine))[1].title == "NL - Dune"); }
    { auto f = GroupFilter::parse(""); f.lock.insert("NL | XXX"); CHECK(!f.keep("NL | XXX") && f.locked("NL | XXX") && GroupFilter::adult("NL | XXX") && !GroupFilter::adult("NL | KIDS")); f.open = true; CHECK(f.keep("NL | XXX")); }
    CHECK(drawOrder("NPO 1") == "NPO 1" && drawOrder("سلام: HD 3!") == "!HD 3 :\uFEE1\uFEFC\uFEB3" && drawOrder("PIN سلام", true) == "\uFEE1\uFEFC\uFEB3 PIN" && drawOrder("NL | A.", true) == "NL | A." && drawOrder("AR | سلام HD") == "AR | \uFEE1\uFEFC\uFEB3 HD");
    { Fonts f; CHECK(f.load("assets/fonts")); for (uint32_t c : { 0x1D34u, 0x1D2Cu, 0x25CFu, 0x2726u, 0x15Fu, 0x39Fu, 0xFEE1u, 0x1F1F3u, 0x26Au, 0x2076u }) CHECK(!f.glyph(c, Fonts::SemiBold, 30).a.empty()); CHECK(f.glyph(0xE123, Fonts::SemiBold, 30).advance == 0); CHECK(f.glyph(0x1D34, Fonts::SemiBold, 30).h < f.glyph('H', Fonts::SemiBold, 30).h); }
    { Json j; CHECK(Json::parse(phoneRequest("nl", true, false, false, "Adres"), j) && j["settings"].items.size() == 1 && j["settings"].items[0].str("key") == "home"); auto l = phoneAnswers("{\"items\":[{\"settings\":{\"home\":\" 192.168.1.10 \"}}]}"); CHECK(l.size() == 1 && l[0].home == "192.168.1.10" && l[0].same && l[0].url.empty()); }
    { PhonePage p; Json j; CHECK(Json::parse(phoneRequest("nl", false, false), j) && j["prefill"].str("url").empty() && j["labels"].str("url") == "M3U-link" && j["labels"].str("save") == "Naar PlayStation sturen" && phonePage(R"({"id":"a","secret":"b","url":"https://x/s/a"})", p) && !phonePage("{}", p));
      CHECK(Json::parse(phoneRequest("nl", true, false), j) && j["prefill"].str("url") == "https://ongewijzigd" && j["labels"].str("url").find("al een lijst") != std::string::npos && j["labels"].str("server") == "Server (http://host:poort)");
      auto l = phoneAnswers(R"({"items":[{"type":"xtream","url":"http://h:80","user":"u","pass":"p","groups":"NL, BE","sub":{"key":"K"}},{"settings":{}},{"type":"m3u","url":"https://ongewijzigd","sub":{"key":"L"}}]})"); CHECK(l.size() == 2 && l[0].xtream && !l[0].same && l[0].osKey == "K" && l[1].same && l[1].osKey == "L"); }
    { License l; long long now = 1000000; CHECK(l.state(now) == License::Unknown); auto rq = licenseRequest(l, "ps5-abcdefgh", "1"); CHECK(rq.method == "POST" && rq.body.find("\"platform\":\"ps5\"") != std::string::npos);
        CHECK(l.take(R"({"code":"ABCD-EFGH","status":"trial","ended":null,"trialEnds":173800000,"tester":false,"free":true,"prices":{"6m":"3.99","1y":"5.99","life":"19.99"},"activateUrl":"https://u/activate?code=ABCD-EFGH","serverTime":1000000})", now)); CHECK(l.state(now) == License::Trial && l.daysLeft(now) == 2 && l.price6 == "3.99" && l.state(900000000000) == License::Trial);
        { Usage u; u.add("a", 0, false); CHECK(u.step(false) == 0); u.told(0); CHECK(u.step(false) == -1 && u.step(true) == 5); u.told(5); CHECK(u.step(true) == -1);
          for (int i = 0; i < 60; i++) u.add("a", 1, true); CHECK(!u.trakt && u.step(true) == 1); u.told(1); u.add("a", 5000, true); CHECK(u.seconds == 75); for (int i = 0; i < 800; i++) u.add("a", 15, true);
          CHECK(u.step(true) == 2); u.told(2); CHECK(u.step(true) == 3); u.told(3); CHECK(u.step(true) == 4); u.told(4); Usage v; v.load(u.save()); CHECK(v.day == "a" && v.sent == 63 && v.step(true) == -1); v.add("b", 0, true); CHECK(v.step(true) == 0 && v.trakt && v.seconds == 0); }
        CHECK(laterVersion("0.6.10", "0.6.9") && laterVersion("1.0.0", "0.9.9") && !laterVersion("0.6.7", "0.6.7") && !laterVersion("0.6.6", "0.6.7") && !laterVersion("", "0.6.7") && !laterVersion("0.6.7", "host"));
        License k; CHECK(k.load(l.save()) && k.free && k.url == l.url && k.trialEnds == l.trialEnds); k.free = false; CHECK(k.state(now) == License::Trial && k.state(173800001) == License::Expired);
        CHECK(l.take(R"({"code":"ABCD-EFGH","status":"active","paidUntil":null,"serverTime":5})", 5) && l.state(1e15) == License::Active && licenseRequest(l, "x", "1.2.3").method == "GET" && licenseRequest(l, "x", "1.2.3").url.find("&v=1.2.3") != std::string::npos && paidRequest(l).url.find("&v=") == std::string::npos && !l.take("kapot", 5)); }
    CHECK(groupCode("EU | DE | SPORTS") == "DE" && groupCode("AM | USA | NEWS") == "US" && groupCode("EU | NL | SPORT") == "NL" && groupCode("AM | ARMENIA TV") == "AM" && groupCode("VIP | FORMULA 1") == "VIP" && groupCode("NL | 24/7") == "NL");
    CHECK(groupCode("NL | SPORT") == "NL" && groupCode("|BE| Kids") == "BE" && groupCode("[ALL] Netflix") == "ALL" && groupCode("NEDERLAND HD") == "NL" && groupCode("België") == "BE" && groupCode("NL Sport") == "NL" && groupCode("FINLAND") == "" && groupCode("UFC EVENTS") == "" && groupCode("Films") == "" && groupCode("★ DE ★ Kino") == "DE" && groupCode("4K | x") == "" && groupCode("") == "");
    { auto f = GroupFilter::parse("nl, be"); CHECK(f.text() == "BE, NL" && f.keep("NL | SPORT") && f.keep("|BE| Kids") && !f.keep("DE | SPORT") && !f.keep("FINLAND") && f.keep("Sport (NL)") && !f.keep("Films") && GroupFilter().keep("x")); f.hide.insert("NL | SPORT"); CHECK(!f.keep("NL | SPORT") && f.country("NL | SPORT") && f.keep("NL | KIDS")); f.want.insert("-"); CHECK(f.keep("Films") && !f.keep("TR | X")); }
    { History x; x.follow("5", 10); x.follow("7", 20); x.setSeen("a", 5); x.setElsewhere("b", 100, 200, 9); x.setPosition("c", 100, 5000, 50); x.setSeen("c", 40); History y; CHECK(y.load(x.save()) && y.followed() == std::vector<std::string>({ "7", "5" }) && y.seen("a") && y.resumeAt("b") == 100 && !y.seen("c")); }
    CHECK(episodeName("[ALL] Emily in Paris (2020) S02 E03 - Naar de zon", "[ALL] Emily in Paris") == "Naar de zon" && episodeName("MobLand S01E02", "MobLand") == "" && episodeName("MobLand - Pilot", "MobLand") == "Pilot" && episodeName("Pilot", "MobLand") == "Pilot");
    CHECK(episodeName("Emily in Paris (2020) - S02E03", "Emily in Paris") == "" && episodeName("Darkness", "Dark") == "Darkness" && episodeName("", "Dark") == "" && episodeName("The S1 Secret", "Dark") == "The S1 Secret");
    CHECK(trackOrder({ { "en", "" }, { "tr", "" }, { "nl", "Forced" }, { "nl", "" }, { "de", "" } }, -1, "nl", "nl") == std::vector<int>({ 3, 2, 0, 1, 4 }) && trackOrder({ { "en", "" }, { "tr", "" }, { "nl", "" } }, 1, "nl", "nl") == std::vector<int>({ 1, 2, 0 }));
    // subtitles
    auto cues = parseSubtitles("1\r\n00:00:01,500 --> 00:00:03,000\r\n<i>Hallo</i>\r\nwereld\r\n\r\n2\r\n00:01:00.5 --> 00:01:02.000 align:start\r\n{\\an8}Dag\r\n"); CHECK(cues.size() == 2 && cues[0].text == "Hallo\nwereld" && cues[1].from == 60500 && cues[1].text == "Dag");
    CHECK(cueAt(cues, 1500) == &cues[0] && !cueAt(cues, 3000) && !cueAt(cues, 0)); CHECK(parseSubtitles("WEBVTT\n\n00:01.000 --> 00:02.000\nx\n").size() == 1);
    // screens
    std::string played; double from = -1; App a({ nullptr, [&](const Play& p) { played = p.title; from = p.from; }, nullptr, nullptr, nullptr, nullptr, [] { return 0LL; }, nullptr });
    std::string m = "#EXTM3U\n"; for (int g = 0; g < 20; g++) for (int n = 0; n < 25; n++) m += "#EXTINF:-1 group-title=\"Groep " + std::to_string(g) + "\",Zender " + std::to_string(g) + "-" + std::to_string(n) + "\nhttp://s/" + std::to_string(g * 100 + n) + "\n";
    for (int n = 0; n < 12; n++) m += "#EXTINF:-1 group-title=\"Films\",Film " + std::to_string(n) + "\nhttp://s/f" + std::to_string(n) + ".mp4\n";
    for (int n = 1; n < 4; n++) m += "#EXTINF:-1 group-title=\"Series\",MobLand S01E0" + std::to_string(n) + "\nhttp://s/a" + std::to_string(n) + ".mp4\n"; a.setLibrary(parseM3u(m));
    auto K = [&](std::initializer_list<Key> ks) { for (Key k : ks) a.key(k); };
    K({ Key::Right, Key::Right, Key::Right, Key::Ok }); CHECK(a.screen() == App::Live); K({ Key::Right, Key::Down, Key::Ok }); CHECK(played == "Zender 0-7"); { Play p; CHECK(a.zap(1, p) && p.title == "Zender 0-8" && a.zap(-9, p) && p.title == "Zender 0-24" && a.zap(8, p) && p.title == "Zender 0-7" && p.sub == "Groep 0"); }
    K({ Key::Categories, Key::Down, Key::Right, Key::Ok }); CHECK(a.focusedTitle() == "Zender 4-0"); K({ Key::Down, Key::Down, Key::Down, Key::Down, Key::Down, Key::Right, Key::Up }); CHECK(a.focusedTitle() == "Zender 5-0");
    K({ Key::Back, Key::Left, Key::Left, Key::Ok }); CHECK(a.screen() == App::Movies && a.focusedTitle() == "Film 0"); for (int n = 0; n < 30; n++) a.key(Key::Right); CHECK(a.focusedTitle() == "Film 11"); a.history.setPosition("http://s/f11.mp4", 600, 6000, 5); K({ Key::Ok, Key::Ok }); CHECK(played == "Film 11" && from == 600); K({ Key::Right, Key::Ok }); CHECK(from == 0);
    K({ Key::Back, Key::Up, Key::Back, Key::Right, Key::Ok }); CHECK(a.focusedTitle() == "MobLand"); a.history.setPosition("http://s/a1.mp4", 2690, 2700, 9); K({ Key::Ok, Key::Ok }); CHECK(played == "MobLand"); { Play p; CHECK(a.nextEpisode(p) && p.sub == "S1 E3" && !a.nextEpisode(p)); }
    a.key(Key::Settings); { Section one, two; one.title = "Een"; one.rows = { { "x", "X", "1" }, { "y", "Y", "2" }, { "z", "Z", "3", Setting::Cycle } }; two.title = "Twee"; a.setSettings({ one, two }); } std::string set; a.onSetting = [&](const std::string& id, int) { set = id; a.choose("lang", "Taal", { "nl", "en", "de" }, 1); }; int got = -1; a.onChoice = [&](const std::string&, int i) { got = i; };
    { Fonts fn; fn.load("assets/fonts"); Canvas cv(1920, 1080, fn); a.draw(cv); CHECK(!a.point(900, 1000) && a.point(900, 380)); a.click(900, 200); CHECK(set == "x"); a.draw(cv); a.click(5, 5); a.draw(cv); int dir = 0; a.onSetting = [&](const std::string& id, int d) { set = id; dir = d; }; a.click(1765, 380); CHECK(set == "z" && dir == 1); K({ Key::Left }); CHECK(dir == -1); K({ Key::Back });
      std::vector<int> ch; a.onChoice = [&](const std::string&, int i) { ch.push_back(i); }; a.choose("m", "Landen", { "NL", "BE" }, 0, { false, true }); K({ Key::Ok }); CHECK(a.isTicked(0)); K({ Key::Down, Key::Ok }); CHECK(!a.isTicked(1)); K({ Key::Back }); CHECK(ch == std::vector<int>({ 0, 1, -1 }));
      a.onChoice = [&](const std::string&, int i) { got = i; }; a.onSetting = [&](const std::string& id, int) { set = id; a.choose("lang", "Taal", { "nl", "en", "de" }, 1); }; }
    K({ Key::Right, Key::Down, Key::Ok }); CHECK(set == "y" && a.screen() == App::Options); K({ Key::Down, Key::Ok }); CHECK(got == 2); K({ Key::Back, Key::Back }); CHECK(a.screen() == App::Details);
    { // seasons: a row of its own above the episodes
        App b({ nullptr, [&](const Play& p) { played = p.sub; }, nullptr, nullptr, nullptr, nullptr, [] { return 0LL; }, nullptr }); std::string l = "#EXTM3U\n";
        for (int q = 1; q < 14; q++) for (int n = 1; n < 4; n++) l += "#EXTINF:-1 group-title=\"Series\",Dark S" + std::to_string(q) + "E0" + std::to_string(n) + " - Deel " + std::to_string(n) + "\nhttp://s/" + std::to_string(q) + "-" + std::to_string(n) + ".mp4\n";
        b.setLibrary(parseM3u(l)); auto B = [&](std::initializer_list<Key> ks) { for (Key k : ks) b.key(k); }; Fonts fn; fn.load("assets/fonts"); Canvas cv(1920, 1080, fn);
        b.history.setPosition("http://s/2-1.mp4", 2690, 2700, 9); b.history.setSeen("http://s/2-1.mp4", 9);
        B({ Key::Right, Key::Ok, Key::Ok }); CHECK(b.screen() == App::Details); B({ Key::Down, Key::Left, Key::Right, Key::Down, Key::Ok }); CHECK(played.rfind("S", 0) == 0);
        B({ Key::Up }); for (int i = 0; i < 20; i++) b.key(Key::PageUp); B({ Key::Down, Key::Ok }); CHECK(played == "S1 E1 · Deel 1"); B({ Key::Up, Key::Right, Key::Down, Key::Ok }); CHECK(played == "S2 E2 · Deel 2"); b.history.setSeen("http://s/2-2.mp4", 9); B({ Key::Left }); played = ""; B({ Key::Left }); B({ Key::Right, Key::Ok }); CHECK(played == "S2 E1 · Deel 1");       // the first one not seen
        for (int i = 0; i < 20; i++) b.key(Key::PageDown); b.key(Key::Ok); CHECK(played == "S13 E1 · Deel 1"); b.draw(cv); b.click(210, 600); b.draw(cv); B({ Key::Down, Key::Ok }); CHECK(played.rfind("S", 0) == 0 && played != "S13 E1 · Deel 1");
        B({ Key::Up, Key::Up, Key::Ok }); CHECK(played.rfind("S", 0) == 0); B({ Key::Back }); CHECK(b.screen() == App::Shows);
    }
    std::printf(bad ? "%d checks failed\n" : "all checks passed\n", bad); return bad != 0;
}
