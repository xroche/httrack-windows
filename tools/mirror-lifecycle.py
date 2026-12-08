#!/usr/bin/env python3
"""Drive WinHTTrack through the ways a mirror ends, and fail on a wrong end or a hang.

Each scenario starts the GUI, runs mirrors of sites this process serves over HTTP and
FTP, and reads the end panel, the server's own log and the process exit. Each one has a
hard time limit, past which the app is killed and the scenario fails.
"""

import argparse
import ctypes
import glob
import os
import re
import shutil
import socket
import subprocess
import sys
import threading
import time
import traceback
from ctypes import wintypes
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

import win32con
import win32gui
from pywinauto.controls.win32_controls import ComboBoxWrapper

from wincapture import (
    Timeout,
    capture,
    click,
    controls,
    find,
    set_text,
    top_level_windows,
    wait,
    window_titled,
)

ID_WIZNEXT, ID_WIZFINISH = 0x3024, 0x3025
IDOK, IDCANCEL = 1, 2
NEEDED = (
    "IDC_lang",
    "IDC_STATIC_welcome",
    "IDC_projname",
    "IDC_projpath",
    "IDC_URL",
    "IDC_select_start",
    "IDC_inforun",
    "IDC_infoend",
    "IDC_nn0",
    "IDC_sk0",
)
# The progress rows, in order: IDC_sk0..IDC_sk13 are not one run in resource.h.
ROWS = 14

FINISHED = "Mirroring operation complete."
STOPPED = "Mirroring operation stopped before the end."
NO_RESULT = "The engine did not report its result in time."
FAILED_HEADER = "Links that failed on the network:"

user32 = ctypes.windll.user32
kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)


class Fail(Exception):
    pass


# ---------------------------------------------------------------------------- servers


class Requests:
    """Every HTTP request and FTP retrieval the servers saw, with how it ended."""

    def __init__(self):
        self.lock = threading.Lock()
        self.rows = []

    def begin(self, kind, path, cookie=None):
        row = {
            "kind": kind,
            "path": path,
            "cookie": cookie,
            "t0": time.monotonic(),
            "t1": None,
            "status": None,
            "sent": 0,
            "outcome": "open",
        }
        with self.lock:
            self.rows.append(row)
        return row

    def end(self, row, outcome, status=None):
        with self.lock:
            row["t1"] = time.monotonic()
            row["outcome"] = outcome
            if status is not None:
                row["status"] = status

    def match(self, pattern):
        with self.lock:
            return [dict(r) for r in self.rows if re.search(pattern, r["path"])]

    def dump(self, pattern=""):
        for r in self.match(pattern):
            took = f"{r['t1'] - r['t0']:.1f}s" if r["t1"] else "open"
            print(
                f"    {r['kind']} {r['path']} status={r['status']} {r['outcome']} "
                f"sent={r['sent']} {took} cookie={r['cookie']!r}"
            )


LOG = Requests()


class Site(BaseHTTPRequestHandler):
    """Every site the scenarios crawl, told apart by the first path segment."""

    slow_size, slow_chunk, slow_pause = 300_000, 1000, 0.2  # about 5 KB/s, a minute a page

    def route(self):
        p = self.path
        if p == "/robots.txt":
            return 404, None, b""
        m = re.fullmatch(r"/s1/(|ok\.html|missing\.html)", p)
        if m:
            if m.group(1) == "missing.html":
                return 404, None, b""
            if m.group(1) == "ok.html":
                return 200, None, page("ok", [])
            return 200, None, page("s1", ["ok.html", "missing.html"])
        m = re.fullmatch(r"/(slow|few)-(\w+)/(?:p(\d+)\.html)?", p)
        if m:
            if m.group(3) is None:
                n = 9 if m.group(1) == "slow" else 4
                return 200, None, page("slow", [f"p{k}.html" for k in range(1, n)])
            return 200, None, page("slow page", [], self.slow_size), "slow"
        m = re.fullmatch(r"/fast-(\w+)/(?:p(\d+)\.html)?", p)
        if m:
            if m.group(2) is None:
                return 200, None, page("fast", [f"p{k}.html" for k in range(1, 6)])
            return 200, None, page("fast page", [])
        # A cookie the index sets, and every page refuses a request that does not carry.
        m = re.fullmatch(r"/(cookie|a)-(\w+)/(?:c(\d+)\.html)?", p)
        if m:
            kind, tag, n = m.groups()
            pages, delay = (12, 4.0) if kind == "cookie" else (6, 2.0)
            want = f"lc{kind}{tag}=yes"
            if n is None:
                return (
                    200,
                    {"Set-Cookie": f"{want}; Path=/"},
                    page("cookie", [f"c{k}.html" for k in range(1, pages + 1)]),
                )
            if want not in (self.headers.get("Cookie") or ""):
                return 403, None, b""
            time.sleep(delay)
            return 200, None, page("cookie page", [])
        return 404, None, b""

    def do_GET(self):
        row = LOG.begin("http", self.path, self.headers.get("Cookie"))
        try:
            status, headers, body, *pace = self.route()
            self.send_response(status)
            for k, v in (headers or {}).items():
                self.send_header(k, v)
            self.send_header("Content-Type", "text/html")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            step, pause = (self.slow_chunk, self.slow_pause) if pace else (len(body) or 1, 0)
            for i in range(0, len(body), step):
                self.wfile.write(body[i : i + step])
                self.wfile.flush()
                row["sent"] = i + step
                if pause:
                    time.sleep(pause)
            LOG.end(row, "complete", status)
        except (ConnectionError, OSError) as e:
            LOG.end(row, f"aborted ({type(e).__name__})", row["status"] or status)

    def log_message(self, *_):
        pass


