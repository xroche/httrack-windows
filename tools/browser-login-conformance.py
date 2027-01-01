"""Drive a test build of WhttBrowserLogin.dll through the browser-login API.

The DLL must be built with HTS_BROWSER_LOGIN_TEST. The server is the engine's
tests/browserlogin/blserver.py. Windows only.

Usage: python browser-login-conformance.py DLL SERVER_DIR SHOT_DIR
"""

import ctypes
import json
import os
import re
import shutil
import socket
import ssl
import subprocess
import sys
import tempfile
import threading
import time
import urllib.request
from ctypes import wintypes
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

ABI = 1
NONE, DONE_BUTTON, DONE_WINDOW, DONE_HOST, DISCARDED, OK = 0, 1, 2, 3, 4, 5
BAD_REQUEST, NO_RUNTIME, NO_APARTMENT, NO_WINDOW, NO_BROWSER = 10, 11, 12, 13, 14
BROWSER_GONE, BUSY, NO_SESSION, TOO_SMALL, UNSUPPORTED, DEFERRED = (
    15,
    16,
    17,
    18,
    19,
    20,
)
KEEP, FRESH, MEMORY = 0, 1, 2
HARVEST, DISCARD = 0, 1
EV_OPEN, EV_NAV_START, EV_NAV_DONE, EV_COOKIE, EV_CLEAR, EV_CLOSE = range(6)
EV_PROFILE_CREATED, EV_PROFILE_DESTROYED, EV_RENDERER_CRASH = 6, 7, 8
SAMESITE_NONE, SAMESITE_LAX, SAMESITE_STRICT = 0, 1, 2
TEXTS = 8
TEXT_TITLE, TEXT_CLEAR = 0, 3

ID = ctypes.c_uint64
P = ctypes.c_void_p
S = ctypes.c_char_p
I32 = ctypes.c_int32
U32 = ctypes.c_uint32


class Cookie(ctypes.Structure):
    _fields_ = [
        ("size", U32),
        ("secure", I32),
        ("expires", ctypes.c_int64),
        ("name", S),
        ("value", S),
        ("domain", S),
        ("path", S),
        ("http_only", I32),
        ("host_only", I32),
        ("same_site", I32),
        ("reserved", I32),
    ]


COOKIE_FN = ctypes.CFUNCTYPE(I32, P, ctypes.POINTER(Cookie))
PAGE_FN = ctypes.CFUNCTYPE(I32, P, S)
INFO_FN = ctypes.CFUNCTYPE(None, P, S, S)
EVENT_FN = ctypes.CFUNCTYPE(None, P, ID)
CLEAR_FN = ctypes.CFUNCTYPE(
    None, P, ID, ctypes.POINTER(ctypes.POINTER(Cookie)), ctypes.c_size_t
)
FINISHED_FN = ctypes.CFUNCTYPE(None, P, ID, I32)
TRACE_FN = ctypes.CFUNCTYPE(None, P, ID, I32, S, I32, S)


class Request(ctypes.Structure):
    _fields_ = [
        ("size", U32),
        ("profile_mode", I32),
        ("parent", P),
        ("url", S),
        ("profile", S),
        ("width", I32),
        ("height", I32),
        ("texts", ctypes.POINTER(S)),
        ("text_count", ctypes.c_size_t),
        ("ctx", P),
        ("on_open", EVENT_FN),
        ("on_help", EVENT_FN),
        ("on_clear", CLEAR_FN),
        ("on_page", PAGE_FN),
        ("on_info", INFO_FN),
        ("on_cookie", COOKIE_FN),
        ("on_finished", FINISHED_FN),
    ]


class Api(ctypes.Structure):
    _fields_ = [
        ("size", U32),
        ("abi", U32),
        ("available", ctypes.CFUNCTYPE(I32, S, ctypes.c_size_t)),
        ("open", ctypes.CFUNCTYPE(ID, ctypes.POINTER(Request), ctypes.POINTER(I32))),
        ("run", ctypes.CFUNCTYPE(I32, ctypes.POINTER(Request))),
        ("close", ctypes.CFUNCTYPE(None, ID, I32)),
        ("cookies", ctypes.CFUNCTYPE(I32, S, I32, COOKIE_FN, P)),
        ("forget", ctypes.CFUNCTYPE(I32, S, I32, U32)),
    ]


class TestConfig(ctypes.Structure):
    _fields_ = [
        ("size", U32),
        ("force_absent", I32),
        ("on_trace", TRACE_FN),
        ("trace_ctx", P),
        ("width", I32),
        ("height", I32),
        ("accept_language", S),
        ("user_agent", S),
        ("automation_script", S),
        ("done_url_prefix", S),
    ]


class TestApi(ctypes.Structure):
    _fields_ = [
        ("size", U32),
        ("abi", U32),
        ("configure", ctypes.CFUNCTYPE(I32, ctypes.POINTER(TestConfig))),
        ("crash_renderer", ctypes.CFUNCTYPE(I32, ID)),
        ("storage", ctypes.CFUNCTYPE(I32, S, I32, S, ctypes.c_size_t)),
        ("screenshot", ctypes.CFUNCTYPE(I32, ID, S)),
    ]


user32 = ctypes.windll.user32
kernel32 = ctypes.windll.kernel32
user32.FindWindowW.restype = wintypes.HWND
user32.FindWindowW.argtypes = [wintypes.LPCWSTR, wintypes.LPCWSTR]
user32.FindWindowExW.restype = wintypes.HWND
user32.FindWindowExW.argtypes = [
    wintypes.HWND,
    wintypes.HWND,
    wintypes.LPCWSTR,
    wintypes.LPCWSTR,
]
user32.PostMessageW.argtypes = [
    wintypes.HWND,
    wintypes.UINT,
    wintypes.WPARAM,
    wintypes.LPARAM,
]
user32.IsWindowVisible.argtypes = [wintypes.HWND]
TIMERPROC = ctypes.WINFUNCTYPE(
    None, wintypes.HWND, wintypes.UINT, ctypes.c_size_t, wintypes.DWORD
)
user32.SetTimer.argtypes = [wintypes.HWND, ctypes.c_size_t, wintypes.UINT, TIMERPROC]
user32.SetTimer.restype = ctypes.c_size_t
user32.KillTimer.argtypes = [wintypes.HWND, ctypes.c_size_t]
WM_ENABLE, WM_CLOSE, BM_CLICK = 0x000A, 0x0010, 0x00F5
GW_OWNER = 4
POPUP_CLASS = "WhttBrowserLoginPopup"
user32.GetWindow.argtypes = [wintypes.HWND, wintypes.UINT]
user32.GetWindow.restype = wintypes.HWND
user32.GetClientRect.argtypes = [wintypes.HWND, ctypes.POINTER(wintypes.RECT)]
user32.GetDpiForWindow.argtypes = [wintypes.HWND]
user32.GetDpiForWindow.restype = wintypes.UINT
WS_POPUP, WS_VISIBLE, WS_OVERLAPPEDWINDOW = 0x80000000, 0x10000000, 0x00CF0000
WS_EX_DLGMODALFRAME, WS_EX_TOOLWINDOW = 0x00000001, 0x00000080
LRESULT = ctypes.c_ssize_t
WNDPROC = ctypes.WINFUNCTYPE(
    LRESULT, wintypes.HWND, wintypes.UINT, wintypes.WPARAM, wintypes.LPARAM
)


class WndClass(ctypes.Structure):
    _fields_ = [
        ("style", wintypes.UINT),
        ("lpfnWndProc", WNDPROC),
        ("cbClsExtra", ctypes.c_int),
        ("cbWndExtra", ctypes.c_int),
        ("hInstance", wintypes.HINSTANCE),
        ("hIcon", wintypes.HICON),
        ("hCursor", wintypes.HANDLE),
        ("hbrBackground", wintypes.HBRUSH),
        ("lpszMenuName", wintypes.LPCWSTR),
        ("lpszClassName", wintypes.LPCWSTR),
    ]


user32.RegisterClassW.argtypes = [ctypes.POINTER(WndClass)]
user32.RegisterClassW.restype = wintypes.ATOM
user32.CreateWindowExW.argtypes = [
    wintypes.DWORD,
    wintypes.LPCWSTR,
    wintypes.LPCWSTR,
    wintypes.DWORD,
    ctypes.c_int,
    ctypes.c_int,
    ctypes.c_int,
    ctypes.c_int,
    wintypes.HWND,
    wintypes.HMENU,
    wintypes.HINSTANCE,
    wintypes.LPVOID,
]
user32.CreateWindowExW.restype = wintypes.HWND
user32.DefWindowProcW.argtypes = [
    wintypes.HWND,
    wintypes.UINT,
    wintypes.WPARAM,
    wintypes.LPARAM,
]
user32.DefWindowProcW.restype = LRESULT
user32.IsWindowEnabled.argtypes = [wintypes.HWND]
user32.EnableWindow.argtypes = [wintypes.HWND, wintypes.BOOL]
user32.DestroyWindow.argtypes = [wintypes.HWND]
kernel32.GetModuleHandleW.argtypes = [wintypes.LPCWSTR]
kernel32.GetModuleHandleW.restype = wintypes.HMODULE
kernel32.FreeLibrary.argtypes = [wintypes.HMODULE]
kernel32.CreateFileW.argtypes = [
    wintypes.LPCWSTR,
    wintypes.DWORD,
    wintypes.DWORD,
    wintypes.LPVOID,
    wintypes.DWORD,
    wintypes.DWORD,
    wintypes.HANDLE,
]
kernel32.CreateFileW.restype = wintypes.HANDLE
kernel32.CloseHandle.argtypes = [wintypes.HANDLE]

failures = []
checks = 0


def check(cond, what):
    global checks
    checks += 1
    print(("ok   " if cond else "FAIL ") + what, flush=True)
    if not cond:
        failures.append(what)
    return cond


def pump_until(pred, timeout):
    """Run a host message loop until PRED holds. False on timeout."""
    msg = wintypes.MSG()
    end = time.time() + timeout
    while not pred():
        if time.time() > end:
            return False
        while user32.PeekMessageW(ctypes.byref(msg), None, 0, 0, 1):
            user32.TranslateMessage(ctypes.byref(msg))
            user32.DispatchMessageW(ctypes.byref(msg))
        user32.MsgWaitForMultipleObjects(0, None, False, 50, 0x04FF)
    return True


def b(s):
    return None if s is None else s.encode()


