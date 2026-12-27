# A message from the maker: shown once in the menus, and reported as read when closed: notice-test.py <program> [folder for pictures]
import http.server, json, os, signal, subprocess, sys, tempfile, threading, time
prog = sys.argv[1]; shots = sys.argv[2] if len(sys.argv) > 2 else None; bad = 0; got = []; TEXT = "Hoi! Je betaalde per ongeluk twee keer.\nJe PlayStation is nu levenslang geactiveerd. Wil je liever geld terug? Ga dan naar ultimateiptvapp.com/support."
def check(c, m):
    global bad; print(("OK   " if c else "FAIL ") + m, flush=True); bad += not c
class H(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"
    def log_message(self, *a): pass
    def answer(self, c, b): b = json.dumps(b).encode(); self.send_response(c); self.send_header("Content-Length", str(len(b))); self.end_headers(); self.wfile.write(b)
    def lic(self): return dict(code="ABCD-EFGH", status=state, ended="trial" if state == "expired" else None, plan="life" if state == "active" else None, trialEnds=5, paidUntil=None, tester=False, free=False, prices={}, serverTime=int(time.time() * 1000), **({} if any(g.get("read") for g in got) else {"notice": 1798400000123}))
    def do_POST(self):
        b = json.loads(self.rfile.read(int(self.headers.get("Content-Length") or 0)) or b"{}")
        if self.path.endswith("/notice"): got.append(b); return self.answer(200, {"ok": True} if b.get("read") else {"id": 1798400000123, "text": TEXT})
        self.answer(200, self.lic())
    def do_GET(self): self.answer(200, self.lic()) if "/status" in self.path else self.answer(404, {})
s = http.server.ThreadingHTTPServer(("127.0.0.1", 0), H); threading.Thread(target=s.serve_forever, daemon=True).start(); base = f"http://127.0.0.1:{s.server_port}"
for state in ("active", "expired"):
    got.clear(); d = tempfile.mkdtemp(); p = subprocess.Popen([prog], env=dict(os.environ, ULTIMATEIPTV_DATA=d, ULTIMATEIPTV_KEYS=d + "/keys", ULTIMATEIPTV_WEB=base + "/web", SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy", ASAN_OPTIONS="detect_leaks=0"), stdout=subprocess.DEVNULL, stderr=open(d + "/err", "w"))
    def keys(k): open(d + "/k", "w").write(k); os.rename(d + "/k", d + "/keys"); time.sleep(1)
    def shot(n):
        if not shots: return
        from PIL import Image; keys("s"); Image.frombytes("RGB", (1920, 1080), open(d + "/screen.raw", "rb").read(), "raw", "BGRX").resize((960, 540)).save(f"{shots}/{n}.png")
    e = time.time() + 15
    while not got and time.time() < e: time.sleep(.1)
    check(got and got[0].get("platform") == "ps5" and got[0].get("deviceId") and "read" not in got[0], state + ": fetched with the number of the console"); time.sleep(1); shot("notice-" + state); keys("o"); time.sleep(1)
    check(len(got) == 2 and got[1].get("read") == 1798400000123, state + ": closed, and reported as read " + str(got[1:])); shot("notice-" + state + "-closed"); time.sleep(8); check(len(got) == 2, "not again")
    p.send_signal(signal.SIGTERM); err = open(d + "/err").read(); check(p.wait(10) == 0 and "runtime error" not in err and "ERROR" not in err, "closes cleanly " + err[:300])
sys.exit(bad)