def page(title, links, size=0):
    body = "".join(f'<a href="{href}">{href}</a><br>' for href in links)
    head = f"<html><head><title>{title}</title></head><body>{body}<p>"
    tail = "</p></body></html>"
    pad = max(size - len(head) - len(tail), 0)
    return (head + "x" * pad + tail).encode()


def serve_http():
    server = ThreadingHTTPServer(("127.0.0.1", 0), Site)
    server.daemon_threads = True
    threading.Thread(target=server.serve_forever, daemon=True).start()
    return server.server_address[1]


def closed_port():
    """A loopback port nothing listens on, so a connection to it is refused."""
    s = socket.socket()
    s.bind(("127.0.0.1", 0))
    port = s.getsockname()[1]
    s.close()
    return port


def serve_ftp(root):
    """An anonymous FTP server over ROOT that sends at 16 KB/s, logging each RETR."""
    from pyftpdlib.authorizers import DummyAuthorizer
    from pyftpdlib.handlers import FTPHandler, ThrottledDTPHandler
    from pyftpdlib.servers import ThreadedFTPServer

    os.makedirs(root, exist_ok=True)
    for k in range(1, 5):
        with open(os.path.join(root, f"big{k}.bin"), "wb") as f:
            f.write(os.urandom(2_000_000))
    for k in range(1, 4):
        with open(os.path.join(root, f"small{k}.txt"), "w") as f:
            f.write(f"small file {k}\n" * 50)

    class Slow(ThrottledDTPHandler):
        write_limit = 16 * 1024

    class Handler(FTPHandler):
        dtp_handler = Slow
        rows = {}

        def ftp_RETR(self, file):
            Handler.rows[file] = LOG.begin("ftp", "/" + os.path.basename(file))
            return super().ftp_RETR(file)

        def on_file_sent(self, file):
            LOG.end(Handler.rows.pop(file), "complete", 226)

        def on_incomplete_file_sent(self, file):
            LOG.end(Handler.rows.pop(file), "aborted", 426)

    auth = DummyAuthorizer()
    auth.add_anonymous(root)
    Handler.authorizer = auth
    server = ThreadedFTPServer(("127.0.0.1", 0), Handler)
    threading.Thread(
        target=server.serve_forever, kwargs={"handle_exit": False}, daemon=True
    ).start()
    return server.address[1]


# ---------------------------------------------------------------------------- the GUI


def resource_ids(path):
    ids = {}
    for line in open(path, encoding="utf-8"):
        m = re.match(r"#define\s+(\w+)\s+(\d+)", line)
        if m:
            ids.setdefault(m.group(1), int(m.group(2)))
    missing = [n for n in NEEDED if n not in ids]
    if missing:
        raise SystemExit(f"{path} defines none of: {', '.join(missing)}")
    return ids


def boxes(pid, main):
    """The process's message boxes and dialogs, as (hwnd, text)."""
    out = []
    for hwnd in top_level_windows(pid):
        if hwnd != main and win32gui.GetClassName(hwnd) == "#32770":
            said = " / ".join(t for _, _, cls, t in controls(hwnd) if cls == "Static" and t)
            out.append((hwnd, f"{win32gui.GetWindowText(hwnd)!r}: {said}"))
    return out


