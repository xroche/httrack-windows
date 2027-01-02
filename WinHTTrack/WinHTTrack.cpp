/* ------------------------------------------------------------ */
/*
HTTrack Website Copier, Offline Browser for Windows and Unix
Copyright (C) 1998 Xavier Roche and other contributors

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
// WinHTTrack.cpp : Defines the class behaviors for the application.
//

#include "stdafx.h"
#include "WinHTTrack.h"

#include "Shell.h"

#include "wid1.h"
#include "maintab.h"
#include "winprofile-bind.h"

#include "MainFrm.h"
#include "splitter.h"
#include "about.h"

#include "WinHTTrackDoc.h"
#include "WinHTTrackView.h"

#include "inprogress.h"

#include "CrashReport.h"
#include "DarkMode.h"
#include "SignatureCheck.h"
#include "Unofficial.h"
#include "browser-login.h"
#include "cookie-file.h"
#include "catch-session.h"
#include "relogin.h"
#include "default-base-path.h"
#include <shlobj.h>
#include "version.h"

#include <shlwapi.h>   /* AssocQueryStringA, for what the shell resolves .whtt to */
#include <vsstyle.h>   /* CBS_*, for the dark glyph-state check */

// KB955045 (http://support.microsoft.com/kb/955045)
// To execute an application using this function on earlier versions of Windows
// (Windows 2000, Windows NT, and Windows Me/98/95), then it is mandatary to #include Ws2tcpip.h
// and also Wspiapi.h. When the Wspiapi.h header file is included, the 'getaddrinfo' function is
// #defined to the 'WspiapiGetAddrInfo' inline function in Wspiapi.h. 
#include <ws2tcpip.h>
#include <Wspiapi.h>
#ifndef getaddrinfo
#error getaddrinfo "should be defined"
#define getaddrinfo WspiapiGetAddrInfo
#endif

/* HTS - HTTRACK */
extern "C" {
  #include "HTTrackInterface.h"
  //#include "htsbase.h"
  //#include "htsglobal.h"
  //#include "htsthread.h"
};
#include <Ws2tcpip.h>

#ifdef _DEBUG
#define new DEBUG_NEW
#undef THIS_FILE
static char THIS_FILE[] = __FILE__;
#endif

//
#include "DialogContainer.h"
#include "InfoUrl.h"

// No DoModal() outside the main thread!
#include "wizard2.h"
#include "WizLinks.h"
#include "XSHBrowseForFolder.h"


extern Wid1* dialog1;
extern CMainTab* maintab;
extern Cinprogress* inprogress;
extern CShellApp* CShellApp_app;
extern int termine;
extern int termine_requested;
extern int soft_term_requested;
extern int shell_terminated;
extern int HTTRACK_result;
extern InpInfo SInfo;
extern CInfoUrl* _Cinprogress_inst;
extern int LibRasUse;

/*extern "C" {
  char* hts_rootdir(char* file);
};*/


// rmdir
#include <direct.h>

// linput
/*extern "C" {
  void linput(FILE* fp,char* s,int max);
  void linput_trim(FILE* fp,char* s,int max);
  void linput_cpp(FILE* fp,char* s,int max);
};*/

/* WinHTTrack refresh Mutex */
HANDLE WhttMutex;

/* Location */
const char* WhttLocation="";


// HTTrack main vars
HWND App_Main_HWND;
CSplitterFrame* this_CSplitterFrame=NULL;
HICON httrack_icon;
// Helper
LaunchHelp* HtsHelper=NULL;

// dirtreeview
#include "DirTreeView.h"
extern CDirTreeView* this_DirTreeView;

// New Project
#include "NewProj.h"
extern CNewProj* dialog0;


// InfoEnd
#include "infoend.h"
extern Cinfoend* this_Cinfoend;

// Pointeur sur nous
CWinHTTrackApp* this_app=NULL;

// fexist
extern "C" int fexist(const char*);

/////////////////////////////////////////////////////////////////////////////
// CWinHTTrackApp

BEGIN_MESSAGE_MAP(CWinHTTrackApp, CWinApp)
	//{{AFX_MSG_MAP(CWinHTTrackApp)
	ON_COMMAND(ID_APP_ABOUT, OnAppAbout)
	ON_COMMAND(ID_FILE_SAVE, OnFileSave)
	ON_COMMAND(ID_FILE_SAVE_AS, OnFileSaveAs)
	ON_COMMAND(ID_FILE_MRU_FILE1, OnFileMruFile1)
	//}}AFX_MSG_MAP
  ON_COMMAND(wm_ViewRestart,OnViewRestart)
  ON_COMMAND(wm_WizRequest2,OnWizRequest2)
  ON_COMMAND(wm_WizRequest3,OnWizRequest3)
	// Standard file based document commands
	//ON_COMMAND(ID_FILE_WIZARD, OnWizard)
	ON_COMMAND(ID_FILE_NEW, OnFileNew)
	ON_COMMAND(ID_FILE_OPEN, OnFileOpen)
	ON_COMMAND(ID_FILE_DELETE_PROJ, OnFileDelete)
	ON_COMMAND(ID_FILE_BROWSE_SIT, OnBrowseWebsites)
  ON_COMMAND(IDC_langprefs,Onipabout)
  ON_COMMAND(ID_ABOUT,Onipabout)
  ON_COMMAND(ID_UPDATE,OnUpdate)
	ON_COMMAND(ID_HELP_FINDER,OnHelpInfo2)
	ON_COMMAND(ID_HELP,OnHelpInfo2)
	//ON_COMMAND(ID_CONTEXT_HELP,OnContextHelp)
	ON_COMMAND(ID_DEFAULT_HELP,OnHelpInfo2)
  // Forward to inprogress
  ON_BN_CLICKED(ID_LOAD_OPTIONS,FwOnLoadprofile)
  ON_BN_CLICKED(ID_FILE_SAVE_OPTIONS_AS,FwOnSaveprofile)
	ON_BN_CLICKED(ID_LoadDefaultOptions, FwOnLoaddefault)
	ON_BN_CLICKED(ID_SaveDefaultOptions, FwOnSavedefault)
	ON_BN_CLICKED(ID_ClearDefaultOptions,FwOnResetdefault)
  //
  ON_BN_CLICKED(ID_WINDOW_HIDE,FwOnhide)
  //
	ON_BN_CLICKED(ID_OPTIONS_MODIFY,FwOnModifyOpt)
	ON_BN_CLICKED(ID_FILE_PAUSE,FwOnPause)
	ON_BN_CLICKED(ID_LOG_VIEWLOG,FwOniplogLog)
	ON_BN_CLICKED(ID_LOG_VIEWERRORLOG,FwOniplogErr)
	ON_BN_CLICKED(ID_LOG_VIEWTRANSFERS,FwOnViewTransfers)
END_MESSAGE_MAP()

/////////////////////////////////////////////////////////////////////////////
// CWinHTTrackApp construction

CWinHTTrackApp::CWinHTTrackApp()
{
  // HTTrack inits
  CreateMutex(NULL, FALSE, "WinHTTrack_RUN");
  WhttOptInit();
  HtsHelper = new LaunchHelp();
}

CWinHTTrackApp::~CWinHTTrackApp()
{
  DeleteTabs();
  delete HtsHelper;
  HtsHelper=NULL;
  WhttOptDestroy();
}

/////////////////////////////////////////////////////////////////////////////
// The one and only CWinHTTrackApp object

CWinHTTrackApp theApp;

/////////////////////////////////////////////////////////////////////////////
// CWinHTTrackApp initialization

int Eval_Exception( void );

int Eval_Exception ( int n_except )
{
    AfxMessageBox("error");

    return 0;
}

#include "mmsystem.h"

static void httrackErrorCallback(const char* msg, const char* file, int line) {
  CrashReportReport(msg, file, line);
}

/* How late --selftest's engine answers, and how much less than that the clock may read. */
#define SELFTEST_WAIT_MS 250
#define SELFTEST_SLACK_MS 50
/* What a wait whose answer is already there may spend. Tight on purpose, because a wait
   that ignored its bound and used one of its own would sit inside a loose window. */
#define SELFTEST_PROMPT_MS 150
/* What a wait for a late answer may spend on top of it. The poll steps 100 ms, so those
   land nearer 300 ms than 250. */
#define SELFTEST_LATE_SLACK_MS 500

/* The end-of-mirror callback and the results, both arriving late. */
static volatile int selftestEndCalled = 0;
static HANDLE selftestLateResults = NULL;
static DWORD WINAPI selftestEndLate(LPVOID) {
  Sleep(SELFTEST_WAIT_MS);
  selftestEndCalled = 1;
  SetEvent(selftestLateResults);
  return 0;
}

/* Runs the uninit callback of the option set ARG on its own thread. */
static DWORD WINAPI selftestUninit(LPVOID arg) {
  httrackp *const opt = (httrackp*) arg;

  opt->callbacks_fun->uninit.fun(opt->callbacks_fun->uninit.carg);
  return 0;
}

/* Arms both late signals and hands back the thread that will raise them. */
static HANDLE selftestStartLateEngine(void) {
  HANDLE late;

  selftestEndCalled = 0;
  ResetEvent(selftestLateResults);
  late = CreateThread(NULL, 0, selftestEndLate, NULL, 0, NULL);
  if (late == NULL) {
    fprintf(stderr, "FATAL: could not start the thread that ends the tested mirror\n");
    fflush(stderr);
    ExitProcess(3);
  }
  return late;
}

/* Runs one wait and checks its verdict and how long it took. Returns the checks it made,
   counted here rather than returned as a literal, which would drift from them (#147). */
static int checkEngineWait(const char *what, HANDLE ready, const volatile int *endCalled,
                           DWORD timeoutMs, BOOL wantWritten, DWORD leastMs, DWORD mostMs) {
  const DWORD t0 = GetTickCount();
  const BOOL written = waitForEngineResults(ready, endCalled, timeoutMs);
  const DWORD elapsed = GetTickCount() - t0;
  int nchecks = 0;

  if (written != wantWritten) {
    fprintf(stderr, "FATAL: %s was judged %s\n", what,
            wantWritten ? "still running, expected written" : "written, expected still running");
    fflush(stderr);
    ExitProcess(3);
  } else
    nchecks++;
  if (elapsed < leastMs || elapsed > mostMs) {
    fprintf(stderr, "FATAL: %s answered after %lu ms, wanted %lu to %lu\n", what,
            (unsigned long) elapsed, (unsigned long) leastMs, (unsigned long) mostMs);
    fflush(stderr);
    ExitProcess(3);
  } else
    nchecks++;
  return nchecks;
}

/* Calls CHECK once under every language's loaded catalog, then puts back the language and
   the catalog that were loaded. Returns how many languages it walked, and 0 when the
   roster never ended, which a caller must not read as "nothing to check". */
static int selftestWalkCatalogs(void (*check)(int lang, const char *name, void *ctx),
                                void *ctx) {
  const int LANG_SANE_MAX = 512;   /* lang.def ships a few dozen */
  const int saved = QLANG_T(-1);
  int i;

  for(i=0 ; i<LANG_SANE_MAX ; i++) {
    char name[1024];

    QLANG_T(i);
    name[0] = '\0';
    LANG_LOAD(name, sizeof(name));
    /* Past the last language. Never load that index: LANG_LOAD() falls back to English
       through LANG_T(0), which writes the choice to the registry. */
    if (name[0] == '\0')
      break;
    LANG_LOAD(NULL, 0);
    check(i, name, ctx);
  }
  QLANG_T(saved);
  LANG_LOAD(NULL, 0);
  return (i < LANG_SANE_MAX) ? i : 0;
}

/* How many languages a walk covered, and what its check counted in each. */
struct SelftestWalkCount {
  int nlangs, counted;
};

/* This holds every catalog list against the entry count the engine's table states. A
   translation one entry short leaves the combo missing rows, DDX then stores -1 for the
   row the user picked, and the setting is lost on reopen (#225). */
static void selftestCheckComboCounts(int lang, const char *name, void *ctx) {
  struct SelftestWalkCount *const got = (struct SelftestWalkCount *) ctx;
#define WP_COMBO_ROW(key, listdef) { key, listdef },
  const struct { const char *key; const char *entries; } combos[] = {
    WINPROFILE_LIST_COMBOS(WP_COMBO_ROW)
  };
#undef WP_COMBO_ROW
  int n = 0;

  for(int k=0 ; k<(int)(sizeof(combos)/sizeof(combos[0])) ; k++) {
    const int offered = countComboEntries(combos[k].entries);
    int base = 0, count = 0;

    if (!winprofileListRange(combos[k].key, &base, &count) || count != offered) {
      fprintf(stderr, "FATAL: the %s combo offers %d entries in %s (language %d),"
              " the table names %d\n", combos[k].key, offered, name, lang, count);
      fflush(stderr);
      ExitProcess(3);
    }
    n++;
  }
  if (n != WINPROFILE_LIST_COMBO_COUNT) {
    fprintf(stderr, "FATAL: %s holds %d catalog lists, expected %d\n", name, n,
            WINPROFILE_LIST_COMBO_COUNT);
    fflush(stderr);
    ExitProcess(3);
  }
  got->counted = n;
  got->nlangs++;
}

/* This holds IDC_build's rows against the structure table in Shell.h. That table is ours
   rather than the engine's, so the count is pinned. */
static void selftestCheckBuildRows(int lang, const char *name, void *ctx) {
  struct SelftestWalkCount *const got = (struct SelftestWalkCount *) ctx;
  const int offered = countComboEntries(LISTDEF_3);

  if (offered != BUILD_STRUCTURE_COUNT) {
    fprintf(stderr, "FATAL: IDC_build offers %d structures in %s (language %d),"
            " the table names %d\n", offered, name, lang, BUILD_STRUCTURE_COUNT);
    fflush(stderr);
    ExitProcess(3);
  }
  got->counted = offered;
  got->nlangs++;
}

/* A long host, so a scope row too narrow for its label loses the verb rather than a tail. */
static const char selftestScopeHost[] = "www.department-of-physics.example.ac.uk";

struct SelftestScopeFit {
  HWND dlg;
  int nlangs, nchecks;
};

static INT_PTR CALLBACK selftestNoDlgProc(HWND, UINT, WPARAM, LPARAM) {
  return FALSE;
}

/* This holds each IDD_wizard_lnk scope row to its label, because a clipped verb makes both
   rows read alike. A code page 1252 runner sees non-Latin scripts as '?', so only Latin
   ones are measured true to size. */
static void selftestCheckScopeFit(int lang, const char *name, void *ctx) {
  struct SelftestScopeFit *const fit = (struct SelftestScopeFit *) ctx;
  const struct { int id; const char *fmt; } rows[] = {
    { IDC_ch7, LANG(LANG_M11) }, { IDC_ch8, LANG(LANG_M10) }
  };

  for(int r=0 ; r<2 ; r++) {
    const HWND ctl = GetDlgItem(fit->dlg, rows[r].id);
    const CString label = WizScopeLabel(rows[r].fmt, selftestScopeHost);
    RECT box, text;
    LONG wrap;
    HDC dc;
    HGDIOBJ font;

    GetClientRect(ctl, &box);
    wrap = box.right - GetSystemMetrics(SM_CXMENUCHECK) - 4;   /* less the radio glyph */
    SetRect(&text, 0, 0, wrap, 0);
    dc = GetDC(ctl);
    font = SelectObject(dc, (HGDIOBJ) SendMessage(ctl, WM_GETFONT, 0, 0));
    DrawTextA(dc, label, -1, &text, DT_CALCRECT | DT_WORDBREAK);
    SelectObject(dc, font);
    ReleaseDC(ctl, dc);
    if (text.right > wrap || text.bottom > box.bottom) {
      fprintf(stderr, "FATAL: scope row %d needs %dx%d px in %s (language %d), it has %dx%d:"
              " '%s'\n", r, (int) text.right, (int) text.bottom, name, lang,
              (int) box.right, (int) box.bottom, (LPCSTR) label);
      fflush(stderr);
      ExitProcess(3);
    }
    fit->nchecks++;
  }
  fit->nlangs++;
}

/* Set by --selftest. Startup failures must then report on stderr and exit non-zero
   rather than raise a message box: nobody is there to click it, and a modal dialog
   would hang a headless run instead of failing it. */
int WhttSelfTest = 0;

/* A GUI-subsystem process has no console of its own, so borrow the caller's -- but
   only when stdout is not already going somewhere. If it has been redirected to a
   pipe or a file that handle is valid, and reopening CONOUT$ would throw the output
   away. */
void WhttEnsureConsole(void) {
  const HANDLE hout = GetStdHandle(STD_OUTPUT_HANDLE);
  if (hout == NULL || hout == INVALID_HANDLE_VALUE) {
    if (AttachConsole(ATTACH_PARENT_PROCESS)) {
      FILE *out = NULL;
      freopen_s(&out, "CONOUT$", "w", stdout);
      freopen_s(&out, "CONOUT$", "w", stderr);
    }
  }
}

/* The update URL, shared with --selftest so what goes on the wire is what a test reads.
   LANGUAGE_FILE, not LANGUAGE_NAME: the basename is ASCII and is what this parameter
   carried before 3.49.23 turned LANGUAGE_NAME into endonyms. */
static CString UpdateUrl() {
  CString st;
  st.Format(HTS_UPDATE_WEBSITE, 0, LANGUAGE_FILE);
  return st;
}

/* A portable copy never registers .whtt, an unpacked one does so that opening a project
   works, and an installed one obeys the setup's file-types task. */
static BOOL WhttShouldAssociate() {
  CWinApp *const pApp = AfxGetApp();
  return !WhttPortable()
    && (pApp->GetProfileInt("Interface","SetupRun",0) != 1
        || pApp->GetProfileInt("Interface","SetupHasRegistered",0) == 1);
}

/* The .whtt file type, in the values RegisterShellFileTypes() used to write. The last two
   come from the document template in WinHTTrack.rc, and --selftest checks them. */
#define WHTT_EXT ".whtt"
#define WHTT_PROGID "WinHTTrackProject"
#define WHTT_TYPENAME "WinHTTrack Project"
#define WHTT_CLASSES "Software\\Classes\\"
/* Where the machine-wide installer records {app}, under the same name SetRegistryKey uses. */
#define WHTT_MACHINE_KEY "Software\\WinHTTrack Website Copier\\WinHTTrack Website Copier"

/* Where is this copy of the program? GetModuleFileName reports truncation by filling the
   buffer rather than by failing, and a truncated path would open nothing. */
static BOOL WhttModulePath(CString &path) {
  char buff[MAX_PATH + 1];
  const DWORD len = GetModuleFileName(NULL, buff, sizeof(buff) / sizeof(buff[0]));
  if (len == 0 || len >= sizeof(buff) / sizeof(buff[0]))
    return FALSE;
  path = buff;
  return !path.IsEmpty();
}

/* Does root\subkey hold a non-empty REG_SZ under this name? Returns it in value. A NULL name
   reads the key's own default value. */
static BOOL WhttReadRegString(HKEY root, const char *const subkey, const char *const name,
                              CString &value) {
  HKEY hKey;
  if (RegOpenKeyEx(root, subkey, 0, KEY_QUERY_VALUE, &hKey) != ERROR_SUCCESS)
    return FALSE;
  char buff[MAX_PATH * 2];
  DWORD size = sizeof(buff) - 1, type = REG_NONE;   /* the spare byte is the terminator below */
  const BOOL got = RegQueryValueEx(hKey, name, NULL, &type, (LPBYTE) buff, &size) == ERROR_SUCCESS
    && type == REG_SZ;
  RegCloseKey(hKey);
  if (!got)
    return FALSE;
  buff[size] = '\0';   /* a REG_SZ need not carry its own terminator */
  value = buff;
  return !value.IsEmpty();
}

/* Writes one class value, creating the key it belongs to. A NULL name writes the key's own
   default value. */
static BOOL WhttSetClassValue(HKEY root, const CString &subkey, const char *const name,
                              const char *const value) {
  HKEY hKey;
  if (RegCreateKeyEx(root, subkey, 0, NULL, REG_OPTION_NON_VOLATILE, KEY_SET_VALUE, NULL,
                     &hKey, NULL) != ERROR_SUCCESS)
    return FALSE;
  const BOOL written =
    RegSetValueEx(hKey, name, 0, REG_SZ, (const BYTE*) value, (DWORD) strlen(value) + 1)
    == ERROR_SUCCESS;
  RegCloseKey(hKey);
  return written;
}

/* Writes the file type into one hive, HKEY_LOCAL_MACHINE for every account or HKEY_CURRENT_USER
   for this one, and stops at the first refusal. Never HKEY_CLASSES_ROOT, because that picks a hive
   per key. The extension could then land in HKLM naming a verb written to HKCU, which reads as
   registered and opens nothing for anybody else. */
static BOOL WhttWriteFileType(HKEY root) {
  CString module, command;
  if (!WhttModulePath(module))
    return FALSE;
  command.Format("\"%s\" \"%%1\"", (LPCSTR) module);
  if (!WhttSetClassValue(root, WHTT_CLASSES WHTT_PROGID, NULL, WHTT_TYPENAME)
      || !WhttSetClassValue(root, WHTT_CLASSES WHTT_PROGID "\\shell\\open\\command", NULL,
                            command))
    return FALSE;
  /* An extension another program answers for is left alone, as MFC left it. Read through the
     merged view, so a claim in either hive counts. */
  CString owner;
  if (WhttReadRegString(HKEY_CLASSES_ROOT, WHTT_EXT, NULL, owner) && owner != WHTT_PROGID)
    return TRUE;
  return WhttSetClassValue(root, WHTT_CLASSES WHTT_EXT, NULL, WHTT_PROGID)
    /* What puts "New > WinHTTrack Project" in the Explorer menu. */
    && WhttSetClassValue(root, WHTT_CLASSES WHTT_EXT "\\ShellNew", "NullFile", "");
}

/* The hive this copy belongs in. Only an administrator's install records its own directory under
   HKLM, so that value is what says this copy was installed for everyone. An elevated run proves
   nothing, and a copy unpacked inside one profile must not publish that path to the machine:
   every other account would resolve .whtt to a path it cannot even read. */
static HKEY WhttFileTypeRoot() {
  CString module, installed;
  if (!WhttModulePath(module)
      || !WhttReadRegString(HKEY_LOCAL_MACHINE, WHTT_MACHINE_KEY, "Path", installed))
    return HKEY_CURRENT_USER;
  const int at = module.ReverseFind('\\');
  if (at < 0)
    return HKEY_CURRENT_USER;
  if (installed.Right(1) == "\\")   /* the installer writes no trailing separator, but allow one */
    installed = installed.Left(installed.GetLength() - 1);
  return module.Left(at).CompareNoCase(installed) == 0 ? HKEY_LOCAL_MACHINE : HKEY_CURRENT_USER;
}

/* Which hive answers for .whtt once the shell has merged them: "user", "machine", or NULL when
   nothing opens it with this copy. */
static const char *WhttFileTypeHive() {
  CString module, shortModule, progid, command;
  if (!WhttModulePath(module))
    return NULL;
  if (!WhttReadRegString(HKEY_CLASSES_ROOT, WHTT_EXT, NULL, progid) || progid != WHTT_PROGID)
    return NULL;
  if (!WhttReadRegString(HKEY_CLASSES_ROOT, WHTT_PROGID "\\shell\\open\\command", NULL, command))
    return NULL;
  /* MFC registered the 8.3 path, so an older registration names this copy in short form. */
  char buff[MAX_PATH + 1];
  buff[0] = '\0';
  if (GetShortPathName(module, buff, sizeof(buff) / sizeof(buff[0])) != 0)
    shortModule = buff;
  module.MakeLower();
  shortModule.MakeLower();
  command.MakeLower();
  if (command[0] == '"')
    command = command.Mid(1);
  /* The command has to START with this module, or a wrapper that merely mentions it counts. */
  if (command.Find(module) != 0 && (shortModule.IsEmpty() || command.Find(shortModule) != 0))
    return NULL;
  /* The extension is what the shell looks up, so the hive holding it names the answer. */
  return WhttReadRegString(HKEY_CURRENT_USER, WHTT_CLASSES WHTT_EXT, NULL, progid)
    && progid == WHTT_PROGID ? "user" : "machine";
}