class Session:
    """One request and everything its callbacks reported."""

    def __init__(self, url, profile, mode=KEEP, title=None):
        self.events = []
        self.cookies = []
        self.pages = []
        self.info = {}
        self.cleared = None
        self.result = None
        self.id = 0
        self.title = title or "bl-conformance-%d" % id(self)
        self.texts = (S * TEXTS)()
        self.texts[TEXT_TITLE] = self.title.encode()
        self.texts[TEXT_CLEAR] = b"Clear login"
        self.thread = threading.get_ident()
        self.callback_threads = set()
        self.inside = None  # set to a function to run inside on_open
        self.clear_hook = None  # set to a function to run inside on_clear
        self.stop_after = None  # on_cookie returns 0 once it holds this many
        self.keep = [
            EVENT_FN(self.on_open),
            CLEAR_FN(self.on_clear),
            PAGE_FN(self.on_page),
            INFO_FN(self.on_info),
            COOKIE_FN(self.on_cookie),
            FINISHED_FN(self.on_finished),
        ]
        self.req = Request()
        self.req.size = ctypes.sizeof(Request)
        self.req.profile_mode = mode
        self.req.url = b(url)
        self.req.profile = b(profile)
        self.req.texts = ctypes.cast(self.texts, ctypes.POINTER(S))
        self.req.text_count = TEXTS
        (
            self.req.on_open,
            self.req.on_clear,
            self.req.on_page,
            self.req.on_info,
            self.req.on_cookie,
            self.req.on_finished,
        ) = self.keep

    def note(self, name):
        self.events.append(name)
        self.callback_threads.add(threading.get_ident())

    def on_open(self, _ctx, sid):
        self.note("open")
        self.id = sid
        if self.inside:
            self.inside(self)

    def on_clear(self, _ctx, _sid, cookies, count):
        self.note("clear")
        self.cleared = [
            (cookies[i].contents.name, cookies[i].contents.value) for i in range(count)
        ]
        if self.clear_hook:
            self.clear_hook()

    def on_page(self, _ctx, site):
        self.note("page")
        self.pages.append(site.decode())
        return 1

    def on_info(self, _ctx, key, value):
        self.note("info:" + key.decode())
        self.info[key.decode()] = value.decode()

    def on_cookie(self, _ctx, c):
        self.note("cookie")
        c = c.contents
        self.cookies.append(
            dict(
                name=c.name.decode(),
                value=c.value.decode(),
                domain=c.domain.decode(),
                path=c.path.decode(),
                secure=c.secure,
                http_only=c.http_only,
                host_only=c.host_only,
                same_site=c.same_site,
                expires=c.expires,
                size=c.size,
            )
        )
        return 0 if self.stop_after and len(self.cookies) >= self.stop_after else 1

    def on_finished(self, _ctx, _sid, result):
        self.note("finished")
        self.result = result

    def named(self, name):
        return [c for c in self.cookies if c["name"] == name]


class Tracer:
    def __init__(self):
        self.events = []
        self.hook = None  # set to a function of the event to run inside on_trace
        self.fn = TRACE_FN(self.on_trace)

    def on_trace(self, _ctx, sid, event, url, status, detail):
        ev = (
            sid,
            event,
            url.decode() if url else None,
            status,
            detail.decode() if detail else None,
        )
        self.events.append(ev)
        if self.hook:
            self.hook(ev)

    def of(self, sid, event):
        return [e for e in self.events if e[0] == sid and e[1] == event]