class App:
    def __init__(self, exe, ids, outdir, name):
        self.ids, self.outdir, self.name = ids, outdir, name
        self.started = time.monotonic()
        self.proc = subprocess.Popen([exe], cwd=os.path.dirname(exe))
        self.pid = self.proc.pid
        self.main = None
        self.language()
        self.main = wait(
            lambda: window_titled(self.pid, r"WinHTTrack Website Copier - \["),
            "the main window",
            60,
        )
        self.pane("IDC_STATIC_welcome", "the welcome pane")

    first = True

    def language(self):
        """Only a first run asks for the language."""
        if not App.first:
            return
        App.first = False
        try:
            box = wait(
                lambda: window_titled(self.pid, "About WinHTTrack"), "the language dialog", 25
            )
        except Timeout:
            return
        combo = ComboBoxWrapper(
            wait(lambda: find(box, control_id=self.ids["IDC_lang"]), "the language list", 15)
        )
        combo.select("English")
        click(find(box, control_id=IDOK, class_name="Button"))
        wait(lambda: box not in top_level_windows(self.pid), "the language dialog to close", 15)

    def pane(self, anchor, what, timeout=30):
        def up():
            self.no_box(f"waiting for {what}")
            return find(self.main, control_id=self.ids[anchor])

        return wait(up, what, timeout)

    def no_box(self, what):
        found = boxes(self.pid, self.main)
        if found:
            raise Fail(f"{what}: unexpected box {found[0][1]}")

    def start(self, project, base, urls):
        """From the welcome pane to a running mirror of URLS."""
        click(find(self.main, control_id=ID_WIZNEXT))
        self.pane("IDC_projname", "the project pane")
        set_text(find(self.main, control_id=self.ids["IDC_projname"]), project)
        set_text(find(self.main, control_id=self.ids["IDC_projpath"]), base)
        click(find(self.main, control_id=ID_WIZNEXT))
        self.pane("IDC_URL", "the URL pane")
        set_text(find(self.main, control_id=self.ids["IDC_URL"]), "\r\n".join(urls))
        click(find(self.main, control_id=ID_WIZNEXT))
        self.pane("IDC_select_start", "the ready-to-start pane")
        click(find(self.main, control_id=ID_WIZFINISH))
        self.pane("IDC_inforun", "the progress pane", 60)
        print(f"  [{self.name}] mirror {project} running: {' '.join(urls)}")

    def answer(self, what, button=IDOK, timeout=15):
        """Answer the confirmation box the last click put up."""
        box = wait(lambda: next(iter(boxes(self.pid, self.main)), None), what, timeout)
        print(f"  [{self.name}] {what}: {box[1]}")
        click(find(box[0], control_id=button, class_name="Button"))
        wait(lambda: box[0] not in top_level_windows(self.pid), f"{what} to close", 15)

    def stop(self):
        """The progress pane's Cancel, then OK on its "Stop WinHTTrack?"."""
        page = win32gui.GetParent(find(self.main, control_id=self.ids["IDC_inforun"]))
        win32gui.PostMessage(page, win32con.WM_COMMAND, IDCANCEL, 0)
        self.answer("the stop question")

    def end_panel(self, timeout):
        """Wait for the end panel and return its text. A box on the way is a failure."""

        def ready():
            self.no_box("waiting for the end panel")
            hwnd = find(self.main, control_id=self.ids["IDC_infoend"])
            return hwnd and win32gui.GetWindowText(hwnd)

        text = wait(ready, "the end panel", timeout)
        print(f"  [{self.name}] end panel: {text!r}")
        return text

    def restart(self):
        """Finish on the end panel, which brings the wizard back in the same window."""
        click(find(self.main, control_id=ID_WIZFINISH))
        self.pane("IDC_STATIC_welcome", "the welcome pane after Finish")

    def rows(self):
        """The progress rows on screen, as (row, URL, file, its Skip button)."""
        out = []
        for r in range(ROWS):
            nn = find(self.main, control_id=self.ids[f"IDC_nn{r}"])
            sk = find(self.main, control_id=self.ids[f"IDC_sk{r}"], class_name="Button")
            nm = find(self.main, control_id=self.ids[f"IDC_nm{r}"])
            if nn and sk and nm:
                out.append((r, win32gui.GetWindowText(nm), win32gui.GetWindowText(nn), sk))
        return out

    def alive(self):
        return self.proc.poll() is None

    def responsive(self):
        return self.alive() and not user32.IsHungAppWindow(self.main)

    def kill(self):
        subprocess.run(
            ["taskkill", "/T", "/F", "/PID", str(self.pid)],
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
        )
        try:
            self.proc.wait(15)
        except subprocess.TimeoutExpired:
            pass

    def diagnose(self):
        print(f"  --- diagnostics for {self.name} ---")
        for hwnd in top_level_windows(self.pid):
            print(f"  {hwnd:#x} {win32gui.GetClassName(hwnd)!r} {win32gui.GetWindowText(hwnd)!r}")
            try:
                capture(hwnd, os.path.join(self.outdir, f"{self.name}_{hwnd:#x}.png"))
            except Exception as e:
                print(f"    capture failed: {e}")
            for child, cid, cls, text in controls(hwnd):
                if win32gui.IsWindowVisible(child) and text:
                    print(f"    id={cid} {cls!r} {text[:80]!r}")


