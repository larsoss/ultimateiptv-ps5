# Plays real streams with the PC build, without a screen: play-test.py <program> <folder with film.mkv live1080i.ts live576.ts hevc.mp4> [folder for pictures]
import http.server, json, os, re, signal, subprocess, sys, tempfile, threading, time
prog, media = sys.argv[1:3]; shots = sys.argv[3] if len(sys.argv) > 3 else None; bad = 0; opened = []; busy = [0]; most = [0]; cut = {"on": False}
def check(c, m):
    global bad; print(("OK   " if c else "FAIL ") + m, flush=True); bad += not c
trakt = []; polls = [0]; gone = [False]
def web(h, body):                                   # plays Trakt and OpenSubtitles
    p = h.path; trakt.append((h.command, p, body, h.headers.get("Authorization")))
    j = lambda x: (200, json.dumps(x))
    if "device/code" in p: return j({"device_code": "D", "user_code": "8F3K2A9B", "verification_url": "https://trakt.tv/activate", "expires_in": 600, "interval": 1})
    if "device/token" in p: polls[0] += 1; return (400, "{}") if polls[0] < 3 else j({"access_token": "TOK", "refresh_token": "R", "expires_in": 7776000, "created_at": int(time.time())})
    if "ultimateiptvapp.com/api/" in p: return j({"code": "ABCD-EFGH", "status": "expired" if gone[0] else "trial", "ended": "trial" if gone[0] else None, "trialEnds": int(time.time() * 1000) + 5 * 86400000, "free": not gone[0], "tester": False, "prices": {"6m": "3.99", "1y": "5.99", "life": "19.99"}, "activateUrl": "https://ultimateiptvapp.com/activate?code=ABCD-EFGH", "serverTime": int(time.time() * 1000)})
    if "users/settings" in p: return j({"user": {"username": "testlars"}})
    if "watched/movies" in p: return j([{"last_watched_at": "2026-12-01T00:00:00Z", "movie": {"title": "Hevc", "year": 0, "ids": {"trakt": 5}}}])
    if "watched/shows" in p: return j([{"last_watched_at": "2026-12-02T00:00:00Z", "show": {"title": "Serie", "ids": {"trakt": 9}}}])
    if "progress/watched" in p: return j({"seasons": [{"number": 1, "episodes": [{"number": 1, "completed": True}, {"number": 2, "completed": False}]}]})
    if "sync/playback" in p: return j([])
    pic = lambda n: [f"http://127.0.0.1:{h.server.server_port}/file/{n}"]
    if "/people" in p: return j({"cast": [{"person": {"name": f"Speler {k}", "images": {"headshot": pic("face.webp") if k % 2 else []}}, "characters": [f"Rol {k}"]} for k in range(1, 12)]})
    if "/translations/nl" in p: return j([{"overview": "Een lange beschrijving in het Nederlands van een film die niet bestaat, zodat te zien is hoe de tekst over meer regels loopt. Een man zoekt zijn hond, vindt een schat en verliest daarna weer alles. Zijn zus weet er meer van, maar zegt niets."}])
    if "/ratings" in p: return j({"imdb": {"rating": 7.31, "votes": 9000}, "trakt": {"rating": 6.1, "votes": 50}})
    if "extended=full" in p and "/sync/" not in p: return j({"title": "x", "overview": "English text", "runtime": 118, "genres": ["comedy", "drama"], "images": {"fanart": pic("back.webp")}})
    if "/movies/film-2024" in p: return j({"title": "Film", "year": 2024, "ids": {"trakt": 77}})
    if "/search/show" in p: return j([{"show": {"title": "Serie", "year": 2020, "ids": {"trakt": 9}}}])
    if "/scrobble/" in p: return (201, "{}")
    if "/subtitles?" in p: return j({"data": [{"attributes": {"release": "Hevc.WEB", "files": [{"file_id": 12}], "feature_details": {"title": "Hevc"}}}]})
    if p.endswith("/download"): return j({"link": "https://dl.example/x.srt"})
    if p.endswith("x.srt"): return 200, "1\n00:00:00,500 --> 00:00:50,000\nVan internet gehaald\n"
    return 404, "{}"
