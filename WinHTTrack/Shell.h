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
// Shell.h : main header file for the SHELL application
//

#if !defined(AFX_SHELL_H__ED81E637_E017_11D1_A97E_006097BC6150__INCLUDED_)
#define AFX_SHELL_H__ED81E637_E017_11D1_A97E_006097BC6150__INCLUDED_
#if _MSC_VER >= 1000
#pragma once
#endif // _MSC_VER >= 1000
#ifndef __AFXWIN_H__
	#error include 'stdafx.h' before including this file for PCH
#endif

#include <atlsimpcoll.h>   /* CSimpleArray, the argv array lance() builds */

/* basic HTTrack defs */
#include "htsnet.h"
#include "htsopt.h"
#include "htsdefines.h"

//
// connecté via HTTrack? (défini dans projet)
#define USE_RAS 1
//

// sleep (taux de refresh) en ms
#define HTS_SLEEP_WIN 100

#include "resource.h"       // main symbols
#include "cpp_lang.h"
#include "accept-rows.h"   /* the rows of the Accept headers box */
#include "typecheck-rows.h"
#include "relogin.h"
// Ras
#if USE_RAS
#include "RasLoad.h"
#endif
#include "MainTab.h"

// helper launcher
#include "LaunchHelp.h"

// lang.h
#include "newlang.h"

// message requests
#define wm_ViewRestart (WM_USER + 100)
// test 
#define wm_WizRequest2 (WM_USER + 102)
#define wm_WizRequest3 (WM_USER + 103)
/* The challenge hook asks the progress window for a re-login. */
#define wm_Relogin (WM_USER + 104)

// Wizard question/answer: the question can be a whole URL, which the engine bounds at HTS_URLMAXSIZE*2.
#define WIZ_QUESTION_SIZE (HTS_URLMAXSIZE * 2)
extern char WIZ_question[WIZ_QUESTION_SIZE];
extern char WIZ_reponse[WIZ_QUESTION_SIZE];

// char[] dynamiques
#define dynstrcpy(dest,src) { \
  if (dest) free(dest);\
  dest=(char*) malloc(strlen(src)+1);\
  if (dest)\
    strcpy(dest,src);\
  }
#define dynclear(dest) { if (dest) { free(dest); dest=NULL; }}

typedef struct t_StatsBuffer {
  /* Holds url_adr + '/' + url_fil, so it has to be able to take both whole. */
  char nom[HTS_URLMAXSIZE*4];
  char fichier[HTS_URLMAXSIZE];
  char etat[256];
  char url_sav[HTS_URLMAXSIZE*2];    // pour cancel
  char url_adr[HTS_URLMAXSIZE*2];
  char url_fil[HTS_URLMAXSIZE*2];
  LLint size;
  LLint sizetot;
  int offset;
  // what Skip passes to hts_cancel_transfer(); id 0 on an idle row
  int slot;
  unsigned int id;
  //
  int actived;    // pour disabled
  // Transfers dialog (CInfoUrl) detail snapshot, filled under WHTT_LOCK on T2
  int status;        // hts_transfer_state
  LLint r_size;
  LLint r_totalsize;
  int statuscode;
  int http11;
  int is_chunk;      // htsblk r.is_chunk
  int lien_chunk;    // lien_back.is_chunk (drives CurrentChunkSize)
  LLint chunk_size;
  int testmode;
  int head_request;
  int notmodified;
  int is_write;
  int is_file;
  char contenttype[HTS_MIMETYPE_SIZE];
  char msg[80];
  char location[HTS_URLMAXSIZE * 2];
} t_StatsBuffer;

typedef struct InpInfo {
  int ask_refresh;
  int refresh;
  LLint stat_bytes;
  int stat_time;
  int lien_n;
  int lien_tot;
  int stat_nsocket;
  int rate;
  int irate;
  int ft;
  LLint stat_written;
  int stat_updated;
  int stat_errors;
  int stat_warnings;
  int stat_infos;
  TStamp stat_timestart;
  int stat_back;
} InpInfo;


/* WinHTTrack mutex */
extern HANDLE WhttMutex;
#define WHTT_LOCK() WaitForSingleObject(WhttMutex,INFINITE)
#define WHTT_UNLOCK() ReleaseMutex(WhttMutex)

/* Location */
extern const char* WhttLocation;
#define WHTT_LOCATION(a) WhttLocation=(a)

// Duplicate an MBCS (ANSI codepage) string as UTF-8, what the engine reads char* as on Windows.
// Caller frees with freet(); returns the bytes unchanged if conversion fails, never NULL.
char *strdupt_utf8(const char *const s);

