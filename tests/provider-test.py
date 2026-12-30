# Names, spare addresses, remembered sound and subtitles, newest first, HDR: provider-test.py <program> <folder with film.mkv, pq.mkv, hlg.mkv, sdr.mkv> [folder for pictures]
import http.server, json, os, re, signal, subprocess, sys, tempfile, threading, time
prog, media = sys.argv[1:3]; shots = sys.argv[3] if len(sys.argv) > 3 else None; bad = 0; asked = []; want = [None]; down = [False]; page = [False]
def check(c, m):
    global bad; print(("OK   " if c else "FAIL ") + m, flush=True); bad += not c
def make(which):
    class H(http.server.BaseHTTPRequestHandler):
        protocol_version = "HTTP/1.1"
        def log_message(self, *a): pass
        def answer(self, c, b): b = b.encode(); self.send_response(c); self.send_header("Content-Length", str(len(b))); self.end_headers(); self.wfile.write(b)
        def do_POST(self): self.rfile.read(int(self.headers.get("Content-Length") or 0)); self.answer(200, json.dumps({"code": "ABCD-EFGH", "status": "trial", "trialEnds": int(time.time() * 1000) + 86400000, "free": False, "prices": {}, "serverTime": int(time.time() * 1000)}))
        def do_GET(self):
            if "/web/" in self.path: return self.answer(404, "")
            ua = self.headers.get("User-Agent", ""); a = self.path.split("action=")[-1] if "action=" in self.path else self.path.split("/")[-1]; asked.append((which, ua, a))
            if which == "A" and down[0]: self.close_connection = True; return self.connection.close()
            if which == "A" and page[0]: return self.answer(200, "<html>blocked</html>")
            if want[0] and want[0] not in ua: return self.answer(403, "")
            if "action=" in self.path:
                c = [{"category_id": "1", "category_name": "Test"}, {"category_id": "2", "category_name": "Twee"}]; f = lambda i, n, t, k="1": {"name": n, "stream_id": i, "category_id": k, "container_extension": "mkv", "added": str(t)}
                L = {"get_live_streams": [{"name": "Een", "stream_id": 1, "category_id": "1"}], "get_vod_streams": [f(2, "Oud", 100), f(3, "Nieuwst", 900), f(4, "Midden", 500), f(5, "Ander", 700, "2"), f(6, "Pq", 50), f(7, "Hlg", 40), f(8, "Sdr", 30)], "get_series": [{"name": "Serie", "series_id": 9, "category_id": "1", "last_modified": "5"}]}
                if a.startswith("get_series_info"): return self.answer(200, json.dumps({"episodes": {"1": [{"id": str(20 + n), "title": "", "season": 1, "episode_num": n, "container_extension": "mkv", "info": []} for n in (1, 2)]}}))
                return self.answer(200, json.dumps(c if "categories" in a else L.get(a, [])))
            n = {"6.mkv": "pq.mkv", "7.mkv": "hlg.mkv", "8.mkv": "sdr.mkv"}.get(a, "film.mkv"); b = open(os.path.join(media, n), "rb").read(); m = re.match(r"bytes=(\d+)-", self.headers.get("Range", "")); at = int(m[1]) if m else 0
            self.send_response(206 if m else 200); m and self.send_header("Content-Range", f"bytes {at}-{len(b)-1}/{len(b)}"); self.send_header("Accept-Ranges", "bytes"); self.send_header("Content-Length", str(len(b) - at)); self.end_headers()
            try: self.wfile.write(b[at:])
            except OSError: pass
    s = http.server.ThreadingHTTPServer(("127.0.0.1", 0), H); s.daemon_threads = True; threading.Thread(target=s.serve_forever, daemon=True).start(); return f"http://127.0.0.1:{s.server_port}"