# ---------------------------------------------------------------------------- probes


def crash_events(image, seconds):
    """Application Error, WER and hang events naming IMAGE in the last SECONDS."""
    ps = (
        "Get-WinEvent -FilterHashtable @{LogName='Application'; Id=1000,1001,1002; "
        f"StartTime=(Get-Date).AddSeconds(-{int(seconds) + 5})}} -ErrorAction "
        f"SilentlyContinue | Where-Object {{ $_.Message -match '{re.escape(image)}' }} | "
        "ForEach-Object { [string]$_.Id + ' ' + $_.Message.Split([char]10)[0] }"
    )
    out = subprocess.run(
        ["powershell", "-NoProfile", "-Command", ps], capture_output=True, text=True, timeout=60
    ).stdout
    return [line for line in out.splitlines() if line.strip()]


def crash_probe():
    """Crash a child python on purpose, and return whether the event log saw it. If it
    did not, a clean crash_events() for WinHTTrack proves nothing."""
    # A crash dialog would block the run; the event is logged without one.
    import winreg

    with winreg.CreateKey(
        winreg.HKEY_CURRENT_USER, r"Software\Microsoft\Windows\Windows Error Reporting"
    ) as key:
        winreg.SetValueEx(key, "DontShowUI", 0, winreg.REG_DWORD, 1)
    t0 = time.monotonic()
    rc = subprocess.run(
        [
            sys.executable,
            "-c",
            "import ctypes; ctypes.windll.kernel32.RaiseFailFastException(0, 0, 0)",
        ],
        timeout=60,
    ).returncode
    try:
        seen = wait(
            lambda: crash_events("python.exe", time.monotonic() - t0 + 30),
            "the crash event",
            30,
            poll=2,
        )
    except Timeout:
        seen = []
    print(f"  crash probe: python exited {rc & 0xffffffff:#x}, events {seen}")
    return bool(seen)


class Oplock:
    """A batch oplock on PATH: the next open of it by anyone else blocks until release()."""

    FSCTL_REQUEST_BATCH_OPLOCK = 0x00090008

    class OVERLAPPED(ctypes.Structure):
        _fields_ = [
            ("Internal", ctypes.c_void_p),
            ("InternalHigh", ctypes.c_void_p),
            ("Offset", wintypes.DWORD),
            ("OffsetHigh", wintypes.DWORD),
            ("hEvent", wintypes.HANDLE),
        ]

    def __init__(self, path):
        k = kernel32
        k.CreateFileW.restype = wintypes.HANDLE
        k.CreateFileW.argtypes = [
            wintypes.LPCWSTR,
            wintypes.DWORD,
            wintypes.DWORD,
            ctypes.c_void_p,
            wintypes.DWORD,
            wintypes.DWORD,
            wintypes.HANDLE,
        ]
        k.CreateEventW.restype = wintypes.HANDLE
        k.DeviceIoControl.argtypes = [
            wintypes.HANDLE,
            wintypes.DWORD,
            ctypes.c_void_p,
            wintypes.DWORD,
            ctypes.c_void_p,
            wintypes.DWORD,
            ctypes.c_void_p,
            ctypes.c_void_p,
        ]
        k.WaitForSingleObject.argtypes = [wintypes.HANDLE, wintypes.DWORD]
        k.CloseHandle.argtypes = [wintypes.HANDLE]
        self.handle = k.CreateFileW(path, 0x80000000, 7, None, 3, 0x40000000, None)
        if self.handle in (None, wintypes.HANDLE(-1).value):
            raise Fail(f"cannot open {path} for an oplock: {ctypes.get_last_error()}")
        self.ov = self.OVERLAPPED()
        self.ov.hEvent = k.CreateEventW(None, True, False, None)
        ok = k.DeviceIoControl(
            self.handle,
            self.FSCTL_REQUEST_BATCH_OPLOCK,
            None,
            0,
            None,
            0,
            None,
            ctypes.byref(self.ov),
        )
        err = ctypes.get_last_error()
        if ok or err != 997:  # ERROR_IO_PENDING is the grant
            self.release()
            raise Fail(f"no oplock on {path}: DeviceIoControl={ok} error={err}")

    def broken(self, ms=0):
        return kernel32.WaitForSingleObject(self.ov.hEvent, ms) == 0

    def release(self):
        if self.handle is not None:
            kernel32.CloseHandle(self.handle)
            self.handle = None