// The reverse: copy a UTF-8 string into dest as the ANSI codepage, always
// NUL-terminated. For the ANSI-only APIs left in this MBCS build, such as
// TTN_NEEDTEXTA tooltip text. Falls back to the raw bytes if conversion fails.
void CopyTextUTF8ToCP(LPSTR dest, int destSize, LPCSTR lpString);

// The ANSI-codepage form of a wide string, always NUL-terminated, with best-fit substitutes
// blocked as the engine's converter blocks them. --selftest needs its own oracle for that.
// FALSE: the codepage substituted; dest is empty instead if it could not convert at all.
BOOL CopyTextWideToCPExact(LPSTR dest, int destSize, LPCWSTR wide);

// Drop a trailing '/' or '\\', reporting whether there was one. Empty-string safe.
inline bool StripTrailingSlash(char* s) {
  const size_t len = (s != NULL) ? strlen(s) : 0;
  if (len > 0 && (s[len-1] == '/' || s[len-1] == '\\')) {
    s[len-1] = '\0';
    return true;
  }
  return false;
}

// Open a document, folder or URL through the shell, true on success.
// ShellExecute() reports success as a pseudo-HINSTANCE > 32, so a bare !ShellExecute() never fires.
bool ShellOpen(LPCSTR file, int nShowCmd);

#ifndef HTS_DEF_FWSTRUCT_lien_back
#define HTS_DEF_FWSTRUCT_lien_back
typedef struct lien_back lien_back;
#endif

// fonctions moteur
int   __cdecl httrackengine_check(t_hts_callbackarg *carg, httrackp *opt, const char* adr,const char* fil,int status);
int   __cdecl httrackengine_check_mime(t_hts_callbackarg *carg, httrackp *opt, const char* adr,const char* fil,const char* mime,int status);
void  __cdecl httrackengine_init();
void  __cdecl httrackengine_uninit();
int   __cdecl httrackengine_start(httrackp *opt);
int   __cdecl httrackengine_end(httrackp *opt);
int   __cdecl httrackengine_htmlpreprocess(t_hts_callbackarg *carg, httrackp *opt, char** html,int* len,const char* url_address,const char* url_file);
int   __cdecl httrackengine_htmlpostprocess(t_hts_callbackarg *carg, httrackp *opt, char** html,int* len,const char* url_address,const char* url_file);
int   __cdecl httrackengine_htmlcheck(t_hts_callbackarg *carg, httrackp *opt, char* html,int len,const char* url_address,const char* url_file);
int   __cdecl httrackengine_chopt(t_hts_callbackarg *carg, httrackp *opt);
int   __cdecl httrackengine_loop(t_hts_callbackarg *carg, httrackp *opt, lien_back* back,int back_max,int back_index,int lien_n,int lien_tot,int stat_time,hts_stat_struct* stats);
const char* __cdecl httrackengine_query2(t_hts_callbackarg *carg, httrackp *opt, const char* question);
const char* __cdecl httrackengine_query3(t_hts_callbackarg *carg, httrackp *opt, const char* question);
void  __cdecl httrackengine_pause(t_hts_callbackarg *carg, httrackp *opt, const char* lockfile);
void  __cdecl httrackengine_filesave(t_hts_callbackarg *carg, httrackp *opt, const char* file);
void  __cdecl httrackengine_filesave2(t_hts_callbackarg *carg, httrackp *opt, const char* adr, const char* fil, const char* save, int is_new, int is_modified, int not_updated);

extern httrackp *global_opt;

/* What may a window do with global_opt? The engine thread frees and recreates it
   once per mirror. */
typedef enum {
  WHTT_OPT_NONE = 0,  /* no option set, so neither a call nor a read is possible */
  WHTT_OPT_IDLE,      /* no mirror is running it, so its state is readable but not writable */
  WHTT_OPT_LIVE       /* the engine is running it, so a live call may proceed */
} WhttOptState;

/* A pointer the engine thread already cleared is never live, whatever the flag says. */
WhttOptState WhttOptStateOf(const httrackp *opt, BOOL engineRunning);

/* Pins global_opt for one engine call, so the engine thread cannot free it underneath.
   Take WhttMutex first where both are needed, never the other way round. Nothing may
   block, sleep, wait, or run a window call, SendMessage or modal box while this is held,
   and the pointer it hands back must not outlive it. */
class WhttOptGuard {
public:
  WhttOptGuard();
  ~WhttOptGuard();
  WhttOptGuard(const WhttOptGuard &) = delete;
  WhttOptGuard &operator=(const WhttOptGuard &) = delete;
  /* The option set the engine is running, NULL when no mirror is running one. */
  httrackp *live() const;
  /* The option set if one exists, running or not, which is how a finished mirror's
     verdict is read. */
  httrackp *optIfAny() const;
private:
  WhttOptState m_state;
  httrackp *m_opt;
};

