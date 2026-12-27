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
/*       the browser-login helper DLL, and the login it runs    */
/* Author: Xavier Roche                                         */
/* ------------------------------------------------------------ */

#include "stdafx.h"
#include "Shell.h"
extern "C" {
  #include "HTTrackInterface.h"
};

#include "browser-login.h"
#include "cookie-file.h"

#include <shlobj.h>
#include <shlwapi.h>
#include <stdio.h>

/* Kept for the life of the process, because the browser the helper opens owns threads of
   its own. */
static BOOL asked = FALSE;
static BrowserLoginState state = BrowserLoginMissing;
static const hts_browser_login_api *api = NULL;

/* Can this program call through TABLE? */
static BOOL tableUsable(const hts_browser_login_api *table) {
  return table != NULL && table->abi == HTS_BROWSER_LOGIN_ABI
         && table->size >= HTS_BL_API_SIZE_1 && table->available != NULL
         && table->run != NULL && table->close != NULL && table->forget != NULL;
}

/* Fills api on BrowserLoginReady and leaves it alone otherwise. */
static BrowserLoginState loadHelper(void) {
  char path[MAX_PATH];
  const DWORD n = GetModuleFileNameA(NULL, path, (DWORD) sizeof(path));

  if (n == 0 || n >= sizeof(path)) {
    return BrowserLoginMissing;
  }
  if (!PathRemoveFileSpecA(path) || !PathAppendA(path, "WhttBrowserLogin.dll")) {
    return BrowserLoginMissing;
  }
  if (!PathFileExistsA(path)) {
    return BrowserLoginMissing;
  }
  /* By full path, so nothing on the search path can answer in its place, and with
     critical errors off, because on Windows 7 this load is meant to fail. */
  DWORD mode = 0;
  SetThreadErrorMode(SEM_FAILCRITICALERRORS, &mode);
  HMODULE dll = LoadLibraryA(path);
  SetThreadErrorMode(mode, NULL);
  if (dll == NULL) {
    return BrowserLoginNotLoadable;
  }
  const hts_browser_login_get_fn get =
    (hts_browser_login_get_fn) GetProcAddress(dll, HTS_BROWSER_LOGIN_ENTRY);
  if (get == NULL) {
    FreeLibrary(dll);
    return BrowserLoginNoExport;
  }
  /* A DLL and an exe from two builds would otherwise call through a table that moved. */
  const hts_browser_login_api *const table = get(HTS_BROWSER_LOGIN_ABI);
  if (!tableUsable(table)) {
    FreeLibrary(dll);
    return BrowserLoginWrongAbi;
  }
  api = table;
  return BrowserLoginReady;
}

BrowserLoginState browserLoginLoad(void) {
  if (!asked) {
    asked = TRUE;
    state = loadHelper();
  }
  return state;
}

const char *browserLoginWhy(BrowserLoginState state) {
  switch(state) {
  case BrowserLoginReady:
    return "ready";
  case BrowserLoginMissing:
    return "WhttBrowserLogin.dll is not beside the program";
  case BrowserLoginNotLoadable:
    return "WhttBrowserLogin.dll will not load, as it does not on Windows 7";
  case BrowserLoginNoExport:
    return "WhttBrowserLogin.dll has lost an entry point";
  case BrowserLoginWrongAbi:
    return "WhttBrowserLogin.dll comes from another build";
  }
  return "WhttBrowserLogin.dll is in a state this build has no name for";
}

BOOL browserLoginRuntime(char *version, size_t version_size) {
  if (version != NULL && version_size != 0) {
    version[0] = '\0';
  }
  if (browserLoginLoad() != BrowserLoginReady) {
    return FALSE;
  }
  return api->available(version, version_size) ? TRUE : FALSE;
}

/* The one session open on our side, from on_open to on_finished, and how many pumping
   calls and login dialogs are running. Only the UI thread touches them. */
static hts_browser_login_id openId = 0;
static int pumping = 0;
static int dialogs = 0;

/* What one run() hands back. The caller gets it only for a result that harvested. */
struct RunState {
  BrowserLoginHarvest got;
  CStringA agent, landed;
};