def held(path, pages, tries=6):
    """An oplock on PATH whose break came once no page matching PAGES was in flight, so
    from the engine's teardown. An earlier break is someone else, such as a scanner."""
    for _ in range(tries):
        try:
            lock = Oplock(path)
        except Fail as e:
            print(f"  {e}, retrying")
            time.sleep(1)
            continue
        wait(lambda: lock.broken() or None, f"an open of {path}", 120, poll=0.2)
        early = [r for r in LOG.match(pages) if not r["t1"]]
        if not early:
            return lock
        print(f"  {path} opened with {len(early)} pages in flight: not the engine's end")
        lock.release()
        time.sleep(0.5)
    raise Fail(f"no oplock on {path} survived to the engine's teardown")


# ---------------------------------------------------------------------------- checks


def verify(name, check, good, bad):
    """Run CHECK on the real data, and on mutated data it must reject. A check that
    passes the mutation is reported, because it could not have caught anything."""
    control = check(*bad)
    if control is None:
        raise Fail(f"{name}: the negative control passed, so the check is blind")
    err = check(*good)
    if err:
        raise Fail(f"{name}: {err}")
    print(f"  ok: {name}  (control rejected: {control})")


def has(text, needle):
    return None if needle in text else f"{needle!r} missing from {text!r}"


def lacks(text, needle):
    return None if needle not in text else f"{needle!r} present in {text!r}"


def served(rows, outcome="complete", status=200):
    """Every row ended with OUTCOME and STATUS, and there is at least one."""
    if not rows:
        return "no such request"
    bad = [r for r in rows if not r["outcome"].startswith(outcome) or r["status"] != status]
    return f"{len(bad)} of {len(rows)} not {outcome}/{status}: {bad[:3]}" if bad else None


def within(seconds, low, high):
    return None if low <= seconds <= high else f"{seconds:.1f}s, outside {low}-{high}s"


def files_under(root, names):
    missing = [n for n in names if not glob.glob(os.path.join(root, "**", n), recursive=True)]
    return f"not on disk: {missing}" if missing else None


# ---------------------------------------------------------------------------- scenarios


class Env:
    def __init__(self, args, ids):
        self.args, self.ids = args, ids
        self.http = serve_http()
        self.ftp = serve_ftp(args.ftp_root)
        self.base = args.base_path
        print(f"http on {self.http}, ftp on {self.ftp}, mirrors under {self.base}")

    def url(self, path):
        return f"http://127.0.0.1:{self.http}{path}"

    def app(self, name):
        return App(os.path.abspath(self.args.exe), self.ids, self.args.out, name)


def scenario_end_panel(env, app):
    """A refused connection is listed on the end panel, and a 404 is not."""
    closed = closed_port()
    gone = f"127.0.0.1:{closed}/gone.html"
    app.start("lc-endpanel", env.base, [env.url("/s1/"), f"http://{gone}"])
    text = app.end_panel(120)
    verify(
        "the 404 was really served",
        served,
        [LOG.match(r"^/s1/missing\.html$"), "complete", 404],
        [LOG.match(r"^/s1/missing\.html$")],
    )
    verify(
        "the panel lists the refused link",
        has,
        [text, gone],
        [text, f"127.0.0.1:{closed}/gone-not.html"],
    )
    verify(
        "the panel lists failed links under their header",
        has,
        [text, FAILED_HEADER],
        [text, FAILED_HEADER + " 9"],
    )
    verify("the panel leaves the 404 out", lacks, [text, "missing.html"], [text, gone])


def scenario_stop_restart_http(env, app):
    """Stop mid-transfer, then a second mirror in the same window runs to its end."""
    app.start("lc-stophttp", env.base, [env.url("/slow-s2/")])
    wait(lambda: len(LOG.match(r"^/slow-s2/p\d+\.html$")) >= 2, "two slow pages in flight", 60)
    app.stop()
    t_stop = time.monotonic()
    first = app.end_panel(45)
    print(f"  stop to end panel: {time.monotonic() - t_stop:.1f}s")
    wait(
        lambda: all(r["t1"] for r in LOG.match(r"^/slow-s2/p\d+\.html$")),
        "the server to see every slow transfer end",
        20,
    )
    verify(
        "the stop cut transfers short",
        served,
        [LOG.match(r"^/slow-s2/p\d+\.html$"), "aborted", 200],
        [LOG.match(r"^/slow-s2/p\d+\.html$")],
    )
    app.restart()
    app.start("lc-stophttp2", env.base, [env.url("/fast-s2/")])
    second = app.end_panel(120)
    verify("the first panel says stopped", has, [first, STOPPED], [second, STOPPED])
    verify("the second panel says complete", has, [second, FINISHED], [first, FINISHED])
    verify(
        "the second mirror fetched every page",
        served,
        [LOG.match(r"^/fast-s2/p\d+\.html$")],
        [LOG.match(r"^/slow-s2/p\d+\.html$")],
    )
    pages = [f"p{k}.html" for k in range(1, 6)]
    verify(
        "the second mirror wrote every page",
        files_under,
        [os.path.join(env.base, "lc-stophttp2"), pages],
        [os.path.join(env.base, "lc-stophttp"), pages],
    )


