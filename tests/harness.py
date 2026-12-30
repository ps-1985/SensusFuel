"""harness.py - the real service (the PC build) against a folder that stands in for the unit, and stand-ins for the sources of prices"""
import atexit
import json
import mmap
import os
import shutil
import socket
import struct
import subprocess
import sys
import tempfile
import threading
import time
import urllib.error
import urllib.parse
import urllib.request
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SVC = os.path.join(HERE, "build", "host", "fuelsvc.exe")
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, "tests"))
failed, count = [], 0


def check(name, ok, detail=""):
    global count
    count += 1
    if not ok:
        failed.append(name)
    print("%s  %s%s" % ("ok  " if ok else "FAIL", name, "" if ok else "  -> %s" % (str(detail)[:600],)), flush=True)
    return ok


def finish():
    print("%d checks, %d failed%s" % (count, len(failed), ": " + "; ".join(failed) if failed else ""), flush=True)
    os._exit(1 if failed else 0)


class Sources:
    """plays every source of prices: the service asks for /<host>/<path>"""

    def __init__(self):
        me = self
        self.asked, self.status, self.answer = [], {}, {}

        class H(BaseHTTPRequestHandler):
            protocol_version = "HTTP/1.1"

            def log_message(self, *a): pass

            def do_POST(self): self.do_GET(self.rfile.read(int(self.headers["Content-Length"])))

            def do_GET(self, sent=None):
                path, _, q = self.path.partition("?")
                q = dict(urllib.parse.parse_qsl(q, keep_blank_values=True)) if sent is None else json.loads(sent)
                host = path.split("/")[1]
                me.asked.append((path, q, dict(self.headers)))
                a = me.answer.get(host)
                a = a(path, q) if callable(a) else a
                body = a.encode() if isinstance(a, str) else json.dumps(a if a is not None else {}).encode()
                self.send_response(me.status.get(host, 200))
                self.send_header("Content-Type", "application/json")
                self.send_header("Transfer-Encoding", "chunked")
                self.end_headers()
                for i in range(0, len(body), 1400):
                    p = body[i:i + 1400]
                    self.wfile.write(b"%x\r\n%s\r\n" % (len(p), p))
                self.wfile.write(b"0\r\n\r\n")
        self.http = ThreadingHTTPServer(("127.0.0.1", 0), H)
        self.http.daemon_threads = True
        self.http.handle_error = lambda *a: None               # the service hangs up on what it does not want
        self.url = "http://127.0.0.1:%d" % self.http.server_port
        threading.Thread(target=self.http.serve_forever, daemon=True).start()

    def hosts(self): return [p.split("/")[1] for p, _, _ in self.asked]


class Unit:
    LINK = struct.Struct("<IIIiiIiiiI64s40sIiiIII")               # core/link.h

    def __init__(self, server=None, link=False, permit=False):
        import build
        self.proc = None
        atexit.register(lambda: self.proc and self.proc.kill())
        self.root = tempfile.mkdtemp(prefix="sensus-fuel-")
        self.app = os.path.join(self.root, "HDD3", "Qt", "0x000000D6", "app")
        self.data = os.path.join(self.root, "HDD3", "Qt", "0x000000D6", "data")
        build.content(self.app)
        with socket.socket() as s:
            s.bind(("127.0.0.1", 0))
            self.port = s.getsockname()[1]
        self.server, self.proc, self.permit = server, None, permit
        self.link_name = self.link = None
        if link and os.name == "nt":
            self.link_name = "SensusFuelTest%d" % self.port
            self.link = mmap.mmap(-1, self.LINK.size, tagname=self.link_name)
        elif link:                                             # posix.c maps a file
            self.link_name = "/tmp/fuel%d" % self.port         # short: the service takes 79 letters
            with open(self.link_name, "w+b") as f:
                f.truncate(self.LINK.size)
                self.link = mmap.mmap(f.fileno(), self.LINK.size)
        self.start()

    def start(self):
        a = [SVC, "--root", self.root, "--port", str(self.port)] + (["--server", self.server.url.replace("127.0.0.1", "localhost") if self.permit else self.server.url] if self.server else []) + (["--permit"] if self.permit else []) + (["--link", self.link_name] if self.link else [])
        self.proc = subprocess.Popen(a, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        for _ in range(100):
            try:
                self.get("log")
                return
            except OSError:
                time.sleep(0.05)
        raise SystemExit("the service does not answer")

    def kill(self):
        self.proc.kill()
        self.proc.wait()

    def end(self):
        self.kill()
        if self.link:
            self.link.close()
            if os.name != "nt": os.remove(self.link_name)
        shutil.rmtree(self.root, ignore_errors=True)

    def log(self): return open(os.path.join(self.data, "fuel.log"), encoding="utf-8", errors="replace").read()

    def call(self, method, path, **q):
        url = "http://127.0.0.1:%d/api/%s" % (self.port, path) + ("?" + urllib.parse.urlencode(q) if q else "")
        try:
            with urllib.request.urlopen(urllib.request.Request(url, method=method), timeout=20) as r:
                return json.loads(r.read())
        except urllib.error.HTTPError as e:
            return dict(json.loads(e.read()), http=e.code)

    def get(self, path, **q): return self.call("GET", path, **q)
    def post(self, path, **q): return self.call("POST", path, **q)

    def until(self, what, seconds=12, path="state"):
        end = time.time() + seconds
        while time.time() < end:
            s = self.get(path)
            if what(s):
                return s
            time.sleep(0.05)
        return self.get(path)

    def place(self, text):
        """searches a place as the screen does and takes the first; returns it"""
        r = self.get("search", q=text)["results"]
        if r: self.post("place", name=r[0]["name"], lat=r[0]["lat"], lon=r[0]["lon"])
        return r[0] if r else None

    def stations(self, what=lambda g: g["loaded"], seconds=12):
        """waits for a list, looking as the screen does"""
        end = time.time() + seconds
        while time.time() < end:
            s, g = self.get("state"), self.get("stations")
            if not s["busy"] and what(g): break
            time.sleep(0.05)
        return g

    # the screen's half of the shared block
    def linked(self):
        k = "gps_want gps_state gps_seq lat lon units_known temp clock speed tile_seq text icon nav_seq nav_lat nav_lon car_use nav_done nav_ok".split()
        d = dict(zip(k, self.LINK.unpack(self.link[:self.LINK.size])))
        for t in ("text", "icon"): d[t] = d[t].split(b"\0")[0].decode("utf-8")
        return d

    def gps(self, lat, lon):
        seq = self.linked()["gps_seq"]
        self.link[8:12] = struct.pack("<I", seq + 1)
        self.link[12:20] = struct.pack("<ii", round(lat * 3600000), round(lon * 3600000))
        self.link[8:12] = struct.pack("<I", seq + 2)

    def took(self, ok):                                       # the view's answer to a destination
        self.link[160:168] = struct.pack("<II", self.linked()["nav_seq"], ok)

    def uses(self, tenths): self.link[156:160] = struct.pack("<I", tenths)

    def units(self, temp, clock, speed):
        self.link[24:36] = struct.pack("<iii", temp, clock, speed)
        self.link[20:24] = struct.pack("<I", 1)
