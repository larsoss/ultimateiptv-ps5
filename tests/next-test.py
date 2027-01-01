# The card for the next episode: next-test.py <program> [folder for pictures]. Makes its own film with ffmpeg.
import http.server, json, os, re, signal, subprocess, sys, tempfile, threading, time
prog = sys.argv[1]; shots = sys.argv[2] if len(sys.argv) > 2 else None; bad = 0; d = tempfile.mkdtemp(); opened = []
def check(c, m, extra=""):
    global bad; print(("OK   " if c else "FAIL ") + m + ("" if c else f"  [{extra}]"), flush=True); bad += not c
film = ["120.mkv"]
for n in (120, 16): subprocess.run(["ffmpeg", "-loglevel", "error", "-y", "-f", "lavfi", "-i", f"testsrc2=s=640x360:r=25:d={n}", "-f", "lavfi", "-i", f"sine=440:d={n}", "-c:v", "libx264", "-preset", "veryfast", "-g", "25", "-c:a", "aac", f"{d}/{n}.mkv"], check=True)
subprocess.run(["ffmpeg", "-loglevel", "error", "-y", "-f", "lavfi", "-i", "gradients=s=640x360:c0=0x6b2d16:c1=0xe8772e:d=1", "-frames:v", "1", d + "/p.png"], check=True)
from PIL import Image, ImageDraw, ImageFont          # an episode with credits: names on black in the last 38 seconds
fonts = [f for f in ("/usr/share/fonts/opentype/inter/Inter-Bold.otf", "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf") if os.path.exists(f)]
for i in range(13):
    im = Image.new("RGB", (1280, 720)); ImageDraw.Draw(im).multiline_text((640, 360), f"Producer {i}\nSOMEBODY SURNAME\nAssistant {i}\nANOTHER PERSON", font=ImageFont.truetype(fonts[0], 30), fill="white", anchor="mm", align="center"); im.save(f"{d}/c{i:02d}.png")
