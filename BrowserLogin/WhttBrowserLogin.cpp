/* ------------------------------------------------------------ */
/*
HTTrack Website Copier, Offline Browser for Windows and Unix
Copyright (C) 2026 Xavier Roche and other contributors

SPDX-License-Identifier: GPL-3.0-or-later

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program. If not, see <http://www.gnu.org/licenses/>.

Ethical use: we kindly ask that you NOT use this software to harvest email
addresses or to collect any other private information about people. Doing so
would dishonor our work and waste the many hours we have spent on it.

Please visit our Website: http://www.httrack.com
*/


/* ------------------------------------------------------------ */
/* File: WinHTTrack subroutines:                                */
/*       WhttBrowserLogin.dll, the browser login API on WebView2 */
/* Author: Xavier Roche                                         */
/* ------------------------------------------------------------ */

/* The browser login API of htsbrowserlogin.h, on WebView2. Everything but close() runs on
   one thread, the GUI thread: the first one that opens a window or reads a profile. */

#define NOMINMAX
#include <windows.h>
#include <objbase.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include <wrl.h>

/* WebView2LoaderStatic.lib defines what this declares, and vcpkg.json beside this file
   says why the static loader is the one we link. */
#include <WebView2.h>
#include <WebView2EnvironmentOptions.h>

#include "htsbrowserlogin.h"
#include "memory-folder.h"
#include "pending-delete.h"
#include "site-of.h"
#ifdef HTS_BROWSER_LOGIN_TEST
#include "htsbrowserlogin_test.h"
#endif

using Microsoft::WRL::Callback;
using Microsoft::WRL::ComPtr;
using Microsoft::WRL::Make;

/* The trace events, named here so a shipped build compiles without the test header. */
enum {
  BL_EV_OPEN = 0,
  BL_EV_NAV_START = 1,
  BL_EV_NAV_DONE = 2,
  BL_EV_COOKIE = 3,
  BL_EV_CLEAR = 4,
  BL_EV_CLOSE = 5,
  BL_EV_PROFILE_CREATED = 6,
  BL_EV_PROFILE_DESTROYED = 7,
  BL_EV_RENDERER_CRASH = 8
};
#ifdef HTS_BROWSER_LOGIN_TEST
static_assert(BL_EV_RENDERER_CRASH == HTS_BL_EV_RENDERER_CRASH && BL_EV_CLOSE == HTS_BL_EV_CLOSE,
              "trace events moved");
#endif

typedef void(HTS_BL_CALL *bl_trace_fn)(void *ctx, hts_browser_login_id id, int32_t event,
                                       const char *url, int32_t status, const char *detail);

#ifndef WM_DPICHANGED
#define WM_DPICHANGED 0x02E0
#endif
#define BL_WM_WORK (WM_APP + 1)
#define BL_WM_CLOSEQ (WM_APP + 2)
#define BL_TIMER 1
#define BL_TEXTS 8

#define BL_ID_ADDRESS 100
#define BL_ID_GO 101
#define BL_ID_DONE 102
#define BL_ID_CLEAR 103
#define BL_ID_HELP 104
#define BL_ID_STATUS 105

static const wchar_t BL_FRAME_CLASS[] = L"WhttBrowserLoginWindow";
static const wchar_t BL_HUB_CLASS[] = L"WhttBrowserLoginHub";
static const wchar_t BL_POPUP_CLASS[] = L"WhttBrowserLoginPopup";
static const wchar_t BL_OLDPROC[] = L"WhttBrowserLoginProc";

/* The window classes belong to this DLL, not to whoever loaded it. */
extern "C" IMAGE_DOS_HEADER __ImageBase;
#define BL_INSTANCE ((HINSTANCE) &__ImageBase)

static const char *const englishText[BL_TEXTS] = {
  "Log in with a browser",
  "Go",
  "Done",
  "Clear login",
  "Help",
  "The connection is not secure:",
  "The page stopped working. Reload it, or press Done.",
  ""
};

/* ------------------------------------------------------------ */
/* State                                                        */
/* ------------------------------------------------------------ */

struct BlCookie {
  std::string name, value, domain, path;
  int32_t secure = 0, httpOnly = 0, hostOnly = 0, sameSite = HTS_BL_SAMESITE_UNKNOWN;
  int64_t expires = -1;
};

/* Keeps an ended session's view open until its wipe completes: closing it drops the completion. */
struct WipeView {
  ComPtr<ICoreWebView2Controller> controller;
  bool done = false;
  ~WipeView() {
    if (controller)
      controller->Close();
  }
};

/* A window a page opened with window.open(). */
struct Popup {
  hts_browser_login_id session = 0;
  HWND frame = NULL;
  HWND owner = NULL; /* the login window or another popup */
  ComPtr<ICoreWebView2Controller> controller;
  ComPtr<ICoreWebView2> webview;
  bool shown = false; /* its first page loaded, from an http or https address */
  bool webStarted = false; /* an http or https load started, so no more blank pages */
  std::map<UINT64, std::string> opening; /* navigation id -> the site it is loading */
  UINT64 committed = 0; /* the last allowed navigation that put a new page in it */
};

struct Session {
  hts_browser_login_id id = 0;
  /* The request, copied. */
  int32_t mode = HTS_BL_PROFILE_KEEP;
  HWND parent = NULL;
  std::string url, profile;
  int32_t width = 0, height = 0;
  std::string texts[BL_TEXTS];
  void *ctx = NULL;
  hts_browser_login_event_fn onOpen = NULL, onHelp = NULL;
  hts_browser_login_clear_fn onClear = NULL;
  hts_browser_login_page_fn onPage = NULL;
  hts_browser_login_info_fn onInfo = NULL;
  hts_browser_login_cookie_fn onCookie = NULL;
  hts_browser_login_finished_fn onFinished = NULL;

  /* The test configuration this session was opened under. */
  std::string userAgentOverride, automation, donePrefix;

  std::wstring folder;  /* the environment's user data folder */
  std::wstring memName; /* MEMORY: the WebView2 profile name */
  std::string key;      /* which profile, for Clear, forget() and the wipe lock */

  HWND frame = NULL, address = NULL, go = NULL, help = NULL, clear = NULL, done = NULL,
       status = NULL;
  std::vector<HWND> tabOrder;
  HFONT font = NULL;
  int dpi = 96;
  bool placing = false; /* sizeFrame() is moving it, so WM_DPICHANGED must not */
  ComPtr<ICoreWebView2Controller> controller;
  ComPtr<ICoreWebView2> webview;

  enum { Open, Ending, Finishing } state = Open;
  int32_t result = HTS_BL_RESULT_NONE;
  bool browserStarting = false;
  bool wantCookies = false; /* the end is a harvest */
  bool waitBrowser = false; /* harvest asked before the browser was ready */
  bool waitWipe = false;    /* harvest asked during a wipe of this profile */
  bool ready = false;       /* the end sequence may run */
  ULONGLONG deadline = 0;
  bool openDelivered = false;
  uint64_t wipe = 0;        /* the lock Clear holds until its wipe starts */
  std::weak_ptr<WipeView> wipeView; /* set while a wipe runs in this session's view */
  bool freshPending = false; /* FRESH: its own wipe has not completed yet */
  std::wstring heldNav;     /* Go pressed during a wipe of this profile */
  std::deque<std::function<void()> > hostCalls; /* callbacks waiting for the host loop */

  std::string userAgent, finalUrl, windowSize, statusText;
  std::string lastSource; /* the page shown, for a final-url the dead browser cannot give */
  std::vector<std::string> pages;
  std::map<UINT64, std::string> opening;
  std::vector<BlCookie> cookies;
  std::vector<std::shared_ptr<Popup> > popups; /* oldest first */
};

struct Env {
  std::wstring folder;
  std::string label;
  bool memory = false; /* a MEMORY profile's keeper traces its own creation */
  ComPtr<ICoreWebView2Environment> env;
  bool creating = false;
  int pins = 0;
  std::vector<std::function<void(ICoreWebView2Environment *)> > waiters;
};

/* MEMORY: the hidden controller that keeps an InPrivate profile's data alive. */
struct Keeper {
  std::wstring name, folder;
  std::string label;
  ComPtr<ICoreWebView2Controller> controller;
  ComPtr<ICoreWebView2> webview;
  bool creating = false;
  std::vector<std::function<void(bool)> > waiters;
};

struct TestConfig {
  bool forceAbsent = false;
  bl_trace_fn trace = NULL;
  void *traceCtx = NULL;
  int32_t width = 0, height = 0;
  std::string acceptLanguage, userAgent, automation, donePrefix;
};

static DWORD g_thread = 0;
static HWND volatile g_hub = NULL;
static bool g_workPosted = false;
static std::vector<ComPtr<ICoreWebView2Controller> > g_wipedViews; /* closed by doWork */
static int g_inCallback = 0;
static int g_inTrace = 0;
static int g_inApi = 0;
static bool g_pumping = false;
static bool g_quitSeen = false;
static int g_quitCode = 0;
static uint64_t g_nextId = 0;
static unsigned g_memoryGen = 0; /* skips MEMORY browser folders still waiting for deletion */
static TestConfig g_cfg;

static std::map<uint64_t, std::shared_ptr<Session> > g_sessions;
static std::map<std::wstring, std::shared_ptr<Env> > g_envs;
/* MEMORY environments dropped while their browser runs: its exit frees the folder. */
static std::vector<std::shared_ptr<Env> > g_retired;
static std::map<std::wstring, std::shared_ptr<Keeper> > g_keepers;
static std::map<std::string, uint64_t> g_wiping; /* profile key -> the wipe holding it */
/* FRESH wipes waiting for the one running on their profile. */
static std::map<std::string, std::deque<std::function<void()> > > g_wipeQueue;
static uint64_t g_nextWipe = 0;
static std::set<std::string> g_forgetting;
static std::map<std::wstring, std::wstring> g_deferred; /* lower-case key -> folder */
static std::set<std::wstring> g_forgotHere; /* deferred by this process's own forget() */
static std::map<HWND, int> g_parents;

/* run(): the session it waits for, and its result once on_finished has returned. */
static hts_browser_login_id g_runId = 0;
static bool g_runDone = false;
static int32_t g_runResult = HTS_BL_RESULT_NONE;

/* close() is the one call from any thread. */
static SRWLOCK g_queueLock = SRWLOCK_INIT;
static std::vector<std::pair<uint64_t, int32_t> > g_closeQueue;

struct CallbackScope {
  CallbackScope() { g_inCallback++; }
  ~CallbackScope() { g_inCallback--; }
};

struct ApiScope {
  ApiScope() { g_inApi++; }
  ~ApiScope() { g_inApi--; }
};

/* ------------------------------------------------------------ */
/* Small helpers                                                */
/* ------------------------------------------------------------ */

static std::string utf8Of(LPCWSTR w) {
  if (w == NULL || *w == L'\0')
    return std::string();

  const int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, NULL, 0, NULL, NULL);
  if (n <= 1)
    return std::string();

  std::string out((size_t) (n - 1), '\0');
  if (WideCharToMultiByte(CP_UTF8, 0, w, -1, &out[0], n, NULL, NULL) <= 0)
    out.clear();
  return out;
}

static std::wstring wideOf(const std::string &utf8) {
  if (utf8.empty())
    return std::wstring();

  const int n = MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), -1, NULL, 0);
  if (n <= 1)
    return std::wstring();

  std::wstring out((size_t) (n - 1), L'\0');
  if (MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), -1, &out[0], n) <= 0)
    out.clear();
  return out;
}

static std::string takeString(LPWSTR owned) {
  const std::string out = utf8Of(owned);

  if (owned != NULL)
    CoTaskMemFree(owned);
  return out;
}

static std::string strOf(const char *s) {
  return s != NULL ? std::string(s) : std::string();
}

static void keepSite(Session *s, const std::string &site) {
  for (size_t i = 0; i < s->pages.size(); i++) {
    if (s->pages[i] == site)
      return;
  }
  if (!site.empty())
    s->pages.push_back(site);
}

static std::shared_ptr<Session> findSession(hts_browser_login_id id) {
  const auto it = g_sessions.find(id);
  return it == g_sessions.end() ? std::shared_ptr<Session>() : it->second;
}

/* Closes P and the popups it opened, each controller before its window. */
static void closePopup(Session *s, std::shared_ptr<Popup> p) {
  /* A popup's own popups are newer, so they sit after it. */
  for (size_t i = s->popups.size(); i-- > 0;) {
    if (s->popups[i]->owner == p->frame)
      closePopup(s, s->popups[i]);
  }

  const auto it = std::find(s->popups.begin(), s->popups.end(), p);

  if (it != s->popups.end())
    s->popups.erase(it);
  if (p->controller)
    p->controller->Close();
  p->controller.Reset();
  p->webview.Reset();
  if (p->frame != NULL)
    DestroyWindow(p->frame);
}

static void closeAllPopups(Session *s) {
  while (!s->popups.empty())
    closePopup(s, s->popups.back());
}

static bool wrongThread(void) {
  return g_thread != 0 && g_thread != GetCurrentThreadId();
}

static void trace(hts_browser_login_id id, int32_t event, const std::string &url,
                  int32_t status, const std::string &detail) {
  if (g_cfg.trace == NULL)
    return;
  CallbackScope scope;
  g_inTrace++;
  g_cfg.trace(g_cfg.traceCtx, id, event, url.empty() ? NULL : url.c_str(), status,
              detail.empty() ? NULL : detail.c_str());
  g_inTrace--;
}

/* A WebView2 completion can outlive any session or call, so the DLL never unloads once used. */
static void pinModule(void) {
  HMODULE self = NULL;

  GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                     (LPCWSTR) &pinModule, &self);
}

static std::wstring lowerKey(const std::wstring &path) {
  std::wstring key = path;

  if (!key.empty())
    CharLowerBuffW(&key[0], (DWORD) key.size());
  return key;
}

static std::wstring fullPath(const std::wstring &path) {
  wchar_t buf[MAX_PATH * 4];
  const DWORD n = GetFullPathNameW(path.c_str(), MAX_PATH * 4, buf, NULL);
  std::wstring out = n > 0 && n < MAX_PATH * 4 ? std::wstring(buf, n) : path;

  while (out.size() > 3 && (out.back() == L'\\' || out.back() == L'/'))
    out.pop_back();
  return out;
}

/* Our folder under LOCALAPPDATA, or empty. */
static std::wstring ownRoot(void) {
  wchar_t base[MAX_PATH];

  if (FAILED(SHGetFolderPathW(NULL, CSIDL_LOCAL_APPDATA, NULL, SHGFP_TYPE_CURRENT, base)))
    return std::wstring();
  return std::wstring(base) + L"\\HTTrack\\browser-login";
}

