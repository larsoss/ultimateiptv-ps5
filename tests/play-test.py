# Plays real streams with the PC build, without a screen: play-test.py <program> <folder with film.mkv live1080i.ts live576.ts hevc.mp4> [folder for pictures]
import http.server, json, os, re, signal, subprocess, sys, tempfile, threading, time
prog, media = sys.argv[1:3]; shots = sys.argv[3] if len(sys.argv) > 3 else None; bad = 0; opened = []; busy = [0]; most = [0]; cut = {"on": False}
def check(c, m):
    global bad; print(("OK   " if c else "FAIL ") + m, flush=True); bad += not c
class H(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"
    def log_message(self, *a): pass
    def do_GET(self):
        n = self.path.split("/")[-1]; p = os.path.join(media, n)
        if n == "list.m3u":
            base = f"http://127.0.0.1:{self.server.server_port}"
            b = "#EXTM3U\n" + "".join(f'#EXTINF:-1 group-title="Test",{t}\n{base}/{u}\n' for t, u in [("Een", "live/live1080i.ts"), ("Twee", "live/live576.ts"), ("Weg", "live/none.ts"), ("Knip", "cut/live576.ts")]) + "".join(f'#EXTINF:-1 group-title="{g}",{t}\n{base}/{u}\n' for g, t, u in [("Films", "Film (2024)", "file/film.mkv"), ("Films", "Hevc", "file/hevc.mp4"), ("Series", "Serie S01E01", "file/a/hevc.mp4"), ("Series", "Serie S01E02", "file/b/hevc.mp4")])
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
d = tempfile.mkdtemp(); json.dump({"url": f"http://127.0.0.1:{s.server_port}/list.m3u", "lang": "nl"}, open(d + "/settings.json", "w"))
env = dict(os.environ, ULTIMATEIPTV_DATA=d, ULTIMATEIPTV_KEYS=d + "/keys", SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy", ASAN_OPTIONS="detect_leaks=0")
p = subprocess.Popen([prog], env=env, stdout=subprocess.DEVNULL, stderr=open(d + "/err", "w"))
log = lambda: open(d + "/log.txt").read() if os.path.exists(d + "/log.txt") else ""
def keys(k, wait=.4):
    for x in k:
        open(d + "/k", "w").write(x); os.rename(d + "/k", d + "/keys"); t = time.time()
        while os.path.exists(d + "/keys") and time.time() - t < 10: time.sleep(.02)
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
check(until("4 channels, 2 movies, 1 series"), "playlist"); keys("rro")
a = len(log()); keys("o"); check(until("first picture", 12, a) and "interlaced" in log()[a:], "1080i channel"); time.sleep(6); shot("live"); a2 = len(log()); keys("u"); n = closed(a2); check(n[0] > 180, f"1080i runs: {n[0]} pictures in 6 s, {n[1]} skipped")
check(until("720x576", 10, a2) and until("first picture", 10, a2), "next channel"); time.sleep(5); shot("live576"); a = len(log()); keys("d", 0); check(until("1920x1080", 10, a), "previous channel"); check(most[0] <= 2, f"closes the old connection first ({most[0]})")
a = len(log()); keys("uu"); check(until("gave up", 25, a), "channel that does not work: message"); shot("failed"); a = len(log()); keys("u"); check(until("first picture", 10, a), "next channel after a broken one"); time.sleep(11); check(log()[a:].count("opened in") >= 2, "connection lost: comes back by itself")
a = len(log()); keys("b"); closed(a); keys("bllo")
a = len(log()); keys("oo"); check(until("first picture", 10, a), "movie"); time.sleep(2); shot("movie-subtitles"); keys("c"); shot("tracks")
a = len(log()); keys("dodd"); keys("do", 1.5); check("jump" not in log()[a:], "other sound and subtitles"); keys("b", .2); shot("other-subtitles")
keys("rrr", 2.5); keys("o", .5); shot("paused"); q = list(pos().values())[0][0]; check(30 <= q <= 50, f"three times 10 s on: {q}"); keys("lll", 3); keys("o", .6); q2 = list(pos().values())[0][0]; check(q - 32 < q2 < q - 15 or q2 < 15, f"and back: {q2}"); keys(">", 4); keys("b"); q = list(pos().values())[0]
check(q[0] > 300, f"five minutes on {q}"); keys("b"); a = len(log()); keys("droo"); check(until("first picture", 15, a) and "hevc" in log()[a:], "10-bit hevc, wide picture"); time.sleep(3); shot("hevc"); keys("b"); closed(a); keys("bb")
keys("ro"); a = len(log()); keys("oo"); check(until("first picture", 10, a), "episode"); keys(">", 1); time.sleep(8); check(log()[a:].count("first picture") == 2 and any("/b/" in o for o in opened), "next episode by itself"); keys("b"); a = 0
a = 0; p.send_signal(signal.SIGTERM); check(p.wait(15) == 0, "closes cleanly"); e = open(d + "/err").read(); check("ERROR" not in e and "runtime error" not in e, "no memory errors " + e[:1500])
if bad: print(log(), e[:3000])
print("all good" if not bad else f"{bad} failed"); sys.exit(bad)
