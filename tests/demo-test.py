# The demo for who has no playlist yet: from the start page to a movie, the question after it, and then a playlist of your own: demo-test.py <program> <short movie> [folder for pictures]
import http.server, json, os, signal, subprocess, sys, tempfile, threading, time
prog = sys.argv[1]; film = open(sys.argv[2], "rb").read(); shots = sys.argv[3] if len(sys.argv) > 3 else None; bad = 0; used = []; asked = []; send = []; lists = []; down = False
def check(c, m):
    global bad; print(("OK   " if c else "FAIL ") + m, flush=True); bad += not c
class H(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"
    def log_message(self, *a): pass
    def answer(self, c, b, h={}): b = b if isinstance(b, bytes) else b.encode(); self.send_response(c); [self.send_header(*x) for x in h.items()]; self.send_header("Content-Length", str(len(b))); self.end_headers(); self.wfile.write(b)
    def do_POST(self):
        b = json.loads(self.rfile.read(int(self.headers.get("Content-Length") or 0)).decode())
        if self.path.endswith("/api/v1/setup"): return self.answer(200, json.dumps({"id": "abc", "secret": "s", "url": "https://ultimateiptvapp.com/s/0123456789abcdef01", "ttl": 600000}))
        if self.path.endswith("/api/v1/use"): used.append(b); return self.answer(200, "{}")
        asked.append(b); now = int(time.time() * 1000); r = {"code": "ABCD-EFGH", "status": "trial", "trialEnds": now + 3 * 86400000, "prices": {}, "serverTime": now}
        if not b["list"]: r["trialWaits"] = True
        self.answer(200, json.dumps(r))
    def do_DELETE(self): self.answer(200, "{}")
    def do_GET(self):
        if "/setup/" in self.path: i = list(send); send.clear(); return self.answer(200, json.dumps({"items": i}))
        if "demo.ultimateiptvapp.com/playlist.m3u" in self.path:
            lists.append(self.path)
            if down: return self.answer(503, "")
            return self.answer(200, f'#EXTM3U url-tvg="{base}/guide.xml"\n#EXTINF:-1 tvg-id="demo.kids" group-title="Demo",Demo Kids\n{base}/live/kids.m3u8\n#EXTINF:10 group-title="Free movies",Sintel (2010)\n{base}/movie/sintel.mkv\n#EXTINF:10 group-title="Free movies",Spring (2019)\n{base}/movie/spring.mkv\n#EXTINF:10 group-title="Free series",Caminandes S01E02 Gran Dillama\n{base}/movie/cam2.mkv\n')
        if self.path.endswith("guide.xml"): t = lambda s: time.strftime("%Y%m%d%H%M%S +0000", time.gmtime(time.time() + s)); return self.answer(200, f'<?xml version="1.0"?><tv><programme start="{t(-600)}" stop="{t(600)}" channel="demo.kids"><title>Big Buck Bunny</title></programme></tv>')
        if "/movie/" in self.path:
            r = self.headers.get("Range"); a = int(r[6:].split("-")[0]) if r else 0; e = r[6:].split("-")[1] if r else ""; b = film[a:int(e) + 1 if e else None]
            try: return self.answer(206 if r else 200, b, {"Accept-Ranges": "bytes", **({"Content-Range": f"bytes {a}-{a + len(b) - 1}/{len(film)}"} if r else {})})
            except OSError: return
        if self.path.endswith("list.m3u"): return self.answer(200, '#EXTM3U\n#EXTINF:-1 group-title="NL | Test",Een\nhttp://x/1.ts\n')
        self.answer(404, "")
s = http.server.ThreadingHTTPServer(("127.0.0.1", 0), H); threading.Thread(target=s.serve_forever, daemon=True).start(); base = f"http://127.0.0.1:{s.server_port}"
def when(f, n=15):
    e = time.time() + n
    while time.time() < e:
        if f(): return True
        time.sleep(.1)
    return False
class App:
    def __init__(self, language, d=None):
        self.d = d or tempfile.mkdtemp()
        self.p = subprocess.Popen([prog], env=dict(os.environ, ULTIMATEIPTV_DATA=self.d, ULTIMATEIPTV_KEYS=self.d + "/keys", ULTIMATEIPTV_RELAY="1", ULTIMATEIPTV_WEB=base + "/web", ULTIMATEIPTV_DEMO=base + "/demo.ultimateiptvapp.com/playlist.m3u?lang=", ULTIMATEIPTV_SYSTEM_LANGUAGE=str(language), SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy", ASAN_OPTIONS="detect_leaks=0"), stdout=subprocess.DEVNULL, stderr=open(self.d + "/err", "w"))
    def log(self): return open(self.d + "/log.txt").read() if os.path.exists(self.d + "/log.txt") else ""
    def keys(self, k):
        for x in k: open(self.d + "/k", "w").write(x); os.rename(self.d + "/k", self.d + "/keys"); time.sleep(.45)
    def shot(self, name):
        if not shots: return
        from PIL import Image; self.keys("s"); time.sleep(.4); Image.frombytes("RGB", (1920, 1080), open(self.d + "/screen.raw", "rb").read(), "raw", "BGRX").save(f"{shots}/{name}.png")
    def file(self, n): return json.load(open(f"{self.d}/{n}.json"))
    def end(self): self.p.send_signal(signal.SIGTERM); c = self.p.wait(10); e = open(self.d + "/err").read(); check(c == 0 and "ERROR" not in e and "runtime error" not in e, "closes cleanly, no memory errors " + e[:600])
LANGS = ((1, "en"), (6, "nl"), (4, "de"), (2, "fr"), (20, "es"), (7, "pt"), (19, "tr"), (21, "ar"))
for number, lang in LANGS if shots else LANGS[:2]:
    a = App(number); when(lambda: "licence: trial" in a.log()); time.sleep(1.5); a.shot(f"{lang}-1-start"); lists.clear(); asked.clear(); a.keys("o")
    check(when(lambda: "list: 1 channels, 2 movies, 1 series" in a.log()) and lists[0].endswith("lang=" + lang), f"{lang}: the demo loads"); time.sleep(1); a.shot(f"{lang}-2-menu")
    check(when(lambda: any(x.get("demo") for x in asked)) and not any(x["list"] for x in asked), "told that the demo was opened; the trial still waits")
    a.keys("o"); time.sleep(1); a.shot(f"{lang}-3-movies"); a.keys("oo"); check(when(lambda: "play title" in a.log()), "a movie of the demo plays"); when(lambda: os.path.exists(a.d + "/prefs.json") and a.file("prefs").get("askedOwn"), 25)
    check(a.file("prefs").get("askedOwn") == 1, "after the movie: what about your own playlist"); time.sleep(1); a.shot(f"{lang}-4-ask"); a.keys("o"); time.sleep(1); a.shot(f"{lang}-5-own"); check(not used, "the demo is not counted as use"); a.end()
d = a.d; a = App(1, d=d); check(when(lambda: "list: 1 channels, 2 movies" in a.log()), "the next start: the demo again, at once"); time.sleep(1); a.keys("d"); a.shot("again-button"); a.keys("o"); a.shot("again-own"); a.keys("b"); a.shot("again-menu"); a.keys("rro"); time.sleep(1); a.shot("again-live"); a.keys("b"); a.keys("do")
n = len(asked); send.append({"type": "m3u", "url": base + "/list.m3u", "user": "", "pass": "", "groups": "", "sub": {}}); check(when(lambda: "list: 1 channels, 0 movies" in a.log()), "a playlist from the phone takes its place"); check(when(lambda: any(x["list"] for x in asked[n:])), "now the trial starts"); check(when(lambda: used), "and now it counts"); time.sleep(1); a.shot("own-menu"); check("demo" not in a.file("settings") and a.file("settings")["url"].endswith("list.m3u"), "the demo is gone from the settings"); a.end()
down = True; a = App(1); when(lambda: "licence: trial" in a.log()); time.sleep(1); a.keys("o"); check(when(lambda: "list: 0 channels" in a.log(), 25), "no demo to be had"); time.sleep(1); a.shot("down"); a.keys("o"); a.shot("down-start"); a.end()
sys.exit(bad)