/* Registers .whtt and says which hive took it. A standard user cannot write HKLM, and MFC's
   RegisterShellFileTypes() dropped that refusal without a word, so nobody on the machine could
   open a project (#182). */
static const char *WhttAssociateFileType() {
  /* A working registration is left alone. A second user then gets no copy of it in a hive no
     uninstaller reaches. */
  const char *hive = WhttFileTypeHive();
  /* The installer's hive, then this user's own, which cannot be refused. Both attempts are
     judged the same way. */
  if (hive == NULL && WhttWriteFileType(WhttFileTypeRoot()))
    hive = WhttFileTypeHive();
  if (hive == NULL && WhttWriteFileType(HKEY_CURRENT_USER))
    hive = WhttFileTypeHive();
  return hive;
}

BOOL CWinHTTrackApp::InitInstance()
{
  BOOL dark = FALSE;

  /* Answer --version without bringing up the UI, so a smoke test can prove the
     binary actually starts. ExitProcess rather than returning FALSE: MFC would
     still run ExitInstance(), which calls hts_uninit() on an engine we never
     started. Nothing is initialised yet, so there is nothing to unwind. */
  /* __argv is only populated in an MBCS build, which this is; guard anyway so a
     future Unicode switch cannot turn this into a null dereference. */
  for (int i = 1; __argv != NULL && i < __argc; i++) {
    if (strcmp(__argv[i], "--dark") == 0) {
      dark = TRUE;   /* undocumented while the dark colours are unfinished */
    } else if (strcmp(__argv[i], "--version") == 0) {
      WhttEnsureConsole();
      printf("WinHTTrack %s (engine %s)\n", WINHTTRACK_VERSION, HTTRACK_VERSION);
      fflush(stdout);
      ExitProcess(0);
    } else if (strcmp(__argv[i], "--check-signature") == 0) {
      /* Who signed what, with the raw status: a support answer, and what proves in CI
         that a modified binary really is noticed. */
      WhttEnsureConsole();
      WhttSigReport(stdout, (i + 1 < __argc) ? __argv[i + 1] : NULL);
      ExitProcess(0);
    } else if (strcmp(__argv[i], "--selftest") == 0) {
      /* Carry on through the real startup and report from there. --version only
         proves the binary loads; it says nothing about whether the installation
         is complete, which is what actually broke. */
      WhttSelfTest = 1;
      WhttEnsureConsole();
    }
  }
  WhttDarkModeInit(dark);

  /* See <https://msdn.microsoft.com/library/ff919712> */
#if (defined(_WIN32) && (!defined(_DEBUG)))
  /* Before anything opens a browser: a crash or a kill leaves a signed-in profile
     behind, and this is the only thing that ever removes one. */
  browserLoginSweepProfiles();

  {
    /* Narrow the search to the application directory and System32; it matters most to
       the ZIP package, which people unpack into Downloads. Resolved and not imported: a
       Windows 7 without KB2533623 has no such export and would fail to load at all. */
#ifndef LOAD_LIBRARY_SEARCH_DEFAULT_DIRS
#define LOAD_LIBRARY_SEARCH_DEFAULT_DIRS 0x00001000
#endif
    BOOL (WINAPI*const k32_SetDefaultDllDirectories)(DWORD) =
      (BOOL (WINAPI *)(DWORD))
      GetProcAddress(GetModuleHandle("kernel32.dll"), "SetDefaultDllDirectories");
    if (k32_SetDefaultDllDirectories != NULL) {
      k32_SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
    }

    /* Still worth doing where the above is missing, and harmless where it is not.
    See KB 2389418
    "If this parameter is an empty string (""), the call removes the
    current directory from the default DLL search order" */
    BOOL (WINAPI*const k32_SetDllDirectoryA)(LPCSTR) = 
      (BOOL (WINAPI *)(LPCSTR))
      GetProcAddress(GetModuleHandle("kernel32.dll"), "SetDllDirectoryA");
    /* The old GetVersion() gate only existed to tolerate pre-Windows-2000, which
       the Windows 7 floor rules out; the call is deprecated, so drop it. */
    if (k32_SetDllDirectoryA != NULL && !k32_SetDllDirectoryA("")) {
      assertf(!"SetDllDirectory failed");
    }
  }
#endif

  /* No error messageboxes */
  SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOALIGNMENTFAULTEXCEPT | SEM_NOGPFAULTERRORBOX);

  /* Inits */
  CrashReportInit();
  hts_set_error_callback(httrackErrorCallback);
  hts_init();

  /* Refuse a libhttrack.dll whose structs our headers would misread. */
  {
    const char *const abi = HTS_ABI_CHECK();

    if (abi != NULL && WhttSelfTest) {
      fprintf(stderr, "FATAL: libhttrack.dll does not match: %s\n", abi);
      fflush(stderr);
      ExitProcess(3);
    } else if (abi != NULL) {
      CString msg;
      msg.Format("libhttrack.dll does not match this WinHTTrack (%s). Please reinstall WinHTTrack.",
                 abi);
      AfxMessageBox(msg, MB_ICONSTOP);
      ExitProcess(1);
    }
  }

  WhttMutex = CreateMutex(NULL,FALSE,NULL);

  /* Where the whole MFC profile lands; anything not portable keeps the HKCU key that older
     versions and the installer use. _tcsdup, not freet(): ~CWinApp free()s this pointer. */
  if (WhttPortable()) {
    free((void*) m_pszProfileName);
    m_pszProfileName = _tcsdup(WhttPortableIni());
  } else
    SetRegistryKey("WinHTTrack Website Copier");
  /* Silence would look like the settings were never saved. Not under --selftest, which
     has no one to dismiss a modal. */
  if (WhttPortableIniReadOnly() && !WhttSelfTest)
    AfxMessageBox("Settings cannot be saved: " + WhttPortableIni() + " is not writable.");
  LANG_INIT();    // petite init langue

  /* --selftest: everything that depends on the installed data files has now run
     (lang.def above all). Report and leave before any window appears. */
  if (WhttSelfTest) {
    // Only reachable by typing into a dialog, so test the MBCS->UTF-8 conversion here instead.
    {
      static const WCHAR wide[] = { 'c', 'a', 'f', 0x00E9, 0 };   /* cafe-acute */
      char ansi[16];
      /* skip where the codepage cannot hold it exactly */
      if (CopyTextWideToCPExact(ansi, sizeof(ansi), wide)) {
        int nchecks = 0;
        char *got = strdupt_utf8(ansi);   /* freet() nulls it, so not const */
        if (got == NULL || strcmp(got, "caf\xc3\xa9") != 0) {
          fprintf(stderr, "FATAL: MBCS->UTF-8 gave '%s', expected caf\xc3\xa9\n",
                  got != NULL ? got : "(null)");
          fflush(stderr);
          ExitProcess(3);
        } else
          nchecks++;
        freet(got);
        /* The install path is where a non-ASCII byte reaches the help URL. */
        {
          char dir[64];
          CString url;
          sprintfbuff(dir, "C:\\%s\\html\\", ansi);
          if (!BuildDocUrl(dir, "guide.html", url) || url != "file:///C:/caf%C3%A9/html/guide.html") {
            fprintf(stderr, "FATAL: non-ASCII help path gave '%s'\n", (LPCSTR) url);
            fflush(stderr);
            ExitProcess(3);
          } else
            nchecks++;
        }
        /* Printed after both checks, so neither can be dropped unnoticed. */
        printf("MBCS->UTF-8 ok on %d checks\n", nchecks);
      }
    }
    /* The options dialog during a mirror: every box reaches the engine as the command line
       spells it, and an emptied box restores the start value instead of keeping the old one. */
    {
      httrackp *const defaults = hts_create_opt();
      httrackp *const live = hts_create_opt();
      int nchecks = 0;
      const auto check = [&nchecks](bool ok, const char *what) {
        if (!ok) {
          fprintf(stderr, "FATAL: live options: %s\n", what);
          fflush(stderr);
          ExitProcess(3);
        }
        nchecks++;
      };
      live->state._hts_in_mirror = 1;   /* what hts_set_live_option() calls running */

      LiveOptionBoxes empty, full;
      full.testall = full.parseall = full.link = full.nopurge = full.noerrpage = TRUE;
      full.external = full.remtimeout = full.remslow = TRUE;
      full.sockets = "6";
      full.othermax = "1000";
      full.maxhtml = "2000";
      full.sizemax = "1000000";
      full.pausebytes = "500000";
      full.timeout = "30";
      full.rateout = "100";
      full.maxtime = "3600";
      full.maxrate = "20000";
      full.maxconn = "0.5";
      full.retry = "3";
      full.useragent = "Mozilla/5.0 (test)";
      CStringArray emptyArgs, fullArgs;
      LiveOptionArgs(empty, defaults, emptyArgs);
      LiveOptionArgs(full, defaults, fullArgs);
      for(INT_PTR i = 0 ; i < emptyArgs.GetSize() ; i++)
        check(hts_set_live_option(live, emptyArgs[i]) == HTS_LIVE_OK, emptyArgs[i]);
      for(INT_PTR i = 0 ; i < fullArgs.GetSize() ; i++)
        check(hts_set_live_option(live, fullArgs[i]) == HTS_LIVE_OK, fullArgs[i]);
      check((live->travel & HTS_TRAVEL_TEST_ALL) != 0, "full: test-all");
      check(live->parseall != 0, "full: parseall");
      check(live->nearlink != 0, "full: nearlink");
      check(!live->delete_old, "full: delete_old");
      check(!live->errpage, "full: errpage");
      check(live->external != 0, "full: external");
      check(live->hostcontrol == 3, "full: hostcontrol");
      check(live->maxsoc == 6, "full: maxsoc");
      check(live->maxfile_nonhtml == 1000, "full: maxfile_nonhtml");
      check(live->maxfile_html == 2000, "full: maxfile_html");
      check(live->maxsite == 1000000, "full: maxsite");
      check(live->fragment == 500000, "full: fragment");
      check(live->timeout == 30, "full: timeout");
      check(live->rateout == 100, "full: rateout");
      check(live->maxtime == 3600, "full: maxtime");
      check(live->maxrate == 20000, "full: maxrate");
      check(live->maxconn == 0.5f, "full: maxconn");
      check(live->retry == 3, "full: retry");
      check(strcmp(StringBuff(live->user_agent), "Mozilla/5.0 (test)") == 0, "full: user agent");

      /* each page member lands in its own box */
      {
        CMainTab tab("selftest");
        tab.m_option1.m_testall = TRUE;
        tab.m_option1.m_parseall = FALSE;
        tab.m_option1.m_link = TRUE;
        tab.m_option2.m_nopurge = TRUE;
        tab.m_option2.m_errpage = FALSE;
        tab.m_option2.m_external = TRUE;
        tab.m_option4.m_remt = TRUE;
        tab.m_option4.m_rems = FALSE;
        tab.m_option4.m_connexion = "5";
        tab.m_option4.m_timeout = "31";
        tab.m_option4.m_rate = "101";
        tab.m_option4.m_retry = "4";
        tab.m_option5.m_othermax = "1001";
        tab.m_option5.m_maxhtml = "2001";
        tab.m_option5.m_sizemax = "1000001";
        tab.m_option5.m_pausebytes = "500001";
        tab.m_option5.m_maxtime = "3601";
        tab.m_option5.m_maxrate = "20001";
        tab.m_option5.m_maxconn = "0.25";
        tab.m_option6.m_user = "Mozilla/5.0 (tab)";
        static const char *const want[] = {
          "-t", "-%P0", "-n", "-X0", "-o", "-x", "-H1", "-c5", "-m1001,2001", "-M1000001",
          "-G500001", "-T31", "-J101", "-E3601", "-A20001", "-%c0.25", "-R4",
          "-FMozilla/5.0 (tab)"
        };
        CStringArray got;
        LiveOptionArgs(liveOptionBoxesOf(tab), defaults, got);
        check(got.GetSize() == sizeof(want) / sizeof(want[0]), "page boxes: count");
        for(size_t i = 0 ; i < sizeof(want) / sizeof(want[0]) ; i++)
          check((INT_PTR) i < got.GetSize() && got[i] == want[i], want[i]);
      }

      /* an emptied box restores the start value instead of keeping the old limit */
      CStringArray applied, limited;
      LiveOptionBoxes b = empty;
      b.maxrate = "5000";
      b.maxtime = "60";
      b.sizemax = "1000";
      LiveOptionArgs(b, defaults, limited);
      check(SetLiveOptions(live, applied, limited).IsEmpty() && live->maxrate == 5000,
            "-A5000 not applied");
      check(live->maxtime == 60, "-E60 not applied");
      check(live->maxsite == 1000, "-M1000 not applied");
      check(SetLiveOptions(live, applied, emptyArgs).IsEmpty(), "clearing limits refused");
      check(live->maxrate == defaults->maxrate, "an emptied max rate kept the old one");
      check(live->maxtime <= 0, "an emptied max time kept the old one");
      check(live->maxsite <= 0, "an emptied max size kept the old one");

      /* no purge and no error pages are -X0 and -o0, as on the command line */
      check(SetLiveOptions(live, applied, fullArgs).IsEmpty(), "filled boxes refused");
      check(!live->delete_old, "no purge left delete_old on");
      check(!live->errpage, "no error pages left errpage on");
      check((live->travel & HTS_TRAVEL_TEST_ALL) != 0, "-t did not set test-all");
      check(SetLiveOptions(live, applied, emptyArgs).IsEmpty(), "unticked boxes refused");
      check(live->delete_old && live->errpage, "unticked boxes left a flag off");
      check((live->travel & HTS_TRAVEL_TEST_ALL) == 0, "-t0 did not clear test-all");

      /* the user is told about a cap and about a refused value */
      CStringArray capped, junk;
      b = empty;
      b.maxrate = "0";
      b.sockets = "20";
      LiveOptionArgs(b, defaults, capped);
      CString said = SetLiveOptions(live, applied, capped);
      check(said.Find("-A0") >= 0 && said.Find("-c20") >= 0, "a cap was not reported");
      check(live->maxrate > 0, "-A0 left the rate without its cap");
      check(live->maxsoc > 0 && live->maxsoc < 20, "-c20 was not capped");
      const int maxsoc = live->maxsoc;
      b = empty;
      b.sockets = "12abc";
      LiveOptionArgs(b, defaults, junk);
      said = SetLiveOptions(live, applied, junk);
      check(said.Find("refused") >= 0 && said.Find("-c12abc") >= 0, "-c12abc not reported");
      check(live->maxsoc == maxsoc, "-c12abc changed the sockets");

      /* a refused box still differs from the engine, so the next OK sends it again;
         the box taken beside it does not go again */
      live->maxrate = 1234;
      said = SetLiveOptions(live, applied, junk);
      check(said.Find("-c12abc") >= 0, "a refused box was not sent again");
      check(live->maxrate == 1234, "a box the engine took was sent again");

      /* an option whose box did not change is not sent again */
      check(SetLiveOptions(live, applied, fullArgs).IsEmpty(), "refilled boxes refused");
      live->timeout = 7;
      check(SetLiveOptions(live, applied, fullArgs).IsEmpty(), "an unchanged box reported");
      check(live->timeout == 7, "an unchanged box was sent");

      live->state._hts_in_mirror = 0;
      hts_free_opt(live);
      hts_free_opt(defaults);
      if (nchecks != 98) {
        fprintf(stderr, "FATAL: live options ran %d checks, expected 98\n", nchecks);
        fflush(stderr);
        ExitProcess(3);
      }
      printf("live options ok on %d checks\n", nchecks);
    }
    LANG_SELFTEST_DECODE();
    LANG_SELFTEST_ESCAPE_ORDER();
    /* An unescaped space truncates the path, and an unescaped '#' names a file rather
       than a section, since NTFS allows one in a filename. */
    {
      static const struct { const char* dir; const char* page; const char* want; } urls[] = {
        { "C:\\Program Files\\WinHTTrack\\html\\", "guide.html#win/opt-limits",
          "file:///C:/Program%20Files/WinHTTrack/html/guide.html#win/opt-limits" },
        { "C:\\h\\", "guide.html", "file:///C:/h/guide.html" },
        { "C:\\a#b\\", "guide.html#win", "file:///C:/a%23b/guide.html#win" },
        /* %2C, not %2c: the accented case below pins the hex case too, but it skips
           where the ANSI codepage cannot hold the accent. */
        { "C:\\a,b\\", "guide.html", "file:///C:/a%2Cb/guide.html" },
        { "\\\\srv\\share\\html\\", "guide.html#win", "file://srv/share/html/guide.html#win" },
        { NULL, NULL, NULL }
      };
      /* Counted in the else of each check, so deleting a check takes its count with it. */
      int nchecks = 0;
      for(int k=0 ; urls[k].dir != NULL ; k++) {
        CString url;
        if (!BuildDocUrl(urls[k].dir, urls[k].page, url) || url != urls[k].want) {
          fprintf(stderr, "FATAL: help URL for '%s%s' is '%s', expected '%s'\n",
                  urls[k].dir, urls[k].page, (LPCSTR) url, urls[k].want);
          fflush(stderr);
          ExitProcess(3);
        } else
          nchecks++;
      }
      printf("help URLs ok on %d checks\n", nchecks);
    }
    /* A click can reach global_opt while the engine thread frees it, which no --selftest
       run can stage, so pin what the guard decides from the pointer and the flag. */
    {
      httrackp *const opt = hts_create_opt();
      static const struct { int hasOpt; BOOL running; WhttOptState want; } states[] = {
        { 0, FALSE, WHTT_OPT_NONE },
        /* the clear can outrun the uninit callback that closes the flag */
        { 0, TRUE,  WHTT_OPT_NONE },
        { 1, FALSE, WHTT_OPT_IDLE },
        { 1, TRUE,  WHTT_OPT_LIVE }
      };
      int nchecks = 0;
      for(int k=0 ; k < (int) (sizeof(states)/sizeof(states[0])) ; k++) {
        const WhttOptState got = WhttOptStateOf(states[k].hasOpt ? opt : NULL, states[k].running);
        if (got != states[k].want) {
          fprintf(stderr, "FATAL: a %s pointer with the flag %s reads as state %d, expected %d\n",
                  states[k].hasOpt ? "live" : "cleared",
                  states[k].running ? "open" : "closed", got, states[k].want);
          fflush(stderr);
          ExitProcess(3);
        } else
          nchecks++;
      }
      hts_free_opt(opt);
      if (nchecks != 4) {
        fprintf(stderr, "FATAL: live opt guard ran %d checks, expected 4\n", nchecks);
        fflush(stderr);
        ExitProcess(3);
      }
      printf("live opt guard ok on %d checks\n", nchecks);
    }
    /* The progress list drawn from engine transfer rows, and the transfer Skip cancels. */
    {
      static hts_transfer rows[NStatsBuffer + 6];
      static t_StatsBuffer list[NStatsBuffer];
      int nchecks = 0;
      const auto check = [&nchecks](bool ok, const char *what) {
        if (!ok) {
          fprintf(stderr, "FATAL: transfer rows: %s\n", what);
          fflush(stderr);
          ExitProcess(3);
        }
        nchecks++;
      };
      const auto row = [](int r, int slot, hts_transfer_state state, int statuscode,
                          const char *adr, const char *fil) {
        memset(&rows[r], 0, sizeof(rows[r]));
        rows[r].struct_size = sizeof(rows[r]);
        rows[r].slot = slot;
        rows[r].id = 10 * slot + 1;
        rows[r].state = state;
        rows[r].statuscode = statuscode;
        rows[r].size_total = -1;
        strcpybuff(rows[r].url_adr, adr);
        strcpybuff(rows[r].url_fil, fil);
      };
      for (int r = 0; r < NStatsBuffer; r++)
        row(r, r, HTS_TRANSFER_RECEIVE, 200, "www.example.com", "/many.html");
      check(StatsBufferFill(list, NStatsBuffer, rows, NStatsBuffer) == NStatsBuffer,
            "a full list fills every row");
      /* engine order: the slot it waits on, then the others from the next slot on */
      row(0, 3, HTS_TRANSFER_DONE, 200, "www.example.com", "/dir/a.html");
      rows[0].current = HTS_TRUE;
      rows[0].size_done = 500;
      row(1, 4, HTS_TRANSFER_RECEIVE, 200, "www.example.com", "/b.html");
      rows[1].size_done = 300;
      rows[1].size_total = 1000;
      row(2, 5, HTS_TRANSFER_OTHER, 0, "www.example.com", "/never.html");
      row(3, 6, HTS_TRANSFER_DONE, 404, "www.example.com", "/gone.html");
      row(4, 7, HTS_TRANSFER_CONNECTING, 0, "file://", "/c:/x.html");
      row(5, 8, HTS_TRANSFER_REQUEST, 0, "www.example.com", "/r.html");
      row(6, 9, HTS_TRANSFER_DNS, 0, "www.example.com", "/d.html");
      row(7, 10, HTS_TRANSFER_TLS, 0, "www.example.com", "/t.html");
      row(8, 0, HTS_TRANSFER_KEEPALIVE, 0, "www.example.com", "/");
      row(9, 1, HTS_TRANSFER_FTP, 0, "abc://ftp.example.com", "/pub/f.zip");
      strcpybuff(rows[9].info, "RETR");
      row(10, 2, HTS_TRANSFER_RECEIVE, 200, "www.example.com", "/big.bin");
      rows[10].size_done = 10000;
      rows[10].size_total = 0;
      check(StatsBufferFill(list, NStatsBuffer, rows, 11) == 10, "11 rows, one unnamed, fill 10");
      static const int order[] = { 3, 4, 2, 7, 8, 9, 10, 0, 1, 6 };
      for (int i = 0; i < 10; i++) {
        check(list[i].slot == order[i] && list[i].id == (unsigned int) (10 * order[i] + 1),
              "rows run current, receiving, opening or idle, finished");
      }
      for (int i = 10; i < NStatsBuffer; i++)
        check(list[i].etat[0] == '\0' && list[i].nom[0] == '\0' && list[i].id == 0,
              "rows after the last filled one are cleared");
      check(strcmp(list[0].etat, LANG(LANG_F8)) == 0, "a 200 reads ready");
      check(list[0].size == 500 && list[0].sizetot == 500, "a finished file of unknown size reads full");
      check(strcmp(list[0].nom, "www.example.com/dir") == 0 && strcmp(list[0].fichier, "/a.html") == 0,
            "the name splits at the last slash");
      check(strcmp(list[1].etat, LANG(LANG_F4)) == 0, "a body read reads receiving");
      check(list[1].size == 300 && list[1].sizetot == 1000, "a known size is shown as is");
      check(list[2].size == 10000 % 8192 && list[2].sizetot == 8192, "a zero total size cycles");
      check(list[2].status == HTS_TRANSFER_RECEIVE, "the detail box gets the state");
      check(strcmp(list[3].etat, LANG(LANG_F6)) == 0, "connecting reads connect");
      check(strncmp(list[3].nom, "localhost/", 10) == 0, "file:// reads as localhost");
      check(strcmp(list[4].etat, LANG(LANG_F5)) == 0, "a request reads request");
      check(strcmp(list[5].etat, LANG(LANG_F7)) == 0, "a DNS lookup reads search");
      check(strcmp(list[6].etat, LANG(LANG_F6)) == 0, "a TLS handshake reads connect");
      check(strcmp(list[7].etat, LANG(LANG_F8)) == 0, "keep-alive reads ready");
      check(strcmp(list[8].etat, "abc: RETR") == 0, "FTP shows the URL's scheme and status text");
      check(list[9].etat[0] != '\0' && strcmp(list[9].etat, LANG(LANG_F8)) != 0
              && strcmp(list[9].etat, LANG(LANG_F9)) != 0, "a 404 reads as its status text");
      /* Skip cancels what the row showed when painted, even after the list moved on */
      static int cancelSlot;
      static unsigned int cancelId;
      static int cancelCalls;
      static hts_boolean cancelAnswer;
      const WhttCancelTransferFn fake = [](httrackp *, int slot, unsigned int id) -> hts_boolean {
        cancelSlot = slot;
        cancelId = id;
        cancelCalls++;
        return cancelAnswer;
      };
      static t_DrawnTransfer drawn[NStatsBuffer];
      httrackp *const opt = hts_create_opt();
      PaintDrawnRows(drawn, list, NStatsBuffer, false);
      check(StatsBufferFill(list, NStatsBuffer, rows + 3, 8) == 8 && list[1].slot != 4,
            "a refill moves another transfer into the row");
      cancelAnswer = HTS_TRUE;
      check(SkipDrawnRow(opt, drawn, NStatsBuffer, 1, fake) == WHTT_SKIP_QUEUED
              && cancelSlot == 4 && cancelId == 41, "Skip cancels the painted transfer");
      cancelAnswer = HTS_FALSE;
      check(SkipDrawnRow(opt, drawn, NStatsBuffer, 2, fake) == WHTT_SKIP_REFUSED
              && cancelSlot == 2 && cancelId == 21, "a refused cancel is reported");
      check(SkipDrawnRow(opt, drawn, NStatsBuffer, 10, fake) == WHTT_SKIP_NONE
              && SkipDrawnRow(NULL, drawn, NStatsBuffer, 1, fake) == WHTT_SKIP_NONE
              && SkipDrawnRow(opt, drawn, NStatsBuffer, NStatsBuffer, fake) == WHTT_SKIP_NONE
              && cancelCalls == 2, "an idle row, no mirror or a row past the list cancels nothing");
      PaintDrawnRows(drawn, list, NStatsBuffer, true);
      check(SkipDrawnRow(opt, drawn, NStatsBuffer, 0, fake) == WHTT_SKIP_SCAN && cancelCalls == 2,
            "Skip on the scan row cancels the scan");
      check(SkipDrawnRow(opt, drawn, NStatsBuffer, 1, fake) == WHTT_SKIP_REFUSED
              && cancelSlot == list[1].slot, "the rows under the scan row keep their transfers");
      PaintDrawnRows(drawn, list, NStatsBuffer, false);
      check(!drawn[0].scan && drawn[0].id == list[0].id, "row 0 shows its transfer once the scan ends");
      hts_free_opt(opt);
      /* a current slot in a state the GUI does not name gets no row */
      row(0, 5, HTS_TRANSFER_OTHER, 0, "www.example.com", "/odd.html");
      rows[0].current = HTS_TRUE;
      row(1, 6, HTS_TRANSFER_RECEIVE, 200, "www.example.com", "/next.html");
      check(StatsBufferFill(list, NStatsBuffer, rows, 2) == 1 && list[0].slot == 6,
            "an unnamed current slot is skipped");
      row(0, 1, HTS_TRANSFER_FTP, 0, "abcd://ftp.example.com", "/pub/f.zip");
      strcpybuff(rows[0].info, "RETR");
      check(StatsBufferFill(list, NStatsBuffer, rows, 1) == 1 && strcmp(list[0].etat, "ftp: RETR") == 0,
            "a scheme of four letters or more reads ftp");
      for (int r = 0; r < NStatsBuffer + 6; r++)
        row(r, r, HTS_TRANSFER_RECEIVE, 200, "www.example.com", "/many.html");
      check(StatsBufferFill(list, NStatsBuffer, rows, NStatsBuffer + 6) == NStatsBuffer,
            "more transfers than rows fill the list and stop");
      check(StatsBufferFill(list, NStatsBuffer, rows, 0) == 0 && list[0].etat[0] == '\0',
            "no transfer clears the list");
      if (nchecks != 42) {
        fprintf(stderr, "FATAL: transfer rows ran %d checks, expected 42\n", nchecks);
        fflush(stderr);
        ExitProcess(3);
      }
      printf("transfer rows ok on %d checks\n", nchecks);
    }
    /* Our sizes are each the caller's side: a bigger opt is an older DLL, a smaller one a newer. */
    {
      const size_t o = sizeof(httrackp), s = sizeof(hts_stat_struct), b = sizeof(lien_back),
                   k = sizeof(htsblk);
      const struct { size_t opt, back; BOOL accepted; } cases[] = {
        { o,     b,     TRUE },
        { o - 8, b,     TRUE },
        { o + 8, b,     FALSE },
        { o,     b + 8, FALSE }
      };
      int nchecks = 0;
      for(int i=0 ; i < (int) (sizeof(cases)/sizeof(cases[0])) ; i++) {
        const char *const abi = hts_abi_check(cases[i].opt, s, cases[i].back, k);
        if ((abi == NULL) != (cases[i].accepted != FALSE)) {
          fprintf(stderr, "FATAL: engine check on opt %u, lien_back %u gave '%s'\n",
                  (unsigned) cases[i].opt, (unsigned) cases[i].back, abi != NULL ? abi : "accepted");
          fflush(stderr);
          ExitProcess(3);
        } else
          nchecks++;
      }
      if (nchecks != 4) {
        fprintf(stderr, "FATAL: engine check ran %d checks, expected 4\n", nchecks);
        fflush(stderr);
        ExitProcess(3);
      }
      printf("engine check ok on %d checks\n", nchecks);
    }
    /* Same cases as tools/rules-split-test.cpp, now checked against the real MFC CString. */
    {
      CString err;
      const int nchecks = rulesSplitCheckCases(&err);

      if (nchecks == 0) {
        fprintf(stderr, "FATAL: rule splitting: %s\n", (LPCSTR) err);
        fflush(stderr);
        ExitProcess(3);
      }
      if (nchecks != 158) {
        fprintf(stderr, "FATAL: rule splitting ran %d checks, expected 158\n", nchecks);
        fflush(stderr);
        ExitProcess(3);
      }
      printf("rule splitting ok on %d checks\n", nchecks);
    }
    /* The words a launch refuses, asked of the engine this build ships. */
    {
      CString err;
      const int nchecks = launchCheckCases(&err);

      if (nchecks == 0) {
        fprintf(stderr, "FATAL: launch check: %s\n", (LPCSTR) err);
        fflush(stderr);
        ExitProcess(3);
      }
      if (nchecks != 46) {
        fprintf(stderr, "FATAL: launch check ran %d checks, expected 46\n", nchecks);
        fflush(stderr);
        ExitProcess(3);
      }
      printf("launch check ok on %d checks\n", nchecks);
    }
    /* Same cases as tools/cookie-file-test.cpp, now checked against the real MFC CString. */
    {
      CString err;
      const int nchecks = cookieFileCheckCases(&err);

      if (nchecks == 0) {
        fprintf(stderr, "FATAL: cookie file: %s\n", (LPCSTR) err);
        fflush(stderr);
        ExitProcess(3);
      }
      if (nchecks != 5) {
        fprintf(stderr, "FATAL: cookie file ran %d checks, expected 5\n", nchecks);
        fflush(stderr);
        ExitProcess(3);
      }
      printf("cookie file ok on %d checks\n", nchecks);
    }
    /* Same cases as tools/catch-session-test.cpp, over real Winsock and Win32 threads. */
    {
      CString err;
      WSADATA wsadata;
      int nchecks;

      if (WSAStartup(MAKEWORD(2, 2), &wsadata) != 0) {
        fprintf(stderr, "FATAL: url capture: no Winsock\n");
        fflush(stderr);
        ExitProcess(3);
      }
      nchecks = catchSessionCheckCases(&err);
      WSACleanup();
      if (nchecks == 0) {
        fprintf(stderr, "FATAL: url capture: %s\n", (LPCSTR) err);
        fflush(stderr);
        ExitProcess(3);
      }
      if (nchecks != 18) {
        fprintf(stderr, "FATAL: url capture ran %d checks, expected 18\n", nchecks);
        fflush(stderr);
        ExitProcess(3);
      }
      printf("url capture ok on %d checks\n", nchecks);
    }
    /* Same cases as tools/relogin-test.cpp. */
    {
      char err[256];
      const int nchecks = reloginCheckCases(err, sizeof(err));

      if (nchecks == 0) {
        fprintf(stderr, "FATAL: relogin: %s\n", err);
        fflush(stderr);
        ExitProcess(3);
      }
      if (nchecks != 43) {
        fprintf(stderr, "FATAL: relogin ran %d checks, expected 43\n", nchecks);
        fflush(stderr);
        ExitProcess(3);
      }
      printf("relogin ok on %d checks\n", nchecks);
    }
    /* Nothing but a run on a real Windows sees a lost export or a stale copy beside the
       exe. Whether a WebView2 runtime is installed is printed rather than required, so
       the CI step that runs this compares it against the registry itself. */
    {
      const BrowserLoginState st = browserLoginLoad();
      char runtime[HTS_BL_VERSION_MAX] = "";
      int nchecks = 0;
      BOOL have;

      /* Fatal even for the Windows 7 answer, because --selftest reports whether this
         installation is complete, and on Windows 7 nothing runs it. */
      if (st != BrowserLoginReady) {
        fprintf(stderr, "FATAL: browser login helper: %s\n", browserLoginWhy(st));
        fflush(stderr);
        ExitProcess(3);
      }
      nchecks++;
      have = browserLoginRuntime(runtime, sizeof(runtime));
      /* Either answer is fine, but it has to agree with the version it reported. */
      if (have && runtime[0] == '\0') {
        fprintf(stderr, "FATAL: browser login: a runtime was found with no version\n");
        fflush(stderr);
        ExitProcess(3);
      }
      nchecks++;
      if (!have && runtime[0] != '\0') {
        fprintf(stderr, "FATAL: browser login: no runtime, yet version '%s'\n", runtime);
        fflush(stderr);
        ExitProcess(3);
      }
      nchecks++;
      /* The DLL comes from another build than this exe often enough to check: an
         unterminated buffer would be read past its end by the printf below. */
      if (have && strnlen(runtime, sizeof(runtime)) >= sizeof(runtime)) {
        fprintf(stderr, "FATAL: browser login: the version came back unterminated\n");
        fflush(stderr);
        ExitProcess(3);
      }
      nchecks++;
      /* No count pinned here, unlike the blocks above: these four are counted one by one,
         so the workflow matcher is what notices one going missing. */
      printf("browser login ok on %d checks (%s)\n", nchecks,
             have ? runtime : "no WebView2 runtime");
    }
    /* Which page the browser opens, and whose jar it opens it with. Neither needs the
       helper, so they are checked apart from the block above. */
    {
      CString err;
      const int nchecks = browserLoginCheckCases(&err);

      if (nchecks == 0) {
        fprintf(stderr, "FATAL: browser login helpers: %s\n", (LPCSTR) err);
        fflush(stderr);
        ExitProcess(3);
      }
      if (nchecks != 101) {
        fprintf(stderr, "FATAL: browser login helpers ran %d checks, expected 101\n", nchecks);
        fflush(stderr);
        ExitProcess(3);
      }
      printf("browser login helpers ok on %d checks\n", nchecks);
    }
    /* The host's side of the helper contract. */
    {
      CString err;
      const int nchecks = browserLoginHostCheckCases(&err);

      if (nchecks == 0) {
        fprintf(stderr, "FATAL: browser login host: %s\n", (LPCSTR) err);
        fflush(stderr);
        ExitProcess(3);
      }
      if (nchecks != 32) {
        fprintf(stderr, "FATAL: browser login host ran %d checks, expected 32\n", nchecks);
        fflush(stderr);
        ExitProcess(3);
      }
      printf("browser login host ok on %d checks\n", nchecks);
    }
    /* A key the engine's catalog stops carrying shows the wrong label rather than
       failing, so CI reads it here. */
    {
      const struct { const char* name; const char* text; } keys[] = {
        { "LANG_LIVERULES", LANG(LANG_LIVERULES) },
        { "LANG_LIVERULESBAD", LANG(LANG_LIVERULESBAD) },
        { "LANG_PROFILEIGNORED", LANG(LANG_PROFILEIGNORED) },
        /* The two copies of "Start": the second resolves only while the text pass
           still increments. */
        { "LANG_J9", LANG(LANG_J9) },
        { "LANG_J13", LANG(LANG_J13) },
        /* The catalogs join on the ENGLISH TEXT, so rewording this one in lang.def
           without rewording the key line in all 30 drops the tooltip everywhere, in
           silence. The engine is rewording it, hence the pin. */
        { "LANG_COOKIEFILETIP", LANG(LANG_COOKIEFILETIP) },
        { NULL, NULL }
      };
      int nchecks = 0;
      for(int k=0 ; keys[k].name != NULL ; k++) {
        if (*keys[k].text == '\0') {
          fprintf(stderr, "FATAL: %s is missing from the language catalog\n", keys[k].name);
          fflush(stderr);
          ExitProcess(3);
        } else
          nchecks++;
      }
      printf("catalog keys ok on %d checks\n", nchecks);
    }
    /* Dark mode paints the check and radio glyphs itself, and the walk shoots one state
       per control, so pin the rest of the mapping here. */
    {
      static const struct { DWORD style; UINT state; int want; } glyphs[] = {
        { 0,           0,                               CBS_UNCHECKEDNORMAL },
        { 0,           BST_HOT,                         CBS_UNCHECKEDHOT },
        { 0,           BST_PUSHED,                      CBS_UNCHECKEDPRESSED },
        { WS_DISABLED, 0,                               CBS_UNCHECKEDDISABLED },
        { 0,           BST_CHECKED,                     CBS_CHECKEDNORMAL },
        { 0,           BST_CHECKED | BST_HOT,           CBS_CHECKEDHOT },
        { 0,           BST_CHECKED | BST_PUSHED,        CBS_CHECKEDPRESSED },
        { WS_DISABLED, BST_CHECKED,                     CBS_CHECKEDDISABLED },
        { 0,           BST_INDETERMINATE,               CBS_MIXEDNORMAL },
        { WS_DISABLED, BST_INDETERMINATE,               CBS_MIXEDDISABLED },
        /* disabled outranks hot, which a mouse resting on a greyed box would report */
        { WS_DISABLED, BST_CHECKED | BST_HOT,           CBS_CHECKEDDISABLED },
        /* the focus bit names no glyph of its own */
        { 0,           BST_CHECKED | BST_FOCUS,         CBS_CHECKEDNORMAL },
        /* a pressed button reports hot too, and no row above sets both bits */
        { 0,           BST_CHECKED | BST_PUSHED | BST_HOT, CBS_CHECKEDPRESSED }
      };
      int nchecks = 0;
      for(int k=0 ; k < (int) (sizeof(glyphs)/sizeof(glyphs[0])) ; k++) {
        const int got = WhttDarkGlyphState(glyphs[k].style, glyphs[k].state);
        if (got != glyphs[k].want) {
          fprintf(stderr, "FATAL: style 0x%lx state 0x%x draws glyph state %d, expected %d\n",
                  (unsigned long) glyphs[k].style, glyphs[k].state, got, glyphs[k].want);
          fflush(stderr);
          ExitProcess(3);
        } else
          nchecks++;
      }
      if (nchecks != 13) {
        fprintf(stderr, "FATAL: dark glyph states ran %d checks, expected 13\n", nchecks);
        fflush(stderr);
        ExitProcess(3);
      }
      printf("dark glyph states ok on %d checks\n", nchecks);
    }
    /* Every state has to paint, and to paint dark: the themed BUTTON answers a bitmap
       drawn for a light page, which measured 177 over this box in the walk. */
    {
      static const struct { int state; BOOL radio; } art[] = {
        { CBS_UNCHECKEDNORMAL, FALSE },   /* 0 */
        { CBS_UNCHECKEDHOT, FALSE },      /* 1 */
        { CBS_CHECKEDNORMAL, FALSE },     /* 2 */
        { CBS_CHECKEDPRESSED, FALSE },    /* 3 */
        { CBS_CHECKEDDISABLED, FALSE },   /* 4 */
        { CBS_MIXEDNORMAL, FALSE },       /* 5 */
        { CBS_UNCHECKEDNORMAL, TRUE },    /* 6 */
        { CBS_CHECKEDNORMAL, TRUE },      /* 7 */
        { CBS_CHECKEDDISABLED, TRUE }     /* 8 */
      };
      /* A glyph that drew nothing, or drew every state alike, would satisfy the means
         above on their own, so each row names two states that must differ. */
      static const struct { int bright; int dim; const char* what; } order[] = {
        { 2, 0, "a checked box over an empty one" },
        { 7, 6, "a checked radio over an empty one" },
        { 2, 4, "a checked box over its disabled self" },
        { 7, 8, "a checked radio over its disabled self" }
      };
      int mean[sizeof(art)/sizeof(art[0])];
      int nchecks = 0;
      for(int k=0 ; k < (int) (sizeof(art)/sizeof(art[0])) ; k++) {
        int changed = 0;
        mean[k] = WhttDarkGlyphLuminance(art[k].state, art[k].radio, &changed);
        if (mean[k] < 0 || mean[k] > 160 || changed <= 0) {
          fprintf(stderr, "FATAL: glyph state %d%s measures %d over %d pixels, expected "
                  "dark art\n", art[k].state, art[k].radio ? " (radio)" : "", mean[k],
                  changed);
          fflush(stderr);
          ExitProcess(3);
        } else
          nchecks++;
      }
      for(int k=0 ; k < (int) (sizeof(order)/sizeof(order[0])) ; k++) {
        if (mean[order[k].bright] <= mean[order[k].dim]) {
          fprintf(stderr, "FATAL: %s measures %d, not above %d\n", order[k].what,
                  mean[order[k].bright], mean[order[k].dim]);
          fflush(stderr);
          ExitProcess(3);
        } else
          nchecks++;
      }
      /* An out-of-range state must be refused, not read off the end of a colour table. */
      if (WhttDarkGlyphLuminance(0, FALSE, NULL) != -1
          || WhttDarkGlyphLuminance(13, FALSE, NULL) != -1) {
        fprintf(stderr, "FATAL: a glyph state outside 1 to 12 was drawn anyway\n");
        fflush(stderr);
        ExitProcess(3);
      }
      nchecks++;
      if (nchecks != 14) {
        fprintf(stderr, "FATAL: dark glyph art ran %d checks, expected 14\n", nchecks);
        fflush(stderr);
        ExitProcess(3);
      }
      printf("dark glyph art ok on %d checks\n", nchecks);
    }
    /* The tab control is painted here too. WhttDarkTabProbe drives the real painter over
       a layout built here, so every check below is a relation in what it drew. */
    {
      whtt_dark_tab_probe_t tab;
      int nchecks = 0;

      if (!WhttDarkTabProbe(&tab)) {
        fprintf(stderr, "FATAL: the dark tab probe could not paint at all\n");
        fflush(stderr);
        ExitProcess(3);
      }
      nchecks++;
      /* The greys are pinned here on purpose, because reading them back out of DarkMode.cpp
         would let a palette change pass. Each row names what must be wrong to fail it. */
      const struct { const char* what; int got; int want; } same[] = {
        /* the page's own colour, which the selected tab carries so it reads as one piece */
        { "the selected tab's fill", tab.selectedFill, 32 },
        /* and the colour that sets an unselected tab behind the page */
        { "an unselected tab's fill", tab.unselectedFill, 20 },
        /* the label has to be the text colour, not merely brighter than the tab */
        { "the label's ink", tab.labelInk, 240 },
        /* the selected tab covers the page's top line, and only it does */
        { "the line under the selected tab", tab.seamUnderSelected, 32 },
        { "the line under an unselected tab", tab.seamUnderOther, 90 },
        /* an unselected tab is framed too, and in the frame colour. The seam row above
           reads the page's frame, not a tab's. */
        { "the frame on an unselected tab", tab.frameOnOther, 90 }
      };
      for(int k=0 ; k < (int) (sizeof(same)/sizeof(same[0])) ; k++) {
        if (same[k].got != same[k].want) {
          fprintf(stderr, "FATAL: %s measures %d, expected %d\n", same[k].what, same[k].got,
                  same[k].want);
          fflush(stderr);
          ExitProcess(3);
        } else
          nchecks++;
      }
      /* The selected tab stands above the rest. No mean over the whole bitmap can see
         that, and no colour check above would catch it. */
      if (tab.selectedTop >= tab.unselectedTop) {
        fprintf(stderr, "FATAL: the selected tab starts at row %d, not above %d\n",
                tab.selectedTop, tab.unselectedTop);
        fflush(stderr);
        ExitProcess(3);
      }
      nchecks++;
      /* The label sits inside its tab, and centred in it. A label drawn at the wrong end
         keeps every colour above and moves only these two. */
      if (tab.labelLeft <= tab.itemLeft || tab.labelRight >= tab.itemRight) {
        fprintf(stderr, "FATAL: the label spans %d to %d, outside its tab's %d to %d\n",
                tab.labelLeft, tab.labelRight, tab.itemLeft, tab.itemRight);
        fflush(stderr);
        ExitProcess(3);
      }
      nchecks++;
      {
        const int before = tab.labelLeft - tab.itemLeft;
        const int after = tab.itemRight - 1 - tab.labelRight;
        const int off = (before > after) ? before - after : after - before;

        if (off > 2) {
          fprintf(stderr, "FATAL: the label leaves %d before it and %d after it\n", before,
                  after);
          fflush(stderr);
          ExitProcess(3);
        }
        nchecks++;
      }
      /* The selected tab grows sideways by what it rose, so a raise scaled on one axis
         alone, or dropped on one, keeps every colour above and moves only these. */
      {
        const int up = tab.unselectedTop - tab.selectedTop;
        const int left = tab.itemLeft - tab.raiseLeft;
        const int right = tab.raiseRight - (tab.itemRight - 1);

        if (left != up || right != up) {
          fprintf(stderr, "FATAL: the selected tab rose %d rows but grew %d left and %d "
                  "right\n", up, left, right);
          fflush(stderr);
          ExitProcess(3);
        }
        nchecks++;
      }
      /* Where the label sits between its tab's top and the page's line, which no x-only
         field above can see: it rises with the selected tab, and stays centred in the row
         both tabs share. */
      {
        const int above = tab.otherLabelTop - tab.itemTop;
        const int below = tab.itemBottom - 1 - tab.otherLabelBottom;
        const int off = (above > below) ? above - below : below - above;

        if (tab.labelTop >= tab.otherLabelTop || off > 3) {
          fprintf(stderr, "FATAL: the label inks row %d against its neighbour's %d, which "
                  "leaves %d above and %d below\n", tab.labelTop, tab.otherLabelTop, above,
                  below);
          fflush(stderr);
          ExitProcess(3);
        }
        nchecks++;
      }
      if (nchecks != 12) {
        fprintf(stderr, "FATAL: dark tab art ran %d checks, expected 12\n", nchecks);
        fflush(stderr);
        ExitProcess(3);
      }
      printf("dark tab art ok on %d checks\n", nchecks);
    }
    /* A bad rule must not reach a running mirror. */
    {
      static const struct { const char* opened; const char* box; int live; const char* names; } bad[] = {
        { "", "+*.gif -*.zip", 1, NULL },
        /* an empty box must not veto the close, which is the one refusal a user
           could not escape */
        { "", "", 1, NULL },
        { "", "+*.gif *.zip", 1, "*.zip" },   /* no sign */
        { "", "+", 1, "+" },                  /* a sign and no pattern */
        /* the engine ends a rule on any isspace() byte, so each half is judged alone */
        { "", "*.a\r+*.gif", 1, "*.a" },
        { "", "*.a\v+*.gif", 1, "*.a" },
        { "", "+*.gif\f-*.zip", 1, NULL },
        /* nothing splits on this one, so it is what still reaches the engine's check */
        { "", "+a\001b", 1, "+a\001b" },
        { "", "*.a +", 1, "*.a" },            /* the first bad rule is the one named */
        /* an untouched box is never sent, so the mirror's own bad rule is not judged */
        { "*.zip", "*.zip", 1, NULL },
        /* once the box changes, every rule in it must pass, because the engine
           refuses the whole list over one */
        { "*.zip", "*.zip +*.gif", 1, "*.zip" },
        { "", "+*.gif *.zip", 0, NULL },      /* before a mirror runs, the page does not judge */
        /* the space before the first rule is not a rule of its own */
        { "", " +*.gif", 1, NULL },
        { NULL, NULL, 0, NULL }
      };
      int nchecks = 0;
      for(int k=0 ; bad[k].box != NULL ; k++) {
        const CString got =
          liveScanRuleRefusal(bad[k].opened, bad[k].box, bad[k].live ? TRUE : FALSE);
        const int right = bad[k].names == NULL
          ? got.IsEmpty()
          : got.Right((int) strlen(bad[k].names)) == bad[k].names;

        if (!right) {
          fprintf(stderr, "FATAL: box '%s' over '%s' (live=%d) refused with '%s', expected '%s'\n",
                  bad[k].box, bad[k].opened, bad[k].live, (LPCSTR) got,
                  bad[k].names != NULL ? bad[k].names : "");
          fflush(stderr);
          ExitProcess(3);
        } else
          nchecks++;
      }
      printf("bad scan rules ok on %d checks\n", nchecks);
    }
    /* A malformed preset rule traps the user on the page since #208, and a rule in two
       lists lets one box take out what another shows. */
    {
      static const struct { const char* name; const char* rules; int nrules; } presets[] = {
        { "images", rulePresetImages, 6 },
        { "archives", rulePresetArchives, 7 },
        { "movies", rulePresetMovies, 15 },
        { NULL, NULL, 0 }
      };
      int nchecks = 0;

      for(int k=0 ; presets[k].name != NULL ; k++) {
        CStringArray rules;
        const CString refusal = liveScanRuleRefusal("", presets[k].rules, TRUE);

        if (!refusal.IsEmpty()) {
          fprintf(stderr, "FATAL: the %s preset carries a rule the page refuses: %s\n",
                  presets[k].name, (LPCSTR) refusal);
          fflush(stderr);
          ExitProcess(3);
        }
        nchecks++;
        splitRulesInArray(rules, presets[k].rules);
        if (rules.GetSize() != presets[k].nrules) {
          fprintf(stderr, "FATAL: the %s preset holds %d rules, expected %d\n",
                  presets[k].name, (int) rules.GetSize(), presets[k].nrules);
          fflush(stderr);
          ExitProcess(3);
        }
        nchecks++;
        for(INT_PTR i=0 ; i<rules.GetSize() ; i++) {
          for(int j=0 ; presets[j].name != NULL ; j++) {
            /* a shared rule lets one box take out what another shows */
            const BOOL held = ruleListHoldsRule(presets[j].rules, rules[i]);
            const BOOL own = (j == k) ? TRUE : FALSE;

            if (held != own) {
              fprintf(stderr, "FATAL: the rule %s of the %s preset is %s the %s preset\n",
                      (LPCSTR) rules[i], presets[k].name,
                      held ? "also in" : "missing from", presets[j].name);
              fflush(stderr);
              ExitProcess(3);
            }
          }
          nchecks++;
        }
      }
      printf("preset rule lists ok on %d checks\n", nchecks);
    }
    /* What the engine is actually told: the whole box, or nothing at all. */
    {
      static const struct { const char* box; int want; } sends[] = {
        { "+*.gif -*.zip", 1 },
        { "+*.gif *.zip", 0 },            /* one bad rule refuses the whole list */
        { "+*.gif\v-*.zip", 1 },          /* two rules, not one rule holding a control byte */
        { "", 1 },                        /* an empty list is valid and clears the rules */
        { " +*.gif", 1 },                 /* the leading space is dropped, never sent as a rule */
        { NULL, 0 }
      };
      httrackp *const opt = hts_create_opt();
      int nchecks = 0;

      opt->log = opt->errlog = NULL;
      for(int k=0 ; sends[k].box != NULL ; k++) {
        const int got = setLiveScanRules(opt, sends[k].box) ? 1 : 0;

        if (got != sends[k].want) {
          fprintf(stderr, "FATAL: box '%s' was %s, expected %s\n", sends[k].box,
                  got ? "taken" : "refused", sends[k].want ? "taken" : "refused");
          fflush(stderr);
          ExitProcess(3);
        } else
          nchecks++;
      }
      hts_free_opt(opt);
      printf("live rules set ok on %d checks\n", nchecks);
    }
    /* The grey cue the Flow Control and Limits pages draw in an empty field. */
    {
      static const struct { double value; const WCHAR *want; } cues[] = {
        { 2, L"2" },
        { 2147483647, L"2147483647" },  /* the widest int field, never in exponent form */
        { 5.0f, L"5" },                 /* maxconn is the one float, and 5.0f is exact */
        { 0.1f, L"0.1" },               /* one that is not, so its noise must not show */
        { 0.5, L"0.5" },                /* a fraction survives */
        { 0, NULL }
      };
      const httrackp *const defaults = WhttEngineDefaults();
      /* A cue states its number as a value, so an engine default that moved to a
         "no limit" marker would make it lie. Retries, Retry-After and external depth
         take 0, which means none of them rather than no limit. */
      const struct { const char *what; double value; double minimum; } shown[] = {
        { "IDC_connexion", (double) defaults->maxsoc, 1 },
        { "IDC_timeout", (double) defaults->timeout, 1 },
        { "IDC_retry", (double) defaults->retry, 0 },
        { "IDC_maxretryafter", (double) defaults->max_retry_after, 0 },
        { "IDC_depth", (double) defaults->depth, 1 },
        { "IDC_depth2", (double) defaults->extdepth, 0 },
        { "IDC_maxrate", (double) defaults->maxrate, 1 },
        { "IDC_maxconn", defaults->maxconn, 1 },
        { "IDC_maxlinks", (double) defaults->maxlink, 1 },
        { NULL, 0, 0 }
      };
      int nwritten = 0, ndefaults = 0;
      for(int k=0 ; cues[k].want != NULL ; k++) {
        const CStringW got = WhttFormatDefaultCue(cues[k].value);
        if (got != cues[k].want) {
          fprintf(stderr, "FATAL: default %g was written '%ls', expected '%ls'\n",
                  cues[k].value, (LPCWSTR) got, cues[k].want);
          fflush(stderr);
          ExitProcess(3);
        } else
          nwritten++;
      }
      for(int k=0 ; shown[k].what != NULL ; k++) {
        if (shown[k].value < shown[k].minimum) {
          fprintf(stderr, "FATAL: the engine default the cue on %s names is %g, under %g\n",
                  shown[k].what, shown[k].value, shown[k].minimum);
          fflush(stderr);
          ExitProcess(3);
        } else
          ndefaults++;
      }
      printf("default cues ok on %d checks and %d engine defaults\n", nwritten, ndefaults);
    }
    /* winprofile.ini escaping: WebHTTrack writes the same file, so both what we
       emit and what we accept are a cross-front-end contract. */
    {
      static const struct { const char* in; const char* want; } vals[] = {
        { "%%", "%" }, { "%3d", "=" }, { "%0d", "\r" }, { "%0a", "\n" }, { "%09", "\t" },
        /* today's decoder turns every other escape into a space, uppercase hex included */
        { "%3D", " " }, { "%41", " " },
        { "a%%b%3dc", "a%b=c" },
        { NULL, NULL }
      };
      /* the coded form is what the other reader sees, so pin it and not just the round trip */
      static const struct { const char* plain; const char* coded; } pairs[] = {
        { "a=b\r\n\tc%d", "a%3db%0d%0a%09c%%d" },
        { "%", "%%" },
        { "100% =", "100%% %3d" },
        { "", "" },
        { NULL, NULL }
      };
      /* Each block counts separately, so dropping one shows up as a zero. */
      int ndecodes = 0, nroundtrips = 0, nterminators = 0;
      for(int k=0 ; vals[k].in != NULL ; k++) {
        if (profile_decode(vals[k].in) != vals[k].want) {
          fprintf(stderr, "FATAL: profile value '%s' decoded to '%s'\n",
                  vals[k].in, (LPCSTR) profile_decode(vals[k].in));
          fflush(stderr);
          ExitProcess(3);
        } else
          ndecodes++;
      }
      for(int k=0 ; pairs[k].plain != NULL ; k++) {
        const CString coded = profile_code(pairs[k].plain);
        if (coded != pairs[k].coded || profile_decode(coded) != pairs[k].plain) {
          fprintf(stderr, "FATAL: profile value '%s' coded to '%s', expected '%s', decoded back to '%s'\n",
                  pairs[k].plain, (LPCSTR) coded, pairs[k].coded, (LPCSTR) profile_decode(coded));
          fflush(stderr);
          ExitProcess(3);
        } else
          nroundtrips++;
      }
      /* the bytes past the NUL are poison: decoding must stop at the terminator */
      {
        static const char truncated[2][8] = { "x%\0zzzz", "x%0\0zzz" };

        for(size_t k=0 ; k<sizeof(truncated)/sizeof(truncated[0]) ; k++) {
          const CString got = profile_decode(truncated[k]);

          if (got != "x ") {
            fprintf(stderr, "FATAL: truncated escape '%s' decoded to '%s'\n",
                    truncated[k], (LPCSTR) got);
            fflush(stderr);
            ExitProcess(3);
          } else
            nterminators++;
        }
      }
      printf("profile escaping ok on %d decodes, %d round trips and %d terminators\n",
             ndecodes, nroundtrips, nterminators);
    }
    /* What the option pages save, held against the engine's generated key table, because
       the other front ends read this file under that contract.
       tools/test-winprofile-bind.py runs the same function on ubuntu, where a reviewer can
       rerun it and mutate it. */
    {
      int nskipped = 0;
      struct SelftestWalkCount combos = { 0, 0 };
      CString err;
      const int nchecks = winprofileCheckBindings(&err, &nskipped);

      if (nchecks == 0) {
        fprintf(stderr, "FATAL: winprofile bindings: %s\n", (LPCSTR) err);
        fflush(stderr);
        ExitProcess(3);
      }
      /* A list key's entries reach its combo from the catalog through SetCombo(), so the
         count the table states is checkable nowhere else. Every language, because the
         translations carry their own lists and English alone cannot see a short one. */
      const int nlangs = selftestWalkCatalogs(selftestCheckComboCounts, &combos);
      if (nlangs < 1 || combos.nlangs != nlangs) {
        fprintf(stderr, "FATAL: counted the combo lists in %d of %d languages\n",
                combos.nlangs, nlangs);
        fflush(stderr);
        ExitProcess(3);
      }
      /* The loop's own count, never the constant it was held against, because a printed
         constant is true whatever the loop did. The language count is the engine's, so CI
         holds that one against the roster the language list prints. */
      printf("winprofile bindings ok on %d checks over %d keys and %d catalog lists"
             " in %d languages (%d table rows skipped)\n", nchecks, WINPROFILE_BOUND_KEYS,
             combos.counted, nlangs, nskipped);
    }
    /* lance() is out of reach here, so this is the only pin on the gating
       contract declared in Shell.h. */
    {
      static const struct {
        const char *warc, *warccdx, *wacz, *sitemap, *sitemapurl,
                   *singlefile, *singlefilemax, *warcmaxsize;
        const char *want;
        const char *mail;   /* last, so a row that leaves it out sends no -%M */
      } gated[] = {
        /* every box clear with its field filled: the state the front ends read apart */
        { "", "1", "1", "", "http://e/sitemap.xml", "", "1000", "", "" },
        { "", "1", "1", "", "", "", "", "", "" },
        { "", "", "", "", "http://e/sitemap.xml", "", "", "", "" },
        { "", "", "", "", "", "", "1000", "", "" },
        /* ticked, so the very same fields must come through: else the rows above pass vacuously */
        { "1", "1", "1", "", "", "", "", "", "--warc|--warc-cdx|--wacz" },
        { "1", "", "", "", "", "", "", "", "--warc" },
        { "", "", "", "1", "http://e/sitemap.xml", "", "", "", "--sitemap-url|http://e/sitemap.xml" },
        /* a blank address falls back to the probe, never --sitemap-url "" */
        { "", "", "", "1", " \t ", "", "", "", "--sitemap" },
        { "", "", "", "", "", "1", "1000", "", "--single-file|--single-file-max-size|1000" },
        /* a cap that fails validation is dropped, and the box still emits --single-file */
        { "", "", "", "", "", "1", "abc", "", "--single-file" },
        { "", "", "", "", "", "1", "0", "", "--single-file" },
        /* in range despite its length, so length alone must not drop it */
        { "", "", "", "", "", "1", "0000000000000000000001", "",
          "--single-file|--single-file-max-size|0000000000000000000001" },
        /* one sub-option only, so swapping the two branch bodies cannot pass */
        { "1", "1", "", "", "", "", "", "", "--warc|--warc-cdx" },
        /* all three groups at once: pins their order, and that they are not exclusive */
        { "1", "", "", "1", "http://e/sitemap.xml", "1", "1000", "",
          "--warc|--sitemap-url|http://e/sitemap.xml|--single-file|--single-file-max-size|1000" },
        { "", "", "", "", "", "1", " 1000 ", "", "--single-file|--single-file-max-size|1000" },
        /* a leading dash reads to the engine as the argument being missing */
        { "", "", "", "1", "-http://e/", "", "", "", "--sitemap" },
        /* the segment size rides under the WARC box like its siblings, and 0 means one file */
        { "", "", "", "", "", "", "", "1000000", "" },
        { "1", "", "", "", "", "", "", "1000000", "--warc|--warc-max-size|1000000" },
        { "1", "", "", "", "", "", "", "0", "--warc" },
        { "1", "1", "1", "", "", "", "", " 5000 ", "--warc|--warc-cdx|--wacz|--warc-max-size|5000" },
        /* the engine refuses -%M with --single-file, so single-file wins */
        { "", "", "", "", "", "", "", "", "-%M", "%M" },
        { "", "", "", "", "", "1", "", "", "--single-file", "%M" },
        { NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL }
      };
      int nchecks = 0;
      for(int k=0 ; gated[k].want != NULL ; k++) {
        CShellOptions opt;
        CSimpleArray<CString> got;
        CString joined;

        opt.warc = gated[k].warc;
        opt.warccdx = gated[k].warccdx;
        opt.wacz = gated[k].wacz;
        opt.sitemap = gated[k].sitemap;
        opt.sitemapurl = gated[k].sitemapurl;
        opt.singlefile = gated[k].singlefile;
        opt.singlefilemax = gated[k].singlefilemax;
        opt.warcmaxsize = gated[k].warcmaxsize;
        opt.index_mail = gated[k].mail;
        addGatedOptions(got, opt);
        for(int j=0 ; j<got.GetSize() ; j++) {
          if (j != 0)
            joined += "|";
          joined += got[j];
        }
        if (joined != gated[k].want) {
          fprintf(stderr, "FATAL: gated row %d [%s,%s,%s,%s,%s,%s,%s,%s,%s] emitted '%s', expected '%s'\n",
                  k, gated[k].warc, gated[k].warccdx, gated[k].wacz, gated[k].sitemap,
                  gated[k].sitemapurl, gated[k].singlefile, gated[k].singlefilemax, gated[k].warcmaxsize,
                  (LPCSTR) opt.index_mail, (LPCSTR) joined, gated[k].want);
          fflush(stderr);
          ExitProcess(3);
        } else
          nchecks++;
      }
      printf("option gating ok on %d checks\n", nchecks);
    }
    /* The Build tab's structure combo, from its index to the argv the engine reads. */
    {
      /* Named, unlike its sibling tables here, so both walk through one pointer below. */
      static const struct BuildRow { int structure; const char *userdef; int repeat;
                                     const char *expectSingle; const char *expectArgs;
                                     enum BuildStructure expectOutcome; } builds[] = {
        /* the fixed structures, in the combo's order: reorder the table or the combo
           alone and every row below checks a structure other than the one it names */
        { 0,  "", 1, "N0",   "", BuildStructureFixed },
        { 1,  "", 1, "N1",   "", BuildStructureFixed },
        { 2,  "", 1, "N2",   "", BuildStructureFixed },
        { 3,  "", 1, "N3",   "", BuildStructureFixed },
        { 4,  "", 1, "N4",   "", BuildStructureFixed },
        { 5,  "", 1, "N5",   "", BuildStructureFixed },
        { 6,  "", 1, "N100", "", BuildStructureFixed },
        { 7,  "", 1, "N101", "", BuildStructureFixed },
        { 8,  "", 1, "N102", "", BuildStructureFixed },
        { 9,  "", 1, "N103", "", BuildStructureFixed },
        { 10, "", 1, "N104", "", BuildStructureFixed },
        { 11, "", 1, "N105", "", BuildStructureFixed },
        { 12, "", 1, "N99",  "", BuildStructureFixed },
        { 13, "", 1, "N199", "", BuildStructureFixed },
        /* a fixed structure ignores the template the user-defined box still holds */
        { 3, "%h%p/%n%q.%t", 1, "N3", "", BuildStructureFixed },
        /* two tokens, unquoted: pasted into one, a '/' makes the engine read it as a URL */
        { BUILD_STRUCTURE_USERDEF, "%h%p/%n%q.%t", 1, "", "-N|%h%p/%n%q.%t", BuildStructureUserDefined },
        { BUILD_STRUCTURE_USERDEF, "%n%q.%t", 1, "", "-N|%n%q.%t", BuildStructureUserDefined },
        /* a '-' template goes through unless the engine reads it as an option */
        { BUILD_STRUCTURE_USERDEF, "-%h%p/%n", 1, "", "-N|-%h%p/%n", BuildStructureUserDefined },
        /* dropped to the default naming, and the only outcome that warns: empty, an option
           word, a word an older engine runs, over the cap */
        { BUILD_STRUCTURE_USERDEF, "", 1, "", "", BuildStructureBadTemplate },
        { BUILD_STRUCTURE_USERDEF, "-%h%p", 1, "", "", BuildStructureBadTemplate },   /* -F would take it */
        { BUILD_STRUCTURE_USERDEF, "-#c", 1, "", "", BuildStructureBadTemplate },
        { BUILD_STRUCTURE_USERDEF, "x", BUILDSTRING_MAXSIZE, "", "", BuildStructureBadTemplate },
        /* '*' stands for the value the row builds, one byte under the engine's cap */
        { BUILD_STRUCTURE_USERDEF, "x", BUILDSTRING_MAXSIZE - 1, "", "-N|*", BuildStructureUserDefined },
        /* no such entry: a short catalog has DDX write -1, which must fall back silently, not warn */
        { BUILD_STRUCTURE_COUNT, "%h%p/%n%q.%t", 1, "", "", BuildStructureNoSuchRow },
        { -1, "%h%p/%n%q.%t", 1, "", "", BuildStructureNoSuchRow },
        { -1, "", 1, "", "", BuildStructureNoSuchRow },
        { 0, NULL, 0, NULL, NULL, BuildStructureFixed }
      },
        /* 0xE9 is one character and two UTF-8 bytes, so a cap counting characters takes both */
        accented[] = {
        { BUILD_STRUCTURE_USERDEF, "\xE9", (BUILDSTRING_MAXSIZE - 1) / 2, "", "-N|*", BuildStructureUserDefined },
        { BUILD_STRUCTURE_USERDEF, "\xE9", (BUILDSTRING_MAXSIZE + 1) / 2, "", "", BuildStructureBadTemplate },
        { 0, NULL, 0, NULL, NULL, BuildStructureFixed }
      };
      /* Under a UTF-8 ANSI codepage the conversion is a copy, and those rows count as ASCII. */
      const BOOL ansiNotUtf8 = GetACP() != CP_UTF8;
      const struct BuildRow *const tables[2] = { builds, ansiNotUtf8 ? accented : NULL };
      int nchecks = 0, nentries = 0;
      for(int t=0 ; t<2 ; t++) {
        for(int k=0 ; tables[t] != NULL && tables[t][k].userdef != NULL ; k++) {
          const struct BuildRow *const row = &tables[t][k];
          CShellOptions opt;
          CSimpleArray<CString> got;
          CString userdef, single, joined, expect(row->expectArgs);

          for(int n=0 ; n<row->repeat ; n++)
            userdef += row->userdef;
          const enum BuildStructure outcome =
            buildOptionsForStructure(row->structure, userdef, opt.build, opt.buildstring);
          addBuildOption(got, single, opt);
          for(int j=0 ; j<got.GetSize() ; j++) {
            if (j != 0)
              joined += "|";
            joined += got[j];
          }
          expect.Replace("*", userdef);
          if (single != row->expectSingle || joined != expect || outcome != row->expectOutcome) {
            fprintf(stderr, "FATAL: build row %d.%d (structure %d, %d chars) emitted '%s' and '%s'"
                    " as outcome %d, expected '%s' and '%s' as %d\n",
                    t, k, row->structure, (int) userdef.GetLength(),
                    (LPCSTR) single, (LPCSTR) joined.Left(60), (int) outcome,
                    row->expectSingle, (LPCSTR) expect.Left(60), (int) row->expectOutcome);
            fflush(stderr);
            ExitProcess(3);
          } else
            nchecks++;
        }
      }
      /* The .rc holds a bare COMBOBOX and SetCombo() refills it from LISTDEF_3, so the row
         count reaches the table above through nothing the compiler sees. Count it here, in
         every language, because a translation one row short makes the last structures
         unpickable. */
      struct SelftestWalkCount rows = { 0, 0 };
      const int nlangs = selftestWalkCatalogs(selftestCheckBuildRows, &rows);
      if (nlangs < 1 || rows.nlangs != nlangs) {
        fprintf(stderr, "FATAL: counted IDC_build's rows in %d of %d languages\n",
                rows.nlangs, nlangs);
        fflush(stderr);
        ExitProcess(3);
      }
      nentries = rows.counted;
      const int want = ansiNotUtf8 ? 28 : 26;
      if (nchecks != want) {
        fprintf(stderr, "FATAL: build structure ran %d checks, expected %d\n", nchecks, want);
        fflush(stderr);
        ExitProcess(3);
      }
      /* Count before the suffix, so a skip stays visible to the CI guard. */
      printf("build structure ok on %d checks and %d combo entries in %d languages%s\n",
             nchecks, nentries, nlangs, ansiNotUtf8 ? "" : " (accented cases skipped)");
    }
    /* Pins the engine's grammar through the DLL, so a change to it lands here and
       not in a mirror. */
    {
      static const struct { const char* rule; BOOL want; } aliases[] = {
        { "b.com = a.com", TRUE },       { "*://b.com=a.com", TRUE },
        { "b.com=[::1]", TRUE },         { "b.com=[::1]:8080", TRUE },
        { "b.com//=a.com//", TRUE },     { "b.com,c.com=a.com", TRUE },
        { "*.b.com=a.com:8080", TRUE },
        { "https://www.foo.com=ftp://ftp.foo.com", TRUE },
        { "https://www.foo.com/=ftp://ftp.foo.com/", TRUE },
        { "b.com=https://", FALSE },     { "b.com=///", FALSE },
        { "b.com=primary", FALSE },      { "a.com=user:pw@a.com", FALSE },
        { "b.com", FALSE },              { "=a.com", FALSE },
        { "b.com=", FALSE },             { "b.com=a.com,z.com", FALSE },
        { "b.com=*.a.com", FALSE },      { "b.com=a com", FALSE },
        { "b.com=a.com#x", FALSE },      { "b.com=http://a.com/x", FALSE },
        { "https://www.foo.com/=ftp://ftp.foo.com/pub/", FALSE },
        { "https://www.foo.com/a=ftp://ftp.foo.com", FALSE },
        { "a.com,b.com/deep=c.com", FALSE },
        /* an unknown scheme and a control byte both name no host */
        { "b.com=x://a.com", FALSE },    { "b.com=a.com://c.com", FALSE },
        { "b.com=a\vcom", FALSE },       { "b.com=a\fcom", FALSE },
        { "b.com=a.com\x7f", FALSE },    { "b\v.com=a.com", FALSE },
        { "b.com=a.com\nc.com", FALSE }, { "b.com=ftp://a.com", TRUE },
        /* an accented host reaches the engine as UTF-8 high bytes, which it passes through */
        { "b.com=caf\xE9.example", TRUE },
        /* the engine takes an alias starting with a dash (#1179) */
        { "-legacy.example.com=example.com", TRUE },
        { NULL, FALSE }
      };
      int nchecks = 0;
      for(int k=0 ; aliases[k].rule != NULL ; k++) {
        if (isHostAliasArgument(aliases[k].rule) != aliases[k].want) {
          fprintf(stderr, "FATAL: host-alias rule '%s' judged %s\n",
                  aliases[k].rule, aliases[k].want ? "bad, expected good"
                                                   : "good, expected bad");
          fflush(stderr);
          ExitProcess(3);
        } else
          nchecks++;
      }
      /* The launch warning lists exactly the rules the loop above refuses. */
      static const struct { const char* field; const char* want; } fields[] = {
        { "b.com=a.com\r\nx.com=y.com", "" },
        /* the blanks around "," and "=" glue the first rule, which a plain split breaks */
        { "a.com , b.com = c.com\r\nb.com", "b.com" },
        { "=a.com b.com\tb.com=", "=a.com\r\nb.com\r\nb.com=" },
        { NULL, NULL }
      };
      for(int k=0 ; fields[k].field != NULL ; k++) {
        const CString got = refusedHostAliasRules(fields[k].field);

        if (got != fields[k].want) {
          fprintf(stderr, "FATAL: host-alias field '%s' refused '%s', expected '%s'\n",
                  fields[k].field, (LPCSTR) got, fields[k].want);
          fflush(stderr);
          ExitProcess(3);
        } else
          nchecks++;
      }
      printf("host-alias rules ok on %d checks\n", nchecks);
    }
    /* The caps on what one option value may carry. The cases sit in argv-caps.cpp, which
       tools/argv-caps-test.cpp compiles off Windows, and both callers pin the count. */
    {
      CString err;
      int nskipped = 0;
      const int nchecks = argvCapsCheckCases(&err, &nskipped);
      const int expected = 107 - nskipped;

      if (nchecks == 0) {
        fprintf(stderr, "FATAL: argv caps: %s\n", (LPCSTR) err);
        fflush(stderr);
        ExitProcess(3);
      }
      if (nchecks != expected) {
        fprintf(stderr, "FATAL: argv caps ran %d checks, expected %d\n", nchecks, expected);
        fflush(stderr);
        ExitProcess(3);
      }
      /* Count before the suffix: the CI guard rejects the suffix right after it, so a skip
         is still visible. */
      printf("argv caps ok on %d checks%s\n", nchecks,
             nskipped != 0 ? " (accented case skipped)" : "");
    }
    /* The kind words the Accept box sends, against the engine's own list. One it does not
       know is taken as a default Accept value instead, so that row's own kind would keep
       the browser value for ever. Only here: the harness has no engine to ask. */
    {
      static const char *const kinds[] = { ACCEPT_ROWS(ACCEPT_ROW_KIND) };
      const char *const *const theirs = hts_accept_kinds();
      int ntheirs = 0, nchecks = 0;

      while (theirs[ntheirs] != NULL)
        ntheirs++;
      /* Their kinds, plus our own row for the default, which carries no kind. */
      if (ntheirs != ACCEPT_ROW_COUNT - 1 || kinds[ACCEPT_ROW_DEFAULT] != NULL) {
        fprintf(stderr, "FATAL: the engine publishes %d Accept kinds, the box has %d rows\n",
                ntheirs, ACCEPT_ROW_COUNT);
        fflush(stderr);
        ExitProcess(3);
      }
      nchecks++;
      for(int row=ACCEPT_ROW_DEFAULT + 1 ; row<ACCEPT_ROW_COUNT ; row++) {
        const char *const engineKind = theirs[row - 1];   /* row 0 is the default row */

        if (strcmp(kinds[row], engineKind) != 0) {
          fprintf(stderr, "FATAL: Accept row %d sends '%s', the engine's kind is '%s'\n",
                  row, kinds[row], engineKind);
          fflush(stderr);
          ExitProcess(3);
        }
        nchecks++;
        /* isAcceptArgument() takes this much off argv's ceiling for the prefix. */
        if (strlen(kinds[row]) + 1 > ACCEPT_KIND_PREFIX_MAXSIZE) {
          fprintf(stderr, "FATAL: the kind '%s' is longer than the prefix the cap allows\n",
                  kinds[row]);
          fflush(stderr);
          ExitProcess(3);
        }
        nchecks++;
      }
      /* A browser offers a value for a kind but none for the default row. That is why the
         default row has three choices and the others more. */
      if (hts_accept_preset("chrome", kinds[ACCEPT_ROW_IMAGE]) == NULL
          || hts_accept_preset("firefox", kinds[ACCEPT_ROW_IMAGE]) == NULL
          || hts_accept_preset("legacy", NULL) == NULL
          || hts_accept_preset("chrome", NULL) != NULL
          || hts_accept_preset("chrome", "nosuchkind") != NULL) {
        fprintf(stderr, "FATAL: the engine's Accept suggestions are not what the box offers\n");
        fflush(stderr);
        ExitProcess(3);
      }
      nchecks++;
      /* This also checks what the tooltip names. The browser names are not translated,
         so these cases do not depend on a catalog being loaded. */
      {
        const CString chrome = hts_accept_preset("chrome", kinds[ACCEPT_ROW_IMAGE]);
        const CString legacy = hts_accept_preset("legacy", NULL);
        const struct { int row; CString text; const char *want; } tips[] = {
          { ACCEPT_ROW_IMAGE, chrome, "Chrome" },
          { ACCEPT_ROW_IMAGE, CString("text/plain"), "" },
          { ACCEPT_ROW_IMAGE, CString(), "" },
          /* both browsers send the catch-all for scripts, so both are named */
          { ACCEPT_ROW_SCRIPT, CString("*/*"), "Chrome, Firefox" },
          /* both directions of a Find() in place of a compare: the text inside the preset,
             then the preset inside the text. One case alone leaves the other mutant alive. */
          { ACCEPT_ROW_IMAGE, chrome.Left(10), "" },
          { ACCEPT_ROW_IMAGE, chrome + ",text/plain", "" },
          { -1, CString(), NULL }
        };

        for(int k=0 ; tips[k].want != NULL ; k++) {
          const CString got = CAcceptOptions::acceptPresetTip(tips[k].row, tips[k].text);

          if (got != CString(tips[k].want)) {
            fprintf(stderr, "FATAL: the Accept tooltip reads '%s' for '%s', expected '%s'\n",
                    (LPCSTR) got, (LPCSTR) tips[k].text.Left(40), tips[k].want);
            fflush(stderr);
            ExitProcess(3);
          }
          nchecks++;
        }
        /* The legacy row is worded by the catalog, so both the engine's value and the
           catalog's label have to be there: holding LANG() against itself would pass on a
           catalog that carries neither, and the tooltip would be blank. */
        if (legacy.IsEmpty() || CString(LANG(LANG_ACCEPTLEGACY)).IsEmpty()
            || CAcceptOptions::acceptPresetTip(ACCEPT_ROW_DEFAULT, legacy)
                 != CString(LANG(LANG_ACCEPTLEGACY))) {
          fprintf(stderr, "FATAL: the Accept tooltip does not name the old HTTrack value\n");
          fflush(stderr);
          ExitProcess(3);
        }
        nchecks++;
        /* Which row a control id belongs to, since the tooltip asks that row for its own
           text: a wrong answer would describe another row, and no hover reaches this. */
        {
          const struct { int id; int want; } rows[] = {
            { IDC_accept_default, ACCEPT_ROW_DEFAULT },
            { IDC_accept_embed, ACCEPT_ROW_EMBED },
            { IDC_STATIC_accept_image, -1 },   /* a label, not a value */
            { IDOK, -1 },
            { 0, -2 }
          };

          for(int k=0 ; rows[k].want != -2 ; k++) {
            if (CAcceptOptions::acceptRowOfId(rows[k].id) != rows[k].want) {
              fprintf(stderr, "FATAL: control %d maps to Accept row %d, expected %d\n",
                      rows[k].id, CAcceptOptions::acceptRowOfId(rows[k].id), rows[k].want);
              fflush(stderr);
              ExitProcess(3);
            }
            nchecks++;
          }
        }
      }
      /* What each row offers, against the engine's own presets. A count alone cannot see
         a value lost and a duplicate gained in its place, and the box shows this list. */
      for(int row=0 ; row<ACCEPT_ROW_COUNT ; row++) {
        CString offers[ACCEPT_ROW_OFFERS_MAX];
        const int n = CAcceptOptions::acceptRowOffers(row, offers, ACCEPT_ROW_OFFERS_MAX);
        const char *why = NULL;

        for(int i=0 ; i<n && why == NULL ; i++) {
          for(int j=i + 1 ; j<n ; j++) {
            if (offers[i] == offers[j])
              why = "offers a value twice";
          }
        }
        /* Every preset the engine has for this row has to be there, and so does the
           catch-all, or a fold that drops values would read as a clean list. The browser
           names are written out again here, so a change to the box's own list shows. */
        static const char *const browsers[] = { "chrome", "firefox", "legacy", NULL };

        for(int b=0 ; why == NULL && browsers[b] != NULL ; b++) {
          const char *const preset = hts_accept_preset(browsers[b], kinds[row]);
          BOOL found = preset == NULL || *preset == '\0';

          for(int i=0 ; !found && i<n ; i++)
            found = offers[i] == preset;
          if (!found)
            why = "drops a preset the engine has";
        }
        if (why == NULL) {
          BOOL any = FALSE;

          for(int i=0 ; !any && i<n ; i++)
            any = offers[i] == "*/*";
          if (!any)
            why = "drops the catch-all";
        }
        /* And nothing the engine does not have for this row, or a lookup reading another
           kind would offer that kind's values and still look complete. */
        for(int i=0 ; why == NULL && i<n ; i++) {
          BOOL known = offers[i] == "*/*";

          for(int b=0 ; !known && browsers[b] != NULL ; b++) {
            const char *const preset = hts_accept_preset(browsers[b], kinds[row]);

            known = preset != NULL && offers[i] == preset;
          }
          if (!known)
            why = "offers a value the engine does not have for it";
        }
        if (why != NULL) {
          fprintf(stderr, "FATAL: the Accept row %d (%s) %s, over %d values\n", row,
                  kinds[row] != NULL ? kinds[row] : "default", why, n);
          fflush(stderr);
          ExitProcess(3);
        }
        nchecks++;
      }
      printf("accept kinds ok on %d checks\n", nchecks);
    }
    /* The wizard's answer only reaches the engine through a modal dialog, and a
       wrong number there quietly applies the wrong filter rather than failing. */
    {
      static const struct { int lnk; int scope; const char* want; } answers[] = {
        { 0, -1, "0" }, { 1, -1, "1" }, { 2, -1, "2" },
        { 3, -1, "4" }, { 4, -1, "5" }, { 5, -1, "6" },   /* the engine has no 3 */
        /* a populated combo leaves scope at 0, so the plain rows must ignore it */
        { 0, 0, "0" },  { 1, 0, "1" },  { 2, 0, "2" },
        { 3, 0, "4" },  { 4, 0, "5" },  { 5, 0, "6" },
        { 6, 0, "2000" }, { 6, 12, "2012" },              /* drop the k-th scope */
        { 7, 0, "1000" }, { 7, 12, "1012" },              /* take it */
        { 6, -1, "" },  { 7, -1, "" },                    /* empty scope menu */
        { -1, -1, "" }, { -1, 0, "" }, { 8, 0, "" },      /* nothing selected */
        { 0, 0, NULL }
      };
      int nchecks = 0;
      for(int k=0 ; answers[k].want != NULL ; k++) {
        char got[16] = "unset";
        const bool ok = WizLinkAnswer(answers[k].lnk, answers[k].scope, got, sizeof(got));
        if (ok != (answers[k].want[0] != '\0') || strcmp(got, answers[k].want) != 0) {
          fprintf(stderr, "FATAL: wizard answer for row %d scope %d is '%s', expected '%s'\n",
                  answers[k].lnk, answers[k].scope, got, answers[k].want);
          fflush(stderr);
          ExitProcess(3);
        } else
          nchecks++;
      }
      {   /* "1012" cut to "10" would name a different scope, so it must fail */
        char tiny[3];
        if (WizLinkAnswer(7, 12, tiny, sizeof(tiny)) || tiny[0] != '\0') {
          fprintf(stderr, "FATAL: wizard answer truncated to '%s' instead of failing\n", tiny);
          fflush(stderr);
          ExitProcess(3);
        } else
          nchecks++;
      }
      printf("wizard answers ok on %d checks\n", nchecks);
    }
    {
      struct SelftestScopeFit fit = { NULL, 0, 0 };
      int nlangs;

      fit.dlg = CreateDialogParam(AfxGetResourceHandle(), MAKEINTRESOURCE(IDD_wizard_lnk),
                                  NULL, selftestNoDlgProc, 0);
      if (fit.dlg == NULL) {
        fprintf(stderr, "FATAL: cannot create the Link detected dialog (%lu)\n", GetLastError());
        fflush(stderr);
        ExitProcess(3);
      }
      nlangs = selftestWalkCatalogs(selftestCheckScopeFit, &fit);
      DestroyWindow(fit.dlg);
      if (nlangs < 1 || fit.nlangs != nlangs) {
        fprintf(stderr, "FATAL: measured the scope rows in %d of %d languages\n",
                fit.nlangs, nlangs);
        fflush(stderr);
        ExitProcess(3);
      }
      printf("scope rows fit ok on %d checks in %d languages\n", fit.nchecks, nlangs);
    }
    /* The answer is an index into this menu, so it must be the engine's list in the
       engine's order. Same cases as the engine's 292_engine-wizard-scope.test. */
    {
      CStringArray scopes;
      int nchecks = 0;

      if (WizHostScopes("download.example.co.uk/x", scopes) != 3
          || scopes[0] != "download.example.co.uk" || scopes[1] != "example.co.uk"
          || scopes[2] != "co.uk") {
        fprintf(stderr, "FATAL: wizard scopes gave %d entries, first '%s'\n",
                (int) scopes.GetSize(),
                scopes.GetSize() != 0 ? (LPCSTR) scopes[0] : "(none)");
        fflush(stderr);
        ExitProcess(3);
      } else
        nchecks++;
      scopes.RemoveAll();
      if (WizHostScopes("192.168.1.1/x", scopes) != 0) {   /* an IP literal has none */
        fprintf(stderr, "FATAL: wizard offered %d scopes for an IP literal\n",
                (int) scopes.GetSize());
        fflush(stderr);
        ExitProcess(3);
      } else
        nchecks++;
      printf("wizard scopes ok on %d checks\n", nchecks);
    }
    /* The New Folder button is one restored block away from being live again, and these
       two decisions are the whole of what keeps its copies inside MAX_PATH. */
    {
      static const struct { const char* tail; int repeat; BOOL fits; BOOL sep; } names[] = {
        { "", 0, TRUE, FALSE },                 /* nothing to make a prefix of */
        { "", 1, TRUE, TRUE },
        { "\\", 1, TRUE, FALSE },               /* already a prefix */
        { "", MAX_PATH - 2, TRUE, TRUE },       /* the widest name that can still take one */
        { "", MAX_PATH - 1, TRUE, FALSE },      /* copyable, one byte short of taking one */
        { "\\", MAX_PATH - 2, TRUE, FALSE },    /* the same width, but needing no separator */
        { "", MAX_PATH, FALSE, FALSE },         /* one over the buffer */
        { NULL, 0, FALSE, FALSE }
      };
      int nchecks = 0;
      for(int k=0 ; names[k].tail != NULL ; k++) {
        CString name('x', names[k].repeat);
        bool fits, sep;

        name += names[k].tail;
        fits = XSHBFF_NameOk(name, XSHBFF_FitsPath);
        sep = XSHBFF_NameOk(name, XSHBFF_NeedsSeparator);
        if (fits != (names[k].fits != 0) || sep != (names[k].sep != 0)) {
          fprintf(stderr, "FATAL: a folder name of %d chars fits=%d needs-separator=%d, expected %d and %d\n",
                  (int) name.GetLength(), (int) fits, (int) sep, (int) names[k].fits, (int) names[k].sep);
          fflush(stderr);
          ExitProcess(3);
        } else
          nchecks++;
      }
      /* Instantiated so the compiler checks it: it is the only correct way to send SETSTRING,
         and nothing calls it while the dialog stays unreachable. */
      static char probe[MAX_PATH];
      XSHBFF_SetDirectReturn(NULL, probe);
      printf("folder names ok on %d checks\n", nchecks);
    }
    /* Only reachable by opening the Browser ID page, so pin the presets here: a
       stray %s or a misspelt {field} would reach every mirrored page. */
    {
      /* Fields counted apart: HTS_DEFAULT_FOOTER is the engine's, so how many it names
         is not ours to pin. */
      int nchecks = 0, nfields = 0;

      /* "{}", "{{", an unterminated "{" and an over-long name all reach the engine as "" */
      if (hts_footer_field_ok("")) {
        fprintf(stderr, "FATAL: the engine expands an empty footer field name\n");
        fflush(stderr);
        ExitProcess(3);
      } else
        nchecks++;
      if (strcmp(FooterPresets[0], HTS_DEFAULT_FOOTER) != 0) {
        fprintf(stderr, "FATAL: first footer preset is '%s', expected the engine default '%s'\n",
                FooterPresets[0], HTS_DEFAULT_FOOTER);
        fflush(stderr);
        ExitProcess(3);
      } else
        nchecks++;
      for(int k=0 ; FooterPresets[k] != NULL ; k++) {
        const char* p = FooterPresets[k];
        if (strstr(p, "%s") != NULL) {
          fprintf(stderr, "FATAL: footer preset '%s' uses the legacy %%s model\n", p);
          fflush(stderr);
          ExitProcess(3);
        } else
          nchecks++;
        if (!isFooterArgument(p)) {
          fprintf(stderr, "FATAL: footer preset '%s' is one the shell would drop\n", p);
          fflush(stderr);
          ExitProcess(3);
        } else
          nchecks++;
        /* An unterminated comment, or one closed early, swallows the page. */
        if (strcmp(p, HTS_NOPARAM) != 0) {
          const char *const tail = strstr(p, "-->");
          if (strncmp(p, "<!--", 4) != 0 || tail == NULL || tail[3] != '\0') {
            fprintf(stderr, "FATAL: footer preset '%s' is not one well-formed HTML comment\n", p);
            fflush(stderr);
            ExitProcess(3);
          } else
            nchecks++;
        }
        for( ; *p != '\0' ; p++) {
          if (*p == '{' && p[1] == '{') {
            p++;                  /* the engine emits a literal brace for "{{" */
          } else if (*p == '{') {
            char name[32];                        /* longer than any field the engine expands */
            const char *const end = strchr(p + 1, '}');
            const size_t len = (end != NULL) ? (size_t) (end - p - 1) : sizeof(name);

            name[0] = '\0';
            if (len < sizeof(name))
              strncatbuff(name, p + 1, len);
            /* ask the engine's own expander, so a field added there needs no edit here */
            if (!hts_footer_field_ok(name)) {
              fprintf(stderr, "FATAL: footer preset '%s' names no engine field at '%s'\n",
                      FooterPresets[k], p);
              fflush(stderr);
              ExitProcess(3);
            } else
              nfields++;
            p = end;
          }
        }
      }
      printf("footer presets ok on %d checks and %d fields\n", nchecks, nfields);
    }
    int nlangs = 0;
    /* Walk the languages as the About box does: losing LANG_LOAD()'s empty-name
       terminator hangs it on the first run, past where --selftest ever reaches. */
    {
      const int LANG_SANE_MAX = 512;   /* lang.def ships a few dozen */
      const int saved = QLANG_T(-1);
      CStringArray names;
      int i;
      for(i=0 ; i<LANG_SANE_MAX ; i++) {
        char name[1024];
        QLANG_T(i);
        strcpybuff(name, "LANGUAGE_NAME");
        LANG_LOAD(name,sizeof(name));
        if (name[0] == '\0')
          break;
        /* The About box selects its entry by name, so a duplicate would select the wrong one. */
        for(INT_PTR j=0 ; j<names.GetSize() ; j++) {
          if (names[j] == name) {
            fprintf(stderr, "FATAL: languages %d and %d are both named '%s'\n", (int) j, i, name);
            fflush(stderr);
            ExitProcess(4);
          }
        }
        names.Add(name);
      }
      QLANG_T(saved);
      if (i >= LANG_SANE_MAX) {
        fprintf(stderr, "FATAL: the language list never ends: LANG_LOAD() lost its empty-name terminator\n");
        fflush(stderr);
        ExitProcess(4);
      }
      nlangs = i;
      printf("language list ends after %d entries\n", i);
    }
    /* lang.indexes seeds the first run from the system locale, but it numbers from
       LANGUAGE_1 while our indices start at 0: pin that offset against the list above. */
    {
      static const struct { const char* tag; const char* name; } expect[] = {
        { "en", "English" }, { "fr", "Francais" }, { "bg", "Bulgarian" },
        { "pt_br", "Portugues-Brasil" }, { NULL, NULL }
      };
      const int saved = QLANG_T(-1);
      int nchecks = 0;
      int k;
      for(k=0 ; expect[k].tag != NULL ; k++) {
        char name[1024];
        const int index = LANG_INDEX_OF(expect[k].tag);
        if (index < 0 || index >= nlangs) {
          fprintf(stderr, "FATAL: lang.indexes gives '%s' the unusable index %d\n",
                  expect[k].tag, index);
          fflush(stderr);
          ExitProcess(5);
        } else
          nchecks++;
        QLANG_T(index);
        strcpybuff(name, "LANGUAGE_NAME");
        LANG_LOAD(name,sizeof(name));
        if (strcmp(name, expect[k].name) != 0) {
          fprintf(stderr, "FATAL: lang.indexes maps '%s' to '%s', expected '%s'\n",
                  expect[k].tag, name, expect[k].name);
          fflush(stderr);
          ExitProcess(5);
        } else
          nchecks++;
      }
      QLANG_T(saved);
      if (LANG_INDEX_OF("zz") >= 0) {
        fprintf(stderr, "FATAL: lang.indexes matched the bogus tag 'zz'\n");
        fflush(stderr);
        ExitProcess(5);
      } else
        nchecks++;
      printf("lang.indexes offset checked on %d locales and %d checks\n", k, nchecks);
    }
    /* Assert the URL OnUpdate() builds, not the macro it reads: checking LANGUAGE_FILE
       here would still pass if the call site went back to LANGUAGE_NAME. */
    {
      static const struct { const char* tag; const char* file; int same_as_name; } expect[] = {
        { "en", "English", 1 }, { "fi", "Finnish", 0 }, { "uk", "Ukrainian", 0 }, { NULL, NULL, 0 }
      };
      const int saved = QLANG_T(-1);
      int nchecks = 0;
      int k;
      for(k=0 ; expect[k].tag != NULL ; k++) {
        CString url;
        CString want;
        const char* name;
        int at;
        const int index = LANG_INDEX_OF(expect[k].tag);
        if (index < 0 || index >= nlangs) {
          fprintf(stderr, "FATAL: lang.indexes gives '%s' the unusable index %d\n", expect[k].tag, index);
          fflush(stderr);
          ExitProcess(6);
        }
        /* QLANG_T, not LANG_T: LANG_T persists the choice to the registry. */
        QLANG_T(index);
        LANG_LOAD(NULL, 0);
        url = UpdateUrl();
        name = LANGUAGE_NAME;
        want.Format("&Language=%s", expect[k].file);
        at = url.Find(want);
        if (at < 0) {
          fprintf(stderr, "FATAL: '%s' builds '%s', wanted it to carry '%s'\n",
                  expect[k].tag, (LPCTSTR) url, (LPCTSTR) want);
          fflush(stderr);
          ExitProcess(6);
        }
        nchecks++;
        if (url.Find(want, at + 1) >= 0) {
          fprintf(stderr, "FATAL: '%s' carries '%s' more than once\n", expect[k].tag, (LPCTSTR) want);
          fflush(stderr);
          ExitProcess(6);
        }
        nchecks++;
        /* The endonyms are what broke this, so the whole URL must stay ASCII. */
        {
          const char* p;
          for(p = (LPCTSTR) url ; *p != '\0' ; p++) {
            if ((unsigned char) *p > 0x7f) {
              fprintf(stderr, "FATAL: '%s' builds the non-ASCII '%s'\n", expect[k].tag, (LPCTSTR) url);
              fflush(stderr);
              ExitProcess(6);
            }
          }
        }
        nchecks++;
        /* If these stopped diverging the endonym change was reverted, and the rows above went quiet. */
        if ((strcmp(expect[k].file, name) == 0) != (expect[k].same_as_name != 0)) {
          fprintf(stderr, "FATAL: '%s' has LANGUAGE_NAME '%s' and LANGUAGE_FILE '%s'\n",
                  expect[k].tag, name, expect[k].file);
          fflush(stderr);
          ExitProcess(6);
        }
        nchecks++;
      }
      printf("update-url language ok on %d locales and %d checks\n", k, nchecks);

      /* Three rows cannot see a catalog that lost the key: LANG_LOAD backfills undefined
         strings from English, so the wire would carry "English" for it. A duplicate is
         exactly that collision, so uniqueness is the check that catches it. */
      {
        CStringArray files;
        int i;
        for(i = 0 ; i < nlangs ; i++) {
          CString f;
          const char* q;
          INT_PTR j;
          QLANG_T(i);
          LANG_LOAD(NULL, 0);
          f = LANGUAGE_FILE;
          if (f.IsEmpty()) {
            fprintf(stderr, "FATAL: language %d has no LANGUAGE_FILE\n", i);
            fflush(stderr);
            ExitProcess(6);
          }
          for(q = (LPCTSTR) f ; *q != '\0' ; q++) {
            if ((unsigned char) *q > 0x7f) {
              fprintf(stderr, "FATAL: language %d has the non-ASCII LANGUAGE_FILE '%s'\n", i, (LPCTSTR) f);
              fflush(stderr);
              ExitProcess(6);
            }
          }
          for(j = 0 ; j < files.GetSize() ; j++) {
            if (files[j] == f) {
              fprintf(stderr, "FATAL: languages %d and %d both send '%s'\n", (int) j, i, (LPCTSTR) f);
              fflush(stderr);
              ExitProcess(6);
            }
          }
          files.Add(f);
        }
        printf("update-url basename unique and ASCII on %d locales\n", i);
      }
      QLANG_T(saved);
      LANG_LOAD(NULL, 0);
    }
    /* The header is a bug report's only statement of what crashed, and no other check sees it. */
    {
      static const char lead[] = "WinHTTrack " WINHTTRACK_VERSION " (";
      const char *const header = CrashReportHeader();
      /* From the machine type the linker stamped on us, not from the macro the header is
         built from, because a compiler ladder that mis-fires prints "unknown" on every
         build and only an oracle outside that ladder sees it. sizeof(void*) was that
         oracle until ARM64, which it cannot tell from x64. */
      const IMAGE_DOS_HEADER *const dos = (const IMAGE_DOS_HEADER *) GetModuleHandle(NULL);
      const IMAGE_NT_HEADERS *const nt =
        (const IMAGE_NT_HEADERS *) ((const char *) dos + dos->e_lfanew);
      const char *arch;
      switch (nt->FileHeader.Machine) {
      case IMAGE_FILE_MACHINE_AMD64: arch = "x64"; break;
      case IMAGE_FILE_MACHINE_ARM64: arch = "arm64"; break;
      case IMAGE_FILE_MACHINE_I386: arch = "x86"; break;
      default:
        fprintf(stderr, "FATAL: running image reports machine 0x%x, which the selftest cannot name\n",
                (unsigned) nt->FileHeader.Machine);
        fflush(stderr);
        ExitProcess(3);
      }
      const size_t archlen = strlen(arch);
      int nchecks = 0;

      /* Anchored, not searched: the engine reaching 3.50.x makes its version a substring
         of ours, and a search would then take either version for the other. */
      if (strncmp(header, lead, sizeof(lead) - 1) != 0) {
        fprintf(stderr, "FATAL: crash report header '%s' does not open with '%s'\n", header, lead);
        fflush(stderr);
        ExitProcess(3);
      } else
        nchecks++;
      if (strncmp(header + sizeof(lead) - 1, arch, archlen) != 0) {
        fprintf(stderr, "FATAL: crash report header '%s' does not name the %s build\n", header, arch);
        fflush(stderr);
        ExitProcess(3);
      } else
        nchecks++;
      if (strcmp(header + sizeof(lead) - 1 + archlen, ", engine " HTTRACK_VERSIONID ")") != 0) {
        fprintf(stderr, "FATAL: crash report header '%s' does not end on engine "
                HTTRACK_VERSIONID "\n", header);
        fflush(stderr);
        ExitProcess(3);
      } else
        nchecks++;
      /* Pinned where the count is produced: a truncated list runs nothing and still prints. */
      if (nchecks != 3) {
        fprintf(stderr, "FATAL: crash report header ran %d checks, expected 3\n", nchecks);
        fflush(stderr);
        ExitProcess(3);
      }
      printf("crash report header ok on %d checks\n", nchecks);
    }
    /* A fault names its module and that module's version, which is what a WebView2 runtime
       bug has to be reported with. */
    {
      volatile int onstack = 0;
      const struct { const char *what; const void *addr; const char *want; } mods[] = {
        { "this program", (const void *) CrashReportHeader,
          " in WinHTTrack.exe " WINHTTRACK_VERSIONID },
        /* a system DLL, whose version is not ours to pin, so only the name is checked */
        { "kernel32", (const void *) GetModuleHandleA("kernel32"), " in KERNEL32.DLL " },
        /* no module holds the stack */
        { "the stack", (const void *) &onstack, "" },
        /* a call through a NULL pointer faults at 0 */
        { "address 0", NULL, "" }
      };
      int nchecks = 0;

      for(int k=0 ; k < (int) (sizeof(mods)/sizeof(mods[0])) ; k++) {
        const char *const got = CrashReportModuleOf(mods[k].addr);
        const size_t wantlen = strlen(mods[k].want);
        const BOOL prefix = wantlen != 0 && mods[k].want[wantlen - 1] == ' ';

        if (prefix ? _strnicmp(got, mods[k].want, wantlen) != 0 || strlen(got) == wantlen
                   : strcmp(got, mods[k].want) != 0) {
          fprintf(stderr, "FATAL: a fault in %s reads '%s', expected '%s'%s\n", mods[k].what,
                  got, mods[k].want, prefix ? " and a version" : "");
          fflush(stderr);
          ExitProcess(3);
        } else
          nchecks++;
      }
      if (nchecks != 4) {
        fprintf(stderr, "FATAL: crash report module ran %d checks, expected 4\n", nchecks);
        fflush(stderr);
        ExitProcess(3);
      }
      printf("crash report module ok on %d checks\n", nchecks);
    }
    /* A real logoff is the only way to reach the session-end path, so pin it here: it
       asks for the stop once, only while a mirror runs, and never waits for it. */
    {
      int nchecks = 0;
      DWORD t0;

      if (SessionEndStop(TRUE) != WHTT_STOP_NO_MIRROR || soft_term_requested) {
        fprintf(stderr, "FATAL: session end acted on an idle WinHTTrack\n");
        fflush(stderr);
        ExitProcess(3);
      } else
        nchecks++;

      WhttOptRecreate();
      WhttOptSetEngineRunning(TRUE);    /* what the engine thread's init callback does */
      termine = 1;                 /* a mirror that already ended is not one to stop */
      if (SessionEndStop(TRUE) != WHTT_STOP_ENDED || soft_term_requested) {
        fprintf(stderr, "FATAL: session end acted on a finished mirror\n");
        fflush(stderr);
        ExitProcess(3);
      } else
        nchecks++;

      termine = 0;                 /* and one that is still running */
      /* state.stop and exit_xh are what hts_request_stop() sets; nothing exported
         reads either back. */
      if (SessionEndStop(FALSE) != WHTT_STOP_NOT_ENDING || soft_term_requested
          || global_opt->state.stop || global_opt->state.exit_xh) {
        fprintf(stderr, "FATAL: a FALSE session-end flag asked the mirror to stop\n");
        fflush(stderr);
        ExitProcess(3);
      } else
        nchecks++;

      t0 = GetTickCount();
      if (SessionEndStop(TRUE) != WHTT_STOP_ASKED || !soft_term_requested
          || !global_opt->state.stop || GetTickCount() - t0 > 1000) {
        fprintf(stderr, "FATAL: session end did not ask the running mirror to stop, or waited\n");
        fflush(stderr);
        ExitProcess(3);
      } else
        nchecks++;

      /* 1, not merely non-zero: -1 would mean an engine fatal and report MIRROR ABORTED. */
      if (global_opt->state.exit_xh != 1) {
        fprintf(stderr, "FATAL: the stop left exit_xh at %d, so the engine erases the resume data\n",
                global_opt->state.exit_xh);
        fflush(stderr);
        ExitProcess(3);
      } else
        nchecks++;

      /* Both handlers can fire; a second request would escalate to an abrupt abort. */
      if (SessionEndStop(TRUE) != WHTT_STOP_PENDING || termine_requested) {
        fprintf(stderr, "FATAL: session end asked twice\n");
        fflush(stderr);
        ExitProcess(3);
      } else
        nchecks++;

      /* A cancelled shutdown must not eat the next mirror's one ask, so redo what
         init_lance() does per mirror and ask again. */
      WhttOptRecreate();
      WhttOptSetEngineRunning(TRUE);
      termine = termine_requested = shell_terminated = soft_term_requested = 0;
      if (SessionEndStop(TRUE) != WHTT_STOP_ASKED || !global_opt->state.stop) {
        fprintf(stderr, "FATAL: a cancelled shutdown consumed the next mirror's stop\n");
        fflush(stderr);
        ExitProcess(3);
      } else
        nchecks++;

      /* The order Windows really sends: the query phase asks, the cancellation follows,
         and nothing un-asks it. On its own mirror, so no ordering can carry this case. */
      WhttOptRecreate();
      WhttOptSetEngineRunning(TRUE);
      termine = termine_requested = shell_terminated = soft_term_requested = 0;
      if (SessionEndStop(TRUE) != WHTT_STOP_ASKED) {
        fprintf(stderr, "FATAL: the post-ask case could not arm its own ask\n");
        fflush(stderr);
        ExitProcess(3);
      }
      if (SessionEndStop(FALSE) != WHTT_STOP_NOT_ENDING || !soft_term_requested
          || !global_opt->state.stop) {
        fprintf(stderr, "FATAL: a cancellation after the query phase claimed to leave the mirror running\n");
        fflush(stderr);
        ExitProcess(3);
      } else
        nchecks++;

      /* An option set no mirror is running must not be asked to stop. */
      WhttOptRecreate();
      termine = termine_requested = shell_terminated = soft_term_requested = 0;
      if (SessionEndStop(TRUE) != WHTT_STOP_NO_MIRROR || soft_term_requested
          || global_opt->state.stop) {
        fprintf(stderr, "FATAL: session end asked an option set no engine is running\n");
        fflush(stderr);
        ExitProcess(3);
      } else
        nchecks++;

      WhttOptDestroy();
      termine = soft_term_requested = 0;
      /* Pinned where the count is produced: a truncated list runs nothing and still prints. */
      if (nchecks != 9) {
        fprintf(stderr, "FATAL: session end ran %d checks, expected 9\n", nchecks);
        fflush(stderr);
        ExitProcess(3);
      }
      printf("session end ok on %d checks\n", nchecks);
    }
    /* No mirror runs under --selftest, so stage each state a free of global_opt meets:
       never run, still running, stopped, and crashed. */
    {
      static const DWORD prompt = 5000;   /* far below the waits a wrong gate would sit out */
      int nchecks = 0;
      DWORD t0;
      BOOL freed;
      LONG frees;

      WhttOptDestroy();
      WhttOptRecreate();
      frees = WhttOptFreeCount();
      t0 = GetTickCount();
      freed = WhttOptRecreate(60000);
      if (!freed || WhttOptFreeCount() != frees + 1 || global_opt == NULL
          || GetTickCount() - t0 > prompt) {
        fprintf(stderr, "FATAL: an option set no mirror ran on was kept or waited for\n");
        fflush(stderr);
        ExitProcess(3);
      } else
        nchecks++;

      WhttOptSetMainStarted();   /* is_ended stays 0, as in a mirror that never stops */
      frees = WhttOptFreeCount();
      if (WhttOptRecreate(SELFTEST_WAIT_MS) || WhttOptFreeCount() != frees
          || global_opt == NULL) {
        fprintf(stderr, "FATAL: an option set whose mirror still runs was freed\n");
        fflush(stderr);
        ExitProcess(3);
      } else
        nchecks++;

      WhttOptSetMainStarted();
      global_opt->state.is_ended = 1;   /* what hts_main2() writes last */
      frees = WhttOptFreeCount();
      t0 = GetTickCount();
      if (!WhttOptRecreate(60000) || WhttOptFreeCount() != frees + 1
          || GetTickCount() - t0 > prompt) {
        fprintf(stderr, "FATAL: an option set whose mirror stopped was kept or waited for\n");
        fflush(stderr);
        ExitProcess(3);
      } else
        nchecks++;

      WhttOptSetMainStarted();
      global_opt->state.is_ended = 1;
      WhttOptAbandon(global_opt);
      frees = WhttOptFreeCount();
      t0 = GetTickCount();
      if (WhttOptRecreate(60000) || WhttOptFreeCount() != frees
          || GetTickCount() - t0 > prompt) {
        fprintf(stderr, "FATAL: a crashed mirror's option set was freed or waited for\n");
        fflush(stderr);
        ExitProcess(3);
      } else
        nchecks++;

      /* a late flag from the previous mirror's thread names an option set already gone */
      {
        httrackp *const stale = hts_create_opt();
        WhttOptSetMainStarted();
        global_opt->state.is_ended = 1;
        WhttOptAbandon(stale);
        frees = WhttOptFreeCount();
        if (!WhttOptRecreate(60000) || WhttOptFreeCount() != frees + 1) {
          fprintf(stderr, "FATAL: abandoning another option set leaked this one\n");
          fflush(stderr);
          ExitProcess(3);
        } else
          nchecks++;
        hts_free_opt(stale);
      }

      /* a leak must not carry over to the next option set */
      frees = WhttOptFreeCount();
      t0 = GetTickCount();
      if (!WhttOptRecreate(60000) || WhttOptFreeCount() != frees + 1
          || GetTickCount() - t0 > prompt) {
        fprintf(stderr, "FATAL: a leaked option set's flags reached its replacement\n");
        fflush(stderr);
        ExitProcess(3);
      } else
        nchecks++;

      WhttOptSetMainStarted();
      frees = WhttOptFreeCount();
      if (WhttOptDestroy(0) || WhttOptFreeCount() != frees || global_opt != NULL) {
        fprintf(stderr, "FATAL: the last free let go of a running mirror's option set\n");
        fflush(stderr);
        ExitProcess(3);
      } else
        nchecks++;

      if (nchecks != 7) {
        fprintf(stderr, "FATAL: option set free ran %d checks, expected 7\n", nchecks);
        fflush(stderr);
        ExitProcess(3);
      }
      printf("option set free ok on %d checks\n", nchecks);
    }
    /* Mirror A outlived lance()'s wait and B began, so A's late end must leave B alone. */
    {
      httrackp *const optA = hts_create_opt();
      httrackp *const optB = hts_create_opt();
      httrackp *const optC = hts_create_opt();
      const LONG genA = WhttMirrorBegin();
      LONG genB, genC, finishes;
      struct { BOOL ok; const char *what; } r[32];
      int n = 0, nchecks = 0;
      char msg[1024];
      InpInfo before;
      hts_stat_struct stats;
      hts_mirror_stats published;
      HANDLE uninitB;
      BOOL abandoned;
      /* Records one check, and fails loudly rather than write past r. */
      auto check = [&](BOOL ok, const char *what) {
        if (n >= (int) _countof(r)) {
          fprintf(stderr, "FATAL: stale mirror has more checks than its %d slots\n", (int) _countof(r));
          fflush(stderr);
          ExitProcess(3);
        }
        r[n].ok = ok;
        r[n++].what = what;
      };

      WhttChainCallbacks(optA, genA);
      WhttOptRecreate(WHTT_OPT_STOP_WAIT_MS, genA);
      WhttOptSetEngineRunning(TRUE);    /* A's init callback */
      HTTRACK_result = -100;
      genB = WhttMirrorBegin();
      WhttChainCallbacks(optB, genB);
      check(HTTRACK_result == HTTRACK_NO_RESULT
            && WhttEndPanelFor(HTTRACK_result, HTS_TRUE) == WHTT_END_NO_RESULT,
            "B began on the previous mirror's result, or its end panel reads as finished");
      finishes = WhttMirrorFinishCount();

      /* B's engine thread still waits to free A's option set, so A's uninit must drop its claim. */
      optA->callbacks_fun->uninit.fun(optA->callbacks_fun->uninit.carg);
      check(WhttOptGuard().live() == NULL,
            "A's uninit kept its claim while B waited to free it");
      check(WhttMirrorFinishCount() == finishes,
            "A's uninit hung up or shut down during B");

      WhttOptRecreate(WHTT_OPT_STOP_WAIT_MS, genB);
      WhttOptSetEngineRunning(TRUE);    /* B's init callback */
      optA->callbacks_fun->uninit.fun(optA->callbacks_fun->uninit.carg);
      check(WhttOptGuard().live() != NULL && WhttMirrorFinishCount() == finishes,
            "A's uninit ended B's claim");

      check(!WhttMirrorEnd(genA, -100) && !termine && HTTRACK_result == HTTRACK_NO_RESULT,
            "A's end wrote B's termine or result");

      /* A's engine callbacks must not stop B or write into B's window. */
      check(optA->callbacks_fun->end.fun(optA->callbacks_fun->end.carg, optA) == 1
            && !termine,
            "A's end callback ended B, or did not return 1");
      /* A has published numbers and a refresh is pending, so an ungated tick would copy
         A's numbers into B's window. */
      memset(&published, 0, sizeof(published));
      published.struct_size = sizeof(published);
      published.stat.stat_files = 101;
      published.stat.stat_updated_files = 102;
      published.stat.stat_errors = 103;
      published.stat.stat_warnings = 104;
      published.stat.stat_infos = 105;
      published.stat.nbk = 106;
      published.stat.stat_nsocket = 107;
      published.stat.rate = 108;
      published.stat.nb = 109;
      published.stat.HTS_TOTAL_RECV = 110;
      optA->stats_copy = &published;
      stats = published.stat;
      SInfo.stat_written = 201;
      SInfo.stat_updated = 202;
      SInfo.stat_errors = 203;
      SInfo.stat_warnings = 204;
      SInfo.stat_infos = 205;
      SInfo.stat_timestart = -1;
      SInfo.ask_refresh = 1;
      before = SInfo;
      check(optA->callbacks_fun->loop.fun(optA->callbacks_fun->loop.carg, optA,
                                          NULL, 0, 0, 0, 0, 0, &stats) == 0
            && memcmp(&before, &SInfo, sizeof(SInfo)) == 0,
            "A's first loop callback went on, or reset B's start time");
      check(optA->callbacks_fun->loop.fun(optA->callbacks_fun->loop.carg, optA,
                                          NULL, 1, -1, 7, 9, 11, &stats) == 0
            && memcmp(&before, &SInfo, sizeof(SInfo)) == 0,
            "A's loop callback went on, or wrote B's progress");
      optA->stats_copy = NULL;    /* or hts_free_opt() would free the stack copy */
      SInfo.ask_refresh = 0;
      linkFailedReset();
      optA->callbacks_fun->linkfailed.fun(optA->callbacks_fun->linkfailed.carg, optA,
                                          "example.com", "/a.html", -2, "Connect Error");
      msg[0] = '\0';
      linkFailedAppend(msg, sizeof(msg));
      check(msg[0] == '\0',
            "A's linkfailed callback listed a link on B's end panel");

      /* The same calls for B must still reach B's state. */
      check(optB->callbacks_fun->loop.fun(optB->callbacks_fun->loop.carg, optB,
                                          NULL, 0, 0, 0, 0, 0, NULL) == 1
            && SInfo.stat_timestart != -1,
            "B's loop callback did not reach B's progress");
      optB->callbacks_fun->linkfailed.fun(optB->callbacks_fun->linkfailed.carg, optB,
                                          "example.com", "/a.html", -2, "Connect Error");
      linkFailedAppend(msg, sizeof(msg));
      check(msg[0] != '\0',
            "B's linkfailed callback did not reach B's end panel");
      linkFailedReset();
      optB->callbacks_fun->end.fun(optB->callbacks_fun->end.carg, optB);
      check(termine != 0,
            "B's end callback did not end B");
      termine = 0;
      /* C begins while B's uninit waits on WHTT_LOCK, so B must read its mirror under it. */
      WHTT_LOCK();
      uninitB = ::CreateThread(NULL, 0, selftestUninit, optB, 0, NULL);
      if (uninitB != NULL)
        WaitForSingleObject(uninitB, SELFTEST_PROMPT_MS);
      check(uninitB != NULL && WhttMirrorFinishCount() == finishes,
            "B's uninit checked its mirror without WHTT_LOCK");
      genC = WhttMirrorBegin();
      WHTT_UNLOCK();
      if (uninitB != NULL) {
        WaitForSingleObject(uninitB, INFINITE);
        CloseHandle(uninitB);
      }
      check(WhttOptGuard().live() == NULL && WhttMirrorFinishCount() == finishes,
            "B's uninit read its mirror before WHTT_LOCK, so it ended C");

      WhttChainCallbacks(optC, genC);
      WhttOptRecreate(WHTT_OPT_STOP_WAIT_MS, genC);
      WhttOptSetEngineRunning(TRUE);    /* C's init callback */
      optC->callbacks_fun->uninit.fun(optC->callbacks_fun->uninit.carg);
      check(WhttOptGuard().live() == NULL && WhttMirrorFinishCount() == finishes + 1,
            "C's uninit did not end C");
      check(WhttMirrorEnd(genC, 1) && termine && HTTRACK_result == 1,
            "C's end did not write its termine and result");

      /* A crash skips the uninit callback, so abandoning the option set drops its claim. */
      WhttOptSetEngineRunning(TRUE);
      WhttOptAbandon(optA);
      abandoned = WhttOptGuard().live() != NULL;
      WhttOptAbandon(global_opt);
      check(abandoned && WhttOptGuard().live() == NULL,
            "abandoning an option set did not drop its claim, or dropped another's");

      check(WhttEndPanelFor(HTTRACK_NO_RESULT, HTS_DEFAULT) == WHTT_END_NO_RESULT
            && WhttEndPanelFor(HTTRACK_NO_RESULT, HTS_FALSE) == WHTT_END_NO_RESULT,
            "a mirror whose result never came did not get its own end panel");
      check(WhttEndPanelFor(0, HTS_TRUE) == WHTT_END_FINISHED
            && WhttEndPanelFor(0, HTS_DEFAULT) == WHTT_END_FINISHED
            && WhttEndPanelFor(0, HTS_FALSE) == WHTT_END_STOPPED
            && WhttEndPanelFor(1, HTS_TRUE) == WHTT_END_ERROR
            && WhttEndPanelFor(1, HTS_FALSE) == WHTT_END_ERROR
            && WhttEndPanelFor(-100, HTS_TRUE) == WHTT_END_ERROR
            && WhttEndPanelFor(HTTRACK_NO_THREAD, HTS_TRUE) == WHTT_END_ERROR,
            "a finished, stopped or failed mirror got the wrong end panel");
      {
        char t[5][16];

        for(int k = 0 ; k < 5 ; k++)
          strcpybuff(t[k], "x");
        WhttEndTitleFor(WHTT_END_FINISHED, "Done\nmore", t[0], sizeof(t[0]));
        WhttEndTitleFor(WHTT_END_ERROR, "Failed\nmore", t[1], sizeof(t[1]));
        WhttEndTitleFor(WHTT_END_NO_RESULT, "No result\r\nmore", t[2], sizeof(t[2]));
        WhttEndTitleFor(WHTT_END_STOPPED, "Stopped\nmore", t[3], sizeof(t[3]));
        WhttEndTitleFor(WHTT_END_FINISHED, "Done", t[4], 0);
        check(t[0][0] == '\0' && strcmp(t[1], "Failed") == 0 && strcmp(t[2], "No result") == 0
              && strcmp(t[3], "Stopped") == 0 && strcmp(t[4], "x") == 0,
              "a failed or stopped mirror was not titled by its own end message");
      }
      {
        char dir[MAX_PATH], file[MAX_PATH];
        BOOL empty = FALSE, full = FALSE, missing = TRUE;

        if (GetTempPathA(sizeof(dir), dir) != 0 && GetTempFileNameA(dir, "whe", 0, file) != 0) {
          empty = WhttFileHasData(file);
          FILE *fp = fopen(file, "ab");
          if (fp != NULL) {
            fputs("x", fp);
            fclose(fp);
          }
          full = WhttFileHasData(file);
          DeleteFileA(file);
          missing = WhttFileHasData(file);
        }
        check(!empty && full && !missing,
              "the end page offers the error log when it is missing or empty");
      }

      for(int k = 0 ; k < n ; k++) {
        if (!r[k].ok) {
          fprintf(stderr, "FATAL: stale mirror: %s\n", r[k].what);
          fflush(stderr);
          ExitProcess(3);
        } else
          nchecks++;
      }
      hts_free_opt(optA);
      hts_free_opt(optB);
      hts_free_opt(optC);
      WhttOptDestroy();
      termine = 0;
      HTTRACK_result = 0;
      if (nchecks != 21) {
        fprintf(stderr, "FATAL: stale mirror ran %d checks, expected 21\n", nchecks);
        fflush(stderr);
        ExitProcess(3);
      }
      printf("stale mirror ok on %d checks\n", nchecks);
    }
    /* The engine fires linkfailed only on a real network failure, so call the hook. */
    {
      httrackp *const opt = hts_create_opt();
      static char longfil[3000];
      char msg[1024];
      int nchecks = 0;

      WhttChainCallbacks(opt, 0);
      if (opt->callbacks_fun->linkfailed.fun != httrackengine_linkfailed) {
        fprintf(stderr, "FATAL: the linkfailed hook is not installed\n");
        fflush(stderr);
        ExitProcess(3);
      } else
        nchecks++;
      hts_free_opt(opt);

      linkFailedReset();
      strcpybuff(msg, "X");
      linkFailedAppend(msg, sizeof(msg));
      if (strcmp(msg, "X") != 0) {
        fprintf(stderr, "FATAL: no failed link still added '%s'\n", msg);
        fflush(stderr);
        ExitProcess(3);
      } else
        nchecks++;

      httrackengine_linkfailed(NULL, NULL, "https://example.com", "/a.html", -2, "Connect Error");
      linkFailedAppend(msg, sizeof(msg));
      if (strstr(msg, "failed on the network: 1\n") == NULL
          || strstr(msg, "https://example.com/a.html (Connect Error)") == NULL
          || strstr(msg, "more") != NULL) {
        fprintf(stderr, "FATAL: one failed link reads '%s'\n", msg);
        fflush(stderr);
        ExitProcess(3);
      } else
        nchecks++;

      for(int k = 1 ; k <= 6 ; k++) {
        char fil[16];
        sprintf(fil, "/b%d", k);
        httrackengine_linkfailed(NULL, NULL, "example.com", fil, -4, "Time-out");
      }
      strcpybuff(msg, "X");
      linkFailedAppend(msg, sizeof(msg));
      /* the first five are listed, so /b4 is and /b5 is not */
      if (strstr(msg, "failed on the network: 7\n") == NULL
          || strstr(msg, "example.com/b4 (Time-out)") == NULL
          || strstr(msg, "/b5") != NULL
          || strstr(msg, "and 2 more") == NULL) {
        fprintf(stderr, "FATAL: seven failed links read '%s'\n", msg);
        fflush(stderr);
        ExitProcess(3);
      } else
        nchecks++;

      /* a message with no room left keeps its text rather than aborting */
      memset(msg, 'y', sizeof(msg) - 40);
      msg[sizeof(msg) - 40] = '\0';
      linkFailedAppend(msg, sizeof(msg));
      if (strlen(msg) != sizeof(msg) - 40) {
        fprintf(stderr, "FATAL: a full end message grew to %d bytes\n", (int) strlen(msg));
        fflush(stderr);
        ExitProcess(3);
      } else
        nchecks++;

      linkFailedReset();
      memset(longfil, 'x', sizeof(longfil) - 1);
      longfil[0] = '/';
      /* an e-acute whose second byte is the first one past the 97-byte cut */
      longfil[85] = '\xC3';
      longfil[86] = '\xA9';
      httrackengine_linkfailed(NULL, NULL, "example.com", longfil, -2, "Connect Error");
      strcpybuff(msg, "X");
      linkFailedAppend(msg, sizeof(msg));
      if (strlen(msg) > 200 || strstr(msg, "xxx...") == NULL || strchr(msg, '\xC3') != NULL) {
        fprintf(stderr, "FATAL: a long failed link was not cut on a character boundary, %d bytes\n", (int) strlen(msg));
        fflush(stderr);
        ExitProcess(3);
      } else
        nchecks++;

      /* the engine reports the FTP transfer a Stop cut as failed */
      {
        httrackp *const live = hts_create_opt();
        BOOL listed, after_stop;

        linkFailedReset();
        strcpybuff(msg, "X");
        httrackengine_linkfailed(NULL, live, "ftp://127.0.0.1", "/c.bin", -1, "");
        linkFailedAppend(msg, sizeof(msg));
        listed = strstr(msg, "ftp://127.0.0.1/c.bin") != NULL;
        linkFailedReset();
        strcpybuff(msg, "X");
        (void) hts_request_stop(live, 1);
        httrackengine_linkfailed(NULL, live, "ftp://127.0.0.1", "/c.bin", -1, "");
        linkFailedAppend(msg, sizeof(msg));
        after_stop = strcmp(msg, "X") != 0;
        hts_free_opt(live);
        if (!listed || after_stop) {
          fprintf(stderr, "FATAL: a stopped transfer: listed before the stop %d, after it %d\n",
                  (int) listed, (int) after_stop);
          fflush(stderr);
          ExitProcess(3);
        } else
          nchecks++;
      }

      linkFailedReset();
      strcpybuff(msg, "X");
      linkFailedAppend(msg, sizeof(msg));
      if (strcmp(msg, "X") != 0) {
        fprintf(stderr, "FATAL: a reset kept failed links\n");
        fflush(stderr);
        ExitProcess(3);
      } else
        nchecks++;

      if (nchecks != 8) {
        fprintf(stderr, "FATAL: failed links ran %d checks, expected 8\n", nchecks);
        fflush(stderr);
        ExitProcess(3);
      }
      printf("failed links ok on %d checks\n", nchecks);
    }
    /* No mirror runs under --selftest, so the verdict mapping is pinned here. */
    {
      static const struct { hts_tristate completed; BOOL want; } verdicts[] = {
        { HTS_TRUE, FALSE },
        { HTS_FALSE, TRUE },
        { HTS_DEFAULT, FALSE }   /* no mirror ran, so nothing was cut short */
      };
      static const struct { const char *msg; size_t size; const char *want; } lines[] = {
        { "one\ntwo", 64, "one" },
        { "one\r\ntwo", 64, "one" },
        { "no break at all", 64, "no break at all" },
        { "", 64, "" },
        { "\nsecond", 64, "" },
        { "abcdef", 4, "abc" },
        { "abcdef", 1, "" }
      };
      int nchecks = 0;
      for(size_t k=0 ; k<_countof(verdicts) ; k++) {
        if (isMirrorCutShort(verdicts[k].completed) != verdicts[k].want) {
          fprintf(stderr, "FATAL: verdict %d judged %s\n", (int) verdicts[k].completed,
                  verdicts[k].want ? "finished, expected cut short" : "cut short, expected finished");
          fflush(stderr);
          ExitProcess(3);
        } else
          nchecks++;
      }
      /* A missing key reads empty, so the panel would be blank with CI green. */
      if (LANG_F22s[0] == '\0') {
        fprintf(stderr, "FATAL: LANG_F22s is missing from the language files\n");
        fflush(stderr);
        ExitProcess(3);
      } else
        nchecks++;
      /* The stopped panel titles itself from its own first line, so pin the cut. */
      for(size_t k=0 ; k<_countof(lines) ; k++) {
        char got[64];
        size_t written;

        memset(got, 'x', sizeof(got));
        firstLineOf(lines[k].msg, got, lines[k].size);
        if (strcmp(got, lines[k].want) != 0) {
          fprintf(stderr, "FATAL: first line of '%s' in %d bytes is '%s', expected '%s'\n",
                  lines[k].msg, (int) lines[k].size, got, lines[k].want);
          fflush(stderr);
          ExitProcess(3);
        } else
          nchecks++;
        /* strcmp stops at the NUL, so on its own it cannot see a copy that ran past the
           source's NUL or past SIZE. Both overrun the live 256-byte title. */
        written = strlen(got) + 1;
        for(size_t j=written ; j<sizeof(got) ; j++) {
          if (got[j] != 'x') {
            fprintf(stderr, "FATAL: first line of '%s' wrote %d bytes but touched byte %d\n",
                    lines[k].msg, (int) written, (int) j);
            fflush(stderr);
            ExitProcess(3);
          }
        }
        nchecks++;
      }
      /* size 0 has nowhere to put the NUL, so it must write nothing at all. */
      {
        char got[2] = { 'x', 'y' };
        firstLineOf("one\ntwo", got, 0);
        if (got[0] != 'x' || got[1] != 'y') {
          fprintf(stderr, "FATAL: firstLineOf wrote into a zero-sized buffer\n");
          fflush(stderr);
          ExitProcess(3);
        } else
          nchecks++;
      }
      /* The live string too, because tools/check-stop-title.py only reads the catalogs
         the engine ships and this one is whatever the running language loaded. */
      {
        const char *stopped = LANG(LANG_F22s);
        const char *brk = strpbrk(stopped, "\r\n");
        char title[sizeof(end_mirror_title)];

        firstLineOf(stopped, title, sizeof(title));
        if (title[0] == '\0') {
          fprintf(stderr, "FATAL: LANG_F22s has no first line to title the panel with\n");
          fflush(stderr);
          ExitProcess(3);
        } else
          nchecks++;
        if (brk == NULL || (size_t) (brk - stopped) >= sizeof(title)) {
          fprintf(stderr, "FATAL: LANG_F22s breaks at %d of %d bytes, so the title would be "
                          "the message\n", brk != NULL ? (int) (brk - stopped) : -1,
                  (int) sizeof(title));
          fflush(stderr);
          ExitProcess(3);
        } else
          nchecks++;
      }
      /* Pinned where the count is produced: a truncated list runs nothing and still prints. */
      if (nchecks != 21) {
        fprintf(stderr, "FATAL: end-of-mirror verdict ran %d checks, expected 21\n", nchecks);
        fflush(stderr);
        ExitProcess(3);
      }
      printf("end-of-mirror verdict ok on %d checks\n", nchecks);
    }
    /* No mirror runs under --selftest, so the wait that guards its results is pinned here. */
    {
      const HANDLE ready = CreateEvent(NULL, TRUE, TRUE, NULL);
      const HANDLE pending = CreateEvent(NULL, TRUE, FALSE, NULL);
      const DWORD lateLeast = SELFTEST_WAIT_MS - SELFTEST_SLACK_MS;
      const DWORD lateMost = SELFTEST_WAIT_MS + SELFTEST_LATE_SLACK_MS;
      int endCalled = 1, endPending = 0;
      int nchecks = 0;
      HANDLE late;

      selftestLateResults = CreateEvent(NULL, TRUE, FALSE, NULL);
      if (ready == NULL || pending == NULL || selftestLateResults == NULL) {
        fprintf(stderr, "FATAL: could not create the events the engine wait is tested with\n");
        fflush(stderr);
        ExitProcess(3);
      }
      /* Each answer below is already there, so the wait must come back at once. Without that
         upper bound a wait that always burns its whole timeout reads as a pass. */
      nchecks += checkEngineWait("results written", ready, &endCalled, 0, TRUE,
                                 0, SELFTEST_PROMPT_MS);
      nchecks += checkEngineWait("engine still tearing down", pending, &endCalled, 0, FALSE,
                                 0, SELFTEST_PROMPT_MS);
      /* The engine can return without its end-of-mirror callback, on an error. */
      nchecks += checkEngineWait("results written with no callback", ready, &endPending, 0, TRUE,
                                 0, SELFTEST_PROMPT_MS);
      /* CreateEvent can fail, and the callback is then all the wait has to go on. */
      nchecks += checkEngineWait("no event, mirror over", NULL, &endCalled, 0, FALSE,
                                 0, SELFTEST_PROMPT_MS);
      /* The bound covers the teardown the callback fires in the middle of. This case has
         nothing to poll, so it lands ON its bound: a wait that scaled the bound lands off it. */
      nchecks += checkEngineWait("engine never returns", pending, &endCalled, SELFTEST_WAIT_MS,
                                 FALSE, lateLeast, SELFTEST_WAIT_MS + SELFTEST_PROMPT_MS);
      /* The mirror half has no bound, so end the mirror late and ask for a bound of zero,
         which a wait that skipped that half would return from at once. */
      late = selftestStartLateEngine();
      nchecks += checkEngineWait("mirror ends late", pending, &selftestEndCalled, 0, FALSE,
                                 lateLeast, lateMost);
      WaitForSingleObject(late, INFINITE);
      CloseHandle(late);
      /* Same for the fallback, which must wait for the callback rather than give up at once. */
      late = selftestStartLateEngine();
      nchecks += checkEngineWait("no event, mirror ends late", NULL, &selftestEndCalled, 0, FALSE,
                                 lateLeast, lateMost);
      WaitForSingleObject(late, INFINITE);
      CloseHandle(late);
      /* Results arriving DURING the bounded wait, which nothing above exercises. The bound is
         the real one, so a wait that sleeps it away answers 60 s late instead of 250 ms. */
      late = selftestStartLateEngine();
      nchecks += checkEngineWait("results written late", selftestLateResults, &endCalled,
                                 ENGINE_RESULTS_TIMEOUT_MS, TRUE, lateLeast, lateMost);
      WaitForSingleObject(late, INFINITE);
      CloseHandle(late);
      CloseHandle(ready);
      CloseHandle(pending);
      CloseHandle(selftestLateResults);
      selftestLateResults = NULL;
      /* Pinned where the count is produced: a truncated list runs nothing and still prints. */
      if (nchecks != 16) {
        fprintf(stderr, "FATAL: engine results wait ran %d checks, expected 16\n", nchecks);
        fflush(stderr);
        ExitProcess(3);
      }
      printf("engine results wait ok on %d checks\n", nchecks);
    }
    /* Portable mode decides which store this run writes to. The two CI legs assert
       opposite suffixes, so a mode wired to a constant reds one of them. */
    {
      int nchecks = 0;
      const BOOL portable = WhttPortable();
      if ((m_pszRegistryKey != NULL) == (portable != FALSE)) {
        fprintf(stderr, "FATAL: portable=%d yet the registry key is %s\n",
                (int) portable, m_pszRegistryKey != NULL ? "set" : "unset");
        fflush(stderr);
        ExitProcess(3);
      } else
        nchecks++;
      /* Counted only where it asserts, so the registry leg cannot borrow its number. */
      if (portable) {
        if (m_pszProfileName == NULL || WhttPortableIni() != m_pszProfileName) {
          fprintf(stderr, "FATAL: settings go to '%s', not '%s'\n",
                  m_pszProfileName != NULL ? m_pszProfileName : "(null)", (LPCSTR) WhttPortableIni());
          fflush(stderr);
          ExitProcess(3);
        } else
          nchecks++;
      }
      /* Portable only: an unreachable store would still pass every check above, and the
         probe would otherwise leave a registry section behind. */
      if (portable) {
        static const char *const section = "SelfTest";
        WriteProfileString(section, "store", "kept");
        const CString got = GetProfileString(section, "store");
        WriteProfileString(section, NULL, NULL);   /* the probe must not stay behind */
        if (got != "kept") {
          fprintf(stderr, "FATAL: the settings store kept '%s', not 'kept'\n", (LPCSTR) got);
          fflush(stderr);
          ExitProcess(3);
        } else
          nchecks++;
      }
      {
        const CString base = WhttDefaultBasePath();
        const BOOL beside = (base.Right(9) == "\\Websites");
        const CString old = LANG(LANG_S20);
        char profile[MAX_PATH] = "";
        (void) SHGetFolderPathA(NULL, CSIDL_PROFILE, NULL, SHGFP_TYPE_CURRENT, profile);
        BOOL right = (base == (WhttIsDirectory(old) || !WhttIsDirectory(profile)
                               ? old : CString(profileBasePath(profile, old).c_str())));
        /* An existing old folder must win: create it for the probe when it is missing. */
        if (!portable && right && !WhttIsDirectory(old) && CreateDirectory(old, NULL)) {
          right = (WhttDefaultBasePath() == old);
          RemoveDirectory(old);
        }
        if (portable ? !beside : !right) {
          fprintf(stderr, "FATAL: new projects would default to '%s'\n", (LPCSTR) base);
          fflush(stderr);
          ExitProcess(3);
        } else
          nchecks++;
      }
      /* Straight-line, so this fires on a deleted check rather than on any input. */
      const int want = portable ? 4 : 2;
      if (nchecks != want) {
        fprintf(stderr, "FATAL: settings store ran %d checks, expected %d\n", nchecks, want);
        fflush(stderr);
        ExitProcess(3);
      }
      /* The two CI legs pin opposite answers here. The block below carries the decision out
         and reports where it landed. */
      printf("settings store ok on %d checks (%s, %s)\n", nchecks,
             portable ? "portable ini" : "registry",
             WhttShouldAssociate() ? "associates" : "no association");
    }
    /* Runs the real registration, because no read-only check can see which hive answers. */
    {
      int nchecks = 0;
      const BOOL wanted = WhttShouldAssociate();
      /* The writer hardcodes the names WinHTTrack.rc gives the document template, so a rename
         there would register a type that opens nothing. */
      CString doc, ext, progid, typeName;
      doc.LoadString(IDR_MAINFRAME);
      AfxExtractSubString(ext, doc, CDocTemplate::filterExt, '\n');
      AfxExtractSubString(progid, doc, CDocTemplate::regFileTypeId, '\n');
      AfxExtractSubString(typeName, doc, CDocTemplate::regFileTypeName, '\n');
      if (ext != WHTT_EXT || progid != WHTT_PROGID || typeName != WHTT_TYPENAME) {
        fprintf(stderr, "FATAL: the document template says '%s' '%s' '%s'\n",
                (LPCSTR) ext, (LPCSTR) progid, (LPCSTR) typeName);
        fflush(stderr);
        ExitProcess(3);
      } else
        nchecks++;
      const char *hive = "not asked";
      if (wanted) {
        CString owner;
        hive = WhttAssociateFileType();
        /* Not a failure: leaving another program's extension alone is what the writer does. */
        if (hive == NULL && WhttReadRegString(HKEY_CLASSES_ROOT, WHTT_EXT, NULL, owner)
            && owner != WHTT_PROGID)
          hive = "taken";
        if (hive == NULL) {
          fprintf(stderr, "FATAL: %s opens nothing, and this copy asked to be registered\n",
                  WHTT_EXT);
          fflush(stderr);
          ExitProcess(3);
        } else
          nchecks++;
      }
      /* No branching here, so this catches a deleted check, not bad input. */
      const int want = wanted ? 2 : 1;
      if (nchecks != want) {
        fprintf(stderr, "FATAL: file type ran %d checks, expected %d\n", nchecks, want);
        fflush(stderr);
        ExitProcess(3);
      }
      printf("file type ok on %d checks (%s)\n", nchecks, hive);
      /* Ask the shell what it would run, which no registry read can answer. Reported rather
         than asserted, because the user's own "Open with" choice wins and is theirs. */
      {
        char opens[MAX_PATH] = "(none)";
        DWORD size = (DWORD) sizeof(opens);
        if (AssocQueryStringA(ASSOCF_NONE, ASSOCSTR_EXECUTABLE, WHTT_EXT, "open", opens, &size)
            != S_OK)
          strcpybuff(opens, "(none)");
        printf("file type opens %s\n", opens);
      }
    }
    /* Exercise the crash reporter for real: a Release PDB built without line info, or a
       first-chance hook that never registered, both still produce a plausible-looking
       report that names nothing. Only throwing proves the chain resolves. */
    TRY {
      AfxThrowInvalidArgException();
    } CATCH_ALL(e) {
      TCHAR reason[256];
      if (!e->GetErrorMessage(reason, _countof(reason))) {
        _tcscpy_s(reason, _countof(reason), _T("(no description)"));
      }
      CrashReportLogException(reason);
    } END_CATCH_ALL
    /* Printed through the reporter's own header, so the line CI checks exercises it. */
    printf("%s: startup ok\n", CrashReportHeader());
    fflush(stdout);
    ExitProcess(0);
  }
  
  /* INDISPENSABLE pour le drag&drop! */
  InitCommonControls();
  if (!AfxOleInit())
  {
	  AfxMessageBox(LANG(LANG_F1));
	  return FALSE;
  }
  AfxEnableControlContainer();
  
  // Pointeur sur CShellApp
  CShellApp_app=&app;
  this_app=this;
  _Cinprogress_inst=NULL;
  LibRasUse=0;

	// Standard initialization
	// If you are not using these features and wish to reduce the size
	//  of your final executable, you should remove from the following
	//  the specific initialization routines you do not need.

  httrack_icon=AfxGetApp()->LoadIcon(IDR_MAINFRAME);

	LoadStdProfileSettings();  // Load standard INI file options (including MRU)

	// Register the application's document templates.  Document templates
	//  serve as the connection between documents, frame windows and views.

  // DOC //
	CMultiDocTemplate* pDocTemplate;
	pDocTemplate = new CMultiDocTemplate(
		IDR_MAINFRAME,
		RUNTIME_CLASS(CWinHTTrackDoc),
		RUNTIME_CLASS(CSplitterFrame),       // main SDI frame window
		RUNTIME_CLASS(CView)); 
	AddDocTemplate(pDocTemplate);

  /*
	CMDIFrameWnd* pMainFrame = new CMDIFrameWnd;
	if (!pMainFrame->LoadFrame(IDR_MAINFRAME))
		return FALSE;
  */

	// create main window
	CMainFrame* pMainFrame = new CMainFrame;
	if (!pMainFrame->LoadFrame(IDR_MAINFRAME))
		return FALSE;
	m_pMainWnd = pMainFrame;
	int nCmdShow = m_nCmdShow;


  // Also in this example, there is only one menubar shared between
	//  all the views.  The automatic menu enabling support of MFC
	//  will disable the menu items that don't apply based on the
	//  currently active view.  The one MenuBar is used for all
	//  document types, including when there are no open documents.

  // enable file manager drag/drop and DDE Execute open
	pMainFrame->DragAcceptFiles();

  // Now finally show the main menu
	//pMainFrame->ShowWindow(m_nCmdShow);
	//pMainFrame->UpdateWindow();
	m_pMainWnd = pMainFrame;

  // command line arguments are ignored, create a new (empty) document
	//OnFileNew();
  // DOC //

  // Parse command line for standard shell commands, DDE, file open
  CCommandLineInfo cmdInfo;
  ParseCommandLine(cmdInfo);

  TCHAR ModulePath[MAX_PATH + 1];
  ModulePath[0] = '\0';
  ::GetModuleFileName(NULL, ModulePath, sizeof(ModulePath)/sizeof(TCHAR) - 1);
  hts_rootdir(ModulePath);

  // Restore position
	((CMainFrame*)m_pMainWnd)->InitialShowWindow(nCmdShow);
	pMainFrame->UpdateWindow();

	// Dispatch commands specified on the command line
	if (!ProcessShellCommand(cmdInfo))
		return FALSE;

  // Init Winsock
  WSockInit();

  /* On a thread of its own: none of it may delay startup, and OnIdle() collects the answer.
     Must precede the first-run About below, which otherwise has no verdict to show (#152). */
  WhttSigCheckStart(m_pMainWnd != NULL ? m_pMainWnd->GetSafeHwnd() : NULL);

	// The one and only window has been initialized, so show and update it.
	//m_pMainWnd->ShowWindow(SW_SHOW);
	//m_pMainWnd->UpdateWindow();

  /*CWinApp* app=AfxGetApp();
  POSITION pos;
  pos=app->GetFirstDocTemplatePosition();
  CDocTemplate* templ = app->GetNextDocTemplate(pos);
  pos=templ->GetFirstDocPosition();
  CDocument* doc  = templ->GetNextDoc(pos);

  CRuntimeClass* pRuntimeClass = RUNTIME_CLASS( CTest );
  CObject* pObject = pRuntimeClass->CreateObject();
  ASSERT( pObject->IsKindOf( RUNTIME_CLASS( CTest ) ) );
  
  doc->AddView((CView*) pObject);
  */

  {
    // enable file manager drag/drop and DDE Execute open
    EnableShellOpen();

    CWinApp* pApp = AfxGetApp();

    if (WhttShouldAssociate())
      WhttAssociateFileType();

    // Infos la 1ere fois!
    if (pApp->GetProfileInt("Interface","FirstRun",0) != 3) {
      pApp->WriteProfileInt("Interface","FirstRun",3);

      Cabout about;
      about.DoModal();
      
      // Default proxy? Check is the current IP looks local or not.
      BOOL isPublic = FALSE;
      char hostname[256];
      if (gethostname(hostname, sizeof(hostname) - 1) == 0) {
        struct addrinfo* res = NULL;
        struct addrinfo hints;
        memset(&hints, 0, sizeof(hints));
        hints.ai_family = PF_UNSPEC;
        hints.ai_socktype = SOCK_STREAM;
        hints.ai_protocol = IPPROTO_TCP;
        if (getaddrinfo(hostname, NULL, &hints, &res) == 0) {
          if (res->ai_addr != NULL && res->ai_addrlen > 0) {
            if (res->ai_family == AF_INET) {
              sockaddr_in *const si = (sockaddr_in*) res->ai_addr;
              const unsigned char *const ipv4 = (unsigned char*) &si->sin_addr;
              isPublic = ! (
                ipv4[0] == 10  /* 10/8 */
                || (ipv4[0] == 192 && ipv4[1] == 168)  /* 192.168/16 */
                || (ipv4[0] == 172 && ipv4[1] >= 16 && ipv4[1] <= 31)  /* 172.16/12 */
                );
            } else if (res->ai_family == AF_INET6) {  /* assume no more proxy */
              isPublic = TRUE;
            }
          }
        }
        if (res) {
          freeaddrinfo(res);
        }
      }
      if (!isPublic && maintab) {
        maintab->DefineDefaultProxy();
        if (maintab->DoModal()!=IDCANCEL) {
          // Default proxy values
          CString strSection       = "OptionsValues";
          MyWriteProfileString("",strSection, "Proxy",maintab->m_option10.m_proxy);
          MyWriteProfileString("",strSection, "Port",maintab->m_option10.m_port);
        }
        maintab->UnDefineDefaultProxy();
      }
    }
  }
  