/* Open the engine's claim, from its init callback. */
void WhttOptSetEngineRunning(BOOL running);

/* Close the claim, from mirror GEN's uninit callback. A no-op unless GEN holds it. */
void WhttOptEngineEnded(LONG gen);

/* HTTRACK_result when no engine thread started, and when its result never came. */
#define HTTRACK_NO_THREAD (-101)
#define HTTRACK_NO_RESULT (-102)

/* Begin a mirror: clear its end flags, set its result to HTTRACK_NO_RESULT, and return its generation. */
LONG WhttMirrorBegin();

/* Is GEN the newest mirror WhttMirrorBegin() started? */
BOOL WhttMirrorIsCurrent(LONG gen);

/* How many uninit callbacks ran their end-of-mirror actions. Exposed for --selftest. */
LONG WhttMirrorFinishCount();

/* Publish mirror GEN's result and end. Returns FALSE, changing nothing, once a later
   mirror has begun. Exposed for --selftest. */
BOOL WhttMirrorEnd(LONG gen, int result);

/* How long a free waits for the mirror on global_opt to stop. Past it the option set is
   leaked rather than freed under an engine thread. */
#define WHTT_OPT_STOP_WAIT_MS 30000

/* Mark global_opt as handed to hts_main2(), so a free waits for that mirror to stop. */
void WhttOptSetMainStarted();

/* OPT's mirror crashed, so drop its claim, and the next free leaks it at once. A no-op
   once OPT is no longer global_opt. */
void WhttOptAbandon(const httrackp *opt);

/* Free global_opt, create its replacement for mirror GEN and drop the engine's claim.
   Returns FALSE when the old mirror did not stop within WAITMS, so its option set was
   leaked. */
BOOL WhttOptRecreate(int waitMs = WHTT_OPT_STOP_WAIT_MS, LONG gen = 0);

/* Free global_opt for the last time, when the application goes away. Returns as
   WhttOptRecreate() does. */
BOOL WhttOptDestroy(int waitMs = WHTT_OPT_STOP_WAIT_MS);

/* How many option sets the two calls above have freed. Exposed for --selftest. */
LONG WhttOptFreeCount();

/* Hook every engine callback the GUI uses on OPT, for the mirror WhttMirrorBegin() gave GEN.
   Exposed for --selftest. */
void WhttChainCallbacks(httrackp *opt, LONG gen);

/* The engine's linkfailed hook: it records one link whose transfer failed. */
void __cdecl httrackengine_linkfailed(t_hts_callbackarg *carg, httrackp *opt,
                                      const char *adr, const char *fil,
                                      int statuscode, const char *msg);

/* Forget the failed links, before a mirror starts. */
void linkFailedReset();

/* Append the failed links to MSG, whose capacity is SIZE, or nothing when none failed
   or the list does not fit. Exposed for --selftest. */
void linkFailedAppend(char *msg, size_t size);

/* Initialize the guard's lock, before any window exists. */
void WhttOptInit();

/* What a stop request did, or found already done. */
typedef enum {
  WHTT_STOP_NO_MIRROR = 0,  /* nothing is running */
  WHTT_STOP_ENDED,          /* the mirror already finished */
  WHTT_STOP_PENDING,        /* an earlier ask is still outstanding */
  WHTT_STOP_ASKED,          /* the engine was asked to stop */
  WHTT_STOP_ABORTED,        /* a second ask escalated to the abrupt abort */
  WHTT_STOP_NOT_ENDING      /* the session end was cancelled: nothing was asked */
} WhttMirrorStop;

/* Ask a running mirror to stop, the way the Cancel button does once confirmed.
   @return WHTT_STOP_NO_MIRROR when no mirror is running, WHTT_STOP_ASKED, or
   WHTT_STOP_ABORTED when this ask escalated. */
WhttMirrorStop RequestMirrorStop();

/* Sets the user's own Pause and applies it, keeping any re-login hold. UI thread. */
void WhttSetUserPause(BOOL on);

/* Is the user's own Pause on? */
BOOL WhttUserPause();

/* Resumes the mirror so an added URL can run, unless a re-login holds the pause. */
void WhttResumeForAdd();

/* Pauses the running mirror when the user or a re-login holds it, and resumes it
   otherwise. */
void WhttApplyPause();

/* Says which window the challenge hook posts wm_Relogin to, or NULL for none. */
void WhttReloginSetWindow(HWND w);

/* Takes the oldest re-login the challenge hook asked for. UI thread. */
BOOL WhttReloginTake(ReloginPrompt *out);

/* Gives up the re-login of BUNDLE: the crawl never asks for it again, and resumes. */
void WhttReloginGiveUp(const char *bundle);

/* Ends the re-login of BUNDLE, and keeps the crawl paused until WhttReloginReloaded(). */
void WhttReloginReloading(const char *bundle);

