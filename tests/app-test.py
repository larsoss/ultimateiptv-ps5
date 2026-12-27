# Runs the PC build without a screen: setup page, playlist over http (redirect, chunked, cut off), saving. app-test.py <program>
import http.server, subprocess, sys, tempfile, threading, time, urllib.parse, urllib.request, os, json, signal
M3U = open("tests/sample.m3u", "rb").read(); bad = 0; mode = {"m": ""}
def check(c, m):
    global bad; print(("OK   " if c else "FAIL ") + m, flush=True); bad += not c
class H(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"
    def log_message(self, *a): pass
    def do_GET(self):
        if self.path.startswith("/player_api"): mode["api"] = mode.get("api", 0) + 1
        if self.path.startswith("/player_api") and "good" in self.path:
            b = {"get_live_streams": b'[{"name":"NPO 1","stream_id":7,"category_id":"1"}]', "get_vod_streams": b'[{"name":"Film","stream_id":9,"category_id":"1"}]', "get_series": b'[{"name":"Dark","series_id":5}]'}.get(self.path.split("action=")[1], b"[]")
            time.sleep(2 if b"Film" in b else 0); self.send_response(200); self.send_header("Content-Length", str(len(b))); self.end_headers(); self.wfile.write(b); return
        if self.path.startswith("/slow"): time.sleep(13)
        if self.path.startswith("/go"): self.send_response(302); self.send_header("Location", "/list?a=1"); self.send_header("Content-Length", "0"); self.end_headers(); return
        self.send_response(200)
        if self.path.startswith("/half"): self.send_header("Content-Length", str(len(M3U))); self.end_headers(); self.wfile.write(M3U[:5000]); self.close_connection = True; return
        self.send_header("Transfer-Encoding", "chunked"); self.end_headers()
        for i in range(0, len(M3U), 7000): c = M3U[i:i+7000]; self.wfile.write(b"%x\r\n" % len(c) + c + b"\r\n")
        self.wfile.write(b"0\r\n\r\n")
s = http.server.ThreadingHTTPServer(("127.0.0.1", 0), H); threading.Thread(target=s.serve_forever, daemon=True).start(); base = f"http://127.0.0.1:{s.server_port}"
d = tempfile.mkdtemp(); env = dict(os.environ, ULTIMATEIPTV_DATA=d, SDL_VIDEODRIVER="dummy", ASAN_OPTIONS="detect_leaks=0")
def start(): p = subprocess.Popen([sys.argv[1]], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE); time.sleep(3); return p
def post(**f): return urllib.request.urlopen("http://127.0.0.1:8686/", urllib.parse.urlencode(f).encode(), timeout=5).read().decode()
log = lambda: open(d + "/log.txt").read()
def until(t, n=10):
    e = time.time() + n
    while time.time() < e:
        if t in log(): return True
        time.sleep(.2)
    return False
p = start(); check("Ultimate" in urllib.request.urlopen("http://127.0.0.1:8686/", timeout=5).read().decode(), "setup page")
post(url=base + "/go", lang="nl"); check(until("316 channels, 36 movies, 3 series"), "playlist with redirect and chunks")
check(json.load(open(d + "/settings.json"))["url"] == base + "/go", "saved"); post(lang="en"); j = json.load(open(d + "/settings.json")); check(j["lang"] == "en" and j["url"], "only the language: playlist stays")
post(url=base + "/half", lang="nl"); check(until("cut off"), "half a playlist is refused"); post(url="https://x.example/a", lang="nl"); check(until("https is not possible yet"), "https: clear message")
page = post(server="127.0.0.1:1", user='"><b>x', **{"pass": "geheim"}, lang="nl"); check("geheim" not in page and "<b>x" not in page and until("no answer"), "account is not shown back")
post(url=base + "/get.php?username=good&password=b&type=m3u_plus", lang="nl"); check(until("list: 1 channels, 0 movies") and until("1 movies, 1 series after"), "playlist link of an Xtream server: over the API, channels first")
post(url=base + "/get.php?username=bad&password=b&type=m3u_plus", lang="nl"); check(until("the API did not answer") and until("list: 316 channels", 5), "API does not work: the playlist")
n = log().count("316 channels"); post(url=base + "/slow", lang="nl"); time.sleep(15); check(log().count("316 channels") > n, "a server that needs 13 seconds"); post(url=base + "/slow", lang="nl"); time.sleep(1); t0 = time.time(); post(url=base + "/list", lang="nl"); time.sleep(2); check(log().count("316 channels") > n + 1, "a new link does not wait for the old one")
post(url=base + "/slow", lang="nl"); time.sleep(1); p.send_signal(signal.SIGTERM); check(p.wait(10) == 0, "closes cleanly"); e = p.stderr.read().decode(); check("ERROR" not in e and "runtime error" not in e, "no memory errors " + e[:300])
p = start(); check(until("316 channels", 20), "starts again with the saved playlist"); p.send_signal(signal.SIGTERM); p.wait(10)
print("all good" if not bad else f"{bad} failed"); sys.exit(bad)