/* Takes one cookie out of the DLL. */
static int32_t HTS_BL_CALL takeCookie(void *ctx, const hts_browser_login_cookie *cookie) {
  ((RunState *) ctx)->got.cookies.Add(browserLoginCookieCopy(cookie));
  return 1;
}

/* Takes the scheme, host and port of one site that answered the browser. */
static int32_t HTS_BL_CALL takePage(void *ctx, const char *site) {
  ((RunState *) ctx)->got.pages.Add(CString(site));
  return 1;
}

static void HTS_BL_CALL takeInfo(void *ctx, const char *key, const char *value) {
  RunState *const run = (RunState *) ctx;

  if (strcmp(key, "user-agent") == 0)
    run->agent = value;
  else if (strcmp(key, "final-url") == 0)
    run->landed = value;
}

static void HTS_BL_CALL takeOpen(void *, hts_browser_login_id id) {
  openId = id;
}

/* run() returns the result itself, so only the open session is left to forget. */
static void HTS_BL_CALL takeFinished(void *, hts_browser_login_id, int32_t) {
  openId = 0;
}

// see browser-login.h
int32_t browserLoginRun(HWND parent, const CString &url, const CString &profile,
                        BrowserLoginHarvest &harvest) {
  /* -F takes whatever this holds, and the engine refuses an argument at HTS_CDLMAXSIZE,
     so a longer agent would lose the mirror rather than the field. */
  char ansi[HTS_CDLMAXSIZE];
  /* The engine refuses a longer address anyway, and the field caps shorter still. */
  char here[HTS_URLMAXSIZE * 2];
  const CString wantUrl = browserLoginUtf8(url), wantProfile = browserLoginUtf8(profile);
  /* The DLL reaches no catalog, so its window carries whatever we hand it, and an empty
     entry there means it falls back to its own English. */
  const CString wantTitle = browserLoginUtf8(LANG(LANG_BROWSERLOGINTITLE));
  const CString wantGo = browserLoginUtf8(LANG(LANG_BROWSERLOGINGO));
  const CString wantDone = browserLoginUtf8(LANG(LANG_BROWSERLOGINDONE));
  const CString wantClear = browserLoginUtf8(LANG(LANG_BROWSERLOGINCLEAR));
  const char *texts[HTS_BL_TEXT_CLEAR + 1];
  hts_browser_login_request request;
  RunState run;

  if (browserLoginLoad() != BrowserLoginReady)
    return HTS_BL_RESULT_NO_BROWSER;
  /* One pumping call at a time, and a nested one would lose the open session's id. */
  if (pumping > 0)
    return HTS_BL_RESULT_BUSY;

  texts[HTS_BL_TEXT_TITLE] = wantTitle.IsEmpty() ? "WinHTTrack - log in with a browser"
                                                 : (LPCSTR) wantTitle;
  texts[HTS_BL_TEXT_GO] = wantGo.IsEmpty() ? NULL : (LPCSTR) wantGo;
  texts[HTS_BL_TEXT_DONE] = wantDone.IsEmpty() ? NULL : (LPCSTR) wantDone;
  texts[HTS_BL_TEXT_CLEAR] = wantClear.IsEmpty() ? NULL : (LPCSTR) wantClear;
  memset(&request, 0, sizeof(request));
  request.size = (uint32_t) sizeof(request);
  request.profile_mode = HTS_BL_PROFILE_KEEP;
  request.parent = parent;
  request.url = wantUrl.IsEmpty() ? NULL : (LPCSTR) wantUrl;
  request.profile = wantProfile.IsEmpty() ? NULL : (LPCSTR) wantProfile;
  request.texts = texts;
  request.text_count = sizeof(texts) / sizeof(texts[0]);
  request.ctx = &run;
  request.on_open = takeOpen;
  request.on_page = takePage;
  request.on_info = takeInfo;
  request.on_cookie = takeCookie;
  request.on_finished = takeFinished;

  pumping++;
  const int32_t result = api->run(&request);
  pumping--;
  /* A helper that skipped on_finished would otherwise hold the exit for ever. */
  openId = 0;

  if (browserLoginHarvested(result)) {
    harvest.cookies = run.got.cookies;
    harvest.pages = run.got.pages;
    CopyTextUTF8ToCP(ansi, sizeof(ansi), run.agent);
    harvest.userAgent = ansi;
    CopyTextUTF8ToCP(here, sizeof(here), run.landed);
    harvest.finalUrl = here;
  }
  return result;
}