static bool folderExists(const std::wstring &path) {
  const DWORD attr = GetFileAttributesW(path.c_str());
  return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

/* A silent recursive delete that never descends a reparse point, whose target is outside
   the folder. Returns true once the folder is gone. */
static bool removeTree(const std::wstring &dir) {
  WIN32_FIND_DATAW found;
  const HANDLE walk = FindFirstFileW((dir + L"\\*").c_str(), &found);

  if (walk != INVALID_HANDLE_VALUE) {
    do {
      if (wcscmp(found.cFileName, L".") == 0 || wcscmp(found.cFileName, L"..") == 0)
        continue;

      const std::wstring here = dir + L"\\" + found.cFileName;

      if ((found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
          && !(found.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT))
        removeTree(here);
      else if (found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
        RemoveDirectoryW(here.c_str());
      else {
        SetFileAttributesW(here.c_str(), FILE_ATTRIBUTE_NORMAL);
        DeleteFileW(here.c_str());
      }
    } while (FindNextFileW(walk, &found));
    FindClose(walk);
  }
  RemoveDirectoryW(dir.c_str());
  return GetFileAttributesW(dir.c_str()) == INVALID_FILE_ATTRIBUTES;
}

/* A WebView2 profile name the host's MEMORY name maps to: the runtime takes only a short
   ASCII set, and a hash keeps distinct names distinct. */
static std::wstring memoryProfileName(const std::string &name) {
  uint64_t h = 1469598103934665603ULL;
  wchar_t out[24];

  for (size_t i = 0; i < name.size(); i++) {
    h ^= (unsigned char) name[i];
    h *= 1099511628211ULL;
  }
  swprintf_s(out, L"bl%016llx", (unsigned long long) h);
  return out;
}

/* Where PROFILE lives: the environment folder, the MEMORY name and the profile's key.
   False when there is no LOCALAPPDATA to put our own folders in. */
static bool resolveProfile(const char *profile, int32_t mode, std::wstring *folder,
                           std::wstring *memName, std::string *key) {
  const std::string given = strOf(profile);

  memName->clear();
  if (mode == HTS_BL_PROFILE_MEMORY) {
    const std::wstring root = ownRoot();
    wchar_t pid[32];

    if (root.empty())
      return false;
    for (;;) {
      if (g_memoryGen == 0)
        swprintf_s(pid, L"\\memory-%lu", (unsigned long) GetCurrentProcessId());
      else
        swprintf_s(pid, L"\\memory-%lu-%u", (unsigned long) GetCurrentProcessId(), g_memoryGen);
      *folder = root + pid;
      /* That folder holds no login data, so no MEMORY profile waits for its deletion. */
      if (g_deferred.count(lowerKey(*folder)) == 0)
        break;
      g_memoryGen++;
    }
    *memName = memoryProfileName(given.empty() ? "default" : given);
    *key = "M:" + (given.empty() ? std::string("default") : given);
    return true;
  }
  if (given.empty()) {
    const std::wstring root = ownRoot();

    if (root.empty())
      return false;
    *folder = root + L"\\default";
  } else
    *folder = fullPath(wideOf(given));
  *key = "F:" + utf8Of(lowerKey(*folder).c_str());
  return true;
}

static bool modeOk(int32_t mode) {
  return mode == HTS_BL_PROFILE_KEEP || mode == HTS_BL_PROFILE_FRESH
         || mode == HTS_BL_PROFILE_MEMORY;
}

/* ------------------------------------------------------------ */
/* Folders forget() could not delete                            */
/* ------------------------------------------------------------ */

static std::wstring pendingFile(void) {
  const std::wstring root = ownRoot();
  return root.empty() ? root : root + L"\\pending-delete.txt";
}

/* Leaves the mark in FOLDER that lets a later load delete it. */
static void markForDelete(const std::wstring &folder) {
  const HANDLE h = CreateFileW((folder + L"\\" WHTT_DELETE_MARK).c_str(), GENERIC_WRITE, 0, NULL,
                               CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);

  if (h != INVALID_HANDLE_VALUE)
    CloseHandle(h);
}

static bool hasDeleteMark(const std::wstring &dir) {
  const DWORD attr = GetFileAttributesW((dir + L"\\" WHTT_DELETE_MARK).c_str());
  return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

static bool isReparse(const std::wstring &dir) {
  const DWORD attr = GetFileAttributesW(dir.c_str());
  return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
}

static void savePending(void) {
  const std::wstring file = pendingFile();

  if (file.empty())
    return;
  if (g_deferred.empty()) {
    DeleteFileW(file.c_str());
    return;
  }
  SHCreateDirectoryExW(NULL, ownRoot().c_str(), NULL);

  FILE *f = NULL;

  if (_wfopen_s(&f, file.c_str(), L"wb") != 0 || f == NULL)
    return;
  for (const auto &d : g_deferred) {
    const std::string line = utf8Of(d.second.c_str()) + "\n";
    fwrite(line.data(), 1, line.size(), f);
  }
  fclose(f);
}

/* Runs once per load, before any call is served: retries every folder an earlier
   forget() left and marked, and sweeps the MEMORY browser folders of dead processes. */
static void processPending(void) {
  const std::wstring file = pendingFile();
  FILE *f = NULL;

  if (file.empty())
    return;
  if (_wfopen_s(&f, file.c_str(), L"rb") == 0 && f != NULL) {
    std::string all;
    char buf[4096];
    size_t n;

    while ((n = fread(buf, 1, sizeof(buf), f)) > 0)
      all.append(buf, n);
    fclose(f);

    size_t start = 0;

    while (start < all.size()) {
      size_t end = all.find('\n', start);
      if (end == std::string::npos)
        end = all.size();

      const std::wstring dir = wideOf(all.substr(start, end - start));

      if (!pendingMayDelete(dir, ownRoot(), hasDeleteMark(dir), isReparse(dir))) {
        /* The host's trace is not set yet at load, so this is the only log there is. */
        if (!dir.empty())
          OutputDebugStringW((L"WhttBrowserLogin: not deleting queued folder " + dir + L"\n")
                               .c_str());
      } else if (!removeTree(dir)) {
        markForDelete(dir);
        g_deferred[lowerKey(dir)] = dir;
      }
      start = end + 1;
    }
    savePending();
  }

  WIN32_FIND_DATAW found;
  const std::wstring root = ownRoot();
  const HANDLE walk = FindFirstFileW((root + L"\\memory-*").c_str(), &found);

  if (walk == INVALID_HANDLE_VALUE)
    return;
  do {
    const unsigned long pid = memoryFolderPid(found.cFileName);

    if (!(found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
        || (found.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) || pid == 0
        || pid == GetCurrentProcessId())
      continue;

    const HANDLE live = OpenProcess(SYNCHRONIZE, FALSE, (DWORD) pid);

    if (live != NULL) {
      CloseHandle(live);
      continue;
    }
    if (GetLastError() == ERROR_ACCESS_DENIED)
      continue;
    removeTree(root + L"\\" + found.cFileName);
  } while (FindNextFileW(walk, &found));
  FindClose(walk);
}

/* Is FOLDER waiting for a delete? Retries it first, so a folder the browser has since let
   go of is free again. */
static bool stillDeferred(const std::wstring &folder) {
  const auto it = g_deferred.find(lowerKey(folder));

  if (it == g_deferred.end())
    return false;
  if (!removeTree(it->second)) {
    markForDelete(it->second);
    return true;
  }
  g_deferred.erase(it);
  savePending();
  return false;
}

/* ------------------------------------------------------------ */
/* The hub: posted work, timers and the hidden controllers      */
/* ------------------------------------------------------------ */

static void doWork(void);
static void drainCloseQueue(void);
static void checkDeadlines(void);

static LRESULT CALLBACK hubProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
  switch (message) {
  case BL_WM_WORK:
    g_workPosted = false;
    doWork();
    return 0;
  case BL_WM_CLOSEQ:
    drainCloseQueue();
    return 0;
  case WM_TIMER:
    if (wparam == BL_TIMER) {
      drainCloseQueue();
      checkDeadlines();
      return 0;
    }
    break;
  }
  return DefWindowProcW(window, message, wparam, lparam);
}

static LRESULT CALLBACK frameProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam);
static LRESULT CALLBACK popupProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam);

static bool registerClasses(void) {
  WNDCLASSEXW cls, existing;

  existing.cbSize = sizeof(existing);
  if (!GetClassInfoExW(BL_INSTANCE, BL_FRAME_CLASS, &existing)) {
    memset(&cls, 0, sizeof(cls));
    cls.cbSize = sizeof(cls);
    cls.lpfnWndProc = frameProc;
    cls.hInstance = BL_INSTANCE;
    cls.hCursor = LoadCursorW(NULL, IDC_ARROW);
    cls.hbrBackground = (HBRUSH) (COLOR_BTNFACE + 1);
    cls.lpszClassName = BL_FRAME_CLASS;
    if (!RegisterClassExW(&cls))
      return false;
  }
  if (!GetClassInfoExW(BL_INSTANCE, BL_HUB_CLASS, &existing)) {
    memset(&cls, 0, sizeof(cls));
    cls.cbSize = sizeof(cls);
    cls.lpfnWndProc = hubProc;
    cls.hInstance = BL_INSTANCE;
    cls.lpszClassName = BL_HUB_CLASS;
    if (!RegisterClassExW(&cls))
      return false;
  }
  if (!GetClassInfoExW(BL_INSTANCE, BL_POPUP_CLASS, &existing)) {
    memset(&cls, 0, sizeof(cls));
    cls.cbSize = sizeof(cls);
    cls.lpfnWndProc = popupProc;
    cls.hInstance = BL_INSTANCE;
    cls.hCursor = LoadCursorW(NULL, IDC_ARROW);
    cls.hbrBackground = (HBRUSH) (COLOR_WINDOW + 1);
    cls.lpszClassName = BL_POPUP_CLASS;
    if (!RegisterClassExW(&cls))
      return false;
  }
  return true;
}

/* Binds the GUI thread and makes the hub, a hidden window rather than a message-only one,
   because it also hosts the controllers nobody sees. */
static bool ensureHub(void) {
  if (g_hub != NULL)
    return true;
  if (!registerClasses())
    return false;

  const HWND hub = CreateWindowExW(WS_EX_TOOLWINDOW, BL_HUB_CLASS, L"", WS_POPUP, 0, 0, 64, 64,
                                   NULL, NULL, BL_INSTANCE, NULL);

  if (hub == NULL)
    return false;
  pinModule();
  g_thread = GetCurrentThreadId();
  SetTimer(hub, BL_TIMER, 100, NULL);
  InterlockedExchangePointer((PVOID volatile *) &g_hub, hub);
  return true;
}

static void kick(void) {
  if (!g_workPosted && g_hub != NULL)
    g_workPosted = PostMessageW(g_hub, BL_WM_WORK, 0, 0) != 0;
}

/* Our own STA, which an MFC host already has: S_FALSE is the usual answer. The reference
   is kept for the life of the process, because the browser objects need it. */
static bool apartmentOk(void) {
  static DWORD initialized = 0;

  if (initialized == GetCurrentThreadId())
    return true;

  const HRESULT hr = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);

  if (hr == RPC_E_CHANGED_MODE)
    return false;
  if (SUCCEEDED(hr))
    initialized = GetCurrentThreadId();
  return SUCCEEDED(hr);
}

/* Pumps the host loop once, and waits at most WAIT_MS for more. A WM_QUIT is kept and
   posted again when the pumping call returns. */
static void pumpOnce(DWORD waitMs) {
  MSG message;

  while (PeekMessageW(&message, NULL, 0, 0, PM_REMOVE)) {
    if (message.message == WM_QUIT) {
      g_quitSeen = true;
      g_quitCode = (int) message.wParam;
      continue;
    }
    TranslateMessage(&message);
    DispatchMessageW(&message);
  }
  MsgWaitForMultipleObjectsEx(0, NULL, waitMs, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
}

static void endPump(void) {
  g_pumping = false;
  if (g_quitSeen) {
    g_quitSeen = false;
    PostQuitMessage(g_quitCode);
  }
}

/* ------------------------------------------------------------ */
/* Environments and MEMORY keepers                              */
/* ------------------------------------------------------------ */

static std::shared_ptr<Env> envFor(const std::wstring &folder) {
  const auto it = g_envs.find(lowerKey(folder));
  return it == g_envs.end() ? std::shared_ptr<Env>() : it->second;
}

/* Is a wipe running in E, whose folder is LOWER? Its environment must outlive it. */
static bool wipeRunningIn(const Env *e, const std::wstring &lower) {
  if (!e->memory)
    return g_wiping.count("F:" + utf8Of(lower.c_str())) != 0;
  for (const auto &w : g_wiping) {
    if (w.first.compare(0, 2, "M:") == 0)
      return true;
  }
  return false;
}

/* Drops IT from g_envs. A MEMORY environment is kept until its browser exits, which is
   when its folder can be deleted. */
static std::map<std::wstring, std::shared_ptr<Env> >::iterator dropEnv(
  std::map<std::wstring, std::shared_ptr<Env> >::iterator it) {
  if (it->second->memory && it->second->env)
    g_retired.push_back(it->second);
  return g_envs.erase(it);
}

static void dropEnv(const std::wstring &lower) {
  const auto it = g_envs.find(lower);

  if (it != g_envs.end())
    dropEnv(it);
}

/* Deletes the MEMORY browser FOLDER unless this process still uses it. A failure is left to
   the next load's sweep. */
static void removeIdleMemoryFolder(const std::wstring &folder) {
  const std::wstring lower = lowerKey(folder);

  if (g_envs.count(lower) != 0)
    return;
  for (const auto &k : g_keepers) {
    if (lowerKey(k.second->folder) == lower)
      return;
  }
  for (const auto &s : g_sessions) {
    if (lowerKey(s.second->folder) == lower)
      return;
  }
  for (const auto &r : g_retired) {
    if (lowerKey(r->folder) == lower)
      return;
  }
  /* removeTree() would delete a junction's target. */
  const DWORD attr = GetFileAttributesW(folder.c_str());

  if (attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_REPARSE_POINT))
    return;
  if (removeTree(folder) && g_deferred.erase(lower) != 0)
    savePending();
}

/* Drops every environment no session, keeper or read still uses, so the browser exits and
   lets go of the folder. */
static void releaseUnusedEnvs(void) {
  for (auto it = g_envs.begin(); it != g_envs.end();) {
    const std::shared_ptr<Env> e = it->second;
    bool used = e->creating || e->pins > 0;

    for (const auto &s : g_sessions) {
      if (lowerKey(s.second->folder) == it->first)
        used = true;
    }
    if (!g_keepers.empty() && lowerKey(e->folder).find(L"\\memory-") != std::wstring::npos)
      used = true;
    if (wipeRunningIn(e.get(), it->first))
      used = true;
    if (used)
      ++it;
    else
      it = dropEnv(it);
  }
}

static void wipesDied(const std::string &key, bool memory);

/* E's browser exited: a wipe whose session already closed hears it only here. */
static void watchEnv(const std::shared_ptr<Env> &e, const std::wstring &key) {
  ComPtr<ICoreWebView2Environment5> env5;
  EventRegistrationToken token;
  const std::weak_ptr<Env> weak = e;

  if (FAILED(e->env.As(&env5)))
    return;
  env5->add_BrowserProcessExited(
    Callback<ICoreWebView2BrowserProcessExitedEventHandler>(
      [weak, key](ICoreWebView2Environment *, ICoreWebView2BrowserProcessExitedEventArgs *)
        -> HRESULT {
        const std::shared_ptr<Env> dead = weak.lock();
        const auto it = g_envs.find(key);

        if (!dead)
          return S_OK;

        const auto retired = std::find(g_retired.begin(), g_retired.end(), dead);

        if (retired != g_retired.end()) {
          g_retired.erase(retired);
          removeIdleMemoryFolder(dead->folder);
          return S_OK;
        }
        /* A replaced environment's exit says nothing about the new browser's wipes. */
        if (it == g_envs.end() || it->second != dead)
          return S_OK;
        g_envs.erase(it);
        wipesDied("F:" + utf8Of(key.c_str()), dead->memory);
        releaseUnusedEnvs();
        if (dead->memory)
          removeIdleMemoryFolder(dead->folder);
        return S_OK;
      })
      .Get(),
    &token);
}

/* Calls DONE with the environment of FOLDER, or with NULL when it would not start. DONE
   may run before this returns. Returns false when the start failed at once, and then DONE
   never runs. */
static bool withEnv(const std::wstring &folder, const std::string &label, bool memory,
                    std::function<void(ICoreWebView2Environment *)> done) {
  const std::wstring key = lowerKey(folder);
  std::shared_ptr<Env> &slot = g_envs[key];

  if (!slot) {
    slot = std::make_shared<Env>();
    slot->folder = folder;
    slot->label = label;
    slot->memory = memory;
  }

  const std::shared_ptr<Env> e = slot;

  if (e->env) {
    done(e->env.Get());
    return true;
  }
  e->waiters.push_back(done);
  if (e->creating)
    return true;
  SHCreateDirectoryExW(NULL, folder.c_str(), NULL);
  /* The runtime never answers on a folder it cannot use, such as a path that is a file. */
  if (!folderExists(folder)) {
    e->waiters.clear();
    g_envs.erase(key);
    return false;
  }
  e->creating = true;

  const auto options = Make<CoreWebView2EnvironmentOptions>();

  if (options && !g_cfg.acceptLanguage.empty()) {
    /* put_Language sends only the base tag ("fr" for fr-FR), so add the full one. */
    const wchar_t *const var = L"WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS";
    std::wstring args(GetEnvironmentVariableW(var, NULL, 0), L'\0');

    if (!args.empty()) {
      args.resize(GetEnvironmentVariableW(var, &args[0], (DWORD) args.size()));
      args += L" ";
    }

    args += L"--accept-lang=" + wideOf(g_cfg.acceptLanguage);
    options->put_Language(wideOf(g_cfg.acceptLanguage).c_str());
    options->put_AdditionalBrowserArguments(args.c_str());
  }

  const HRESULT hr = CreateCoreWebView2EnvironmentWithOptions(
    NULL, folder.c_str(), options.Get(),
    Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
      [e, key](HRESULT made, ICoreWebView2Environment *environment) -> HRESULT {
        e->creating = false;
        if (SUCCEEDED(made) && environment != NULL) {
          e->env = environment;
          watchEnv(e, key);
          if (!e->memory)
            trace(0, BL_EV_PROFILE_CREATED, std::string(), 0, e->label);
        }

        std::vector<std::function<void(ICoreWebView2Environment *)> > waiters;

        waiters.swap(e->waiters);
        for (size_t i = 0; i < waiters.size(); i++)
          waiters[i](e->env.Get());
        if (!e->env) {
          const auto it = g_envs.find(key);
          if (it != g_envs.end() && it->second == e)
            g_envs.erase(it);
        }
        releaseUnusedEnvs();
        return S_OK;
      })
      .Get());

  if (FAILED(hr)) {
    e->creating = false;
    e->waiters.clear();
    g_envs.erase(key);
    return false;
  }
  return true;
}