subprocess.run(["ffmpeg", "-loglevel", "error", "-y", "-f", "lavfi", "-i", "testsrc2=s=1280x720:r=25:d=162", "-framerate", "1/3", "-i", d + "/c%02d.png", "-f", "lavfi", "-i", "sine=440:d=200", "-filter_complex", "[1:v]fps=25,format=yuv420p,setsar=1[c];[0:v]format=yuv420p,setsar=1[a];[a][c]concat=n=2:v=1[v]", "-map", "[v]", "-map", "2:a", "-t", "200", "-c:v", "libx264", "-preset", "ultrafast", "-g", "25", "-c:a", "aac", d + "/200.mkv"], check=True)
class H(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"
    def log_message(self, *a): pass
    def out(self, b, c=200, h=()):
        self.send_response(c); [self.send_header(*x) for x in h]; self.send_header("Content-Length", str(len(b))); self.end_headers(); self.wfile.write(b)
    def do_POST(self): self.rfile.read(int(self.headers.get("Content-Length") or 0)); self.do_GET()
    def do_GET(self):
        base = f"http://127.0.0.1:{self.server.server_port}"
        if "/api/" in self.path: return self.out(json.dumps({"code": "ABCD-EFGH", "status": "trial", "trialEnds": int(time.time() * 1000) + 5 * 86400000, "free": True}).encode())
        if self.path == "/l.m3u": return self.out(("#EXTM3U\n" + "".join(f'#EXTINF:-1 tvg-logo="{base}/p.png" group-title="Series",Proefserie S01E0{i} De naam van {i}\n{base}/series/{i}.mkv\n' for i in range(1, 9))).encode())
        if self.path == "/p.png": return self.out(open(d + "/p.png", "rb").read())
        if "/series/" not in self.path: return self.out(b"", 404)
        b = open(f"{d}/{film[0]}", "rb").read(); m = re.match(r"bytes=(\d+)-", self.headers.get("Range", "")); a = int(m[1]) if m else 0; opened.append(int(self.path[8]))
        try: self.out(b[a:], 206 if m else 200, [("Accept-Ranges", "bytes")] + ([("Content-Range", f"bytes {a}-{len(b)-1}/{len(b)}")] if m else []))
        except (BrokenPipeError, ConnectionResetError): pass
s = http.server.ThreadingHTTPServer(("127.0.0.1", 0), H); s.daemon_threads = True; threading.Thread(target=s.serve_forever, daemon=True).start()
json.dump({"url": f"http://127.0.0.1:{s.server_port}/l.m3u", "lang": "nl"}, open(d + "/settings.json", "w"))
env = dict(os.environ, ULTIMATEIPTV_DATA=d, ULTIMATEIPTV_KEYS=d + "/keys", ULTIMATEIPTV_WEB=f"http://127.0.0.1:{s.server_port}/web", SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy", ASAN_OPTIONS="detect_leaks=0"); err = open(d + "/err", "a")
start = lambda: subprocess.Popen([prog], env=env, stdout=subprocess.DEVNULL, stderr=err)
log = lambda: open(d + "/log.txt").read() if os.path.exists(d + "/log.txt") else ""
def raw(k): open(d + "/k", "w").write(k); os.rename(d + "/k", d + "/keys"); t = time.time(); [time.sleep(.02) for _ in range(150) if os.path.exists(d + "/keys") and time.time() - t < 3]
def keys(k, wait=.4): [raw(x) for x in k]; time.sleep(wait)
def until(f, n=12):
    e = time.time() + n
    while time.time() < e:
        if f(): return True
        time.sleep(.1)
    return False
def pic(name=None):
    n = log().count("screen\n"); raw("s"); until(lambda: log().count("screen\n") > n, 3)
    from PIL import Image; im = Image.frombytes("RGB", (1920, 1080), open(d + "/screen.raw", "rb").read(), "raw", "BGRX")
    if name and shots: im.save(f"{shots}/{name}.png")
    return im
def orange(r, g, b): return abs(r - 0xff) < 30 and abs(g - 0x9a) < 45 and abs(b - 0x4d) < 50
def card(name=None):                          # None: no card, otherwise which button
    im = pic(name)
    for top in (760, 540):
        a, b = (orange(*im.getpixel((x, top + 206))) for x in (1216, 1540)); dark = sum(im.getpixel((1200, top + 160))) < 140 and sum(im.getpixel((1840, top + 30))) < 140
        if dark and a != b: return int(b)
    return None
at = lambda: opened[-1] if opened else 0
marks = lambda: json.load(open(d + "/history.json"))
learned = lambda: [x["s"] for x in json.load(open(d + "/next.json"))] if os.path.exists(d + "/next.json") else []
def end(back=0): keys(">" + "l" * back, .9)          # to 5 s before the end, and so many times 10 s back
def go(n, t=12): return until(lambda: at() == n, t)
p = start(); check(until(lambda: "1 series" in log()), "playlist"); time.sleep(.6)
if "find" in sys.argv: [(pic(f"f{i}"), keys(x, 1)) for i, x in enumerate(sys.argv[sys.argv.index("find") + 1] + " ")]; p.kill(); sys.exit()
def series(): keys("rooo", 1.5)
series(); check(until(lambda: "first picture" in log()) and at() == 1, "episode 1", at()); keys("o", .2); keys("o", .3); check(card() is None, "no card at the start")
end(2); check(card() is None, "25 s before the end: none yet"); end(1); check(card("card-low") == 0, "15 s before the end: the card"); time.sleep(4.5); check(card("card") == 0, "and it stays, below when the bar has gone")
keys("r"); check(card() == 1, "right: watch credits"); keys("b"); check(card() is None and "stopped" not in log()[-200:] and p.poll() is None, "Back: only the card goes"); check(go(2, 20), "after the credits episode 2 by itself", at())
time.sleep(1.2); end(); check(card() == 0, "card at episode 2"); keys("o"); check(go(3), "Cross: episode 3 at once", at()); check(not learned(), "nothing learned from the card itself", learned())
time.sleep(1.2); end(2); check(card() is None, "25 s: no card"); keys("c", .6); pic("menu"); keys("u" * 6 + "o", .5); check(go(4), "the menu: next episode", at()); check(len(learned()) == 1 and 24 <= learned()[0] <= 29, "the moment is remembered", learned())
time.sleep(1.2); end(2); check(card() == 0, "episode 4: the card 25 s before the end"); keys("ro"); check(card() is None and learned() == [], "watch credits: back to the usual moment", learned())
# the pointer: on the picture is pause, on the button goes on
keys(">"); check(go(5, 25), "episode 5 by itself", at()); time.sleep(1.2); end()
raw("@400,300!"); time.sleep(.5); check(at() == 5 and card() is not None, "a click on the picture: no next episode", at()); raw("@1300,746!"); raw("@1300,966!"); check(go(6), "a click on the button", at())
# nobody there
time.sleep(1.2); keys("o", .2); keys("o", .2); keys("bb", .5); p.send_signal(signal.SIGTERM); p.wait(10)
for f in ("history.json", "next.json"): os.path.exists(d + "/" + f) and os.remove(d + "/" + f)
opened.clear(); film[0] = "16.mkv"; p = start(); until(lambda: log().count("1 series") > 1); time.sleep(.6); series(); until(lambda: at() == 1)
for n in (2, 3, 4): ok = go(n, 40); check(ok, f"by itself: {n}", at())
check(until(lambda: "still watching?" in log(), 40) and at() == 4, "after four: are you still watching?", at()); time.sleep(.5); check(card("ask") == 0, "the question is there"); keys("d"); check(card() == 0, "another button: it stays"); keys("o"); check(go(5), "keep watching: 5", at())
time.sleep(1); keys("b", .6); keys("bbb", .4)
keys("m", .4); pic("settings"); p.send_signal(signal.SIGTERM); p.wait(10)
# the credits are recognised
for f in ("history.json", "next.json"): os.path.exists(d + "/" + f) and os.remove(d + "/" + f)
opened.clear(); film[0] = "200.mkv"; n = log().count("1 series"); p = start(); until(lambda: log().count("1 series") > n); time.sleep(.6); series(); until(lambda: at() == 1); time.sleep(1); end(4); check(card() is None and "credits seen" not in log(), "45 s before the end: still the film")
check(until(lambda: "credits seen" in log(), 20), "the credits are seen"); m = re.search(r"credits seen, (\d+) s", log()); check(m and 28 <= int(m[1]) <= 36, "some seconds after they began", m and m[1]); time.sleep(.6); check(card("credits") == 0, "the card is there at once"); keys("o"); check(go(2) and not learned(), "on to episode 2, nothing to learn"); p.send_signal(signal.SIGTERM); p.wait(10)
# off
j = json.load(open(d + "/prefs.json")); check(j.get("goOn") == 1, "the setting is on by itself"); j["goOn"] = 0; json.dump(j, open(d + "/prefs.json", "w")); os.remove(d + "/history.json"); opened.clear(); film[0] = "120.mkv"
p = start(); k = log().count("1 series"); until(lambda: log().count("1 series") > k - 0 and True, 3); time.sleep(1.5); series(); until(lambda: at() == 1); time.sleep(1.2); end(); check(card("off") == 0, "off: the card without a clock"); time.sleep(8); check(at() == 1 and card() is None, "off: back to the series", at())
p.send_signal(signal.SIGTERM); p.wait(10); err.close(); t = open(d + "/err").read(); check("ERROR: AddressSanitizer" not in t and "runtime error" not in t, "no memory errors", t[-800:])
print("all checks passed" if not bad else f"{bad} failed"); sys.exit(bool(bad))
