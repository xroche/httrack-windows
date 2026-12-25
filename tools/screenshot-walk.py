#!/usr/bin/env python3
"""Capture every documentation screen of WinHTTrack.

Drives the wizard end to end -- project, URL, the option tabs, then a real crawl of a
site this process serves -- and writes one PNG per screen. Controls are located by
resource ID read from WinHTTrack/resource.h, so a relabelled or resized dialog still
walks and a renumbered one fails loudly instead of shooting the wrong window.
"""

import argparse
import os
import re
import shutil
import subprocess
import sys
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

import win32gui
from PIL import Image
from pywinauto.controls.common_controls import TabControlWrapper
from pywinauto.controls.win32_controls import ComboBoxWrapper

from wincapture import (Timeout, capture, checked, click, content_rect, controls, find,
                        get_text, grab, nonblack, set_text, slug, top_level_windows, wait,
                        window_titled)

# MFC's wizard buttons and the property-sheet page selector are standard.
ID_WIZBACK, ID_WIZNEXT, ID_WIZFINISH = 0x3023, 0x3024, 0x3025
IDOK, IDCANCEL = 1, 2
PSM_SETCURSEL = 0x0465
CB_GETCOUNT = 0x0146
CB_GETCURSEL = 0x0147
CBN_EDITCHANGE, WM_COMMAND = 5, 0x0111
CWP_SKIPINVISIBLE = 0x0001
TCM_GETITEMCOUNT = 0x1304

PROJECT = "Demo Project"
# Opened and left first, so PROJECT must not inherit it.
SEED, SEED_URL, SEED_SOCKETS = "Seed Project", "http://seed.invalid/", "3"
SEED_LIST, SEED_ACTION, SEED_CATEGORY = r"C:\seed-urls.txt", 2, "Seeds"
NEEDED = ("IDC_lang", "IDC_SIGSTATUS", "IDC_STATIC_welcome", "IDC_projname", "IDC_projpath",
          "IDC_projcateg",
          "IDC_URL", "IDC_filelist", "IDC_todo", "ID_setopt", "IDC_select_start",
          "IDC_inforun", "IDC_infoend", "IDC_i6",
          "IDC_connexion", "IDC_maxrate", "IDC_acceptopt", "IDC_accept_default",
          "IDC_accept_embed", "IDC_login2", "IDC_urladr", "IDC_browserlogin")

# The rows of the Accept headers box, in the order the .rc lays them out.
ACCEPT_ROWS = ("default", "document", "iframe", "frame", "image", "style", "script",
               "font", "audio", "video", "object", "embed")