/* K's browser died: the next open() of its profile starts a new keeper and browser. */
static void dropKeeper(const std::shared_ptr<Keeper> &k) {
  const auto it = g_keepers.find(k->name);

  if (it != g_keepers.end() && it->second == k)
    g_keepers.erase(it);

  const auto env = g_envs.find(lowerKey(k->folder));

  if (env != g_envs.end() && !env->second->creating)
    dropEnv(env);
  else if (env == g_envs.end())
    removeIdleMemoryFolder(k->folder); /* its browser exit came first */
}

/* Calls DONE once the MEMORY profile NAME has its keeper, true when it does. */
static void withKeeper(ICoreWebView2Environment *environment, const std::wstring &folder,
                       const std::wstring &name, const std::string &label,
                       std::function<void(bool)> done) {
  std::shared_ptr<Keeper> &slot = g_keepers[name];

  if (!slot) {
    slot = std::make_shared<Keeper>();
    slot->name = name;
    slot->folder = folder;
    slot->label = label;
  }

  const std::shared_ptr<Keeper> k = slot;

  if (k->webview) {
    done(true);
    return;
  }
  k->waiters.push_back(done);
  if (k->creating)
    return;
  k->creating = true;

  ComPtr<ICoreWebView2Environment10> env10;
  ComPtr<ICoreWebView2ControllerOptions> options;
  const auto finish = [k, name](bool ok) {
    std::vector<std::function<void(bool)> > waiters;

    k->creating = false;
    waiters.swap(k->waiters);
    if (!ok) {
      const auto it = g_keepers.find(name);
      if (it != g_keepers.end() && it->second == k)
        g_keepers.erase(it);
    }
    for (size_t i = 0; i < waiters.size(); i++)
      waiters[i](ok);
  };

  if (environment == NULL || FAILED(environment->QueryInterface(IID_PPV_ARGS(&env10)))
      || FAILED(env10->CreateCoreWebView2ControllerOptions(&options)) || !options
      || FAILED(options->put_ProfileName(name.c_str()))
      || FAILED(options->put_IsInPrivateModeEnabled(TRUE))) {
    finish(false);
    return;
  }

  const HRESULT hr = env10->CreateCoreWebView2ControllerWithOptions(
    g_hub, options.Get(),
    Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
      [k, finish](HRESULT made, ICoreWebView2Controller *controller) -> HRESULT {
        ComPtr<ICoreWebView2> webview;

        if (SUCCEEDED(made) && controller != NULL
            && SUCCEEDED(controller->get_CoreWebView2(&webview)) && webview) {
          EventRegistrationToken token;

          k->controller = controller;
          k->webview = webview;
          controller->put_IsVisible(FALSE);
          const std::weak_ptr<Keeper> weak = k;

          webview->add_ProcessFailed(
            Callback<ICoreWebView2ProcessFailedEventHandler>(
              [weak](ICoreWebView2 *, ICoreWebView2ProcessFailedEventArgs *args) -> HRESULT {
                COREWEBVIEW2_PROCESS_FAILED_KIND kind =
                  COREWEBVIEW2_PROCESS_FAILED_KIND_RENDER_PROCESS_EXITED;
                const std::shared_ptr<Keeper> dead = weak.lock();

                if (dead && SUCCEEDED(args->get_ProcessFailedKind(&kind))
                    && kind == COREWEBVIEW2_PROCESS_FAILED_KIND_BROWSER_PROCESS_EXITED) {
                  dropKeeper(dead);
                  wipesDied(std::string(), true);
                }
                return S_OK;
              })
              .Get(),
            &token);
          trace(0, BL_EV_PROFILE_CREATED, std::string(), 0, k->label);
          finish(true);
        } else {
          if (controller != NULL)
            controller->Close();
          finish(false);
        }
        return S_OK;
      })
      .Get());

  if (FAILED(hr))
    finish(false);
}

static ComPtr<ICoreWebView2CookieManager> cookieJar(ICoreWebView2 *webview) {
  ComPtr<ICoreWebView2_2> webview2;
  ComPtr<ICoreWebView2CookieManager> jar;

  if (webview == NULL || FAILED(webview->QueryInterface(IID_PPV_ARGS(&webview2)))
      || FAILED(webview2->get_CookieManager(&jar)))
    jar.Reset();
  return jar;
}

static void readCookies(ICoreWebView2CookieList *list, std::vector<BlCookie> *out) {
  UINT count = 0;

  if (list == NULL || FAILED(list->get_Count(&count)))
    return;
  for (UINT i = 0; i < count; i++) {
    ComPtr<ICoreWebView2Cookie> cookie;
    BlCookie one;
    LPWSTR text = NULL;
    BOOL flag = FALSE;
    double expires = 0.0;
    COREWEBVIEW2_COOKIE_SAME_SITE_KIND same = COREWEBVIEW2_COOKIE_SAME_SITE_KIND_LAX;

    if (FAILED(list->GetValueAtIndex(i, &cookie)) || !cookie)
      continue;
    if (SUCCEEDED(cookie->get_Name(&text)))
      one.name = takeString(text);
    if (SUCCEEDED(cookie->get_Value(&text)))
      one.value = takeString(text);
    if (SUCCEEDED(cookie->get_Domain(&text)))
      one.domain = takeString(text);
    if (SUCCEEDED(cookie->get_Path(&text)))
      one.path = takeString(text);
    one.secure = SUCCEEDED(cookie->get_IsSecure(&flag)) && flag ? 1 : 0;
    one.httpOnly = SUCCEEDED(cookie->get_IsHttpOnly(&flag)) && flag ? 1 : 0;
    /* Chromium spells a domain cookie with its leading dot. */
    one.hostOnly = one.domain.empty() || one.domain[0] != '.' ? 1 : 0;
    if (SUCCEEDED(cookie->get_IsSession(&flag)) && flag)
      one.expires = -1;
    else if (SUCCEEDED(cookie->get_Expires(&expires)) && expires > 0)
      one.expires = (int64_t) expires;
    if (SUCCEEDED(cookie->get_SameSite(&same))) {
      one.sameSite = same == COREWEBVIEW2_COOKIE_SAME_SITE_KIND_NONE     ? HTS_BL_SAMESITE_NONE
                     : same == COREWEBVIEW2_COOKIE_SAME_SITE_KIND_LAX    ? HTS_BL_SAMESITE_LAX
                     : same == COREWEBVIEW2_COOKIE_SAME_SITE_KIND_STRICT ? HTS_BL_SAMESITE_STRICT
                                                                         : HTS_BL_SAMESITE_UNKNOWN;
    }
    out->push_back(one);
  }
}

static hts_browser_login_cookie cookieView(const BlCookie &c) {
  hts_browser_login_cookie out;

  memset(&out, 0, sizeof(out));
  out.size = (uint32_t) sizeof(out);
  out.secure = c.secure;
  out.expires = c.expires;
  out.name = c.name.c_str();
  out.value = c.value.c_str();
  out.domain = c.domain.c_str();
  out.path = c.path.c_str();
  out.http_only = c.httpOnly;
  out.host_only = c.hostOnly;
  out.same_site = c.sameSite;
  return out;
}

/* ------------------------------------------------------------ */
/* Session end                                                  */
/* ------------------------------------------------------------ */

static int scaled(const Session *s, int px) {
  return MulDiv(px, s->dpi, 96);
}

/* The DPI the system font metrics are given at. */
static int systemDpi(void) {
  const HDC screen = GetDC(NULL);
  const int dpi = screen != NULL ? GetDeviceCaps(screen, LOGPIXELSY) : 96;

  if (screen != NULL)
    ReleaseDC(NULL, screen);
  return dpi > 0 ? dpi : 96;
}

/* The DPI that sizes mean logical pixels against: the system's before Windows 10. */
static int windowDpi(HWND window) {
  typedef UINT(WINAPI * dpi_fn)(HWND);
  static const dpi_fn forWindow =
    (dpi_fn) (void *) GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetDpiForWindow");
  const UINT dpi = forWindow != NULL && window != NULL ? forWindow(window) : 0;

  return dpi > 0 ? (int) dpi : systemDpi();
}

/* Where the web view starts, below our controls and the status line when it shows. */
static int viewTop(const Session *s) {
  const int pad = scaled(s, 6);
  const int row = scaled(s, 24);
  int top = pad + row + pad;

  if (s->status != NULL && (GetWindowLongW(s->status, GWL_STYLE) & WS_VISIBLE) != 0)
    top += row + pad;
  return top;
}

static bool isHarvest(int32_t result) {
  return result == HTS_BL_RESULT_DONE_BUTTON || result == HTS_BL_RESULT_DONE_WINDOW
         || result == HTS_BL_RESULT_DONE_HOST;
}

static void markReady(Session *s) {
  s->ready = true;
  kick();
}

static void startHarvest(const std::shared_ptr<Session> &s) {
  const ComPtr<ICoreWebView2CookieManager> jar = cookieJar(s->webview.Get());
  const hts_browser_login_id id = s->id;

  if (!jar) {
    s->result = HTS_BL_RESULT_BROWSER_GONE;
    markReady(s.get());
    return;
  }
  /* No URI, so this takes the whole profile: a login that crosses two hosts leaves the
     cookie that matters on the host nobody asked about. */
  const HRESULT hr = jar->GetCookies(
    NULL, Callback<ICoreWebView2GetCookiesCompletedHandler>(
            [id](HRESULT got, ICoreWebView2CookieList *list) -> HRESULT {
              const std::shared_ptr<Session> s = findSession(id);

              if (!s || s->state != Session::Ending || s->ready)
                return S_OK;
              if (FAILED(got))
                s->result = HTS_BL_RESULT_BROWSER_GONE;
              else {
                readCookies(list, &s->cookies);
                for (size_t i = 0; i < s->cookies.size(); i++)
                  trace(id, BL_EV_COOKIE, std::string(), 0, s->cookies[i].name);
              }
              markReady(s.get());
              return S_OK;
            })
            .Get());

  if (FAILED(hr)) {
    s->result = HTS_BL_RESULT_BROWSER_GONE;
    markReady(s.get());
  }
}

/* Takes KEY's wipe lock and returns its token, or 0 when another wipe holds it. */
static uint64_t lockWipe(const std::string &key) {
  if (g_wiping.count(key) != 0)
    return 0;
  g_wiping[key] = ++g_nextWipe;
  return g_nextWipe;
}

/* Releases KEY's wipe lock if TOKEN still holds it. */
static bool dropWipe(const std::string &key, uint64_t token) {
  const auto it = g_wiping.find(key);

  if (token == 0 || it == g_wiping.end() || it->second != token)
    return false;
  g_wiping.erase(it);
  return true;
}

static void resumeHarvests(const std::string &key);

/* A wipe of KEY ended: Go presses held during it load now. */
static void releaseHeldNav(const std::string &key) {
  for (const auto &it : g_sessions) {
    Session *s = it.second.get();

    if (s->key == key && s->state == Session::Open && s->webview && !s->freshPending
        && !s->heldNav.empty()) {
      s->webview->Navigate(s->heldNav.c_str());
      s->heldNav.clear();
    }
  }
}

/* KEY's lock is free: a queued FRESH wipe takes it first, and only then do held Go presses
   load and waiting harvests start. */
static void wipeEnded(const std::string &key) {
  while (g_wiping.count(key) == 0) {
    const auto q = g_wipeQueue.find(key);

    if (q == g_wipeQueue.end())
      break;

    const std::function<void()> next = q->second.front();

    q->second.pop_front();
    if (q->second.empty())
      g_wipeQueue.erase(q);
    next();
  }
  if (g_wiping.count(key) != 0)
    return;
  releaseHeldNav(key);
  resumeHarvests(key);
}

static void unlockWipe(const std::string &key, uint64_t token) {
  if (dropWipe(key, token))
    wipeEnded(key);
}

/* A browser died, so no wipe in it will complete: KEY's, or every MEMORY profile's. */
static void wipesDied(const std::string &key, bool memory) {
  std::vector<std::string> dead;

  for (const auto &w : g_wiping) {
    if (memory ? w.first.compare(0, 2, "M:") == 0 : w.first == key)
      dead.push_back(w.first);
  }
  for (size_t i = 0; i < dead.size(); i++) {
    g_wiping.erase(dead[i]);
    wipeEnded(dead[i]);
  }
}

static bool harvestRunningOn(const std::string &key) {
  for (const auto &it : g_sessions) {
    const Session *s = it.second.get();
    if (s->key == key && s->state == Session::Ending && s->wantCookies && !s->ready)
      return true;
  }
  return false;
}

/* A wipe of KEY ended: the harvests that waited for it start now. */
static void resumeHarvests(const std::string &key) {
  std::vector<std::shared_ptr<Session> > waiting;

  for (const auto &it : g_sessions) {
    if (it.second->key == key && it.second->waitWipe)
      waiting.push_back(it.second);
  }
  for (size_t i = 0; i < waiting.size(); i++) {
    waiting[i]->waitWipe = false;
    if (waiting[i]->state == Session::Ending && !waiting[i]->ready)
      startHarvest(waiting[i]);
  }
}

/* Starts the end of a session. Its window hides at once, the cookies come next for a
   harvest, and the end sequence runs from the hub once they are in. */