def scenario_stop_restart_ftp(env, app):
    """The same over FTP, where each transfer runs on its own engine worker thread."""
    ftp = f"ftp://127.0.0.1:{env.ftp}"
    app.start("lc-stopftp", env.base, [f"{ftp}/big{k}.bin" for k in range(1, 5)])
    wait(
        lambda: any(r["outcome"] == "open" for r in LOG.match(r"^/big\d\.bin$")),
        "an FTP transfer in flight",
        60,
    )
    time.sleep(3)
    app.stop()
    t_stop = time.monotonic()
    first = app.end_panel(45)
    print(f"  stop to end panel: {time.monotonic() - t_stop:.1f}s")
    wait(
        lambda: all(r["t1"] for r in LOG.match(r"^/big\d\.bin$")),
        "the FTP server to see " "every transfer end",
        20,
    )
    verify(
        "the stop cut the FTP transfers short",
        served,
        [LOG.match(r"^/big\d\.bin$"), "aborted", 426],
        [LOG.match(r"^/big\d\.bin$")],
    )
    app.restart()
    app.start("lc-stopftp2", env.base, [f"{ftp}/small{k}.txt" for k in range(1, 4)])
    second = app.end_panel(120)
    verify("the first panel says stopped", has, [first, STOPPED], [second, STOPPED])
    verify("the second panel says complete", has, [second, FINISHED], [first, FINISHED])
    verify(
        "the second mirror fetched every file",
        served,
        [LOG.match(r"^/small\d\.txt$"), "complete", 226],
        [LOG.match(r"^/big\d\.bin$"), "complete", 226],
    )
    names = [f"small{k}.txt" for k in range(1, 4)]
    verify(
        "the second mirror wrote every file",
        files_under,
        [os.path.join(env.base, "lc-stopftp2"), names],
        [os.path.join(env.base, "lc-stopftp"), names],
    )


def scenario_slow_end(env, app, mid=True):
    """The engine stalls after its end callback, past lance()'s 60 s wait, by blocking
    on cookies.txt. A second mirror must still run to its end, and the first one's late
    end must not stop it."""
    tag = "s4" if mid else "s4c"
    app.start(f"lc-slowend-{tag}", env.base, [env.url(f"/a-{tag}/")])
    wait(lambda: LOG.match(f"^/a-{tag}/$"), "the first mirror's index", 60)
    jar = os.path.join(env.base, f"lc-slowend-{tag}", "cookies.txt")
    open(jar, "w").close()
    lock = held(jar, f"^/a-{tag}/c\\d+\\.html$")
    try:
        slow_end_held(env, app, jar, lock, tag, mid)
    finally:
        lock.release()


def slow_end_control(env, app):
    """As slow-end, but the hold outlasts the second mirror, so the first mirror's late
    end cannot land in it. Tells a stop caused by that late end from any other cause."""
    scenario_slow_end(env, app, mid=False)