/* The engine applied the reload, or the wait for it gave up. Applies the pause. */
void WhttReloginReloaded();

/* The decision both session-end handlers share: ask at most once per mirror, and never
   wait. bEnding is our answer at WM_QUERYENDSESSION, then WM_ENDSESSION's flag: a
   cancellation reaching us first asks nothing, one arriving after leaves the mirror stopping.
   @return what the mirror was doing, and whether this call asked it to stop. */
WhttMirrorStop SessionEndStop(BOOL bEnding);

// profile
int Save_current_profile(int ask);
//
/* A run is portable when WinHTTrack.ini sits next to the exe: settings go to that file
   instead of HKCU, and nothing is registered machine-side. Decided before the first read. */
BOOL WhttPortable();

/* The full path of that file, empty when this run is not portable. */
CString WhttPortableIni();

/* TRUE when the settings file cannot be written, so nothing the user changes will
   survive the run. Only meaningful in portable mode. */
BOOL WhttPortableIniReadOnly();

/* Returns the New Project folder used when no BasePath is saved. It is the translated
   "My Web Sites" in the user profile, because OneDrive may sync Documents. An existing
   translated "C:\My Web Sites" wins. A portable run uses "Websites" beside the exe. */
CString WhttDefaultBasePath();

/* Is PATH an existing directory? */
bool WhttIsDirectory(const char *path);

/* OFN_DONTADDTORECENT in portable mode. Without it a file dialog leaves a shortcut in
   %AppData%\Microsoft\Windows\Recent. */
DWORD WhttOfnFlags();

int MyGetProfileInt(CString path,CString dummy,CString name,int value);
int MyGetProfileIntFile(FILE* fp,CString dummy,CString name,int value);
int MyWriteProfileString(CString path,CString dummy,CString name,CString value);
int MyWriteProfileStringFile(FILE* fp,CString dummy,CString name,CString value);
/* A file declaring Charset=UTF-8 holds UTF-8 values, which this reads into the ANSI
   codepage. Without the key, or with any other value, the file is in that codepage already. */
CString MyGetProfileStringFile(FILE* fp,CString dummy,CString name,CString value);
/* Is CHARSET, a Charset= value, the UTF-8 declaration? Case-blind, and "utf8" counts. */
BOOL profileCharsetIsUtf8(const char* charset);
CString MyGetProfileString(CString path,CString dummy,CString name,CString value="");
void Write_profile(CString path,int load_path);
void Read_profile(CString path,int load_path);
int MyWriteProfileInt(CString path,CString dummy,CString name,int value);
int MyWriteProfileIntFile(FILE* fp,CString dummy,CString name,int value);

/* VALUE when the engine's shared key table offers KEY that entry, DFLT otherwise. KEY must
   be one the table types as a list, or VALUE comes back unchanged. Exposed for --selftest. */
int winprofileListValue(const char *key, int value, int dflt);

/* Holds WINPROFILE_BINDINGS against the engine's generated table, both ways, and fills in
   *NSKIPPED with the table rows it passed over. Returns the number of checks, or 0 with
   *ERR naming the disagreement. tools/winprofile-bind-test.cpp runs it off Windows too. */
int winprofileCheckBindings(CString *err, int *nskipped);

/* winprofile.ini value escaping: '%', '=', TAB, CR and LF only, everything else
   unchanged. Decoding is lossy, so the pair is not a bijection. For --selftest. */
CString profile_code(const char* from);
CString profile_decode(const char* from);

/* Split a rule field into the rules a repeatable option carries, one per flag.
   Exposed for --selftest; see the definition for the separator rule. */
void splitRulesInArray(CStringArray &rules, const CString &str);

/* Split STR into whitespace-separated tokens, dropping the empty ones. */
void splitTokensInArray(CSimpleArray<CString> &args, const CString &str);

/* Would the engine's command line refuse a word of FIELD, split as lance() splits the URL
   and scan-rule boxes? Sets *TOKEN to the first such word and returns TRUE. Asks
   hts_check_option() about each word on its own and opens no file, so the word after
   -O, -F or -N is checked as a word of its own, and a quoted one is refused. */
BOOL launchTokenRefused(const CString &field, CString *token);

/* Does hts_words_dangerous() mark a word of URLS and RULES, split as lance() splits the two
   boxes and judged together? It adds each marked word, and an option's value, to *MARKED. A
   launch with a marked word is refused. */
BOOL launchWordsDangerous(const CString &urls, const CString &rules,
                          CSimpleArray<CString> *marked);

/* Joins WORDS with a blank line between them, each as launchWordShown() shows it. It shows
   at most 6 and counts the rest, so the OK button stays on screen. */
CString launchWordListShown(const CSimpleArray<CString> &words);