#ifdef HTTRACK_AFF_WARNING
#ifndef _DEBUG
  AfxMessageBox("--WARNING--\r\n"HTTRACK_AFF_WARNING);
#endif
#endif

  return TRUE;
}


/* Where the signature verdict reaches the user. Only while the main window is enabled:
   MFC disables it under a modal dialog, and opening a second one on top of the first is
   how this program has broken before. The one-shot is not consumed until then, so the
   warning waits rather than being lost. */
BOOL CWinHTTrackApp::OnIdle(LONG lCount) {
  CWnd *const main = AfxGetMainWnd();

  if (main != NULL && main->IsWindowEnabled() && WhttSigTakeWarning()) {
    CUnofficial warning(main);
    warning.DoModal();
  }
  return CWinApp::OnIdle(lCount);
}

BOOL CWinHTTrackApp::WSockInit() {
  // Initialiser WINSOCK
  WORD   wVersionRequested; /* requested version WinSock API */ 
  WSADATA wsadata;        /* Windows Sockets API data */
  {
    int stat;
    wVersionRequested = 0x0101;
    stat = WSAStartup( wVersionRequested, &wsadata );
    if (stat != 0) {
      //HTS_PANIC_PRINTF("Winsock not found!\n");
    } else if (LOBYTE(wsadata.wVersion) != 1  && HIBYTE(wsadata.wVersion) != 1) {
      //HTS_PANIC_PRINTF("WINSOCK.DLL does not support version 1.1\n");
      WSACleanup();
    }
  }
  // Fin Initialiser WINSOCK
  return TRUE;
}