def slow_end_held(env, app, jar, lock, tag, mid):
    t_break = time.monotonic()
    print("  the engine is held in its teardown, after its end callback")
    first = app.end_panel(120)
    gave_up = time.monotonic() - t_break
    print(f"  end panel {gave_up:.1f}s after the hold began")
    # lance() waits 60 s for the results: a panel any sooner means the hold did not hold.
    verify("lance() gave up after its 60 s wait", within, [gave_up, 55, 80], [gave_up, 0, 50])
    verify("the given-up panel says no result came", has, [first, NO_RESULT], [FINISHED, NO_RESULT])
    app.restart()
    t_restart = time.monotonic()
    pattern = f"^/cookie-{tag}/c\\d+\\.html$"
    app.start(f"lc-slowend2-{tag}", env.base, [env.url(f"/cookie-{tag}/")])
    wait(lambda: LOG.match(pattern), "the second mirror's pages", 120)
    print(f"  second mirror's first page {time.monotonic() - t_restart:.1f}s after Finish")
    if mid:
        time.sleep(3)
        lock.release()
        print("  hold released: the first mirror's engine thread ends now, mid second mirror")
    second = app.end_panel(180)
    t_second = time.monotonic()
    if not mid:
        lock.release()
        print("  hold released after the second mirror ended")
        time.sleep(5)
    pages = LOG.match(pattern)
    print(f"  first panel: {first!r}")
    LOG.dump(f"^/cookie-{tag}/")
    verify(
        "the second mirror fetched all 12 pages with the cookie",
        lambda rows, n: (
            served(rows)
            or (
                None
                if len({r["path"] for r in rows}) == n
                else f"{len({r['path'] for r in rows})} distinct pages, not {n}"
            )
        ),
        [pages, 12],
        [pages[:-1], 12],
    )
    last = max(r["t1"] or t_second + 1 for r in pages)
    verify(
        "the second panel came after its last page",
        lambda t, end: (None if t >= end else f"panel {end - t:.1f}s before the last page ended"),
        [t_second, last],
        [t_second, t_second + 1],
    )
    verify("the second panel says complete", has, [second, FINISHED], [second, STOPPED])
    jar_now = open(jar, encoding="utf-8", errors="replace").read()
    verify(
        "the first mirror's late end wrote its jar",
        has,
        [jar_now, f"lca{tag}"],
        [jar_now, f"lccookie{tag}"],
    )
    if not app.responsive():
        raise Fail("the app is gone or hung after the second mirror")
    app.restart()


def scenario_close(env, app):
    """Close the main window mid-mirror: the process exits promptly and cleanly."""
    app.start("lc-close", env.base, [env.url("/slow-s5/")])
    wait(lambda: len(LOG.match(r"^/slow-s5/p\d+\.html$")) >= 2, "two slow pages in flight", 60)
    t0 = time.monotonic()
    win32gui.PostMessage(app.main, win32con.WM_CLOSE, 0, 0)
    app.answer("the quit question")
    try:
        code = app.proc.wait(30)
    except subprocess.TimeoutExpired:
        raise Fail(f"still running {time.monotonic() - t0:.0f}s after the close")
    took = time.monotonic() - t0
    print(f"  exited {code:#x} after {took:.1f}s")
    verify("the process exited within 30 s", within, [took, 0, 30], [took + 30.5, 0, 30])
    verify(
        "the exit code is 0",
        lambda c: None if c == 0 else f"exit code {c:#x}",
        [code],
        [0xC0000005],
    )


def scenario_skip(env, app, project="lc-skip", top="/slow-s6/"):
    """Skip one painted row: that URL's connection closes, and the others keep going."""
    trace = os.environ["WHTT_SKIP_TRACE"]
    app.start(project, env.base, [env.url(top)])
    rx = re.compile(r"^/p\d+\.html$")

    def painted():
        live = [row for row in app.rows() if rx.match(row[2]) and win32gui.IsWindowEnabled(row[3])]
        return live if len(live) >= 3 else None

    live = wait(painted, "three slow rows painted", 90)
    time.sleep(2)
    live = painted() or live
    row, nm, nn, button = live[1] if len(live) > 1 else live[0]
    path = nm[nm.index("/") :] + nn
    print(f"  rows: {[(r[0], r[1], r[2]) for r in live]}; skipping row {row} {nm}{nn}")
    others = {r["path"] for r in LOG.match("^" + top + r"p\d+\.html$") if r["outcome"] == "open"}
    others.discard(path)
    t_skip = time.monotonic()
    click(button)

    def gone():
        return next((r for r in LOG.match("^" + re.escape(path) + "$") if r["t1"]), None)

    try:
        wait(gone, f"{path} to close", 8)
        print("  the click closed it")
    except Timeout:
        # BM_CLICK can be dropped by a dialog that is not active, so tell the two apart.
        print(f"  {path} still open 8s after BM_CLICK, sending the button's WM_COMMAND")
        win32gui.PostMessage(
            win32gui.GetParent(button), win32con.WM_COMMAND, win32gui.GetDlgCtrlID(button), button
        )
        time.sleep(8)
    after = time.monotonic()
    LOG.dump("^" + top + "p")
    try:
        with open(trace) as f:
            print("  --- skip trace ---\n" + f.read())
    except OSError as e:
        print(f"  no skip trace: {e}")

    def closed_early(p):
        rows = [r for r in LOG.match("^" + re.escape(p) + "$") if r["t0"] < t_skip]
        if not rows:
            return f"{p} was not in flight at the skip"
        r = rows[0]
        if not r["outcome"].startswith("aborted"):
            return f"{p} is {r['outcome']} after the skip"
        return None if r["t1"] >= t_skip else f"{p} ended {t_skip - r['t1']:.1f}s before the skip"

    def kept_going(paths):
        if not paths:
            return "no other transfer was in flight"
        bad = [
            p
            for p in paths
            for r in LOG.match("^" + re.escape(p) + "$")
            if r["t0"] < t_skip and r["outcome"].startswith("aborted") and r["t1"] < after
        ]
        return f"also cut: {sorted(set(bad))}" if bad else None

    for log in ("hts-log.txt", "hts-err.txt"):
        try:
            with open(os.path.join(env.base, project, log), errors="replace") as f:
                print(f"  --- {log} ---\n" + "".join(f.readlines()[-30:]))
        except OSError as e:
            print(f"  no {log}: {e}")
    other = sorted(others)[0] if others else path
    verify("the skipped row's connection closed early", closed_early, [path], [other])
    verify("the other transfers kept going", kept_going, [others], [others | {path}])
    app.stop()
    app.end_panel(45)