// see browser-login.h
BOOL browserLoginHarvested(int32_t result) {
  return result == HTS_BL_RESULT_DONE_BUTTON || result == HTS_BL_RESULT_DONE_WINDOW
         || result == HTS_BL_RESULT_DONE_HOST;
}

// see browser-login.h
const char *browserLoginRunWhy(int32_t result) {
  switch(result) {
  case HTS_BL_RESULT_DONE_BUTTON:
  case HTS_BL_RESULT_DONE_WINDOW:
  case HTS_BL_RESULT_DONE_HOST:
    return "done";
  case HTS_BL_RESULT_DISCARDED:
    return "the login was abandoned";
  case HTS_BL_RESULT_BAD_REQUEST:
    return "WhttBrowserLogin.dll comes from another build";
  case HTS_BL_RESULT_NO_RUNTIME:
    return "no WebView2 runtime is installed";
  case HTS_BL_RESULT_NO_APARTMENT:
    return "the program is not in a single-threaded apartment";
  case HTS_BL_RESULT_NO_WINDOW:
    return "the browser window would not open";
  case HTS_BL_RESULT_NO_BROWSER:
    return "the WebView2 runtime would not start";
  case HTS_BL_RESULT_BROWSER_GONE:
    return "the browser stopped while the window was open";
  case HTS_BL_RESULT_BUSY:
    return "another browser login is already open";
  }
  return "the browser stopped for a reason this build has no name for";
}

// see browser-login.h
BOOL browserLoginBusy(void) {
  return openId != 0 || pumping > 0 || dialogs > 0;
}

// see browser-login.h
void browserLoginCloseOpen(void) {
  if (openId != 0 && api != NULL)
    api->close(openId, HTS_BL_CLOSE_DISCARD);
}

/* --selftest puts a stand-in here, as no one can click a real box. */
static int (WINAPI *showBox)(HWND, LPCSTR, LPCSTR, UINT) = MessageBoxA;

// see browser-login.h
int browserLoginMessageBox(HWND parent, LPCSTR text, UINT flags) {
  dialogs++;
  const int answer = showBox(parent, text, AfxGetAppName(), flags);
  dialogs--;
  return answer;
}

// see browser-login.h
const char *browserLoginText(const char *translated, const char *english) {
  return translated != NULL && *translated != '\0' ? translated : english;
}

// see browser-login.h
CString browserLoginUserDir(void) {
  char path[MAX_PATH];

  path[0] = '\0';
  if (FAILED(SHGetFolderPathA(NULL, CSIDL_LOCAL_APPDATA, NULL, SHGFP_TYPE_CURRENT, path)))
    return CString();
  return CString(path);
}

/* A silent recursive delete. CWinHTTrackApp::RmDir does the same walk, but it raises a
   message box on every failure, and a profile the browser still holds open fails often,
   so a sweep using it would greet the user with a stack of dialogs. */