/* Returns WORD as a message box may show it. Printable ASCII, letters and digits stay, any
   other character becomes <U+XXXX>, and characters past 1000 are counted, not shown. A word
   the code page cannot decode is shown byte by byte. */
CString launchWordShown(const CString &word);

/* Runs the launch-check cases against the engine, returning the number of checks, or 0 with
   *ERR naming the disagreement. For --selftest. */
int launchCheckCases(CString *err);

/* Split STR on its line breaks, trimming each line and dropping the empty ones.
   SEPARATOR, when given, is added before every line, for the options carrying one flag
   per value. */
void splitLinesInArray(CSimpleArray<CString> &args, const CString &str,
                       const CString &separator=CString());

/* The room the Add Filter dialog gets for the rules of one field. The refusal and the
   build must give filterRulesForField() the same room, or the dialog would accept a
   field whose last rules the box never gets. */
#define FILTER_RULES_MAXSIZE 1024

/* Builds into OUT the CRLF-separated rules the Add Filter dialog adds to the Scan Rules
   box, one per keyword of FIELD, each signed '+' when ACCEPT and '-' otherwise. TYPE is
   the rule the user picked in the dialog's combo box, counted in the order the controls
   sit in the .rc, so 9 is the exact link and 10 is every link. Returns FALSE when a
   keyword has no usable rule, which is what the dialog refuses on. Running out of room
   in OUT stops it early and still returns TRUE. Exposed for --selftest. */
BOOL filterRulesForField(int type, BOOL accept, const char *field,
                         char *out, size_t outsize);

/* Runs the rule-splitting and preset cases, returning the number of checks or 0 with *ERR
   naming the disagreement. tools/rules-split-test.cpp runs it off Windows too. */
int rulesSplitCheckCases(CString *err);

/* Returns BOX with PRESET's rules taken out, plus PRESET on its own line when CHECKED.
   A preset rule goes only when it stands as a whole rule in BOX, never when it sits
   inside one. The returned lines are CRLF-separated, and a line holding no rule goes.
   Exposed for --selftest. */
CString applyRulePreset(const CString &box, const CString &preset, BOOL checked);

/* The rules each preset checkbox of the Experts page inserts. No rule may appear in two
   of them, or one box would take out rules another box is showing. Exposed for --selftest. */
extern const char rulePresetImages[];
extern const char rulePresetArchives[];
extern const char rulePresetMovies[];

/* TRUE if LIST carries RULE as a whole rule of its own, never inside a longer one.
   Exposed for --selftest. */
BOOL ruleListHoldsRule(const CString &list, const CString &rule);

/* TRUE if BOX holds every rule of PRESET, which is when its checkbox shows checked. One
   rule of PRESET is not enough, because the click that unchecks the box takes out all of
   them. An empty PRESET is held by nothing. Exposed for --selftest. */
BOOL ruleListHoldsPreset(const CString &box, const CString &preset);

/* What to tell the user about EDITED before the options page closes, or an empty string
   when the page may close. OPENED is the box as the panel opened, and an unchanged box
   is never judged. LIVEEDIT is FALSE before a mirror starts, where the engine never
   sees these rules directly. Exposed for --selftest. */
CString liveScanRuleRefusal(const CString &opened, const CString &edited, BOOL liveEdit);

/* Give OPT's running mirror the whole rules box, which replaces the rules it had.
   FALSE if the engine refused the list, which it does over any one bad rule. */
BOOL setLiveScanRules(httrackp *opt, const CString &edited);

/* TRUE if RULE may be handed to --host-alias: well-formed per the engine's
   hts_host_alias_rule_ok(), and short enough for argv. A rule it refuses aborts the mirror. */
BOOL isHostAliasArgument(const CString &rule);

/* Returns the HostAlias rules the launch does not send, one per line, or "" if none. */
CString refusedHostAliasRules(const CString &field);

/* TRUE if VALUE may be handed to --single-file-max-size: positive, in range, and short
   enough for argv. A cap the engine refuses aborts the mirror. Exposed for --selftest. */
BOOL isSingleFileMaxArgument(const CString &value);

/* TRUE if VALUE may be handed to --warc-max-size: a positive byte count short enough for
   argv. Zero, which means one file, sends nothing. Exposed for --selftest. */
BOOL isWarcMaxSizeArgument(const CString &value);

/* TRUE when the engine would refuse --clean-urls next to these settings, so the box is
   greyed and the flag is held back. STRUCTUREFLAG is the -N fragment the engine gets,
   MAILARCHIVE the mail archive box (-%M), TYPECHECKOFF the type check set to No. */
BOOL isCleanUrlsBlocked(const CString &structureFlag, BOOL shortNames, BOOL singleFile,
                        BOOL mailArchive, BOOL typeCheckOff);