static void requestEnd(const std::shared_ptr<Session> &s, int32_t result) {
  const bool wantCookies = isHarvest(result);

  if (s->state != Session::Open)
    return;
  s->state = Session::Ending;
  s->result = result;
  s->wantCookies = wantCookies;

  RECT rc;

  if (s->frame != NULL && GetClientRect(s->frame, &rc)) {
    const int dpi = windowDpi(s->frame);
    const int top = viewTop(s.get());
    char size[64];

    snprintf(size, sizeof(size), "%dx%d", MulDiv(rc.right, 96, dpi),
             MulDiv(rc.bottom > top ? rc.bottom - top : 0, 96, dpi));
    s->windowSize = size;
  }
  if (s->webview) {
    LPWSTR here = NULL;
    if (SUCCEEDED(s->webview->get_Source(&here)))
      s->finalUrl = takeString(here);
  }
  if (s->finalUrl.empty())
    s->finalUrl = s->lastSource;
  if (s->frame != NULL)
    ShowWindow(s->frame, SW_HIDE);
  for (size_t i = 0; i < s->popups.size(); i++) {
    if (s->popups[i]->frame != NULL)
      ShowWindow(s->popups[i]->frame, SW_HIDE);
  }
  if (!wantCookies) {
    markReady(s.get());
    return;
  }
  s->deadline = GetTickCount64() + HTS_BL_HARVEST_MAX_MS;
  if (!s->webview) {
    if (s->browserStarting)
      s->waitBrowser = true;
    else
      markReady(s.get());
    return;
  }
  if (g_wiping.count(s->key) != 0) {
    s->waitWipe = true;
    return;
  }
  startHarvest(s);
}

/* The browser behind S will never answer. */
static void browserGone(const std::shared_ptr<Session> &s, int32_t result) {
  s->browserStarting = false;
  if (s->state == Session::Open) {
    requestEnd(s, result);
    return;
  }
  if (s->state == Session::Ending && !s->ready) {
    s->result = result;
    s->cookies.clear();
    s->waitBrowser = s->waitWipe = false;
    markReady(s.get());
  }
}

static bool foreignDialogOn(HWND parent);

static void releaseParent(HWND parent) {
  if (parent == NULL)
    return;

  const auto it = g_parents.find(parent);

  if (it == g_parents.end() || --it->second > 0)
    return;
  g_parents.erase(it);
  /* A host dialog on the parent enables it itself when it closes. */
  if (IsWindow(parent) && !foreignDialogOn(parent)) {
    EnableWindow(parent, TRUE);
    SetActiveWindow(parent);
  }
}

/* Runs at most MOST of S's queued host calls, as callbacks. */
static void deliverHostCalls(const std::shared_ptr<Session> &s, size_t most = (size_t) -1) {
  CallbackScope scope;

  for (; most > 0 && !s->hostCalls.empty(); most--) {
    const std::function<void()> call = s->hostCalls.front();
    s->hostCalls.pop_front();
    call();
  }
}

/* The end sequence: the window goes, the parent comes back, then on_page, on_info,
   on_cookie and on_finished, with no pumping between them. */
static void finishSession(const std::shared_ptr<Session> &s) {
  const hts_browser_login_id id = s->id;
  /* DestroyWindow() and EnableWindow() send to the host's window procedure, and a pumping
     call made from there must answer BUSY too. */
  CallbackScope whole;

  s->state = Session::Finishing;
  closeAllPopups(s.get());
  /* Close the controller before its host window, as Microsoft's sample does. */
  if (s->controller) {
    const std::shared_ptr<WipeView> view = s->wipeView.lock();

    if (view && !view->done && g_hub != NULL && SUCCEEDED(s->controller->put_IsVisible(FALSE))
        && SUCCEEDED(s->controller->put_ParentWindow(g_hub))) {
      /* A live page could set a cookie again after the wipe. */
      if (s->webview) {
        s->webview->Stop();
        s->webview->Navigate(L"about:blank");
      }
      view->controller = s->controller;
    } else
      s->controller->Close();
    s->controller.Reset();
  }
  s->webview.Reset();
  if (s->frame != NULL)
    DestroyWindow(s->frame);
  s->frame = NULL;
  if (s->font != NULL) {
    DeleteObject(s->font);
    s->font = NULL;
  }
  releaseParent(s->parent);
  /* A wipe already running releases its own lock when it completes. */
  unlockWipe(s->key, s->wipe);

  deliverHostCalls(s);
  for (size_t i = 0; s->onPage != NULL && i < s->pages.size(); i++) {
    if (!s->onPage(s->ctx, s->pages[i].c_str()))
      break;
  }
  if (s->onInfo != NULL) {
    /* A session that ends before its browser starts still owes the agent it was given. */
    const std::string &agent = s->userAgent.empty() ? s->userAgentOverride : s->userAgent;

    if (s->result != HTS_BL_RESULT_BROWSER_GONE || !agent.empty())
      s->onInfo(s->ctx, "user-agent", agent.c_str());
    std::string landed = s->finalUrl.empty() ? s->lastSource : s->finalUrl;

    /* about:blank is no page, so report the requested address ("" if none). */
    if (landed.empty() || landed == "about:blank")
      landed = s->url;
    s->onInfo(s->ctx, "final-url", landed.c_str());
    if (!s->windowSize.empty())
      s->onInfo(s->ctx, "window-size", s->windowSize.c_str());
  }
  if (s->onCookie != NULL && isHarvest(s->result)) {
    for (size_t i = 0; i < s->cookies.size(); i++) {
      const hts_browser_login_cookie one = cookieView(s->cookies[i]);
      if (!s->onCookie(s->ctx, &one))
        break;
    }
  }
  trace(id, BL_EV_CLOSE, std::string(), s->result, std::string());
  g_sessions.erase(id);
  s->onFinished(s->ctx, id, s->result);
  if (id == g_runId) {
    g_runDone = true;
    g_runResult = s->result;
  }
  releaseUnusedEnvs();
}

static void doWork(void) {
  /* A host that broke the rules and runs a modal loop in a callback waits for the timer. */
  if (g_inCallback > 0)
    return;

  std::vector<ComPtr<ICoreWebView2Controller> > wiped;

  wiped.swap(g_wipedViews);
  for (size_t i = 0; i < wiped.size(); i++)
    wiped[i]->Close();

  std::vector<hts_browser_login_id> ids;

  for (const auto &it : g_sessions)
    ids.push_back(it.first);
  for (size_t i = 0; i < ids.size(); i++) {
    std::shared_ptr<Session> s = findSession(ids[i]);

    if (!s)
      continue;
    deliverHostCalls(s);
    s = findSession(ids[i]);
    if (s && s->state == Session::Ending && s->ready)
      finishSession(s);
  }
}

static void drainCloseQueue(void) {
  std::vector<std::pair<uint64_t, int32_t> > queue;

  AcquireSRWLockExclusive(&g_queueLock);
  queue.swap(g_closeQueue);
  ReleaseSRWLockExclusive(&g_queueLock);
  for (size_t i = 0; i < queue.size(); i++) {
    const std::shared_ptr<Session> s = findSession(queue[i].first);

    if (!s)
      continue;
    if (queue[i].second == HTS_BL_CLOSE_HARVEST)
      requestEnd(s, HTS_BL_RESULT_DONE_HOST);
    else if (queue[i].second == HTS_BL_CLOSE_DISCARD)
      requestEnd(s, HTS_BL_RESULT_DISCARDED);
    else
      requestEnd(s, HTS_BL_RESULT_BAD_REQUEST); /* ends it without a harvest */
  }
}

static void checkDeadlines(void) {
  const ULONGLONG now = GetTickCount64();
  bool pending = false;

  for (const auto &it : g_sessions) {
    Session *s = it.second.get();

    if (s->state == Session::Ending && !s->ready && s->deadline != 0 && now >= s->deadline) {
      s->result = HTS_BL_RESULT_BROWSER_GONE;
      s->cookies.clear();
      s->waitBrowser = s->waitWipe = false;
      s->ready = true;
    }
    if (!s->hostCalls.empty() || (s->state == Session::Ending && s->ready))
      pending = true;
  }
  if (pending || !g_wipedViews.empty())
    kick();
}

/* ------------------------------------------------------------ */
/* The window                                                   */
/* ------------------------------------------------------------ */

static const std::string &textOf(const Session *s, int index) {
  return s->texts[index];
}

static void applyFont(Session *s);

static void layoutWindow(Session *s) {
  RECT rc;

  if (s->frame == NULL || !GetClientRect(s->frame, &rc))
    return;

  const int pad = scaled(s, 6);
  const int row = scaled(s, 24);
  const int button = scaled(s, 72);
  const int width = rc.right - rc.left;
  int x = width - pad - button;
  HWND right[] = {s->done, s->clear, s->help, s->go};

  for (size_t i = 0; i < sizeof(right) / sizeof(right[0]); i++) {
    if (right[i] == NULL)
      continue;
    MoveWindow(right[i], x, pad, button, row, TRUE);
    x -= pad + button;
  }
  if (x + button - pad > 0)
    MoveWindow(s->address, pad, pad, x + button - pad, row, TRUE);

  const int top = viewTop(s);

  if (s->status != NULL && (GetWindowLongW(s->status, GWL_STYLE) & WS_VISIBLE) != 0)
    MoveWindow(s->status, pad, pad + row + pad, width - 2 * pad, row, TRUE);
  if (s->controller) {
    RECT view = rc;

    view.top = top > view.bottom ? view.bottom : top;
    s->controller->put_Bounds(view);
  }
}

static void setStatus(Session *s, const std::string &text) {
  s->statusText = text;
  if (s->status == NULL)
    return;
  SetWindowTextW(s->status, wideOf(text).c_str());

  const int topBefore = viewTop(s);
  RECT frame;

  ShowWindow(s->status, text.empty() ? SW_HIDE : SW_SHOW);

  const int grow = viewTop(s) - topBefore;

  /* Grow the frame by the status row, so the web view keeps the height the host gave it. */
  if (s->frame != NULL && grow != 0 && !IsZoomed(s->frame) && !IsIconic(s->frame)
      && GetWindowRect(s->frame, &frame)) {
    s->placing = true;
    SetWindowPos(s->frame, NULL, 0, 0, frame.right - frame.left, frame.bottom - frame.top + grow,
                 SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    s->placing = false;
  }
  layoutWindow(s);
}

static void navigateFromAddress(Session *s) {
  wchar_t typed[2048];

  if (!s->webview || s->state != Session::Open
      || GetWindowTextW(s->address, typed, 2048) == 0)
    return;

  std::wstring uri(typed);

  /* Navigate() refuses a bare host, which is most of what anyone types. */
  if (uri.find(L":/") == std::wstring::npos)
    uri = L"http://" + uri;
  /* A page loaded during a FRESH wipe would keep what the wipe was meant to drop. */
  if (g_wiping.count(s->key) != 0 || s->freshPending)
    s->heldNav = uri;
  else
    s->webview->Navigate(uri.c_str());
}

static void pushHostCall(const std::shared_ptr<Session> &s, std::function<void()> call) {
  s->hostCalls.push_back(call);
  kick();
}

static void pushInfo(const std::shared_ptr<Session> &s, const char *key,
                     const std::string &value) {
  const hts_browser_login_id id = s->id;
  const std::string k = key;

  pushHostCall(s, [id, k, value]() {
    const std::shared_ptr<Session> s = findSession(id);
    if (s && s->onInfo != NULL)
      s->onInfo(s->ctx, k.c_str(), value.c_str());
  });
}

/* Wipes S's profile under the lock TOKEN holds on KEY, and releases it when done. */
static bool startWipe(const std::string &key, uint64_t token, const std::shared_ptr<Session> &s,
                      std::function<void(bool)> done) {
  ComPtr<ICoreWebView2_13> webview13;
  ComPtr<ICoreWebView2Profile> profile;
  ComPtr<ICoreWebView2Profile2> profile2;

  if (!s->webview || FAILED(s->webview.As(&webview13)) || FAILED(webview13->get_Profile(&profile))
      || !profile || FAILED(profile.As(&profile2)))
    return false;

  /* A live popup could set a cookie again after the wipe. */
  std::vector<std::shared_ptr<Session> > onKey;

  for (const auto &it : g_sessions) {
    if (it.second->key == key)
      onKey.push_back(it.second);
  }
  for (size_t i = 0; i < onKey.size(); i++)
    closeAllPopups(onKey[i].get());

  const std::shared_ptr<WipeView> view = std::make_shared<WipeView>();
  /* The profile is kept until the wipe completes, even if its session ends first. */
  const HRESULT hr = profile2->ClearBrowsingDataAll(
    Callback<ICoreWebView2ClearBrowsingDataCompletedHandler>(
      [key, token, done, profile2, view](HRESULT wiped) -> HRESULT {
        const bool held = dropWipe(key, token);

        view->done = true;
        if (view->controller) {
          g_wipedViews.push_back(view->controller);
          view->controller.Reset();
          kick();
        }
        done(SUCCEEDED(wiped));
        if (held)
          wipeEnded(key);
        releaseUnusedEnvs();
        return S_OK;
      })
      .Get());

  if (FAILED(hr))
    return false;
  s->wipeView = view;
  return true;
}

/* Clear: on_clear with the cookies, then the whole profile wiped, then every open session
   on it reloads signed out. One per profile at a time, and none during a harvest. */
static void clearLogin(const std::shared_ptr<Session> &s) {
  const std::string key = s->key;
  const hts_browser_login_id id = s->id;
  const ComPtr<ICoreWebView2CookieManager> jar = cookieJar(s->webview.Get());

  if (s->state != Session::Open || !jar || harvestRunningOn(key))
    return;

  /* Held from the click, so a second click while the cookies come in does nothing. */
  const uint64_t token = lockWipe(key);

  if (token == 0)
    return;
  s->wipe = token;

  const auto abandon = [key, token]() { unlockWipe(key, token); };
  const HRESULT hr = jar->GetCookies(
    NULL,
    Callback<ICoreWebView2GetCookiesCompletedHandler>(
      [id, key, token, abandon](HRESULT got, ICoreWebView2CookieList *list) -> HRESULT {
        const std::shared_ptr<Session> s = findSession(id);
        std::vector<BlCookie> held;

        if (!s || s->state != Session::Open || FAILED(got)) {
          abandon();
          return S_OK;
        }
        readCookies(list, &held);
        pushHostCall(s, [id, key, token, held, abandon]() {
          std::shared_ptr<Session> s = findSession(id);

          if (!s || s->state != Session::Open) {
            abandon();
            return;
          }
          if (s->onClear != NULL) {
            std::vector<hts_browser_login_cookie> views;
            std::vector<const hts_browser_login_cookie *> pointers;

            for (size_t i = 0; i < held.size(); i++)
              views.push_back(cookieView(held[i]));
            for (size_t i = 0; i < views.size(); i++)
              pointers.push_back(&views[i]);
            s->onClear(s->ctx, id, pointers.empty() ? NULL : &pointers[0], pointers.size());
          }
          s = findSession(id);
          if (!s || !s->webview
              || !startWipe(key, token, s, [id, key](bool) {
                   for (const auto &it : g_sessions) {
                     if (it.second->key == key && it.second->state == Session::Open
                         && it.second->webview && it.second->heldNav.empty())
                       it.second->webview->Reload();
                   }
                   if (findSession(id))
                     trace(id, BL_EV_CLEAR, std::string(), 0, std::string());
                 })) {
            abandon();
            return;
          }
          s->wipe = 0;
        });
        return S_OK;
      })
      .Get());

  if (FAILED(hr))
    abandon();
}

static void tabFrom(Session *s, HWND from, bool back) {
  const int n = (int) s->tabOrder.size();
  int at = -1;

  for (int i = 0; i < n; i++) {
    if (s->tabOrder[i] == from)
      at = i;
  }
  for (int step = 1; step <= n; step++) {
    const int next = back ? at - step : at + step;

    /* Off either end of our own controls is the page. */
    if ((next < 0 || next >= n) && s->controller) {
      s->controller->MoveFocus(back ? COREWEBVIEW2_MOVE_FOCUS_REASON_PREVIOUS
                                    : COREWEBVIEW2_MOVE_FOCUS_REASON_NEXT);
      return;
    }

    const HWND w = s->tabOrder[(next % n + n) % n];

    if (IsWindowEnabled(w) && IsWindowVisible(w)) {
      SetFocus(w);
      return;
    }
  }
}

/* Tab and Enter for our controls in any message loop, the host's included, because the
   frame is no dialog and the host's loop does not call IsDialogMessage() for it. */
static LRESULT CALLBACK controlProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
  const WNDPROC old = (WNDPROC) GetPropW(window, BL_OLDPROC);
  Session *const s = (Session *) GetWindowLongPtrW(GetParent(window), GWLP_USERDATA);

  if (old == NULL)
    return DefWindowProcW(window, message, wparam, lparam);
  if (message == WM_NCDESTROY) {
    SetWindowLongPtrW(window, GWLP_WNDPROC, (LONG_PTR) old);
    RemovePropW(window, BL_OLDPROC);
    return CallWindowProcW(old, window, message, wparam, lparam);
  }
  if (s != NULL && message == WM_KEYDOWN) {
    if (wparam == VK_TAB) {
      tabFrom(s, window, (GetKeyState(VK_SHIFT) & 0x8000) != 0);
      return 0;
    }
    /* Enter in the address bar is Go, never Done. */
    if (wparam == VK_RETURN) {
      if (window == s->address)
        navigateFromAddress(s);
      else
        SendMessageW(window, BM_CLICK, 0, 0);
      return 0;
    }
  }
  if (message == WM_CHAR && (wparam == '\t' || wparam == '\r'))
    return 0;
  return CallWindowProcW(old, window, message, wparam, lparam);
}

