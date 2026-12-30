#!/usr/bin/env python3
"""Runs build/pkg/SensusFuelService.exe, the very file for the unit, in an ARM emulator, and lets it fetch the prices from the
real E-Control in Vienna, or with "milan" from the Italian ministry: its own TLS, its own certificate check, over this PC's network.

  python tests/emulate.py          needs: pip install unicorn pefile, build.py package, the internet

Windows CE is played by the functions below, which do what its documentation says. So this shows that the ARM program is
sound, not that the unit lets it out: its firewall and network permit are not here."""
import json
import os
import select
import shutil
import socket
import struct
import sys
import tempfile
import threading
import time
import traceback
import urllib.parse
import urllib.request

import pefile
from unicorn import Uc, UcError, UC_ARCH_ARM, UC_HOOK_CODE, UC_MODE_ARM
from unicorn.arm_const import *

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ROOT = tempfile.mkdtemp(prefix="fuel-emu-")
APP = os.path.join(ROOT, "HDD3", "Qt", "0x000000D6", "app")
os.makedirs(os.path.dirname(APP))
shutil.copytree(os.path.join(HERE, "build", "pkg"), APP)
STUBS, HEAP, HEAP_SIZE, STACKS, STACK = 0x70000000, 0x20000000, 0x08000000, 0x60000000, 0x100000
R = [UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2, UC_ARM_REG_R3]
REGS = R + [UC_ARM_REG_R4, UC_ARM_REG_R5, UC_ARM_REG_R6, UC_ARM_REG_R7, UC_ARM_REG_R8, UC_ARM_REG_R9, UC_ARM_REG_R10, UC_ARM_REG_R11, UC_ARM_REG_R12, UC_ARM_REG_SP, UC_ARM_REG_LR, UC_ARM_REG_CPSR]
VREGS = [UC_ARM_REG_D0 + i for i in range(32)]
BAD = 0xFFFFFFFF

pe = pefile.PE(os.path.join(APP, "SensusFuelService.exe"))
CPU = os.environ.get("CPU", "A9")                        # A9: the processor of an IHU 3.0; A15: of a 3.2
uc = Uc(UC_ARCH_ARM, UC_MODE_ARM)
uc.ctl_set_cpu_model({"A9": UC_CPU_ARM_CORTEX_A9, "A15": UC_CPU_ARM_CORTEX_A15}[CPU])
base = pe.OPTIONAL_HEADER.ImageBase
uc.mem_map(base, (pe.OPTIONAL_HEADER.SizeOfImage + 0xFFFF) & ~0xFFFF)
uc.mem_write(base, bytes(pe.get_memory_mapped_image()))
uc.mem_map(HEAP, HEAP_SIZE); uc.mem_map(STACKS, STACK * 8); uc.mem_map(STUBS, 0x10000)
uc.reg_write(UC_ARM_REG_C1_C0_2, uc.reg_read(UC_ARM_REG_C1_C0_2) | 0xF << 20); uc.reg_write(UC_ARM_REG_FPEXC, 0x40000000)
names = []
for e in pe.DIRECTORY_ENTRY_IMPORT:
    for i in e.imports:
        uc.mem_write(i.address, struct.pack("<I", STUBS + 4 * len(names))); names.append(i.name.decode())
uc.mem_write(STUBS, b"\x1e\xff\x2f\xe1" * 0x4000)       # bx lr

MODE = uc.reg_read(UC_ARM_REG_CPSR) & ~0x20


class Again(Exception): pass


class Thread:
    def __init__(self, n, pc, r0=0, r2=0):
        self.pc, self.regs, self.v = pc, [r0, 0, r2] + [0] * 10 + [STACKS + STACK * (n + 1) - 64, STUBS + 0xFFF0, MODE | (0x20 if pc & 1 else 0)], [0] * 32
        self.wait, self.dead = None, False


threads, now, error, handles, mutexes, named, log = [], None, 0, {}, {}, {}, []
top = HEAP + 64
sizes, free = {}, {}


def alloc(n):
    global top
    n = (n + 31) & ~15
    if free.get(n): a = free[n].pop(); uc.mem_write(a, bytes(n))
    else:
        a = top; top += n
        if top > HEAP + HEAP_SIZE: raise SystemExit("the program uses more than 128 MB")
    sizes[a] = n
    return a