/* The -N fragment the engine ends up with: get-files mode ("g") forces -N1003. */
CString cleanUrlsStructureFlag(const char *choixdeb, const CString &build);

/* The engine flag for a TypeCheck row, or "" for the engine's default. */
const char *typeCheckFlag(int typeCheck);

/* The engine glues this value onto the short form of --max-retry-after ("-%J", 3 bytes)
   in one HTS_CDLMAXSIZE buffer and refuses rather than clipping. */
#define HTS_MAXRETRYAFTER_MAXBYTES (HTS_CDLMAXSIZE - 3)

/* TRUE if VALUE may be handed to --max-retry-after: digits only, 0 to
   HTS_MAX_RETRY_AFTER_LIMIT, and short enough for argv. A delay the engine refuses
   aborts the mirror. Zero is accepted and means retry with no wait.
   Exposed for --selftest. */
BOOL isMaxRetryAfterArgument(const CString &value);

/* TRUE if the engine's verdict says the mirror was cut short. Valid only once the
   mirror has ended, because HTS_FALSE also means still running. HTS_DEFAULT means
   no mirror ran, so it is not a stop. Exposed for --selftest. */
BOOL isMirrorCutShort(hts_tristate completed);

/* The end panels a mirror can show. */
enum WhttEndPanel { WHTT_END_ERROR, WHTT_END_NO_RESULT, WHTT_END_STOPPED, WHTT_END_FINISHED };

/* Picks the end panel for RESULT and the engine's verdict COMPLETED (HTS_DEFAULT without an option set). Exposed for --selftest. */
WhttEndPanel WhttEndPanelFor(int result, hts_tristate completed);

/* DEST takes MSG up to its first line break, NUL-terminated and truncated to SIZE.
   Exposed for --selftest. */
void firstLineOf(const char *msg, char *dest, size_t size);

/* DEST takes the window title for PANEL's end message BODY: its first line, or empty for a
   finished mirror, which the caller titles with LANG_F18b. Exposed for --selftest. */
void WhttEndTitleFor(WhttEndPanel panel, const char *body, char *dest, size_t size);

/* Does PATH exist and hold at least one byte? */
BOOL WhttFileHasData(const char *path);

/* The engine's defaults, for telling the user what a field left empty will do. Never
   freed, because hts_free_opt() stops every running FTP worker. */
const httrackp* WhttEngineDefaults();

/* Writes VALUE the way a field cue shows it: "5", never "5.000000" or "1e+06".
   Exposed for --selftest. */
CStringW WhttFormatDefaultCue(double value);

/* Draws VALUE greyed inside the field while it is empty, the Windows cue banner. It is
   not the field's text, so nothing reaches the engine or the profile. Returns FALSE
   where the page carries no such control. */
BOOL SetDlgItemDefaultCue(CWnd *wnd, int nIDDlgItem, double value);

/* How long the engine may spend closing the cache and renaming files after its
   end-of-mirror callback. Past it the GUI gives up waiting rather than wedging. */
#define ENGINE_RESULTS_TIMEOUT_MS 60000

/* TRUE once READY says the mirror's results are written. The wait has no bound while
   *ENDCALLED reads zero, then TIMEOUTMS at most. A NULL READY waits on *ENDCALLED alone and
   returns FALSE. Exposed for --selftest. */
BOOL waitForEngineResults(HANDLE ready, const volatile int *endCalled, DWORD timeoutMs);

/* The end-of-mirror panel wears this title, or LANG_F18b when it is empty. lance() picks it
   as the mirror ends, because the verdict is gone by then. */
extern char end_mirror_title[256];

/* -N's format cap in the engine, exclusive. */
#define BUILDSTRING_MAXSIZE HTS_USERDEF_MAXSIZE

/* TRUE if VALUE may be handed to the option each one names: see isOptionValue().
   Exposed for --selftest. */
BOOL isUserAgentArgument(const CString &value);
BOOL isFooterArgument(const CString &value);
BOOL isLangIsoArgument(const CString &value);
BOOL isRefererArgument(const CString &value);
/* TRUE if VALUE is only digits, as a number glued into the option cluster must be: any
   other byte would be read as a further option. */
BOOL isGluedNumber(const CString &value);
/* Same, where a decimal part may follow a dot, as for the connections per second. */
BOOL isGluedRate(const CString &value);
/* Same for one Accept value, which no control character may enter: the engine replaces
   CR, LF and TAB with spaces, so it would send such a value mangled. */
BOOL isAcceptArgument(const CString &value);
/* Same for the default row, which sends its value with no kind word in front. A value
   opening with "kind=" would reach the engine as that kind's own entry instead. */