class H(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"
    def log_message(self, *a): pass
    def do_POST(self): self.do_GET()
    def do_GET(self):
        if self.path.startswith("/web/"):
            n = int(self.headers.get("Content-Length") or 0); c, b = web(self, self.rfile.read(n).decode()); b = b.encode(); self.send_response(c); self.send_header("Content-Length", str(len(b))); self.end_headers(); self.wfile.write(b); return
        n = self.path.split("/")[-1]; p = os.path.join(media, n)
        if n == "list.m3u":
            base = f"http://127.0.0.1:{self.server.server_port}"
            b = "#EXTM3U\n" + "".join(f'#EXTINF:-1 group-title="{"DE | Kino" if t == "Duits" else "NL | Test"}",{t}\n{base}/{u}\n' for t, u in [("Duits", "live/none.ts"), ("Een", "live/live1080i.ts"), ("Twee", "live/live576.ts"), ("Weg", "live/none.ts"), ("Knip", "cut/live576.ts")]) + "".join(f'#EXTINF:-1 group-title="{g}",{t}\n{base}/{u}\n' for g, t, u in [("Films", "Film (2024)", "file/film.mkv"), ("Films", "Hevc", "file/hevc.mp4"), ("Series", "Serie S01E01", "file/a/hevc.mp4"), ("Series", "Serie S01E02", "file/b/hevc.mp4")])
            b = b.encode(); self.send_response(200); self.send_header("Content-Length", str(len(b))); self.end_headers(); self.wfile.write(b); return
        if not os.path.exists(p): self.send_response(403); self.send_header("Content-Length", "0"); self.end_headers(); return
        size = os.path.getsize(p); opened.append(self.path); f = open(p, "rb")
        try:
            if "/file/" in self.path:
                m = re.match(r"bytes=(\d+)-", self.headers.get("Range", "")); a = int(m[1]) if m else 0; f.seek(a); self.send_response(206 if m else 200)
                if m: self.send_header("Content-Range", f"bytes {a}-{size-1}/{size}")
                self.send_header("Accept-Ranges", "bytes"); self.send_header("Content-Length", str(size - a)); self.end_headers()
                while d := f.read(65536): self.wfile.write(d)
                return
            busy[0] += 1; most[0] = max(most[0], busy[0]); self.send_response(200); self.send_header("Connection", "close"); self.end_headers(); self.close_connection = True; rate = size / 90; t = time.time(); sent = 0
            try:
                while d := f.read(188 * 100):
                    if "/cut/" in self.path and time.time() - t > 4: break
                    self.wfile.write(d); sent += len(d); time.sleep(max(0, (sent - rate * 1.5) / rate - (time.time() - t)))
            finally: busy[0] -= 1
        except (BrokenPipeError, ConnectionResetError): pass
s = http.server.ThreadingHTTPServer(("127.0.0.1", 0), H); s.daemon_threads = True; threading.Thread(target=s.serve_forever, daemon=True).start()
d = tempfile.mkdtemp(); json.dump({"url": f"http://127.0.0.1:{s.server_port}/list.m3u", "lang": "nl", "oskey": "K"}, open(d + "/settings.json", "w"))
env = dict(os.environ, ULTIMATEIPTV_DATA=d, ULTIMATEIPTV_KEYS=d + "/keys", ULTIMATEIPTV_WEB=f"http://127.0.0.1:{s.server_port}/web", SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy", ASAN_OPTIONS="detect_leaks=0")
start = lambda: subprocess.Popen([prog], env=env, stdout=subprocess.DEVNULL, stderr=open(d + "/err", "a"))
p = start()
log = lambda: open(d + "/log.txt").read() if os.path.exists(d + "/log.txt") else ""
def keys(k, wait=.4):
    for x in k:
        open(d + "/k", "w").write(x); os.rename(d + "/k", d + "/keys"); t = time.time()
        while os.path.exists(d + "/keys") and time.time() - t < 3 and p.poll() is None: time.sleep(.02)
    time.sleep(wait)
def until(t, n=15, at=0):
    e = time.time() + n
    while time.time() < e:
        if t in log()[at:]: return True
        time.sleep(.1)
    return False
def shot(name):
    n = log().count("screen\n"); keys("s", .3)
    if shots:
        from PIL import Image; Image.frombytes("RGB", (1920, 1080), open(d + "/screen.raw", "rb").read(), "raw", "BGRX").resize((960, 540)).save(f"{shots}/{name}.png")
def pos(): return json.load(open(d + "/history.json"))
def closed(at): until("player: closed", 10, at); m = re.search(r"closed, (\d+) pictures shown, (\d+) skipped", log()[at:]); return (int(m[1]), int(m[2])) if m else (0, 0)
check(until("5 channels, 2 movies, 1 series"), "playlist"); check(until("licence: trial, free test") and '"platform": "ps5"' in json.dumps(json.loads([x[2] for x in trakt if x[1].endswith("/register")][0])), "licence: free test version"); time.sleep(.5); shot("menu")
def mouse(x, y, click=False): open(d + "/k", "w").write(f"@{x},{y}" + ("!" if click else "")); os.rename(d + "/k", d + "/keys"); time.sleep(.35)
prefs = lambda: json.load(open(d + "/prefs.json"))
mouse(1500, 60, True); shot("settings-list"); mouse(900, 440); shot("pointer"); mouse(900, 440, True); shot("countries"); keys("d", .1); keys("o", .1); keys("b", .3); check(prefs()["live"] == "NL", "countries: only NL"); shot("settings-nl")
keys("do", .2); shot("groups"); keys("b"); mouse(200, 210 + 94, True); keys("r", .1); keys("d", .1); keys("r", .1); check(prefs()["startLast"] == 1, "start with the last channel"); shot("settings-display"); mouse(200, 210 + 94 * 4, True); shot("settings-about"); keys("ro", .3); shot("license"); keys("bbb", .2)
keys("mddrd", .3); shot("settings-subtitles"); keys("bdr", .2); a = len(log()); keys("o", 1.5); shot("trakt-link"); check(until("trakt: linked", 15, a) and until("1 movies and 1 series in this playlist", 10, a), "Trakt: linked with a code, titles matched"); time.sleep(.5); shot("trakt-linked"); keys("bbd"); check("8F3K" not in log(), "no code in the log")
keys("u"); keys("mddro", .3); shot("choice"); keys("bbb"); keys("lll"); keys("o", 2.2); shot("movies-seen"); keys("o", 1.5); shot("details-movie"); keys("bb"); keys("r"); keys("oo", 2); shot("details-series"); keys("bb"); keys("l"); keys("rro")
a = len(log()); keys("o"); check(until("first picture", 12, a) and "interlaced" in log()[a:], "1080i channel"); time.sleep(6); shot("live"); a2 = len(log()); keys("u"); n = closed(a2); check(n[0] > 180, f"1080i runs: {n[0]} pictures in 6 s, {n[1]} skipped")
check(until("720x576", 10, a2) and until("first picture", 10, a2), "next channel"); time.sleep(5); shot("live576"); a = len(log()); keys("d", 0); check(until("1920x1080", 10, a), "previous channel"); check(most[0] <= 2, f"closes the old connection first ({most[0]})")
a = len(log()); keys("uu"); check(until("gave up", 25, a), "channel that does not work: message"); shot("failed"); a = len(log()); keys("u"); check(until("first picture", 10, a), "next channel after a broken one"); time.sleep(11); check(log()[a:].count("opened in") >= 2, "connection lost: comes back by itself")
a = len(log()); keys("b"); closed(a); keys("bllo")
a = len(log()); keys("oo"); check(until("first picture", 10, a), "movie"); time.sleep(2); shot("movie-subtitles"); keys("c"); shot("tracks")
a = len(log()); keys("dodd"); keys("do", 1.5); check("jump" not in log()[a:], "other sound and subtitles"); keys("b", .2); shot("other-subtitles")
mouse(960, 1000); shot("bar-pointer"); mouse(780, 1002, True); time.sleep(2.5); shot("bar-clicked"); mouse(1450, 870, True); shot("tracks-pointer"); mouse(300, 500, True); mouse(300, 500, True); mouse(250, 1002, True); time.sleep(2); keys("l", 2); a = len(log()); keys("rrr", 2.5); keys("o", .5); shot("paused"); q = [v for k, v in pos().items() if "film.mkv" in k][0][0]; check(30 <= q <= 50, f"three times 10 s on: {q}"); keys("lll", 3); keys("o", .6); q2 = [v for k, v in pos().items() if "film.mkv" in k][0][0]; check(q - 32 < q2 < q - 15 or q2 < 15, f"and back: {q2}"); keys(">", 4); keys("b", 1); q = [v for k, v in pos().items() if "film.mkv" in k][0]; sc = [(p.split("/")[-1], json.loads(b)) for m, p, b, au in trakt if "/scrobble/" in p]
check([x[0] for x in sc][:3] == ["start", "pause", "start"] and sc[-1][0] == "stop" and 60 < sc[-1][1]["progress"] < 80 and sc[-1][1]["movie"]["ids"]["trakt"] == 77 and all(x[3] == "Bearer TOK" for x in trakt if "/scrobble/" in x[1]), f"Trakt hears what plays: {[(x[0], round(x[1]['progress'])) for x in sc]}")
check(q[0] > 300, f"five minutes on {q}"); keys("b"); a = len(log()); keys("droo"); check(until("first picture", 15, a) and "hevc" in log()[a:], "10-bit hevc, wide picture"); check(until("subtitle: ", 10, a), "subtitles from the internet by themselves"); time.sleep(1); shot("hevc"); keys("c", .3); shot("online-menu"); keys("bb"); closed(a); keys("bb")
keys("ro"); keys("o"); a = len(log()); keys("dlo"); check(until("first picture", 10, a), "episode"); keys(">", 1); time.sleep(8); check(log()[a:].count("first picture") == 2 and any("/b/" in o for o in opened), "next episode by itself"); keys("b"); a = 0
a = len(log()); gone[0] = True; keys("bbbb", .2); a = 0; os.path.exists(d + "/keys") and os.remove(d + "/keys"); p.send_signal(signal.SIGTERM); rc = p.wait(15); check(rc == 0, f"closes cleanly {rc}"); e = open(d + "/err").read(); check("ERROR" not in e and "runtime error" not in e, "no memory errors " + e[:1500])
logs = [log()]; gone[0] = False; p = start(); time.sleep(1); check(until("first picture", 15), "starts with the last channel"); p.send_signal(signal.SIGTERM); p.wait(15)
logs.append(log()); gone[0] = True; p = start(); time.sleep(1); check(until("licence: expired"), "licence ended"); time.sleep(1); shot("ended"); n = log().count("play "); keys("ooo", .5); check(log().count("play ") == n, "ended: the app stays closed"); gone[0] = False; check(until("licence: trial", 14), "paid: open again"); time.sleep(.5); keys("s"); p.send_signal(signal.SIGTERM); p.wait(15); e = open(d + "/err").read(); check("ERROR" not in e and "runtime error" not in e, "no memory errors " + e[:1500])
told = [json.loads(x[2]) for x in trakt if x[1].endswith("/api/v1/use")]; check([x["step"] for x in told][:3] == [0, 5, 1] and [x["trakt"] for x in told][:3] == [False, True, False] and len({x["step"] for x in told}) == len(told), "day totals: used, Trakt linked, a minute watched, each once " + str([x["step"] for x in told]) + open(d + "/usage.json").read())
if bad: print("\n=====\n".join(logs) + log(), e[:3000])
print("all good" if not bad else f"{bad} failed"); sys.exit(bad)