static void removeTree(const CString &dir) {
  WIN32_FIND_DATAA found;
  const HANDLE walk = FindFirstFileA(pathUnder(dir, "*"), &found);

  if (walk != INVALID_HANDLE_VALUE) {
    do {
      if (strcmp(found.cFileName, ".") == 0 || strcmp(found.cFileName, "..") == 0)
        continue;

      const CString here = pathUnder(dir, found.cFileName);

      /* Never descend a reparse point: its target is outside the folder we chose. */
      if ((found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
          && !(found.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT))
        removeTree(here);
      else if (found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
        RemoveDirectoryA(here);
      else {
        SetFileAttributesA(here, FILE_ATTRIBUTE_NORMAL);
        DeleteFileA(here);
      }
    } while (FindNextFileA(walk, &found));
    FindClose(walk);
  }
  RemoveDirectoryA(dir);
}

// see browser-login.h
void browserLoginForgetProfile(const CString &dir) {
  if (!dir.IsEmpty())
    removeTree(dir);
}

/* How long the exit waits for the browser to let go of the profile folder. */
#define BROWSER_LOGIN_FORGET_WAIT_MS 2000

// see browser-login.h
void browserLoginForgetAtExit(const CString &dir) {
  if (dir.IsEmpty())
    return;
  /* No loaded helper means no browser holds the folder. */
  if (!asked || state != BrowserLoginReady) {
    browserLoginForgetProfile(dir);
    return;
  }
  const CString profile = browserLoginUtf8(dir);

  pumping++;
  /* A DEFERRED result leaves the folder to the DLL's next load and our startup sweep. */
  (void) api->forget(profile, HTS_BL_PROFILE_KEEP, BROWSER_LOGIN_FORGET_WAIT_MS);
  pumping--;
}

// see browser-login.h
void browserLoginSweepProfiles(void) {
  const CString root = browserLoginProfileRoot(browserLoginUserDir());

  if (root.IsEmpty())
    return;

  WIN32_FIND_DATAA found;
  const HANDLE walk = FindFirstFileA(pathUnder(root, "*"), &found);

  if (walk == INVALID_HANDLE_VALUE)
    return;
  do {
    unsigned long run = 0;

    if (!(found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
        || !browserLoginStaleProfile(found.cFileName, &run))
      continue;

    /* Another copy of the program may be signed in right now, so a profile whose run
       is still going is left alone. Skipping is the safe direction, because the next
       startup sweeps it, where deleting it would sign that copy out mid-login. */
    const HANDLE live = OpenProcess(SYNCHRONIZE, FALSE, (DWORD) run);

    if (live != NULL) {
      CloseHandle(live);
      continue;
    }
    /* Owned by another user, so it is running and simply not ours to open. */
    if (GetLastError() == ERROR_ACCESS_DENIED)
      continue;
    removeTree(pathUnder(root, found.cFileName));
  } while (FindNextFileA(walk, &found));
  FindClose(walk);
}

/* Returns the engine's UTF-8 TEXT in the ANSI codepage. */
static CString ansiOf(const char *text) {
  char ansi[HTS_PASTE_URL_SIZE * 2];

  CopyTextUTF8ToCP(ansi, sizeof(ansi), text);
  return ansi;
}

// see browser-login.h
BrowserLoginBundleInfo browserLoginMakeBundle(const BrowserLoginHarvest &harvest,
                                              BrowserLoginBundleMode mode,
                                              const CString &folder, const char *url,
                                              const char *login, const char *name) {
  const BOOL dryRun = mode == BrowserLoginCheckOnly;
  BrowserLoginBundleInfo info;
  CSimpleArray<hts_browser_login_cookie> views;
  CSimpleArray<const hts_browser_login_cookie *> pointers;
  /* The cookies are UTF-8 as the DLL gave them, and the rest is in the ANSI codepage. */
  const CString agent = browserLoginUtf8(harvest.userAgent);
  const CString landed = browserLoginUtf8(browserLoginSafeUrl(harvest.finalUrl));
  const CString dir = dryRun ? CString() : browserLoginUtf8(folder);
  const CString hosts = browserLoginHostList(harvest.pages);
  hts_bundle_args args;
  hts_paste_result result;

  for(int i = 0 ; i < harvest.cookies.GetSize() ; i++) {
    hts_browser_login_cookie view;

    browserLoginCookieView(harvest.cookies[i], &view);
    views.Add(view);
  }
  /* Take the pointers after VIEWS stops growing, because growth moves its items. */
  for(int i = 0 ; i < views.GetSize() ; i++)
    pointers.Add(&views[i]);
  memset(&args, 0, sizeof(args));
  args.size = sizeof(args);
  args.cookies = pointers.GetData();
  args.ncookies = (size_t) pointers.GetSize();
  args.folder = dir;
  args.agent = agent;
  args.url = url != NULL ? url : (LPCSTR) landed;
  args.hosts = hosts;
  args.flags = browserLoginPasteFlags(dryRun, mode == BrowserLoginMergeFile);
  args.login = login;
  args.name = name;
  memset(&result, 0, sizeof(result));
  result.size = sizeof(result);
  /* The engine writes into the folder but does not create it. */
  if (!dir.IsEmpty())
    structcheck_utf8(dir + "/");
  info.ok = hts_bundle_write(&args, &result) ? TRUE : FALSE;
  info.name = result.name;
  info.url = ansiOf(result.url);
  info.error = ansiOf(result.error);
  info.note = ansiOf(result.note);
  info.lost = result.lost;
  info.cookies = result.cookies;
  info.dropped = result.dropped;
  return info;
}

/* --selftest's stand-in helper, which plays one scripted login per run() call. */
enum FakeScript {
  FakeHostCloses,  /* the host closes it: the sites seen so far are not a login */
  FakeHarvests,    /* the window's close button harvests */
  FakeBrowserGone,
  FakeRefused,     /* open() refused it, so no callback came */
  FakeNested,      /* a second login asked for while this one pumps */
  FakeNoFinish     /* a helper that never calls on_finished */
};

static struct {
  FakeScript script;
  int closes;
  hts_browser_login_id closedId;
  int32_t closeMode, nested;
  BOOL busyInRun, busyInBox, busyInForget;
  CStringA forgot;
  int32_t forgotMode;
} fake;

static int32_t HTS_BL_CALL fakeAvailable(char *version, size_t version_size) {
  if (version != NULL && version_size != 0)
    version[0] = '\0';
  return 0;
}

static int32_t HTS_BL_CALL fakeRun(const hts_browser_login_request *r) {
  hts_browser_login_cookie cookie;
  BrowserLoginHarvest inner;

  fake.busyInRun = browserLoginBusy();
  switch(fake.script) {
  case FakeHostCloses:
    r->on_open(r->ctx, 7);
    browserLoginCloseOpen();
    r->on_page(r->ctx, "https://a.example");
    r->on_info(r->ctx, "final-url", "https://a.example/x");
    r->on_finished(r->ctx, 7, HTS_BL_RESULT_DISCARDED);
    return HTS_BL_RESULT_DISCARDED;
  case FakeHarvests:
    memset(&cookie, 0, sizeof(cookie));
    cookie.size = (uint32_t) sizeof(cookie);
    cookie.expires = -1;
    cookie.name = "sid";
    cookie.value = "v";
    cookie.domain = "b.example";
    cookie.path = "/";
    cookie.host_only = 1;
    r->on_open(r->ctx, 8);
    r->on_page(r->ctx, "https://b.example");
    r->on_info(r->ctx, "user-agent", "UA/1");
    r->on_info(r->ctx, "final-url", "https://b.example/home");
    r->on_cookie(r->ctx, &cookie);
    r->on_finished(r->ctx, 8, HTS_BL_RESULT_DONE_WINDOW);
    return HTS_BL_RESULT_DONE_WINDOW;
  case FakeBrowserGone:
    r->on_open(r->ctx, 9);
    r->on_page(r->ctx, "https://c.example");
    r->on_finished(r->ctx, 9, HTS_BL_RESULT_BROWSER_GONE);
    return HTS_BL_RESULT_BROWSER_GONE;
  case FakeRefused:
    break;
  case FakeNested:
    r->on_open(r->ctx, 10);
    fake.script = FakeHarvests;
    fake.nested = browserLoginRun(NULL, "https://e.example", "p", inner);
    browserLoginCloseOpen();
    r->on_finished(r->ctx, 10, HTS_BL_RESULT_DISCARDED);
    return HTS_BL_RESULT_DISCARDED;
  case FakeNoFinish:
    r->on_open(r->ctx, 11);
    return HTS_BL_RESULT_DONE_BUTTON;
  }
  return HTS_BL_RESULT_BUSY;
}

static void HTS_BL_CALL fakeClose(hts_browser_login_id id, int32_t mode) {
  fake.closes++;
  fake.closedId = id;
  fake.closeMode = mode;
}

static int32_t HTS_BL_CALL fakeForget(const char *profile, int32_t mode, uint32_t) {
  fake.busyInForget = browserLoginBusy();
  fake.forgot = profile;
  fake.forgotMode = mode;
  return HTS_BL_RESULT_DEFERRED;
}

static int WINAPI fakeBox(HWND, LPCSTR, LPCSTR, UINT) {
  fake.busyInBox = browserLoginBusy();
  return IDOK;
}

/* Plays SCRIPT through browserLoginRun() into GOT, and returns its result. */
static int32_t fakeLogin(FakeScript script, BrowserLoginHarvest &got) {
  fake.script = script;
  return browserLoginRun(NULL, "https://a.example", "p", got);
}

#define HOST_CHECK(cond, what)                                                           \
  do {                                                                                   \
    nchecks++;                                                                           \
    if (!(cond)) {                                                                       \
      err->Format("check %d: %s", nchecks, what);                                        \
      ok = FALSE;                                                                        \
      goto done;                                                                         \
    }                                                                                    \
  } while(0)

// see browser-login.h
int browserLoginHostCheckCases(CString *err) {
  const BOOL savedAsked = asked;
  const BrowserLoginState savedState = state;
  const hts_browser_login_api *const savedApi = api;
  hts_browser_login_api table, bad;
  int nchecks = 0;
  BOOL ok = TRUE;

  memset(&table, 0, sizeof(table));
  table.size = (uint32_t) sizeof(table);
  table.abi = HTS_BROWSER_LOGIN_ABI;
  table.available = fakeAvailable;
  table.run = fakeRun;
  table.close = fakeClose;
  table.forget = fakeForget;
  fake.closes = 0;
  fake.forgot.Empty();
  asked = TRUE;
  state = BrowserLoginReady;
  api = &table;
  showBox = fakeBox;

  HOST_CHECK(tableUsable(&table), "a full table is refused");
  bad = table;
  bad.available = NULL;
  HOST_CHECK(!tableUsable(&bad), "a table missing available() is taken");
  bad = table;
  bad.run = NULL;
  HOST_CHECK(!tableUsable(&bad), "a table missing run() is taken");
  bad = table;
  bad.close = NULL;
  HOST_CHECK(!tableUsable(&bad), "a table missing close() is taken");
  bad = table;
  bad.forget = NULL;
  HOST_CHECK(!tableUsable(&bad), "a table missing forget() is taken");
  bad = table;
  bad.size = (uint32_t) HTS_BL_API_SIZE_1 - 1;
  HOST_CHECK(!tableUsable(&bad), "a table shorter than ABI 1 is taken");
  bad = table;
  bad.abi = HTS_BROWSER_LOGIN_ABI + 1;
  HOST_CHECK(!tableUsable(&bad), "a table of another ABI is taken");
  HOST_CHECK(!tableUsable(NULL), "no table is taken");

  HOST_CHECK(!browserLoginBusy(), "busy before any login");
  browserLoginCloseOpen();
  HOST_CHECK(fake.closes == 0, "close() called with no login open");
  {
    BrowserLoginHarvest got;
    const int32_t result = fakeLogin(FakeHostCloses, got);
    HOST_CHECK(result == HTS_BL_RESULT_DISCARDED && !browserLoginHarvested(result),
               "a discarded login counts as one");
    HOST_CHECK(fake.busyInRun, "not busy while run() pumps");
    HOST_CHECK(fake.closes == 1 && fake.closedId == 7
               && fake.closeMode == HTS_BL_CLOSE_DISCARD,
               "close-open did not discard the open login");
    HOST_CHECK(got.pages.GetSize() == 0 && got.finalUrl.IsEmpty(),
               "a discarded login left its sites or address behind");
    HOST_CHECK(!browserLoginBusy(), "still busy after a discarded login");
  }
  {
    BrowserLoginHarvest got;
    const int32_t result = fakeLogin(FakeHarvests, got);
    HOST_CHECK(browserLoginHarvested(result), "the close button lost the login");
    HOST_CHECK(got.cookies.GetSize() == 1 && got.cookies[0].name == "sid"
               && got.cookies[0].raw.expires == -1,
               "the harvested cookie did not arrive whole");
    HOST_CHECK(got.pages.GetSize() == 1 && got.userAgent == "UA/1"
               && got.finalUrl == "https://b.example/home",
               "the harvest lost its sites, agent or address");
    /* Runs the real engine, which counts a session cookie sent as 0 as expired. */
    const BrowserLoginCookie session = got.cookies[0];
    BrowserLoginBundleInfo made = browserLoginMakeBundle(got, BrowserLoginCheckOnly, CString());
    HOST_CHECK(made.ok && made.cookies == 1 && made.dropped == 0,
               "the engine did not keep the harvested session cookie");
    BrowserLoginHarvest pathless = got;
    pathless.cookies.RemoveAll();
    BrowserLoginCookie bare = session;
    bare.path = "";
    pathless.cookies.Add(bare);
    made = browserLoginMakeBundle(pathless, BrowserLoginCheckOnly, CString());
    HOST_CHECK(made.ok && made.cookies == 1 && made.dropped == 0,
               "the engine dropped a cookie the browser gave no path");
    BrowserLoginCookie expired = session;
    expired.name = "old";
    expired.raw.expires = 1;
    got.cookies.Add(expired);
    made = browserLoginMakeBundle(got, BrowserLoginCheckOnly, CString());
    HOST_CHECK(made.ok && made.cookies == 1 && made.dropped == 1,
               "the engine's count of left-out cookies did not reach the GUI");
    /* Cookies of the start site that overflow the jar refuse the whole bundle. */
    BrowserLoginHarvest full = got;
    full.cookies.RemoveAll();
    for(int i = 0 ; i < 12 ; i++) {
      BrowserLoginCookie big = session;

      big.name.Format("big%d", i);
      big.value = CString('v', 3000);
      full.cookies.Add(big);
    }
    made = browserLoginMakeBundle(full, BrowserLoginCheckOnly, CString());
    HOST_CHECK(!made.ok && made.error.Find("jar") >= 0,
               "the engine took start-site cookies that overflow its jar");
    browserLoginCloseOpen();
    HOST_CHECK(fake.closes == 1, "close() called on a login that ended");
  }
  {
    BrowserLoginHarvest got;
    const int32_t result = fakeLogin(FakeBrowserGone, got);
    HOST_CHECK(!browserLoginHarvested(result) && got.pages.GetSize() == 0,
               "a dead browser left a login behind");
  }
  {
    BrowserLoginHarvest got;
    const int32_t result = fakeLogin(FakeRefused, got);
    HOST_CHECK(result == HTS_BL_RESULT_BUSY && !browserLoginBusy(),
               "a refused open() left the host busy");
  }
  {
    BrowserLoginHarvest got;
    (void) fakeLogin(FakeNested, got);
    HOST_CHECK(fake.nested == HTS_BL_RESULT_BUSY, "a nested login reached the helper");
    HOST_CHECK(fake.closes == 2 && fake.closedId == 10,
               "a nested login lost the open login's id");
  }
  {
    BrowserLoginHarvest got;
    (void) fakeLogin(FakeNoFinish, got);
    HOST_CHECK(!browserLoginBusy(), "a login with no on_finished left the host busy");
  }
  fake.busyInBox = FALSE;
  (void) browserLoginMessageBox(NULL, "", MB_OK);
  HOST_CHECK(fake.busyInBox && !browserLoginBusy(), "a login box did not count as busy");

  browserLoginForgetAtExit("C:\\no\\such\\profile");
  HOST_CHECK(fake.forgot == "C:\\no\\such\\profile"
             && fake.forgotMode == HTS_BL_PROFILE_KEEP && fake.busyInForget,
             "the exit did not have the helper forget the profile");
  HOST_CHECK(!browserLoginBusy(), "still busy after forget()");
  fake.forgot.Empty();
  state = BrowserLoginMissing;
  browserLoginForgetAtExit("C:\\no\\such\\profile");
  HOST_CHECK(fake.forgot.IsEmpty(), "the exit called a helper that never loaded");

done:
  asked = savedAsked;
  state = savedState;
  api = savedApi;
  showBox = MessageBoxA;
  openId = 0;
  pumping = 0;
  dialogs = 0;
  return ok ? nchecks : 0;
}