/////////////////////////////////////////////////////////////////////////////
// CAboutDlg dialog used for App About

/*
class CAboutDlg : public CDialog
{
public:
	CAboutDlg();

// Dialog Data
	//{{AFX_DATA(CAboutDlg)
	enum { IDD = IDD_ABOUTBOX };
	//}}AFX_DATA

	// ClassWizard generated virtual function overrides
	//{{AFX_VIRTUAL(CAboutDlg)
	protected:
	virtual void DoDataExchange(CDataExchange* pDX);    // DDX/DDV support
	//}}AFX_VIRTUAL

// Implementation
protected:
	//{{AFX_MSG(CAboutDlg)
		// No message handlers
	//}}AFX_MSG
	DECLARE_MESSAGE_MAP()
};

CAboutDlg::CAboutDlg() : CDialog(CAboutDlg::IDD)
{
	//{{AFX_DATA_INIT(CAboutDlg)
	//}}AFX_DATA_INIT
}

void CAboutDlg::DoDataExchange(CDataExchange* pDX)
{
	CDialog::DoDataExchange(pDX);
	//{{AFX_DATA_MAP(CAboutDlg)
	//}}AFX_DATA_MAP
}

BEGIN_MESSAGE_MAP(CAboutDlg, CDialog)
	//{{AFX_MSG_MAP(CAboutDlg)
		// No message handlers
	//}}AFX_MSG_MAP
END_MESSAGE_MAP()
*/

