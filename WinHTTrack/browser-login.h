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

#ifndef WHTT_BROWSER_LOGIN_LOADER_H
#define WHTT_BROWSER_LOGIN_LOADER_H

/* The engine's browser login API, which WhttBrowserLogin.dll implements on WebView2. */
#include "htsbrowserlogin.h"

/* CookieRecord, which is what a harvested cookie becomes on this side. */
#include "cookie-file.h"

/* Windows 7 stops at BrowserLoginNotLoadable, which is the designed answer there. */
enum BrowserLoginState {
  BrowserLoginReady,
  BrowserLoginMissing, /* nothing of that name beside the program */
  BrowserLoginNotLoadable,  /* Windows 7, or a file we cannot run */
  BrowserLoginNoExport,
  BrowserLoginWrongAbi      /* a DLL serving another HTS_BROWSER_LOGIN_ABI */
};

/* Loads the helper on the first call and keeps the answer. Only the UI thread may call
   it, which is also what keeps the cached answer safe. */
BrowserLoginState browserLoginLoad(void);

/* Returns a string literal naming STATE, for a user or for --selftest. */
const char *browserLoginWhy(BrowserLoginState state);

/* Is a WebView2 runtime installed? FALSE unless the helper is ready. VERSION, when
   given, takes the runtime's version and is never left empty on TRUE. */
BOOL browserLoginRuntime(char *version, size_t version_size);

/* What one browser login brought back. The cookies are the whole profile, not one
   site's, because a login that crosses two hosts leaves the cookie that matters on the
   host nobody asked about. */
struct BrowserLoginHarvest {
  CSimpleArray<CookieRecord> cookies;
  CString userAgent;
  /* Where the user ended up. This is the address to crawl, because navigating to it by
     hand is what the browser was opened for. */
  CString finalUrl;
  /* The scheme, host and port of every site that answered the browser, in UTF-8. The
     cookies of these sites go in the bundle too, because a login often signs in on
     another site. */
  CSimpleArray<CString> pages;
  /* The bundle the engine names this login, in UTF-8, set once the browser closes. */
  CString bundleName;
};

/* Opens the browser on URL with PARENT greyed out under it, and fills HARVEST once the
   user closes it. PROFILE is the folder the browser keeps its login in. Returns an
   HTS_BL_RESULT_* code. */
int32_t browserLoginRun(HWND parent, const CString &url, const CString &profile,
                        BrowserLoginHarvest &harvest);

/* Did RESULT harvest cookies? Done, the window's close button and a host close all do. */
BOOL browserLoginHarvested(int32_t result);

/* Returns a string literal naming RESULT, for a user or for --selftest. */
const char *browserLoginRunWhy(int32_t result);

/* Is a login window open, a call into the helper running, or a login dialog up? The
   main window must not be destroyed meanwhile. UI thread only. */
BOOL browserLoginBusy(void);

/* Asks the open login window, if any, to close and keep nothing. It returns at once, and
   the login ends later, so a caller polls browserLoginBusy() on a timer, calling this
   again on each tick. Never wait for the end inside a callback. */
void browserLoginCloseAll(void);

/* A message box for a login, owned by PARENT, the window the login was parented to, and
   application-modal. browserLoginBusy() is TRUE while it is up. */
int browserLoginMessageBox(HWND parent, LPCSTR text, UINT flags);

/* The page the browser opens first: the first address of URLS, given the scheme the
   crawl would give it. Empty when URLS holds no address. */
CString browserLoginStartUrl(const CString &urls);

/* Returns the page a login opens: the address of BOX under CARET, else the first one.
   Sets [*begin, *end) to that address, or both to the end of BOX and returns empty when
   BOX has none. */
CString browserLoginPickAddress(const CString &box, int caret, int *begin, int *end);

/* Returns BOX with URL in place of [BEGIN, END), or on a line of its own when that range
   is empty. */
CString browserLoginSplice(const CString &box, int begin, int end, const CString &url);

/* What of a landed address may be kept. The browser can finish holding a secret in the
   URL, and the address box is saved into the project's winprofile.ini in clear. Returns
   empty when the address must not be kept at all. */
CString browserLoginSafeUrl(const CString &landed);

/* Did the browser end up on another host than the one the login started from? A
   leading "www." is not a difference. FALSE when either address carries no host, because
   an empty address box asked for no particular site. */
BOOL browserLoginMovedHost(const CString &startUrl, const CString &landedUrl);

/* The folder one run's browser keeps its profile in. It holds a live signed-in session,
   so it lives outside any project, under LOCALAPPDATA, and is deleted when the program
   closes. RUN is the process id, which is what lets a sweep tell an abandoned profile
   from one another copy of the program is using. Empty when LOCALAPPDATA is. */
CString browserLoginProfileDir(const CString &localAppData, unsigned long run);

/* The folder those sit in, which is what the sweep walks. */
CString browserLoginProfileRoot(const CString &localAppData);

