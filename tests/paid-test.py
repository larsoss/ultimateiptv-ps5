# A payment is seen at once: paid-test.py <program> [folder for pictures]
import http.server, json, os, signal, subprocess, sys, tempfile, threading, time
prog = sys.argv[1]; shots = sys.argv[2] if len(sys.argv) > 2 else None; bad = 0; asked = []; now = ["trial"]; END = int(time.time() * 1000) + 86400000 * 2
def check(c, m):
    global bad; print(("OK   " if c else "FAIL ") + m, flush=True); bad += not c
def lic():
    t = int(time.time() * 1000); s = now[0]
    return json.dumps({"code": "ABCD-EFGH", "status": s, "ended": "trial" if s == "expired" else None, "plan": "1y" if s == "active" else None, "trialEnds": END if s == "trial" else 5, "paidUntil": 1900000000000 if s == "active" else None, "tester": False, "free": False, "prices": {"6m": "3.99", "1y": "5.99", "life": "19.99"}, "serverTime": t})
class H(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"
    def log_message(self, *a): pass
    def answer(self, c, b): b = b.encode(); self.send_response(c); self.send_header("Content-Length", str(len(b))); self.end_headers(); self.wfile.write(b)
    def do_POST(self): self.rfile.read(int(self.headers.get("Content-Length") or 0)); asked.append("register"); self.answer(200, lic())
    def do_GET(self): asked.append("status" if "/status" in self.path else self.path); self.answer(200, lic()) if "/status" in self.path else self.answer(404, "")
s = http.server.ThreadingHTTPServer(("127.0.0.1", 0), H); threading.Thread(target=s.serve_forever, daemon=True).start(); base = f"http://127.0.0.1:{s.server_port}"
def run(first, limit, name):
    now[0] = first; asked.clear(); d = tempfile.mkdtemp(); p = subprocess.Popen([prog], env=dict(os.environ, ULTIMATEIPTV_DATA=d, ULTIMATEIPTV_KEYS=d + "/keys", ULTIMATEIPTV_WEB=base + "/web", SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy", ASAN_OPTIONS="detect_leaks=0"), stdout=subprocess.DEVNULL, stderr=open(d + "/err", "w"))
    log = lambda: open(d + "/log.txt").read() if os.path.exists(d + "/log.txt") else ""
    def shot(n):
        if not shots: return
        from PIL import Image; open(d + "/k", "w").write("s"); os.rename(d + "/k", d + "/keys"); time.sleep(.8); Image.frombytes("RGB", (1920, 1080), open(d + "/screen.raw", "rb").read(), "raw", "BGRX").resize((960, 540)).save(f"{shots}/{n}.png")
    e = time.time() + 12
    while "licence: " + first not in log() and time.time() < e: time.sleep(.1)
    time.sleep(3); shot(name + "-before"); now[0] = "active"; t = time.time()
    while "active, seen at once" not in log() and time.time() - t < limit: time.sleep(.2)
    check("licence: active, seen at once" in log(), f"{first}: paid and seen after {time.time() - t:.0f} s"); time.sleep(.6); shot(name + "-after"); n = len(asked); time.sleep(8); check(len(asked) == n and asked.count("register") == 1, f"then it stops asking {n}")
    check(json.load(open(d + "/license.json"))["status"] == "active", "kept"); p.send_signal(signal.SIGTERM); err = open(d + "/err").read(); check(p.wait(10) == 0 and "ERROR" not in err and "runtime error" not in err, "closes cleanly " + err[:400])
run("expired", 12, "w"); run("trial", 70, "t"); sys.exit(bad)