// App command to run the dialog
void CWinHTTrackApp::OnAppAbout()
{
  Cabout about;
  about.DoModal();
//	CAboutDlg aboutDlg;
//	aboutDlg.DoModal();
}


/* Request: Set new view in the splitter window (when clicking on finished, for example) */
/*extern "C" {
  int hts_resetvar(void);
}*/

void CWinHTTrackApp::OnViewRestart() {
  //CloseAllDocuments(FALSE);
  //OnFileNew();

  /* Free library */
  WHTT_LOCK();
  //hts_resetvar();
  WHTT_UNLOCK();

  this_CSplitterFrame->SetNewView(0,1,RUNTIME_CLASS(CDialogContainer));
}

void CWinHTTrackApp::OnWizRequest2() {
  wizard2 diawiz2;
  diawiz2.m_question=WIZ_question;
  if (diawiz2.DoModal()==IDOK)
  strcpybuff(WIZ_reponse,"YES");
  else
    strcpybuff(WIZ_reponse,"NO");
}

void CWinHTTrackApp::OnWizRequest3() {
  WizLinks diawiz3;
  diawiz3.m_url=WIZ_question;
  if (diawiz3.DoModal()==IDskipall)
    strcpybuff(WIZ_reponse,"*");
  else
    WizLinkAnswer(diawiz3.m_lnk, diawiz3.m_scope, WIZ_reponse, sizeof(WIZ_reponse));
}