def rd(a, n): return bytes(uc.mem_read(a, n))
def u32(a): return struct.unpack("<I", rd(a, 4))[0]
def w32(a, v): uc.mem_write(a, struct.pack("<I", v & BAD))
def wide(a):
    s = b""
    while s[-2:] != b"\0\0" or len(s) % 2: s += rd(a + len(s), 2)
    return s[:-2].decode("utf-16-le")
def cstr(a):
    s = b""
    while not s.endswith(b"\0"): s += rd(a + len(s), 1)
    return s[:-1]
def path(a): return ROOT + wide(a).replace("\\", os.sep)
def handle(o): h = 0x100 + 4 * len(handles); handles[h] = o; return h
def err(e): global error; error = e
def timed(ms):
    """True once the time of a waiting call is over"""
    if now.wait is None: now.wait = time.time() + (1e9 if ms == BAD else ms / 1000)
    return time.time() >= now.wait


def CreateFileW(n, access, share, sa, disp, *_):
    p = path(n)
    try:
        if disp == 3 or (disp == 4 and os.path.exists(p)): f = open(p, "r+b" if access & 0x40000000 else "rb")
        elif disp in (2, 4): f = open(p, "w+b")
        else: raise SystemExit("CreateFileW with %d" % disp)
        return handle(f)
    except OSError: err(2); return BAD
def ReadFile(h, buf, n, got, _): d = handles[h].read(n); uc.mem_write(buf, d); w32(got, len(d)); return 1
def WriteFile(h, buf, n, put, _): handles[h].write(rd(buf, n)); w32(put, n); return 1
def FlushFileBuffers(h): handles[h].flush(); return 1
def SetFilePointer(h, d, _, how): return handles[h].seek(struct.unpack("<i", struct.pack("<I", d))[0], how)
def GetFileSize(h, _): return os.fstat(handles[h].fileno()).st_size
def GetFileAttributesW(n): p = path(n); return BAD if not os.path.exists(p) else 0x10 if os.path.isdir(p) else 0x80
def CreateDirectoryW(n, _):
    try: os.mkdir(path(n)); return 1
    except OSError: return 0
def DeleteFileW(n):
    try: os.remove(path(n)); return 1
    except OSError: err(2); return 0
def MoveFileW(a, b):
    try: os.rename(path(a), path(b)); return 1
    except OSError: err(183); return 0
def FindFirstFileW(*_): return BAD
def CloseHandle(h):
    o = handles.pop(h, None) if not isinstance(handles.get(h), Thread) else None
    if hasattr(o, "close"): o.close()
    handles.setdefault(h, None); return 1
def CreateFileMappingW(f, sa, prot, hi, lo, n): k = wide(n); named.setdefault(k, alloc(lo)); return handle(k)
def MapViewOfFile(h, *_): return named[handles[h]]
def CreateMutexW(sa, own, n): err(0); h = handle("mutex"); mutexes[h] = [None, 0]; return h
def WaitForSingleObject(h, ms):
    m = mutexes[h]
    if m[1] and m[0] is not now: raise Again
    m[0] = now; m[1] += 1; return 0
def ReleaseMutex(h):
    m = mutexes[h]
    if m[0] is not now or not m[1]: raise SystemExit("a mutex is released by who does not have it")
    m[1] -= 1; return 1
def CreateThread(sa, stack, fn, arg, flags, tid): t = Thread(len(threads), fn, arg); threads.append(t); w32(tid, len(threads)); return handle(t)
def Sleep(ms):
    if not timed(ms): raise Again
    return 0
def GetTickCount(): return int(time.time() * 1000) & BAD
def GetLastError(): return error
WSAGetLastError = GetLastError
def GetModuleFileNameW(h, out, n): p = "\\HDD3\\Qt\\0x000000D6\\app\\SensusFuelService.exe"; uc.mem_write(out, (p + "\0").encode("utf-16-le")); return len(p)
def GetSystemTime(a): t = time.gmtime(); uc.mem_write(a, struct.pack("<8H", t.tm_year, t.tm_mon, (t.tm_wday + 1) % 7, t.tm_mday, t.tm_hour, t.tm_min, t.tm_sec, 0)); return 0
def LoadLibraryW(n): return 0                            # nothing that is looked up late: no firewall, no routes
def GetProcAddressW(*_): return 0
def LocalAlloc(flags, n): return alloc(n)
def LocalFree(a):
    if a:
        n = sizes.pop(a, None)
        if n is None: raise SystemExit("memory at %x is given back twice, or was never taken" % a)
        free.setdefault(n, []).append(a)
    return 0