class Site(BaseHTTPRequestHandler):
    """Pages served in pieces, off a root that links to dozens of them at once. Both
    matter to the progress screen: a body that arrives gradually is what makes the
    per-file bars fill instead of jumping from nothing to done, and a wide root is what
    fills all eight connection slots straight away. A narrow root starves them, because
    the queue then only grows as fast as the pages it is waiting on arrive."""

    pages = 300
    spread = 60
    fanout = 4
    size = 240_000
    chunk = 8192
    pause = 0.06
    filler = "HTTrack copies a site by following its links, page by page. "

    def children(self):
        if self.path == "/":
            return range(1, self.spread + 1)
        m = re.fullmatch(r"/page(\d+)\.html", self.path)
        if not m or not 1 <= int(m.group(1)) <= self.pages:
            return None
        n = int(m.group(1))
        return [k for k in range(n * self.fanout + 1, (n + 1) * self.fanout + 1)
                if k <= self.pages]

    def body(self):
        kids = self.children()
        if kids is None:
            return None
        links = "".join(f'<li><a href="/page{k}.html">Page {k}</a></li>' for k in kids)
        head = (f"<html><head><title>Demo site</title></head><body><h1>Demo site</h1>"
                f'<ul>{links}</ul><p><a href="/">home</a><br>')
        tail = "</p></body></html>"
        pad = max(self.size - len(head) - len(tail), 0)
        return head + (self.filler * (pad // len(self.filler) + 1))[:pad] + tail

    def do_GET(self):
        body = self.body()
        if body is None:
            self.send_error(404)
            return
        raw = body.encode()
        self.send_response(200)
        self.send_header("Content-Type", "text/html; charset=utf-8")
        self.send_header("Content-Length", str(len(raw)))
        self.end_headers()
        try:
            for i in range(0, len(raw), self.chunk):
                self.wfile.write(raw[i:i + self.chunk])
                self.wfile.flush()
                time.sleep(self.pause)
        except (BrokenPipeError, ConnectionResetError):
            pass  # the walk kills the app mid-crawl, so half the transfers end this way

    def log_message(self, *_):
        pass


def serve(host, port):
    """Serve on loopback, addressed as `host` so the shots read like a site rather than
    a developer's machine. `host` has to resolve to 127.0.0.1 for the crawl to reach it."""
    server = ThreadingHTTPServer(("127.0.0.1", port), Site)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    bound = server.socket.getsockname()[1]
    return server, "http://%s/" % (host if bound == 80 else f"{host}:{bound}")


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


class Shots:
    # Sixteen frames, close enough together to fit inside the crawl the walk already runs.
    # The panel refreshes every 100ms (HTS_SLEEP_WIN), so every frame is a distinct one.
    FRAMES, INTERVAL = 16, 0.3
    # Motion shown alongside body text needs a way to stop it past five seconds (WCAG
    # 2.2.2), and an APNG in an <img> offers none. One short play is outside that.
    PLAYS, SECONDS = 1, 5.0

    def __init__(self, outdir):
        self.outdir = outdir
        self.taken = []

    def take(self, hwnd, name):
        path = os.path.join(self.outdir, f"{name}.png")
        img = grab(hwnd)
        img.save(path)
        self.check(img, f"{name}.png")
        self.taken.append(path)

    def check(self, img, what):
        share = nonblack(img)
        print(f"  {what}  {share:.3f} non-black")
        # A window that is up but has not painted captures as a black rectangle, which
        # looks like a successful shot until someone opens the artifact.
        if share < 0.02:
            raise RuntimeError(f"{what} came out blank")

    def animate(self, hwnd, inner, name, over):
        """A window on a cadence, cropped to what a descendant of it has on it, as an
        APNG plus frame 1 as a PNG: only the pixels that move cost bytes, and a decoder
        with no APNG support shows frame 1."""
        box = content_rect(inner, hwnd)
        frames = []
        for i in range(self.FRAMES):
            if i:
                time.sleep(self.INTERVAL)
            if over():
                break
            frames.append(grab(hwnd).crop(box))
        if len(frames) < self.FRAMES:
            raise RuntimeError(f"{name}: {len(frames)} of {self.FRAMES} frames before the "
                               "mirror ended -- serve more pages, or serve them slower")
        self.check(frames[0], f"{name}.apng")
        frames = self.one_palette(frames)
        still = os.path.join(self.outdir, f"{name}.png")
        apng = os.path.join(self.outdir, f"{name}.apng")
        frames[0].save(still)
        frames[0].save(apng, format="PNG", save_all=True, append_images=frames[1:],
                       duration=int(self.INTERVAL * 1000), loop=self.PLAYS)
        # Report the file rather than the capture: two identical frames in a row are
        # written as one with their delays added, so the counts differ legitimately.
        stored, seconds = self.plays_once(apng, name)
        print(f"  {name}.apng  {stored} frames of {len(frames)}, {seconds:.1f}s, "
              f"{os.path.getsize(apng) / 1024:.0f} KB")
        self.taken += [still, apng]

    def one_palette(self, frames):
        """Every frame through a single palette, since an APNG carries one PLTE. A UI
        screen is a few hundred colours, so this halves the file and loses nothing;
        converting the frames together is what keeps their palettes identical."""
        union = set()
        for f in frames:
            union |= {colour for _, colour in f.getcolors(maxcolors=1 << 24)}
        if len(union) > 256:
            print(f"  {len(union)} colours: more than a palette holds, keeping them RGB")
            return frames
        w, h = frames[0].size
        tall = Image.new("RGB", (w, h * len(frames)))
        for i, f in enumerate(frames):
            tall.paste(f, (0, i * h))
        flat = tall.convert("P", palette=Image.ADAPTIVE, colors=256)
        if flat.convert("RGB").tobytes() != tall.tobytes():
            raise RuntimeError(f"the palette lost colours: {len(union)} in, "
                               f"{len(flat.getpalette()) // 3} out")
        print(f"  {len(union)} colours, one palette")
        return [flat.crop((0, i * h, w, (i + 1) * h)) for i in range(len(frames))]

    def plays_once(self, path, name):
        """Read back what was actually written, and return its frames and seconds. Four
        header bytes are all that separate a short play from one that never stops, and
        `loop` does not mean the same thing for every format Pillow writes."""
        shown = Image.open(path)
        plays, total = shown.info.get("loop"), 0
        for i in range(shown.n_frames):
            shown.seek(i)
            total += shown.info.get("duration", 0)
        if plays != self.PLAYS or total > self.SECONDS * 1000:
            raise RuntimeError(f"{name}.apng plays {plays}x for {total / 1000:.1f}s, and has "
                               f"to play {self.PLAYS}x within {self.SECONDS:.0f}s")
        return shown.n_frames, total / 1000


def warmed_up(main, ids, files=20, seconds=25):
    """Six seconds in, the engine is still parsing the first page and the counters are
    barely off zero. Wait for them to climb before filming, and film anyway if they do
    not -- the wait is the warm-up either way."""
    written = ids["IDC_i6"]

    def enough():
        count = win32gui.GetWindowText(find(main, control_id=written))
        return count.isdigit() and int(count) >= files

    try:
        wait(enough, f"{files} files written", seconds)
    except Timeout:
        print(f"  under {files} files after {seconds}s: filming the sequence regardless")


def pane(main, anchor, what, timeout=30):
    """Wait for a wizard pane: its own anchor control turns visible only once the page
    is on screen, since the sheet keeps every page's controls alive from the start."""
    return wait(lambda: find(main, control_id=anchor), what, timeout)


def open_options(main, pid, ids):
    """The options sheet, with its tab control and the captions of its pages."""
    before = set(top_level_windows(pid))
    # By class too: ID_setopt is 3, which is also IDABORT, so a bare ID is not distinctive.
    click(find(main, control_id=ids["ID_setopt"], class_name="Button"))
    sheet = wait(lambda: next((h for h in top_level_windows(pid) if h not in before), None),
                 "the options sheet", 30)
    tabs = wait(lambda: find(sheet, class_name="SysTabControl32"), "the option tabs", 15)
    return sheet, tabs, TabControlWrapper(tabs)


def close_options(sheet, pid, button):
    click(find(sheet, control_id=button, class_name="Button"))
    wait(lambda: sheet not in top_level_windows(pid), "the options sheet to close", 15)


def reopen_options(main, pid, ids):
    """#112: reopening Options must not inherit the previous window's geometry."""
    before = set(top_level_windows(pid))
    click(find(main, control_id=ids["ID_setopt"], class_name="Button"))
    wait(lambda: [h for h in top_level_windows(pid) if h not in before],
         "the options sheet to open again", 30)
    time.sleep(1.0)   # a box can trail the sheet rather than replace it
    opened = [h for h in top_level_windows(pid) if h not in before]
    sheets = [h for h in opened if find(h, class_name="SysTabControl32")]
    strays = [h for h in opened if h not in sheets]
    if strays:
        said = " / ".join(text for h in strays for _, _, cls, text in controls(h)
                          if cls == "Static" and text)
        raise RuntimeError(f"the second Set options put up a box: {said}")
    if len(sheets) != 1:
        raise RuntimeError(f"the second Set options opened {len(sheets)} sheets")
    sheet = sheets[0]
    # Containment, not size: a sheet that merely fits can still hang off the bottom.
    box = win32gui.GetWindowRect(sheet)
    desk = win32gui.GetWindowRect(win32gui.GetDesktopWindow())
    if box[0] < desk[0] or box[1] < desk[1] or box[2] > desk[2] or box[3] > desk[3]:
        raise RuntimeError(f"the second Set options put the sheet at {box}, "
                           f"outside the desktop {desk}")
    # The buttons sit on the bottom edge, where a grown page can cover them. Hit-test
    # inside the sheet, because WindowFromPoint answers against every other top-level
    # window too, and the sheet is not foreground on every runner.
    for button in (IDOK, IDCANCEL):
        hwnd = find(sheet, control_id=button, class_name="Button")
        if hwnd is None:
            raise RuntimeError(f"the second Set options has no button {button}")
        left, top, right, bottom = win32gui.GetWindowRect(hwnd)
        middle = win32gui.ScreenToClient(sheet, ((left + right) // 2, (top + bottom) // 2))
        hit = win32gui.ChildWindowFromPointEx(sheet, middle, CWP_SKIPINVISIBLE)
        if hit != hwnd:
            raise RuntimeError(f"button {button} is covered by {hit:#x} "
                               f"on the second Set options")
    close_options(sheet, pid, IDOK)
    print("  second Set options: clean")


def toggle(box, want, parent):
    """click() posts the message, so the settled state is the only thing worth waiting on."""
    click(box)
    wait(lambda: checked(box) == want, f"{parent} to turn {'on' if want else 'off'}", 5)


def gated(sheet, ids, count):
    """A sub-option under a clear box emits nothing, so it must look unavailable. The parent
    is toggled both ways: greying on tick alone would pass a handler that never re-greys."""
    groups = (("IDC_warc", ("IDC_warccdx", "IDC_wacz")),
              ("IDC_singlefile", ("IDC_singlefilemax", "IDC_STATIC_singlefilemax")),
              ("IDC_sitemap", ("IDC_sitemapurl", "IDC_STATIC_sitemapurl")))
    seen = set()
    for i in range(count):
        win32gui.SendMessage(sheet, PSM_SETCURSEL, i, 0)
        time.sleep(0.6)
        for parent, children in groups:
            box = find(sheet, control_id=ids[parent], class_name="Button")
            if box is None:
                continue
            seen.add(parent)
            kids = [find(sheet, control_id=ids[c]) for c in children]
            if not all(kids):
                raise RuntimeError(f"{parent}: a child control is missing from the page")
            if checked(box):
                raise RuntimeError(f"{parent} opens ticked, so the greyed case went untested")
            if any(win32gui.IsWindowEnabled(k) for k in kids):
                raise RuntimeError(f"{parent} is clear but a child is still available")
            toggle(box, True, parent)
            wait(lambda: all(win32gui.IsWindowEnabled(k) for k in kids),
                 f"{parent}'s children to become available", 5)
            toggle(box, False, parent)   # leave the page as the shots found it
            wait(lambda: not any(win32gui.IsWindowEnabled(k) for k in kids),
                 f"{parent}'s children to grey out again", 5)
    if len(seen) != len(groups):
        raise RuntimeError(f"checked {sorted(seen)}, expected {sorted(g[0] for g in groups)}")
    print(f"  gated controls follow their box, on {len(seen)} groups")


def accept_box(sheet, pid, ids, shots, page):
    """The Accept headers box, which the Browser ID page opens because its twelve rows do
    not fit that page. Each row offers the browser values hts_accept_preset() returns, so
    an empty list means the box lost its engine, which no shot of the page would show."""
    before = set(top_level_windows(pid))
    click(find(sheet, control_id=ids["IDC_acceptopt"], class_name="Button"))
    # Found by a row rather than by its title, because the title translates.
    box = wait(lambda: next((h for h in top_level_windows(pid) if h not in before
                             and find(h, control_id=ids["IDC_accept_default"]) is not None),
                            None),
               "the Accept headers box", 15)
    for row in ACCEPT_ROWS:
        combo = find(box, control_id=ids["IDC_accept_" + row], class_name="ComboBox")
        if combo is None:
            raise RuntimeError(f"the Accept box has no {row} row")
        # Automatic, the catch-all and the old httrack value at the very least. Several kind
        # rows stop there, because both browsers send the catch-all for them.
        entries = win32gui.SendMessage(combo, CB_GETCOUNT, 0, 0)
        if entries < 3:
            raise RuntimeError(f"the Accept {row} row offers {entries} values")
        # A value is offered once however many browsers send it, which a count alone cannot
        # show: a row can lose one preset and gain a duplicate and still count the same.
        texts = ComboBoxWrapper(combo).item_texts()
        if len(set(texts)) != len(texts):
            raise RuntimeError(f"the Accept {row} row offers a value twice: {texts}")
        # Images is the row where all four suggestions differ, so it is the one that shows
        # the browser values really arrived.
        if row == "image" and entries != 5:
            raise RuntimeError(f"the Accept image row offers {entries} values, expected 5")
        # Scripts is the opposite case: both browsers send the catch-all, so the list folds
        # three identical offers into one.
        if row == "script" and entries != 3:
            raise RuntimeError(f"the Accept script row offers {entries} values, expected 3")
    # The shot moves under its own page, because 15 already names ready_to_start.
    shots.take(box, f"{page}b_options_accept_headers")
    click(find(box, control_id=IDCANCEL, class_name="Button"))
    wait(lambda: box not in top_level_windows(pid), "the Accept headers box to close", 15)
    print(f"  the Accept headers box carries {len(ACCEPT_ROWS)} rows")


def browser_login_button(main, ids):
    """The browser-login button on the URL pane, under the address box."""
    login = find(main, control_id=ids["IDC_browserlogin"], class_name="Button")
    if login is None or not win32gui.IsWindowVisible(login):
        raise RuntimeError("the URL pane has no visible browser-login button")
    # Hit-tested in its own pane: a point that resolves to the pane itself means the
    # button hangs off the client area, and one that resolves to a sibling means
    # something covers it.
    pane_hwnd = win32gui.GetParent(login)
    left, top, right, bottom = win32gui.GetWindowRect(login)
    middle = win32gui.ScreenToClient(pane_hwnd, ((left + right) // 2, (top + bottom) // 2))
    hit = win32gui.ChildWindowFromPointEx(pane_hwnd, middle, CWP_SKIPINVISIBLE)
    if hit != login:
        raise RuntimeError(f"the browser-login button is covered by {hit:#x}")
    state = "available" if win32gui.IsWindowEnabled(login) else "greyed, no WebView2 runtime"
    print(f"  browser login: {win32gui.GetWindowText(login)!r}, {state}")


def insert_url_box(main, pid, ids, shots):
    """The Insert URL box the URL pane opens. It is found by the address field rather
    than by its caption, because the caption translates."""
    before = set(top_level_windows(pid))
    # resource.h gives the progress pane's SKIP button the same 1099, and the wizard keeps
    # every pane alive, so visibility is what tells the two apart.
    click(find(main, control_id=ids["IDC_login2"], class_name="Button"))
    box = wait(lambda: next((h for h in top_level_windows(pid) if h not in before
                             and find(h, control_id=ids["IDC_urladr"]) is not None), None),
               "the Insert URL box", 30)
    if find(box, control_id=ids["IDC_browserlogin"], class_name="Button") is not None:
        raise RuntimeError("the Insert URL box has a browser-login button again")
    shots.take(box, "03b_insert_url")
    click(find(box, control_id=IDCANCEL, class_name="Button"))
    wait(lambda: box not in top_level_windows(pid), "the Insert URL box to close", 15)


def category(main, ids):
    return get_text(find(main, control_id=ids["IDC_projcateg"]))


def url_page(main, ids):
    """The URL box, the URL-list file and the action, as the URL page shows them."""
    action = win32gui.SendMessage(find(main, control_id=ids["IDC_todo"]), CB_GETCURSEL, 0, 0)
    return (get_text(find(main, control_id=ids["IDC_URL"])).strip(),
            get_text(find(main, control_id=ids["IDC_filelist"])), action)


def leave_seed_project(main, ids, seed_path):
    """Open a saved project, then go back to the project page to start a new one."""
    cache = os.path.join(seed_path, SEED, "hts-cache")
    os.makedirs(cache, exist_ok=True)
    with open(os.path.join(cache, "winprofile.ini"), "w", newline="\r\n") as f:
        f.write(f"CurrentUrl={SEED_URL}\nCurrentURLList={SEED_LIST}\n"
                f"CurrentAction={SEED_ACTION}\nSockets={SEED_SOCKETS}\n"
                f"Category={SEED_CATEGORY}\n")
    set_text(find(main, control_id=ids["IDC_projname"]), SEED)
    set_text(find(main, control_id=ids["IDC_projpath"]), seed_path)
    if category(main, ids) != SEED_CATEGORY:
        raise RuntimeError(f"the seed project's category did not load: {category(main, ids)!r}")
    click(find(main, control_id=ID_WIZNEXT))
    pane(main, ids["IDC_URL"], "the seed project's URL pane")
    got = url_page(main, ids)
    if got != (SEED_URL, SEED_LIST, SEED_ACTION):
        raise RuntimeError(f"the seed project did not load: {got!r}")
    click(find(main, control_id=ID_WIZBACK))
    pane(main, ids["IDC_projname"], "the project pane again")
    # Typed, not set: a path change empties the category box whatever the fix does.
    name = find(main, control_id=ids["IDC_projname"])
    set_text(name, "Other Project")
    win32gui.SendMessage(win32gui.GetParent(name), WM_COMMAND,
                         (CBN_EDITCHANGE << 16) | ids["IDC_projname"], name)
    if category(main, ids):
        raise RuntimeError(f"a new project kept the seed's category {category(main, ids)!r}")


def options(main, pid, ids, shots, connections=8, rate=2_000_000):
    """The eleven option tabs, switched through the sheet rather than by clicking the tab
    control, so a two-row tab layout cannot put a tab under the mouse of another."""
    sheet, tabs, captions = open_options(main, pid, ids)
    count = win32gui.SendMessage(tabs, TCM_GETITEMCOUNT, 0, 0)
    print(f"  options sheet {sheet:#x}: {count} tabs")
    # Keyed by a control each page owns, because the tab labels are translated, and a
    # display string would be the wrong key regardless.
    wanted = {"IDC_maxrate": rate, "IDC_connexion": connections}
    owns = {}
    for i in range(count):
        win32gui.SendMessage(sheet, PSM_SETCURSEL, i, 0)
        time.sleep(0.6)
        page = slug(captions.get_tab_text(i))
        for control in wanted:
            # Both are combo boxes, and resource.h gives IDC_pausebytes, an edit box on
            # another page, the same 1051 as IDC_connexion. Match the class as well.
            if find(sheet, control_id=ids[control], class_name="ComboBox") is not None:
                if control in owns:
                    raise RuntimeError(f"{control} is on pages {owns[control]} and {i}, "
                                       "so its id does not name one page")
                owns[control] = i
        shots.take(sheet, f"{4 + i:02d}_options_{page}")
        if find(sheet, control_id=ids["IDC_acceptopt"], class_name="Button") is not None:
            accept_box(sheet, pid, ids, shots, f"{4 + i:02d}")
    gated(sheet, ids, count)
    # Eight parallel transfers, so the animation shows a mirror working rather than one
    # file trickling in. Eight is the engine's ceiling; it clamps anything higher. The
    # rate cap goes up with it: eight transfers sharing the engine's 100 KB/s default
    # would still crawl. Each on its own page, since a control on a page that is not on
    # top is not visible to find().
    for control, value in wanted.items():
        if control not in owns:
            raise RuntimeError(f"no options page owns {control} to set the mirror up on")
        win32gui.SendMessage(sheet, PSM_SETCURSEL, owns[control], 0)
        time.sleep(0.6)
        box = find(sheet, control_id=ids[control])
        if control == "IDC_connexion" and get_text(box) == SEED_SOCKETS:
            raise RuntimeError("the new project kept the seed project's connection count")
        set_text(box, str(value))
    close_options(sheet, pid, IDOK)
    print(f"  {connections} connections, {rate} B/s")
    reopen_options(main, pid, ids)


def run(pid, ids, shots, url, base_path, language):
    # Only a first run offers the language, so a VM replay skips this shot rather than
    # failing on it.
    try:
        lang = wait(lambda: window_titled(pid, "About WinHTTrack"), "the language dialog", 25)
        # Filled from a background verdict, so it lags the dialog: a blank row is #152 again.
        sig = find(lang, control_id=ids["IDC_SIGSTATUS"])
        try:
            line = wait(lambda: win32gui.GetWindowText(sig), "the signature row to fill", 15)
        except Timeout:
            # Not a Timeout: the handler below reads one as "not a first run" and passes.
            raise RuntimeError("the About signature row stayed empty (httrack-windows#152)")
        print(f"  signature: {line!r}")
        shots.take(lang, "00_language_preference")
        combo = ComboBoxWrapper(find(lang, control_id=ids["IDC_lang"]))
        names = combo.item_texts()
        print(f"  languages: {combo.selected_text()!r} of {len(names)}, picking {language!r}")
        if language not in names:
            raise RuntimeError(f"no {language!r} in the language list: {sorted(names)}")
        combo.select(language)
        click(find(lang, control_id=IDOK, class_name="Button"))
    except Timeout:
        print("  no language dialog: not a first run")

    main = wait(lambda: window_titled(pid, r"WinHTTrack Website Copier - \["), "the main window", 60)

    pane(main, ids["IDC_STATIC_welcome"], "the welcome pane")
    shots.take(main, "01_startup")
    click(find(main, control_id=ID_WIZNEXT))

    pane(main, ids["IDC_projname"], "the project pane")
    leave_seed_project(main, ids, base_path + "-seed")
    # The tree pane reloads a folder that changes, so the seed drops out before the shot.
    shutil.rmtree(base_path + "-seed")
    time.sleep(3)
    set_text(find(main, control_id=ids["IDC_projname"]), PROJECT)
    set_text(find(main, control_id=ids["IDC_projpath"]), base_path)
    shots.take(main, "02_project_name")
    click(find(main, control_id=ID_WIZNEXT))

    pane(main, ids["IDC_URL"], "the URL pane")
    kept = url_page(main, ids)
    if kept != ("", "", 0):
        cache = os.path.join(base_path, PROJECT, "hts-cache")
        found = {n: open(os.path.join(cache, n), errors="replace").read()[:400]
                 for n in (os.listdir(cache) if os.path.isdir(cache) else [])
                 if n.endswith(".ini")}
        raise RuntimeError(f"the new project kept the seed project's URL page: {kept!r}"
                           f" (its hts-cache holds {found!r})")
    set_text(find(main, control_id=ids["IDC_URL"]), url)
    browser_login_button(main, ids)
    shots.take(main, "03_project_setup")
    insert_url_box(main, pid, ids, shots)

    options(main, pid, ids, shots)

    click(find(main, control_id=ID_WIZNEXT))
    pane(main, ids["IDC_select_start"], "the ready-to-start pane")
    shots.take(main, "15_ready_to_start")

    started = time.monotonic()
    click(find(main, control_id=ID_WIZFINISH))
    inforun = pane(main, ids["IDC_inforun"], "the progress pane", timeout=60)
    time.sleep(6)  # let the counters fill, or the shot is a screen of zeros
    shots.take(main, "16_mirror_progress")
    warmed_up(main, ids)
    # Framed on the pane's own controls, read from the live layout: the panel is what the
    # website shows, and a crop box written down here would go stale when the layout moves.
    shots.animate(main, win32gui.GetParent(inforun), "16_mirror_progress_panel",
                  lambda: find(main, control_id=ids["IDC_infoend"]))

    pane(main, ids["IDC_infoend"], "the finished pane", timeout=420)
    print(f"  the mirror ran {time.monotonic() - started:.0f}s; the sequence has to fit in it")
    time.sleep(1)
    shots.take(main, "17_mirror_finished")


def diagnose(pid, outdir):
    """On failure, shoot and dump every window the app has open: which one it is stuck
    on, and what is on it, is the whole diagnosis."""
    print("--- diagnostics ---")
    for hwnd in top_level_windows(pid):
        print(f"  {hwnd:#x} {win32gui.GetClassName(hwnd)!r} {win32gui.GetWindowText(hwnd)!r}")
        try:
            capture(hwnd, os.path.join(outdir, f"diag_{hwnd:#x}.png"))
        except Exception as e:
            print(f"    capture failed: {e}")
        for child, cid, cls, text in controls(hwnd):
            if win32gui.IsWindowVisible(child) and (text or cls != "Static"):
                print(f"    id={cid} {cls!r} {text[:50]!r}")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--exe", required=True)
    ap.add_argument("--out", default="shots")
    ap.add_argument("--resource-h", default=os.path.join("WinHTTrack", "resource.h"))
    ap.add_argument("--site-host", default="127.0.0.1",
                    help="name the crawled site answers to; must resolve to 127.0.0.1")
    ap.add_argument("--site-port", type=int, default=8099,
                    help="port to serve it on (0 picks a free one)")
    ap.add_argument("--base-path", default=r"C:\shots-mirror")
    ap.add_argument("--language", default="English",
                    help="lang/ basename as the combo lists it, so Francais rather than French")
    ap.add_argument("--dark", action="store_true",
                    help="pass --dark, which is only dark where the system asks apps for it")
    args = ap.parse_args()

    ids = resource_ids(args.resource_h)
    os.makedirs(args.out, exist_ok=True)
    # An existing mirror finishes from cache in no time, which turns the progress shot
    # into a second copy of the finished screen.
    shutil.rmtree(args.base_path, ignore_errors=True)
    shutil.rmtree(args.base_path + "-seed", ignore_errors=True)
    _, site_url = serve(args.site_host, args.site_port)

    shots = Shots(args.out)
    exe = os.path.abspath(args.exe)
    proc = subprocess.Popen([exe] + (["--dark"] if args.dark else []),
                            cwd=os.path.dirname(exe))
    try:
        run(proc.pid, ids, shots, site_url, args.base_path, args.language)
    except Exception as e:
        print(f"FAILED: {e}")
        diagnose(proc.pid, args.out)
        return 1
    finally:
        subprocess.run(["taskkill", "/T", "/F", "/PID", str(proc.pid)],
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)

    print(f"\n{len(shots.taken)} screens captured in {args.out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