//


/////////////////////////////////////////////////////////////////////////////
// CWinHTTrackApp message handlers

// Ne fait pas partie de la classe
/*
UINT RunBackEngine( LPVOID pP ) {
  static int running=0;
  if (running)
    return 0;
  running=1;
  {
    CWinApp* app=AfxGetApp();
    POSITION pos;
    pos=app->GetFirstDocTemplatePosition();
    CDocTemplate* templ = app->GetNextDocTemplate(pos);
    pos=templ->GetFirstDocPosition();
    CDocument* doc  = templ->GetNextDoc(pos);
    pos=doc->GetFirstViewPosition();
    CView*     view = doc->GetNextView(pos);
    App_Main_HWND=view->m_hWnd;
  }
  //
  CShellApp app;
  app.InitInstance();
  running=0;
  return 0;
}
*/

/*
void CWinHTTrackApp::OnWizard() {
  //this_CSplitterFrame->SetNewView(0,1,RUNTIME_CLASS(CDialogContainer));
}
*/

afx_msg void CWinHTTrackApp::OnFileNew( ) {
  OpenDocumentFile("");
}

afx_msg void CWinHTTrackApp::OnFileOpen( ) {
  /* Not CWinApp::OnFileOpen(): its dialog ignores WhttOfnFlags(), which portable mode
     needs to skip the Recent folder. The rest is what MFC did, down to opening through
     AfxGetApp() so that the same overload is picked. */
  static char szFilter[256];
  strcpybuff(szFilter,"WinHTTrack Website Copier Project (*.whtt)|*.whtt|All files (*.*)|*.*||");
  CFileDialog dial(TRUE,"whtt",NULL,
                   OFN_HIDEREADONLY | OFN_FILEMUSTEXIST | WhttOfnFlags(),szFilter);
  if (dial.DoModal() == IDOK)
    AfxGetApp()->OpenDocumentFile(dial.GetPathName());
}

