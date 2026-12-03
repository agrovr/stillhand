"""Talks to the running panel over the network, the way a browser does. Usage: paneltest.py [port]"""
import base64, hashlib, json, os, socket, struct, sys, time, urllib.request, urllib.error
PORT = int(sys.argv[1]) if len(sys.argv) > 1 else 8080
checks = failed = 0
def check(ok, what):
    global checks, failed
    checks += 1
    if not ok: failed += 1; print("  FAIL", what)

class WS:
    def __init__(self, origin=None, version="13", host=None):
        self.s = socket.create_connection(("127.0.0.1", PORT), 5); self.s.settimeout(5); self.buf = b""
        key = base64.b64encode(os.urandom(16)).decode()
        self.s.sendall((f"GET /ws HTTP/1.1\r\nHost: {host or 'localhost:' + str(PORT)}\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
            f"Sec-WebSocket-Key: {key}\r\nSec-WebSocket-Version: {version}\r\nOrigin: {origin or f'http://localhost:{PORT}'}\r\n\r\n").encode())
        while b"\r\n\r\n" not in self.buf:
            d = self.s.recv(4096)
            if not d: break
            self.buf += d
        head, _, self.buf = self.buf.partition(b"\r\n\r\n")
        self.head = head.decode()
        want = base64.b64encode(hashlib.sha1((key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11").encode()).digest()).decode()
        self.ok = " 101 " in self.head and want in self.head
    def need(self, n):
        while len(self.buf) < n:
            d = self.s.recv(4096)
            if not d: raise EOFError
            self.buf += d
        out, self.buf = self.buf[:n], self.buf[n:]; return out
    def recv(self):
        while True:
            a, b = self.need(2); n = b & 127
            if n == 126: n = struct.unpack(">H", self.need(2))[0]
            body = self.need(n)
            if a & 15 == 8: raise EOFError
            if a & 15 == 1: return json.loads(body)
    def raw(self, data): self.s.sendall(data)
    def send(self, text):
        b = text.encode(); m = os.urandom(4)
        self.raw(bytes([0x81, 0x80 | len(b)]) + m + bytes(c ^ m[i % 4] for i, c in enumerate(b)))
    def drive(self, v, w, seconds):
        end = time.time() + seconds; last = None
        while time.time() < end: self.send(f"j {v} {w}"); last = self.recv()
        return last
    def closed(self):
        try:
            for _ in range(200): self.recv()
            return False
        except (EOFError, OSError): return True
    def close(self): self.s.close()

def get(path):
    try:
        with urllib.request.urlopen(f"http://localhost:{PORT}{path}", timeout=5) as r: return r.status, r.read(), r.headers
    except urllib.error.HTTPError as e: return e.code, b"", e.headers
def latest(ws, seconds=.3):
    end = time.time() + seconds; m = None
    while time.time() < end: m = ws.recv()
    return m

code, body, head = get("/"); check(code == 200 and b"<html" in body, "serves the page")
check("default-src 'self'" in (head.get("Content-Security-Policy") or ""), "page may only load its own files")
for p in ("/nope", "/../secpol.bin", "/..%2fsecpol.bin", "//proc/boot/motor", "/%00"): check(get(p)[0] == 404, "refuses " + p)
ws = WS(); check(ws.ok, "websocket handshake")
m = ws.recv(); check(m["driver"] is True, "first browser drives")
viewer = WS(); check(viewer.recv()["driver"] is False, "second browser only watches")
m = ws.drive(0, 0, .8); check(m["reason"] == 0, "ready after release")
m = ws.drive(.4, 0, .5); check(m["motor"]["v"] > .2, "drives")
x = latest(viewer); check(x["motor"]["v"] == 0 and x["reason"] == 3, "silent driver stops the chair")
ws.drive(0, 0, .8)
for _ in range(20): viewer.send("j 0.9 0"); viewer.recv()
m = latest(ws); check(m["motor"]["v"] == 0, "viewer cannot drive")
viewer.send("d s"); time.sleep(.3); check(latest(ws)["kids"]["safety"]["restarts"] == 0, "viewer cannot use demo faults")
for bad in ("j nan 0", "j inf 0", "j 5 0"):
    ws.drive(0, 0, .8); ws.drive(.4, 0, .3); ws.send(bad); check(latest(ws, .2)["motor"]["v"] == 0, "stops on " + bad)
for junk in ("", "j", "j 1", "zzz", "d", "d zz", "j 1 2 3"): ws.send(junk); ws.recv()
check(ws.drive(0, 0, .8)["reason"] == 0, "survives junk text")
ws.drive(.4, 0, .4); viewer.send("j 0.4 0"); ws.close()
t = viewer.drive(.4, 0, 1); check(t["motor"]["v"] == 0 and t["reason"] == 7, "closed tab stops the chair even if the next driver is holding the stick")
t = latest(viewer, .4); check(t["motor"]["v"] == 0 and t["reason"] == 3, "silence stops the chair")
check(viewer.recv()["driver"] is True, "driving passes to the next browser")
for name, frame in (("oversized", bytes([0x81, 0xFE, 0x40, 0]) + os.urandom(4)), ("huge", bytes([0x81, 0xFF]) + b"\x7f" * 8),
                    ("unmasked", b"\x81\x02hi"), ("fragmented", bytes([0x01, 0x81]) + b"\0\0\0\0a"), ("reserved bits", bytes([0xF1, 0x80]) + b"\0" * 4)):
    c = WS(); c.raw(frame); check(c.closed(), name + " frame closes that browser"); c.close()
check(viewer.drive(0, 0, .8)["reason"] == 0, "others unaffected by bad frames")
c = WS(origin="http://evil.example"); check(not c.ok, "another website cannot connect"); c.close()
c = WS(origin="http://evil.example", host="evil.example"); check(not c.ok, "a website pointed at this computer cannot connect"); c.close()
c = WS(version="8"); check(not c.ok, "wrong version refused"); c.close()
s = socket.create_connection(("127.0.0.1", PORT)); s.sendall(b"GET /" + b"a" * 9000); check(viewer.drive(0, 0, .3) is not None, "survives long request"); s.close()
idle = [socket.create_connection(("127.0.0.1", PORT)) for _ in range(40)]
check(viewer.drive(0, 0, .5) is not None, "survives 40 idle connections"); [i.close() for i in idle]
time.sleep(.5); check(get("/")[0] == 200, "page still served")
b0 = viewer.recv()["breakin"]["tries"]; viewer.send("d x"); m = latest(viewer, .6); check(m["breakin"]["tries"] == b0 + 1 and m["breakin"]["errno"] in (1, 13), "break-in refused")
viewer.drive(0, 0, .8); viewer.drive(.4, 0, .4); viewer.send("d S"); m = viewer.drive(.4, 0, .5); check(m["motor"]["v"] == 0, "frozen safety program: stopped")
for _ in range(60):
    m = viewer.drive(0, 0, .1)
    if m["kids"]["safety"]["restarts"] and m["reason"] == 0: break
check(m["kids"]["safety"]["restarts"] == 1 and m["reason"] == 0, "recovers from frozen safety program")
viewer.send("t"); m = viewer.drive(.0, 0, .4); check(m["reason"] == 6, "tilt stops"); viewer.send("t")
m = viewer.drive(.4, 0, .4); check(m["reason"] == 7 and m.get("cause") == 6, "still says tilt was the cause until the stick is released")
viewer.send("r"); m = viewer.drive(0, 0, .8); check(m["reason"] == 0 and m.get("cause") == 0, "cause clears when ready again")
for _ in range(100):
    m = viewer.drive(.9, 0, .1)
    if m["reason"] == 7: break
check(m["reason"] == 7 and m.get("cause") == 5 and m.get("side") == 1, "wall ahead is still named as the cause")
viewer.send("r"); viewer.drive(0, 0, .8)
for path, kind in (("/app.js", "text/javascript"), ("/style.css", "text/css"), ("/mark.svg", "image/svg+xml"), ("/barlow-regular.ttf", "font/ttf"), ("/barlow-semibold.ttf", "font/ttf")):
    code, body, head = get(path); check(code == 200 and len(body) > 100 and kind in (head.get("Content-Type") or ""), "serves " + path)
viewer.send("d p"); check(viewer.closed(), "panel killed")
for _ in range(40):
    time.sleep(.25)
    try:
        n = WS()
        if n.ok: break
    except OSError: pass
check(n.ok and n.drive(0, 0, .8)["reason"] == 0, "panel restarts")
check(n.recv()["world"]["hit"] is False, "never touched a wall")
print(f"panel: {checks} checks, {failed} failed"); sys.exit(failed != 0)
