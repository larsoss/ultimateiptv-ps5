# The playlist is kept for a day, and a provider that refuses is left alone: kept-test.py <program>
import http.server, json, os, signal, subprocess, sys, tempfile, threading, time
prog = sys.argv[1]; bad = 0; asked = []; say = [200]
def check(c, m):
    global bad; print(("OK   " if c else "FAIL ") + m, flush=True); bad += not c
class H(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"
    def log_message(self, *a): pass
    def answer(self, c, b): b = b.encode(); self.send_response(c); self.send_header("Content-Length", str(len(b))); self.end_headers(); self.wfile.write(b)
    def do_POST(self): self.rfile.read(int(self.headers.get("Content-Length") or 0)); self.answer(200, json.dumps({"code": "ABCD-EFGH", "status": "trial", "trialEnds": int(time.time() * 1000) + 86400000, "free": False, "prices": {}, "serverTime": int(time.time() * 1000)}))
    def do_GET(self):
        if "action=" not in self.path and "get.php" not in self.path: return self.answer(404, "")
        a = self.path.split("action=")[-1] if "action=" in self.path else "get.php"; asked.append(a)
        if say[0] != 200: return self.answer(say[0], "")
        L = {"get_live_streams": [{"name": "Een", "stream_id": 1, "category_id": "1"}], "get_live_categories": [{"category_id": "1", "category_name": "Test"}], "get_vod_streams": [{"name": "Film", "stream_id": 2, "category_id": "1", "container_extension": "mkv"}], "get_vod_categories": [{"category_id": "1", "category_name": "Test"}]}
        self.answer(200, json.dumps(L.get(a, [])))
s = http.server.ThreadingHTTPServer(("127.0.0.1", 0), H); threading.Thread(target=s.serve_forever, daemon=True).start(); base = f"http://127.0.0.1:{s.server_port}"
d = tempfile.mkdtemp()
def settings(user): open(d + "/settings.json", "w").write(json.dumps({"url": f"{base}/get.php?username={user}&password=geheim&type=m3u_plus&output=ts", "lang": "nl"}))
def run(until, extra=1):
    asked.clear(); p = subprocess.Popen([prog], env=dict(os.environ, ULTIMATEIPTV_DATA=d, ULTIMATEIPTV_WEB=base + "/web", SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy", ASAN_OPTIONS="detect_leaks=0"), stdout=subprocess.DEVNULL, stderr=open(d + "/err", "w"))
    e = time.time() + 15; log = lambda: open(d + "/log.txt").read() if os.path.exists(d + "/log.txt") else ""
    while time.time() < e and until not in log(): time.sleep(.1)
    time.sleep(extra); p.send_signal(signal.SIGTERM); ok = p.wait(10) == 0; err = open(d + "/err").read(); l = log(); os.remove(d + "/log.txt")
    check(ok and until in l and "ERROR" not in err and "runtime error" not in err, f"runs: {until}"); return l
FILMS = "list: 1 movies"
settings("jan"); run(FILMS); check(asked.count("get_live_streams") == 1 and "get_vod_streams" in asked, "first start: fetched")
l = run(FILMS); check(asked.count("get_live_streams") == 0 and asked.count("get_vod_streams") == 0 and "list: 1 channels" in l, f"second start: nothing big fetched {asked}")
for f in os.listdir(d):
    if f.startswith("kept-"):
        h, b = open(f"{d}/{f}").read().split("\n", 1); i, t = h.split(); open(f"{d}/{f}", "w").write(f"{i} {int(t) - 90000}\n{b}"); check("jan" not in h and "geheim" not in b, f"no account in {f}")
say[0] = 451; l = run(FILMS); check("list: 1 channels" in l and asked.count("get_live_streams") == 1 and "get.php" not in asked, f"old and refused: the kept one, asked once {asked}")
say[0] = 200; run(FILMS); check(asked.count("get_live_streams") == 1, "old: fetched anew")
settings("piet"); say[0] = 451; l = run("refused with 451", 3); check("list: 0 channels" in l and asked == ["get_live_streams"] * 3, f"another account: not the list of the first, asked once with every name {asked}")
say[0] = 200; l = run(FILMS); check(asked.count("get_live_streams") == 1, "accepted again: works")
sys.exit(bad)