def MultiByteToWideChar(cp, f, s, n, out, cap):
    d = (cstr(s) if n == BAD else rd(s, n)).decode("utf-8", "replace") + ("\0" if n == BAD else ""); b = d.encode("utf-16-le")
    if cap and len(b) // 2 > cap: err(122); return 0
    if cap: uc.mem_write(out, b)
    return len(b) // 2
def WideCharToMultiByte(cp, f, s, n, out, cap, *_): b = wide(s).encode() + b"\0"; uc.mem_write(out, b[:cap]) if cap else None; return len(b)
def OutputDebugStringW(a): log.append(wide(a).strip()); return 0
def TerminateProcess(*_): raise SystemExit("the program ended itself: " + "\n".join(log[-5:]))


port = None
def WSAStartup(*_): return 0
def new_socket(*_): s = socket.socket(); s.setblocking(False); return handle(s)
def ioctlsocket(*_): return 0
def getsockopt(s, level, name, val, n): w32(val, handles[s].getsockopt(socket.SOL_SOCKET, socket.SO_ERROR)); return 0
def bind(s, a, n): global port; handles[s].bind(("127.0.0.1", 0)); port = handles[s].getsockname()[1]; return 0
def listen(s, n): handles[s].listen(5); return 0
def accept(s, a, n): c, _ = handles[s].accept(); c.setblocking(False); return handle(c)
def connect(s, a, n):
    d = rd(a, 8)
    try: handles[s].connect((socket.inet_ntoa(d[4:8]), struct.unpack(">H", d[2:4])[0])); return 0
    except BlockingIOError: err(10035); return BAD
def closesocket(s): handles[s].close(); return 0
def recv(s, buf, n, f):
    try: d = handles[s].recv(n); uc.mem_write(buf, d); return len(d)
    except BlockingIOError: err(10035); return BAD
    except OSError as e: err(getattr(e, "winerror", 0) or 10054); return BAD
def send(s, buf, n, f):
    try: return handles[s].send(rd(buf, n))
    except BlockingIOError: err(10035); return BAD
    except OSError as e: err(getattr(e, "winerror", 0) or 10054); return BAD