SCENARIOS = [
    ("end-panel", scenario_end_panel, 240),
    ("stop-restart-http", scenario_stop_restart_http, 300),
    ("stop-restart-ftp", scenario_stop_restart_ftp, 300),
    ("slow-end", scenario_slow_end, 540),
    ("slow-end-control", slow_end_control, 540),
    ("close", scenario_close, 180),
    ("skip", scenario_skip, 240),
    # TEMPORARY control: 3 pages fit the 4 sockets, so the engine never parks in its socket wait.
    ("skip-few", lambda env, app: scenario_skip(env, app, "lc-skip-few", "/few-s8/"), 240),
]


def run(env, name, fn, limit):
    print(f"\n=== {name} (limit {limit}s) ===")
    t0 = time.monotonic()
    app = None
    hung = threading.Event()
    timer = None
    try:
        app = env.app(name)

        def overrun():
            hung.set()
            print(f"  [{name}] HANG: over {limit}s, killing the app")
            app.diagnose()
            app.kill()

        timer = threading.Timer(limit, overrun)
        timer.start()
        fn(env, app)
        events = crash_events("WinHTTrack.exe", time.monotonic() - t0)
        if events:
            raise Fail(f"crash or hang events: {events}")
        if name != "close" and not app.alive():
            raise Fail(f"the app exited with {app.proc.returncode:#x}")
        if hung.is_set():
            raise Fail(f"over the {limit}s limit")
        verdict = "PASS"
    except Exception as e:
        verdict = "HANG" if hung.is_set() else "FAIL"
        print(f"  [{name}] {verdict}: {e}")
        if not isinstance(e, (Fail, Timeout)):
            traceback.print_exc()
        if app and not hung.is_set() and app.alive():
            app.diagnose()
        LOG.dump()
    finally:
        if timer:
            timer.cancel()
        if app:
            app.kill()
    print(f"=== {name}: {verdict} in {time.monotonic() - t0:.0f}s ===")
    return verdict


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--exe", required=True)
    ap.add_argument("--out", default="shots")
    ap.add_argument("--resource-h", default=os.path.join("WinHTTrack", "resource.h"))
    ap.add_argument("--base-path", default=r"C:\lc-mirror")
    ap.add_argument("--ftp-root", default=r"C:\lc-ftp")
    ap.add_argument("--only", default="", help="comma-separated scenario names")
    args = ap.parse_args()
    os.environ["WHTT_SKIP_TRACE"] = os.path.join(os.path.abspath(args.out), "skip-trace.txt")

    ids = resource_ids(args.resource_h)
    os.makedirs(args.out, exist_ok=True)
    shutil.rmtree(args.base_path, ignore_errors=True)
    env = Env(args, ids)
    blind = not crash_probe()
    if blind:
        print("  WARNING: the event log missed a real crash, so only exit codes count")

    wanted = [s for s in args.only.split(",") if s]
    results = {}
    for name, fn, limit in SCENARIOS:
        if not wanted or name in wanted:
            results[name] = run(env, name, fn, limit)
    print("\n=== summary ===")
    for name, verdict in results.items():
        print(f"  {name}: {verdict}")
    print(f"  crash probe: {'blind' if blind else 'sees crashes'}")
    with open(os.path.join(args.out, "lifecycle-summary.txt"), "w") as f:
        for name, verdict in results.items():
            f.write(f"{name}: {verdict}\n")
    return 0 if all(v == "PASS" for v in results.values()) else 1


if __name__ == "__main__":
    sys.exit(main())
