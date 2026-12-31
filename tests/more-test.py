# Search, favourites with Trakt, guide, watching back, actors, reviews, sleep timer and PIN against a made-up provider: more-test.py <program> <media> [folder for pictures]
import base64, http.server, json, os, re, signal, subprocess, sys, tempfile, threading, time, urllib.parse
prog, media = sys.argv[1:3]; shots = sys.argv[3] if len(sys.argv) > 3 else None; bad = 0; asked = []; posts = []; fav = {"movies": [], "shows": [{"show": {"title": "Serie Vier", "year": 2020, "ids": {"trakt": 204}}}]}
def check(c, m):
    global bad; print(("OK   " if c else "FAIL ") + m, flush=True); bad += not c
b64 = lambda s: base64.b64encode(s.encode()).decode(); half = lambda t: int(t) // 1800 * 1800
def epg(days):
    n = half(time.time()); o = []
    for k in range(-48 * days, 48 * days or 4):
        a = n + k * 1800; o.append({"title": b64(f"Programma {k}"), "description": b64("Waar het over gaat."), "start": time.strftime("%Y-%m-%d %H:%M:%S", time.localtime(a)), "start_timestamp": str(a), "stop_timestamp": str(a + 1800), "has_archive": int(k < 0)})
    return {"epg_listings": o}
def api(q):
    a = q.get("action", [""])[0]
    if not a: return {"user_info": {"auth": 1, "status": "Active", "max_connections": "1"}, "server_info": {"timezone": "Europe/Amsterdam"}}
    if a == "get_live_categories": return [{"category_id": "1", "category_name": "NL | Algemeen"}, {"category_id": "2", "category_name": "XXX | Adult"}]
    if a == "get_vod_categories": return [{"category_id": "5", "category_name": "NL | Films"}, {"category_id": "6", "category_name": "Adults 18+"}]
    if a == "get_series_categories": return [{"category_id": "7", "category_name": "NL | Series"}]
    if a == "get_live_streams": return [{"name": f"Zender {k}", "stream_id": k, "category_id": "1" if k < 15 else "2", "stream_icon": "", "epg_channel_id": "", "tv_archive": 1, "tv_archive_duration": "5"} for k in range(1, 18)]
    if a == "get_vod_streams": return [{"name": n, "stream_id": 100 + k, "category_id": "6" if "Geheim" in n else "5", "stream_icon": "", "container_extension": "mkv", "added": str(1000 - k)} for k, n in enumerate(["Amélie (2001)", "Dune (2021)", "Dune: Part Two (2024)", "Geheim (2020)", "Heat (1995)", "Zomer (2022)"])]
    if a == "get_series": return [{"name": f"Serie {n}", "series_id": 200 + k, "category_id": "7", "cover": "", "releaseDate": "2020-01-01", "last_modified": "5"} for k, n in enumerate(["Een", "Twee", "Drie", "Drieënhalf", "Vier"])]
    if a == "get_short_epg": return epg(0)
    if a == "get_simple_data_table": return epg(3)
    return {}
def web(h, body):
    p = h.path; j = lambda x: (200, json.dumps(x))
    if "ultimateiptvapp.com/api/" in p: return j({"code": "ABCD-EFGH", "status": "trial", "trialEnds": int(time.time() * 1000) + 86400000, "free": True, "prices": {}, "serverTime": int(time.time() * 1000)})
    if "users/settings" in p: return j({"user": {"username": "u"}})
    if "/sync/favorites" in p:
        if h.command == "GET": return j(fav["movies" if "/movies" in p else "shows"])
        posts.append(("remove" in p, json.loads(body))); return (201, "{}")
    if "/sync/" in p: return j([])
    if "/comments/" in p: return j([{"comment": "Prachtige film.\nEcht waar, " + "nog een keer gezien en weer mooi. " * 12, "likes": 5, "user": {"username": "kijker1"}, "user_stats": {"rating": 9}, "spoiler": False}, {"comment": "Hij sterft", "likes": 1, "user": {"username": "k2"}, "spoiler": True}])
    if "/people/zendaya/movies" in p: return j({"cast": [{"movie": {"title": t, "year": y, "ids": {"trakt": 1}}} for t, y in [("Dune", 2021), ("Dune: Part Two", 2024), ("Bestaat Niet", 2000)]]})
    if "/people/zendaya/shows" in p: return j({"cast": [{"show": {"title": "Serie Twee", "year": 2020, "ids": {"trakt": 1}}}]})
    if "/people" in p: return j({"cast": [{"person": {"name": "Zendaya", "ids": {"slug": "zendaya"}}, "characters": ["Chani"]}, {"person": {"name": "Ander", "ids": {"slug": "ander"}}, "characters": ["X"]}]})
    m = re.search(r"/movies/([a-z0-9-]+)(\?|$)", p)
    if m: return j({"title": "Dune", "year": 2021, "ids": {"trakt": 77}, "overview": "Zand.", "runtime": 155, "genres": ["drama"]})
    return 404, "{}"
