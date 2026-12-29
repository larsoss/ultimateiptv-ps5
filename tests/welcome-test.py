# The first start: the page that explains it, in the language of the console, and the trial that waits: welcome-test.py <program> [folder for pictures]
import http.server, json, os, signal, subprocess, sys, tempfile, threading, time
prog = sys.argv[1]; shots = sys.argv[2] if len(sys.argv) > 2 else None; bad = 0; running = False; used = []; asked = []; made = []; send = []
def check(c, m):
    global bad; print(("OK   " if c else "FAIL ") + m, flush=True); bad += not c
class H(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"
    def log_message(self, *a): pass
    def answer(self, c, b): b = b.encode(); self.send_response(c); self.send_header("Content-Length", str(len(b))); self.end_headers(); self.wfile.write(b)
    def do_POST(self):
        b = json.loads(self.rfile.read(int(self.headers.get("Content-Length") or 0)).decode())
        if self.path.endswith("/api/v1/setup"): made.append(b); return self.answer(200, json.dumps({"id": "abc", "secret": "s", "url": "https://ultimateiptvapp.com/s/0123456789abcdef01", "ttl": 600000}))
        if self.path.endswith("/api/v1/use"): used.append(b); return self.answer(200, "{}")
        asked.append(b); now = int(time.time() * 1000); r = {"code": "ABCD-EFGH", "status": "trial", "trialEnds": now + 3 * 86400000, "prices": {}, "serverTime": now}
        if not b["list"] and not running: r["trialWaits"] = True
        self.answer(200, json.dumps(r))
    def do_DELETE(self): self.answer(200, "{}")
    def do_GET(self):
        if "/setup/" in self.path: i = list(send); send.clear(); return self.answer(200, json.dumps({"items": i}))
        if self.path.endswith("list.m3u"): return self.answer(200, '#EXTM3U\n#EXTINF:-1 group-title="NL | Test",Een\nhttp://x/1.ts\n')
        self.answer(404, "")
s = http.server.ThreadingHTTPServer(("127.0.0.1", 0), H); threading.Thread(target=s.serve_forever, daemon=True).start(); base = f"http://127.0.0.1:{s.server_port}"
def when(f, n=12):
    e = time.time() + n
    while time.time() < e:
        if f(): return True
        time.sleep(.1)
    return False
class App:
    def __init__(self, language, settings=None, d=None):
        self.d = d or tempfile.mkdtemp()
        if settings is not None: json.dump(settings, open(self.d + "/settings.json", "w"))
        self.p = subprocess.Popen([prog], env=dict(os.environ, ULTIMATEIPTV_DATA=self.d, ULTIMATEIPTV_KEYS=self.d + "/keys", ULTIMATEIPTV_RELAY="1", ULTIMATEIPTV_WEB=base + "/web", ULTIMATEIPTV_SYSTEM_LANGUAGE=str(language), SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy", ASAN_OPTIONS="detect_leaks=0"), stdout=subprocess.DEVNULL, stderr=open(self.d + "/err", "w"))
    def log(self): return open(self.d + "/log.txt").read() if os.path.exists(self.d + "/log.txt") else ""
    def keys(self, k): open(self.d + "/k", "w").write(k); os.rename(self.d + "/k", self.d + "/keys"); time.sleep(.6)
    def shot(self, name):
        if not shots: return
        from PIL import Image; self.keys("s"); time.sleep(.5); Image.frombytes("RGB", (1920, 1080), open(self.d + "/screen.raw", "rb").read(), "raw", "BGRX").save(f"{shots}/{name}.png")
    def settings(self): return json.load(open(self.d + "/settings.json"))
    def end(self): self.p.send_signal(signal.SIGTERM); c = self.p.wait(10); e = open(self.d + "/err").read(); check(c == 0 and "ERROR" not in e and "runtime error" not in e, "closes cleanly, no memory errors " + e[:600])
WORDS = {"nl": "Naar PlayStation sturen", "en": "Send to PlayStation", "de": "An PlayStation senden", "fr": "Envoyer à la PlayStation", "es": "Enviar a la PlayStation", "pt": "Enviar para o PlayStation", "tr": "PlayStation’a gönder", "ar": "إرسال إلى PlayStation"}
for number, lang in ((1, "en"), (6, "nl"), (4, "de"), (2, "fr"), (20, "es"), (5, "en"), (7, "pt"), (17, "pt"), (19, "tr"), (21, "ar")):
    made.clear(); a = App(number); check(when(lambda: made) and made[0]["labels"]["save"] == WORDS[lang], f"console language {number}: {lang}"); check(when(lambda: "licence: trial" in a.log()), "licence"); time.sleep(1)
    if number not in (5, 7): a.shot("welcome-" + lang)
    a.end()
asked.clear(); made.clear(); a = App(1); check(when(lambda: asked) and asked[0]["list"] is False, "no playlist yet: the trial waits"); time.sleep(1); a.keys("u"); a.shot("welcome-settings"); a.keys("d"); a.keys("o"); a.shot("welcome-look"); a.keys("o"); a.shot("welcome-again")
n = len(asked); send.append({"type": "m3u", "url": base + "/list.m3u", "user": "", "pass": "", "groups": "", "sub": {}}); check(when(lambda: "list: 1 channels" in a.log()), "playlist from the phone"); check(when(lambda: len(asked) > n) and asked[-1]["list"] is True, "now the trial starts"); check(when(lambda: used) and used[0]["step"] == 0 and used[0]["trakt"] is False and set(used[0]) == {"deviceId", "platform", "step", "trakt"}, "a day of use, told as a total"); time.sleep(1); a.shot("welcome-done"); n = len(asked); time.sleep(3); check(len(asked) == n, "asked once"); check(a.settings()["lang"] == "en" and a.settings()["langset"] == "", "language is not a choice"); a.end()
L = {"url": base + "/list.m3u", "lang": "nl"}
made.clear(); a = App(1, L); when(lambda: "list: 1" in a.log()); a.keys("u"); a.keys("o"); check(when(lambda: made) and made[0]["labels"]["save"] == WORDS["en"], "Dutch from an older version, English console: English"); a.end()
made.clear(); a = App(1, dict(L, langset="1")); when(lambda: "list: 1" in a.log()); a.keys("u"); a.keys("o"); check(when(lambda: made) and made[0]["labels"]["save"] == WORDS["nl"], "chosen Dutch stays"); a.end()
made.clear(); a = App(6, dict(L, lang="de")); when(lambda: "list: 1" in a.log()); a.keys("u"); a.keys("o"); check(when(lambda: made) and made[0]["labels"]["save"] == WORDS["de"], "another language was a choice"); a.end()
running = True; asked.clear(); a = App(1, L); check(when(lambda: any(x["list"] for x in asked)), "a trial that runs already (started before 0.6.7): tells there is a playlist"); time.sleep(3); n = sum(x["list"] for x in asked); check(n == 1, "told once"); a.end()
asked.clear(); os.remove(a.d + "/log.txt"); b = App(1, d=a.d); check(when(lambda: "list: 1" in b.log() and asked), "starts again"); time.sleep(3); check(not any(x["list"] for x in asked), "not told again at the next start"); b.end()
sys.exit(bad)