BOOL isAcceptDefaultArgument(const CString &value);
/* The Accept box shows an empty value as AUTOMATIC, the word LANG_ACCEPTAUTO carries, and
   stores that word back as an empty value. Going through here in both directions is what
   keeps a translated word out of winprofile.ini. Exposed for --selftest. */
CString acceptBoxText(const CString &value, const CString &automatic);
CString acceptBoxValue(const CString &text, const CString &automatic);
/* Same for -N's format; one the engine refuses aborts the mirror. */
BOOL isBuildStringArgument(const CString &value);
/* Return TEXT as typed when FITS accepts it, else empty so the option is left out.
   Nothing here may wrap TEXT in quotes of its own. Exposed for --selftest. */
CString optionValue(const CString &text, BOOL (*fits)(const CString &));

/* TRUE if VALUE is not empty and stays under MAXBYTES once converted to the UTF-8 bytes
   argv will carry. A value restored from a profile never met the dialog, so it is checked
   here instead, against the cap of the option carrying it. */
BOOL fitsEngineArgument(const CString &value, size_t maxBytes);
/* Same, except a leading dash reads as the argument being missing, which aborts the mirror,
   and a value starting with -- or -# past its blanks is refused as isOptionValue() does. */
BOOL isEngineArgument(const CString &value, size_t maxBytes);
/* May VALUE follow OPTION on the command line? It must fit MAXBYTES, must not start with
   -- or -#, and a value starting with '-' must be one engineTakesValue() accepts. */
BOOL isOptionValue(const char *option, const CString &value, size_t maxBytes);
/* The --assume value for one MIMEDefs pair, each half trimmed, or empty to send none. */
CString mimePairArgument(CString ext, CString mime);
/* Does the engine's command line take OPTION followed by VALUE? Asks hts_check_argv(), so
   a '-' value passes unless the engine reads it as an option of its own. */
BOOL engineTakesValue(const char *option, const CString &value);

/* Runs the option-value cap cases, returning the number of checks or 0 with *ERR naming
   the disagreement. *NSKIPPED counts the accented case, which needs a legacy ANSI
   codepage. tools/argv-caps-test.cpp runs it off Windows too. */
int argvCapsCheckCases(CString *err, int *nskipped);

void Build_TopIndex(BOOL check_empty=TRUE);

void InitRAS();

// Gestion répertoires
int CheckDirInfo(CString path);
BOOL RemoveEmptyDir(CString path);


// RAS //
/*
#include "Ras.h"
typedef unsigned long (* t_RasHangUp)(HRASCONN);
*/
// RAS END //

/* lang extensions */
void SetCombo(CWnd* _this,int id,const char* lang_string);


// HTTrack params - pour le multithread interface/robot
class HTTrack_Params {
public:
  int argc;
  char** argv;
  //
  int* result;
};
typedef struct Robot_params {
  int argc;
  char** argv;
  /* The engine thread raises this once hts_main2() has returned, and never closes it.
     lance() creates it, and closes it only once the wait has seen it. */
  HANDLE resultsReady;
  /* From WhttMirrorBegin(), so a thread lance() gave up on cannot end a later mirror. */
  LONG generation;
} Robot_params;

// Lancement du miroir
BOOL LaunchMirror();


#define NStatsBuffer                    14

// Defined in Shell.cpp; the Transfers dialog snapshots it under WHTT_LOCK.
extern t_StatsBuffer StatsBuffer[NStatsBuffer];

struct hts_transfer;

/* Fill the progress list from hts_get_transfers() rows, the slot the engine waits on first.
   Clears the rows it does not fill and returns how many it filled. */
int StatsBufferFill(t_StatsBuffer *out, int nout, const struct hts_transfer *rows, int nrows);

/* What a list row showed when it was painted, which is what its Skip cancels.
   id 0 for an idle row or the scan row. */
typedef struct t_DrawnTransfer {
  int slot;
  unsigned int id;
  bool scan;      // the row showed the HTML scan, not a transfer
} t_DrawnTransfer;

/* Record what the n painted rows of list show. While scanning, row 0 shows the scan. */
void PaintDrawnRows(t_DrawnTransfer *drawn, const t_StatsBuffer *list, int n, bool scanning);

typedef hts_boolean (*WhttCancelTransferFn)(httrackp *opt, int slot, unsigned int id);

typedef enum {
  WHTT_SKIP_NONE = 0,  /* an idle row, or no mirror */
  WHTT_SKIP_SCAN,      /* the row showed the scan, so the caller cancels that */
  WHTT_SKIP_QUEUED,    /* the engine queued the cancel */
  WHTT_SKIP_REFUSED    /* the engine refused it, because the transfer ended or the queue is full */
} WhttSkip;

/* Skip on painted row `row` of n: passes its transfer to cancel, which is
   hts_cancel_transfer() outside --selftest. */