void CWinHTTrackApp::OnFileSave() {
}

void CWinHTTrackApp::OnFileSaveAs() 
{
	// TODO: Add your command handler code here
	
}

void CWinHTTrackApp::OnFileDelete()
{
  static char szFilter[256];
  strcpybuff(szFilter,"WinHTTrack Website Copier Project (*.whtt)|*.whtt||");
  CFileDialog* dial = new CFileDialog(true,"whtt",NULL,OFN_HIDEREADONLY | WhttOfnFlags(),szFilter);
  if (dial->DoModal() == IDOK) {
    CString st=dial->GetPathName();
    if (fexist((char*) LPCTSTR(st))) {
      int pos=st.ReverseFind('.');
      CString dir=st.Left(pos)+"\\";
      char msg[1000];
      sprintf(msg,"%s\r\n%s",LANG_DELETECONF,(LPCTSTR)dir);
      if (AfxMessageBox(msg,MB_OKCANCEL)==IDOK) {
        if (remove(st)) {
          AfxMessageBox("Error deleting "+st);
        } else {
          RmDir(dir);
        }
      }
    } else
      AfxMessageBox(LANG(LANG_G26 /*"File not found!","Fichier introuvable!"*/));
  }
  delete dial;
}

void CWinHTTrackApp::OnBrowseWebsites()
{
  CString st=dialog0->GetBasePath();

  if (st.GetLength()<=1) {
    CString strSection       = "DefaultValues";    
    CWinApp* pApp = AfxGetApp();
    st = pApp->GetProfileString(strSection, "BasePath");
    st += "\\";
  }

  st+="index.html";
  ShellExecute(NULL,"open",st,"","",SW_RESTORE);	
}

