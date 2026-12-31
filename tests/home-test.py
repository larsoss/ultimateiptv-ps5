# The link with Home Assistant, with a made-up add-on on 127.0.0.5:8765 : home-test.py <program> <folder with film.mkv live576.ts live1080i.ts> [folder for pictures]
import http.server, json, os, queue, signal, subprocess, sys, tempfile, threading, time
prog, media = sys.argv[1:3]; shots = sys.argv[3] if len(sys.argv) > 3 else None; bad = 0
def check(c, m):
    global bad; print(("OK   " if c else "FAIL ") + m, flush=True); bad += not c
said, orders, own, regs = [], queue.Queue(), [], []; gate = {"confirm": False, "token": "TOK", "down": False}; hosts = set()
class Addon(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"
    def log_message(self, *a): pass
    def answer(self, c, b): b = json.dumps(b).encode(); self.send_response(c); self.send_header("Content-Length", str(len(b))); self.end_headers(); self.wfile.write(b)
    def do_GET(self): self.answer(200, {"app": "ultimateiptv", "link": 1})
    def do_POST(self):
        b = json.loads(self.rfile.read(int(self.headers["Content-Length"])) or "{}")
        if gate["down"]: return self.answer(503, {})
        if self.path == "/tvs/register":
            regs.append(b); return self.answer(200, {"tv_id": "ps5_1", "name": "Woonkamer", "token": gate["token"], "mqtt": None}) if gate["confirm"] else self.answer(202, {"pairing": {"code": "482913"}})
        if self.headers.get("Authorization") != "Bearer " + gate["token"]: return self.answer(401, {})
        if self.path == "/own-playlist": own.append(b["own"]); return self.answer(200, {"ok": True})
        if b.get("bye"): said.append(("bye", True)); return self.answer(200, {"messages": []})
        for m in b.get("publish", []): said.append((m["t"], m["p"]))
        got = []
        if b.get("wait"):
            try: got.append(orders.get(timeout=min(b["wait"], 4)))
            except queue.Empty: pass
        self.answer(200, {"name": "Woonkamer", "messages": [{"t": t, "p": p} for t, p in got]})
class Provider(http.server.BaseHTTPRequestHandler):
    def log_message(self, *a): pass
    def do_GET(self):
        n = self.path.split("/")[-1]; base = f"http://127.0.0.1:{self.server.server_port}"
        if n == "list.m3u":
            b = "#EXTM3U\n" + "".join(f'#EXTINF:-1 group-title="{g}",{t}\n{base}/{u}\n' for t, g, u in [("NL | NPO 1 HD", "NL | Nederland", "live/live1080i.ts"), ("NL | NPO 2", "NL | Nederland", "live/live576.ts"), ("NL | RTL 4", "NL | Nederland", "live/live576.ts"), ("Geheim", "NL | XXX", "live/live576.ts"),
                ("Dune (2021)", "Films", "movie/film.mkv"), ("Dark S01E01", "Series", "series/film.mkv"), ("Dark S01E02", "Series", "series/film.mkv?2"), ("Dark S02E01", "Series", "series/film.mkv?3")])
            self.send_response(200); self.end_headers(); self.wfile.write(b.encode()); return
        p = os.path.join(media, n.split("?")[0])
        if not os.path.exists(p): self.send_response(404); self.end_headers(); return
        size = os.path.getsize(p); r = self.headers.get("Range", ""); a = int(r[6:].split("-")[0]) if r.startswith("bytes=") else 0
        try:
            self.send_response(206 if r else 200); live = "/live/" in self.path
            if r and not live: self.send_header("Content-Range", f"bytes {a}-{size-1}/{size}")
            if not live: self.send_header("Content-Length", str(size - a))
            self.end_headers(); f = open(p, "rb"); f.seek(0 if live else a); t = time.time(); n = 0
            while d := f.read(18800):
                self.wfile.write(d); n += len(d)
                if live: time.sleep(max(0, n / (size / 90) - 4 - (time.time() - t)))
        except (BrokenPipeError, ConnectionResetError): pass
def serve(at, h): s = http.server.ThreadingHTTPServer(at, h); s.daemon_threads = True; threading.Thread(target=s.serve_forever, daemon=True).start(); return s
addon = serve(("127.0.0.5", 8765), Addon); provider = serve(("127.0.0.1", 0), Provider)
d = tempfile.mkdtemp(); json.dump({"url": f"http://127.0.0.1:{provider.server_port}/list.m3u", "lang": "nl", "langset": "1"}, open(d + "/settings.json", "w"))
json.dump({"pin": "x", "liveLock": ["NL | XXX"]}, open(d + "/prefs.json", "w"))
env = dict(os.environ, ULTIMATEIPTV_DATA=d, ULTIMATEIPTV_KEYS=d + "/keys", ULTIMATEIPTV_OWN_ADDRESS="127.0.0.77", SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy", ASAN_OPTIONS="detect_leaks=0")
start = lambda: subprocess.Popen([prog], env=env, stdout=subprocess.DEVNULL, stderr=open(d + "/err", "a")); p = start()
log = lambda: open(d + "/log.txt").read() if os.path.exists(d + "/log.txt") else ""
def when(f, n=12):
    e = time.time() + n
    while time.time() < e:
        v = f()
        if v: return v
        time.sleep(.05)
    return None
def keys(k, wait=.35):
    for x in k:
        open(d + "/k", "w").write(x); os.rename(d + "/k", d + "/keys"); when(lambda: not os.path.exists(d + "/keys"), 3); time.sleep(wait)
def shot(name):
    if not shots: return
    from PIL import Image; keys("s", .8); Image.frombytes("RGB", (1920, 1080), open(d + "/screen.raw", "rb").read(), "raw", "BGRX").resize((960, 540)).save(f"{shots}/{name}.png")
def last(t): l = [x for k, x in said if k == t]; return l[-1] if l else {}
def order(t, text, back, n=12):
    a = len(said); orders.put((t, text)); return when(lambda: next((x for k, x in said[a:] if k == back), None), n) or {}
state = lambda **w: when(lambda: all(last("state").get(k) == v for k, v in w.items()) and last("state"))

check(when(lambda: "list: 4 channels" in log()), "playlist"); time.sleep(1); check(not regs and not said, "nothing is asked by itself")
keys("uo", .6); keys("dddd"); time.sleep(.3); shot("h-settings"); keys("ro"); check(when(lambda: regs), "finds the add-on on the network by itself"); time.sleep(.8); shot("h-code")
check(regs[0]["platform"] == "ps5" and regs[0]["pairing"] == 1 and regs[0]["duid"].startswith("ha-") and open(d + "/device").read()[4:20] not in json.dumps(regs[0]), "its own number, not the one of the licence")
gate["confirm"] = True; check(when(lambda: "linked" in log()), "confirmed in Home Assistant"); check(state(state="stopped", channel=None), "says that nothing is on"); time.sleep(.5); shot("h-linked")
c = when(lambda: last("channels")); check(c and [x[0] for x in c["channels"]] == ["NL | NPO 1 HD", "NL | NPO 2", "NL | RTL 4"], "the channels, without the protected ones"); check(when(lambda: own) and own[0]["type"] == "m3u", "its playlist, for search and voice")
keys("b", .5); shot("h-section")

r = order("set_channel", "npo een", "set_channel/result"); check(r.get("ok") and r["channel"] == "NL | NPO 1 HD", f"a channel by voice, out of the settings {r}"); s = state(state="playing", channel="NL | NPO 1 HD", number=1); check(s and last("current_channel") == "NL | NPO 1 HD", "playing")
r = order("set_channel", "npo 9", "set_channel/result"); check(not r.get("ok") and r["error"] == "not_found", f"not there {r}")
r = order("set_channel", "geheim", "set_channel/result"); check(not r.get("ok") and r["error"] == "locked", f"behind the PIN {r}")
r = order("command", "next", "command/result"); check(r.get("ok") and state(channel="NL | NPO 2", state="playing"), "next channel")
r = order("command", "volume 30", "command/result"); check(r.get("ok") and r["value"] == 30 and state(volume=30), "volume"); shot("h-volume"); r = order("command", "mute", "command/result"); check(state(muted=True), "sound off"); keys("d"); check(state(muted=False), "a button on the controller: sound on")
orders.put(("notify", json.dumps({"text": "Er staat iemand bij de voordeur. De bel is om 19:42 gegaan, en het pakket ligt naast de deur.", "seconds": 5}))); time.sleep(1.2); shot("h-notify")
r = order("command", '{"command":"seek","value":30}', "command/result"); check(not r.get("ok") and r["error"] == "seek_unavailable", "live cannot jump")

r = order("vod/play", json.dumps({"request_id": "q1", "title": "Dune", "year": 2021}), "vod/play/result"); check(r.get("ok") and r["request_id"] == "q1" and r["title"] == "Dune", f"a movie {r}"); s = state(state="playing", vod_title="Dune (2021)") or state(state="playing"); check(s and s["vod_duration"] > 0 and s["seekable"], f"movie plays {s}")
r = order("command", '{"command":"seek_to","value":40}', "command/result"); check(r.get("ok") and when(lambda: (last("state").get("vod_position") or 0) >= 38), "to a place in the movie"); r = order("command", "pause", "command/result"); check(state(state="paused"), "pause"); order("command", "play_pause", "command/result"); check(state(state="playing"), "and on")
r = order("command", "sleep 30", "command/result"); check(r.get("ok") and when(lambda: last("state").get("sleep_until")), "sleep timer"); r = order("command", "dance", "command/result"); check(r.get("error") == "unknown_command", "unknown order")
r = order("vod/play", json.dumps({"request_id": "q2", "title": "Dark", "kind": "series", "season": 1, "episode": 2}), "vod/play/result"); check(r.get("ok") and "S1 E2" in r["title"], f"an episode {r}"); check(when(lambda: last("state").get("vod_is_series") and last("state")["state"] == "playing"), "plays")
r = order("command", "next_episode", "command/result"); check(r.get("ok") and when(lambda: "S2 E1" in (last("state").get("vod_title") or "")), "next episode"); r = order("command", "next_episode", "command/result"); check(r.get("error") == "no_next_episode", "that was the last")
r = order("vod/play", json.dumps({"request_id": "q3", "title": "Dark", "kind": "series", "season": 7, "episode": 1}), "vod/play/result"); check(r.get("error") == "no_episode", f"no such episode {r}")
r = order("vod/play", json.dumps({"request_id": "q4", "title": "Drak"}), "vod/play/result"); check(r.get("error") == "not_found" and "Dark" in r["alternatives"], f"what looks like it {r}")
r = order("command", "stop", "command/result"); check(state(state="stopped"), "stop"); r = order("command", "play", "command/result"); check(r.get("ok") and state(state="playing"), "play: the last channel"); order("command", "stop", "command/result"); r = order("command", "pause", "command/result"); check(r.get("error") == "not_playing", "nothing to pause")
n = len([1 for k, _ in said if k == "state"]); time.sleep(4); check(len([1 for k, _ in said if k == "state"]) - n <= 1, "quiet when nothing happens")

gate["down"] = True; check(when(lambda: "gone" in log(), 15), "add-on away"); keys("m", .5); gate["down"] = False; a = len(said); check(when(lambda: any(k == "channels" for k, _ in said[a:]), 40), "there again: tells everything again"); check(len(own) == 1, "the playlist only once")
p.send_signal(signal.SIGTERM); check(p.wait(10) == 0 and said[-1][0] == "bye", "closed: says so")
a = len(said); p = start(); check(when(lambda: any(k == "state" for k, _ in said[a:]), 15), "after a restart by itself"); gate["token"] = "OTHER"; check(when(lambda: "no longer linked" in log(), 15) and json.load(open(d + "/home.json"))["token"] == "", "removed in Home Assistant: unlinked here")
check("TOK" not in log() and "list.m3u" not in log() and "Dune" not in log(), "no keys or titles in the log")
addon.shutdown(); addon.server_close(); keys("uo", .6); keys("dddd"); keys("ro"); check(when(lambda: "add-on not found" in log(), 20), "no add-on: says so"); time.sleep(.6); shot("h-none")
p.send_signal(signal.SIGTERM); check(p.wait(15) == 0, "closes cleanly"); e = open(d + "/err").read(); check("ERROR" not in e and "runtime error" not in e, "no memory errors " + e[:800])
if bad: print(log()[-3000:])
sys.exit(bad)