static HWND makeChild(Session *s, LPCWSTR cls, const std::string &text, DWORD style, int id) {
  const HWND child = CreateWindowExW(0, cls, wideOf(text).c_str(), WS_CHILD | style, 0, 0, 0, 0,
                                     s->frame, (HMENU) (INT_PTR) id, BL_INSTANCE, NULL);

  if (child == NULL)
    return NULL;
  if (s->font != NULL)
    SendMessageW(child, WM_SETFONT, (WPARAM) s->font, TRUE);
  if (id != BL_ID_STATUS) {
    SetPropW(child, BL_OLDPROC, (HANDLE) GetWindowLongPtrW(child, GWLP_WNDPROC));
    SetWindowLongPtrW(child, GWLP_WNDPROC, (LONG_PTR) controlProc);
    s->tabOrder.push_back(child);
  }
  return child;
}

static LRESULT CALLBACK frameProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
  Session *const raw = (Session *) GetWindowLongPtrW(window, GWLP_USERDATA);
  const std::shared_ptr<Session> s = raw != NULL ? findSession(raw->id) : std::shared_ptr<Session>();

  switch (message) {
  case WM_NCCREATE:
    SetWindowLongPtrW(window, GWLP_USERDATA,
                      (LONG_PTR) ((CREATESTRUCTW *) lparam)->lpCreateParams);
    break;
  case WM_SIZE:
    if (raw != NULL)
      layoutWindow(raw);
    return 0;
  case WM_DPICHANGED:
    if (raw != NULL) {
      const RECT *const to = (const RECT *) lparam;

      raw->dpi = HIWORD(wparam);
      applyFont(raw);
      if (!raw->placing)
        SetWindowPos(window, NULL, to->left, to->top, to->right - to->left,
                     to->bottom - to->top, SWP_NOZORDER | SWP_NOACTIVATE);
      layoutWindow(raw);
    }
    return 0;
  case WM_COMMAND:
    if (s && s->state == Session::Open) {
      switch (LOWORD(wparam)) {
      case BL_ID_DONE:
        requestEnd(s, HTS_BL_RESULT_DONE_BUTTON);
        return 0;
      case BL_ID_GO:
        navigateFromAddress(s.get());
        return 0;
      case BL_ID_CLEAR:
        clearLogin(s);
        return 0;
      case BL_ID_HELP: {
        const hts_browser_login_id id = s->id;
        pushHostCall(s, [id]() {
          const std::shared_ptr<Session> s = findSession(id);
          if (s && s->state == Session::Open && s->onHelp != NULL)
            s->onHelp(s->ctx, id);
        });
        return 0;
      }
      }
    }
    break;
  case WM_SETFOCUS:
    if (raw != NULL && raw->controller)
      raw->controller->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
    return 0;
  case WM_CLOSE:
    /* The close button harvests, like Done. */
    if (s)
      requestEnd(s, HTS_BL_RESULT_DONE_WINDOW);
    return 0;
  case WM_NCDESTROY:
    SetWindowLongPtrW(window, GWLP_USERDATA, 0);
    if (raw != NULL)
      raw->frame = NULL;
    break;
  }
  return DefWindowProcW(window, message, wparam, lparam);
}

static LRESULT CALLBACK popupProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
  Popup *const p = (Popup *) GetWindowLongPtrW(window, GWLP_USERDATA);

  switch (message) {
  case WM_NCCREATE:
    SetWindowLongPtrW(window, GWLP_USERDATA,
                      (LONG_PTR) ((CREATESTRUCTW *) lparam)->lpCreateParams);
    break;
  case WM_SIZE:
    if (p != NULL && p->controller) {
      RECT rc;
      if (GetClientRect(window, &rc))
        p->controller->put_Bounds(rc);
    }
    return 0;
  case WM_DPICHANGED: {
    const RECT *const to = (const RECT *) lparam;
    SetWindowPos(window, NULL, to->left, to->top, to->right - to->left, to->bottom - to->top,
                 SWP_NOZORDER | SWP_NOACTIVATE);
    return 0;
  }
  case WM_SETFOCUS:
    if (p != NULL && p->controller)
      p->controller->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
    return 0;
  case WM_CLOSE:
    /* Closes this popup but not the login. */
    if (p != NULL) {
      const std::shared_ptr<Session> s = findSession(p->session);

      for (size_t i = 0; s && i < s->popups.size(); i++) {
        if (s->popups[i].get() == p) {
          closePopup(s.get(), s->popups[i]);
          return 0;
        }
      }
    }
    DestroyWindow(window);
    return 0;
  case WM_NCDESTROY:
    SetWindowLongPtrW(window, GWLP_USERDATA, 0);
    if (p != NULL)
      p->frame = NULL;
    break;
  }
  return DefWindowProcW(window, message, wparam, lparam);
}

/* The work area of the monitor OWNER is on, or of the primary one. */
static bool workArea(HWND owner, RECT *area) {
  MONITORINFO info;
  const HMONITOR monitor = MonitorFromWindow(owner, MONITOR_DEFAULTTOPRIMARY);

  memset(&info, 0, sizeof(info));
  info.cbSize = sizeof(info);
  if (monitor == NULL || !GetMonitorInfoW(monitor, &info))
    return false;
  *area = info.rcWork;
  return true;
}

static void placeOnOwner(HWND owner, int width, int height, int *x, int *y) {
  RECT work, over;

  if (!workArea(owner, &work)) {
    *x = *y = CW_USEDEFAULT;
    return;
  }
  if (owner == NULL || !GetWindowRect(owner, &over))
    over = work;
  *x = over.left + ((over.right - over.left) - width) / 2;
  *y = over.top + ((over.bottom - over.top) - height) / 2;
  /* Within the owner's monitor, which can sit left of or above the primary one. */
  if (*x > work.right - width)
    *x = work.right - width;
  if (*y > work.bottom - height)
    *y = work.bottom - height;
  if (*x < work.left)
    *x = work.left;
  if (*y < work.top)
    *y = work.top;
}

/* Gives S's controls the message font at S's DPI. */
static void applyFont(Session *s) {
  NONCLIENTMETRICSW metrics;

  memset(&metrics, 0, sizeof(metrics));
  metrics.cbSize = sizeof(metrics);
  if (!SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(metrics), &metrics, 0))
    return;
  metrics.lfMessageFont.lfHeight = MulDiv(metrics.lfMessageFont.lfHeight, s->dpi, systemDpi());

  const HFONT font = CreateFontIndirectW(&metrics.lfMessageFont);
  const HWND controls[] = {s->address, s->go, s->help, s->clear, s->done, s->status};

  if (font == NULL)
    return;
  for (size_t i = 0; i < sizeof(controls) / sizeof(controls[0]); i++) {
    if (controls[i] != NULL)
      SendMessageW(controls[i], WM_SETFONT, (WPARAM) font, TRUE);
  }
  if (s->font != NULL)
    DeleteObject(s->font);
  s->font = font;
}

/* Sizes S's frame so its web view gets VIEWW x VIEWH logical pixels, centred on the owner.
   CLAMP keeps it within the owner's work area. */
static void sizeFrame(Session *s, int viewW, int viewH, bool clamp) {
  /* The move can land on a monitor with another DPI, which takes a second measure. */
  for (int pass = 0; pass < 2; pass++) {
    RECT outer, inner, work;
    int x, y;

    if (!GetWindowRect(s->frame, &outer) || !GetClientRect(s->frame, &inner))
      return;

    const int dpi = windowDpi(s->frame);

    if (dpi != s->dpi) {
      s->dpi = dpi;
      applyFont(s);
    }

    int width = MulDiv(viewW, dpi, 96) + (outer.right - outer.left) - inner.right;
    int height = MulDiv(viewH, dpi, 96) + viewTop(s) + (outer.bottom - outer.top) - inner.bottom;

    if (clamp && workArea(s->parent, &work)) {
      if (width > work.right - work.left)
        width = work.right - work.left;
      if (height > work.bottom - work.top)
        height = work.bottom - work.top;
    }
    placeOnOwner(s->parent, width, height, &x, &y);
    s->placing = true;
    SetWindowPos(s->frame, NULL, x, y, width, height,
                 SWP_NOZORDER | SWP_NOACTIVATE | (x == CW_USEDEFAULT ? SWP_NOMOVE : 0));
    s->placing = false;
    if (windowDpi(s->frame) == dpi)
      return;
  }
}

static bool createFrame(Session *s) {
  s->frame = CreateWindowExW(0, BL_FRAME_CLASS, wideOf(textOf(s, HTS_BL_TEXT_TITLE)).c_str(),
                             WS_OVERLAPPEDWINDOW, 0, 0, 640, 480, s->parent, NULL,
                             BL_INSTANCE, s);
  if (s->frame == NULL)
    return false;
  s->dpi = windowDpi(s->frame);
  applyFont(s);
  s->address = makeChild(s, L"EDIT", s->url, WS_VISIBLE | WS_TABSTOP | WS_BORDER | ES_AUTOHSCROLL,
                         BL_ID_ADDRESS);
  s->go = makeChild(s, L"BUTTON", textOf(s, HTS_BL_TEXT_GO), WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                    BL_ID_GO);
  if (s->onHelp != NULL)
    s->help = makeChild(s, L"BUTTON", textOf(s, HTS_BL_TEXT_HELP),
                        WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON, BL_ID_HELP);
  s->clear = makeChild(s, L"BUTTON", textOf(s, HTS_BL_TEXT_CLEAR),
                       WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON, BL_ID_CLEAR);
  s->done = makeChild(s, L"BUTTON", textOf(s, HTS_BL_TEXT_DONE),
                      WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON, BL_ID_DONE);
  s->status = makeChild(s, L"STATIC", std::string(), SS_LEFTNOWORDWRAP | SS_NOPREFIX,
                        BL_ID_STATUS);
  setStatus(s, textOf(s, HTS_BL_TEXT_MESSAGE));
  if (g_cfg.width > 0 && g_cfg.height > 0)
    sizeFrame(s, g_cfg.width, g_cfg.height, false);
  else
    sizeFrame(s, s->width > 0 ? s->width : 1024, s->height > 0 ? s->height : 700, true);
  layoutWindow(s);
  ShowWindow(s->frame, SW_SHOW);
  UpdateWindow(s->frame);
  return true;
}

struct ForeignCheck {
  HWND parent;
  bool found;
};

static BOOL CALLBACK foreignProc(HWND window, LPARAM lparam) {
  ForeignCheck *const check = (ForeignCheck *) lparam;
  wchar_t cls[64];

  if (GetWindow(window, GW_OWNER) != check->parent || !IsWindowVisible(window)
      || !IsWindowEnabled(window) || GetClassNameW(window, cls, 64) == 0
      || wcscmp(cls, BL_FRAME_CLASS) == 0)
    return TRUE;

  const LONG_PTR style = GetWindowLongPtrW(window, GWL_STYLE);
  const LONG_PTR ex = GetWindowLongPtrW(window, GWL_EXSTYLE);

  /* A tool palette or tooltip never disables its owner, so it must not keep it disabled. */
  if ((ex & (WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE)) != 0)
    return TRUE;
  if (wcscmp(cls, L"#32770") != 0 && (style & WS_CAPTION) != WS_CAPTION
      && (ex & WS_EX_DLGMODALFRAME) == 0)
    return TRUE;
  check->found = true;
  return FALSE;
}

/* Is a dialog we do not own, a host's, open on PARENT? */
static bool foreignDialogOn(HWND parent) {
  ForeignCheck check = {parent, false};

  EnumThreadWindows(GetWindowThreadProcessId(parent, NULL), foreignProc, (LPARAM) &check);
  return check.found;
}

/* ------------------------------------------------------------ */
/* The browser in a session's window                            */
/* ------------------------------------------------------------ */

static bool isCertError(COREWEBVIEW2_WEB_ERROR_STATUS status, const char **reason) {
  switch (status) {
  case COREWEBVIEW2_WEB_ERROR_STATUS_CERTIFICATE_COMMON_NAME_IS_INCORRECT:
    *reason = "CERTIFICATE_COMMON_NAME_IS_INCORRECT";
    return true;
  case COREWEBVIEW2_WEB_ERROR_STATUS_CERTIFICATE_EXPIRED:
    *reason = "CERTIFICATE_EXPIRED";
    return true;
  case COREWEBVIEW2_WEB_ERROR_STATUS_CLIENT_CERTIFICATE_CONTAINS_ERRORS:
    *reason = "CLIENT_CERTIFICATE_CONTAINS_ERRORS";
    return true;
  case COREWEBVIEW2_WEB_ERROR_STATUS_CERTIFICATE_REVOKED:
    *reason = "CERTIFICATE_REVOKED";
    return true;
  case COREWEBVIEW2_WEB_ERROR_STATUS_CERTIFICATE_IS_INVALID:
    *reason = "CERTIFICATE_IS_INVALID";
    return true;
  default:
    return false;
  }
}

static void navigateStart(const std::shared_ptr<Session> &s) {
  if (s->state == Session::Open && s->webview && !s->url.empty())
    s->webview->Navigate(wideOf(s->url).c_str());
}

/* The window only signs in: it saves no download, grants no permission and lets no
   certificate error through. A cancelled certificate error is reported to session ID. */