A, B = make("A"), make("B"); d = tempfile.mkdtemp()
def settings(user, spare=""): json.dump({"server": A, "user": user, "pass": "geheim", "lang": "nl", "backup": spare}, open(d + "/settings.json", "w"))
log = lambda: open(d + "/log.txt").read() if os.path.exists(d + "/log.txt") else ""
prefs = lambda: json.load(open(d + "/prefs.json"))
def start():
    global p; asked.clear(); os.path.exists(d + "/log.txt") and os.remove(d + "/log.txt")
    p = subprocess.Popen([prog], env=dict(os.environ, ULTIMATEIPTV_DATA=d, ULTIMATEIPTV_KEYS=d + "/keys", ULTIMATEIPTV_WEB=A + "/web", SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy", ASAN_OPTIONS="detect_leaks=0"), stdout=subprocess.DEVNULL, stderr=open(d + "/err", "w"))
def stop():
    p.send_signal(signal.SIGTERM); ok = p.wait(15) == 0; e = open(d + "/err").read(); check(ok and "ERROR" not in e and "runtime error" not in e, "closes cleanly " + e[:800])
def until(t, n=20, at=0):
    e = time.time() + n
    while time.time() < e:
        if t in log()[at:]: return True
        time.sleep(.1)
    return False
def keys(k, wait=.4):
    for x in k:
        open(d + "/k", "w").write(x); os.rename(d + "/k", d + "/keys"); t = time.time()
        while os.path.exists(d + "/keys") and time.time() - t < 5 and p.poll() is None: time.sleep(.02)
    time.sleep(wait)
def picture(name=None):
    from PIL import Image; keys("s", .3); im = Image.frombytes("RGB", (1920, 1080), open(d + "/screen.raw", "rb").read(), "raw", "BGRX")
    if shots and name: im.resize((960, 540)).save(f"{shots}/{name}.png")
    return im
DONE = "list: 7 movies"
# ---- names
want[0] = "VLC"; settings("jan"); start(); check(until(DONE), "refused twice, then the third name works"); time.sleep(.5); live = [x[1].split("/")[0] for x in asked if x[2] == "get_live_streams"]; check(live == ["UltimateIPTV", "IPTVSmartersPro", "VLC"], f"names asked: {live}"); check(prefs()["worked"] == 2, "remembered")
keys("m", .5); picture("settings-provider"); stop(); settings("piet"); start(); until(DONE); check([x[1][:3] for x in asked if x[2] == "get_live_streams"] == ["VLC"], "next start: the right name at once"); stop()
want[0] = "Nobody"; settings("klaas"); start(); check(until("refused with 403"), "refused with every name: message"); time.sleep(1); n = len([x for x in asked if x[2] == "get_live_streams"]); check(n == 3, f"asked three times, then it stops ({n})"); stop(); want[0] = None
# ---- spare addresses
down[0] = True; settings("karel", f"http://127.0.0.1:9 {B}/get.php?x=1"); start(); check(until(DONE, 40), "first address away: the spare one gives the list"); time.sleep(.5); keys("o", 1.5); im = picture("films-newest"); a = len(log()); keys("oo", .2)
check(until("first picture", 20, a) and ("B", asked[-1][1], "3.mkv") in asked, f"newest movie first, played from the spare address {asked[-1]}"); time.sleep(3)
# ---- tracks
keys("c", .4); keys("d", .1); keys("o", .5); picture("tracks"); t = json.load(open(d + "/tracks.json")); check(len(t) == 1 and t[0]["a"] and "karel" not in json.dumps(t), f"chosen sound kept {t}"); first = t[0]["a"]; keys("bbb", 1); stop()
down[0] = False; start(); check(until(DONE), "again"); time.sleep(.5); check(not [x for x in asked if x[2] == "get_live_streams"], "same list, whichever server gave it: not fetched again"); h = open(d + "/history.json").read(); check(B not in h, "watched: does not depend on the spare address")
down[0] = True; keys("o", 1); a = len(log()); keys("oo", .2); check(until("first picture", 25, a) and "another way in" in log()[a:], "server goes away while the list is kept: the movie plays from the spare one"); time.sleep(1.5); keys("c", .4); im = picture("tracks-again"); keys("b")
keys("o", .4); keys("u", .3); picture("button"); keys("o", .4); picture("button-open"); keys("d", .1); keys("o", .3); keys("d", .1); keys("o", .5); picture("subtitles-off"); check('"off"' not in open(d + "/tracks.json").read(), "off is not kept for the next time"); keys("bb"); time.sleep(.5); a = len(log()); keys("oo", .2); check(until("subtitles: track", 25, a), "next time they come on again"); keys("bbbb"); stop()
t = json.load(open(d + "/tracks.json")); [x.update(s="off") for x in t]; json.dump(t, open(d + "/tracks.json", "w")); start(); check(until(DONE), "started"); keys("o", 1); a = len(log()); keys("oo", .2); check(until("subtitles: track", 25, a), "an off kept by an older version does not count"); keys("bbbb"); stop()
down[0] = False; page[0] = True; settings("anna", B); start(); check(until(DONE, 40), "a page of somebody else at the first address: the spare one"); stop(); page[0] = False
# ---- HDR
settings("anna"); start(); until(DONE); time.sleep(.5); keys("o", 1); got = {}
SPOTS = [(130 + 274 * i, 300) for i in range(7)] + [(860, 950), (150, 950)]
def film(steps, name):
    a = len(log()); keys("r" * steps + "oo", .2); ok = until("first picture", 30, a); time.sleep(5.5); im = picture(name); got[name] = [im.getpixel(x) for x in SPOTS]; keys("bb", 1.2); keys("l" * steps, .3); return ok, log()[a:]
order = [3, 5, 4, 2, 6, 7, 8]; r = {n: film(order.index(i), n) for n, i in (("pq", 6), ("hlg", 7), ("sdr", 8))}
check(all(x[0] for x in r.values()) and "HDR10 to normal" in r["pq"][1] and "HLG to normal" in r["hlg"][1] and "to normal" not in r["sdr"][1], "HDR10 and HLG recognised")
print(json.dumps(got)); print([re.findall(r"closed, .*", r[k][1]) for k in r]); print([re.findall(r"player: .*", r["pq"][1])])
for k in ("pq", "hlg"): worst = max(abs(a - b) for x, y in zip(got[k], got["sdr"]) for a, b in zip(x, y)); check(worst < 60, f"{k}: colours near those of the normal film, worst {worst}")
stop(); print("all good" if not bad else f"{bad} failed"); bad and print(log()[-3000:]); sys.exit(bad)