class Driver:
    def __init__(self, dll_path, server_dir, shots):
        self.shots = shots
        os.makedirs(shots, exist_ok=True)
        self.server_dir = server_dir
        self.tmp = tempfile.mkdtemp(prefix="blconf-")
        ready = os.path.join(self.tmp, "ready.json")
        self.server = subprocess.Popen(
            [
                sys.executable,
                os.path.join(server_dir, "blserver.py"),
                "--ready-file",
                ready,
            ]
        )
        end = time.time() + 30
        while not os.path.exists(ready) and time.time() < end:
            time.sleep(0.2)
        with open(ready, encoding="utf-8") as f:
            self.srv = json.load(f)
        with open(os.path.join(server_dir, "automation.js"), encoding="utf-8") as f:
            self.login_js = f.read()
        # Test mode pins the server's certificate rather than trusting it.
        args = "--ignore-certificate-errors-spki-list=" + self.srv["spki_sha256"]
        os.environ["WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS"] = args
        kernel32.SetEnvironmentVariableW("WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS", args)
        if ctypes.windll.ole32.OleInitialize(None) not in (0, 1):
            raise SystemExit("OleInitialize failed")
        self.dll_path = os.path.abspath(dll_path)
        self.dll = ctypes.CDLL(self.dll_path)
        get = self.dll.hts_browser_login_get
        get.restype = ctypes.POINTER(Api)
        get.argtypes = [U32]
        gett = self.dll.hts_browser_login_get_test
        gett.restype = ctypes.POINTER(TestApi)
        gett.argtypes = [U32]
        check(not get(ABI + 1), "the getter refuses another ABI")
        self.api = get(ABI).contents
        self.test = gett(ABI).contents
        self.tracer = Tracer()
        self.memory_names = set()  # MEMORY profiles opened and not forgotten

    def state(self):
        with urllib.request.urlopen(self.srv["http"] + "/state", timeout=10) as r:
            return json.load(r)

    def reset(self):
        urllib.request.urlopen(self.srv["http"] + "/reset", timeout=10).read()

    def configure(self, **kw):
        cfg = TestConfig()
        cfg.size = ctypes.sizeof(TestConfig)
        cfg.on_trace = self.tracer.fn
        cfg.width = kw.get("width", 0)
        cfg.height = kw.get("height", 0)
        cfg.force_absent = kw.get("force_absent", 0)
        self._cfg_strings = [b(kw.get(k)) for k in ("lang", "ua", "script", "done")]
        (
            cfg.accept_language,
            cfg.user_agent,
            cfg.automation_script,
            cfg.done_url_prefix,
        ) = self._cfg_strings
        return self.test.configure(ctypes.byref(cfg))

    def open(self, sess):
        result = I32(-1)
        sid = self.api.open(ctypes.byref(sess.req), ctypes.byref(result))
        sess.id = sid
        return sid, result.value

    def wait_end(self, sess, timeout=60):
        return pump_until(lambda: sess.result is not None, timeout)

    def wait_nav(self, sess, prefix, timeout=60, after=0):
        """Pump until a main-frame load under PREFIX, past the first AFTER events."""

        def seen():
            return any(
                e[2] and e[2].startswith(prefix)
                for e in self.tracer.events[after:]
                if e[0] == sess.id and e[1] == EV_NAV_DONE
            )

        return pump_until(seen, timeout)

    def shot(self, sess, name):
        path = os.path.join(self.shots, name + ".png")
        r = self.test.screenshot(sess.id, path.encode())
        check(r == OK and os.path.getsize(path) > 0, "screenshot %s" % name)

    def read_cookies(self, profile, mode):
        got = []

        def take(_ctx, c):
            got.append((c.contents.name.decode(), c.contents.value.decode()))
            return 1

        fn = COOKIE_FN(take)
        r = self.api.cookies(b(profile), mode, fn, None)
        return r, got

    def own_root(self):
        return os.path.join(os.environ["LOCALAPPDATA"], "HTTrack", "browser-login")

    def memory_folder(self):
        return os.path.join(self.own_root(), "memory-%d" % os.getpid())

    def own_memory_folders(self):
        """This process's MEMORY browser folders."""
        mine = re.compile(r"memory-%d(-[1-9][0-9]*)?$" % os.getpid())
        root = self.own_root()
        names = os.listdir(root) if os.path.isdir(root) else []
        return [os.path.join(root, n) for n in names if mine.match(n)]

    def idle_memory_folders(self):
        """This process's MEMORY browser folders that no forget() left pending."""
        pending = os.path.join(self.own_root(), "pending-delete.txt")
        listed = set()
        if os.path.exists(pending):
            with open(pending, encoding="utf-8") as f:
                listed = {line.strip().lower() for line in f}
        return [d for d in self.own_memory_folders() if d.lower() not in listed]

    def kill_browsers(self):
        subprocess.run(
            ["taskkill", "/F", "/T", "/IM", "msedgewebview2.exe"],
            capture_output=True,
        )

    def click(self, sess, text):
        hwnd = user32.FindWindowW(None, sess.title)
        button = user32.FindWindowExW(hwnd, None, "Button", text)
        check(bool(hwnd) and bool(button), "found the %s button" % text)
        user32.PostMessageW(button, BM_CLICK, 0, 0)

    def check_forget(self, r, profile, mode, folder, what, shared=False):
        """OK deletes the folder, unless SHARED with a live MEMORY profile.

        DEFERRED lists it, and open() on it is BUSY."""
        check(r in (OK, DEFERRED), "%s: %d" % (what, r))
        if r == DEFERRED:
            sess = Session("about:blank", profile, mode=mode)
            sid, ro = self.open(sess)
            check(sid == 0 and ro == BUSY, "%s: DEFERRED, open() is BUSY" % what)
            if sid:
                self.api.close(sid, DISCARD)
                self.wait_end(sess)
            pending = os.path.join(self.own_root(), "pending-delete.txt")
            listed = []
            if os.path.exists(pending):
                with open(pending, encoding="utf-8") as f:
                    listed = [line.strip().lower() for line in f]
            check(
                os.path.abspath(folder).lower() in listed,
                "%s: DEFERRED, pending-delete lists it" % what,
            )
        elif r == OK and not shared:
            check(not os.path.exists(folder), "%s: OK deleted the folder" % what)

    def forget_memory(self, name, what):
        """forget() a MEMORY profile. The browser folder stays while another lives."""
        n = len(self.tracer.events)
        r = self.api.forget(name.encode(), MEMORY, 10000)
        self.memory_names.discard(name)
        folder = self.memory_folder()
        self.check_forget(r, name, MEMORY, folder, what, bool(self.memory_names))
        return n

    def destroyed_after(self, n, detail):
        return any(
            e[1] == EV_PROFILE_DESTROYED and e[4] == detail
            for e in self.tracer.events[n:]
        )

    # ------------------------------------------------------------

    def basics(self):
        check(self.api.abi == ABI, "api.abi is %d" % ABI)
        check(self.api.size >= 8 + 6 * ctypes.sizeof(P), "api.size covers ABI 1")
        check(self.test.size >= ctypes.sizeof(TestApi), "test api size")
        ver = ctypes.create_string_buffer(64)
        check(
            self.api.available(ver, 64) == 1 and ver.value, "available: %r" % ver.value
        )
        small = ctypes.create_string_buffer(4)
        check(
            self.api.available(small, 4) == 1 and small.value == ver.value[:3],
            "available cuts the version to fit: %r" % small.value,
        )

        bad = Session("about:blank", None)
        bad.req.size = 8
        sid, r = self.open(bad)
        check(sid == 0 and r == BAD_REQUEST, "open: a short size is BAD_REQUEST")
        bad = Session("about:blank", None)
        bad.req.on_finished = FINISHED_FN()
        sid, r = self.open(bad)
        check(sid == 0 and r == BAD_REQUEST, "open: no on_finished is BAD_REQUEST")
        bad = Session("about:blank", None, mode=7)
        check(self.api.run(ctypes.byref(bad.req)) == BAD_REQUEST, "run: bad mode")
        check(
            self.test.crash_renderer(424242) == NO_SESSION, "crash_renderer: unknown id"
        )
        check(
            self.test.screenshot(424242, b"x.png") == NO_SESSION,
            "screenshot: unknown id",
        )
        self.api.close(424242, HARVEST)  # an unknown id is a no-op
        buf = ctypes.create_string_buffer(2)
        check(
            self.test.storage(os.path.join(self.tmp, "p").encode(), KEEP, buf, 2)
            == TOO_SMALL,
            "storage: TOO_SMALL",
        )
        buf = ctypes.create_string_buffer(8)
        check(
            self.test.storage(b"m", MEMORY, buf, 8) == OK and buf.value == b"",
            "storage: MEMORY keeps no folder",
        )

        check(self.configure(force_absent=1) == OK, "configure force_absent")
        check(self.api.available(None, 0) == 0, "force_absent: available() is 0")
        sess = Session("about:blank", None)
        sid, r = self.open(sess)
        check(sid == 0 and r == NO_RUNTIME, "force_absent: open() is NO_RUNTIME")
        check(self.test.configure(None) == OK, "configure(NULL) restores defaults")
        check(self.api.available(None, 0) == 1, "available() is back")

    def login_run(self, profile):
        """run() logs in through the automation script and ends on done_url_prefix."""
        self.reset()
        base = self.srv["https_localhost"]
        self.configure(
            script=self.login_js,
            done=base + "/protected",
            ua="BLConformance/1.0",
            width=800,
            height=600,
        )
        sess = Session(base + "/protected", profile)
        r = self.api.run(ctypes.byref(sess.req))
        check(r == DONE_BUTTON, "run: login ends as DONE_BUTTON (got %d)" % r)
        check(sess.result == r, "run: returns on_finished's result")
        check(sess.events[0] == "open", "run: on_open is the first callback")
        check(sess.events[-1] == "finished", "run: on_finished is the last")
        check(sess.events.count("finished") == 1, "run: exactly one on_finished")
        order = [e for e in sess.events if e != "open"]
        kinds = [e.split(":")[0] for e in order]
        check(
            kinds == sorted(kinds, key=["page", "info", "cookie", "finished"].index),
            "end sequence order on_page, on_info, on_cookie, on_finished",
        )
        check(
            sess.callback_threads == {sess.thread}, "callbacks run on the open() thread"
        )
        check(sess.info.get("user-agent") == "BLConformance/1.0", "user_agent override")
        dpi = user32.GetDpiForSystem()
        unit = "" if dpi == 96 else " in logical pixels at %d DPI" % dpi
        check(
            sess.info.get("window-size") == "800x600",
            "window-size is the configured 800x600 web view%s: %r"
            % (unit, sess.info.get("window-size")),
        )
        check(
            sess.info.get("final-url", "").startswith(base + "/protected"),
            "final-url: %r" % sess.info.get("final-url"),
        )
        check(base in sess.pages, "on_page reports %s: %r" % (base, sess.pages))
        st = self.state()
        check(st["logins"] == 1, "the server saw one login")
        issued = st["issued"][-1]["cookies"] if st["issued"] else {}
        expires = st["issued"][-1]["persist_expires"] if st["issued"] else 0
        want = {
            # name: (secure, http_only, same_site or None, session)
            "sid": (0, 1, SAMESITE_LAX, True),
            "persist": (0, 0, None, False),
            "strict": (0, 0, SAMESITE_STRICT, True),
            "jsvisible": (0, 0, None, True),
            "nonesecure": (1, 0, SAMESITE_NONE, True),
            "secureonly": (1, 0, None, True),
            "domcookie": (0, 0, None, True),
        }
        for name, (secure, http_only, same, session) in want.items():
            got = sess.named(name)
            if not check(len(got) == 1, "cookie %s harvested" % name):
                continue
            c = got[0]
            check(c["value"] == issued.get(name), "cookie %s value" % name)
            check(c["secure"] == secure, "cookie %s secure=%d" % (name, secure))
            check(c["http_only"] == http_only, "cookie %s http_only" % name)
            if same is not None:
                check(
                    c["same_site"] == same,
                    "cookie %s same_site %d (got %d)" % (name, same, c["same_site"]),
                )
            if session:
                check(c["expires"] == -1, "cookie %s is a session cookie" % name)
            else:
                check(
                    abs(c["expires"] - expires) <= 5,
                    "cookie %s expires %d (got %d)" % (name, expires, c["expires"]),
                )
            check(c["size"] >= ctypes.sizeof(Cookie), "cookie %s size" % name)
        sid = sess.named("sid")
        check(
            sid and sid[0]["host_only"] == 1 and sid[0]["domain"] == "localhost",
            "sid is host-only on localhost",
        )
        tr = self.tracer
        check(tr.of(sess.id, EV_OPEN), "trace: OPEN")
        check(tr.of(sess.id, EV_NAV_START), "trace: NAV_START")
        check(
            any(e[3] == 200 for e in tr.of(sess.id, EV_NAV_DONE)),
            "trace: NAV_DONE with status 200",
        )
        check(len(tr.of(sess.id, EV_COOKIE)) >= 7, "trace: COOKIE per cookie")
        check(
            [e[3] for e in tr.of(sess.id, EV_CLOSE)] == [DONE_BUTTON],
            "trace: CLOSE with the result",
        )
        r, got = self.read_cookies(profile, KEEP)
        names = dict(got)
        check(r == OK, "cookies(): OK with no window")
        check(
            names.get("persist") == issued.get("persist"),
            "cookies(): the KEEP profile still holds persist",
        )
        return issued

    def user_agent(self, profile):
        """The user-agent on_info reports is the header the server received."""
        got = []

        class Handler(BaseHTTPRequestHandler):
            def do_GET(self):
                got.append(self.headers.get("User-Agent"))
                body = b"ua"
                self.send_response(200)
                self.send_header("Content-Type", "text/plain")
                self.send_header("Content-Length", str(len(body)))
                self.end_headers()
                self.wfile.write(body)

            def log_message(self, *_args):
                pass

        srv = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
        threading.Thread(target=srv.serve_forever, daemon=True).start()
        url = "http://127.0.0.1:%d/ua" % srv.server_address[1]
        try:
            self.configure(ua="BLConformance/1.0", done=url)
            sess = Session(url, profile)
            r = self.api.run(ctypes.byref(sess.req))
        finally:
            srv.shutdown()
        check(r == DONE_BUTTON, "user-agent run (got %d)" % r)
        check(
            got and got[0] == sess.info.get("user-agent") == "BLConformance/1.0",
            "user-agent: the server got what on_info reports: %r / %r"
            % (got[:1], sess.info.get("user-agent")),
        )

    def host_only_domain(self, profile):
        """A Domain cookie on app.bl.localhost is a domain cookie: host_only 0."""
        self.reset()
        base = self.srv["https_bl"]
        self.configure(script=self.login_js, done=base + "/protected")
        sess = Session(base + "/protected", profile)
        r = self.api.run(ctypes.byref(sess.req))
        check(r == DONE_BUTTON, "bl.localhost login (got %d)" % r)
        dom = sess.named("domcookie")
        check(
            dom and dom[0]["host_only"] == 0 and dom[0]["domain"] == ".bl.localhost",
            "domcookie is a domain cookie on .bl.localhost: %r" % dom,
        )
        sid = sess.named("sid")
        check(sid and sid[0]["host_only"] == 1, "sid stays host-only on bl.localhost")

    def landed_url(self, profile):
        """final-url is the last address that committed, never one still loading."""
        hits = {}
        release = threading.Event()

        class Handler(BaseHTTPRequestHandler):
            def do_GET(self):
                n = hits[self.path] = hits.get(self.path, 0) + 1
                # /home answers once, so going back to it hangs. no-store keeps it out
                # of every cache, so going back must send a request.
                if self.path == "/hang" or (self.path == "/home" and n > 1):
                    release.wait(120)
                    return
                body = b"<html><body>landed</body></html>"
                self.send_response(200)
                self.send_header("Content-Type", "text/html")
                self.send_header("Cache-Control", "no-store")
                self.send_header("Content-Length", str(len(body)))
                self.end_headers()
                self.wfile.write(body)

            def log_message(self, *_args):
                pass

        srv = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
        srv.daemon_threads = True
        threading.Thread(target=srv.serve_forever, daemon=True).start()
        base = "http://127.0.0.1:%d" % srv.server_address[1]
        # Bound and never listening, so the port refuses and nothing else can take it.
        refused = socket.socket()
        refused.bind(("127.0.0.1", 0))
        failed = "http://127.0.0.1:%d/" % refused.getsockname()[1]
        opened = []

        def harvest(sess):
            self.api.close(sess.id, HARVEST)
            check(self.wait_end(sess), "landed: the session ends")
            return sess.info.get("final-url", "")

        try:
            self.configure()
            sess = Session(base + "/hang", profile)
            self.open(sess)
            opened.append(sess)
            check(pump_until(lambda: "/hang" in hits, 30), "landed: /hang requested")
            got = harvest(sess)
            check(
                got == base + "/hang",
                "landed: Done before the first page commits gives the start address"
                " (got %r)" % got,
            )

            sess = Session(failed, profile)
            self.open(sess)
            opened.append(sess)
            check(self.wait_nav(sess, failed), "landed: the refused load completes")
            got = harvest(sess)
            check(
                got == failed, "landed: a refused load keeps its address (got %r)" % got
            )

            back = (
                "if (location.pathname === '/home') location.href = '/b';"
                " else if (location.pathname === '/b') history.back();"
            )
            self.configure(script=back)
            sess = Session(base + "/home", profile)
            self.open(sess)
            opened.append(sess)
            check(
                pump_until(lambda: hits.get("/home", 0) > 1, 30),
                "landed: going back requests /home again",
            )
            got = harvest(sess)
            check(
                got == base + "/b",
                "landed: going back to a page still loading keeps /b (got %r)" % got,
            )
        finally:
            for sess in opened:
                if sess.result is None:
                    self.api.close(sess.id, DISCARD)
                    self.wait_end(sess, 30)
            self.configure()
            refused.close()
            release.set()
            srv.shutdown()
            srv.server_close()

    def open_close(self, profile):
        """open() is non-blocking, screenshot pumps, close() from another thread."""
        base = self.srv["https_localhost"]
        self.configure(script=self.login_js)
        sess = Session(base + "/protected", profile)
        sid, r = self.open(sess)
        check(sid != 0 and r == OK, "open() returns an id")
        check(sess.events == [], "no callback inside open()")
        other = Session(base + "/", profile)
        sid2, r2 = self.open(other)
        check(sid2 > sid, "ids grow and are never reused")
        self.api.close(sid2, DISCARD)
        check(self.wait_nav(sess, base + "/protected"), "the page loads")
        check(sess.events[:1] == ["open"], "on_open comes at the first pump")
        self.shot(sess, "open-protected")

        def close_from_thread():
            self.api.close(sid, HARVEST)

        t = threading.Thread(target=close_from_thread)
        t.start()
        t.join()
        check(sess.result is None, "close() from another thread only posts")
        check(self.wait_end(sess), "close(HARVEST) from another thread ends it")
        check(sess.result == DONE_HOST, "close(HARVEST) is DONE_HOST")
        check(
            self.wait_end(other) and other.result == DISCARDED,
            "the second session ends DISCARDED (got %r)" % other.result,
        )
        check(
            sess.callback_threads == {sess.thread}, "callbacks stay on the GUI thread"
        )
        check(sess.named("sid"), "close(HARVEST) harvests")
        self.api.close(sid, HARVEST)  # ended: a no-op
        check(self.test.crash_renderer(sid) == NO_SESSION, "ended id is NO_SESSION")

        disc = Session(base + "/protected", profile)
        did, _ = self.open(disc)
        check(self.wait_nav(disc, base + "/protected"), "discard: the page loads")
        self.api.close(did, DISCARD)
        check(self.wait_end(disc), "close(DISCARD) ends it")
        check(disc.result == DISCARDED, "close(DISCARD) is DISCARDED")
        check("cookie" not in disc.events, "DISCARDED delivers no cookie")

        odd = Session(base + "/protected", profile)
        oid, _ = self.open(odd)
        check(self.wait_nav(odd, base + "/protected"), "close(7): the page loads")
        self.api.close(oid, 7)
        check(self.wait_end(odd), "close(7) ends it")
        check(
            odd.result == BAD_REQUEST, "close(7) is BAD_REQUEST (got %r)" % odd.result
        )
        check("cookie" not in odd.events, "close(7) delivers no cookie")

        win = Session(base + "/protected", profile)
        self.open(win)
        self.wait_nav(win, base + "/protected")
        user32.PostMessageW(user32.FindWindowW(None, win.title), WM_CLOSE, 0, 0)
        check(self.wait_end(win), "WM_CLOSE ends it")
        check(
            win.result == DONE_WINDOW, "WM_CLOSE is DONE_WINDOW (got %r)" % win.result
        )
        check(win.named("sid"), "WM_CLOSE harvests")

    def busy(self, profile):
        """Pumping calls from callbacks, and a second pumping call, answer BUSY."""
        base = self.srv["https_localhost"]
        self.configure()
        seen = {}

        def inside(sess):
            other = Session("about:blank", profile)
            seen["run"] = self.api.run(ctypes.byref(other.req))
            seen["cookies"] = self.read_cookies(profile, KEEP)[0]
            seen["forget"] = self.api.forget(b(profile), KEEP, 0)
            seen["configure"] = self.test.configure(None)
            seen["screenshot"] = self.test.screenshot(sess.id, b"x.png")
            self.api.close(sess.id, HARVEST)

        sess = Session(base + "/protected", profile)
        sess.inside = inside
        r = self.api.run(ctypes.byref(sess.req))
        for k in ("run", "cookies", "forget", "configure", "screenshot"):
            check(seen.get(k) == BUSY, "%s from a callback is BUSY" % k)
        check(r == DONE_HOST, "close() from on_open ends the run (got %d)" % r)

        # The same from an on_open of a plain open(), where nothing else pumps.
        seen.clear()
        sess = Session(base + "/protected", profile)
        sess.inside = inside
        self.open(sess)
        check(self.wait_end(sess), "plain open(): close() from on_open ends it")
        for k in ("run", "cookies", "forget", "configure", "screenshot"):
            check(seen.get(k) == BUSY, "%s from a plain open()'s on_open is BUSY" % k)

        # open() from a callback is allowed, on_cookie of cookies() included.
        opened = {}

        def take(_ctx, _c):
            if "r" not in opened:
                opened["sess"] = Session("about:blank", profile)
                opened["id"], opened["r"] = self.open(opened["sess"])
            return 1

        fn = COOKIE_FN(take)
        r = self.api.cookies(b(profile), KEEP, fn, None)
        check(
            r == OK and opened.get("r") == OK and opened.get("id"),
            "open() from cookies()'s on_cookie is allowed: %r" % opened.get("r"),
        )
        if opened.get("id"):
            self.api.close(opened["id"], DISCARD)
            check(self.wait_end(opened["sess"]), "that session ends")

        # ... but not from an on_trace running inside open().
        got = {}

        def hook(ev):
            if ev[1] == EV_OPEN and "r" not in got:
                got["sess"] = Session("about:blank", profile)
                got["id"], got["r"] = self.open(got["sess"])

        outer = Session("about:blank", profile)
        self.tracer.hook = hook
        try:
            oid, _ = self.open(outer)
        finally:
            self.tracer.hook = None
        check(
            got.get("id") == 0 and got.get("r") == BUSY,
            "open() from an on_trace inside open() is BUSY: %r" % got.get("r"),
        )
        if got.get("id"):
            self.api.close(got["id"], DISCARD)
            self.wait_end(got["sess"])
        self.api.close(oid, DISCARD)
        check(self.wait_end(outer), "the outer session ends")

        # A timer is no callback, so this is a second pumping call during run().
        sess = Session(base + "/protected", profile)
        fired = {}

        @TIMERPROC
        def tick(_hwnd, _msg, tid, _time):
            user32.KillTimer(None, tid)
            if "busy" in fired:
                return
            fired["busy"] = self.read_cookies(profile, KEEP)[0]
            fired["run"] = self.api.run(ctypes.byref(Session("about:blank", None).req))
            self.api.close(sess.id, DISCARD)

        def arm(s):
            user32.SetTimer(None, 0, 1500, tick)

        sess.inside = arm
        r = self.api.run(ctypes.byref(sess.req))
        check(fired.get("busy") == BUSY, "cookies() during run() is BUSY")
        check(fired.get("run") == BUSY, "run() never nests")
        check(r == DISCARDED, "run() ends DISCARDED (got %d)" % r)

        result = {}
        sess = Session("about:blank", profile)

        def other_thread():
            out = I32(-1)
            result["id"] = self.api.open(ctypes.byref(sess.req), ctypes.byref(out))
            result["r"] = out.value

        t = threading.Thread(target=other_thread)
        t.start()
        t.join()
        check(
            result["id"] == 0 and result["r"] == BUSY,
            "open() from another thread is BUSY (got %r)" % result["r"],
        )

    def parent(self, profile):
        """A session disables its parent, and its end enables it again.

        A host window open on the parent keeps it disabled, and the end sequence
        counts as a callback for the parent's own window procedure."""
        self.configure()
        enabled = []

        @WNDPROC
        def proc(hwnd, msg, wparam, lparam):
            if msg == WM_ENABLE and wparam:
                enabled.append(self.read_cookies(profile, KEEP)[0])
            return user32.DefWindowProcW(hwnd, msg, wparam, lparam)

        self._parent_proc = proc
        inst = kernel32.GetModuleHandleW(None)
        wc = WndClass()
        wc.lpfnWndProc = proc
        wc.hInstance = inst
        wc.lpszClassName = "BLConformanceParent"
        user32.RegisterClassW(ctypes.byref(wc))
        parent = user32.CreateWindowExW(
            0,
            "BLConformanceParent",
            "bl-parent",
            WS_OVERLAPPEDWINDOW | WS_VISIBLE,
            0,
            0,
            400,
            300,
            None,
            None,
            inst,
            None,
        )
        if not check(bool(parent), "made a parent window"):
            return
        sess = Session("about:blank", profile)
        sess.req.parent = parent
        sid, _ = self.open(sess)
        check(sid and not user32.IsWindowEnabled(parent), "open() disables the parent")
        self.api.close(sid, DISCARD)
        check(self.wait_end(sess), "parent: the session ends")
        check(user32.IsWindowEnabled(parent), "the end enables the parent")
        check(
            enabled == [BUSY],
            "cookies() from the parent's WM_ENABLE in the end is BUSY: %r" % enabled,
        )

        sess = Session("about:blank", profile)
        sess.req.parent = parent
        sid, _ = self.open(sess)

        def owned(ex):
            return user32.CreateWindowExW(
                ex,
                "STATIC",
                "",
                WS_POPUP | WS_VISIBLE,
                0,
                0,
                80,
                40,
                parent,
                None,
                inst,
                None,
            )

        # Control: a tool palette is no dialog, so the end enables the parent anyway.
        palette = owned(WS_EX_TOOLWINDOW)
        self.api.close(sid, DISCARD)
        check(self.wait_end(sess), "parent: the second session ends")
        check(
            user32.IsWindowEnabled(parent),
            "an owned tool window does not keep the parent disabled",
        )
        user32.DestroyWindow(palette)

        sess = Session("about:blank", profile)
        sess.req.parent = parent
        sid, _ = self.open(sess)
        popup = owned(WS_EX_DLGMODALFRAME)
        self.api.close(sid, DISCARD)
        check(self.wait_end(sess), "parent: the third session ends")
        check(
            not user32.IsWindowEnabled(parent),
            "a captionless host dialog keeps the parent disabled",
        )
        user32.DestroyWindow(popup)
        user32.EnableWindow(parent, True)
        user32.DestroyWindow(parent)

    def clear(self, profile):
        """Clear: on_clear with the cookies, a wipe, then the page reloads signed out.

        The automation script logs in again after the reload, so a second login on the
        server is what proves the wipe signed the browser out."""
        base = self.srv["https_localhost"]
        self.reset()
        self.configure(script=self.login_js)
        sess = Session(base + "/protected", profile)
        sid, _ = self.open(sess)
        check(self.wait_nav(sess, base + "/protected"), "signed in")
        issued = self.state()["issued"][-1]["cookies"]
        self.click(sess, "Clear login")
        check(pump_until(lambda: self.tracer.of(sid, EV_CLEAR), 30), "trace: CLEAR")
        check(sess.cleared is not None, "on_clear ran")
        names = dict((n.decode(), v.decode()) for n, v in sess.cleared or [])
        check(names.get("persist") == issued.get("persist"), "on_clear got the cookies")
        cleared = len(self.tracer.events)
        check(
            self.wait_nav(sess, base + "/login", 30, after=cleared - 1),
            "the page reloads signed out",
        )
        check(
            self.wait_nav(sess, base + "/protected", 30, after=cleared - 1),
            "and signs in again",
        )
        self.shot(sess, "after-clear")
        check(self.state()["logins"] == 2, "a second login after Clear")
        self.api.close(sid, HARVEST)
        check(self.wait_end(sess), "Clear session ends")
        now = sess.named("persist")
        check(
            now and now[0]["value"] != issued.get("persist"),
            "the old login cookie is gone after Clear",
        )

    def crash(self, profile):
        base = self.srv["https_localhost"]
        self.configure(script=self.login_js)
        sess = Session(base + "/protected", profile)
        sid, _ = self.open(sess)
        check(self.wait_nav(sess, base + "/protected"), "crash: page loads")
        check(self.test.crash_renderer(sid) == OK, "crash_renderer: OK")
        check(
            pump_until(lambda: "renderer-crash" in sess.info, 30),
            "on_info renderer-crash, live",
        )
        check(self.tracer.of(sid, EV_RENDERER_CRASH), "trace: RENDERER_CRASH")
        check(sess.result is None, "the window stays open after a crash")
        hwnd = user32.FindWindowW(None, sess.title)
        check(bool(hwnd) and user32.IsWindowVisible(hwnd), "crash: window visible")
        self.api.close(sid, HARVEST)
        check(self.wait_end(sess), "crash: closes")
        check(sess.result == DONE_HOST, "crash: Done still harvests")
        check(sess.named("persist"), "crash: cookies still come")

    def scan(self, root, needles):
        """Return the needles found in any file under ROOT."""
        found = set()
        for top, _dirs, files in os.walk(root):
            for name in files:
                try:
                    with open(os.path.join(top, name), "rb") as f:
                        data = f.read()
                except OSError:
                    continue
                for n in needles:
                    if n.encode() in data or n.encode("utf-16-le") in data:
                        found.add(n)
        return found

    def storage_session(self, profile, mode):
        """Log in, have the page store a marker, and return the marker."""
        self.reset()
        base = self.srv["https_localhost"]
        js = (
            "if (location.pathname === '/protected')\n"
            "  location.href = '/storage?set=1';\n" + self.login_js
        )
        self.configure(script=js)
        sess = Session(base + "/protected", profile, mode=mode)
        sid, _ = self.open(sess)
        poll = {"next": 0}

        def reported():
            if time.time() < poll["next"]:
                return False
            poll["next"] = time.time() + 0.5
            return bool(self.state()["storage_seen"])

        pump_until(reported, 60)
        self.api.close(sid, HARVEST)
        check(self.wait_end(sess), "storage session ends, mode %d" % mode)
        check(sess.result == DONE_HOST, "storage harvest, mode %d" % mode)
        st = self.state()
        check(
            (st["storage_seen"] or {}).get("status") == "PRESENT",
            "mode %d: the page stored the marker: %r" % (mode, st["storage_seen"]),
        )
        return sess, st["storage_marker"]

    def memory(self):
        keep_dir = os.path.join(self.tmp, "keep-control")
        _sess, marker = self.storage_session(keep_dir, KEEP)
        check(marker, "the server issued a storage marker")
        found = set()
        start = time.time()
        while marker and not found and time.time() < start + 30:
            pump_until(lambda: False, 1)
            found = self.scan(keep_dir, [str(marker)])
        took = time.time() - start
        check(found, "positive control: KEEP writes the storage marker to disk")

        name = "conformance-memory"
        self.memory_names.add(name)
        sess, marker = self.storage_session(name, MEMORY)
        check(sess.named("persist"), "MEMORY: login cookies harvested")
        r, got = self.read_cookies(name, MEMORY)
        check(
            r == OK
            and sess.named("persist")
            and dict(got).get("persist") == sess.named("persist")[0]["value"],
            "MEMORY: cookies() reads the profile with no window",
        )
        leaked = set()
        start = time.time()
        while marker and not leaked and time.time() < start + max(2 * took, 5):
            pump_until(lambda: False, 1)
            leaked = self.scan(self.own_root(), [str(marker)])
        check(marker and not leaked, "MEMORY: the storage marker never reaches disk")
        check(self.own_memory_folders(), "MEMORY: its browser folder is on disk")
        n = len(self.tracer.events)
        r = self.api.forget(name.encode(), MEMORY, 10000)
        self.memory_names.discard(name)
        # The DLL keeps the environment until its browser exits, and that must not
        # hold the browser: no kill here, and OK rather than DEFERRED.
        check(r == OK, "forget(MEMORY): OK with no browser killed (got %d)" % r)
        check(
            pump_until(lambda: not self.own_memory_folders(), 30),
            "forget(MEMORY): no browser folder of this process is left: %r"
            % self.own_memory_folders(),
        )
        check(self.destroyed_after(n, name), "trace: PROFILE_DESTROYED %s" % name)
        r, got = self.read_cookies(name, MEMORY)
        check(r == OK and not got, "MEMORY: nothing left after forget()")

    def memory_keeper_gone(self):
        """A MEMORY profile whose browser died with no window open starts a new one."""
        name = "conformance-keeper"
        self.memory_names.add(name)
        base = self.srv["https_localhost"]
        self.reset()
        self.configure(script=self.login_js, done=base + "/protected")
        sess = Session(base + "/protected", name, mode=MEMORY)
        r = self.api.run(ctypes.byref(sess.req))
        check(r == DONE_BUTTON, "keeper: login (got %d)" % r)
        check(self.idle_memory_folders(), "keeper: its browser folder is on disk")
        self.kill_browsers()
        check(
            pump_until(lambda: not self.idle_memory_folders(), 30),
            "keeper gone: its browser folder is deleted once the browser exits: %r"
            % self.idle_memory_folders(),
        )
        r, _got = self.read_cookies(name, MEMORY)
        check(r == OK, "keeper gone: cookies() is OK (got %d)" % r)
        self.configure()
        again = Session(base + "/", name, mode=MEMORY)
        sid, r = self.open(again)
        check(
            self.wait_nav(again, base, 30), "keeper gone: open() starts a new browser"
        )
        self.api.close(sid, DISCARD)
        check(self.wait_end(again), "keeper gone: the session ends")
        check(
            again.result == DISCARDED, "keeper gone: DISCARDED (got %r)" % again.result
        )
        self.forget_memory(name, "forget(keeper)")

    def fresh(self, profile):
        """FRESH empties the profile before the window opens."""
        r, got = self.read_cookies(profile, KEEP)
        check(
            r == OK and "persist" in dict(got), "FRESH: the KEEP profile is signed in"
        )
        base = self.srv["https_localhost"]
        self.configure()
        sess = Session(base + "/protected", profile, mode=FRESH)
        sid, _ = self.open(sess)
        check(self.wait_nav(sess, base + "/login"), "FRESH: the page asks for a login")
        self.api.close(sid, HARVEST)
        check(self.wait_end(sess) and sess.result == DONE_HOST, "FRESH: harvest ends")
        check(not sess.named("persist"), "FRESH: the KEEP login cookie is gone")

    def null_profile(self):
        """Sessions with a NULL profile share the backend's default.

        They stay open together because the login is a session cookie, and the login
        script stays on, so a profile that was not shared would log in again."""
        self.reset()
        base = self.srv["https_localhost"]
        self.configure(script=self.login_js)
        sessions = [Session(base + "/protected", None) for _ in range(3)]
        first, second, third = sessions
        fid, _ = self.open(first)
        check(self.wait_nav(first, base + "/protected"), "NULL profile: login")
        ids = [fid]
        for sess in (second, third):
            sid, _ = self.open(sess)
            ids.append(sid)
            check(self.wait_nav(sess, base + "/protected"), "NULL profile: signed in")
        check(
            self.state()["logins"] == 1,
            "NULL profile: no second login (got %d)" % self.state()["logins"],
        )
        third.stop_after = 1
        for sess, sid in zip(sessions, ids):
            self.api.close(sid, HARVEST)
            check(self.wait_end(sess) and sess.result == DONE_HOST, "NULL: harvest")
        mine, theirs = first.named("persist"), second.named("persist")
        check(
            mine and theirs and mine[0]["value"] == theirs[0]["value"],
            "NULL profile: the second session has the first one's login cookie",
        )
        check(len(first.cookies) > 1, "control: the profile holds several cookies")
        check(len(third.cookies) == 1, "on_cookie returning 0 takes no more")
        r, got = self.read_cookies(None, KEEP)
        check(
            r == OK and mine and dict(got).get("persist") == mine[0]["value"],
            "cookies(NULL) reads the NULL sessions' profile",
        )
        r = self.api.forget(None, KEEP, 10000)
        default = os.path.join(self.own_root(), "default")
        self.check_forget(r, None, KEEP, default, "forget(NULL)")

    def deferred(self):
        """forget() on a folder it cannot delete answers DEFERRED, and a later load
        of the DLL deletes it."""
        folder = os.path.join(self.tmp, "deferred")
        os.makedirs(folder, exist_ok=True)
        held = os.path.join(folder, "held.bin")
        with open(held, "wb") as f:
            f.write(b"x")
        # GENERIC_READ, shared for read and write but not delete, OPEN_EXISTING.
        handle = kernel32.CreateFileW(held, 0x80000000, 3, None, 3, 0, None)
        if not check(handle not in (None, -1), "opened a file without delete sharing"):
            return
        try:
            r = self.api.forget(folder.encode(), KEEP, 0)
            check(r == DEFERRED, "forget() on a held folder is DEFERRED (got %d)" % r)
            self.check_forget(r, folder, KEEP, folder, "forget(held)")
        finally:
            kernel32.CloseHandle(handle)
        load = "import ctypes, sys; ctypes.CDLL(sys.argv[1]).hts_browser_login_get(%d)"
        end = time.time() + 30
        while os.path.exists(folder) and time.time() < end:
            subprocess.run([sys.executable, "-c", load % ABI, self.dll_path])
            time.sleep(1)
        check(not os.path.exists(folder), "the next load deletes the deferred folder")

    def forged_pending(self):
        """A load deletes no queued folder that forget() did not mark, and never one
        through a junction."""
        canary = os.path.join(self.tmp, "canary")
        target = os.path.join(self.tmp, "canary-target")
        link = os.path.join(self.tmp, "canary-link")
        for folder in (canary, target):
            os.makedirs(folder, exist_ok=True)
            with open(os.path.join(folder, "keep.txt"), "w") as f:
                f.write("x")
        with open(os.path.join(target, "httrack-delete-me.txt"), "w") as f:
            f.write("")
        subprocess.run(["cmd", "/c", "mklink", "/J", link, target], capture_output=True)
        check(os.path.isdir(link), "forged: made a junction")
        pending = os.path.join(self.own_root(), "pending-delete.txt")
        os.makedirs(self.own_root(), exist_ok=True)
        with open(pending, "a", encoding="utf-8") as f:
            f.write("%s\n%s\n" % (canary, link))
        load = "import ctypes, sys; ctypes.CDLL(sys.argv[1]).hts_browser_login_get(%d)"
        subprocess.run([sys.executable, "-c", load % ABI, self.dll_path])
        check(
            os.path.exists(os.path.join(canary, "keep.txt")),
            "forged: an unmarked queued folder survives a load",
        )
        check(
            os.path.exists(os.path.join(target, "keep.txt")),
            "forged: a load deletes nothing through a junction",
        )
        listed = ""
        if os.path.exists(pending):
            with open(pending, encoding="utf-8") as f:
                listed = f.read().lower()
        check(
            canary.lower() not in listed and link.lower() not in listed,
            "forged: a load drops the lines it refused",
        )
        if os.path.isdir(link):
            os.rmdir(link)

    def clear_discard(self, profile):
        """A session discarded during its own Clear keeps the profile locked until the
        wipe completes, and the wipe traces nothing for the ended session."""
        base = self.srv["https_localhost"]
        self.reset()
        self.configure(script=self.login_js)
        other = Session(base + "/protected", profile)
        self.open(other)
        check(self.wait_nav(other, base + "/protected"), "clear-discard: signed in")
        old = self.state()["issued"][-1]["cookies"].get("persist")
        sess = Session(base + "/protected", profile)
        sid, _ = self.open(sess)
        check(self.wait_nav(sess, base + "/protected"), "clear-discard: second window")

        def hook():
            self.api.close(sid, DISCARD)
            self.api.close(other.id, HARVEST)

        sess.clear_hook = hook
        self.click(sess, "Clear login")
        check(self.wait_end(sess, 30), "clear-discard: the session ends")
        check(
            sess.result == DISCARDED, "clear-discard: DISCARDED (got %r)" % sess.result
        )
        check(self.wait_end(other, 30), "clear-discard: the other session ends")
        check(
            other.result == DONE_HOST,
            "clear-discard: the other harvest is DONE_HOST (got %r)" % other.result,
        )
        pump_until(lambda: False, 5)
        got = other.named("persist")
        check(
            not got or got[0]["value"] != old,
            "clear-discard: a harvest waits for the wipe of a discarded session",
        )
        closed = [
            i for i, e in enumerate(self.tracer.events) if e[:2] == (sid, EV_CLOSE)
        ]
        start = closed[0] if closed else 0
        late = [e for e in self.tracer.events[start:] if e[:2] == (sid, EV_CLEAR)]
        check(
            closed and not late, "clear-discard: no CLEAR trace after the session ended"
        )

    def fresh_twice(self, profile):
        """Two FRESH sessions on one profile each wait for a wipe before any page."""
        base = self.srv["https_localhost"]
        self.reset()
        self.configure(script=self.login_js, done=base + "/protected")
        login = Session(base + "/protected", profile)
        r = self.api.run(ctypes.byref(login.req))
        check(r == DONE_BUTTON, "fresh-twice: signed in (got %d)" % r)
        self.configure()
        n = len(self.tracer.events)
        pair = [Session(base + "/protected", profile, mode=FRESH) for _ in range(2)]
        ids = [self.open(sess)[0] for sess in pair]
        for sess in pair:
            check(self.wait_nav(sess, base + "/login"), "fresh-twice: asks for a login")
        loaded = [
            e
            for e in self.tracer.events[n:]
            if e[0] in ids
            and e[1] == EV_NAV_DONE
            and "/protected" in (e[2] or "")
            and not (e[2] or "").startswith(base + "/login")
        ]
        check(not loaded, "fresh-twice: no window loads the old login: %r" % loaded)
        for sess, sid in zip(pair, ids):
            self.api.close(sid, HARVEST)
            check(self.wait_end(sess), "fresh-twice: ends")
            check(
                sess.result == DONE_HOST,
                "fresh-twice: DONE_HOST (got %r)" % sess.result,
            )
            check(not sess.named("persist"), "fresh-twice: no login cookie")

    def fresh_closed(self, profile):
        """A FRESH session closed before its browser starts still wipes first."""
        base = self.srv["https_localhost"]
        self.reset()
        self.configure(script=self.login_js, done=base + "/protected")
        login = Session(base + "/protected", profile)
        r = self.api.run(ctypes.byref(login.req))
        check(r == DONE_BUTTON, "fresh-closed: signed in (got %d)" % r)
        self.configure()
        r, got = self.read_cookies(profile, KEEP)
        check("persist" in dict(got), "fresh-closed: the profile holds persist")
        sess = Session(base + "/protected", profile, mode=FRESH)
        # open() does not pump, so this close() lands before the browser exists.
        sid, r = self.open(sess)
        check(r == OK, "fresh-closed: open (got %d)" % r)
        self.api.close(sid, HARVEST)
        check(self.wait_end(sess), "fresh-closed: ends")
        check(
            sess.result == DONE_HOST,
            "fresh-closed: DONE_HOST (got %r)" % sess.result,
        )
        check(not sess.named("persist"), "fresh-closed: the harvest has no old login")
        r, got = self.read_cookies(profile, KEEP)
        check(r == OK, "fresh-closed: cookies() after (got %d)" % r)
        check("persist" not in dict(got), "fresh-closed: the profile was wiped")

    def pinned(self):
        """Once used, the DLL stays loaded however often the host frees it."""
        name = os.path.basename(self.dll_path)
        kernel32.FreeLibrary(self.dll._handle)
        check(
            bool(kernel32.GetModuleHandleW(name)),
            "FreeLibrary does not unload the DLL after first use",
        )

    def forget_keep(self, profile):
        n = len(self.tracer.events)
        r = self.api.forget(profile.encode(), KEEP, 10000)
        self.check_forget(r, profile, KEEP, profile, "forget(KEEP)")
        check(self.destroyed_after(n, profile), "trace: PROFILE_DESTROYED %s" % profile)

    def no_browser(self):
        path = os.path.join(self.tmp, "a-file")
        with open(path, "w") as f:
            f.write("not a folder")
        self.configure()
        sess = Session("about:blank", path)
        sid, r = self.open(sess)
        if sid:
            self.wait_end(sess)
            r = sess.result
        check(r == NO_BROWSER, "a profile that is a file is NO_BROWSER (got %r)" % r)

    def browser_gone(self, profile):
        base = self.srv["https_localhost"]
        self.configure()
        sess = Session(base + "/", profile)
        self.open(sess)
        check(self.wait_nav(sess, base), "gone: page loads")
        self.kill_browsers()
        check(self.wait_end(sess, 30), "gone: the session ends")
        check(sess.result == BROWSER_GONE, "killed browser is BROWSER_GONE")
        check(
            sess.info.get("final-url", "").startswith(base),
            "BROWSER_GONE still reports the final-url: %r" % sess.info.get("final-url"),
        )
        check("cookie" not in sess.events, "BROWSER_GONE delivers no cookie")
        check(sess.events[-1] == "finished", "BROWSER_GONE still ends in on_finished")

    def clear_then_gone(self, profile):
        """A browser that dies during Clear does not keep the profile locked."""
        base = self.srv["https_localhost"]
        self.reset()
        self.configure(script=self.login_js)
        sess = Session(base + "/protected", profile)
        sess.clear_hook = self.kill_browsers
        sid, _ = self.open(sess)
        check(self.wait_nav(sess, base + "/protected"), "clear-gone: signed in")
        self.click(sess, "Clear login")
        check(self.wait_end(sess, 30), "clear-gone: the session ends")
        check(
            sess.result == BROWSER_GONE,
            "clear-gone: BROWSER_GONE (got %r)" % sess.result,
        )
        after = Session(base + "/protected", profile)
        aid, _ = self.open(after)
        check(
            self.wait_nav(after, base + "/protected"), "clear-gone: a new session loads"
        )
        self.api.close(aid, HARVEST)
        check(self.wait_end(after, 30), "clear-gone: the new session ends")
        check(
            after.result == DONE_HOST,
            "clear-gone: its harvest does not wait for the dead wipe (got %r)"
            % after.result,
        )

    def popup_server(self):
        """Pages for the popup steps. A popup goes to localhost and its opener stays on
        127.0.0.1, so on_page and the cookies tell which window loaded a site."""
        pages = {
            "/opener": """<title>Opener</title><script>
var p = window.open("{other}/popup", "p1", "width=420,height=360");
if (!p) location.href = "/done/refused";
window.addEventListener("message", function (e) {{
  if (e.data !== "from-popup") return;
  setTimeout(function () {{ location.href = "/done/" + (p.closed ? "closed" : "open"); }}, 1000);
}});
</script>""",
            "/popup": """<title>Popup</title><script>
window.opener.postMessage("from-popup", "*");
window.close();
</script>""",
            "/blank-opener": """<title>Blank</title><script>
var p = window.open("", "p2", "width=420,height=360");
var q = window.open("about:blank", "p2b", "width=420,height=360");
var d = window.open("data:text/html,<title>D</title>", "p2d");
location.href = "/done/" + (p && q ? (d ? "data-opened" : "blank-opened") : "blank-refused");
</script>""",
            "/await-opener": """<title>Await</title><script>
var p;
(async function () {{
  await new Promise(function (r) {{ setTimeout(r, 300); }});
  p = window.open("{other}/popup", "p7", "width=420,height=360");
  if (!p) location.href = "/done/refused";
}})();
window.addEventListener("message", function (e) {{
  if (e.data !== "from-popup") return;
  setTimeout(function () {{ location.href = "/done/" + (p.closed ? "closed" : "open"); }}, 1000);
}});
</script>""",
            "/blank-signin": """<title>Blank signin</title><script>
var p = window.open("about:blank", "p6", "width=420,height=360");
setTimeout(function () {{ p.location.href = "{other}/popup"; }}, 300);
window.addEventListener("message", function (e) {{
  if (e.data !== "from-popup") return;
  setTimeout(function () {{ location.href = "/done/" + (p.closed ? "closed" : "open"); }}, 1000);
}});
</script>""",
            "/away-opener": """<title>Away</title><script>
var p = window.open("/to-blank", "p3", "width=420,height=360");
if (!p) location.href = "/done/refused";
window.addEventListener("message", function (e) {{
  if (e.data !== "loaded") return;
  setTimeout(function () {{
    var h;
    try {{ h = p.location.href; }} catch (x) {{ h = "unreadable"; }}
    location.href = "/done/" + (p.closed ? "killed" : h === "about:blank" ? "blank-loaded"
      : h.indexOf("/to-blank") >= 0 ? "blank-stopped" : "elsewhere");
  }}, 1500);
}});
</script>""",
            "/to-blank": """<title>To blank</title><script>
window.opener.postMessage("loaded", "*");
location.href = "about:blank";
</script>""",
            "/stay-opener": """<title>Stay opener</title><script>
window.open("{other}/stay", "p4", "width=420,height=360");
window.open("{other}/stay-default", "p5");
</script>""",
            "/stay": "<title>Stay</title><p>stays open</p>",
            "/stay-default": "<title>Stay default</title><p>default size</p>",
            "/nest-opener": """<title>Nest</title><script>
window.open("{other}/nest-outer", "n1", "width=420,height=360");
</script>""",
            "/nest-outer": """<title>Outer</title><script>
window.open("/nest-inner", "n2", "width=300,height=300");
</script>""",
            "/nest-inner": "<title>Inner</title><p>inner</p>",
            "/odd-opener": """<title>Odd</title><script>
window.open("/slow", "o1", "width=420,height=360");
var a = window.open("/slow", "o3", "width=420,height=360");
if (a) a.document.write("<title>Written</title><p>written by the opener</p>");
window.open("/to-data", "o2", "width=420,height=360");
var b = window.open("", "o4", "width=420,height=360");
if (b) {{
  b.document.write("<title>Fake</title><p>written by the opener</p>");
  b.location.href = "/no-content";
}}
var c = window.open("", "o5", "width=420,height=360");
if (c) c.document.write("<title>Blank written</title><p>written by the opener</p>");
</script>""",
            "/slow": "<title>Slow</title><p>slow</p>",
        }

        class Handler(BaseHTTPRequestHandler):
            def do_GET(self):
                port = self.server.server_address[1]
                path = self.path.split("?")[0]
                self.server.hits.add(path)
                if path == "/to-data":
                    self.send_response(302)
                    self.send_header("Location", "data:text/html,<title>Data</title>")
                    self.send_header("Content-Length", "0")
                    self.end_headers()
                    return
                if path == "/no-content":
                    self.send_response(204)
                    self.end_headers()
                    return
                if path == "/slow":
                    time.sleep(3)
                html = (
                    "<title>done</title>"
                    if path.startswith("/done/")
                    else pages.get(path)
                )
                if html is None:
                    self.send_error(404)
                    return
                body = html.format(other="http://localhost:%d" % port).encode()
                self.send_response(200)
                self.send_header("Content-Type", "text/html")
                self.send_header("Cache-Control", "no-store")
                if path == "/popup":
                    self.send_header("Set-Cookie", "popupcookie=1; Path=/")
                self.send_header("Content-Length", str(len(body)))
                self.end_headers()
                self.wfile.write(body)

            def log_message(self, *_args):
                pass

        srv = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
        srv.hits = set()
        threading.Thread(target=srv.serve_forever, daemon=True).start()
        return srv

    def popup_windows(self, title=None, visible=False):
        """Lists the popup windows, or those titled TITLE."""
        found = []
        hwnd = None
        while True:
            hwnd = user32.FindWindowExW(None, hwnd, POPUP_CLASS, title)
            if not hwnd:
                return found
            if not visible or user32.IsWindowVisible(hwnd):
                found.append(hwnd)

    def run_until_done(self, srv, page, profile, mode=KEEP):
        """Opens PAGE, and returns the session once the opener reached /done/."""
        base = "http://127.0.0.1:%d" % srv.server_address[1]
        self.configure(done=base + "/done/")
        sess = Session(base + page, profile, mode)
        self.open(sess)
        check(self.wait_end(sess, 60), "popup %s: the session ends" % page)
        return sess, base

    def check_client_size(self, hwnd, want, what):
        rc = wintypes.RECT()
        user32.GetClientRect(hwnd, ctypes.byref(rc))
        dpi = user32.GetDpiForWindow(hwnd) or 96
        want = (want[0] * dpi // 96, want[1] * dpi // 96)
        got = (rc.right, rc.bottom)
        check(
            abs(got[0] - want[0]) <= 2 and abs(got[1] - want[1]) <= 2,
            "popup: %s: %r, want %r" % (what, got, want),
        )

    def popup_login(self, srv, profile, mode, what):
        """A popup sets a cookie, posts to window.opener and closes itself."""
        other = "http://localhost:%d" % srv.server_address[1]
        sess, base = self.run_until_done(srv, "/opener", profile, mode)
        check(
            sess.info.get("final-url") == base + "/done/closed",
            "popup %s: it posts to window.opener and closes itself: %r"
            % (what, sess.info.get("final-url")),
        )
        check(
            sess.named("popupcookie"),
            "popup %s: the cookie it set is harvested: %r"
            % (what, [c["name"] for c in sess.cookies]),
        )
        return sess, other

    def popups(self, profile):
        """window.open() opens a real window: window.opener works, window.close() closes
        it alone, its sites and cookies count. Only an http or https page shows one."""
        srv = self.popup_server()
        try:
            start = len(self.tracer.events)
            sess, other = self.popup_login(srv, profile, KEEP, "KEEP")
            check(other in sess.pages, "popup: its site counts: %r" % sess.pages)
            leaked = [
                e
                for e in self.tracer.events[start:]
                if e[0] == sess.id and e[2] and e[2].startswith(other)
            ]
            check(not leaked, "popup: its loads trace nothing: %r" % leaked[:2])

            name = "bl-popup-memory"
            self.memory_names.add(name)
            self.popup_login(srv, name, MEMORY, "MEMORY")
            self.forget_memory(name, "popup: forget(MEMORY)")

            sess, base = self.run_until_done(srv, "/blank-opener", profile)
            check(
                sess.info.get("final-url") == base + "/done/blank-opened",
                "popup: a blank window.open() opens, a data: one does not: %r"
                % sess.info.get("final-url"),
            )

            sess, base = self.run_until_done(srv, "/await-opener", profile)
            check(
                sess.info.get("final-url") == base + "/done/closed",
                "popup: window.open() after an await, with no click, works: %r"
                % sess.info.get("final-url"),
            )

            sess, base = self.run_until_done(srv, "/blank-signin", profile)
            check(
                sess.info.get("final-url") == base + "/done/closed",
                "popup: a blank popup sent on to a web page works: %r"
                % sess.info.get("final-url"),
            )

            sess, base = self.run_until_done(srv, "/away-opener", profile)
            check(
                sess.info.get("final-url") == base + "/done/blank-stopped",
                "popup: it stays on its page rather than go to about:blank: %r"
                % sess.info.get("final-url"),
            )
            check(
                not self.popup_windows(),
                "popup: the session's end closes the popups still open",
            )

            base = "http://127.0.0.1:%d" % srv.server_address[1]
            self.configure()
            sess = Session(base + "/odd-opener", profile)
            sid, _ = self.open(sess)
            pump_until(lambda: False, 1.5)
            early = self.popup_windows(visible=True)
            check(not early, "popup: none shows while its page loads: %d" % len(early))
            check(
                pump_until(lambda: self.popup_windows("Slow", True), 30),
                "popup: it shows once its page loaded",
            )
            pump_until(lambda: False, 2)
            titles = []
            for h in self.popup_windows(visible=True):
                buf = ctypes.create_unicode_buffer(256)
                user32.GetWindowTextW(h, buf, 256)
                titles.append(buf.value)
            check("/to-data" in srv.hits, "popup: the redirected popup was asked for")
            check("/no-content" in srv.hits, "popup: the 204 popup was asked for")
            check(
                "Slow" in titles and all(t == "Slow" for t in titles),
                "popup: no window shows other than a web page: %r" % titles,
            )
            self.api.close(sid, DISCARD)
            check(self.wait_end(sess, 30), "popup: the odd session ends")

            sess = Session(base + "/nest-opener", profile)
            sid, _ = self.open(sess)
            check(
                pump_until(lambda: self.popup_windows("Inner", True), 30),
                "popup: a popup opens a popup",
            )
            login = user32.FindWindowW(None, sess.title)
            outer = self.popup_windows("Outer")
            inner = self.popup_windows("Inner")
            check(
                outer and inner and user32.GetWindow(inner[0], GW_OWNER) == outer[0],
                "popup: the popup that opened it owns it",
            )
            check(
                outer and user32.GetWindow(outer[0], GW_OWNER) == login,
                "popup: the login window owns the first popup",
            )
            check(user32.IsWindowEnabled(login), "popup: the login window stays usable")
            if inner:
                user32.PostMessageW(inner[0], WM_CLOSE, 0, 0)
            check(
                pump_until(lambda: not self.popup_windows("Inner"), 30)
                and self.popup_windows("Outer", True),
                "popup: closing a popup closes it alone",
            )
            pump_until(lambda: False, 1)
            check(
                sess.result is None and user32.IsWindow(login),
                "popup: closing a popup keeps the login open",
            )
            self.api.close(sid, HARVEST)
            check(self.wait_end(sess, 30), "popup: the nested session ends")
            check(not self.popup_windows(), "popup: Done closes the nested popups")

            sess = Session(base + "/stay-opener", profile)
            sid, _ = self.open(sess)
            check(
                pump_until(
                    lambda: self.popup_windows("Stay", True)
                    and self.popup_windows("Stay default", True),
                    30,
                ),
                "popup: the window takes the page title",
            )
            stay = self.popup_windows("Stay")
            if stay:
                self.check_client_size(stay[0], (420, 360), "window.open() sizes it")
            stay = self.popup_windows("Stay default")
            if stay:
                self.check_client_size(stay[0], (500, 600), "the default size")
            self.click(sess, "Clear login")
            check(pump_until(lambda: self.tracer.of(sid, EV_CLEAR), 30), "popup: CLEAR")
            check(not self.popup_windows(), "popup: Clear closes the popups")
            self.api.close(sid, DISCARD)
            check(self.wait_end(sess, 30), "popup: the Clear session ends")
        finally:
            srv.shutdown()
            self.configure()

    def refusal_server(self, name, scheme="http", cert=None):
        """Pages that try to download, ask for permissions or load over a bad
        certificate. A page reports what it got by going to /done/<result>."""
        pages = {
            "/download": """<title>Download</title><script>
location.href = "/file";
setTimeout(function () {{ location.href = "/done/download"; }}, 3000);
</script>""",
            "/popup-download": """<title>Popup download</title><script>
window.open("{other}/file", "d1", "width=420,height=360");
setTimeout(function () {{ location.href = "/done/popup-download"; }}, 3000);
</script>""",
            "/permissions": """<title>Permissions</title><script>
function go(geo) {{
  Notification.requestPermission().then(function (n) {{
    location.href = "/done/geo-" + geo + "-notify-" + n;
  }});
}}
navigator.geolocation.getCurrentPosition(function () {{ go("granted"); }},
  function (e) {{ go(e.code); }});
</script>""",
            "/popup-permissions": """<title>Popup permissions</title><script>
window.open("{other}/ask-geo", "g1", "width=420,height=360");
window.addEventListener("message", function (e) {{
  location.href = "/done/popup-geo-" + e.data;
}});
</script>""",
            "/ask-geo": """<title>Ask</title><script>
navigator.geolocation.getCurrentPosition(
  function () {{ window.opener.postMessage("granted", "*"); }},
  function (e) {{ window.opener.postMessage(String(e.code), "*"); }});
</script>""",
            "/cert": "<title>Cert</title><p>served over a bad certificate</p>",
        }

        class Handler(BaseHTTPRequestHandler):
            def do_GET(self):
                port = self.server.server_address[1]
                path = self.path.split("?")[0]
                self.server.hits.add(path)
                if path == "/file":
                    body = b"not for the login window\n" * 64
                    self.send_response(200)
                    self.send_header("Content-Type", "application/octet-stream")
                    self.send_header(
                        "Content-Disposition", 'attachment; filename="%s"' % name
                    )
                    self.send_header("Content-Length", str(len(body)))
                    self.end_headers()
                    self.wfile.write(body)
                    return
                html = (
                    "<title>done</title>"
                    if path.startswith("/done/")
                    else pages.get(path)
                )
                if html is None:
                    self.send_error(404)
                    return
                body = html.format(other="http://localhost:%d" % port).encode()
                self.send_response(200)
                self.send_header("Content-Type", "text/html")
                self.send_header("Cache-Control", "no-store")
                self.send_header("Content-Length", str(len(body)))
                self.end_headers()
                self.wfile.write(body)

            def log_message(self, *_args):
                pass

        srv = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
        srv.daemon_threads = True
        srv.hits = set()
        if scheme == "https":
            ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
            ctx.load_cert_chain(*cert)
            srv.socket = ctx.wrap_socket(srv.socket, server_side=True)
        threading.Thread(target=srv.serve_forever, daemon=True).start()
        return srv

    def downloads_folder(self):
        guid = (ctypes.c_ubyte * 16)(
            *bytes.fromhex("90e24d373f126545916439c4925e467b")
        )  # FOLDERID_Downloads
        path = ctypes.c_wchar_p()
        shell32 = ctypes.windll.shell32
        shell32.SHGetKnownFolderPath.argtypes = [P, U32, P, P]
        if shell32.SHGetKnownFolderPath(
            ctypes.byref(guid), 0, None, ctypes.byref(path)
        ):
            return os.path.join(os.path.expanduser("~"), "Downloads")
        folder = path.value
        ctypes.windll.ole32.CoTaskMemFree(path)
        return folder

    def bad_cert(self):
        """A self-signed key and certificate the test pin does not cover, or None."""
        tool = shutil.which("openssl") or r"C:\Program Files\Git\usr\bin\openssl.exe"
        if not os.path.exists(tool):
            return None
        key = os.path.join(self.tmp, "bad-key.pem")
        cert = os.path.join(self.tmp, "bad-cert.pem")
        made = subprocess.run(
            [tool, "req", "-x509", "-newkey", "rsa:2048", "-nodes", "-days", "2"]
            + ["-subj", "/CN=127.0.0.1", "-keyout", key, "-out", cert],
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
        )
        return (cert, key) if made.returncode == 0 else None

    def refusals(self, profile):
        """The login window saves no download, grants no permission and loads no
        page over a bad certificate, in the login window and in its popups."""
        name = "bl-refused-%d.bin" % os.getpid()
        downloads = self.downloads_folder()

        def saved():
            try:
                return [f for f in os.listdir(downloads) if f.startswith(name)]
            except OSError:
                return []

        srv = self.refusal_server(name)
        try:
            for page in ("/download", "/popup-download"):
                srv.hits.discard("/file")
                sess, base = self.run_until_done(srv, page, profile)
                check(
                    sess.info.get("final-url") == base + "/done" + page,
                    "refusals: %s: the page stays usable: %r"
                    % (page, sess.info.get("final-url")),
                )
                check(
                    "/file" in srv.hits, "refusals: %s: the file was asked for" % page
                )
                pump_until(lambda: False, 1)
                check(
                    not saved(),
                    "refusals: %s: nothing lands in %s: %r"
                    % (page, downloads, saved()),
                )

            sess, base = self.run_until_done(srv, "/permissions", profile)
            got = sess.info.get("final-url", "")
            # 1 is PERMISSION_DENIED; a prompt left up never reaches /done/.
            check(
                got.startswith(base + "/done/geo-1-"),
                "refusals: geolocation is denied: %r" % got,
            )
            check(
                got.startswith(base + "/done/") and not got.endswith("-granted"),
                "refusals: notifications are not granted: %r" % got,
            )
            sess, base = self.run_until_done(srv, "/popup-permissions", profile)
            check(
                sess.info.get("final-url") == base + "/done/popup-geo-1",
                "refusals: a popup's geolocation is denied: %r"
                % sess.info.get("final-url"),
            )
        finally:
            srv.shutdown()
            self.configure()

        cert = self.bad_cert()
        if cert is None:
            print("skip refusals: no openssl to make an untrusted certificate")
            return
        srv = self.refusal_server(name, "https", cert)
        try:
            url = "https://127.0.0.1:%d/cert" % srv.server_address[1]
            sess = Session(url, profile)
            self.open(sess)
            check(
                pump_until(lambda: "tls-error" in sess.info, 30),
                "refusals: a bad certificate is reported: %r" % sess.info,
            )
            check(not srv.hits, "refusals: nothing is asked over a bad certificate")
            self.api.close(sess.id, HARVEST)
            check(self.wait_end(sess, 30), "refusals: the certificate session ends")
        finally:
            srv.shutdown()

    def run(self):
        profile = os.path.join(self.tmp, "keep")
        steps = [
            ("basics", self.basics),
            ("login", lambda: self.login_run(profile)),
            ("user-agent", lambda: self.user_agent(os.path.join(self.tmp, "ua"))),
            ("host-only", lambda: self.host_only_domain(os.path.join(self.tmp, "bl"))),
            ("open/close", lambda: self.open_close(profile)),
            ("landed", lambda: self.landed_url(os.path.join(self.tmp, "landed"))),
            ("busy", lambda: self.busy(profile)),
            ("parent", lambda: self.parent(profile)),
            ("clear", lambda: self.clear(profile)),
            ("crash", lambda: self.crash(os.path.join(self.tmp, "crash"))),
            ("fresh", lambda: self.fresh(profile)),
            ("popups", lambda: self.popups(os.path.join(self.tmp, "popups"))),
            ("refusals", lambda: self.refusals(os.path.join(self.tmp, "refuse"))),
            ("null-profile", self.null_profile),
            ("memory", self.memory),
            ("memory-keeper", self.memory_keeper_gone),
            ("forget", lambda: self.forget_keep(profile)),
            ("no-browser", self.no_browser),
            ("gone", lambda: self.browser_gone(os.path.join(self.tmp, "gone"))),
            ("clear-gone", lambda: self.clear_then_gone(os.path.join(self.tmp, "cg"))),
            ("clear-discard", lambda: self.clear_discard(os.path.join(self.tmp, "cd"))),
            ("fresh-twice", lambda: self.fresh_twice(os.path.join(self.tmp, "f2"))),
            ("fresh-closed", lambda: self.fresh_closed(os.path.join(self.tmp, "fc"))),
            ("deferred", self.deferred),
            ("forged", self.forged_pending),
            ("pinned", self.pinned),
        ]
        for name, step in steps:
            print("== %s" % name, flush=True)
            try:
                step()
            except Exception as e:  # one broken step must not hide the others
                check(False, "%s raised %r" % (name, e))
        self.test.configure(None)


def main():
    if len(sys.argv) != 4:
        raise SystemExit(__doc__)
    d = Driver(sys.argv[1], sys.argv[2], sys.argv[3])
    try:
        d.run()
    finally:
        d.server.kill()
    print("%d checks, %d failed" % (checks, len(failures)))
    for f in failures:
        print("FAILED: " + f)
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