def do_select(n, r, w, e, tv):
    sets = [[u32(p + 4 + 4 * i) for i in range(u32(p))] if p else [] for p in (r, w, e)]
    ready = select.select(*[[handles[h] for h in x] for x in sets], 0)
    if not any(ready):
        if not timed(u32(tv) * 1000 + u32(tv + 4) // 1000 if tv else BAD): raise Again
    total = 0
    for p, hs, ok in zip((r, w, e), sets, ready):
        if p:
            hs = [h for h in hs if handles[h] in ok]; total += len(hs); w32(p, len(hs))
            for i, h in enumerate(hs): w32(p + 4 + 4 * i, h)
    return total
def gethostbyname(n):
    try: ips = socket.gethostbyname_ex(cstr(n).decode())[2]
    except OSError: err(11001); return 0
    a = alloc(256); w32(a, n); w32(a + 4, a + 60); uc.mem_write(a + 8, struct.pack("<HHI", 2, 4, a + 16)); w32(a + 60, 0)
    for i, ip in enumerate(ips[:8]): w32(a + 16 + 4 * i, a + 100 + 4 * i); uc.mem_write(a + 100 + 4 * i, socket.inet_aton(ip))
    return a


here = dict(globals(), socket=new_socket, select=do_select)
table = [here.get(n) or (lambda *_, n=n: (_ for _ in ()).throw(SystemExit("not played: " + n))) for n in names]
counts = [f.__code__.co_argcount if not f.__code__.co_flags & 4 else 7 for f in table]
hit = []
uc.hook_add(UC_HOOK_CODE, lambda u, a, n, _: (hit.append(a), u.emu_stop()), begin=STUBS, end=STUBS + 0xFFFF)


def run(t):
    """one thread until it has to wait; True if it got anywhere"""
    global now
    now = t
    uc.reg_write(UC_ARM_REG_CPSR, t.regs[-1])
    for r, v in zip(REGS[:-1], t.regs): uc.reg_write(r, v)
    for r, v in zip(VREGS, t.v): uc.reg_write(r, v)
    moved = False
    for _ in range(4000):
        if not STUBS <= t.pc < STUBS + 0x10000:
            hit.clear()
            uc.emu_start(t.pc, 0)
            if not hit: raise SystemExit("stopped at %x" % uc.reg_read(UC_ARM_REG_PC))
            t.pc = hit[-1]
        i = (t.pc - STUBS) // 4
        if i >= len(names): t.dead = True; return True   # the thread's function returned
        sp = uc.reg_read(UC_ARM_REG_SP); a = [uc.reg_read(r) for r in R] + list(struct.unpack("<3I", rd(sp, 12)))
        try: v = table[i](*a[:counts[i]])
        except Again: break
        t.wait = None; moved = True
        uc.reg_write(UC_ARM_REG_R0, (v or 0) & BAD)
        t.pc = uc.reg_read(UC_ARM_REG_LR)
        if t.pc & 1: uc.reg_write(UC_ARM_REG_CPSR, uc.reg_read(UC_ARM_REG_CPSR) | 0x20)
        else: uc.reg_write(UC_ARM_REG_CPSR, uc.reg_read(UC_ARM_REG_CPSR) & ~0x20)
        if names[i] in ("ReleaseMutex", "Sleep"): break
    t.regs = [uc.reg_read(r) for r in REGS]; t.v = [uc.reg_read(r) for r in VREGS]
    return moved


WHERE, NAME = ((45.46, 9.19), "Milan") if "milan" in sys.argv else ((48.2, 16.37), "Vienna")
results = []
def check(name, ok, detail=""): results.append(ok); print("%s  %s%s" % ("ok  " if ok else "FAIL", name, "" if ok else "  -> %s" % str(detail)[:700]), flush=True)


def user():
    """what the screen would do, from outside"""
    def call(method, p, **q):
        with urllib.request.urlopen(urllib.request.Request("http://127.0.0.1:%d/api/%s?%s" % (port, p, urllib.parse.urlencode(q)), method=method), timeout=60) as r: return json.loads(r.read())
    def until(what, p, seconds):
        end = time.time() + seconds
        while time.time() < end:
            o = call("GET", p); call("GET", "state")
            if what(o): return o
            time.sleep(0.2)
        return o
    try:
        while port is None: time.sleep(0.05)
        w32(named["SensusFuelPermit"], 0)
        s = call("GET", "state"); check("it starts and answers", s["asked"] is False and abs(s["now"] - time.time()) < 5, s)
        call("POST", "online", on=1); until(lambda _: u32(named["SensusFuelLink"]), "state", 5)
        link = named["SensusFuelLink"]; uc.mem_write(link + 12, struct.pack("<ii", *[round(v * 3600000) for v in WHERE])); w32(link + 8, 2)
        s = until(lambda s: s["known"], "state", 15); check("a position from the unit gets its name", NAME in s["name"] + s["sub"], s)
        g = until(lambda g: g["loaded"], "stations", 75); s = call("GET", "state")
        n = [i for i in g["items"] if i["nearest"]]; c = [i for i in g["items"] if i["cheapest"]]
        check("the ARM program fetches real prices over its own TLS", g["priced"] and len(n) == 1 and len(c) == 1, (s["error"], log[-8:]))
        if n and c: print("      nearest %s %d m %d, cheapest %s %d m %d" % (n[0]["name"], n[0]["m"], n[0]["price"], c[0]["name"], c[0]["m"], c[0]["price"]), flush=True)
        priced = [i["price"] for i in g["items"] if i["price"]]; check("the cheapest is the lowest of the list", c and c[0]["price"] == min(priced), priced[:5])
    except Exception: check("no surprise", False, traceback.format_exc())
    results.append(None)


threads.append(Thread(0, base + pe.OPTIONAL_HEADER.AddressOfEntryPoint, 0, alloc(4)))
named["SensusFuelPermit"] = alloc(1024)
threading.Thread(target=user, daemon=True).start()
began, beat, seq = time.time(), 0, 0
while None not in results and time.time() - began < 100:
    # the screen's half of the network permit (view/permit_view.h): grants what is asked
    p = named["SensusFuelPermit"]; w32(p, GetTickCount() or 1); want = u32(p + 4)
    if want != u32(p + 264): w32(p + 268, 1); w32(p + 264, want)
    if not any([run(t) for t in list(threads) if not t.dead]): time.sleep(0.002)
print("\n".join(log[-14:]))
print("%d checks, %d failed, %.0f s, %d kB of memory used at most" % (len(results) - 1, results.count(False), time.time() - began, (top - HEAP) // 1024))
shutil.rmtree(ROOT, ignore_errors=True)
sys.stdout.flush()
os._exit(1 if False in results or None not in results else 0)
