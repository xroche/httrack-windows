"""Spike: can a CI runner with nobody logged in open the WebView2 login window and harvest
cookies? Drives WhttBrowserLogin.dll (ABI 4) against a local cookie server.

Usage: python webview2-spike.py WhttBrowserLogin.dll SHOT.png
"""

import ctypes
import http.server
import os
import sys
import tempfile
import threading
import time

TITLE = "webview2-spike"
hits = []


class Handler(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        hits.append(self.path)
        if self.path == "/":
            self.send_response(302)
            self.send_header("Location", "/landed")
            self.send_header("Set-Cookie", "spike_session=s3ssion-v4lue; HttpOnly; Path=/")
            self.send_header(
                "Set-Cookie", "spike_persist=p3rsist-v4lue; Max-Age=3600; Path=/; SameSite=Lax"
            )
            self.end_headers()
            return
        body = b"<html><head><title>landed</title></head><body><h1>landed</h1></body></html>"
        self.send_response(200)
        self.send_header("Content-Type", "text/html")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, *args):
        pass


class Cookie(ctypes.Structure):
    _fields_ = [
        ("name", ctypes.c_char_p),
        ("value", ctypes.c_char_p),
        ("domain", ctypes.c_char_p),
        ("path", ctypes.c_char_p),
        ("secure", ctypes.c_int),
        ("expires", ctypes.c_double),
    ]


COOKIE_FN = ctypes.CFUNCTYPE(ctypes.c_int, ctypes.c_void_p, ctypes.POINTER(Cookie))
PAGE_FN = ctypes.CFUNCTYPE(ctypes.c_int, ctypes.c_void_p, ctypes.c_char_p)


class Request(ctypes.Structure):
    _fields_ = [
        ("size", ctypes.c_size_t),
        ("parent", ctypes.c_void_p),
        ("url", ctypes.c_char_p),
        ("profile", ctypes.c_char_p),
        ("title", ctypes.c_char_p),
        ("goText", ctypes.c_char_p),
        ("doneText", ctypes.c_char_p),
        ("clearText", ctypes.c_char_p),
        ("onCookie", COOKIE_FN),
        ("onCookieCtx", ctypes.c_void_p),
        ("userAgent", ctypes.c_char_p),
        ("userAgentSize", ctypes.c_size_t),
        ("finalUrl", ctypes.c_char_p),
        ("finalUrlSize", ctypes.c_size_t),
        ("onPage", PAGE_FN),
        ("onPageCtx", ctypes.c_void_p),
    ]


def shoot(path):
    try:
        from PIL import ImageGrab

        ImageGrab.grab().save(path)
        print(f"screenshot: {path}")
    except Exception as e:  # a failed shot must not hide the result
        print(f"screenshot failed: {e}")


def closer(user32, shot):
    """Closes the window once the landing page was served, after a shot of it."""
    deadline = time.time() + 120
    while "/landed" not in hits and time.time() < deadline:
        time.sleep(0.2)
    if "/landed" not in hits:
        print("FAIL: the browser never fetched the page")
        shoot(shot)
        os._exit(3)
    time.sleep(3)
    hwnd = user32.FindWindowW(None, TITLE)
    print(f"window {hwnd:#x}, visible={bool(user32.IsWindowVisible(hwnd)) if hwnd else None}")
    shoot(shot)
    if not hwnd:
        print("FAIL: no window titled", TITLE)
        os._exit(4)
    user32.PostMessageW(hwnd, 0x0010, 0, 0)  # WM_CLOSE: harvests, like Done
    time.sleep(60)
    print("FAIL: Run() did not return within 60 s of WM_CLOSE")
    os._exit(5)


def main():
    dll_path, shot = sys.argv[1], sys.argv[2]
    srv = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Handler)
    port = srv.server_address[1]
    threading.Thread(target=srv.serve_forever, daemon=True).start()

    print(f"interactive desktop: {ctypes.windll.user32.GetForegroundWindow() != 0}")
    print(f"session id: {os.environ.get('SESSIONNAME')}, user: {os.environ.get('USERNAME')}")
    if ctypes.windll.ole32.OleInitialize(None) not in (0, 1):
        print("FAIL: OleInitialize")
        return 2
    dll = ctypes.CDLL(dll_path)
    print(f"ABI: {dll.WhttBrowserLoginAbi()}")
    version = ctypes.create_string_buffer(64)
    print(f"Available: {dll.WhttBrowserLoginAvailable(version, 64)}, runtime {version.value!r}")

    cookies, pages = [], []

    def on_cookie(_ctx, c):
        c = c.contents
        cookies.append((c.name, c.value, c.domain, c.path, c.secure, c.expires))
        return 1

    def on_page(_ctx, url):
        pages.append(url)
        return 1

    cookie_cb, page_cb = COOKIE_FN(on_cookie), PAGE_FN(on_page)
    ua = ctypes.create_string_buffer(1024)
    final = ctypes.create_string_buffer(2048)
    profile = tempfile.mkdtemp(prefix="wv2spike-")
    req = Request()
    req.size = ctypes.sizeof(Request)
    req.url = f"http://127.0.0.1:{port}/".encode()
    req.profile = profile.encode()
    req.title = TITLE.encode()
    req.onCookie = cookie_cb
    req.userAgent = ctypes.cast(ua, ctypes.c_char_p)
    req.userAgentSize = len(ua)
    req.finalUrl = ctypes.cast(final, ctypes.c_char_p)
    req.finalUrlSize = len(final)
    req.onPage = page_cb

    threading.Thread(target=closer, args=(ctypes.windll.user32, shot), daemon=True).start()
    t0 = time.time()
    result = dll.WhttBrowserLoginRun(ctypes.byref(req))
    print(f"Run: {result} after {time.time() - t0:.1f} s")
    print(f"served: {hits}")
    print(f"pages: {pages}")
    print(f"final URL: {final.value!r}")
    print(f"User-Agent: {ua.value!r}")
    for c in cookies:
        print(f"cookie: {c}")
    names = {c[0] for c in cookies}
    ok = result == 0 and {b"spike_session", b"spike_persist"} <= names
    print("PASS" if ok else "FAIL")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
