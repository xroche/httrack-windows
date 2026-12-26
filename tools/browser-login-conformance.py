"""Drive a test build of WhttBrowserLogin.dll through the browser-login API.

The DLL must be built with HTS_BROWSER_LOGIN_TEST. The server is the engine's
tests/browserlogin/blserver.py. Windows only.

Usage: python browser-login-conformance.py DLL SERVER_DIR SHOT_DIR
"""

import ctypes
import json
import os
import subprocess
import sys
import tempfile
import threading
import time
import urllib.request
from ctypes import wintypes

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
        return 1

    def on_finished(self, _ctx, _sid, result):
        self.note("finished")
        self.result = result

    def named(self, name):
        return [c for c in self.cookies if c["name"] == name]


class Tracer:
    def __init__(self):
        self.events = []
        self.fn = TRACE_FN(self.on_trace)

    def on_trace(self, _ctx, sid, event, url, status, detail):
        self.events.append(
            (
                sid,
                event,
                url.decode() if url else None,
                status,
                detail.decode() if detail else None,
            )
        )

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
        self.dll = ctypes.CDLL(dll_path)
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
        self.api.available(small, 4)
        check(len(small.value) <= 3, "available cuts the version to fit")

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
            width=900,
            height=700,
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
        check(sess.info.get("window-size") == "900x700", "fixed window size")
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

    def open_close(self, profile):
        """open() is non-blocking, screenshot pumps, close() from another thread."""
        base = self.srv["https_localhost"]
        self.configure(script=self.login_js)
        sess = Session(base + "/protected", profile)
        sid, r = self.open(sess)
        check(sid != 0 and r == OK, "open() returns an id")
        check(sess.events == [], "no callback inside open()")
        sid2, r2 = self.open(Session(base + "/", profile))
        check(sid2 > sid, "ids grow and are never reused")
        self.api.close(sid2, DISCARD)
        check(self.wait_nav(sess, base + "/protected"), "the page loads")
        check(sess.events[:1] == ["open"], "on_open comes at the first pump")
        self.shot(sess, "open-protected")
        closer = {}

        def close_from_thread():
            closer["thread"] = threading.get_ident()
            self.api.close(sid, HARVEST)

        t = threading.Thread(target=close_from_thread)
        t.start()
        t.join()
        check(self.wait_end(sess), "close(HARVEST) from another thread ends it")
        check(closer["thread"] != sess.thread, "close() ran on another thread")
        check(sess.result == DONE_HOST, "close(HARVEST) is DONE_HOST")
        check(
            sess.callback_threads == {sess.thread}, "callbacks stay on the GUI thread"
        )
        check(sess.named("sid"), "close(HARVEST) harvests")
        self.api.close(sid, HARVEST)  # ended: a no-op
        check(self.test.crash_renderer(sid) == NO_SESSION, "ended id is NO_SESSION")

        disc = Session(base + "/protected", profile)
        did, _ = self.open(disc)
        self.wait_nav(disc, base + "/protected")
        self.api.close(did, DISCARD)
        check(self.wait_end(disc), "close(DISCARD) ends it")
        check(disc.result == DISCARDED, "close(DISCARD) is DISCARDED")
        check("cookie" not in disc.events, "DISCARDED delivers no cookie")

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
            result["r"] = self.api.open(ctypes.byref(sess.req), None)

        t = threading.Thread(target=other_thread)
        t.start()
        t.join()
        check(result["r"] == 0, "open() from another thread is refused")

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
        hwnd = user32.FindWindowW(None, sess.title)
        button = user32.FindWindowExW(hwnd, None, "Button", "Clear login")
        check(bool(hwnd) and bool(button), "found the Clear button")
        user32.PostMessageW(button, 0x00F5, 0, 0)  # BM_CLICK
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
        """Log in, write a storage marker, and return the secrets the browser holds."""
        self.reset()
        base = self.srv["https_localhost"]
        js = (
            "if (location.pathname === '/protected')\n"
            "  location.href = '/storage?set=1';\n" + self.login_js
        )
        self.configure(script=js, done=base + "/storage")
        sess = Session(base + "/protected", profile, mode=mode)
        r = self.api.run(ctypes.byref(sess.req))
        check(r == DONE_BUTTON, "storage login, mode %d (got %d)" % (mode, r))
        st = self.state()
        secrets = []
        if st["issued"]:
            secrets += [v for v in st["issued"][-1]["cookies"].values() if v]
        if st["storage_marker"]:
            secrets.append(str(st["storage_marker"]))
        return sess, secrets, st["storage_marker"]

    def memory(self):
        keep_dir = os.path.join(self.tmp, "keep-control")
        _sess, secrets, marker = self.storage_session(keep_dir, KEEP)
        check(marker, "the server issued a storage marker")
        found = set()
        end = time.time() + 30
        while marker and str(marker) not in found and time.time() < end:
            pump_until(lambda: False, 1)
            found = self.scan(keep_dir, secrets)
        check(
            marker and str(marker) in found,
            "positive control: KEEP writes the marker to disk (%d found)" % len(found),
        )

        name = "conformance-memory"
        sess, secrets, marker = self.storage_session(name, MEMORY)
        check(sess.named("persist"), "MEMORY: login cookies harvested")
        r, got = self.read_cookies(name, MEMORY)
        check(
            r == OK and dict(got).get("persist") == sess.named("persist")[0]["value"],
            "MEMORY: cookies() reads the profile with no window",
        )
        pump_until(lambda: False, 3)
        leaked = self.scan(self.own_root(), secrets)
        check(not leaked, "MEMORY: no cookie value or marker on disk: %r" % leaked)
        r = self.api.forget(name.encode(), MEMORY, 5000)
        check(r in (OK, DEFERRED), "forget(MEMORY): %d" % r)
        r, got = self.read_cookies(name, MEMORY)
        check(r == OK and not got, "MEMORY: nothing left after forget()")
        check(
            any(e[1] == EV_PROFILE_DESTROYED for e in self.tracer.events),
            "trace: PROFILE_DESTROYED",
        )

    def forget_keep(self, profile):
        r = self.api.forget(profile.encode(), KEEP, 10000)
        check(r in (OK, DEFERRED), "forget(KEEP): %d" % r)
        if r == OK:
            check(not os.path.exists(profile), "forget(KEEP) deleted the folder")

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
        subprocess.run(
            ["taskkill", "/F", "/T", "/IM", "msedgewebview2.exe"],
            capture_output=True,
        )
        check(self.wait_end(sess, 30), "gone: the session ends")
        check(sess.result == BROWSER_GONE, "killed browser is BROWSER_GONE")
        check("cookie" not in sess.events, "BROWSER_GONE delivers no cookie")
        check(sess.events[-1] == "finished", "BROWSER_GONE still ends in on_finished")

    def run(self):
        profile = os.path.join(self.tmp, "keep")
        steps = [
            ("basics", self.basics),
            ("login", lambda: self.login_run(profile)),
            ("host-only", lambda: self.host_only_domain(os.path.join(self.tmp, "bl"))),
            ("open/close", lambda: self.open_close(profile)),
            ("busy", lambda: self.busy(profile)),
            ("clear", lambda: self.clear(profile)),
            ("crash", lambda: self.crash(os.path.join(self.tmp, "crash"))),
            ("memory", self.memory),
            ("forget", lambda: self.forget_keep(profile)),
            ("no-browser", self.no_browser),
            ("gone", lambda: self.browser_gone(os.path.join(self.tmp, "gone"))),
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