WhttSkip SkipDrawnRow(httrackp *opt, const t_DrawnTransfer *drawn, int n, int row,
                      WhttCancelTransferFn cancel);

/* Class */
class CShellOptions {
public:
  CString url, filelist, proxy, proxyscheme, proxyftp, port, depth, 
    extdepth, get, where, meth, maxfile, max, frag, 
    conn, tog, cache, robots, choixdeb, build, filtre, htmlfirst, 
    index, index2, index_mail, dos, time, rate, hostquit, ka, 
    user, footer, log, testall, parseall, link, path, 
    retry, errpage, external, nopurge, warc, hidepwd, hidequery,
    cookies, checktype, parsejava, Cache2, logtype, norecatch, 
    toler, updhack, urlhack, http10, waittime, maxtime, maxrate, 
    maxconn, maxlinks, hh, mm, ss, buff_filtres, buff_MIME, 
    _RasString, accept_language, other_headers, default_referer,
    cookiesfile, pausefiles, maxretryafter, keepwww, keepslashes, keepqueryorder,
    stripquery, hostalias, sitemap, sitemapurl, singlefile, singlefilemax,
    changes, warccdx, wacz, buildstring, warcmaxsize, cleanurls, keepext, manifest,
    events, typecheck;
  /* The Accept headers box, one value per ACCEPT_ROWS row, empty where it is automatic. */
  CString accept[ACCEPT_ROW_COUNT];
  CString LINE_back;
  RASDIALPARAMS _dial;
};

/* Class options */
extern CShellOptions* ShellOptions;

/* Append the checkbox-gated options (the WARC group, sitemap, single-file) to args,
   and the mail archive unless single-file is on.
   A field left filled under a clear box must emit nothing, since a value option
   can enable its feature by itself. Shared with --selftest. */
void addGatedOptions(CSimpleArray<CString> &args, const CShellOptions &opt);

/* TRUE when the engine would refuse --clean-urls with STRUCTUREFLAG, SHORTNAMES and the
   Log and Experts pages' settings as their members hold them. */
BOOL WhttCleanUrlsBlocked(const CString &structureFlag, BOOL shortNames);

/* IDC_build's user-defined row, past the fixed structures, and the whole row count. That
   order lives in the .rc's DLGINIT and the catalog's LISTDEF_3, so only --selftest can check it. */
#define BUILD_STRUCTURE_USERDEF 14
#define BUILD_STRUCTURE_COUNT (BUILD_STRUCTURE_USERDEF + 1)

/* What buildOptionsForStructure() made of the combo's index. A short catalog leaves the combo
   missing rows, so NoSuchRow is routine; only BadTemplate is something the user typed. */
enum BuildStructure { BuildStructureFixed, BuildStructureUserDefined, BuildStructureNoSuchRow,
                      BuildStructureBadTemplate };

/* Split the Build tab's structure combo into its two argv-bound halves: FLAG the compacted
   -N fragment of a fixed structure, FORMAT the user-defined template. Returns which half it
   filled; the two other outcomes fill neither and leave the engine its default naming. */
enum BuildStructure buildOptionsForStructure(int structure, const CString &userdef,
                                             CString &flag, CString &format);

/* Emit whichever half buildOptionsForStructure() filled: the format as its own token after
   "-N", the compacted fragment appended to SINGLE. Shared with --selftest. */
void addBuildOption(CSimpleArray<CString> &args, CString &single, const CShellOptions &opt);


/////////////////////////////////////////////////////////////////////////////
// CShellApp:
// See Shell.cpp for the implementation of this class
//
//class CShellApp : public CWinApp
class CShellApp
{
public:
	CShellApp();
  void init_lance();
  CString end_path;
  CString end_path_complete;
  /*
  int suivant0(void);
  int suivant1(void);
  int suivant2(void);
  //int suivant3(void);
  int suivant4(void);
  */
  void OptPannel();

  //BOOL InitInstance();
  
  /*
// Overrides
	// ClassWizard generated virtual function overrides
	//{{AFX_VIRTUAL(CShellApp)
	public:
	virtual BOOL InitInstance();
	//}}AFX_VIRTUAL

// Implementation

	//{{AFX_MSG(CShellApp)
	afx_msg void OnAppAbout();
		// NOTE - the ClassWizard will add and remove member functions here.
		//    DO NOT EDIT what you see in these blocks of generated code !
	//}}AFX_MSG
	DECLARE_MESSAGE_MAP()
  */
};


/////////////////////////////////////////////////////////////////////////////

//{{AFX_INSERT_LOCATION}}
// Microsoft Developer Studio will insert additional declarations immediately before the previous line.

#endif // !defined(AFX_SHELL_H__ED81E637_E017_11D1_A97E_006097BC6150__INCLUDED_)