class H(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"
    def log_message(self, *a): pass
    def do_POST(self): self.do_GET()
    def answer(self, c, b): b = b.encode(); self.send_response(c); self.send_header("Content-Length", str(len(b))); self.end_headers(); self.wfile.write(b)
    def do_GET(self):
        if self.path.startswith("/web/"): return self.answer(*web(self, self.rfile.read(int(self.headers.get("Content-Length") or 0)).decode()))
        u = urllib.parse.urlparse(self.path); asked.append(self.path)
        if u.path == "/player_api.php": return self.answer(200, json.dumps(api(urllib.parse.parse_qs(u.query))))
        n = "live576.ts" if u.path.startswith(("/live/", "/timeshift/")) else "film.mkv" if u.path.startswith("/movie/") else ""
        if not n: return self.answer(404, "")
        p = os.path.join(media, n); size = os.path.getsize(p); f = open(p, "rb")
        try:
            m = re.match(r"bytes=(\d+)-", self.headers.get("Range", "")) if n[0] == "f" else None; a = int(m[1]) if m else 0; f.seek(a); self.send_response(206 if m else 200)
            if m: self.send_header("Content-Range", f"bytes {a}-{size-1}/{size}")
            if n[0] == "f": self.send_header("Accept-Ranges", "bytes"); self.send_header("Content-Length", str(size - a))
            else: self.send_header("Connection", "close"); self.close_connection = True
            self.end_headers(); t = time.time(); sent = 0
            while d := f.read(18800):
                self.wfile.write(d); sent += len(d)
                if n[0] == "l": time.sleep(max(0, (sent - size / 60) / (size / 90) - (time.time() - t)))
        except (BrokenPipeError, ConnectionResetError): pass
s = http.server.ThreadingHTTPServer(("127.0.0.1", 0), H); s.daemon_threads = True; threading.Thread(target=s.serve_forever, daemon=True).start(); base = f"http://127.0.0.1:{s.server_port}"
d = tempfile.mkdtemp(); json.dump({"url": base + "/get.php?username=u&password=p&type=m3u_plus&output=ts", "lang": "nl"}, open(d + "/settings.json", "w"))
cid = re.search(r'TRAKT_ID[^"]*"([^"]+)"', open(os.path.join(os.path.dirname(__file__), "../platform/sdl/config.hpp")).read())[1]
json.dump({"client": cid, "access": "TOK", "refresh": "R", "user": "u", "expires": int(time.time()) + 9999999}, open(d + "/trakt.json", "w")); json.dump([[1, "oud", "Bestaat niet meer", 1999]], open(d + "/favorites.json", "w"))
env = dict(os.environ, ULTIMATEIPTV_DATA=d, ULTIMATEIPTV_KEYS=d + "/keys", ULTIMATEIPTV_WEB=base + "/web", SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy", ASAN_OPTIONS="detect_leaks=0")
start = lambda: subprocess.Popen([prog], env=env, stdout=subprocess.DEVNULL, stderr=open(d + "/err", "a")); p = start()
log = lambda: open(d + "/log.txt").read() if os.path.exists(d + "/log.txt") else ""
def send(x):
    open(d + "/k", "w").write(x); os.rename(d + "/k", d + "/keys"); t = time.time()
    while os.path.exists(d + "/keys") and time.time() - t < 4 and p.poll() is None: time.sleep(.02)
def keys(k, wait=.4):
    for x in k: send(x)
    time.sleep(wait)
def mouse(x, y, click=False): send(f"@{x},{y}" + ("!" if click else "")); time.sleep(.35)
def until(t, n=15, at=0):
    e = time.time() + n
    while time.time() < e:
        if t in log()[at:]: return True
        time.sleep(.1)
    return False
def when(f, n=12):
    e = time.time() + n
    while time.time() < e:
        if f(): return True
        time.sleep(.1)
    return False
def shot(name):
    keys("s", .3)
    if shots:
        from PIL import Image; Image.frombytes("RGB", (1920, 1080), open(d + "/screen.raw", "rb").read(), "raw", "BGRX").resize((960, 540)).save(f"{shots}/{name}.png")
favs = lambda: [x[1] for x in json.load(open(d + "/favorites.json"))]
rail = lambda i: mouse(76, 150 + i * 108 + 45, True)
def word(t):                                                           # with the pointer on the keyboard
    for c in t: i = "abcdefghijklmnopqrstuvwxyz0123456789".index(c); mouse(200 + i % 6 * 84 + 38, 170 + i // 6 * 84 + 38, True)
check(until("6 movies, 5 series", 20), "provider"); time.sleep(1); shot("n-menu"); keys("ro", 1); rail(0); word("dune"); shot("n-search"); keys("u")
mouse(890, 330, True); time.sleep(1.5); shot("n-details"); a = len(log()); mouse(1700, 900); keys("lro", .2); keys("f", .2); keys("f", .5); check(len(favs()) == 2, f"favourite with the button and off and on again {favs()}")
check(when(lambda: any(not r and x["movies"] == [{"ids": {"trakt": 77}}] for r, x in posts), 30), f"favourite goes to Trakt {posts}"); check(when(lambda: any("204" in x for x in favs()), 5), f"favourite of Trakt is here {favs()}")
fav["movies"] = [{"movie": {"title": "Dune", "year": 2021, "ids": {"trakt": 77}}}]
keys("ro", 2); shot("n-reviews"); check("reviews: 2" in log(), "reviews"); keys("r", .3); shot("n-reviews2"); keys("b", .2); keys("do", 2); shot("n-person"); check("roles: 4" in log(), "what somebody plays in"); keys("ro", 1); shot("n-person-title"); keys("b"); keys("b"); shot("n-back-on-cast"); keys("bb")
rail(1); time.sleep(.5); shot("n-favourites-row"); rail(3); time.sleep(2.5); shot("n-live"); check(any("get_short_epg" in x for x in asked), "now on the channels"); keys("f", .5); shot("n-live-favourite")
rail(4); time.sleep(3); shot("n-guide"); check(any("get_simple_data_table" in x for x in asked), "guide of the whole day"); keys("c", .3); shot("n-guide-groups"); keys("b", .2); keys("dll", .5); shot("n-guide-back"); a = len(log()); keys("o"); check(until("first picture", 15, a) and any(x.startswith("/timeshift/u/p/30/") for x in asked), "watching back"); time.sleep(.5); shot("n-archive"); n = len(asked)
keys("rrrrrrrrrrrr", 1); check(when(lambda: any(re.match(r"/timeshift/u/p/2\d/", x) for x in asked[n:]), 8), f"jumping while watching back {asked[n:][-3:]}"); time.sleep(2); shot("n-archive-jump"); keys("b", 1); keys("b", .3)
rail(3); a = len(log()); keys("do"); until("first picture", 12, a); time.sleep(1); keys("d", .1); time.sleep(3); shot("n-playing"); keys("c", .4); keys("dddddddd", .3); shot("n-sleep"); keys("o", .5); shot("n-sleep-on"); keys("bb", 1)
send("m"); time.sleep(.4); mouse(200, 210 + 94 * 5, True); shot("n-pin-settings"); mouse(900, 300, True); shot("n-pin"); keys("uoooo", .4); keys("oooo", .6); pr = json.load(open(d + "/prefs.json")); check(pr["pin"] and "1111" not in pr["pin"] and pr["liveLock"] == ["XXX | Adult"] and pr["filmsLock"] == ["Adults 18+"], f"PIN: adult groups protected at once"); shot("n-pin-on")
keys("bb"); rail(0); mouse(616, 712, True); word("geheim"); shot("n-search-locked"); keys("b"); send("m"); time.sleep(.3); mouse(200, 210 + 94 * 5, True); mouse(900, 300, True); keys("doooo", .3); shot("n-pin-wrong"); mouse(900, 300, True); keys("uoooo", .5); shot("n-pin-open"); keys("bb"); rail(0); word("geheim"); shot("n-search-open")
fav["movies"] = []; q = len(posts); p.send_signal(signal.SIGTERM); rc = p.wait(15); check(rc == 0, "closes cleanly"); p = start(); time.sleep(1); check(until("favourites with trakt: ok", 45), "again with Trakt"); check(when(lambda: not any("101" in x for x in favs()), 5) and any("204" in x for x in favs()) and len(posts) == q, f"taken away at Trakt: gone here {favs()}")
time.sleep(.5); keys("s"); p.send_signal(signal.SIGTERM); p.wait(15); e = open(d + "/err").read(); check("ERROR" not in e and "runtime error" not in e, "no memory errors " + e[:2500]); check("/u/p/" not in log() and "password" not in log(), "no account in the log")
if bad: print(log()[-6000:])
print("all good" if not bad else f"{bad} failed"); sys.exit(bad)
