# Setting up over the website, with a made-up website: phone-test.py <program> [folder for pictures]
import http.server, json, os, signal, subprocess, sys, tempfile, threading, time
prog = sys.argv[1]; shots = sys.argv[2] if len(sys.argv) > 2 else None; bad = 0; made = []; polls = [0]; send = []; gone = [False]; deleted = []
def check(c, m):
    global bad; print(("OK   " if c else "FAIL ") + m, flush=True); bad += not c
class H(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"
    def log_message(self, *a): pass
    def answer(self, c, b): b = b.encode(); self.send_response(c); self.send_header("Content-Length", str(len(b))); self.end_headers(); self.wfile.write(b)
    def do_POST(self):
        b = self.rfile.read(int(self.headers.get("Content-Length") or 0)).decode()
        if self.path.endswith("/api/v1/setup"): made.append(json.loads(b)); n = len(made); return self.answer(200, json.dumps({"id": f"abc{n}", "secret": "s", "url": f"https://ultimateiptvapp.com/s/0123456789abcdef{n:02d}", "ttl": 600000}))
        self.answer(200, json.dumps({"code": "ABCD-EFGH", "status": "trial", "trialEnds": int(time.time() * 1000) + 86400000, "free": False, "prices": {}, "serverTime": int(time.time() * 1000)}))
    def do_DELETE(self): deleted.append(self.path); self.answer(200, "{}")
    def do_GET(self):
        if "/setup/" in self.path:
            polls[0] += 1
            if gone[0]: gone[0] = False; return self.answer(410, "{}")
            i = list(send); send.clear(); return self.answer(200, json.dumps({"items": i}))
        if self.path.endswith("list.m3u"): return self.answer(200, '#EXTM3U\n#EXTINF:-1 group-title="NL | Test",Een\nhttp://x/1.ts\n#EXTINF:-1 group-title="DE | Test",Zwei\nhttp://x/2.ts\n')
        self.answer(404, "")
s = http.server.ThreadingHTTPServer(("127.0.0.1", 0), H); threading.Thread(target=s.serve_forever, daemon=True).start(); base = f"http://127.0.0.1:{s.server_port}"
d = tempfile.mkdtemp(); p = subprocess.Popen([prog], env=dict(os.environ, ULTIMATEIPTV_DATA=d, ULTIMATEIPTV_KEYS=d + "/keys", ULTIMATEIPTV_RELAY="1", ULTIMATEIPTV_OWN_ADDRESS="127.0.0.77", ULTIMATEIPTV_WEB=base + "/web", SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy", ASAN_OPTIONS="detect_leaks=0"), stdout=subprocess.DEVNULL, stderr=open(d + "/err", "w"))
log = lambda: open(d + "/log.txt").read() if os.path.exists(d + "/log.txt") else ""
def when(f, n=12):
    e = time.time() + n
    while time.time() < e:
        if f(): return True
        time.sleep(.1)
    return False
def shot(name):
    if not shots: return
    from PIL import Image; open(d + "/k", "w").write("s"); os.rename(d + "/k", d + "/keys"); time.sleep(.8); Image.frombytes("RGB", (1920, 1080), open(d + "/screen.raw", "rb").read(), "raw", "BGRX").resize((960, 540)).save(f"{shots}/{name}.png")
check(when(lambda: made) and made[0]["labels"]["save"] == "Naar PlayStation sturen", "asks for a page"); time.sleep(1); shot("p-menu"); check(when(lambda: polls[0]), "looks whether something came")
gone[0] = True; check(when(lambda: len(made) == 2), "page expired: a new one")
send.append({"type": "m3u", "name": "", "url": base + "/list.m3u", "user": "", "pass": "", "groups": "nl", "sub": {}}); check(when(lambda: "list: 2 channels" in log()), "playlist from the phone loads"); check(json.load(open(d + "/prefs.json"))["live"] == "NL", "only the countries that were filled in"); time.sleep(1); shot("p-loaded")
check(when(lambda: deleted), "page removed after use"); n = polls[0]; time.sleep(5); check(len(made) <= 3 and polls[0] <= n + 1, "stops asking when the playlist is there"); w = len(made); open(d + "/k", "w").write("u"); os.rename(d + "/k", d + "/keys"); time.sleep(.6); open(d + "/k", "w").write("o"); os.rename(d + "/k", d + "/keys"); check(when(lambda: polls[0] > n + 1), "asks again in the settings"); shot("p-settings"); check(when(lambda: len(made) == 3), "a new page"); check(made[2]["prefill"]["url"] == "https://ongewijzigd" and "list.m3u" not in json.dumps(made[2]), "the playlist is not on the page")
send.append({"type": "m3u", "url": "https://ongewijzigd", "sub": {"key": "SLEUTEL"}}); check(when(lambda: json.load(open(d + "/settings.json"))["oskey"] == "SLEUTEL") and json.load(open(d + "/settings.json"))["url"].endswith("list.m3u"), "only the key changed: the playlist stays"); check("/s/" not in log() and "list.m3u" not in log(), "no links in the log")
def key(k): open(d + "/k", "w").write(k); os.rename(d + "/k", d + "/keys"); time.sleep(.6)
for k in "ddddro": key(k)                                                                                          # Home Assistant: not on this network, so the address comes from the phone
check(when(lambda: "add-on not found" in log(), 20) and when(lambda: made[-1]["settings"] and made[-1]["settings"][0]["key"] == "home"), "no add-on: a page for the address"); time.sleep(1); shot("p-home")
class Addon(http.server.BaseHTTPRequestHandler):
    def log_message(self, *a): pass
    def do_POST(self): b = b'{"pairing":{"code":"112233"}}'; asked.append(self.path); self.send_response(202); self.send_header("Content-Length", str(len(b))); self.end_headers(); self.wfile.write(b)
asked = []; addon = http.server.ThreadingHTTPServer(("127.0.0.6", 0), Addon); threading.Thread(target=addon.serve_forever, daemon=True).start()
send.append({"settings": {"home": f"127.0.0.6:{addon.server_port}"}}); check(when(lambda: asked) and asked[0] == "/tvs/register", "address from the phone: asks for a code there"); time.sleep(1); shot("p-code"); check(json.load(open(d + "/settings.json"))["url"].endswith("list.m3u"), "the playlist stays"); key("b")
p.send_signal(signal.SIGTERM); check(p.wait(10) == 0, "closes cleanly"); e = open(d + "/err").read(); check("ERROR" not in e and "runtime error" not in e, "no memory errors " + e[:800])
if bad: print(log())
sys.exit(bad)