static void refuseExtras(ICoreWebView2 *webview, hts_browser_login_id id) {
  ComPtr<ICoreWebView2_4> webview4;
  ComPtr<ICoreWebView2_14> webview14;
  EventRegistrationToken token;

  if (SUCCEEDED(webview->QueryInterface(IID_PPV_ARGS(&webview4))))
    webview4->add_DownloadStarting(
      Callback<ICoreWebView2DownloadStartingEventHandler>(
        [](ICoreWebView2 *, ICoreWebView2DownloadStartingEventArgs *args) -> HRESULT {
          args->put_Cancel(TRUE);
          return S_OK;
        })
        .Get(),
      &token);
  webview->add_PermissionRequested(
    Callback<ICoreWebView2PermissionRequestedEventHandler>(
      [](ICoreWebView2 *, ICoreWebView2PermissionRequestedEventArgs *args) -> HRESULT {
        args->put_State(COREWEBVIEW2_PERMISSION_STATE_DENY);
        return S_OK;
      })
      .Get(),
    &token);
  if (SUCCEEDED(webview->QueryInterface(IID_PPV_ARGS(&webview14))))
    webview14->add_ServerCertificateErrorDetected(
      Callback<ICoreWebView2ServerCertificateErrorDetectedEventHandler>(
        [id](ICoreWebView2 *, ICoreWebView2ServerCertificateErrorDetectedEventArgs *args)
          -> HRESULT {
          const std::shared_ptr<Session> s = findSession(id);
          COREWEBVIEW2_WEB_ERROR_STATUS error = COREWEBVIEW2_WEB_ERROR_STATUS_UNKNOWN;
          LPWSTR uri = NULL;
          const char *reason = NULL;

          args->put_Action(COREWEBVIEW2_SERVER_CERTIFICATE_ERROR_ACTION_CANCEL);
          if (s && s->state == Session::Open && SUCCEEDED(args->get_ErrorStatus(&error))
              && isCertError(error, &reason) && SUCCEEDED(args->get_RequestUri(&uri))) {
            const std::string host = hostOf(siteOf(takeString(uri)));

            setStatus(s.get(), textOf(s.get(), HTS_BL_TEXT_TLS_ERROR) + " " + host + " " + reason);
            pushInfo(s, "tls-error", host + " " + reason);
          }
          return S_OK;
        })
        .Get(),
      &token);
}

static void watchNewWindow(hts_browser_login_id id, ICoreWebView2 *webview, HWND owner);

static void watchBrowser(const std::shared_ptr<Session> &s) {
  const hts_browser_login_id id = s->id;
  EventRegistrationToken token;

  refuseExtras(s->webview.Get(), id);
  s->controller->add_MoveFocusRequested(
    Callback<ICoreWebView2MoveFocusRequestedEventHandler>(
      [id](ICoreWebView2Controller *, ICoreWebView2MoveFocusRequestedEventArgs *args) -> HRESULT {
        const std::shared_ptr<Session> s = findSession(id);
        COREWEBVIEW2_MOVE_FOCUS_REASON reason = COREWEBVIEW2_MOVE_FOCUS_REASON_NEXT;

        if (!s || s->frame == NULL || s->tabOrder.empty() || FAILED(args->get_Reason(&reason))
            || (reason != COREWEBVIEW2_MOVE_FOCUS_REASON_NEXT
                && reason != COREWEBVIEW2_MOVE_FOCUS_REASON_PREVIOUS))
          return S_OK;
        args->put_Handled(TRUE);

        const HWND next = reason == COREWEBVIEW2_MOVE_FOCUS_REASON_PREVIOUS ? s->tabOrder.back()
                                                                            : s->tabOrder.front();
        SetFocus(IsWindowEnabled(next) ? next : s->frame);
        return S_OK;
      })
      .Get(),
    &token);
  s->webview->add_ProcessFailed(
    Callback<ICoreWebView2ProcessFailedEventHandler>(
      [id](ICoreWebView2 *, ICoreWebView2ProcessFailedEventArgs *args) -> HRESULT {
        const std::shared_ptr<Session> s = findSession(id);
        COREWEBVIEW2_PROCESS_FAILED_KIND kind = COREWEBVIEW2_PROCESS_FAILED_KIND_BROWSER_PROCESS_EXITED;

        if (!s || FAILED(args->get_ProcessFailedKind(&kind)))
          return S_OK;
        if (kind == COREWEBVIEW2_PROCESS_FAILED_KIND_BROWSER_PROCESS_EXITED) {
          /* The next open() on this folder starts a new browser. */
          const auto it = g_envs.find(lowerKey(s->folder));
          if (it != g_envs.end() && !it->second->creating)
            dropEnv(it);
          if (s->mode == HTS_BL_PROFILE_MEMORY)
            g_keepers.erase(s->memName);
          browserGone(s, HTS_BL_RESULT_BROWSER_GONE);
          wipesDied(s->key, s->mode == HTS_BL_PROFILE_MEMORY);
        } else if (kind == COREWEBVIEW2_PROCESS_FAILED_KIND_RENDER_PROCESS_EXITED
                   && s->state == Session::Open) {
          /* The window stays, and Done still harvests. */
          setStatus(s.get(), textOf(s.get(), HTS_BL_TEXT_CRASH));
          trace(id, BL_EV_RENDERER_CRASH, std::string(), 0, std::string());
          pushInfo(s, "renderer-crash", std::string());
        }
        return S_OK;
      })
      .Get(),
    &token);
  /* A site counts once it answered: a redirect hop did, and so did a page that loaded. */
  s->webview->add_NavigationStarting(
    Callback<ICoreWebView2NavigationStartingEventHandler>(
      [id](ICoreWebView2 *, ICoreWebView2NavigationStartingEventArgs *args) -> HRESULT {
        const std::shared_ptr<Session> s = findSession(id);
        UINT64 nav = 0;
        BOOL redirected = FALSE;
        LPWSTR uri = NULL;

        if (!s || FAILED(args->get_NavigationId(&nav)))
          return S_OK;
        if (SUCCEEDED(args->get_IsRedirected(&redirected)) && redirected)
          keepSite(s.get(), s->opening[nav]);

        const std::string target = SUCCEEDED(args->get_Uri(&uri)) ? takeString(uri) : std::string();

        s->opening[nav] = siteOf(target);
        trace(id, BL_EV_NAV_START, target, 0, std::string());
        return S_OK;
      })
      .Get(),
    &token);
  s->webview->add_NavigationCompleted(
    Callback<ICoreWebView2NavigationCompletedEventHandler>(
      [id](ICoreWebView2 *sender, ICoreWebView2NavigationCompletedEventArgs *args) -> HRESULT {
        const std::shared_ptr<Session> s = findSession(id);
        ComPtr<ICoreWebView2NavigationCompletedEventArgs2> withStatus;
        COREWEBVIEW2_WEB_ERROR_STATUS error = COREWEBVIEW2_WEB_ERROR_STATUS_UNKNOWN;
        UINT64 nav = 0;
        BOOL success = FALSE;
        int status = 0;
        LPWSTR source = NULL;
        const char *reason = NULL;

        if (!s || FAILED(args->get_NavigationId(&nav)))
          return S_OK;
        args->get_IsSuccess(&success);
        args->get_WebErrorStatus(&error);
        if (SUCCEEDED(args->QueryInterface(IID_PPV_ARGS(&withStatus))))
          withStatus->get_HttpStatusCode(&status);

        const std::string site = s->opening[nav];
        const std::string here = SUCCEEDED(sender->get_Source(&source)) ? takeString(source)
                                                                         : std::string();

        /* An HTTP error page still came from the site, so it counts. */
        if (success || status > 0)
          keepSite(s.get(), site);
        s->opening.erase(nav);
        trace(id, BL_EV_NAV_DONE, here, status > 0 ? status : -1, std::string());
        if (s->state != Session::Open)
          return S_OK;
        if (!success && isCertError(error, &reason)) {
          const std::string host = hostOf(site.empty() ? siteOf(here) : site);

          setStatus(s.get(), textOf(s.get(), HTS_BL_TEXT_TLS_ERROR) + " " + host + " " + reason);
          pushInfo(s, "tls-error", host + " " + reason);
        }
        if (!s->donePrefix.empty() && (success || status > 0)
            && here.compare(0, s->donePrefix.size(), s->donePrefix) == 0) {
          requestEnd(s, HTS_BL_RESULT_DONE_BUTTON);
          return S_OK;
        }
        if (!s->automation.empty())
          sender->ExecuteScript(wideOf(s->automation).c_str(),
                                Callback<ICoreWebView2ExecuteScriptCompletedHandler>(
                                  [](HRESULT, LPCWSTR) -> HRESULT { return S_OK; })
                                  .Get());
        return S_OK;
      })
      .Get(),
    &token);
  s->webview->add_SourceChanged(
    Callback<ICoreWebView2SourceChangedEventHandler>(
      [id](ICoreWebView2 *sender, ICoreWebView2SourceChangedEventArgs *) -> HRESULT {
        const std::shared_ptr<Session> s = findSession(id);
        LPWSTR uri = NULL;

        if (s && SUCCEEDED(sender->get_Source(&uri)) && uri != NULL) {
          s->lastSource = utf8Of(uri);
          if (s->address != NULL)
            SetWindowTextW(s->address, uri);
        }
        if (uri != NULL)
          CoTaskMemFree(uri);
        return S_OK;
      })
      .Get(),
    &token);
  watchNewWindow(id, s->webview.Get(), s->frame);
}

/* FRESH: wipes the session's profile, then loads its first page or the Go press it held. */
static void startFreshWipe(hts_browser_login_id id) {
  const std::shared_ptr<Session> s = findSession(id);

  if (!s || !s->webview)
    return;

  const std::string key = s->key;
  const uint64_t token = lockWipe(key);

  if (token == 0) {
    g_wipeQueue[key].push_back([id]() { startFreshWipe(id); });
    return;
  }
  if (!startWipe(key, token, s, [id](bool wiped) {
        const std::shared_ptr<Session> s = findSession(id);

        if (!s)
          return;
        s->freshPending = false;
        if (!wiped)
          browserGone(s, HTS_BL_RESULT_NO_BROWSER);
        else if (s->state == Session::Open && s->webview && !s->heldNav.empty()) {
          s->webview->Navigate(s->heldNav.c_str());
          s->heldNav.clear();
        } else
          navigateStart(s);
      })) {
    s->freshPending = false;
    browserGone(s, HTS_BL_RESULT_NO_BROWSER);
    unlockWipe(key, token);
  }
}

static void onController(hts_browser_login_id id, HRESULT made,
                         ICoreWebView2Controller *controller) {
  const std::shared_ptr<Session> s = findSession(id);
  ComPtr<ICoreWebView2> webview;

  if (!s || s->state == Session::Finishing || s->frame == NULL) {
    if (controller != NULL)
      controller->Close();
    return;
  }
  s->browserStarting = false;
  if (FAILED(made) || controller == NULL || FAILED(controller->get_CoreWebView2(&webview))
      || !webview) {
    if (controller != NULL)
      controller->Close();
    browserGone(s, HTS_BL_RESULT_NO_BROWSER);
    return;
  }
  s->controller = controller;
  s->webview = webview;

  ComPtr<ICoreWebView2Settings> settings;
  ComPtr<ICoreWebView2Settings2> settings2;

  if (SUCCEEDED(webview->get_Settings(&settings)) && settings
      && SUCCEEDED(settings.As(&settings2))) {
    LPWSTR agent = NULL;

    if (!s->userAgentOverride.empty())
      settings2->put_UserAgent(wideOf(s->userAgentOverride).c_str());
    /* The crawl has to send what the login was granted to. */
    if (SUCCEEDED(settings2->get_UserAgent(&agent)))
      s->userAgent = takeString(agent);
  }
  watchBrowser(s);

  /* Closed while the browser was starting: harvest what the profile holds. */
  if (s->state == Session::Ending) {
    controller->put_IsVisible(FALSE);
    if (s->waitBrowser) {
      s->waitBrowser = false;
      /* FRESH: the harvest waits for the wipe, so it never reads the old login. */
      if (s->mode == HTS_BL_PROFILE_FRESH) {
        s->waitWipe = true;
        s->freshPending = true;
        startFreshWipe(id);
      } else if (g_wiping.count(s->key) != 0)
        s->waitWipe = true;
      else
        startHarvest(s);
    }
    return;
  }
  layoutWindow(s.get());
  controller->put_IsVisible(TRUE);
  controller->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
  if (s->mode != HTS_BL_PROFILE_FRESH) {
    navigateStart(s);
    return;
  }
  s->freshPending = true;
  if (g_wiping.count(s->key) != 0)
    g_wipeQueue[s->key].push_back([id]() { startFreshWipe(id); });
  else
    startFreshWipe(id);
}

/* Starts a controller in HOST on S's profile. */
static bool createControllerIn(const Session *s, ICoreWebView2Environment *environment, HWND host,
                               ICoreWebView2CreateCoreWebView2ControllerCompletedHandler *handler) {
  if (s->mode != HTS_BL_PROFILE_MEMORY)
    return SUCCEEDED(environment->CreateCoreWebView2Controller(host, handler));

  ComPtr<ICoreWebView2Environment10> env10;
  ComPtr<ICoreWebView2ControllerOptions> options;

  return SUCCEEDED(environment->QueryInterface(IID_PPV_ARGS(&env10)))
         && SUCCEEDED(env10->CreateCoreWebView2ControllerOptions(&options)) && options
         && SUCCEEDED(options->put_ProfileName(s->memName.c_str()))
         && SUCCEEDED(options->put_IsInPrivateModeEnabled(TRUE))
         && SUCCEEDED(env10->CreateCoreWebView2ControllerWithOptions(host, options.Get(), handler));
}

static bool createController(const std::shared_ptr<Session> &s,
                             ICoreWebView2Environment *environment) {
  const hts_browser_login_id id = s->id;
  const auto handler = Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
    [id](HRESULT made, ICoreWebView2Controller *controller) -> HRESULT {
      onController(id, made, controller);
      return S_OK;
    });

  return createControllerIn(s.get(), environment, s->frame, handler.Get());
}

/* ------------------------------------------------------------ */
/* Popups                                                       */
/* ------------------------------------------------------------ */

/* A popup loads only http and https pages, and only its sites reach the host. */
static void watchPopup(hts_browser_login_id id, const std::shared_ptr<Popup> &p) {
  const std::weak_ptr<Popup> weak = p;
  EventRegistrationToken token;

  refuseExtras(p->webview.Get(), p->session);
  p->webview->add_NavigationStarting(
    Callback<ICoreWebView2NavigationStartingEventHandler>(
      [id, weak](ICoreWebView2 *, ICoreWebView2NavigationStartingEventArgs *args) -> HRESULT {
        const std::shared_ptr<Session> s = findSession(id);
        const std::shared_ptr<Popup> p = weak.lock();
        UINT64 nav = 0;
        BOOL redirected = FALSE;
        LPWSTR uri = NULL;

        if (!s || !p || FAILED(args->get_NavigationId(&nav))) {
          args->put_Cancel(TRUE);
          return S_OK;
        }
        if (SUCCEEDED(args->get_IsRedirected(&redirected)) && redirected)
          keepSite(s.get(), p->opening[nav]);

        const std::string target = SUCCEEDED(args->get_Uri(&uri)) ? takeString(uri) : std::string();

        if (!popupUrlAllowed(target)) {
          if (p->webStarted || !popupBlank(target))
            args->put_Cancel(TRUE);
          return S_OK;
        }
        p->webStarted = true;
        p->opening[nav] = siteOf(target);
        return S_OK;
      })
      .Get(),
    &token);
  p->webview->add_ContentLoading(
    Callback<ICoreWebView2ContentLoadingEventHandler>(
      [weak](ICoreWebView2 *, ICoreWebView2ContentLoadingEventArgs *args) -> HRESULT {
        const std::shared_ptr<Popup> p = weak.lock();
        UINT64 nav = 0;

        if (p && SUCCEEDED(args->get_NavigationId(&nav)) && p->opening.count(nav) != 0)
          p->committed = nav;
        return S_OK;
      })
      .Get(),
    &token);
  p->webview->add_NavigationCompleted(
    Callback<ICoreWebView2NavigationCompletedEventHandler>(
      [id, weak](ICoreWebView2 *sender, ICoreWebView2NavigationCompletedEventArgs *args)
        -> HRESULT {
        const std::shared_ptr<Session> s = findSession(id);
        const std::shared_ptr<Popup> p = weak.lock();
        ComPtr<ICoreWebView2NavigationCompletedEventArgs2> withStatus;
        UINT64 nav = 0;
        BOOL success = FALSE;
        int status = 0;
        LPWSTR source = NULL;

        if (!s || !p || FAILED(args->get_NavigationId(&nav)))
          return S_OK;
        args->get_IsSuccess(&success);
        if (SUCCEEDED(args->QueryInterface(IID_PPV_ARGS(&withStatus))))
          withStatus->get_HttpStatusCode(&status);
        if (success || status > 0)
          keepSite(s.get(), p->opening[nav]);
        p->opening.erase(nav);
        if (p->shown)
          return S_OK;

        /* Until a web page loads, the window holds the opener's blank document, so it
           stays hidden through blank pages and loads that bring no new page (204). */
        const std::string here =
          SUCCEEDED(sender->get_Source(&source)) ? takeString(source) : std::string();

        if (p->frame == NULL || s->state != Session::Open) {
          closePopup(s.get(), p);
          return S_OK;
        }
        if (!(success || status > 0) || p->committed != nav || !popupUrlAllowed(here))
          return S_OK;
        p->shown = true;
        ShowWindow(p->frame, SW_SHOW);
        p->controller->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
        return S_OK;
      })
      .Get(),
    &token);
  p->webview->add_WindowCloseRequested(
    Callback<ICoreWebView2WindowCloseRequestedEventHandler>(
      [id, weak](ICoreWebView2 *, IUnknown *) -> HRESULT {
        const std::shared_ptr<Session> s = findSession(id);
        const std::shared_ptr<Popup> p = weak.lock();

        if (s && p)
          closePopup(s.get(), p);
        return S_OK;
      })
      .Get(),
    &token);
  p->webview->add_DocumentTitleChanged(
    Callback<ICoreWebView2DocumentTitleChangedEventHandler>(
      [weak](ICoreWebView2 *sender, IUnknown *) -> HRESULT {
        const std::shared_ptr<Popup> p = weak.lock();
        LPWSTR title = NULL;

        if (p && p->frame != NULL && SUCCEEDED(sender->get_DocumentTitle(&title)) && title != NULL)
          SetWindowTextW(p->frame, title);
        if (title != NULL)
          CoTaskMemFree(title);
        return S_OK;
      })
      .Get(),
    &token);
  watchNewWindow(id, p->webview.Get(), p->frame);
}

