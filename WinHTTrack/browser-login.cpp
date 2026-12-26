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

#include <shlobj.h>
#include <shlwapi.h>
#include <stdio.h>

/* Kept for the life of the process, because the browser the helper opens owns threads of
   its own. */
static BOOL asked = FALSE;
static BrowserLoginState state = BrowserLoginMissing;
static const hts_browser_login_api *api = NULL;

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
  if (table == NULL || table->abi != HTS_BROWSER_LOGIN_ABI || table->size < HTS_BL_API_SIZE_1) {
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

/* What one run() hands back through its callbacks, in UTF-8. */
struct RunState {
  BrowserLoginHarvest *harvest;
  CStringA agent, landed;
};

/* Takes one cookie out of the DLL. */
static int32_t HTS_BL_CALL takeCookie(void *ctx, const hts_browser_login_cookie *cookie) {
  BrowserLoginHarvest *const harvest = ((RunState *) ctx)->harvest;
  CookieRecord record;

  record.name = cookie->name;
  record.value = cookie->value;
  record.domain = cookie->domain;
  record.path = cookie->path;
  record.secure = cookie->secure ? TRUE : FALSE;
  record.expires = (double) cookie->expires;
  harvest->cookies.Add(record);
  return 1;
}

/* Takes the scheme, host and port of one site that answered the browser. */
static int32_t HTS_BL_CALL takePage(void *ctx, const char *site) {
  ((RunState *) ctx)->harvest->pages.Add(CString(site));
  return 1;
}

static void HTS_BL_CALL takeInfo(void *ctx, const char *key, const char *value) {
  RunState *const run = (RunState *) ctx;

  if (strcmp(key, "user-agent") == 0)
    run->agent = value;
  else if (strcmp(key, "final-url") == 0)
    run->landed = value;
}

/* run() returns the result itself, so nothing is left to do here. */
static void HTS_BL_CALL takeFinished(void *, hts_browser_login_id, int32_t) {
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

  texts[HTS_BL_TEXT_TITLE] = wantTitle.IsEmpty() ? "WinHTTrack - log in with a browser"
                                                 : (LPCSTR) wantTitle;
  texts[HTS_BL_TEXT_GO] = wantGo.IsEmpty() ? NULL : (LPCSTR) wantGo;
  texts[HTS_BL_TEXT_DONE] = wantDone.IsEmpty() ? NULL : (LPCSTR) wantDone;
  texts[HTS_BL_TEXT_CLEAR] = wantClear.IsEmpty() ? NULL : (LPCSTR) wantClear;
  run.harvest = &harvest;
  memset(&request, 0, sizeof(request));
  request.size = (uint32_t) sizeof(request);
  request.profile_mode = HTS_BL_PROFILE_KEEP;
  request.parent = parent;
  request.url = wantUrl.IsEmpty() ? NULL : (LPCSTR) wantUrl;
  request.profile = wantProfile.IsEmpty() ? NULL : (LPCSTR) wantProfile;
  request.texts = texts;
  request.text_count = sizeof(texts) / sizeof(texts[0]);
  request.ctx = &run;
  request.on_page = takePage;
  request.on_info = takeInfo;
  request.on_cookie = takeCookie;
  request.on_finished = takeFinished;

  const int32_t result = api->run(&request);

  if (browserLoginHarvested(result)) {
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
  /* The cookies are UTF-8 as the DLL gave them, and the rest is in the ANSI codepage. */
  const CString paste = browserLoginPasteText(harvest.cookies, &info.dropped);
  const CString agent = browserLoginUtf8(harvest.userAgent);
  const CString landed = browserLoginUtf8(browserLoginSafeUrl(harvest.finalUrl));
  const CString dir = dryRun ? CString() : browserLoginUtf8(folder);
  const CString hosts = browserLoginHostList(harvest.pages);
  hts_bundle_args args;
  hts_paste_result result;

  memset(&args, 0, sizeof(args));
  args.size = sizeof(args);
  args.paste = paste;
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
  info.dropped += result.dropped;
  return info;
}