BOOL CWinHTTrackApp::RmDir(CString srcpath) {
  CWaitCursor wait;

  if (srcpath.GetLength()==0)
    return FALSE;

  // A junction or symlink must be unlinked, never descended: its target is outside what the user confirmed.
  const DWORD attr = GetFileAttributes(srcpath);
  if (attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_REPARSE_POINT)) {
    if (!RemoveDirectory(srcpath)) {
      AfxMessageBox("Error deleting "+srcpath);
      return FALSE;
    }
    return TRUE;
  }

  CString path=srcpath;
  WIN32_FIND_DATA find;
  BOOL ok = TRUE;
  if (path.Right(1)!="\\")
    path+="\\";
  HANDLE h = FindFirstFile(path+"*.*",&find);
  if (h != INVALID_HANDLE_VALUE) {
    do {
      if (!(find.dwFileAttributes  & FILE_ATTRIBUTE_SYSTEM ))
      if (strcmp(find.cFileName,".."))
      if (strcmp(find.cFileName,"."))
        if (!(find.dwFileAttributes  & FILE_ATTRIBUTE_DIRECTORY )) {
          if (remove(path+find.cFileName)) {
            AfxMessageBox("Error deleting "+path+find.cFileName);
            ok = FALSE;
          }
        } else {
          if (!RmDir(path+find.cFileName))
            ok = FALSE;
        }
    } while(ok && FindNextFile(h,&find));
    FindClose(h);
  }
  if (!ok)
    return FALSE;
  if (rmdir(srcpath)) {
    AfxMessageBox("Error deleting "+srcpath);
    return FALSE;
  }
  return TRUE;
}


void CWinHTTrackApp::OnFileMruFile1() 
{
	// TODO: Add your command handler code here
	
}

void CWinHTTrackApp::Onipabout() 
{
  Cabout about;
  about.DoModal();
}

void CWinHTTrackApp::OnUpdate() 
{
  const CString st = UpdateUrl();
  if (!ShellOpen(st, SW_SHOWNORMAL))
    AfxMessageBox("Cannot open a web browser for " + st);
}

// Appel aide
void CWinHTTrackApp::OnHelpInfo2() {
  (void) OnHelpInfo(NULL);
}

BOOL CWinHTTrackApp::OnHelpInfo(HELPINFO* dummy) 
{
  HtsHelper->HelpTopic("step-address");
  return true;
}

// Forwards

void CWinHTTrackApp::FwOnhide() {
  if (this_CSplitterFrame)
    this_CSplitterFrame->Onhide();
  else
    AfxMessageBox(LANG_ACTIONNYP,MB_OK);
}

void CWinHTTrackApp::FwOnLoadprofile() {
  if ((dialog1!=NULL) && (maintab!=NULL))
    dialog1->OnLoadprofile();
  else
    AfxMessageBox(LANG_ACTIONNYP,MB_OK);
}
void CWinHTTrackApp::FwOnSaveprofile() {
  if ((dialog1!=NULL) && (maintab!=NULL))
    dialog1->OnSaveprofile();
  else
    AfxMessageBox(LANG_ACTIONNYP,MB_OK);
}
void CWinHTTrackApp::FwOnLoaddefault() {
  if ((dialog1!=NULL) && (maintab!=NULL))
    dialog1->OnLoaddefault();
  else
    AfxMessageBox(LANG_ACTIONNYP,MB_OK);
}
void CWinHTTrackApp::FwOnSavedefault() {
  if ((dialog1!=NULL) && (maintab!=NULL))
    dialog1->OnSavedefault();
  else
    AfxMessageBox(LANG_ACTIONNYP,MB_OK);
}
void CWinHTTrackApp::FwOnResetdefault() {
  if ((dialog1!=NULL) && (maintab!=NULL))
    dialog1->OnResetdefault();
  else
    AfxMessageBox(LANG_ACTIONNYP,MB_OK);
}

//

void CWinHTTrackApp::FwOnModifyOpt() {
  if ((inprogress!=NULL) && (maintab!=NULL))
    inprogress->OnModifyOpt();
  else
    AfxMessageBox(LANG_ACTIONNYP,MB_OK);
}

void CWinHTTrackApp::FwOnPause() {
  if ((inprogress!=NULL) && (maintab!=NULL))
    inprogress->OnPause();
  else
    AfxMessageBox(LANG_ACTIONNYP,MB_OK);
}

void CWinHTTrackApp::FwOniplogLog() {
  if ((inprogress!=NULL) && (maintab!=NULL))
    inprogress->OniplogLog();
  else
    AfxMessageBox(LANG_ACTIONNYP,MB_OK);
}

void CWinHTTrackApp::FwOniplogErr() {
  if ((inprogress!=NULL) && (maintab!=NULL))
    inprogress->OniplogErr();
  else
    AfxMessageBox(LANG_ACTIONNYP,MB_OK);
}

void CWinHTTrackApp::FwOnViewTransfers() {
  if ((inprogress!=NULL) && (maintab!=NULL))
    inprogress->OnViewTransfers();
  else
    AfxMessageBox(LANG_ACTIONNYP,MB_OK);
}

/* MFC's list writes a shortcut to %AppData% and the jump list, naming a drive letter a
   stick does not keep. Portable runs get no recent files. */
void CWinHTTrackApp::AddToRecentFileList(LPCTSTR lpszPathName)
{
  if (!WhttPortable())
    CWinApp::AddToRecentFileList(lpszPathName);
}

CDocument* CWinHTTrackApp::OpenDocumentFile( LPCTSTR lpszFileName)
{
  // Eviter deux fenêtres (un seul document)
  // Le CMultui..->CSingleDoc.. est trop complexe à changer (à cause du splitter-wnd)
  int count=1;

  { /* Check if a document exists, and if exists if empty or not, and if name is different */
    POSITION pos;
    pos=GetFirstDocTemplatePosition();
    if (pos) {
      CDocTemplate* tmpl=GetNextDocTemplate(pos);
      if (tmpl) {
        pos=tmpl->GetFirstDocPosition();
        if (pos) {
          CDocument* doc  = tmpl->GetNextDoc(pos);
          if (doc) {
            if (dialog0->GetName().GetLength()==0) {
              CloseAllDocuments(FALSE);
              count=0;        /* No documents */
            } else {
              if (dialog0->GetPath0()+".whtt" == LPCSTR(lpszFileName))
                return NULL;
            }
          }
        } else
          count=0;          /* No documents */
      }
    }
  }

  // Ouvrir nouvelle instance
  if (count) {
    char cmdl[2048];
    TCHAR ModulePath[MAX_PATH + 1];
    ModulePath[0] = '\0';
    ::GetModuleFileName(NULL, ModulePath, sizeof(ModulePath)/sizeof(TCHAR) - 1);
    CString name = ModulePath;
    strcpybuff(cmdl,"\"");
    strcatbuff(cmdl,lpszFileName);
    strcatbuff(cmdl,"\"");
    ShellExecute(NULL,"open",name,cmdl,"",SW_RESTORE);
    return NULL;
  }

  // Ouvrir nouveau?
  //if (count)
  //  return;       // ne rien faire, car limité à 1 document
  //count++;

  /* Ouvrir */
  /*
  CWinApp* app=AfxGetApp();
  POSITION pos;
  pos=app->GetFirstDocTemplatePosition();
  CDocTemplate* templ = app->GetNextDocTemplate(pos);
  pos=templ->GetFirstDocPosition();
  if (pos) {
    CDocument* doc  = templ->GetNextDoc(pos);
    if (doc)
      if (!doc->SaveModified())
        return NULL;
  }
  CloseAllDocuments(FALSE);
  */
  if (strlen(lpszFileName))
    return CWinApp::OpenDocumentFile(lpszFileName);
  else
    CWinApp::OnFileNew();
  return NULL;
}

void CWinHTTrackApp::NewTabs() {
  DeleteTabs();
  m_tab0 = new CFirstInfo();
  m_tab1 = new CNewProj();
  m_tab2 = new Wid1();
  m_tab3 = new Ctrans();
  m_tabprogress = new Cinprogress();
  m_tabend = new Cinfoend();
}

void CWinHTTrackApp::DeleteTabs() {
  if (m_tab0)
  if (m_tab0->GetSafeHwnd())       /* a déja été détruit par CWinApp */
    delete m_tab0;
  if (m_tab1)
  if (m_tab1->GetSafeHwnd())
    delete m_tab1;
  if (m_tab2)
  if (m_tab2->GetSafeHwnd())
    delete m_tab2;
  if (m_tab3)
  if (m_tab3->GetSafeHwnd())
    delete m_tab3;
  if (m_tabprogress)
  if (m_tabprogress->GetSafeHwnd())
    delete m_tabprogress;
  if (m_tabend)
  if (m_tabend->GetSafeHwnd())
    delete m_tabend;

  m_tab0=NULL;
  m_tab1=NULL;
  m_tab2=NULL;
  m_tab3=NULL;
  m_tabprogress=NULL;
  m_tabend=NULL;
}

// MFC's box for a thrown exception names neither the call nor the argument; a trace does.
LRESULT CWinHTTrackApp::ProcessWndProcException(CException* e, const MSG* pMsg) {
  TCHAR reason[512];
  CString what;

  if (e == NULL || !e->GetErrorMessage(reason, _countof(reason))) {
    _tcscpy_s(reason, _countof(reason), _T("(no description)"));
  }
  what.Format("%s [window message 0x%04x]", reason,
              pMsg != NULL ? (unsigned) pMsg->message : 0u);
  CrashReportLogException((LPCTSTR) what);

  return CWinApp::ProcessWndProcException(e, pMsg);
}

int CWinHTTrackApp::ExitInstance() 
{
  /* A browser profile holds a signed-in session, so it goes with the program. A folder
     the browser still holds is left to the startup sweep. */
  browserLoginForgetAtExit(browserLoginProfileDir(browserLoginUserDir(),
                                                  GetCurrentProcessId()));
  LANG_DELETE();

  /* Uninitialize */
  htsthread_wait();
  hts_uninit();

  return CWinApp::ExitInstance();
}