/* Gives the started browser to the page as its new window, shown once its first page
   loads. False refuses it. */
static bool onPopupController(hts_browser_login_id id, const std::weak_ptr<Popup> &weak,
                              HRESULT made, ICoreWebView2Controller *controller,
                              ICoreWebView2NewWindowRequestedEventArgs *args) {
  const std::shared_ptr<Session> s = findSession(id);
  const std::shared_ptr<Popup> p = weak.lock();
  ComPtr<ICoreWebView2> webview;

  if (!s || !p || s->state != Session::Open || p->frame == NULL
      || std::find(s->popups.begin(), s->popups.end(), p) == s->popups.end() || FAILED(made)
      || controller == NULL || FAILED(controller->get_CoreWebView2(&webview)) || !webview) {
    if (controller != NULL)
      controller->Close();
    if (s && p)
      closePopup(s.get(), p);
    return false;
  }
  p->controller = controller;
  p->webview = webview;

  ComPtr<ICoreWebView2Settings> settings;
  ComPtr<ICoreWebView2Settings2> settings2;

  if (!s->userAgentOverride.empty() && SUCCEEDED(webview->get_Settings(&settings)) && settings
      && SUCCEEDED(settings.As(&settings2)))
    settings2->put_UserAgent(wideOf(s->userAgentOverride).c_str());
  /* Watched before it loads anything, so its first address is checked too. */
  watchPopup(id, p);
  if (FAILED(args->put_NewWindow(webview.Get()))) {
    closePopup(s.get(), p);
    return false;
  }

  RECT rc;

  if (GetClientRect(p->frame, &rc))
    controller->put_Bounds(rc);
  controller->put_IsVisible(TRUE);
  return true;
}

/* Opens the window ARGS asks for, owned by OWNER, on S's profile, or refuses it. */
static void openPopup(const std::shared_ptr<Session> &s, ICoreWebView2 *sender,
                      ICoreWebView2NewWindowRequestedEventArgs *args, HWND owner) {
  ComPtr<ICoreWebView2_2> sender2;
  ComPtr<ICoreWebView2Environment> environment;
  ComPtr<ICoreWebView2WindowFeatures> features;
  ComPtr<ICoreWebView2Deferral> deferral;
  BOOL hasSize = FALSE;
  UINT32 askedW = 0, askedH = 0;
  int width = 500, height = 600;

  if (FAILED(sender->QueryInterface(IID_PPV_ARGS(&sender2)))
      || FAILED(sender2->get_Environment(&environment)) || !environment) {
    args->put_Handled(TRUE);
    return;
  }
  if (SUCCEEDED(args->get_WindowFeatures(&features)) && features
      && SUCCEEDED(features->get_HasSize(&hasSize)) && hasSize
      && SUCCEEDED(features->get_Width(&askedW)) && SUCCEEDED(features->get_Height(&askedH))) {
    /* The ceiling keeps MulDiv in range, and the work area clamps the size again below. */
    width = (int) (askedW < 100 ? 100 : askedW > 8192 ? 8192 : askedW);
    height = (int) (askedH < 100 ? 100 : askedH > 8192 ? 8192 : askedH);
  }

  const std::shared_ptr<Popup> p = std::make_shared<Popup>();
  RECT outer, inner, work;

  p->session = s->id;
  p->owner = owner;
  /* Made on the owner's monitor, so placing it never changes its DPI. */
  if (!GetWindowRect(owner, &outer))
    outer.left = outer.top = 0;
  p->frame = CreateWindowExW(0, BL_POPUP_CLASS, L"", WS_OVERLAPPEDWINDOW, outer.left, outer.top,
                             640, 480, owner, NULL, BL_INSTANCE, p.get());
  if (p->frame == NULL) {
    args->put_Handled(TRUE);
    return;
  }

  const int dpi = windowDpi(owner);
  int x, y;

  /* From here width and height are the outer window size, in device pixels. */
  if (GetWindowRect(p->frame, &outer) && GetClientRect(p->frame, &inner)) {
    width = MulDiv(width, dpi, 96) + (outer.right - outer.left) - inner.right;
    height = MulDiv(height, dpi, 96) + (outer.bottom - outer.top) - inner.bottom;
  }
  if (workArea(owner, &work)) {
    if (width > work.right - work.left)
      width = work.right - work.left;
    if (height > work.bottom - work.top)
      height = work.bottom - work.top;
  }
  placeOnOwner(owner, width, height, &x, &y);
  SetWindowPos(p->frame, NULL, x, y, width, height,
               SWP_NOZORDER | SWP_NOACTIVATE | (x == CW_USEDEFAULT ? SWP_NOMOVE : 0));
  if (FAILED(args->GetDeferral(&deferral)) || !deferral) {
    DestroyWindow(p->frame);
    args->put_Handled(TRUE);
    return;
  }
  s->popups.push_back(p);

  const hts_browser_login_id id = s->id;
  const std::weak_ptr<Popup> weak = p;
  const ComPtr<ICoreWebView2NewWindowRequestedEventArgs> held = args;
  const auto handler = Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
    [id, weak, held, deferral](HRESULT made, ICoreWebView2Controller *controller) -> HRESULT {
      if (!onPopupController(id, weak, made, controller, held.Get()))
        held->put_Handled(TRUE);
      deferral->Complete();
      return S_OK;
    });

  if (!createControllerIn(s.get(), environment.Get(), p->frame, handler.Get())) {
    closePopup(s.get(), p);
    args->put_Handled(TRUE);
    deferral->Complete();
  }
}

/* window.open() from WEBVIEW opens a hidden popup owned by OWNER, for an http or https
   address or a blank page. */
static void watchNewWindow(hts_browser_login_id id, ICoreWebView2 *webview, HWND owner) {
  EventRegistrationToken token;

  webview->add_NewWindowRequested(
    Callback<ICoreWebView2NewWindowRequestedEventHandler>(
      [id, owner](ICoreWebView2 *sender, ICoreWebView2NewWindowRequestedEventArgs *args) -> HRESULT {
        const std::shared_ptr<Session> s = findSession(id);
        LPWSTR uri = NULL;
        const std::string target =
          SUCCEEDED(args->get_Uri(&uri)) ? takeString(uri) : std::string();

        if (!s || s->state != Session::Open
            || !(popupUrlAllowed(target) || popupBlank(target)))
          args->put_Handled(TRUE);
        else
          openPopup(s, sender, args, owner);
        return S_OK;
      })
      .Get(),
    &token);
}

/* Starts S's browser. False when it failed at once. */
static bool startBrowser(const std::shared_ptr<Session> &s) {
  const hts_browser_login_id id = s->id;

  s->browserStarting = true;
  /* A MEMORY profile is created by its keeper, not by the shared environment. */
  return withEnv(s->folder, s->profile, s->mode == HTS_BL_PROFILE_MEMORY,
                 [id](ICoreWebView2Environment *environment) {
                   const std::shared_ptr<Session> s = findSession(id);

                   if (!s)
                     return;
                   if (environment == NULL) {
                     browserGone(s, HTS_BL_RESULT_NO_BROWSER);
                     return;
                   }

                   const ComPtr<ICoreWebView2Environment> env = environment;
                   const auto create = [id, env]() {
                     const std::shared_ptr<Session> s = findSession(id);
                     if (s && s->state != Session::Finishing && !createController(s, env.Get()))
                       browserGone(s, HTS_BL_RESULT_NO_BROWSER);
                   };

                   if (s->mode != HTS_BL_PROFILE_MEMORY) {
                     create();
                     return;
                   }
                   withKeeper(environment, s->folder, s->memName, s->key.substr(2),
                              [id, create](bool ok) {
                     const std::shared_ptr<Session> s = findSession(id);
                     if (!s)
                       return;
                     if (ok)
                       create();
                     else
                       browserGone(s, HTS_BL_RESULT_NO_BROWSER);
                   });
                 });
}

/* ------------------------------------------------------------ */
/* The API                                                      */
/* ------------------------------------------------------------ */

static int32_t HTS_BL_CALL apiAvailable(char *version, size_t version_size) {
  char utf8[HTS_BL_VERSION_MAX * 2];
  LPWSTR found = NULL;

  utf8[0] = '\0';
  if (version != NULL && version_size != 0)
    version[0] = '\0';
  if (g_cfg.forceAbsent)
    return 0;
  /* The environment honours this variable, so the answer must too. */
  wchar_t folder[MAX_PATH];
  const DWORD n = GetEnvironmentVariableW(L"WEBVIEW2_BROWSER_EXECUTABLE_FOLDER", folder, MAX_PATH);
  const HRESULT hr =
    GetAvailableCoreWebView2BrowserVersionString(n > 0 && n < MAX_PATH ? folder : NULL, &found);
  if (SUCCEEDED(hr) && found != NULL
      && WideCharToMultiByte(CP_UTF8, 0, found, -1, utf8, (int) sizeof(utf8), NULL, NULL) <= 0)
    utf8[0] = '\0';
  if (found != NULL)
    CoTaskMemFree(found);
  if (utf8[0] == '\0')
    return 0;
  if (version != NULL && version_size != 0)
    strncpy_s(version, version_size, utf8, _TRUNCATE);
  return 1;
}

static hts_browser_login_id openSession(const hts_browser_login_request *request,
                                        int32_t *result) {
  hts_browser_login_request req;

  if (request == NULL || request->size < HTS_BL_REQUEST_SIZE_1) {
    *result = HTS_BL_RESULT_BAD_REQUEST;
    return 0;
  }
  /* Fields past our size belong to a later ABI. */
  memset(&req, 0, sizeof(req));
  memcpy(&req, request, request->size < sizeof(req) ? request->size : sizeof(req));
  if (req.on_finished == NULL || !modeOk(req.profile_mode)
      || (req.texts == NULL && req.text_count != 0)) {
    *result = HTS_BL_RESULT_BAD_REQUEST;
    return 0;
  }
  if (wrongThread()) {
    *result = HTS_BL_RESULT_BUSY;
    return 0;
  }
  if (!apiAvailable(NULL, 0)) {
    *result = HTS_BL_RESULT_NO_RUNTIME;
    return 0;
  }
  if (!apartmentOk()) {
    *result = HTS_BL_RESULT_NO_APARTMENT;
    return 0;
  }
  if (!ensureHub()) {
    *result = HTS_BL_RESULT_NO_WINDOW;
    return 0;
  }

  const std::shared_ptr<Session> s = std::make_shared<Session>();

  s->mode = req.profile_mode;
  s->profile = strOf(req.profile);
  if (!resolveProfile(req.profile, req.profile_mode, &s->folder, &s->memName, &s->key)) {
    *result = HTS_BL_RESULT_NO_BROWSER;
    return 0;
  }
  if (g_forgetting.count(s->key) != 0 || stillDeferred(s->folder)) {
    *result = HTS_BL_RESULT_BUSY;
    return 0;
  }
  s->parent = req.parent != NULL && IsWindow((HWND) req.parent) ? (HWND) req.parent : NULL;
  s->url = strOf(req.url);
  s->width = req.width;
  s->height = req.height;
  for (int i = 0; i < BL_TEXTS; i++) {
    const char *given = (size_t) i < req.text_count ? req.texts[i] : NULL;
    s->texts[i] = given != NULL ? given : englishText[i];
  }
  s->ctx = req.ctx;
  s->onOpen = req.on_open;
  s->onHelp = req.on_help;
  s->onClear = req.on_clear;
  s->onPage = req.on_page;
  s->onInfo = req.on_info;
  s->onCookie = req.on_cookie;
  s->onFinished = req.on_finished;
  s->userAgentOverride = g_cfg.userAgent;
  s->automation = g_cfg.automation;
  s->donePrefix = g_cfg.donePrefix;
  s->id = ++g_nextId;

  if (!createFrame(s.get())) {
    if (s->frame != NULL)
      DestroyWindow(s->frame);
    if (s->font != NULL)
      DeleteObject(s->font);
    *result = HTS_BL_RESULT_NO_WINDOW;
    return 0;
  }
  g_sessions[s->id] = s;
  if (!startBrowser(s)) {
    g_sessions.erase(s->id);
    DestroyWindow(s->frame);
    if (s->font != NULL)
      DeleteObject(s->font);
    *result = HTS_BL_RESULT_NO_BROWSER;
    return 0;
  }
  /* Modal by hand, because the owner's own message loop is the one we are standing in. */
  if (s->parent != NULL) {
    g_parents[s->parent]++;
    EnableWindow(s->parent, FALSE);
  }

  const hts_browser_login_id id = s->id;

  pushHostCall(s, [id]() {
    const std::shared_ptr<Session> s = findSession(id);
    if (s && !s->openDelivered) {
      s->openDelivered = true;
      if (s->onOpen != NULL)
        s->onOpen(s->ctx, id);
    }
  });
  trace(id, BL_EV_OPEN, s->url, 0, std::string());
  *result = HTS_BL_RESULT_OK;
  return id;
}

static hts_browser_login_id HTS_BL_CALL apiOpen(const hts_browser_login_request *request,
                                                int32_t *result) {
  int32_t ignored;
  int32_t *const out = result != NULL ? result : &ignored;

  /* open() from an on_trace inside another API call is BUSY. */
  if (g_inApi > 0 && g_inTrace > 0) {
    *out = HTS_BL_RESULT_BUSY;
    return 0;
  }

  ApiScope scope;

  return openSession(request, out);
}

