# There is a new version: said once in the menu, and in the settings: update-test.py <program of version 0.6.7> [folder for pictures]
import http.server, json, os, signal, subprocess, sys, tempfile, threading, time
prog = sys.argv[1]; shots = sys.argv[2] if len(sys.argv) > 2 else None; bad = 0; latest = [""]
def check(c, m):
    global bad; print(("OK   " if c else "FAIL ") + m, flush=True); bad += not c
class H(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"
    def log_message(self, *a): pass
    def answer(self, c, b): b = json.dumps(b).encode(); self.send_response(c); self.send_header("Content-Length", str(len(b))); self.end_headers(); self.wfile.write(b)
    def do_POST(self): self.rfile.read(int(self.headers.get("Content-Length") or 0)); self.answer(200, dict(code="ABCD-EFGH", status="active", plan="life", paidUntil=None, trialEnds=5, free=False, prices={}, serverTime=int(time.time() * 1000), **({"latest": latest[0]} if latest[0] else {})))
    def do_GET(self):
        a = self.path.split("action=")[-1] if "action=" in self.path else ""
        L = {"get_live_streams": [{"name": "Een", "stream_id": 1, "category_id": "1"}], "get_live_categories": [{"category_id": "1", "category_name": "Test"}], "get_vod_streams": [{"name": "Film", "stream_id": 2, "category_id": "1", "container_extension": "mkv"}]}
        self.answer(200, L.get(a, [])) if a else self.answer(404, {})
s = http.server.ThreadingHTTPServer(("127.0.0.1", 0), H); threading.Thread(target=s.serve_forever, daemon=True).start(); base = f"http://127.0.0.1:{s.server_port}"
for v, said in (("", 0), ("0.6.7", 0), ("0.6.6", 0), ("0.6.99", 1)):
    latest[0] = v; d = tempfile.mkdtemp(); open(d + "/settings.json", "w").write(json.dumps({"url": f"{base}/get.php?username=a&password=b&type=m3u_plus&output=ts", "lang": "nl"}))
    p = subprocess.Popen([prog], env=dict(os.environ, ULTIMATEIPTV_DATA=d, ULTIMATEIPTV_KEYS=d + "/keys", ULTIMATEIPTV_WEB=base + "/web", SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy", ASAN_OPTIONS="detect_leaks=0"), stdout=subprocess.DEVNULL, stderr=open(d + "/err", "w"))
    log = lambda: open(d + "/log.txt").read() if os.path.exists(d + "/log.txt") else ""
    e = time.time() + 15
    while time.time() < e and ("list: 1 movies" not in log() or "licence: active" not in log()): time.sleep(.1)
    time.sleep(3); n = log().count("a new version: "); check(n == said, f"store has {v or 'no answer'}: said {n} times")
    if shots and said:
        from PIL import Image; open(d + "/k", "w").write("s"); os.rename(d + "/k", d + "/keys"); time.sleep(1); Image.frombytes("RGB", (1920, 1080), open(d + "/screen.raw", "rb").read(), "raw", "BGRX").resize((1280, 720)).save(f"{shots}/update.png")
    if said:
        check(json.load(open(d + "/prefs.json"))["offered"] == v, "the window is for once"); open(d + "/k", "w").write("b"); os.rename(d + "/k", d + "/keys"); time.sleep(1)
        p.send_signal(signal.SIGTERM); p.wait(10); os.remove(d + "/log.txt"); os.remove(d + "/license.json"); p = subprocess.Popen(p.args, env=dict(os.environ, ULTIMATEIPTV_DATA=d, ULTIMATEIPTV_KEYS=d + "/keys", ULTIMATEIPTV_WEB=base + "/web", SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy", ASAN_OPTIONS="detect_leaks=0"), stdout=subprocess.DEVNULL, stderr=open(d + "/err", "a")); time.sleep(6); check(log().count("a new version: ") == 1, "the next start: the short line")
        if shots: open(d + "/k", "w").write("s"); os.rename(d + "/k", d + "/keys"); time.sleep(1); Image.frombytes("RGB", (1920, 1080), open(d + "/screen.raw", "rb").read(), "raw", "BGRX").resize((1280, 720)).save(f"{shots}/update-line.png")
    p.send_signal(signal.SIGTERM); err = open(d + "/err").read(); check(p.wait(10) == 0 and "ERROR" not in err and "runtime error" not in err, "closes cleanly " + err[:300])
sys.exit(bad)