/* Is NAME a profile folder of ours, and which run left it? FALSE for anything else, so
   a sweep never removes a folder it did not create. */
BOOL browserLoginStaleProfile(const CString &name, unsigned long *run);

/* Removes a profile folder, best effort. The browser process outlives the window it
   drew, so this often fails and browserLoginSweepProfiles() is what finally gets it. */
void browserLoginForgetProfile(const CString &dir);

/* Has the helper forget the profile folder DIR at exit, which waits a bounded time for
   the browser to let go of it. Falls back to browserLoginForgetProfile() when no login
   loaded the helper. Call it once no window of the program is left. */
void browserLoginForgetAtExit(const CString &dir);

/* Removes every profile left by a run that is no longer going. Call it at startup: a
   profile holds a signed-in session, and a crash would otherwise leave one for ever. */
void browserLoginSweepProfiles(void);

/* Returns TEXT, given in the ANSI codepage, as the UTF-8 the engine and the DLL read. */
CString browserLoginUtf8(const CString &text);

/* A test stands in for hts_bundle_names_in_use() and hts_bundle_names_free() here. */
typedef int (*BrowserLoginNamesLister)(const char *urls, const char *list_file,
                                       char ***names, char *error, size_t error_size);
typedef void (*BrowserLoginNamesFree)(char **names);
/* Writes held login INDEX, and returns FALSE when that fails. */
typedef BOOL (*BrowserLoginWriter)(void *ctx, int index);

/* Asks LIST which bundle names BOX and the -%L file at LISTFILE use, both sent in UTF-8,
   then calls WRITE for each login of NAMES that LIST returned, in held order. LIST is not
   asked when NAMES is empty. Returns FALSE at the first failed write, or when LIST refuses
   the addresses, with REFUSED set to its reason. REFUSED is empty otherwise. */
BOOL browserLoginWriteHeld(const CSimpleArray<CString> &names, const CString &box,
                           const CString &listFile, BrowserLoginNamesLister list,
                           BrowserLoginNamesFree release, BrowserLoginWriter write,
                           void *ctx, CString *refused);

/* Returns the hosts of the http and https PAGES, in order, without repeats and
   comma-separated, as the engine takes them. PAGES and the result are UTF-8. */
CString browserLoginHostList(const CSimpleArray<CString> &pages);

/* Returns COOKIES as the cookies.txt the engine reads, in order, keeping under the
   engine's paste cap. DROPPED gets the number left out. */
CString browserLoginPasteText(const CSimpleArray<CookieRecord> &cookies, int *dropped);

/* Returns the engine's paste flags for a login. DRYRUN writes nothing, and MERGE updates
   the old bundle in place. */
unsigned int browserLoginPasteFlags(BOOL dryRun, BOOL merge);

/* Returns the user's own data folder, where a browser profile goes, or empty when the
   shell will not say. */
CString browserLoginUserDir(void);

/* The engine fills this in from a login. Strings are in the ANSI codepage unless said. */
struct BrowserLoginBundleInfo {
  BOOL ok;         /* FALSE when the engine refused the login, and ERROR says why */
  CString name;    /* UTF-8, as the engine compares it */
  CString url;     /* the address naming the bundle */
  CString error;
  CString note;    /* why the engine replaced the old bundle instead of merging it */
  int cookies;     /* the number the engine kept */
  int dropped;     /* the number left out, by us or by the engine */
  int lost;        /* the old scope domains a merge had no room for */
};

enum BrowserLoginBundleMode {
  BrowserLoginCheckOnly,  /* nothing is written, and FOLDER is not read */
  BrowserLoginWriteFile,
  BrowserLoginMergeFile   /* updates the old bundle in place, for a re-login */
};

/* Has the engine make the login bundle of HARVEST, and write it into FOLDER unless the
   mode is BrowserLoginCheckOnly. URL, in UTF-8, names the bundle, and NULL means the
   address the browser landed on. LOGIN is the bundle's login line in UTF-8, or NULL.
   NAME is the bundle name to write, or NULL to derive it from URL. */
BrowserLoginBundleInfo browserLoginMakeBundle(const BrowserLoginHarvest &harvest,
                                              BrowserLoginBundleMode mode,
                                              const CString &folder,
                                              const char *url = NULL,
                                              const char *login = NULL,
                                              const char *name = NULL);

/* TRANSLATED, or ENGLISH when the catalog does not carry the key. LANGSEL() answers an
   empty string for a key it does not know, and an empty message box tells nobody
   anything, so every call site that cannot keep its own text goes through this. */
const char *browserLoginText(const char *translated, const char *english);

/* Shared with --selftest. Returns the number of checks run, or zero with ERR set. */
int browserLoginCheckCases(CString *err);

/* --selftest: drives the host side through a stand-in helper table. Returns the number
   of checks run, or zero with ERR set. */
int browserLoginHostCheckCases(CString *err);

#endif