static int32_t HTS_BL_CALL apiRun(const hts_browser_login_request *request) {
  int32_t result = HTS_BL_RESULT_NONE;

  if (wrongThread() || g_inCallback > 0 || g_pumping)
    return HTS_BL_RESULT_BUSY;

  hts_browser_login_id id;
  {
    ApiScope scope;
    id = openSession(request, &result);
  }
  if (id == 0)
    return result;
  g_pumping = true;
  g_runId = id;
  g_runDone = false;
  g_runResult = HTS_BL_RESULT_NONE;

  /* on_open before the first pump, so the caller always has the id to close. */
  const std::shared_ptr<Session> s = findSession(id);

  if (s)
    deliverHostCalls(s, 1);
  while (!g_runDone) {
    pumpOnce(100);
    if (g_quitSeen) {
      const std::shared_ptr<Session> left = findSession(id);
      if (left)
        requestEnd(left, HTS_BL_RESULT_DISCARDED);
    }
  }
  g_runId = 0;
  endPump();
  return g_runResult;
}

static void HTS_BL_CALL apiClose(hts_browser_login_id id, int32_t mode) {
  const HWND hub = (HWND) InterlockedCompareExchangePointer((PVOID volatile *) &g_hub, NULL, NULL);

  if (hub == NULL || id == 0)
    return;
  AcquireSRWLockExclusive(&g_queueLock);
  g_closeQueue.push_back(std::make_pair(id, mode));
  ReleaseSRWLockExclusive(&g_queueLock);
  PostMessageW(hub, BL_WM_CLOSEQ, 0, 0);
}

/* What cookies() is waiting for, shared with browser callbacks that may outlive it. */
static bool sessionsOn(const std::string &key);

struct Read {
  bool done = false;
  bool ok = false;
  bool abandoned = false;
  std::vector<BlCookie> cookies;
  ComPtr<ICoreWebView2Controller> temp;
};

static void readFrom(const std::shared_ptr<Read> &rd, ICoreWebView2 *webview) {
  const ComPtr<ICoreWebView2CookieManager> jar = cookieJar(webview);

  if (!jar || FAILED(jar->GetCookies(NULL, Callback<ICoreWebView2GetCookiesCompletedHandler>(
                                             [rd](HRESULT got, ICoreWebView2CookieList *list) -> HRESULT {
                                               if (rd->abandoned)
                                                 return S_OK;
                                               if (SUCCEEDED(got)) {
                                                 readCookies(list, &rd->cookies);
                                                 rd->ok = true;
                                               }
                                               rd->done = true;
                                               return S_OK;
                                             })
                                             .Get())))
    rd->done = true;
}

static int32_t HTS_BL_CALL apiCookies(const char *profile, int32_t profile_mode,
                                      hts_browser_login_cookie_fn on_cookie, void *ctx) {
  std::wstring folder, memName;
  std::string key;

  if (on_cookie == NULL || !modeOk(profile_mode))
    return HTS_BL_RESULT_BAD_REQUEST;
  if (wrongThread() || g_inCallback > 0 || g_pumping)
    return HTS_BL_RESULT_BUSY;
  if (!apiAvailable(NULL, 0))
    return HTS_BL_RESULT_NO_RUNTIME;
  if (!apartmentOk() || !ensureHub())
    return HTS_BL_RESULT_NO_BROWSER;
  if (!resolveProfile(profile, profile_mode, &folder, &memName, &key))
    return HTS_BL_RESULT_NO_BROWSER;

  ApiScope api;
  const std::shared_ptr<Read> rd = std::make_shared<Read>();
  ComPtr<ICoreWebView2> live;
  std::shared_ptr<Env> pinned;

  if (profile_mode == HTS_BL_PROFILE_MEMORY) {
    const auto k = g_keepers.find(memName);
    if (k == g_keepers.end() || !k->second->webview)
      return HTS_BL_RESULT_OK;
    live = k->second->webview;
  } else {
    if (g_forgetting.count(key) != 0)
      return HTS_BL_RESULT_BUSY;
    /* Our forget() dropped that login and only the folder is left. Another process's may not
       have, and a session that outlived its forget() still holds one. */
    if (stillDeferred(folder))
      return g_forgotHere.count(lowerKey(folder)) != 0 && !sessionsOn(key)
               ? HTS_BL_RESULT_OK
               : HTS_BL_RESULT_BUSY;
    for (const auto &it : g_sessions) {
      if (it.second->key == key && it.second->webview)
        live = it.second->webview;
    }
    /* Reading must not make a profile that is not there. */
    if (!live && !folderExists(folder))
      return HTS_BL_RESULT_OK;
  }

  g_pumping = true;
  if (live)
    readFrom(rd, live.Get());
  else {
    const bool started = withEnv(folder, profile != NULL ? profile : "", false,
                                 [rd](ICoreWebView2Environment *environment) {
      if (rd->abandoned || environment == NULL) {
        rd->done = true;
        return;
      }
      if (FAILED(environment->CreateCoreWebView2Controller(
            g_hub, Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
                     [rd](HRESULT made, ICoreWebView2Controller *controller) -> HRESULT {
                       ComPtr<ICoreWebView2> webview;

                       if (rd->abandoned || FAILED(made) || controller == NULL
                           || FAILED(controller->get_CoreWebView2(&webview))) {
                         if (controller != NULL)
                           controller->Close();
                         rd->done = true;
                         return S_OK;
                       }
                       rd->temp = controller;
                       controller->put_IsVisible(FALSE);
                       readFrom(rd, webview.Get());
                       return S_OK;
                     })
                     .Get())))
        rd->done = true;
    });

    if (!started)
      rd->done = true;
    pinned = envFor(folder);
    if (pinned)
      pinned->pins++;
  }

  const ULONGLONG deadline = GetTickCount64() + HTS_BL_HARVEST_MAX_MS;

  while (!rd->done && GetTickCount64() < deadline)
    pumpOnce(50);
  rd->abandoned = true;
  if (rd->temp) {
    rd->temp->Close();
    rd->temp.Reset();
  }
  if (pinned)
    pinned->pins--;
  endPump();
  releaseUnusedEnvs();
  if (!rd->ok)
    return HTS_BL_RESULT_NO_BROWSER;

  CallbackScope scope;

  for (size_t i = 0; i < rd->cookies.size(); i++) {
    const hts_browser_login_cookie one = cookieView(rd->cookies[i]);
    if (!on_cookie(ctx, &one))
      break;
  }
  return HTS_BL_RESULT_OK;
}

static bool sessionsOn(const std::string &key) {
  for (const auto &it : g_sessions) {
    if (it.second->key == key)
      return true;
  }
  return false;
}

/* Deletes FOLDER, waiting at most WAIT_MS for the browser to let go of it. */
static bool deleteWithin(const std::wstring &folder, uint32_t waitMs) {
  const ULONGLONG deadline = GetTickCount64() + waitMs;

  for (;;) {
    if (!folderExists(folder) || removeTree(folder))
      return true;
    if (GetTickCount64() >= deadline)
      return false;
    pumpOnce(50);
  }
}

static int32_t HTS_BL_CALL apiForget(const char *profile, int32_t profile_mode, uint32_t wait_ms) {
  std::wstring folder, memName;
  std::string key;

  if (!modeOk(profile_mode))
    return HTS_BL_RESULT_BAD_REQUEST;
  if (wrongThread() || g_inCallback > 0 || g_pumping)
    return HTS_BL_RESULT_BUSY;
  if (!resolveProfile(profile, profile_mode, &folder, &memName, &key))
    return HTS_BL_RESULT_BAD_REQUEST;

  ApiScope api;
  std::vector<std::shared_ptr<Session> > open;

  g_pumping = true;
  g_forgetting.insert(key);
  for (const auto &it : g_sessions) {
    if (it.second->key == key)
      open.push_back(it.second);
  }
  for (size_t i = 0; i < open.size(); i++)
    requestEnd(open[i], HTS_BL_RESULT_DISCARDED);

  const auto keeperBusy = [memName]() {
    const auto k = g_keepers.find(memName);
    return k != g_keepers.end() && k->second->creating;
  };

  /* The harvest bound limits this, and the second bound only guards against a bug. */
  const ULONGLONG deadline = GetTickCount64() + 3 * HTS_BL_HARVEST_MAX_MS;

  while ((sessionsOn(key) || keeperBusy()) && GetTickCount64() < deadline)
    pumpOnce(50);
  if (sessionsOn(key) || keeperBusy()) {
    OutputDebugStringA("WhttBrowserLogin: forget() gave up waiting for its sessions to end\n");
  }
  /* A folder wipe dies with the folder. A MEMORY wipe ends only with its shared browser. */
  if (profile_mode != HTS_BL_PROFILE_MEMORY)
    wipesDied(key, false);

  bool gone = true;

  if (profile_mode == HTS_BL_PROFILE_MEMORY) {
    const auto k = g_keepers.find(memName);

    if (k != g_keepers.end()) {
      if (k->second->controller)
        k->second->controller->Close();
      g_keepers.erase(k);
      trace(0, BL_EV_PROFILE_DESTROYED, std::string(), 0, profile != NULL ? profile : "default");
    }
    /* The browser's own folder holds no login data, and other MEMORY profiles share it. */
    bool shared = !g_keepers.empty();

    for (const auto &it : g_sessions) {
      if (lowerKey(it.second->folder) == lowerKey(folder))
        shared = true;
    }
    if (!shared) {
      /* Nobody keeps the browser now, and its exit handlers are about to go. */
      wipesDied(key, false);
      dropEnv(lowerKey(folder));
      gone = deleteWithin(folder, wait_ms);
    }
  } else {
    bool had = folderExists(folder);

    g_envs.erase(lowerKey(folder));
    gone = deleteWithin(folder, wait_ms);
    if (had)
      trace(0, BL_EV_PROFILE_DESTROYED, std::string(), 0, profile != NULL ? profile : "");
  }
  if (!gone) {
    markForDelete(folder);
    g_deferred[lowerKey(folder)] = folder;
    savePending();
    g_forgotHere.insert(lowerKey(folder));
  }
  g_forgetting.erase(key);
  endPump();
  releaseUnusedEnvs();
  return gone ? HTS_BL_RESULT_OK : HTS_BL_RESULT_DEFERRED;
}

static const hts_browser_login_api g_api = {
  (uint32_t) sizeof(hts_browser_login_api),
  HTS_BROWSER_LOGIN_ABI,
  apiAvailable,
  apiOpen,
  apiRun,
  apiClose,
  apiCookies,
  apiForget,
};

static void runPendingOnce(void) {
  static volatile LONG done = 0;

  if (InterlockedCompareExchange(&done, 1, 0) == 0)
    processPending();
}

extern "C" const hts_browser_login_api *HTS_BL_CALL hts_browser_login_get(uint32_t abi) {
  if (abi != HTS_BROWSER_LOGIN_ABI)
    return NULL;
  runPendingOnce();
  return &g_api;
}

/* ------------------------------------------------------------ */
/* The test table                                               */
/* ------------------------------------------------------------ */

#ifdef HTS_BROWSER_LOGIN_TEST

static int32_t HTS_BL_CALL testConfigure(const hts_browser_login_test_config *config) {
  if (wrongThread() || g_inCallback > 0)
    return HTS_BL_RESULT_BUSY;
  if (config == NULL) {
    g_cfg = TestConfig();
    return HTS_BL_RESULT_OK;
  }
  if (config->size < HTS_BL_TEST_CONFIG_SIZE_1)
    return HTS_BL_RESULT_BAD_REQUEST;

  TestConfig next;

  next.forceAbsent = config->force_absent != 0;
  next.trace = config->on_trace;
  next.traceCtx = config->trace_ctx;
  next.width = config->width;
  next.height = config->height;
  next.acceptLanguage = strOf(config->accept_language);
  next.userAgent = strOf(config->user_agent);
  next.automation = strOf(config->automation_script);
  next.donePrefix = strOf(config->done_url_prefix);
  g_cfg = next;
  return HTS_BL_RESULT_OK;
}

static int32_t HTS_BL_CALL testCrashRenderer(hts_browser_login_id id) {
  if (wrongThread())
    return HTS_BL_RESULT_BUSY;

  const std::shared_ptr<Session> s = findSession(id);

  if (!s || s->state != Session::Open || !s->webview)
    return HTS_BL_RESULT_NO_SESSION;
  if (FAILED(s->webview->CallDevToolsProtocolMethod(
        L"Page.crash", L"{}",
        Callback<ICoreWebView2CallDevToolsProtocolMethodCompletedHandler>(
          [](HRESULT, LPCWSTR) -> HRESULT { return S_OK; })
          .Get())))
    return HTS_BL_RESULT_NO_BROWSER;
  return HTS_BL_RESULT_OK;
}

static int32_t HTS_BL_CALL testStorage(const char *profile, int32_t profile_mode, char *folder,
                                       size_t folder_size) {
  std::wstring dir, memName;
  std::string key;

  if (folder == NULL || !modeOk(profile_mode))
    return HTS_BL_RESULT_BAD_REQUEST;
  if (!resolveProfile(profile, profile_mode, &dir, &memName, &key))
    return HTS_BL_RESULT_BAD_REQUEST;

  /* InPrivate keeps its login data in memory. */
  const std::string out = profile_mode == HTS_BL_PROFILE_MEMORY ? std::string()
                                                                 : utf8Of(dir.c_str());

  if (folder_size < out.size() + 1)
    return HTS_BL_RESULT_TOO_SMALL;
  memcpy(folder, out.c_str(), out.size() + 1);
  return HTS_BL_RESULT_OK;
}

static int32_t HTS_BL_CALL testScreenshot(hts_browser_login_id id, const char *png_path) {
  if (png_path == NULL)
    return HTS_BL_RESULT_BAD_REQUEST;
  if (wrongThread() || g_inCallback > 0 || g_pumping)
    return HTS_BL_RESULT_BUSY;

  const std::shared_ptr<Session> s = findSession(id);

  if (!s || s->state != Session::Open)
    return HTS_BL_RESULT_NO_SESSION;
  g_pumping = true;

  const ULONGLONG deadline = GetTickCount64() + HTS_BL_HARVEST_MAX_MS;
  int32_t result = HTS_BL_RESULT_NO_BROWSER;

  /* A new session has no browser yet and an unpainted one refuses the capture, so retry. */
  while (GetTickCount64() < deadline) {
    if (s->state != Session::Open) {
      result = HTS_BL_RESULT_NO_SESSION;
      break;
    }
    if (!s->webview) {
      pumpOnce(50);
      continue;
    }

    ComPtr<IStream> stream;

    if (FAILED(SHCreateStreamOnFileEx(wideOf(png_path).c_str(), STGM_CREATE | STGM_WRITE,
                                      FILE_ATTRIBUTE_NORMAL, TRUE, NULL, &stream))) {
      result = HTS_BL_RESULT_BAD_REQUEST;
      break;
    }

    const std::shared_ptr<Read> rd = std::make_shared<Read>();

    if (SUCCEEDED(s->webview->CapturePreview(
          COREWEBVIEW2_CAPTURE_PREVIEW_IMAGE_FORMAT_PNG, stream.Get(),
          Callback<ICoreWebView2CapturePreviewCompletedHandler>([rd](HRESULT shot) -> HRESULT {
            rd->ok = SUCCEEDED(shot);
            rd->done = true;
            return S_OK;
          }).Get()))) {
      while (!rd->done && s->state == Session::Open && GetTickCount64() < deadline)
        pumpOnce(50);
    }
    if (rd->done && rd->ok) {
      result = HTS_BL_RESULT_OK;
      break;
    }
    pumpOnce(100);
  }
  endPump();
  return result;
}

static const hts_browser_login_test_api g_testApi = {
  (uint32_t) sizeof(hts_browser_login_test_api),
  HTS_BROWSER_LOGIN_ABI,
  testConfigure,
  testCrashRenderer,
  testStorage,
  testScreenshot,
};

extern "C" const hts_browser_login_test_api *HTS_BL_CALL hts_browser_login_get_test(uint32_t abi) {
  if (abi != HTS_BROWSER_LOGIN_ABI)
    return NULL;
  runPendingOnce();
  return &g_testApi;
}

#endif
