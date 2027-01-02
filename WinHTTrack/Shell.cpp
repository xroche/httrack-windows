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
// Shell.cpp : Defines the class behaviors for the application.
//

// thread windows
#include <process.h>

#include "stdafx.h"
#include "Shell.h"
#include "NewProj.h"

#include <limits.h>   /* after the PCH, which is where the compiler starts reading */

#include <WS2tcpip.h>  // Note: weird C2894 error if not included here
extern "C" {
  #include "HTTrackInterface.h"
};
//#include "htsbase.h"

// Ras
#if USE_RAS 
#include "RasLoad.h"
#endif

#include <afxdisp.h>
#include "ras.h"
#include "mmsystem.h"

//#include "ShellDoc.h"
//#include "ShellView.h"

#ifdef _DEBUG
#define new DEBUG_NEW
#undef THIS_FILE
static char THIS_FILE[] = __FILE__;
#endif

// PATCH-->
// PATCH-->
#include "about.h"
#include "cookie-file.h"
#include "schedule-time.h"
#include "default-base-path.h"
#include <shlobj.h>
#include "relogin.h"
#include "infoend.h"

// flag de termination
int termine=0;
int termine_requested=0;
int shell_terminated=0;
int soft_term_requested=0;
FILE* fp_debug=NULL;

#include "stdafx.h"
#include "Shell.h"
#include "process.h"
//#include "ShellDoc.h"
//#include "ShellView.h"
//#include "essai.h"
//#include "get.h"
//#include "parameter.h"
extern "C" {
  #include "HTTrackInterface.h"
}
#include "Wid1.h"
#include "trans.h"
#include "InfoUrl.h"
//#include "option.h"
//#include "filter.h"
//
#include "maintab.h"
//
#include "winprofile-bind.h"
//
#include "MemRegister.h"

// LANG
#include "newlang.h"


// PATCH-->
//#include "wizard2.h"
//#include "WizLinks.h"

#include "inprogress.h"
#include "CrashReport.h"

#include "SYS\TIMEB.H"

// htswrap_add
extern "C" {
  #include "htswrap.h"
};

// --- --- --- --- Options --- --- --- ---

// lancement en multithread du shell ET de gethostbyname
#define SHELL_MULTITHREAD 1
//#define HTS_XGMETHOD 2    // 1: AfxBeginThread 2: _beginthread
// --- --- --- --- Options --- --- --- ---
//int INREDRAW_LOCKED=0;      // refresh graphique en cours
//int INFILLMEM_LOCKED=0;     // refresh mémoire en cours
int HTTRACK_result=0;
//
CInfoUrl* _Cinprogress_inst=NULL;

extern HICON httrack_icon;

/* Main splitter frame */
#include "DialogContainer.h"
#include "splitter.h"
extern CSplitterFrame* this_CSplitterFrame;

/* Main WizTab frame */
#include "WizTab.h"
extern CWizTab* this_CWizTab;
/* Argh - no DoModal() outside the main thread ?!?! */
char WIZ_question[WIZ_QUESTION_SIZE];
char WIZ_reponse[WIZ_QUESTION_SIZE];

httrackp *global_opt = NULL;

/* The re-login state. Taken after WHTT_LOCK and before WhttOptLock. */
static CRITICAL_SECTION WhttReloginLock;
static ReloginTracker WhttRelogin;
static HWND WhttReloginWindow = NULL;

/* The newest mirror WhttMirrorBegin() started. */
static volatile LONG WhttMirrorGen = 0;
static volatile LONG WhttMirrorFinishes = 0;

// see Shell.h
LONG WhttMirrorBegin() {
  LONG gen;

  WHTT_LOCK();
  gen = InterlockedIncrement(&WhttMirrorGen);
  termine=termine_requested=shell_terminated=soft_term_requested=0;
  EnterCriticalSection(&WhttReloginLock);
  WhttRelogin.Reset();
  LeaveCriticalSection(&WhttReloginLock);
  /* A mirror given up on never writes one, so the end panel must not show the last. */
  HTTRACK_result = HTTRACK_NO_RESULT;
  WHTT_UNLOCK();
  return gen;
}

// see Shell.h
BOOL WhttMirrorIsCurrent(LONG gen) {
  return gen == WhttMirrorGen;
}

// see Shell.h
LONG WhttMirrorFinishCount() {
  return WhttMirrorFinishes;
}

// see Shell.h
BOOL WhttMirrorEnd(LONG gen, int result) {
  BOOL current;

  WHTT_LOCK();
  current = gen == WhttMirrorGen;
  if (current) {
    HTTRACK_result = result;
    termine = 1;
  }
  WHTT_UNLOCK();
  return current;
}

/* global_opt's lifetime and the engine's claim on it. */
static CRITICAL_SECTION WhttOptLock;
static BOOL WhttOptEngineRunning = FALSE;
/* hts_wait_stopped() never returns TRUE for an option set no mirror ran on. */
static BOOL WhttOptMainStarted = FALSE;
/* Its mirror crashed or outlived the wait, so a free must not wait again. */
static BOOL WhttOptAbandoned = FALSE;
/* The mirror whose engine claims global_opt, 0 when no mirror claims it. */
static LONG WhttOptClaimGen = 0;
/* Serializes the frees, which wait outside WhttOptLock. */
static CRITICAL_SECTION WhttOptReleaseLock;
static LONG WhttOptFrees = 0;   /* under WhttOptLock */

// see Shell.h
void WhttOptInit() {
  InitializeCriticalSection(&WhttReloginLock);
  InitializeCriticalSection(&WhttOptLock);
  InitializeCriticalSection(&WhttOptReleaseLock);
}

// see Shell.h
WhttOptState WhttOptStateOf(const httrackp *opt, BOOL engineRunning) {
  if (opt == NULL)
    return WHTT_OPT_NONE;
  return engineRunning ? WHTT_OPT_LIVE : WHTT_OPT_IDLE;
}

WhttOptGuard::WhttOptGuard() {
  EnterCriticalSection(&WhttOptLock);
  m_opt = global_opt;
  m_state = WhttOptStateOf(m_opt, WhttOptEngineRunning);
}

WhttOptGuard::~WhttOptGuard() {
  LeaveCriticalSection(&WhttOptLock);
}

httrackp *WhttOptGuard::live() const {
  return (m_state == WHTT_OPT_LIVE) ? m_opt : NULL;
}

httrackp *WhttOptGuard::optIfAny() const {
  return (m_state != WHTT_OPT_NONE) ? m_opt : NULL;
}

// see Shell.h
void WhttOptSetEngineRunning(BOOL running) {
  EnterCriticalSection(&WhttOptLock);
  WhttOptEngineRunning = running;
  LeaveCriticalSection(&WhttOptLock);
}

// see Shell.h
void WhttOptEngineEnded(LONG gen) {
  EnterCriticalSection(&WhttOptLock);
  if (gen == WhttOptClaimGen)
    WhttOptEngineRunning = FALSE;
  LeaveCriticalSection(&WhttOptLock);
}

// see Shell.h
void WhttOptSetMainStarted() {
  EnterCriticalSection(&WhttOptLock);
  WhttOptMainStarted = TRUE;
  LeaveCriticalSection(&WhttOptLock);
}

// see Shell.h
void WhttOptAbandon(const httrackp *opt) {
  EnterCriticalSection(&WhttOptLock);
  if (opt == global_opt) {
    WhttOptAbandoned = TRUE;
    /* its uninit callback will never run */
    WhttOptEngineRunning = FALSE;
    WhttOptClaimGen = 0;
  }
  LeaveCriticalSection(&WhttOptLock);
}

/* Free global_opt once its mirror has stopped, then replace it when RECREATE is set. The
   wait runs outside WhttOptLock, because the engine's uninit callback takes it. */
static BOOL WhttOptRelease(BOOL recreate, int waitMs, LONG gen) {
  httrackp *opt;
  BOOL started, abandoned, stopped;

  EnterCriticalSection(&WhttOptReleaseLock);
  EnterCriticalSection(&WhttOptLock);
  opt = global_opt;
  started = WhttOptMainStarted;
  abandoned = WhttOptAbandoned;
  LeaveCriticalSection(&WhttOptLock);
  stopped = opt == NULL || !started || (!abandoned && hts_wait_stopped(opt, waitMs));
  EnterCriticalSection(&WhttOptLock);
  WhttOptEngineRunning = FALSE;
  WhttOptMainStarted = FALSE;
  WhttOptAbandoned = FALSE;
  if (opt != NULL && stopped) {
    hts_free_opt(opt);
    WhttOptFrees++;
  }
  global_opt = recreate ? hts_create_opt() : NULL;
  WhttOptClaimGen = recreate ? gen : 0;
  LeaveCriticalSection(&WhttOptLock);
  LeaveCriticalSection(&WhttOptReleaseLock);
  return stopped;
}

// see Shell.h
BOOL WhttOptRecreate(int waitMs, LONG gen) {
  return WhttOptRelease(TRUE, waitMs, gen);
}

// see Shell.h
BOOL WhttOptDestroy(int waitMs) {
  return WhttOptRelease(FALSE, waitMs, 0);
}

// see Shell.h
LONG WhttOptFreeCount() {
  LONG n;

  EnterCriticalSection(&WhttOptLock);
  n = WhttOptFrees;
  LeaveCriticalSection(&WhttOptLock);
  return n;
}

// Fonctionnement des THREADS:
//
// principal ---> robot & refresh data (thread 1)
//           ---> refresh graphique    (thread 2)
//           GO!> boucle gestion domodal() et boutons
// arrêt: principal demande l'arrêt (termine_requested)
//        thread1 active termine et que thread2 ait fini de refresher
//        thread2 se termine
//        thread1 retourne 0 à hts_loop
//        le robot termine
//        le thread1 active termine, termine le formulaire et se termine
//        principal ayant quitté le formulaire affiche le message de fin


// construction index général
// void Build_TopIndex();

void compute_options() ;
static void StripControls(char * chaine);
void lance(LONG gen);
int check_continue(char* pathlog);
int inprogress_refresh();
//int inprogress_refresh_scan();
void Write_profile(CString path,int load_path);
void Read_profile(CString path,int load_path);

extern "C" {
  #include "htscore.h"
}

CString _HTTRACK_VERSION = HTTRACK_VERSION;

CShellOptions* ShellOptions;


// Fichier tempo
FILE* tmpf=NULL;
MemRegister tmpm;

CNewProj* dialog0=NULL;
Wid1* dialog1=NULL;
Ctrans* dialog2=NULL;
//Coption dialog3;
//Cfilter diafiltre;
/*
wizard2 diawiz2;
WizLinks diawiz3;
*/
//
CMainTab* maintab=NULL;
CShellApp* CShellApp_app=NULL;

#include "infoend.h"
extern Cinfoend* this_Cinfoend;


// PATCH-->
Cinprogress* inprogress=NULL;

// nbre de slides
t_StatsBuffer StatsBuffer[NStatsBuffer];
InpInfo SInfo;

#if USE_RAS
// Chargement des librairies RAS
CDynamicRAS* LibRas=NULL;
int LibRasUse=0;
//
int connected=0;
int disconnect=0;
int shutdown_pc=0;
HRASCONN conn = NULL;
int has_started=0;
char connected_err[1000]="";
#endif

// pour message final
extern char end_mirror_msg[8192];
#include "winhttrack.h"
extern CWinHTTrackApp* this_app;

// PATCH-->
// PATCH-->
// FIN PATCH


/////////////////////////////////////////////////////////////////////////////
// CShellApp

/*
BEGIN_MESSAGE_MAP(CShellApp, CWinApp)
//{{AFX_MSG_MAP(CShellApp)
ON_COMMAND(ID_APP_ABOUT, OnAppAbout)
// NOTE - the ClassWizard will add and remove mapping macros here.
//    DO NOT EDIT what you see in these blocks of generated code!
//}}AFX_MSG_MAP
// Standard file based document commands
ON_COMMAND(ID_FILE_NEW, CWinApp::OnFileNew)
ON_COMMAND(ID_FILE_OPEN, CWinApp::OnFileOpen)
// Standard print setup command
ON_COMMAND(ID_FILE_PRINT_SETUP, CWinApp::OnFilePrintSetup)
ON_COMMAND(ID_HELP, CWinApp::OnHelp)
END_MESSAGE_MAP()
*/

/////////////////////////////////////////////////////////////////////////////
// CShellApp construction

CShellApp::CShellApp()
{
  // TODO: add construction code here,
  // Place all significant initialization in InitInstance
}

/////////////////////////////////////////////////////////////////////////////
// The one and only CShellApp object

//CShellApp theApp;

/////////////////////////////////////////////////////////////////////////////
// CShellApp initialization

static void __cdecl RunBackMirror( LPVOID pP ) {
  CShellApp_app->init_lance();
}

BOOL LaunchMirror() {
  WHTT_LOCK();
  //hts_resetvar();
  WHTT_UNLOCK();
  if (hts_newthread_checked(RunBackMirror, NULL) != 0) {
    AfxMessageBox("The engine thread could not be started.", MB_ICONSTOP);
    return FALSE;
  }
  return TRUE;
}

// see Shell.h
BOOL WhttUserPause() {
  BOOL on;

  EnterCriticalSection(&WhttReloginLock);
  on = WhttRelogin.UserPause();
  LeaveCriticalSection(&WhttReloginLock);
  return on;
}

// see Shell.h
void WhttResumeForAdd() {
  EnterCriticalSection(&WhttReloginLock);
  if (!WhttRelogin.ReloginHolds()) {
    WhttOptGuard guard;
    httrackp *const opt = guard.live();
    if (opt != NULL)
      hts_setpause(opt, 0);
  }
  LeaveCriticalSection(&WhttReloginLock);
}

// see Shell.h
void WhttApplyPause() {
  /* Written under the lock, so a challenge hook cannot pause between the read and it. */
  EnterCriticalSection(&WhttReloginLock);
  {
    WhttOptGuard guard;
    httrackp *const opt = guard.live();
    if (opt != NULL)
      hts_setpause(opt, WhttRelogin.ShouldPause() ? 1 : 0);
  }
  LeaveCriticalSection(&WhttReloginLock);
}

// see Shell.h
void WhttReloginSetWindow(HWND w) {
  EnterCriticalSection(&WhttReloginLock);
  WhttReloginWindow = w;
  LeaveCriticalSection(&WhttReloginLock);
}

// see Shell.h
BOOL WhttReloginTake(ReloginPrompt *out) {
  bool taken;

  EnterCriticalSection(&WhttReloginLock);
  taken = WhttRelogin.TakePrompt(out);
  LeaveCriticalSection(&WhttReloginLock);
  return taken ? TRUE : FALSE;
}

// see Shell.h
void WhttReloginGiveUp(const char *bundle) {
  EnterCriticalSection(&WhttReloginLock);
  WhttRelogin.Spend(bundle);
  LeaveCriticalSection(&WhttReloginLock);
  WhttApplyPause();
}

// see Shell.h
void WhttReloginReloading(const char *bundle) {
  EnterCriticalSection(&WhttReloginLock);
  WhttRelogin.Spend(bundle);
  WhttRelogin.SetReloadHold(true);
  LeaveCriticalSection(&WhttReloginLock);
}

// see Shell.h
void WhttReloginReloaded() {
  EnterCriticalSection(&WhttReloginLock);
  WhttRelogin.SetReloadHold(false);
  LeaveCriticalSection(&WhttReloginLock);
  WhttApplyPause();
}

// see Shell.h
void WhttSetUserPause(BOOL on) {
  EnterCriticalSection(&WhttReloginLock);
  WhttRelogin.SetUserPause(on != FALSE);
  LeaveCriticalSection(&WhttReloginLock);
  WhttApplyPause();
}

/* The Cancel button's stop, minus its confirmation. */
WhttMirrorStop RequestMirrorStop() {
  /* A stop never waits on a pause. */
  EnterCriticalSection(&WhttReloginLock);
  WhttRelogin.Stop();
  LeaveCriticalSection(&WhttReloginLock);
  WhttOptGuard guard;
  httrackp *const opt = guard.live();
  if (opt == NULL)
    return WHTT_STOP_NO_MIRROR;
  hts_setpause(opt, 0);
  if (soft_term_requested) {
    termine_requested=1;
    return WHTT_STOP_ABORTED;
  }
  soft_term_requested=1;
  /* keep_resume: a mirror the user stopped is meant to be continued, unlike one
     that ran out of links. */
  hts_request_stop(opt, 1);
  return WHTT_STOP_ASKED;
}

/* No wait: waiting means pumping, and the handlers a pump reaches open modal boxes.
   soft_term_requested guards the ask, and init_lance() clears it once per mirror. */
WhttMirrorStop SessionEndStop(BOOL bEnding) {
  if (!bEnding)
    return WHTT_STOP_NOT_ENDING;
  if (termine)
    return WHTT_STOP_ENDED;
  if (soft_term_requested)
    return WHTT_STOP_PENDING;
  return RequestMirrorStop();
}

// PATCH-->
// routines diverses

char* _SN(LLint n) {
  static char str[256];
  str[0]='\0';
  sprintf(str,LLintP,(LLint)n);        /* 64-bit */
  return str;
}

// t existe-t-il comme répertoire?
int dir_check(char* t) {
  int dir;
  FILE* fp=fopen(t,"rb");
  dir=(errno==13);  // is directory
  if (fp) fclose(fp);
  return dir;
}

void check_temp(char* t,char* s) {
  if (strlen(s)==0)
    if (dir_check(t))
      strcpybuff(s,t);
}



// PATCH-->
// Routines gestion dials
// Patché pour 100% dials


void CShellApp::init_lance() {
  hts_init();
  lance(WhttMirrorBegin());             // Lancer miroir!
  if (fp_debug) {
    fprintf(fp_debug,"Building top index\r\n");
    fflush(fp_debug);
  }
  Build_TopIndex();
}

/* sauver profile */
/* ask: demande confirmation, si cela vaut le coup */
int Save_current_profile(int ask) {
  CString winprofile;
  if (ask) {
    if ((dialog0->GetName().IsEmpty()) && (dialog1->m_urls.IsEmpty()))
      return IDNO;
    int r;
    char msg[256];
    sprintf(msg,"%s?\r\n%s",LANG_SAVEPROJECT,(LPCTSTR)dialog0->GetName());
    if ((r=AfxMessageBox(msg,MB_YESNOCANCEL)) != IDYES)
      return r;
  }
  //
  CWaitCursor wait;
  
  // sauver whtt
  {
    CString st=dialog0->GetBasePath()+dialog0->GetName()+".whtt";
    FILE* fp=fopen(st,"wb");
    if (fp) fclose(fp);
  }
  
  // sauver ini
  winprofile=dialog0->GetPath();
  if (winprofile.GetLength()>0)
    if ((winprofile.Right(1)!="/") && (winprofile.Right(1)!="\\"))
      winprofile+="\\";
    winprofile+="hts-cache\\";
    {
      char tempo[HTS_URLMAXSIZE*2];
      int i;
      strcpybuff(tempo,winprofile);
      for(i=0;i<(int)strlen(tempo);i++)
        if (tempo[i]=='\\')
          tempo[i]='/';              
        structcheck(tempo);
    }
    
    winprofile+="winprofile.ini";
    Write_profile(winprofile,0);
    
    // marquer document comme "sauvé"
    if (this_CSplitterFrame)
      this_CSplitterFrame->SetSaved();
    
    return IDYES;
}

// reprise possible?
int check_continue(char* pathlog) {
	char catbuff[CATBUFF_SIZE];
	char catbuff2[CATBUFF_SIZE];
	char catbuff3[CATBUFF_SIZE];
  char path_log[HTS_URLMAXSIZE*2];
  strcpybuff(path_log,pathlog);
  if (strlen(path_log)>0)
    if ((path_log[strlen(path_log)-1]!='/') && (path_log[strlen(path_log)-1]!='\\'))
      strcatbuff(path_log,"/");
    if (
      fexist(fconcat(catbuff,sizeof(catbuff),path_log,"hts-cache/new.zip"))
      ||
      (fexist(fconcat(catbuff2,sizeof(catbuff2),path_log,"hts-cache/new.dat")))
      && (fexist(fconcat(catbuff3,sizeof(catbuff3),path_log,"hts-cache/new.ndx")))
      ) {  // il existe déja un cache précédent.. renommer
      //if (fexist(fconcat(path_log,"hts-cache/doit.log"))) {    // un cache est présent
      return 1;
      //}
    }
    if (
      fexist(fconcat(catbuff,sizeof(catbuff),path_log,"hts-cache/old.zip"))
      ||
      (fexist(fconcat(catbuff2,sizeof(catbuff2),path_log,"hts-cache/old.dat")))
      && (fexist(fconcat(catbuff3,sizeof(catbuff3),path_log,"hts-cache/old.ndx")))
      ) {  // il existe déja un ancien cache précédent.. renommer
      return 1;
    }
    AfxMessageBox(LANG(LANG_F2 /*"There is no cache in the directory indicated\nWinHTTrack can not find any interrupted mirror!"*/),MB_OK+MB_ICONSTOP);
    return 0;
}


void CShellApp::OptPannel() {
  Write_profile("<mem>",0);       // enregistrer profile dans buffer local
  if (maintab->DoModal()==IDCANCEL) {
    Read_profile("<mem>",0);      // restaurer
  }
}


#define ADD_MIME_IN_COPT(A) do { \
  const CString pair = mimePairArgument(maintab->m_option11.m_ext##A, \
                                        maintab->m_option11.m_mime##A); \
  if (!pair.IsEmpty()) { \
    ShellOptions->buff_MIME += "--assume\n"; \
    ShellOptions->buff_MIME += pair; \
    ShellOptions->buff_MIME += "\n"; \
  } \
} while(0)
  
/* structcheck() makes the project's directory first, which a mirror started before
   anything created it needs. Its own failure shows up as the copy failing. */
static BOOL copyCookieFileIntoProject(const CString &chosen, const CString &mine) {
  structcheck(mine);
  return CopyFileA(chosen, mine, FALSE);
}

// parser maintab et calculer options
// a number glued into the option cluster, or "" when it holds a byte the engine would
// read as one more option
static CString glued(const CString &value, BOOL (*fits)(const CString &) = isGluedNumber) {
  CString v = value;

  v.Trim(' ');
  return optionValue(v, fits);
}

void compute_options() { 
  CWaitCursor wait;
  
  /* Effacer options */
  if (ShellOptions != NULL) {
    delete ShellOptions;
    ShellOptions = NULL;
  }
  ShellOptions = new CShellOptions();
  /* Effacer options */
  
  // Mode de miroir
  switch(dialog1->m_todo) {
  case CB_ERR: case 0:
    ShellOptions->choixdeb = "w";
    break;
  case 1:
    ShellOptions->choixdeb = "W";
    break;
  case 2:
    ShellOptions->choixdeb = "g";
    break;
  case 3:
    ShellOptions->choixdeb = "Y";
    break;
  case 4:
    ShellOptions->choixdeb = "!";
    break;
  default:
    if (dialog1->m_todo==dialog1->LAST_ACTION)
      ShellOptions->choixdeb = "i";    // reprise
    else
      ShellOptions->choixdeb = "/";    // reprise cache prioritaire
    break;
  }
  
  // URLS
  ShellOptions->url = dialog1->m_urls;
  StripControls(ShellOptions->url.GetBuffer(0));
  // --- formation du path
  ShellOptions->path = dialog0->GetPath0();
  
  // filelist
  {
    CString st=dialog1->m_filelist;
    st.TrimLeft();
    st.TrimRight();
    ShellOptions->filelist = st;
  }
  
  // stocker état et hh/mm/ss
  ShellOptions->hh = dialog2->m_hh;
  ShellOptions->mm = dialog2->m_mm;
  ShellOptions->ss = dialog2->m_ss;
  if (ShellOptions->hh.GetLength()) {    // heure
    /* Only the wizard sets these, and it refused a time this cannot read. */
    int x = 0, y = 0, z = 0;
    (void) scheduleTime(ShellOptions->hh, ShellOptions->mm, ShellOptions->ss, &x, &y, &z);
    ShellOptions->hh.Format("%d",x);
    ShellOptions->mm.Format("%d",y);
    ShellOptions->ss.Format("%d",z);
    //
    ShellOptions->waittime = "";
    {
      char str[32];
      ShellOptions->waittime = "#u";
      sprintf(str,"%d",x*3600+y*60+z);
      ShellOptions->waittime += str;
    }
  }
  ShellOptions->_RasString = dialog2->RasString;
  ShellOptions->_dial=dialog2->dial;
  
  if (ShellOptions->choixdeb[0]=='/') {
    ShellOptions->cache = "C1";      // cache prio
  } else {
    if(!maintab->m_option3.m_cache) 
      ShellOptions->cache = "C0"; 
    else 
      ShellOptions->cache = "C2";     // cache non prio 
    //ShellOptions->cache[0]='\0'; 
  }
  
  // ne pas recharger fichiers déja pris mais effacés
  if(maintab->m_option9.m_norecatch) ShellOptions->norecatch = "%n"; else ShellOptions->norecatch = "";
  
  // proxy
  ShellOptions->proxy = maintab->m_option10.m_proxy;
  switch(maintab->m_option10.m_proxytype) {
    case 1:  ShellOptions->proxyscheme = "socks5://"; break;
    case 2:  ShellOptions->proxyscheme = "connect://"; break;
    default: ShellOptions->proxyscheme = ""; break;
  }
  ShellOptions->port = maintab->m_option10.m_port;
  if (maintab->m_option10.m_ftpprox) 
    ShellOptions->proxyftp = "%f";
  else
    ShellOptions->proxyftp = "%f0";   
  
  //depth
  ShellOptions->depth = glued(maintab->m_option5.m_depth);
  ShellOptions->extdepth = glued(maintab->m_option5.m_depth2);
  
  if(!maintab->m_option9.m_index) ShellOptions->index = "I0"; else ShellOptions->index = ""; 
  if(!maintab->m_option9.m_index2) ShellOptions->index2 = "%I0"; else ShellOptions->index2 = "%I"; 
  if(!maintab->m_option9.m_index_mail) ShellOptions->index_mail = ""; else ShellOptions->index_mail = "%M"; 
  if(maintab->m_option2.m_dos) 
    ShellOptions->dos = "L0"; 
  else if(maintab->m_option2.m_iso9660) 
    ShellOptions->dos = "L2"; 
  else 
    ShellOptions->dos = ""; 
  if(maintab->m_option1.m_testall) ShellOptions->testall = "t"; else ShellOptions->testall = ""; 
  if(maintab->m_option1.m_parseall) ShellOptions->parseall = "%P"; else ShellOptions->parseall = "%P0"; 
  if(maintab->m_option1.m_link) ShellOptions->link = "n"; else ShellOptions->link = ""; 
  if(maintab->m_option1.m_htmlfirst) ShellOptions->htmlfirst = "p7"; else ShellOptions->htmlfirst = ""; 
  if(maintab->m_option2.m_errpage) ShellOptions->errpage = "o0"; else ShellOptions->errpage = ""; 
  if(maintab->m_option2.m_external) ShellOptions->external = "x"; else ShellOptions->external = ""; 
  if(maintab->m_option2.m_nopurge) ShellOptions->nopurge = "X0"; else ShellOptions->nopurge = "";
  if(maintab->m_option9.m_warc) ShellOptions->warc = "1"; else ShellOptions->warc = "";
  if(maintab->m_option9.m_warccdx) ShellOptions->warccdx = "1"; else ShellOptions->warccdx = "";
  if(maintab->m_option9.m_wacz) ShellOptions->wacz = "1"; else ShellOptions->wacz = "";
  if(maintab->m_option8.m_sitemap) ShellOptions->sitemap = "1"; else ShellOptions->sitemap = "";
  ShellOptions->sitemapurl = maintab->m_option8.m_sitemapurl;
  ShellOptions->hostalias = maintab->m_option8.m_hostalias;
  {
    // the launch skips these rather than let the engine refuse the whole mirror
    const CString refused = refusedHostAliasRules(ShellOptions->hostalias);

    if (!refused.IsEmpty())
      AfxMessageBox(CString(LANG(LANG_PROFILEIGNORED)) + "\r\n" + refused,
                    MB_OK | MB_ICONWARNING);
  }
  if(maintab->m_option9.m_singlefile) ShellOptions->singlefile = "1"; else ShellOptions->singlefile = "";
  ShellOptions->singlefilemax = maintab->m_option9.m_singlefilemax;
  if(maintab->m_option9.m_changes) ShellOptions->changes = "1"; else ShellOptions->changes = "";
  ShellOptions->warcmaxsize = maintab->m_option9.m_warcmaxsize;
  // the engine refuses the pair and would abort the mirror
  ShellOptions->manifest = (maintab->m_option9.m_manifest && !maintab->m_option9.m_singlefile) ? "1" : "";
  ShellOptions->events = maintab->m_option9.m_events ? "1" : "";
  ShellOptions->keepext = maintab->m_option2.m_keepext ? "1" : "";
  ShellOptions->typecheck = typeCheckFlag(maintab->m_option3.m_typecheck);
  if(maintab->m_option2.m_hidepwd) ShellOptions->hidepwd = "%x"; else ShellOptions->hidepwd = "";
  if(maintab->m_option2.m_hidequery) ShellOptions->hidequery = "%q0"; else ShellOptions->hidequery = ""; 
  
  ShellOptions->keepwww = maintab->m_option1.m_keepwww ? "--keep-www-prefix" : "";
  ShellOptions->keepslashes = maintab->m_option1.m_keepslashes ? "--keep-double-slashes" : "";
  ShellOptions->keepqueryorder = maintab->m_option1.m_keepqueryorder ? "--keep-query-order" : "";
  ShellOptions->robots = "";
  if(maintab->m_option8.m_robots==0) ShellOptions->robots = "s0"; 
  else if(maintab->m_option8.m_robots==1) ShellOptions->robots = "s1"; 
  else if(maintab->m_option8.m_robots==2) ShellOptions->robots = "s2"; 
  
  // cookies,checktype,parsejava
  if(maintab->m_option8.m_cookies==0) ShellOptions->cookies = "b0"; // else ShellOptions->cookies = "b1";
  if (maintab->m_option8.m_checktype>=0)
    ShellOptions->checktype.Format("u%d",maintab->m_option8.m_checktype);
  if(maintab->m_option8.m_parsejava==0) ShellOptions->parsejava = "j0"; // else ShellOptions->cookies = "j1";
  if (maintab->m_option8.m_http10) ShellOptions->http10 = "%h";   // HTTP/1.0 notamment
  if (maintab->m_option8.m_toler)  ShellOptions->toler = "%B";    // tolerent
  if (maintab->m_option8.m_updhack)  ShellOptions->updhack = "%s";    // update hack
  if (maintab->m_option8.m_urlhack)  ShellOptions->urlhack = "%u";    // URL hack
  else                               ShellOptions->urlhack = "%u0";
  /* The engine rewrites whatever --cookies-file names when the mirror ends, so it never
     gets the user's own file. Each mirror copies afresh, so theirs stays the one that
     decides what is preloaded. */
  ShellOptions->cookiesfile = maintab->m_option8.m_cookiesfile;
  if (ShellOptions->cookiesfile.GetLength() != 0) {
    const CString mine = cookieFileInProject(ShellOptions->path);

    if (mine.CompareNoCase(ShellOptions->cookiesfile) == 0) {
      /* The user picked the project's own copy, so there is nothing to copy. */
    } else if (!mine.IsEmpty()
               && copyCookieFileIntoProject(ShellOptions->cookiesfile, mine)) {
      ShellOptions->cookiesfile = mine;
    } else {
      /* Handing over their file instead is what the copy exists to prevent, so this
         mirror preloads nothing and says so. */
      /* Not "nothing is preloaded": with no --cookies-file the engine loads a cookies.txt
         of its own from the project and the current directory. */
      AfxMessageBox("The cookies file could not be copied into the project, so the cookies "
                    "you chose were not used.",
                    MB_OK | MB_ICONWARNING);
      ShellOptions->cookiesfile = "";
    }
  }
  ShellOptions->pausefiles = maintab->m_option4.m_pausefiles;
  ShellOptions->maxretryafter = maintab->m_option4.m_maxretryafter;
  
  // store all in cache,logtype
  if(maintab->m_option9.m_Cache2!=0) ShellOptions->Cache2 = "k";
  if(maintab->m_option9.m_logtype==1) ShellOptions->logtype = "z";
  else if(maintab->m_option9.m_logtype==2) ShellOptions->logtype = "Z";
  if (maintab->m_option3.m_windebug) ShellOptions->logtype += "%H";      // debug headers
  
  // tell the user, rather than mirroring silently under the engine's default naming
  if (buildOptionsForStructure(maintab->m_option2.m_build, maintab->m_option2.Bopt.m_BuildString,
                               ShellOptions->build, ShellOptions->buildstring)
      == BuildStructureBadTemplate) {
    AfxMessageBox("The user-defined build structure was not used: it is empty, too long, or "
                  "reads as a command-line option.\nThe mirror will use the default naming.",
                  MB_OK | MB_ICONWARNING);
  }
  // a profile can hold a state the greyed box could not reach
  ShellOptions->cleanurls =
    (maintab->m_option2.m_cleanurls
     && !WhttCleanUrlsBlocked(cleanUrlsStructureFlag(ShellOptions->choixdeb, ShellOptions->build),
                              maintab->m_option2.m_dos || maintab->m_option2.m_iso9660)) ? "1" : "";
  
  ShellOptions->filtre = "";
  if      (maintab->m_option3.m_filter==0) ShellOptions->filtre = "p0";
  else if (maintab->m_option3.m_filter==1) ShellOptions->filtre = "p1";
  else if (maintab->m_option3.m_filter==2) ShellOptions->filtre = "p2";
  else if (maintab->m_option3.m_filter==3) {    /* default */
    if(!maintab->m_option1.m_htmlfirst) ShellOptions->filtre = "p3";
  }
  else if (maintab->m_option3.m_filter==4) ShellOptions->filtre = "p7";
  //
  if      (maintab->m_option3.m_travel==0) ShellOptions->filtre += "S";
  else if (maintab->m_option3.m_travel==1) ShellOptions->filtre += "D";
  else if (maintab->m_option3.m_travel==2) ShellOptions->filtre += "U";
  else if (maintab->m_option3.m_travel==3) ShellOptions->filtre += "B";
  //
  if      (maintab->m_option3.m_travel2==0) ShellOptions->filtre += "a";
  else if (maintab->m_option3.m_travel2==1) ShellOptions->filtre += "d";
  else if (maintab->m_option3.m_travel2==2) ShellOptions->filtre += "l";
  else if (maintab->m_option3.m_travel2==3) ShellOptions->filtre += "e";
  //
  if      (maintab->m_option3.m_travel3==0) ShellOptions->filtre += "K0";
  else if (maintab->m_option3.m_travel3==1) ShellOptions->filtre += "K";
  else if (maintab->m_option3.m_travel3==2) ShellOptions->filtre += "K3";
  else if (maintab->m_option3.m_travel3==3) ShellOptions->filtre += "K4";
  ShellOptions->stripquery = maintab->m_option3.m_stripquery;

  if (maintab->m_option9.m_logf) ShellOptions->log = "f2"; else ShellOptions->log = "Q"; 
  
  if(glued(maintab->m_option5.m_sizemax)!=""){
    ShellOptions->max = "M";
    ShellOptions->max += glued(maintab->m_option5.m_sizemax);
  } else ShellOptions->max = "";
  
  if(glued(maintab->m_option5.m_pausebytes)!=""){
    ShellOptions->frag = "G";
    ShellOptions->frag += glued(maintab->m_option5.m_pausebytes);
  } else ShellOptions->frag = "";
  
  
  if(glued(maintab->m_option5.m_maxhtml)!="" || glued(maintab->m_option5.m_othermax)!="" ){
    ShellOptions->maxfile = "m";
    if(glued(maintab->m_option5.m_othermax)!="") ShellOptions->maxfile += glued(maintab->m_option5.m_othermax);
    else ShellOptions->maxfile += "0";
    if(glued(maintab->m_option5.m_maxhtml)!="") {ShellOptions->maxfile += ",";ShellOptions->maxfile += glued(maintab->m_option5.m_maxhtml);}
    else {ShellOptions->maxfile += ",";ShellOptions->maxfile += "0";}
  } else ShellOptions->maxfile = "";
  
  if(strcmp(glued(maintab->m_option4.m_connexion),"")!=0){
    ShellOptions->conn = "c";
    ShellOptions->conn += glued(maintab->m_option4.m_connexion);
  } else ShellOptions->conn = "";
  
  if(strcmp(glued(maintab->m_option4.m_timeout),"")!=0){
    ShellOptions->time = "T";
    ShellOptions->time += glued(maintab->m_option4.m_timeout);
  } else ShellOptions->time = "";
  
  // quitter host si timeout ou rate out
  ShellOptions->hostquit = "";
  {
    int a=0;
    if (maintab->m_option4.m_remt)
      a+=1;
    if (maintab->m_option4.m_rems)
      a+=2;
    ShellOptions->hostquit.Format("H%d",a);
  }

  // Keep-Alive
  if (maintab->m_option4.m_ka) {
    ShellOptions->ka = "%k";
  } else {
    ShellOptions->ka = "%k0";
  }

  
  //--> max time
  if(strcmp(glued(maintab->m_option5.m_maxtime),"")!=0){
    ShellOptions->maxtime = "E";
    ShellOptions->maxtime += glued(maintab->m_option5.m_maxtime);
  } else ShellOptions->maxtime = "";
  
  //--> max rate
  if(strcmp(glued(maintab->m_option5.m_maxrate),"")!=0){
    ShellOptions->maxrate = "A";
    ShellOptions->maxrate += glued(maintab->m_option5.m_maxrate);
  } else ShellOptions->maxrate = "";
  
  if(strcmp(glued(maintab->m_option5.m_maxconn, isGluedRate),"")!=0){
    ShellOptions->maxconn = "%c";
    ShellOptions->maxconn += glued(maintab->m_option5.m_maxconn, isGluedRate);
  } else ShellOptions->maxconn = "";
  
  if(strcmp(glued(maintab->m_option5.m_maxlinks),"")!=0){
    ShellOptions->maxlinks = "#L";
    ShellOptions->maxlinks += glued(maintab->m_option5.m_maxlinks);
  } else ShellOptions->maxlinks = "";
  
  if(strcmp(glued(maintab->m_option4.m_rate),"")!=0){
    ShellOptions->rate = "J";
    ShellOptions->rate += glued(maintab->m_option4.m_rate);
  } else ShellOptions->rate = "";
  
  // passing a value these fields cannot carry would abort the mirror
  ShellOptions->user = optionValue(maintab->m_option6.m_user, isUserAgentArgument);
  ShellOptions->footer = optionValue(maintab->m_option6.m_footer, isFooterArgument);
  ShellOptions->accept_language = optionValue(maintab->m_option6.m_accept_language,
                                              isLangIsoArgument);
  for(int row=0 ; row<ACCEPT_ROW_COUNT ; row++) {
    ShellOptions->accept[row] = optionValue(maintab->m_option6.Aopt.m_accept[row],
                                            row == ACCEPT_ROW_DEFAULT
                                              ? isAcceptDefaultArgument : isAcceptArgument);
  }

  if(strcmp(maintab->m_option6.m_other_headers,"")!=0){
    ShellOptions->other_headers += maintab->m_option6.m_other_headers;
  } else ShellOptions->other_headers = "";

  ShellOptions->default_referer = optionValue(maintab->m_option6.m_default_referer,
                                              isRefererArgument);

  if(strcmp(glued(maintab->m_option4.m_retry),"")!=0){
    ShellOptions->retry = "R";
    ShellOptions->retry += glued(maintab->m_option4.m_retry);
  } else ShellOptions->retry = "";
  
  if(strcmp(maintab->m_option7.m_url2,"")!=0){
    ShellOptions->buff_filtres = maintab->m_option7.m_url2;
  } else ShellOptions->buff_filtres = "";
  
  
  // MIME
  ShellOptions->buff_MIME = "";
  ADD_MIME_IN_COPT(1);
  ADD_MIME_IN_COPT(2);
  ADD_MIME_IN_COPT(3);
  ADD_MIME_IN_COPT(4);
  ADD_MIME_IN_COPT(5);
  ADD_MIME_IN_COPT(6);
  ADD_MIME_IN_COPT(7);
  ADD_MIME_IN_COPT(8);

  /* autres options: RAS */
  if (dialog2->m_rasdisc)
    disconnect=1;     /* déconnexion à la fin */
  else
    disconnect=0;

  /* autres options: Shutdown */
  if (dialog2->m_rasshut)
    shutdown_pc=1;     /* étendre à la fin */
  else
    shutdown_pc=0;
}

/* From MSDN: */
void CALLBACK
MessageBoxTimer(HWND hwnd, UINT uiMsg, UINT idEvent, DWORD dwTime)
{
  PostQuitMessage(0);
}
UINT
TimedMessageBox(
                HWND hwndParent,
                LPCTSTR ptszMessage,
                LPCTSTR ptszTitle,
                UINT flags,
                DWORD dwTimeout)
{
  UINT_PTR idTimer;
  UINT uiResult;
  MSG msg;

  /*
  *  Set a timer to dismiss the message box.
  */ 
  idTimer = SetTimer(NULL, 0, dwTimeout, (TIMERPROC)MessageBoxTimer);

  uiResult = MessageBox(hwndParent, ptszMessage, ptszTitle, flags);

  /*
  *  Finished with the timer.
  */ 
  KillTimer(NULL, idTimer);

  /*
  *  See if there is a WM_QUIT message in the queue. If so,
  *  then you timed out. Eat the message so you don't quit the
  *  entire application.
  */ 
  if (PeekMessage(&msg, NULL, WM_QUIT, WM_QUIT, PM_REMOVE)) {

    /*
    *  If you timed out, then return zero.
    */ 
    uiResult = 0;
  }

  return uiResult;
}

/* From MSDN */
BOOL InitiateSystemShutdownExWithPriv(
  LPCTSTR lpMessage,
  DWORD dwTimeout,
  BOOL bForceAppsClosed,
  BOOL bRebootAfterShutdown,
  DWORD dwReason)
{
   HANDLE hToken;              // handle to process token 
   TOKEN_PRIVILEGES tkp;       // pointer to token structure 
 
   BOOL fResult;               // system shutdown flag 
 
   // Get the current process token handle so we can get shutdown 
   // privilege. 
 
   if (!OpenProcessToken(GetCurrentProcess(), 
        TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &hToken)) 
      return FALSE; 
 
   // Get the LUID for shutdown privilege. 
 
   LookupPrivilegeValue(NULL, SE_SHUTDOWN_NAME, 
        &tkp.Privileges[0].Luid); 
 
   tkp.PrivilegeCount = 1;  // one privilege to set    
   tkp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED; 
 
   // Get shutdown privilege for this process. 
 
   AdjustTokenPrivileges(hToken, FALSE, &tkp, 0, 
      (PTOKEN_PRIVILEGES) NULL, 0); 
 
   // Cannot test the return value of AdjustTokenPrivileges. 
 
   if (GetLastError() != ERROR_SUCCESS) 
      return FALSE; 
 
   // Display the shutdown dialog box and start the countdown. 

#ifndef EWX_FORCEIFHUNG
#define EWX_FORCEIFHUNG     0x00000010
#endif
   UINT msgRes = TimedMessageBox(NULL, lpMessage, _T("Shutdown"), 
     MB_OKCANCEL  | MB_SYSTEMMODAL | MB_ICONEXCLAMATION, 
     dwTimeout*1000);
     if (msgRes == 0 || msgRes == IDOK) {
       fResult = ExitWindowsEx(EWX_LOGOFF | EWX_POWEROFF | EWX_FORCEIFHUNG, dwReason);
     } else {
       fResult = 0;
     }

   // Disable shutdown privilege.
   tkp.Privileges[0].Attributes = 0; 
   AdjustTokenPrivileges(hToken, FALSE, &tkp, 0, 
        (PTOKEN_PRIVILEGES) NULL, 0); 
 
   if (!fResult) 
      return FALSE; 
   return TRUE; 
}


// Les routines à définir:
int __cdecl httrackengine_check(t_hts_callbackarg *carg, httrackp *opt, const char* adr,const char* fil,int status) {  // appelé par le wizard
  return -1;
}
int __cdecl httrackengine_check_mime(t_hts_callbackarg *carg, httrackp *opt, const char* adr,const char* fil,const char* mime,int status) {  // appelé par le wizard
  ATLTRACE(__FUNCTION__ " : check %s%s : <%s>\r\n", adr, fil, mime);
  return -1;
}
/* The mirror WhttChainCallbacks() hooked this callback for. */
static LONG WhttCallbackMirror(t_hts_callbackarg *carg) {
  return (LONG) (INT_PTR) CALLBACKARG_USERDEF(carg);
}
/* Did a mirror lance() gave up on fire this? A NULL CARG is the GUI's own call. Hold
   WHTT_LOCK across the check and the write, so WhttMirrorBegin() cannot slip between. */
static BOOL WhttCallbackIsStale(t_hts_callbackarg *carg) {
  return carg != NULL && !WhttMirrorIsCurrent(WhttCallbackMirror(carg));
}

/* Pauses the crawl for a re-login when a bundle's site sends it to a login page or a
   bot check. It runs on the crawl thread, so it only posts the ask. */
static hts_challenge_action __cdecl httrackengine_challenge(t_hts_callbackarg *carg,
                                                           httrackp *opt,
                                                           const hts_challenge *c) {
  ReloginDecision d = {false, false};
  BOOL posted = FALSE;

  if (!reloginWanted(c->bundle, c->bundle_url,
                     c->hits_login || c->looks_like_login || c->reason == HTS_CHALLENGE_BOT,
                     c->target))
    return HTS_CHALLENGE_CONTINUE;
  /* Checked under the lock, so a new mirror's Reset() cannot slip in between. */
  EnterCriticalSection(&WhttReloginLock);
  if (!WhttCallbackIsStale(carg)) {
    d = WhttRelogin.OnChallenge(c->bundle, c->target, c->login, c->bundle_url);
    /* No window can answer, so give up this bundle. */
    if (d.prompt) {
      posted = WhttReloginWindow != NULL &&
               ::PostMessage(WhttReloginWindow, wm_Relogin, 0, 0);
      if (!posted) {
        WhttRelogin.Spend(c->bundle);
        d.pause = false;
      }
    }
    /* The engine lets a resume made since its own mark win, so own the pause here. */
    if (d.pause)
      hts_setpause(opt, 1);
  }
  LeaveCriticalSection(&WhttReloginLock);
  if (d.prompt)
    hts_log_print(opt, d.pause ? LOG_NOTICE : LOG_WARNING,
                  d.pause ? "Login for %s expired, asking to log in again"
                          : "Login for %s expired, and no window can ask for it",
                  c->bundle);
  return d.pause ? HTS_CHALLENGE_PAUSE : HTS_CHALLENGE_CONTINUE;
}
EXECUTION_STATE (WINAPI * SetThreadExecutionState_)(IN EXECUTION_STATE) = NULL;
void __cdecl httrackengine_init(t_hts_callbackarg *carg) {    // appelé lors de l'init de HTTRACK, avant le début d'un miroir
  ATLTRACE(__FUNCTION__ " : init\r\n");
  /* The option set is the engine's from here until uninit below. */
  WhttOptSetEngineRunning(TRUE);
  // Finished
  PlaySound("MirrorStarted", NULL, SND_ASYNC | SND_NOWAIT | SND_APPLICATION);

#if USE_RAS
  has_started=0;
#endif

  /* Dynamic SetThreadExecutionState_ */
  if (SetThreadExecutionState_ == NULL) {
    HANDLE handle = LoadLibraryA("Kernel32.dll");
    if (handle != INVALID_HANDLE_VALUE) {
      SetThreadExecutionState_ = (EXECUTION_STATE (__stdcall *)(EXECUTION_STATE)) GetProcAddress((HMODULE)handle, "SetThreadExecutionState");
    }
  }

  httrackengine_loop(NULL, NULL, NULL, 0, 0, 0, 0, NULL, 0);  // init
  //printf("DEMARRAGE DU MIROIR DETECTE\n");  
}
void __cdecl httrackengine_uninit(t_hts_callbackarg *carg) {  // appelé en fin de miroir (peut être utile!!!)
  ATLTRACE(__FUNCTION__ " : uninit\r\n");
  const LONG gen = WhttCallbackMirror(carg);

  /* This runs before hts_main2() closes opt->log, which a live call still writes to. */
  WhttOptEngineEnded(gen);
  /* A mirror lance() gave up on must not hang up or shut down the next one. */
  WHTT_LOCK();
  const BOOL stale = !WhttMirrorIsCurrent(gen);
  if (!stale)
    InterlockedIncrement(&WhttMirrorFinishes);
  WHTT_UNLOCK();
  if (stale)
    return;
  // Finished
  PlaySound("MirrorFinished", NULL, SND_ASYNC | SND_NOWAIT | SND_APPLICATION);

 // Disconnect RAS
#if USE_RAS
  if (LibRasUse) {        /* librairie RAS chargée */
    if (disconnect) {     /* on doit déconnecter */
      if (connected) {    /* on a initié une connexion */
        if (conn)
          LibRas->RasHangUp(conn);
      } else {            /* tout déconnecter */
        // On coupe tout (non, pas bourrin)
        DWORD size;
        RASCONN* adr;
        int count=256;
        size = sizeof(RASCONN)*(count+2);
        adr = (RASCONN*) (char*) calloc(size,1);
        if (adr) {
          DWORD ent;
          int i;
          for(i=0;i<count;i++) {
            adr[i].dwSize=sizeof(RASCONN);
            strcpybuff(adr[i].szEntryName,"");
          }
          if (LibRas->RasEnumConnections((RASCONN*) adr,&size,&ent) == 0) {
            for(i=0;i<(int)ent;i++) {
              LibRas->RasHangUp(adr[i].hrasconn);
            }
          }
          free(adr);
        }
        
      }
    }
  }
#endif

  // Shutdown PC
  if (shutdown_pc) {
    //ExitWindowsEx(EWX_SHUTDOWN | EWX_POWEROFF | EWX_FORCEIFHUNG, 
    //  SHTDN_REASON_MAJOR_APPLICATION | SHTDN_REASON_MINOR_OTHER);
    InitiateSystemShutdownExWithPriv( 
      _T(
        "WinHTTrack has finished the mirror, the system will soon reboot.\r\n"
        "Click 'OK' to reboot.\r\n"
        "** CLICK NOW 'CANCEL' TO CANCEL THE REBOOT! **\r\n"
      ),
      6,
      TRUE /* bForceAppsClosed */,
      FALSE /* bRebootAfterShutdown */,
      SHTDN_REASON_MAJOR_APPLICATION | SHTDN_REASON_MINOR_OTHER
      );
  }
}
int __cdecl httrackengine_start(t_hts_callbackarg *carg, httrackp *opt) {   // appelé lors du démarrage du miroir (premières requètes)
  ATLTRACE(__FUNCTION__ " : starting\r\n");
#if USE_RAS
  // connexion RAS
  has_started=1;    // démarrage
  connected=0;
  conn = NULL;
  memset(&SInfo, 0, sizeof(SInfo));
  if (LibRasUse) {
    if (ShellOptions->_RasString.GetLength()>0) {    // sélection provider
      if (!LibRas->RasDial(NULL,NULL,&ShellOptions->_dial,NULL,NULL,&conn)) {
        RASCONNSTATUS status;
        // RasGetConnectStatus can fail without touching rasconnstate: bail rather than poll on garbage.
        const DWORD pollMs = 250;
        const DWORD timeoutMs = 180000;   // slow modem handshakes are legitimate
        DWORD waited = 0;
        do {
          memset(&status, 0, sizeof(status));
          status.dwSize = sizeof(status);
          if (LibRas->RasGetConnectStatus(conn,&status) != 0) {
            strcpybuff(connected_err,LANG(LANG_F3 /*"Could not connect to provider"*/));
            connected=-1;
            break;
          }
          switch(status.rasconnstate) {
          case RASCS_Connected : 
            connected=1;
            break;
          case RASCS_Disconnected :
            strcpybuff(connected_err,LANG(LANG_F3 /*"Could not connect to provider"*/));
            connected=-1;
            break;
          }
          if (connected==0) {
            Sleep(pollMs);
            waited += pollMs;
            if (waited >= timeoutMs) {
              strcpybuff(connected_err,LANG(LANG_F3 /*"Could not connect to provider"*/));
              connected=-1;
            }
          }
        } while(connected==0);
      } else {
        strcpybuff(connected_err,LANG(LANG_F3 /*"Could not connect to provider","Impossible d'établir la connexion"*/));
        connected=-1;
        //termine=1;
      }
    }
    //
    if (connected != -1)  // si pas d'erreur RAS
      return 1;
    else
      return 0;
  } else
    return 1;
#else
  return 1;
#endif
}
int  httrackengine_end(t_hts_callbackarg *carg, httrackp *opt) {     // appelé lors de la fin du miroir (plus de liens à charger)
  ATLTRACE(__FUNCTION__ " : end\r\n");
  WHTT_LOCK();
  if (WhttCallbackIsStale(carg)) {
    WHTT_UNLOCK();
    return 1;
  }
  termine=1;
  if (_Cinprogress_inst) {
    _Cinprogress_inst->EndDialog(IDOK);
    _Cinprogress_inst=NULL;
  }
  WHTT_UNLOCK();
  return 1;
}
/* The end panel lists this many failed links, each cut to LINKFAILED_ENTRY_MAX bytes. */
#define LINKFAILED_SHOWN 5
#define LINKFAILED_ENTRY_MAX 100
static CString linkFailedList;
static int linkFailedCount = 0;

// see Shell.h
void __cdecl httrackengine_linkfailed(t_hts_callbackarg *carg, httrackp *opt,
                                      const char *adr, const char *fil,
                                      int statuscode, const char *msg) {
  /* a transfer cut by Stop or an exit is not a network failure */
  if (hts_stop_requested(opt))
    return;
  WHTT_LOCK();
  if (WhttCallbackIsStale(carg)) {
    WHTT_UNLOCK();
    return;
  }
  if (linkFailedCount < INT_MAX)
    linkFailedCount++;
  if (linkFailedCount <= LINKFAILED_SHOWN) {
    CString entry;

    entry.Format("%s%s (%s)", adr != NULL ? adr : "", fil != NULL ? fil : "",
                 msg != NULL ? msg : "");
    if (entry.GetLength() > LINKFAILED_ENTRY_MAX) {
      int cut = LINKFAILED_ENTRY_MAX - 3;
      /* never split a UTF-8 character, whose tail bytes are 10xxxxxx */
      for (int k = 0; k < 3 && ((unsigned char) entry[cut] & 0xC0) == 0x80; k++)
        cut--;
      entry = entry.Left(cut) + "...";
    }
    linkFailedList += "\n  " + entry;
  }
  WHTT_UNLOCK();
}

// see Shell.h
void linkFailedReset() {
  WHTT_LOCK();
  linkFailedList.Empty();
  linkFailedCount = 0;
  WHTT_UNLOCK();
}

// see Shell.h
void linkFailedAppend(char *msg, size_t size) {
  CString section;

  WHTT_LOCK();
  if (linkFailedCount > 0) {
    /* English only until the engine catalogs carry these strings */
    section.Format("\n\nLinks that failed on the network: %d", linkFailedCount);
    section += linkFailedList;
    if (linkFailedCount > LINKFAILED_SHOWN)
      section.AppendFormat("\n  and %d more, see the log file.",
                           linkFailedCount - LINKFAILED_SHOWN);
  }
  WHTT_UNLOCK();
  if (!section.IsEmpty() && (size_t) section.GetLength() < size - strlen(msg)) {
    const char *const add = section;

    strlcatbuff(msg, add, size);
  }
}

int __cdecl httrackengine_htmlpreprocess(t_hts_callbackarg *carg, httrackp *opt, char** html,int* len,const char* url_address,const char* url_file) {
  ATLTRACE(__FUNCTION__ " : preprocessing %s%s (%d bytes)\r\n", url_address, url_file, *len);
  return 1;
}
int __cdecl httrackengine_htmlpostprocess(t_hts_callbackarg *carg, httrackp *opt, char** html,int* len,const char* url_address,const char* url_file) {
  ATLTRACE(__FUNCTION__ " : postprocessing %s%s (%d bytes)\r\n", url_address, url_file, *len);
  //char *old = *html;
  //*html = hts_strdup(*html);
  //hts_free(old);
  return 1;
}
int __cdecl httrackengine_htmlcheck(t_hts_callbackarg *carg, httrackp *opt, char* html,int len,const char* url_address,const char* url_file) {    // appelé à chaque fois qu'un html doit être scanné (utile pour la prospection mais inutile ici)
  return 1;
}
int __cdecl httrackengine_chopt(t_hts_callbackarg *carg, httrackp *opt) {
  ATLTRACE(__FUNCTION__ " : changing options\r\n");
  return 1;
}
void __cdecl httrackengine_filesave(t_hts_callbackarg *carg, httrackp *opt, const char* file) {
}
void __cdecl httrackengine_filesave2(t_hts_callbackarg *carg, httrackp *opt, const char* adr, const char* fil, const char* save, int is_new, int is_modified, int not_updated) {
  ATLTRACE(__FUNCTION__ " : saving %s%s as %s (new=%d, modified=%d, notupdated=%d)\r\n", adr, fil, save, is_new, is_modified, not_updated);
}

/* Which pass of the progress list shows a transfer: 0 receiving, 1 opening or idle,
   2 finished, -1 never. */
static int StatsBufferPass(hts_transfer_state state) {
  switch (state) {
  case HTS_TRANSFER_RECEIVE:
    return 0;
  case HTS_TRANSFER_DNS:
  case HTS_TRANSFER_CONNECTING:
  case HTS_TRANSFER_TLS:
  case HTS_TRANSFER_REQUEST:
  case HTS_TRANSFER_FTP:
  case HTS_TRANSFER_KEEPALIVE:
    return 1;
  case HTS_TRANSFER_DONE:
    return 2;
  default:
    return -1;
  }
}

static void StatsBufferRow(t_StatsBuffer *it, const hts_transfer *t) {
  // Takes url_adr + '/' + url_fil, each HTS_URLMAXSIZE*2. The buff() macros abort
  // instead of truncating, so the sum has to fit.
  char s[HTS_URLMAXSIZE*4];

  switch (t->state) {
  case HTS_TRANSFER_RECEIVE:
    strcpybuff(it->etat, LANG(LANG_F4 /*"receive","réception"*/));
    break;
  case HTS_TRANSFER_REQUEST:
    strcpybuff(it->etat, LANG(LANG_F5 /*"request","requète"*/));
    break;
  case HTS_TRANSFER_CONNECTING:
  case HTS_TRANSFER_TLS:
    strcpybuff(it->etat, LANG(LANG_F6 /*"connect","connexion"*/));
    break;
  case HTS_TRANSFER_DNS:
    strcpybuff(it->etat, LANG(LANG_F7 /*"search","recherche"*/));
    break;
  case HTS_TRANSFER_FTP: {
    // the scheme the URL names, "ftp" when it names none or a longer one
    char proto[] = "ftp";
    const char *const ep = strchr(t->url_adr, ':');
    const char *const eps = strchr(t->url_adr, '/');
    if (ep != NULL && eps != NULL && ep < eps && ep - t->url_adr < 4) {
      proto[0] = '\0';
      strncatbuff(proto, t->url_adr, (size_t) (ep - t->url_adr));
    }
    strcpybuff(it->etat, proto);
    strcatbuff(it->etat, ": ");
    strncatbuff(it->etat, t->info, sizeof(it->etat) - 1 - strlen(it->etat));
    break;
  }
  case HTS_TRANSFER_KEEPALIVE:
    strcpybuff(it->etat, LANG(LANG_F8));
    break;
  default:  // HTS_TRANSFER_DONE
    if (t->statuscode == 200) {
      strcpybuff(it->etat, LANG(LANG_F8 /*"ready","prêt"*/));
    } else if (t->statuscode >= 100 && t->statuscode <= 599) {
      char tempo[256]; tempo[0] = '\0';
      infostatuscode_sized(tempo, sizeof(tempo), t->statuscode);
      strcpybuff(it->etat, tempo);
    } else {
      strcpybuff(it->etat, LANG(LANG_F9 /*"error","erreur"*/));
    }
    break;
  }

  it->slot = t->slot;
  it->id = t->id;
  strcpybuff(it->url_sav, t->url_sav);
  strcpybuff(it->url_adr, t->url_adr);
  strcpybuff(it->url_fil, t->url_fil);
  it->location[0] = '\0';
  strncatbuff(it->location, t->location, HTS_URLMAXSIZE*2-1);
  it->contenttype[0] = '\0';
  strncatbuff(it->contenttype, t->mime, HTS_MIMETYPE_SIZE-1);
  it->msg[0] = '\0';
  strncatbuff(it->msg, t->msg, 79);
  it->status = t->state;
  it->r_size = t->size_done;
  it->r_totalsize = t->size_total;
  it->statuscode = t->statuscode;
  it->http11 = t->http11;
  it->is_chunk = t->chunked;
  it->lien_chunk = t->in_chunk;
  it->chunk_size = t->chunk_size;
  it->testmode = t->test_mode;
  it->head_request = t->head_request;
  it->notmodified = t->not_modified;
  it->is_write = t->is_write;
  it->is_file = t->is_file;

  s[0] = '\0';
  if (strcmp(t->url_adr, "file://"))
    strcatbuff(s, t->url_adr);
  else
    strcatbuff(s, "localhost");
  if (t->url_fil[0] != '/')
    strcatbuff(s, "/");
  strcatbuff(s, t->url_fil);
  it->fichier[0] = '\0';
  {
    char *const a = strrchr(s, '/');
    if (a) {
      strncatbuff(it->fichier, a, 200);
      *a = '\0';
    }
  }
  // Whole: the cell ellipsizes to its own width, and the tooltip needs it untruncated.
  strcpybuff(it->nom, s);

  if (t->size_total > 0) {  // taille prédéfinie
    it->sizetot = t->size_total;
    it->size = t->size_done;
  } else if (t->state == HTS_TRANSFER_DONE) {
    it->sizetot = t->size_done;
    it->size = t->size_done;
  } else {  // pas de taille prédéfinie
    it->sizetot = 8192;
    it->size = t->size_done % 8192;
  }
}

// see Shell.h
int StatsBufferFill(t_StatsBuffer *out, int nout, const hts_transfer *rows, int nrows) {
  int index = 0;
  for (int i = 0; i < nout; i++) {
    t_StatsBuffer *const it = &out[i];
    it->etat[0] = '\0';
    it->nom[0] = '\0';
    it->fichier[0] = '\0';
    it->url_sav[0] = '\0';
    it->slot = -1;
    it->id = 0;
    it->size = 0;
    it->sizetot = 0;
  }
  for (int k = 0; k < 2; k++) {        // 0: lien en cours 1: autres liens
    for (int pass = 0; pass < 3; pass++) {
      for (int r = 0; r < nrows && index < nout; r++) {
        const hts_transfer *const t = &rows[r];
        if ((t->current != HTS_FALSE) == (k == 0) && StatsBufferPass(t->state) == pass)
          StatsBufferRow(&out[index++], t);
      }
    }
  }
  return index;
}

// see Shell.h
void PaintDrawnRows(t_DrawnTransfer *drawn, const t_StatsBuffer *list, int n, bool scanning) {
  for (int i = 0; i < n; i++) {
    const bool idle = list[i].etat[0] == '\0';
    drawn[i].scan = scanning && i == 0;
    drawn[i].slot = idle || drawn[i].scan ? -1 : list[i].slot;
    drawn[i].id = idle || drawn[i].scan ? 0 : list[i].id;
  }
}

// see Shell.h
WhttSkip SkipDrawnRow(httrackp *opt, const t_DrawnTransfer *drawn, int n, int row,
                      WhttCancelTransferFn cancel) {
  if (row < 0 || row >= n || opt == NULL)
    return WHTT_SKIP_NONE;
  if (drawn[row].scan)
    return WHTT_SKIP_SCAN;
  if (drawn[row].id == 0)
    return WHTT_SKIP_NONE;
  return cancel(opt, drawn[row].slot, drawn[row].id) != HTS_FALSE ? WHTT_SKIP_QUEUED
                                                                  : WHTT_SKIP_REFUSED;
}

// Le routine la plus utile sans doute: elle refresh les tableaux
// C'est la 2e routine en thread qui assure le refresh graphique
// (plus efficace)
// -->C'est elle qui décide de tout arrêter si elle détecte in termine_request<--
int __cdecl httrackengine_loop(t_hts_callbackarg *carg, httrackp *opt,
                               lien_back* back,int back_max,int back_index,
                               int lien_n,int lien_tot,
                               int stat_time,
                               hts_stat_struct* stats) {    // appelé à chaque boucle de HTTrack
  int stat_written=-1;
  int stat_updated=-1;
  int stat_errors=-1;
  int stat_warnings=-1;
  int stat_infos=-1;
  int nbk=-1;
  LLint nb=-1;
  int stat_nsocket=-1;
  LLint stat_bytes=-1;
  LLint stat_bytes_recv=-1;
  int irate=-1;
  hts_mirror_stats copy;
  /* opt's own counters, where the HTS_STAT that stats points at is shared by the process */
  const BOOL haveCopy = stats != NULL && opt != NULL && HTS_GET_STATS_COPY(opt, &copy) == 1;

  /* Mutex */
  WHTT_LOCK();

  /* The window belongs to a later mirror, so stop this one and draw nothing. */
  if (WhttCallbackIsStale(carg)) {
    WHTT_UNLOCK();
    return 0;
  }

  /* Forces the system to be in the working state by resetting the system idle timer. */
  if (SetThreadExecutionState_ != NULL)
    SetThreadExecutionState_(ES_SYSTEM_REQUIRED);

  if (haveCopy) {
    stat_written=copy.stat.stat_files;
    stat_updated=copy.stat.stat_updated_files;
    stat_errors=copy.stat.stat_errors;
    stat_warnings=copy.stat.stat_warnings;
    stat_infos=copy.stat.stat_infos;
    nbk=copy.stat.nbk;
    stat_nsocket=copy.stat.stat_nsocket;
    irate=(int)copy.stat.rate;
    nb=copy.stat.nb;
    stat_bytes=copy.stat.nb;
    stat_bytes_recv=copy.stat.HTS_TOTAL_RECV;
  }
  
#if !SHELL_MULTITHREAD
  static TStamp last_time;
#endif
  int rate;
  
  if (back_max == 0) {
#if !SHELL_MULTITHREAD
    last_time=0;
#endif
    // en cas de manque de time
    SInfo.refresh=1;
    SInfo.stat_timestart=time_local();
    WHTT_UNLOCK();
    return 1;
  }
  
  if ((termine) || (termine_requested)) {
    SInfo.refresh=0;      // pas de refresh
    SInfo.refresh=0;      // pas de refresh
    termine_requested=1;
    WHTT_UNLOCK();
    return 0;
  }
  
  if (stat_written>=0) SInfo.stat_written=stat_written;
  if (stat_updated>=0) SInfo.stat_updated=stat_updated;
  if (stat_errors>=0)  SInfo.stat_errors=stat_errors;
  if (stat_warnings>=0)  SInfo.stat_warnings=stat_warnings;
  if (stat_infos>=0)  SInfo.stat_infos=stat_infos;
  
#if SHELL_MULTITHREAD 
  //if (((tl-last_time)>=100) || ((tl-last_time)<0)) {   // chaque 100 ms
  if (SInfo.ask_refresh) {
#else
    TStamp tl=0;
    {
      time_t tt;
      struct tm* A;
      tt=time(NULL);
      A=localtime(&tt);
      tl+=A->tm_sec;
      tl+=A->tm_min*60;
      tl+=A->tm_hour*60*60;
      //tl+=A->tm_yday*60*60*24;
      //tl+=A->tm_year*60*60*24*365;
      
      tl*=1000;  // en ms
      
      struct _timeb timebuffer;
      char *timeline;
      _ftime( &timebuffer );
      timeline = ctime( & ( timebuffer.time ) );
      
      tl+=timebuffer.millitm;    // + ms
    }
    if (((tl-last_time)>=HTS_SLEEP_WIN) || ((tl-last_time)<0)) {   // chaque 250 ms
      last_time=tl;
#endif
      //INFILLMEM_LOCKED=1;    // locker interface
      // OPTI int rate;
      SInfo.ask_refresh=0;
      
      // pour éviter temps cpu consommé trop grand
      // Sleep(10);
      
      // initialiser ft
      if ((stat_nsocket==-1)) {
        if (SInfo.ft==-1) {
          SInfo.ft=stat_time;
        }
      }
      
#if !SHELL_MULTITHREAD
      //
      MSG msg;  
      if (PeekMessage(&msg, NULL, 0, 0, PM_REMOVE )) {     
        switch (msg.message) {
        case WM_COMMAND:        
          switch(msg.wParam) { 
          case ID_APP_ABOUT: {
            Cabout about;
            about.DoModal();                                    }
            break;
          case ID_APP_EXIT: case WM_CLOSE :
            termine_requested=1;
            break;
          case  WM_DESTROY: case WM_NCDESTROY: 
            termine_requested=1;
            break;
          }
          break;        
          default:
            DefWindowProc(msg.hwnd,msg.message,msg.wParam,msg.lParam);
            break;
        }
      }
      //
#endif
      
      // calculer heure si ce n'est déja fait
      if (stat_time<0)
        SInfo.stat_time=(int) (time_local()-SInfo.stat_timestart);
      
      // calculer transfer rate
      if ((stat_time>0) && (stat_bytes_recv>0))
        rate=(int)(stat_bytes_recv/stat_time);
      else
        rate=0;    // pas d'infos
      
      // stocker infos: octets transférés, temps, etc.
      if (stat_bytes>=0) SInfo.stat_bytes=stat_bytes;      // bytes
      if (stat_time>=0) SInfo.stat_time=stat_time;         // time
      if (lien_tot>=0) SInfo.lien_tot=lien_tot; // nb liens
      if (lien_n>=0) SInfo.lien_n=lien_n;       // scanned
      SInfo.stat_nsocket=stat_nsocket;          // socks
      if (rate>0)  SInfo.rate=rate;                // rate
      if (irate>=0) SInfo.irate=irate;             // irate
      if (SInfo.irate<0) SInfo.irate=SInfo.rate;
      if (nbk>=0) SInfo.stat_back=nbk;
      
      // back: tableau de back_max éléments de cache
      // back_max: nombre d'éléments ^^^^
      // lien_tot: nombre total de liens traités pour le moment
      // stat_bytes: octets sauvegardés
      // stat_bytes_recv: octets téléchargés
      // stat_time: temps en seconde depuis le début du miroir
      // stat_nsocket: nombre de sockets connectées actuellement
      // on peut en déduire rate=stat_bytes_recv/stat_time
      
      // printf("loop.. %d liens, %d octets, %d secondes, %d sockets, TAUX=%d\n",lien_tot,stat_bytes,stat_time,stat_nsocket,rate);
      
      // parcourir registre des liens
      if (back_index>=0) {  // seulement si index passé
        // Engine rows, only touched under WhttMutex. Each row is about 9 KB, hence the heap.
        static hts_transfer *rows = NULL;
        static int nalloc = 0;
        int n = hts_get_transfers(opt, NULL, 0, sizeof(hts_transfer));
        if (n > nalloc) {
          hts_transfer *const grown = (hts_transfer*) realloct(rows, (size_t) n * sizeof(hts_transfer));
          if (grown != NULL) {
            rows = grown;
            nalloc = n;
          }
        }
        n = HTS_GET_TRANSFERS(opt, rows, (size_t) nalloc);
        StatsBufferFill(StatsBuffer, NStatsBuffer, rows, max(min(n, nalloc), 0));
      }
    
#if SHELL_MULTITHREAD
    SInfo.refresh=1;     // on signale qu'il faut faire un refresh!
#else
    inprogress_refresh();  // tout de suite (non multithread)
#endif
    // INFILLMEM_LOCKED=0;    // délocker interface
  }
  WHTT_UNLOCK();
  return (termine==0);
}

int inprogress_refresh() {
	strc_int2bytes2 strc, strc2;
  static int toggle=0;
  // WHTT_LOCK(); // deja fait
  if ((!termine) && (!termine_requested) && (inprogress->m_hWnd)) {
    if (SInfo.refresh) {
      // INREDRAW_LOCKED=1;
      // REFRESH (si nb de socket==-1 on manage les fenetres)
      int icn;
      icn=inprogress->IsIconic();
      CString lnk;
      if (SInfo.stat_back)
        lnk.Format("%d/%d (+%d)",SInfo.lien_n,SInfo.lien_tot-1,SInfo.stat_back);
      else
        lnk.Format("%d/%d",SInfo.lien_n,SInfo.lien_tot-1);
      if (!icn) {
        int parsing=0;
        if (!soft_term_requested) {
          int paused=0, testing=0;
          {
            WhttOptGuard guard;
            httrackp *const opt = guard.live();
            if (opt != NULL) {
              paused=hts_setpause(opt, -1);
              if (!paused) {
                parsing=hts_is_parsing(opt, -1);
                if (parsing)
                  testing=hts_is_testing(opt);
              }
            }
          }
          if (!paused) {
            if (!parsing)
              SetDlgItemTextCP(inprogress, IDC_inforun,LANG(LANG_F10 /*"Receiving files.","Réception des fichiers"*/)); 
            else {
              switch(testing) {
              case 0:
                SetDlgItemTextCP(inprogress, IDC_inforun,LANG(LANG_F11 /*"Parsing HTML file..","Parcours du fichier HTML"*/)); 
                break;
              case 1:
                SetDlgItemTextCP(inprogress, IDC_inforun,LANG(LANG_F12 /*"Parsing HTML file (testing links)..","Parcours du fichier HTML (test des liens)"*/)); 
                break;
              case 2:
                SetDlgItemTextCP(inprogress, IDC_inforun,LANG(LANG_F11b)); 
                break;
              case 3:
                SetDlgItemTextCP(inprogress, IDC_inforun,LANG(LANG_F11c)); 
                break;
              case 4:
                SetDlgItemTextCP(inprogress, IDC_inforun,LANG(LANG_F15)); 
                break;
              case 5:
                SetDlgItemTextCP(inprogress, IDC_inforun,LANG(LANG_F15b)); 
                break;
              }
            }
          } else {
            if (((toggle++)/5)%2)
              SetDlgItemTextCP(inprogress, IDC_inforun,LANG(LANG_F13 /*"Paused (select [File]/[Pause transfer] to continue)","Interrompu (choisir [Fichier]/[Interrompre transferts] pour continuer)"*/));
            else
              SetDlgItemTextCP(inprogress, IDC_inforun,"");
          }
        } else {
          if (((toggle++)/5)%2)
            SetDlgItemTextCP(inprogress, IDC_inforun,LANG(LANG_F13b));
          else
            SetDlgItemTextCP(inprogress, IDC_inforun,"");
        }
        
        if (SInfo.stat_time>0) {
          char s[256];
          qsec2str_sized(s, sizeof(s), (TStamp) SInfo.stat_time);
          SetDlgItemTextUTF8(inprogress, IDC_i1 ,s);  // time
        } else
          SetDlgItemTextUTF8(inprogress, IDC_i1 , _SN(SInfo.stat_time) );  // time
        SetDlgItemTextUTF8(inprogress, IDC_i0 , int2bytes(&strc, SInfo.stat_bytes) );  // bytes
        SetDlgItemTextUTF8(inprogress, IDC_i2 , lnk);  // scanned
        if (SInfo.stat_nsocket>0)
          SetDlgItemTextUTF8(inprogress, IDC_i3 , _SN(SInfo.stat_nsocket) );  // socks
        else
          SetDlgItemTextUTF8(inprogress, IDC_i3 , "none" );  // wait
        
        CString st;
        st.Format("%s (%s)", int2bytessec(&strc, SInfo.irate), int2bytessec(&strc2, SInfo.rate));
        SetDlgItemTextUTF8(inprogress, IDC_i4 , st );  // rate
        
        SetDlgItemTextUTF8(inprogress, IDC_i5 , _SN(SInfo.stat_errors) );
        SetDlgItemTextUTF8(inprogress, IDC_i6 , _SN(SInfo.stat_written) );
        {
          char tempo[256];
          int pc=0;
          if (SInfo.stat_written)
            pc=(int)((SInfo.stat_updated*100)/(SInfo.stat_written));
          if (pc)
            sprintf(tempo,"%d (%d%%)",SInfo.stat_updated,pc);
          else
            sprintf(tempo,"%d",SInfo.stat_updated);
          SetDlgItemTextUTF8(inprogress, IDC_i7 , tempo );
        }
        
        /*if (!parsing)*/
        {
          {
            int i;
            for(i=0;i<NStatsBuffer;i++) {
              if (StatsBuffer[i].sizetot>0) {
                TStamp d = ((TStamp) StatsBuffer[i].size * 1000);
                d = d / ((TStamp) StatsBuffer[i].sizetot);
                StatsBuffer[i].offset = (int) d;
              } else
                StatsBuffer[i].offset = 0;
            }
          }
          
          if (!parsing)
            inprogress->m_sl0.SetRange(0,1000);
          inprogress->m_sl1.SetRange(0,1000);
          inprogress->m_sl2.SetRange(0,1000);
          inprogress->m_sl3.SetRange(0,1000);
          inprogress->m_sl4.SetRange(0,1000);
          inprogress->m_sl5.SetRange(0,1000);
          inprogress->m_sl6.SetRange(0,1000);
          inprogress->m_sl7.SetRange(0,1000);
          inprogress->m_sl8.SetRange(0,1000);
          inprogress->m_sl9.SetRange(0,1000);
          inprogress->m_sl10.SetRange(0,1000);
          inprogress->m_sl11.SetRange(0,1000);
          inprogress->m_sl12.SetRange(0,1000);
          inprogress->m_sl13.SetRange(0,1000);
          
          if (!parsing)
            inprogress->m_sl0.SetPos(StatsBuffer[0].offset);
          inprogress->m_sl1.SetPos(StatsBuffer[1].offset);
          inprogress->m_sl2.SetPos(StatsBuffer[2].offset);
          inprogress->m_sl3.SetPos(StatsBuffer[3].offset);
          inprogress->m_sl4.SetPos(StatsBuffer[4].offset);
          inprogress->m_sl5.SetPos(StatsBuffer[5].offset);
          inprogress->m_sl6.SetPos(StatsBuffer[6].offset);
          inprogress->m_sl7.SetPos(StatsBuffer[7].offset);
          inprogress->m_sl8.SetPos(StatsBuffer[8].offset);
          inprogress->m_sl9.SetPos(StatsBuffer[9].offset);
          inprogress->m_sl10.SetPos(StatsBuffer[10].offset);
          inprogress->m_sl11.SetPos(StatsBuffer[11].offset);
          inprogress->m_sl12.SetPos(StatsBuffer[12].offset);
          inprogress->m_sl13.SetPos(StatsBuffer[13].offset);
          
          // redraw en boucle
          {
            int i=0;
            if (parsing)
              i++;
            for( ; i<NStatsBuffer;i++) {
              CString st;
              st = StatsBuffer[i].etat;
              st.Replace("&", "&&");
              SetWindowTextCP(inprogress->element[0][i], st);
              st = StatsBuffer[i].nom;
              st.Replace("&", "&&");
              SetWindowTextUTF8(inprogress->element[1][i], st);
              st = StatsBuffer[i].fichier;
              st.Replace("&", "&&");
              SetWindowTextUTF8(inprogress->element[4][i], st);
              
              if ((strlen(StatsBuffer[i].etat)==0) != StatsBuffer[i].actived) {
                StatsBuffer[i].actived=!StatsBuffer[i].actived;
                if (!StatsBuffer[i].actived)
                  inprogress->element[3][i]->ModifyStyle(WS_DISABLED,0);
                else
                  inprogress->element[3][i]->ModifyStyle(0,WS_DISABLED);
                inprogress->element[3][i]->RedrawWindow();
              }
            }
          }
          //
        }
        /* else*/
        if (parsing) {  // parsing
          //
          inprogress->m_sl0.SetRange(0,100);
          inprogress->m_sl0.SetPos(parsing);
          SetWindowTextCP(inprogress->element[0][0], LANG(LANG_F14 /*"scanning","parcours"*/));
          SetWindowTextUTF8(inprogress->element[1][0], StatsBuffer[0].nom);
          SetWindowTextCP(inprogress->element[4][0], "");
          //inprogress->element[0][1]->SetWindowTextCP(this, );
        }
        PaintDrawnRows(inprogress->m_drawn, StatsBuffer, NStatsBuffer, parsing != 0);
        
      }
      {
        static char last_info[256]="";
        char info[256];
        if ((SInfo.stat_nsocket==-1)) {
#if USE_RAS
          if (!has_started)
#endif
            SetDlgItemTextCP(inprogress, IDC_nm0,LANG(LANG_F15 /*"Waiting for specific hour to start","Attente de l'heure programmée pour démarrer"*/));
#if USE_RAS
          else
            SetDlgItemTextCP(inprogress, IDC_nm0,LANG(LANG_F16 /*"Connecting to provider","Connexion au provider"*/));
#endif
          inprogress->m_sl0.SetRange(0,SInfo.ft);
          inprogress->m_sl0.SetPos(SInfo.ft-SInfo.stat_time);  // temps restant
          // SetDlgItemTextCP(inprogress, IDC_nm1,_SN(ft));
          if (icn && (!this_CSplitterFrame->iconifie)) {  // minimisée mais pas en icone
            sprintf(info,"[%d s]",SInfo.stat_time);
          } else {
            sprintf(info,LANG(LANG_F17 /*"Mirror waiting [%d seconds]","Miroir en attente [%d secondes]"*/),SInfo.stat_time);
          }
        } else {
          if (icn) {  // minimisée
            sprintf(info,"[%s]",(LPCTSTR)lnk);
          } else {
            char byteb[256];
            sprintf(byteb, LLintP, SInfo.stat_bytes);
            sprintf(info,LANG(LANG_F18),(LPCTSTR)lnk,byteb);
          }
        }
        if (strcmp(info,last_info)) {       /* a changé */
          strcpybuff(last_info,info);           /* recopier */
          if (this_CSplitterFrame->iconifie)  // minimisé icone
            this_CSplitterFrame->IconChange(last_info);
          else
            SetWindowTextCP(GetMainWindow(), last_info);
        }
      }  
      
      //inprogress->UpdateWindow();
    } else {
    }
  }
  // WHTT_UNLOCK();
  return 1;
}

/* The question comes off the wire, so clip it rather than let strcpybuff abort. */
static void wiz_setquestion(const char* question) {
  WIZ_question[0] = '\0';
  strlncatbuff(WIZ_question, question, sizeof(WIZ_question), sizeof(WIZ_question) - 1);
  WIZ_reponse[0] = '\0';
}


const char* __cdecl httrackengine_query2(t_hts_callbackarg *carg, httrackp *opt, const char* question) {
  wiz_setquestion(question);
  // AfxGetMainWnd()
  CWnd* wnd = GetMainWindow();
  if (wnd) {
    wnd->SendMessage(WM_COMMAND,wm_WizRequest2,0);
  }
  return WIZ_reponse;
}

const char* __cdecl httrackengine_query3(t_hts_callbackarg *carg, httrackp *opt, const char* question) {
  wiz_setquestion(question);
  CWnd* wnd = GetMainWindow();
  if (wnd) {
    wnd->SendMessage(WM_COMMAND,wm_WizRequest3,0);
  }
  return WIZ_reponse;
}

void __cdecl httrackengine_pause(t_hts_callbackarg *carg, httrackp *opt, const char* lockfile) {
  ATLTRACE(__FUNCTION__ " : pause\r\n");
  AfxMessageBox("Engine paused.. click OK to continue!",MB_OK);
  remove(lockfile);
}

// modif RX 10/10/98 pour gestion des , et des tabs
static void StripControls(char* chaine)
{
  for(int i=0 ; chaine[i] != '\0' ; i++)
  {
    if(chaine[i]=='\n' || chaine[i]==13 || chaine[i]==9) {
      chaine[i]=' ';
    }
  }
}

// The engine reads char* as UTF-8 on Windows; MFC hands us the ANSI codepage. Contract in Shell.h.
char *strdupt_utf8(const char *const s) {
  // Delegate to the engine's own converter (htscharset.c) instead of repeating the
  // CP_ACP -> UTF-8 dance. GetACP() there matches CP_ACP here. Never returns NULL, so an
  // argv[] entry is always non-NULL and freet()-able (same libc heap under /MD).
  char *const utf8 = hts_convertStringSystemToUTF8(s, strlen(s));
  return utf8 != NULL ? utf8 : strdupt(s);
}

// The other direction, for the ANSI-only Win32 calls left in this MBCS build.
// Contract in Shell.h.
void CopyTextUTF8ToCP(LPSTR dest, int destSize, LPCSTR lpString) {
  if (destSize <= 0)
    return;
  // freet() nulls its argument, so not const.
  char *cp = hts_convertStringUTF8ToSystem(lpString, strlen(lpString));
  // On failure the raw bytes beat showing nothing at all.
  lstrcpynA(dest, cp != NULL ? cp : lpString, destSize);
  freet(cp);
}

// Contract in Shell.h.
BOOL CopyTextWideToCPExact(LPSTR dest, int destSize, LPCWSTR wide) {
  // A best-fit substitute leaves lpUsedDefaultChar clear, so without WC_NO_BEST_FIT_CHARS an
  // approximation comes back and reads as held. CP_UTF8 rejects both that flag and the pointer.
  const BOOL utf8 = GetACP() == CP_UTF8;
  BOOL lost = FALSE;
  int n;

  if (destSize <= 0)
    return FALSE;
  n = WideCharToMultiByte(CP_ACP, utf8 ? 0 : WC_NO_BEST_FIT_CHARS, wide, -1, dest, destSize,
                          NULL, utf8 ? NULL : &lost);
  if (n <= 0)
    dest[0] = '\0';
  return n > 0 && !lost;
}

bool ShellOpen(LPCSTR file, int nShowCmd) {
  return (INT_PTR) ShellExecute(NULL, "open", file, NULL, NULL, nShowCmd) > 32;
}

#if SHELL_MULTITHREAD

// EXCEPTION_CONTINUE_EXECUTION would restart the faulting instruction forever; unwind to the -100 path instead.
static int __cdecl ExcFilter_(DWORD dwExceptCode, PEXCEPTION_POINTERS pExceptPtrs) {
  switch(dwExceptCode) {
    case EXCEPTION_STACK_OVERFLOW:
      // Symbol-walking here would re-fault on the exhausted stack; just unwind to -100.
      return EXCEPTION_EXECUTE_HANDLER;
    case EXCEPTION_ACCESS_VIOLATION:
    case EXCEPTION_ARRAY_BOUNDS_EXCEEDED:
    case EXCEPTION_DATATYPE_MISALIGNMENT:
    case EXCEPTION_ILLEGAL_INSTRUCTION:
    case EXCEPTION_IN_PAGE_ERROR:
    case EXCEPTION_INT_DIVIDE_BY_ZERO:
    case EXCEPTION_PRIV_INSTRUCTION:
      // Handling it here bypasses the top-level filter, so report before the unwind.
      CrashReportLogException("Engine thread crashed");
      return EXCEPTION_EXECUTE_HANDLER;
    default:
      return EXCEPTION_CONTINUE_SEARCH;
  }
}

/* Shared by the engine thread and by lance() when that thread never starts. */
static void freeEngineArgv(char** argv) {
  if (argv != NULL) {
    for(int i = 0 ; argv[i] != NULL ; i++) {
      freet(argv[i]);
      argv[i] = NULL;
    }
    freet(argv);
  }
}

// see Shell.h
void WhttChainCallbacks(httrackp *opt, LONG gen) {
  void *const mirror = (void *) (INT_PTR) gen;

  CHAIN_FUNCTION(opt, init, httrackengine_init, NULL);
  CHAIN_FUNCTION(opt, uninit, httrackengine_uninit, mirror);
  CHAIN_FUNCTION(opt, start, httrackengine_start, NULL);
  CHAIN_FUNCTION(opt, end, httrackengine_end, mirror);
  CHAIN_FUNCTION(opt, chopt, httrackengine_chopt, NULL);
  CHAIN_FUNCTION(opt, preprocess, httrackengine_htmlpreprocess, NULL);
  CHAIN_FUNCTION(opt, postprocess, httrackengine_htmlpostprocess, NULL);
  CHAIN_FUNCTION(opt, check_html, httrackengine_htmlcheck, NULL);
  CHAIN_FUNCTION(opt, query2, httrackengine_query2, NULL);
  CHAIN_FUNCTION(opt, query3, httrackengine_query3, NULL);
  CHAIN_FUNCTION(opt, loop, httrackengine_loop, mirror);
  CHAIN_FUNCTION(opt, check_link, httrackengine_check, NULL);
  CHAIN_FUNCTION(opt, check_mime, httrackengine_check_mime, NULL);
  CHAIN_FUNCTION(opt, pause, httrackengine_pause, NULL);
  /* An older engine lacks the hook's bundle fields, the live reload or the merge. */
  if (hts_has_feature("challenge-hook") && hts_has_feature("live-login") &&
      hts_has_feature("bundle-login") && hts_has_feature("challenge-target"))
    CHAIN_FUNCTION(opt, challenge, httrackengine_challenge, mirror);
  CHAIN_FUNCTION(opt, filesave, httrackengine_filesave, NULL);
  CHAIN_FUNCTION(opt, filesave2, httrackengine_filesave2, NULL);
  CHAIN_FUNCTION(opt, linkfailed, httrackengine_linkfailed, mirror);
}

void __cdecl RunBackRobot(void* al_p) {
  int argc;
  char** argv;
  HANDLE resultsReady;
  LONG gen;
  httrackp *volatile opt = NULL;   /* read after __except */
  volatile int result = 0;         /* read after __except */

  /* Both spins are bounded only by 'termine', which no writer sets this early: keep the operator honest. */
  while ((!inprogress) && (!termine)) Sleep(10);
  if (inprogress) {
    while ((!inprogress->m_hWnd) && (!termine)) Sleep(10);   // attendre formulaire
  }
    //Sleep(100);
    
    Robot_params* al=(Robot_params*) al_p;
    argc = al->argc;
    argv = al->argv;
    resultsReady = al->resultsReady;
    gen = al->generation;
    /* launch the engine */
    hts_init();
#ifndef _DEBUG
    __try
#endif
		{
      /* The new window already takes clicks, so free, clear and create must be one step.
         This thread is the only writer, so the reads below need no guard. */
      WhttOptRecreate(WHTT_OPT_STOP_WAIT_MS, gen);
      opt = global_opt;
      assert(opt->size_httrackp >= sizeof(httrackp));

      WhttChainCallbacks(opt, gen);
      WhttOptSetMainStarted();
      
			result = hts_main2(argc, argv, opt);
    }
#ifndef _DEBUG
    __except(ExcFilter_(GetExceptionCode(), GetExceptionInformation()))
    {
      result = -100;
    }
#endif
    /* It changes nothing once a later mirror has begun. */
    WhttMirrorEnd(gen, result);
    /* A crash never marks the mirror ended, so the next free must not wait for it. */
    if (opt != NULL && result == -100)
      WhttOptAbandon(opt);
    /* Last use of opt and of engine state: the next mirror may free opt once this is raised. */
    SetEvent(resultsReady);

    freeEngineArgv(argv);
}
#endif

// modifs RX 10/10/98: gestion des ,
CString change(char* chaine,char c) {
  int comma=1; int first=1;
  CString chaine1;
  for(int i=0;i < (int) strlen(chaine);i++) {
    switch(chaine[i]) {
    case 10: case 13: case 9: case ' ': case ',':
      comma=1; 
      break;
    default:
      if (comma) {
        if (!first) chaine1 +=' ';
        else first=0; 
        chaine1  +=c; 
        comma=0;
      }
      chaine1 += chaine[i]; 
      break;
    }
  }
  return chaine1;
}

// TRUE if the engine would take RULE, asked about the bytes hts_setfilters() will
// measure rather than the ANSI ones MFC holds.
static BOOL scanRuleOk(const CString &rule) {
  char *utf8 = strdupt_utf8(rule);   // freet() nulls it, so not const
  const BOOL ok = hts_filter_rule_ok(utf8) ? TRUE : FALSE;

  freet(utf8);
  return ok;
}

// see Shell.h
CString liveScanRuleRefusal(const CString &opened, const CString &edited,
                            BOOL liveEdit) {
  CSimpleArray<CString> rules;

  // an untouched box is never sent, so a rule the mirror started with is not
  // this edit's to judge
  if (!liveEdit || edited == opened)
    return CString();
  // the engine refuses the whole list over one bad rule, so every rule must pass
  splitTokensInArray(rules, edited);
  for(int i = 0 ; i < rules.GetSize() ; i++) {
    if (!scanRuleOk(rules[i]))
      return CString(LANG(LANG_LIVERULESBAD)) + "\r\n" + rules[i];
  }
  return CString();
}

// see Shell.h
BOOL setLiveScanRules(httrackp *opt, const CString &edited) {
  CSimpleArray<CString> rules;
  char **list;                          // freet() nulls what it frees, so not const
  BOOL taken;
  int i;

  splitTokensInArray(rules, edited);
  if ((list = (char **) calloct(rules.GetSize() + 1, sizeof(*list))) == NULL)
    return FALSE;
  taken = TRUE;
  for(i = 0 ; i < rules.GetSize() ; i++) {
    // the engine reads to the first NULL, so a short list would replace the rules with
    // its own prefix and report success
    if ((list[i] = strdupt_utf8(rules[i])) == NULL)   // the bytes argv would have carried
      taken = FALSE;
  }
  if (taken)
    taken = hts_setfilters(opt, list) ? TRUE : FALSE;
  for(i = 0 ; i < rules.GetSize() ; i++)
    freet(list[i]);
  freet(list);
  return taken;
}

// TRUE if RULE is a well-formed "[scheme://]alias[,...]=[scheme://]host".
static BOOL isHostAliasRule(const CString &rule) {
  // ask the engine about the very bytes argv will carry, not the ANSI ones MFC holds
  char *utf8 = strdupt_utf8(rule);   // freet() nulls it, so not const
  const BOOL ok = hts_host_alias_rule_ok(utf8) ? TRUE : FALSE;

  freet(utf8);
  return ok;
}

// see Shell.h
BOOL isHostAliasArgument(const CString &rule) {
  // --host-alias takes an alias starting with a dash, so no dash test here (engine #1179)
  return isHostAliasRule(rule) && fitsEngineArgument(rule, HTS_URLMAXSIZE);
}

// see Shell.h
CString refusedHostAliasRules(const CString &field) {
  CStringArray rules;
  CString refused;

  splitRulesInArray(rules, field);
  for(INT_PTR i = 0 ; i < rules.GetSize() ; i++) {
    if (!isHostAliasArgument(rules[i])) {
      if (!refused.IsEmpty())
        refused += "\r\n";
      refused += rules[i];
    }
  }
  return refused;
}

// see Shell.h
BOOL waitForEngineResults(HANDLE ready, const volatile int* endCalled, DWORD timeoutMs) {
  if (ready == NULL) {
    while (!*endCalled)     // no event to wait on, so fall back to the callback
      Sleep(100);
    return FALSE;
  }
  /* The engine can also return without the callback, on an error, so watch both. */
  while (!*endCalled) {
    if (WaitForSingleObject(ready, 100) == WAIT_OBJECT_0)
      return TRUE;
  }
  return WaitForSingleObject(ready, timeoutMs) == WAIT_OBJECT_0;
}

// see Shell.h
BOOL isMirrorCutShort(hts_tristate completed) {
  /* HTS_DEFAULT is -1, so only an explicit HTS_FALSE means the mirror was cut short. */
  return completed == HTS_FALSE;
}

// see Shell.h
WhttEndPanel WhttEndPanelFor(int result, hts_tristate completed) {
  if (result == HTTRACK_NO_RESULT)
    return WHTT_END_NO_RESULT;
  if (result != 0)
    return WHTT_END_ERROR;
  return isMirrorCutShort(completed) ? WHTT_END_STOPPED : WHTT_END_FINISHED;
}

/* The GUI's fsize() reads a missing file as (size_t) -1, so test fexist() first. */
BOOL WhttFileHasData(const char *path) {
  return fexist(path) && fsize(path) > 0;
}

// see Shell.h
void WhttEndTitleFor(WhttEndPanel panel, const char *body, char *dest, size_t size) {
  if (size == 0)
    return;
  if (panel == WHTT_END_FINISHED)
    dest[0] = '\0';
  else
    firstLineOf(body, dest, size);
}

// see Shell.h
void firstLineOf(const char *msg, char *dest, size_t size) {
  size_t n = 0;

  if (size == 0)
    return;
  while (n + 1 < size && msg[n] != '\0' && msg[n] != '\n' && msg[n] != '\r')
    n++;
  memcpy(dest, msg, n);
  dest[n] = '\0';
}

// see Shell.h
const httrackp* WhttEngineDefaults() {
  static httrackp *const defaults = hts_create_opt();

  assert(defaults->size_httrackp >= sizeof(httrackp));
  return defaults;
}

// see Shell.h
CStringW WhttFormatDefaultCue(double value) {
  CStringW text;

  /* A whole number is written in full, because %g turns one past six digits into
     exponent form, and a fraction keeps float precision to hide conversion noise. */
  if (value >= INT_MIN && value <= INT_MAX && value == (double) (int) value)
    text.Format(L"%d", (int) value);
  else
    text.Format(L"%.7g", value);
  return text;
}

// see Shell.h
BOOL SetDlgItemDefaultCue(CWnd *wnd, int nIDDlgItem, double value) {
  HWND item = ::GetDlgItem(wnd->m_hWnd, nIDDlgItem);
  char className[16] = "";
  COMBOBOXINFO combo = { sizeof(combo) };

  if (item == NULL)
    return FALSE;
  /* Through the edit box the combo owns, because only EM_SETCUEBANNER can keep the cue
     while the field has focus, and each page opens with its first field focused. */
  if (::GetClassName(item, className, (int) _countof(className)) > 0
      && _stricmp(className, "ComboBox") == 0) {
    if (!::GetComboBoxInfo(item, &combo))
      return FALSE;
    item = combo.hwndItem;
  }
  /* EM_SETCUEBANNER takes a wide string even in this MBCS build, and passes it through
     untranslated because it sits above WM_USER. */
  return (BOOL) ::SendMessageW(item, EM_SETCUEBANNER, TRUE,
                               (LPARAM) (LPCWSTR) WhttFormatDefaultCue(value));
}

// see Shell.h
BOOL WhttCleanUrlsBlocked(const CString &structureFlag, BOOL shortNames) {
  return isCleanUrlsBlocked(structureFlag, shortNames, maintab->m_option9.m_singlefile,
                            maintab->m_option9.m_index_mail,
                            maintab->m_option3.m_typecheck == TYPECHECK_NO);
}

// see Shell.h
BOOL isBuildStringArgument(const CString &value) {
  return isOptionValue("-N", value, BUILDSTRING_MAXSIZE);
}

// see Shell.h
enum BuildStructure buildOptionsForStructure(int structure, const CString &userdef,
                                             CString &flag, CString &format) {
  // The index into this array IS IDC_build's item order: reorder one, reorder both, or
  // every saved project changes structure. The row past them takes a format.
  static const char *const flags[] = {
    "N0", "N1", "N2", "N3", "N4", "N5", "N100",
    "N101", "N102", "N103", "N104", "N105", "N99", "N199"
  };
  static_assert(sizeof(flags) / sizeof(flags[0]) == BUILD_STRUCTURE_USERDEF,
                "the user-defined row must sit right past the fixed structures");

  flag = "";
  format = "";
  if (structure >= 0 && structure < BUILD_STRUCTURE_USERDEF) {
    flag = flags[structure];
    return BuildStructureFixed;
  }
  if (structure == BUILD_STRUCTURE_USERDEF) {
    if (!isBuildStringArgument(userdef))
      return BuildStructureBadTemplate;
    format = userdef;
    return BuildStructureUserDefined;
  }
  return BuildStructureNoSuchRow;
}

// see Shell.h
void addBuildOption(CSimpleArray<CString> &args, CString &single, const CShellOptions &opt) {
  single += opt.build;
  if (!opt.buildstring.IsEmpty()) {   // the engine matches "-N" exactly, format in the next token
    args.Add("-N");
    args.Add(opt.buildstring);
  }
}

void addGatedOptions(CSimpleArray<CString> &args, const CShellOptions &opt) {
  // WARC: emit --warc as its own token, not in the compacted -%... string, whose
  // trailing flag would collide with the engine's %r siblings (%rf/%rs/...).
  if (opt.warc.GetLength() != 0) {
    args.Add("--warc");
    // child boxes of the WARC one: the parent box is the user's on/off for the group
    if (opt.warccdx.GetLength() != 0) {
      args.Add("--warc-cdx");
    }
    if (opt.wacz.GetLength() != 0) {
      args.Add("--wacz");
    }
    CString warcmaxsize = opt.warcmaxsize;
    warcmaxsize.Trim();
    if (isWarcMaxSizeArgument(warcmaxsize)) {
      args.Add("--warc-max-size");
      args.Add(warcmaxsize);
    }
  }

  // Long forms, own tokens: same reason as --warc above.
  if (opt.sitemap.GetLength() != 0) {
    CString sitemapurl = opt.sitemapurl;
    sitemapurl.Trim();
    // an address given here replaces the robots.txt then /sitemap.xml probe
    if (isEngineArgument(sitemapurl, HTS_URLMAXSIZE)) {
      args.Add("--sitemap-url");
      args.Add(sitemapurl);
    } else {
      args.Add("--sitemap");
    }
  }

  if (opt.singlefile.GetLength() != 0) {
    args.Add("--single-file");
    CString singlefilemax = opt.singlefilemax;
    singlefilemax.Trim();
    // the cap implies --single-file, so it must not leak out on its own
    if (isSingleFileMaxArgument(singlefilemax)) {
      args.Add("--single-file-max-size");
      args.Add(singlefilemax);
    }
  }

  // single-file wins, because the engine refuses the whole mirror given both
  if (opt.index_mail.GetLength() != 0 && opt.singlefile.GetLength() == 0) {
    args.Add("-%M");
  }
}

// Lancement
void lance(LONG gen) {
  char **argv;
  int argvAlloc = 1024;
  int argc=1;
  int g=0;
  int i =0;
	char catbuff[CATBUFF_SIZE], catbuff2[CATBUFF_SIZE];

  CSimpleArray<CString> args;
  CString single;

  if (fp_debug) {
    fprintf(fp_debug,"Building command line\r\n");
    fflush(fp_debug);
  }


  // Single command (compacted)
  single = "-";
  args.Add("--dummy");   // room for single command flags
  if (ShellOptions->choixdeb[0]!='W')
    single += "q";         // quiet
  
  if (ShellOptions->choixdeb[0]=='/')
    single += "i";
  else if (ShellOptions->choixdeb[0]!='!')
    single += ShellOptions->choixdeb;

  // option de profondeur
  if(strcmp(ShellOptions->depth,"")!=0) { 
    single += "r";
    single += ShellOptions->depth;
  }
  if(strcmp(ShellOptions->extdepth,"")!=0) { 
    single += "%e";
    single += ShellOptions->extdepth;
  }
  single += ShellOptions->cache;
  single += ShellOptions->norecatch;
  single += ShellOptions->testall;
  single += ShellOptions->parseall;
  single += ShellOptions->link;
  single += ShellOptions->external;
  single += ShellOptions->nopurge;
  single += ShellOptions->hidepwd;
  single += ShellOptions->hidequery;
  single += ShellOptions->robots;
  single += ShellOptions->cookies;
  single += ShellOptions->checktype;
  single += ShellOptions->parsejava;
  single += ShellOptions->Cache2;
  single += ShellOptions->logtype;
  single += ShellOptions->http10;
  single += ShellOptions->toler;
  single += ShellOptions->updhack;
  single += ShellOptions->urlhack;
  
  // si get, ne pas faire
  if (strcmp(ShellOptions->choixdeb,"g")!=0) {
    addBuildOption(args, single, *ShellOptions);
  }
  single += ShellOptions->dos;
  single += ShellOptions->index;
  single += ShellOptions->index2;
  single += ShellOptions->htmlfirst;
  single += ShellOptions->filtre;
  single += ShellOptions->max;
  single += ShellOptions->frag;
  single += ShellOptions->maxfile;
  single += ShellOptions->conn;
  single += ShellOptions->time;
  single += ShellOptions->rate;
  single += ShellOptions->retry;
  single += ShellOptions->hostquit;
  single += ShellOptions->ka;
  single += ShellOptions->log;
  single += ShellOptions->errpage;
  //-->
  single += ShellOptions->waittime;
  single += ShellOptions->maxtime;
  single += ShellOptions->maxrate;
  single += ShellOptions->maxconn;
  single += ShellOptions->maxlinks;
  single += ShellOptions->proxyftp;  
  single += "#f";  // flush

  addGatedOptions(args, *ShellOptions);

  if (ShellOptions->changes.GetLength() != 0) {
    args.Add("--changes");
  }
  if (ShellOptions->cleanurls.GetLength() != 0) {
    args.Add("--clean-urls");
  }
  if (ShellOptions->keepext.GetLength() != 0) {
    args.Add("-%t");
  }
  if (ShellOptions->manifest.GetLength() != 0) {
    args.Add("--manifest");
  }
  if (ShellOptions->events.GetLength() != 0) {
    args.Add("--events");
  }
  if (ShellOptions->typecheck.GetLength() != 0) {
    args.Add(ShellOptions->typecheck);
  }

  if (ShellOptions->user.GetLength() != 0) {
    args.Add("-F");
    args.Add(ShellOptions->user);
  }

  if (ShellOptions->footer.GetLength() != 0) {
    args.Add("-%F");
    args.Add(ShellOptions->footer);
  }

  if (ShellOptions->accept_language.GetLength() != 0) {
    args.Add("-%l");
    args.Add(ShellOptions->accept_language);
  }

  if (ShellOptions->default_referer.GetLength() != 0) {
    args.Add("-%R");
    args.Add(ShellOptions->default_referer);
  }

  /* One --accept per filled row. The engine reads the word before the first '=' as a
     kind, so the default row sends its value alone. */
  {
    static const char *const kinds[] = { ACCEPT_ROWS(ACCEPT_ROW_KIND) };

    for(int row=0 ; row<ACCEPT_ROW_COUNT ; row++) {
      if (ShellOptions->accept[row].GetLength() != 0) {
        args.Add("--accept");
        if (kinds[row] != NULL)
          args.Add(CString(kinds[row]) + "=" + ShellOptions->accept[row]);
        else
          args.Add(ShellOptions->accept[row]);
      }
    }
  }

  // Explode \n in other_headers
  if (ShellOptions->other_headers.GetLength() != 0) {
    splitLinesInArray(args, ShellOptions->other_headers, "-%X");
  }

  if ((int)ShellOptions->proxy.GetLength()>0) {
    args.Add("-P");
    args.Add(ShellOptions->proxyscheme + ShellOptions->proxy + ":" + ShellOptions->port);
  }

  // preload cookies from the project's own copy of the file the user chose, not theirs
  if (ShellOptions->cookiesfile.GetLength() != 0) {
    args.Add("--cookies-file");
    args.Add(ShellOptions->cookiesfile);
  }

  // random pause between files, MIN[:MAX] seconds (--pause)
  if (ShellOptions->pausefiles.GetLength() != 0) {
    args.Add("--pause");
    args.Add(ShellOptions->pausefiles);
  }

  // longest Retry-After delay the engine will obey, seconds (--max-retry-after)
  {
    CString maxretryafter = ShellOptions->maxretryafter;

    maxretryafter.Trim();
    if (isMaxRetryAfterArgument(maxretryafter)) {
      args.Add("--max-retry-after");
      args.Add(maxretryafter);
    }
  }

  // URL-hack opt-outs (only meaningful with -%u url hacks on)
  if (ShellOptions->keepwww.GetLength() != 0)        args.Add(ShellOptions->keepwww);
  if (ShellOptions->keepslashes.GetLength() != 0)    args.Add(ShellOptions->keepslashes);
  if (ShellOptions->keepqueryorder.GetLength() != 0) args.Add(ShellOptions->keepqueryorder);

  // drop selected query keys from the dedup naming (--strip-query)
  if (ShellOptions->stripquery.GetLength() != 0) {
    args.Add("--strip-query");
    args.Add(ShellOptions->stripquery);
  }

  // fold a site's other hostnames onto one: one --host-alias per rule, accumulated
  if (ShellOptions->hostalias.GetLength() != 0) {
    CStringArray rules;
    splitRulesInArray(rules, ShellOptions->hostalias);
    for(INT_PTR i = 0 ; i < rules.GetSize() ; i++) {
      if (isHostAliasArgument(rules[i])) {
        args.Add("--host-alias");
        args.Add(rules[i]);
      }
    }
  }
  
  // mode spider, mettre après options
  if (ShellOptions->choixdeb[0]=='!') {
    args.Add("--testlinks");
  } else if (ShellOptions->choixdeb[0]=='Y') {
    args.Add("--mirrorlinks");
  }
  
  // URLs!!
  if (ShellOptions->url.GetLength() != 0) {
    splitTokensInArray(args, ShellOptions->url);
  }
  
  // file list
  if ((int) ShellOptions->filelist.GetLength()>0) {
    args.Add("-%L");
    args.Add(ShellOptions->filelist);
  }
  
  // chemins
  if(ShellOptions->path != "") {
    args.Add("-O1");
    args.Add(ShellOptions->path);
  }
  
  // buffer -> les + et -
  if(ShellOptions->buff_filtres.GetLength() != 0) {
    splitTokensInArray(args, ShellOptions->buff_filtres);
  }
  
  // --assume
  if (ShellOptions->buff_MIME.GetLength() != 0) {
    splitLinesInArray(args, ShellOptions->buff_MIME);
  }

  // initial flags
  args.SetAtIndex(0, single);
  
  // ---
  
  ShellOptions->LINE_back = "winhttrack ";

  // Split into argc/argv
  argvAlloc = 1 + args.GetSize() + 1;
  argv = (char**) malloct(argvAlloc * sizeof(char*));
  argv[0] = strdupt("winhttrack");
  for(int i = 0; i < args.GetSize(); i++) {
    argv[i + 1] = strdupt_utf8((const char*) args[i]);

    // Echoed in the dialog a failed mirror shows, so quote a token holding a space
    ShellOptions->LINE_back += ' ';
    const bool quote = args[i].FindOneOf(" \t") >= 0;
    if (quote) {
      ShellOptions->LINE_back += '"';
    }
    ShellOptions->LINE_back += args[i];
    if (quote) {
      ShellOptions->LINE_back += '"';
    }
  }
  argv[argc = args.GetSize() + 1] = NULL;

  //
  if (fp_debug) {
    fprintf(fp_debug,"Checking doit.log\r\n");
    fflush(fp_debug);
  }
  //
  // Ok, on lance!
  if(!termine) {
    int result=0;
    {
      char path_log[HTS_URLMAXSIZE*2];
      strcpybuff(path_log,CShellApp_app->end_path_complete);
      if (strlen(path_log)>0)
        if ((path_log[strlen(path_log)-1]!='/') && (path_log[strlen(path_log)-1]!='\\'))
          strcatbuff(path_log,"/");
        
        // on efface le doit.log, pour annuler les parametres anciens et en redéfinir de nouveaux
        // c'est ici une logique qui diffère de la version en ligne de commande
        if (fexist(fconcat(catbuff,sizeof(catbuff),path_log,"hts-cache/new.zip"))
          || fexist(fconcat(catbuff2,sizeof(catbuff2),path_log,"hts-cache/new.ndx"))
          ) {    // un cache est présent
          if (fexist(fconcat(catbuff,sizeof(catbuff),path_log,"hts-cache/doit.log")))
            remove(fconcat(catbuff,sizeof(catbuff),path_log,"hts-cache/doit.log"));
          FILE* fp=fopen(fconcat(catbuff,sizeof(catbuff),path_log,"hts-cache/doit.log"),"wb");
          if (fp) fclose(fp);
        }
        //}
    }
    
    
    // ---
    // LANCER LE MIROIR
    // ---
    //
    if (fp_debug) {
      fprintf(fp_debug,"Ready to call httrack engine, launching threads\r\n");
      fflush(fp_debug);
    }
    //
#if SHELL_MULTITHREAD
    Robot_params al;
    linkFailedReset();   // a given-up mirror's linkfailed is gated
    al.argc=argc;
    al.argv=argv;
    al.generation=gen;
    /* One per mirror, so a thread that outlived its bounded wait cannot raise the next
       mirror's event. */
    al.resultsReady = CreateEvent(NULL, TRUE, FALSE, NULL);
    if (hts_newthread_checked(RunBackRobot, (void*) &al) != 0) {
      /* Nothing would ever raise the wait below, so end the mirror here. */
      freeEngineArgv(argv);
      WHTT_LOCK();
      HTTRACK_result = HTTRACK_NO_THREAD;
      termine = 1;
      WHTT_UNLOCK();
      SetEvent(al.resultsReady);
    }
    
    //
    if (fp_debug) {
      fprintf(fp_debug,"Threads launched, displaying main dialog\r\n");
      fflush(fp_debug);
    }
    //
    /* 'termine' only says the engine reached its end-of-mirror callback, which it fires
       while still closing the cache and before it writes HTTRACK_result. Wait for the
       results, bounded so a wedged engine cannot strand the end panel (#173). */
    if (waitForEngineResults(al.resultsReady, &termine, ENGINE_RESULTS_TIMEOUT_MS)) {
      CloseHandle(al.resultsReady);    // the engine is gone, so nothing can raise it again
    } else if (fp_debug) {
      fprintf(fp_debug,"Engine gave no signal that its results were written\r\n");
      fflush(fp_debug);
    }
    WHTT_LOCK();
    shell_terminated=1;
    result=HTTRACK_result;
    termine=1;  
    WHTT_UNLOCK();
    //
    if (fp_debug) {
      fprintf(fp_debug,"Main dialog exited\r\n");
      fflush(fp_debug);
    }
    //
    
    // non multithread
#else
#error "Non supporté"
#endif

    /* Aborted mirror or finished? */
    {
      char path_log[HTS_URLMAXSIZE*2];
      strcpybuff(path_log,CShellApp_app->end_path_complete);
      if (strlen(path_log)>0)
        if ((path_log[strlen(path_log)-1]!='/') && (path_log[strlen(path_log)-1]!='\\'))
          strcatbuff(path_log,"/");
        if (soft_term_requested || termine_requested) {
          FILE* fp=fopen(fconcat(catbuff,sizeof(catbuff),path_log,"hts-cache/interrupted.lock"),"wb");
          if (fp)
            fclose(fp);
        } else
          remove(fconcat(catbuff,sizeof(catbuff),path_log,"hts-cache/interrupted.lock"));
    }
    
    //SetForegroundWindow();   // yop en premier plan!
    //
    if (fp_debug) {
      fprintf(fp_debug,"Displaying end dialog\r\n");
      fflush(fp_debug);
    }
    //
    /* New pannel */
    WhttEndPanel panel = WhttEndPanelFor(result, global_opt != NULL
                                         ? hts_mirror_completed(global_opt) : HTS_DEFAULT);
    if (panel == WHTT_END_NO_RESULT) {
      // English only, because the catalogs live in the engine tree.
      strcpybuff(end_mirror_msg, "WinHTTrack did not get the mirror's result in time. See the log file(s) to check what was saved.");
    } else if (panel == WHTT_END_ERROR) {      // erreur?
      strcpybuff(end_mirror_msg,LANG(LANG_F19 /*"A problem occured during the mirror\n  \"","Un problème est survenu pendant le miroir\n  \""*/));
      strcatbuff(end_mirror_msg,"\"");
      if (result == HTTRACK_NO_THREAD) {
        strcatbuff(end_mirror_msg, "The engine thread could not be started.");
      } else if (result != -100) {
        strcatbuff(end_mirror_msg,hts_errmsg(global_opt));
      } else {
				strcatbuff(end_mirror_msg, "The engine unexpectedly crashed.");
      }
      strcatbuff(end_mirror_msg,"\"");
      strcatbuff(end_mirror_msg,LANG(LANG_F20 /*"\" \nDuring:\n  ","\" \nDurant:\n  "*/));
      strcatbuff(end_mirror_msg,"\"");
      /* Debug-only echo of the command line, and the only unbounded source here: cap it. */
      strlncatbuff(end_mirror_msg,ShellOptions->LINE_back,sizeof(end_mirror_msg),2048);
      strcatbuff(end_mirror_msg,"\"");
      strcatbuff(end_mirror_msg,LANG(LANG_F21 /*"\nSee the log file if necessary.\n\nClick OK to quit WinHTTrack.\n\nThanks for using WinHTTrack!","\nVoir le fichier log au besoin\n\nCliquez sur OK pour quitter WinHTTrack\n\nMerci d'utiliser WinHTTrack."*/));
      //AfxMessageBox(s,MB_OK+MB_ICONINFORMATION);
    } else if (panel == WHTT_END_STOPPED) {
      strcpybuff(end_mirror_msg,LANG(LANG_F22s /*"Mirroring operation stopped before the end.\nThe files already downloaded are kept.\nSee log file(s) if necessary.\n\nThanks for using WinHTTrack!"*/));
    } else {
      strcpybuff(end_mirror_msg,LANG(LANG_F22 /*"The mirror is finished.\nClick OK to quit WinHTTrack.\nSee log file(s) if necessary to ensure that everything is OK.\n\nThanks for using WinHTTrack!","Le miroir est terminé\nCliquez sur OK pour quitter WinHTTrack\nVoir au besoin les fichiers d'audit pour vérifier que tout s'est bien passé\n\nMerci d'utiliser WinHTTrack!"*/));
      //AfxMessageBox("The mirror is finished.\nClic OK to quit WinHTTrack.\nSee log file(s) if necessary to ensure that everything is OK.\n\nThanks for using WinHTTrack!",MB_OK+MB_ICONINFORMATION);
      //        ShellExecute(0,"open",,"","",);
    }
    linkFailedAppend(end_mirror_msg, sizeof(end_mirror_msg));
#if USE_RAS
    // erreur ras
    if (connected == -1)
      if ((int) strlen(connected_err) > 0) {
        strcpybuff(end_mirror_msg,connected_err);
        panel = WHTT_END_ERROR;
      }
#endif
    WhttEndTitleFor(panel, end_mirror_msg, end_mirror_title, sizeof(end_mirror_title));
      {
        char pathlog[HTS_URLMAXSIZE*2];
        strcpybuff(pathlog,dialog0->GetPath());
        Ciplog form;
        if (strlen(pathlog)>0)
          if ((pathlog[strlen(pathlog)-1]!='/') && (pathlog[strlen(pathlog)-1]!='\\'))
            strcatbuff(pathlog,"/");
          // fichier log existe ou on est télécommandé par un !
          if (WhttFileHasData(fconcat(catbuff,sizeof(catbuff),pathlog,"hts-err.txt"))) {
            strcatbuff(end_mirror_msg,LANG(LANG_F23 /*"\n\nTip: Click [View log file] to see warning or error messages","\n\nConseil: [Voir fichiers log] pour voir les erreurs et messages"*/));
          }
      }
      //this_Cinfoend->m_infoend = msg;
      if (inprogress->m_hWnd != NULL) {
        inprogress->SendMessage(WM_USER + 4);      // avertir
      }
      if (fp_debug) {
        fprintf(fp_debug,"DoModal end dialog, waiting\r\n");
        fflush(fp_debug);
      }
      /*
      if (info.DoModal() == IDC_NewProject) {     // relancer programme!
      // copie de onnewproject() de wid1::
      CWinApp* pApp = AfxGetApp();
      CString name = pApp->m_pszHelpFilePath;
      name=name.Left(name.GetLength()-4);
      name += ".EXE";
      ShellExecute(NULL,"open",name,"","",SW_RESTORE);	
      }
      */
      if (fp_debug) {
        fprintf(fp_debug,"Final info OK, leaving..\r\n");
        fflush(fp_debug);
      }
  }
  else {
  }
}

// int LANG_T(int);
// char* LANG(char* english,char* francais);


/* interface lang - lang_string="stringlang0\nstringlang1\n..laststring"
   countComboEntries() in winprofile-bind.h counts what this puts in: keep both splits
   the same. */
void SetCombo(CWnd* _this,int id,const char* lang_string) {
  CComboBox* combo = (CComboBox*) _this->GetDlgItem(id);
  CString st=lang_string;
  st.TrimLeft(); st.TrimRight();
  if (combo) {
    st+="\n";         /* end */
    combo->ResetContent();
    while(st.GetLength()) {
      int pos=st.Find('\n');
      CString item=st.Left(pos);
      st=st.Mid(pos+1);
      item.TrimLeft(); item.TrimRight();
      if (item.GetLength())
        combo->AddString(item);
    }
  }
}


//
// Ecriture/Lecture profiles
/* Beside the exe, with a trailing backslash; empty if the path cannot be had. */
static CString WhttAppDir() {
  TCHAR path[MAX_PATH + 1];
  path[0] = '\0';
  if (GetModuleFileName(NULL, path, sizeof(path)/sizeof(TCHAR) - 1) == 0)
    return "";
  CString dir = path;
  const int pos = dir.ReverseFind('\\');
  if (pos < 0)
    return "";
  return dir.Left(pos + 1);
}

/* Resolved on the first call, which InitInstance makes before touching the profile.
   GetModuleFileName caps the directory at MAX_PATH, so the leaf always fits. */
static TCHAR WhttPortableIniPath[MAX_PATH + 16] = { 0 };
static int WhttPortableState = -1;   /* -1 undecided, 0 no, 1 yes */

BOOL WhttPortable() {
  if (WhttPortableState < 0) {
    const CString dir = WhttAppDir();
    const CString ini = dir + "WinHTTrack.ini";
    /* The file has to exist: creating it on demand would make every unpacked copy
       portable, including one unpacked over an installation. */
    WhttPortableState = (dir.GetLength() != 0
                         && GetFileAttributes(ini) != INVALID_FILE_ATTRIBUTES) ? 1 : 0;
    if (WhttPortableState)
      _tcscpy_s(WhttPortableIniPath, _countof(WhttPortableIniPath), ini);
  }
  return WhttPortableState != 0;
}

CString WhttPortableIni() {
  WhttPortable();
  return WhttPortableIniPath;
}

BOOL WhttPortableIniReadOnly() {
  if (!WhttPortable())
    return FALSE;
  /* A write-protected stick, or a copy unpacked under Program Files, fails at the
     handle rather than in the attributes. */
  const HANDLE h = CreateFile(WhttPortableIniPath, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                              NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
  if (h == INVALID_HANDLE_VALUE)
    return TRUE;
  CloseHandle(h);
  return FALSE;
}

static bool WhttIsDirectory(const char *path) {
  const DWORD attr = GetFileAttributes(path);
  return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

CString WhttDefaultBasePath() {
  if (WhttPortable()) {
    const CString dir = WhttAppDir();
    if (dir.GetLength() != 0)
      return dir + "Websites";
  }
  const CString old = LANG(LANG_S20);
  if (WhttIsDirectory(old))
    return old;   /* an earlier install's mirrors are there */
  char profile[MAX_PATH];
  /* A profile path outside the ANSI code page comes back with '?' and is no directory. */
  if (FAILED(SHGetFolderPathA(NULL, CSIDL_PROFILE, NULL, SHGFP_TYPE_CURRENT, profile))
      || !WhttIsDirectory(profile))
    return old;
  return profileBasePath(profile, old).c_str();
}

DWORD WhttOfnFlags() {
  return WhttPortable() ? OFN_DONTADDTORECENT : 0;
}

int MyWriteProfileInt(CString path,CString dummy,CString name,int value) {
  if (path.IsEmpty()) {
    CWinApp* pApp = AfxGetApp();
    pApp->WriteProfileInt(dummy,name,value);
  } else if (path=="<mem>") {       // buffer
    tmpm.setInt(name,value);
    return 0;
  } else if (path=="<tmp>") {       // fichier temporaire commun
    if (tmpf) {
      return MyWriteProfileIntFile(tmpf,dummy,name,value);
    }
  } else {
    FILE* fp = fopen(path,"ab");
    if (fp) {
      int r=MyWriteProfileIntFile(fp,dummy,name,value);
      /*
      fprintf(fp,"%s=%d\x0d\x0a",name,value);
      */
      fclose(fp);
      return r;
    }
  }
  return 0;
}
int MyWriteProfileString(CString path,CString dummy,CString name,CString value) {
  if (path.IsEmpty()) {
    CWinApp* pApp = AfxGetApp();
    pApp->WriteProfileString(dummy, name, profile_code(value.GetBuffer(0)));
  } else if (path=="<mem>") {       // buffer
    tmpm.setString(name,value);
    return 0;
  } else if (path=="<tmp>") {       // fichier temporaire commun
    if (tmpf) {
      return MyWriteProfileStringFile(tmpf,dummy,name,value);
    }
  } else {
    FILE* fp = fopen(path,"ab");
    if (fp) {
      int r=MyWriteProfileStringFile(fp,dummy,name,value);
      fclose(fp);
      return r;
    }
  }
  return 0;
}
//
// lecture
int MyGetProfileInt(CString path,CString dummy,CString name,int value) {
  if (path.IsEmpty()) {
    CWinApp* pApp = AfxGetApp();
    return pApp->GetProfileInt(dummy, name, value);
  } else if (path=="<mem>") {       // buffer
    return tmpm.getInt(name,value);
  } else if (path=="<tmp>") {       // fichier temporaire commun
    if (tmpf) {
      return MyGetProfileIntFile(tmpf,dummy,name,value);
    } else return value;
  } else {
    FILE* fp = fopen(path,"rb");
    if (fp) {
      int r=MyGetProfileIntFile(fp,dummy,name,value);
      fclose(fp);
      return r;
    } else return value;
  }
}
CString MyGetProfileString(CString path,CString dummy,CString name,CString value) {
  if (path.IsEmpty()) {
    CWinApp* pApp = AfxGetApp();
    return profile_decode(pApp->GetProfileString(dummy, name, profile_code(value.GetBuffer(0)).GetBuffer(0)).GetBuffer(0));
  } else if (path=="<mem>") {       // buffer
    return tmpm.getString(name,value);
  } else if (path=="<tmp>") {       // fichier temporaire commun
    if (tmpf) {
      return MyGetProfileStringFile(tmpf,dummy,name,value);
    } else return value;
  } else {
    FILE* fp = fopen(path,"rb");
    if (fp) {
      CString st=MyGetProfileStringFile(fp,dummy,name,value);
      fclose(fp);
      return st;
    } else return value;
  }
}

//
// Get_profile et Write_profile eux mêmes
//
// path="" -> écrire dans la base (default)
// path="<tmp>" -> écrire dans le fichier tempo commun
// path="<mem>" -> écrire dans le buffer tempo commun
// path="<null>" -> lire default (illégal en écriture)
void Write_profile(CString path,int load_path) {
  CWaitCursor wait;
  CString strSection       = "OptionsValues";
  CString st;
  int n;
  
  // Fichier tempo ou fichier?
  if (path=="<tmp>") {     // fichier temporaire
    if (tmpf)
      fclose(tmpf);
    tmpf=tmpfile();
    if (!tmpf)
      return;
  } else if (path=="<mem>") {     // buffer temporaire
    tmpm.deleteAll();
  } else if (!(path.IsEmpty())) {
    FILE *fp=fopen(path,"wb");
    if (fp) 
      fclose(fp);
  }
  
  /* Format stamp for the other front end: our rewrite drops any key we do not
     write ourselves. Nothing here reads it back. */
  MyWriteProfileInt(path,strSection, "ProfileFormat", 1);

  /* The members are what gets written, so refresh them from the controls whenever the
     sheet is up. */
  if (maintab->m_hWnd != NULL)
    maintab->UpdateFromControls();
  /* The keys the binding list cannot carry, for the reasons winprofile-bind.h gives. */
  MyWriteProfileInt(path,strSection, "Dos",
    ((maintab->m_option2.m_dos)?1:0)
    +
    (((maintab->m_option2.m_iso9660)?1:0)<<1)
    );
  MyWriteProfileString(path,strSection, "Category", this_CSplitterFrame->GetCurrentCategory());
  MyWriteProfileString(path,strSection, "UserID",maintab->m_option6.m_user);
  MyWriteProfileString(path,strSection, "AcceptLanguage",maintab->m_option6.m_accept_language);

#define WP_WRITE_INT(key, member, dflt)  MyWriteProfileInt(path,strSection, key, member);
#define WP_WRITE_TEXT(key, member, dflt) MyWriteProfileString(path,strSection, key, member);
  WINPROFILE_BINDINGS(WP_WRITE_INT, WP_WRITE_INT, WP_WRITE_TEXT, WP_WRITE_TEXT)
#undef WP_WRITE_INT
#undef WP_WRITE_TEXT

  // liens, jokers etc. si mirror merge
  if (!(path.IsEmpty())) {
    if (dialog1->m_hWnd == NULL) {    // pas initialisé
      //MyWriteProfileString(path,strSection,"CurrentDepth",dialog1->m_depth);
      MyWriteProfileString(path,strSection,"CurrentUrl",dialog1->m_urls);
      if (dialog1->m_todo >= 0)
        MyWriteProfileInt(path, strSection,"CurrentAction", dialog1->m_todo);
      //
      MyWriteProfileString(path,strSection,"CurrentURLList",dialog1->m_filelist);
      
      //if (load_path) {
      //MyWriteProfileString(path,strSection,"CurrentPath1",dialog0->GetPath());
      //MyWriteProfileString(path,strSection,"CurrentPath2",dialog0->GetPath());
      //}
    } else {
      //dialog1->GetDlgItemText(IDC_depth,st);
      //MyWriteProfileString(path,strSection,"CurrentDepth",st);
      dialog1->GetDlgItemText(IDC_URL,st);
      MyWriteProfileString(path,strSection,"CurrentUrl",st);
      if ((n=dialog1->m_ctl_todo.GetCurSel()) != CB_ERR)
        MyWriteProfileInt(path,strSection, "CurrentAction", n);
      //
      dialog1->GetDlgItemText(IDC_filelist,st);
      MyWriteProfileString(path,strSection,"CurrentURLList",st);
      //
      //if (load_path) {
      //dialog1->GetDlgItemText(IDC_pathlog,st);
      //MyWriteProfileString(path,strSection,"CurrentPath1",st);
      //dialog1->GetDlgItemText(IDC_pthmir,st);
      //MyWriteProfileString(path,strSection,"CurrentPath2",st);
      //}
    }
  }
}
// path="" -> lire dans la base (default)
//if not exist: do not load anything but patches projname&co
void Read_profile(CString path,int load_path) {
  CWaitCursor wait;
  CString strSection       = "OptionsValues";
  CString st;
  
  // Vérification <tmp>
  if (path=="<tmp>") {     // fichier temporaire
    if (!tmpf)
      return;
    else
      fflush(tmpf);
  } else if (path=="<null>") {     // options par défaut
    path="<mem>";
    tmpm.deleteAll();              // effacer
  } else {
    int pos=path.ReverseFind('\\');
    if (pos>=0) {
      CString dir=path.Left(pos);           // enlever winprofile.ini
      pos=dir.ReverseFind('\\');
      if (pos>=0) {
        dir=dir.Left(pos);                  // enlever hts-cache
        pos=dir.ReverseFind('\\');
        if (pos>=0) {
          dialog0->m_projname=dir.Mid(pos+1);
          dialog0->m_projpath=dir.Left(pos);
          /*
          if (this_CWizTab)
          this_CWizTab->SetActivePage(2);     // page 3
          */
        }
      }
    }
  }

  // Default browser language
  CString default_lang = "";
  if (strnotempty(LANGUAGE_ISO)) {
    default_lang += LANGUAGE_ISO;
    if (strcmp(LANGUAGE_ISO, "en") != 0)
      default_lang += ", en";
    default_lang += ", *";
  } else {
    default_lang = "en, *";
  }
  
  /* The keys the binding list cannot carry, for the reasons winprofile-bind.h gives. */
  maintab->m_option2.m_dos       = (MyGetProfileInt(path,strSection, "Dos",0) & 1);
  maintab->m_option2.m_iso9660   = ((MyGetProfileInt(path,strSection, "Dos",0) & 2)>>1);
  dialog0->m_projcateg           = MyGetProfileString(path,strSection, "Category");
  maintab->m_option6.m_user      = MyGetProfileString(path,strSection, "UserID",
                                     HTS_DEFAULT_USER_AGENT);
  maintab->m_option6.m_accept_language =
                                   MyGetProfileString(path,strSection, "AcceptLanguage", default_lang);

#define WP_READ_INT(key, member, dflt)  member = MyGetProfileInt(path,strSection, key, dflt);
#define WP_READ_LIST(key, member, dflt) member = \
    winprofileListValue(key, MyGetProfileInt(path,strSection, key, dflt), dflt);
#define WP_READ_TEXT(key, member, dflt) member = MyGetProfileString(path,strSection, key, dflt);
  WINPROFILE_BINDINGS(WP_READ_INT, WP_READ_LIST, WP_READ_TEXT, WP_READ_TEXT)
#undef WP_READ_INT
#undef WP_READ_LIST
#undef WP_READ_TEXT

  //st = MyGetProfileString(path,strSection,"WildCardFilters");
  //ShellOptions->buff_filtres = st;
  
  // liens, jokers etc. si mirror merge
  if (!(path.IsEmpty())) {
    if (dialog1->m_hWnd == NULL) {    // pas initialisé
      //dialog1->m_depth  = MyGetProfileString(path,strSection,"CurrentDepth");
      dialog1->m_urls     = MyGetProfileString(path,strSection,"CurrentUrl");
      dialog1->m_todo     = winprofileListValue("CurrentAction",
                              MyGetProfileInt(path,strSection,"CurrentAction",0), 0);
      dialog1->m_filelist = MyGetProfileString(path,strSection,"CurrentURLList");
      /*
      if (load_path) {
      CString st;
      st = MyGetProfileString(path,strSection,"CurrentPath1");
      if (st != "")
      dialog1->m_pathlog = st;
      st = MyGetProfileString(path,strSection,"CurrentPath2");
      if (st != "")
      dialog1->m_pathmir = st;
      }
      */
    } else {
      //st = MyGetProfileString(path,strSection,"CurrentDepth");
      //dialog1->SetDlgItemText(IDC_depth,st);
      st = MyGetProfileString(path,strSection,"CurrentUrl");
      SetDlgItemTextCP(dialog1, IDC_URL,st);
      int n = winprofileListValue("CurrentAction",
                MyGetProfileInt(path,strSection,"CurrentAction",0), 0);
      dialog1->m_ctl_todo.SetCurSel(n);
      st = MyGetProfileString(path,strSection,"CurrentURLList");
      SetDlgItemTextCP(dialog1, IDC_filelist,st);
      /*
      if (load_path) {
      st = MyGetProfileString(path,strSection,"CurrentPath1");
      if (st != "")
      dialog1->SetDlgItemText(IDC_pathlog,st);
      st = MyGetProfileString(path,strSection,"CurrentPath2");
      if (st != "")
      dialog1->SetDlgItemText(IDC_pthmir,st);
      }
      */
      dialog1->Refresh();
    }
  }
  
}

// Initialisation du RAS
void InitRAS() {
#if USE_RAS
  if (!LibRas) {
    LibRas=new CDynamicRAS();
    if (LibRas->IsRASLoaded()) 
      LibRasUse=1;
    else
      LibRasUse=0;
  }
#endif
}

// Reconstruire index général!
void Build_TopIndex(BOOL check_empty) {
  CWaitCursor wait;

  //if (toptemplate_header && toptemplate_body && toptemplate_footer) {
  {
    TStamp t_start = mtime_local();
    char path[HTS_URLMAXSIZE*2];
    strcpybuff(path,CShellApp_app->end_path);

    /* Build top index */
    httrackp *opt = hts_create_opt();
    TStamp t_opt = mtime_local();
    opt->log = opt->errlog = NULL;
    hts_buildtopindex(opt,path, "");
    hts_free_opt(opt);
    TStamp t_build = mtime_local();

    /* Check empty dirs and build .whtt */
    // FILE* fpo=fopen(fconcat(path,"/index.html"),"wb");
    //if (fpo) {
    {
      // verif_backblue(opt, path);    // générer gif
      //
      // Header
      //fprintf(fpo,toptemplate_header,
      //  "<!-- Mirror and index made by HTTrack Website Copier/"HTTRACK_VERSION" "HTTRACK_AFF_AUTHORS" -->"
      //  );
      // chargement de la liste
      WIN32_FIND_DATA find;
      HANDLE h = FindFirstFile(CShellApp_app->end_path+"*.*",&find);
      if (h != INVALID_HANDLE_VALUE) {
        CString to_delete="";
        do {
          if (!(find.dwFileAttributes  & (FILE_ATTRIBUTE_SYSTEM|FILE_ATTRIBUTE_HIDDEN) ))
            if (strcmp(find.cFileName,".."))
              if (strcmp(find.cFileName,"."))
                if (find.dwFileAttributes  & FILE_ATTRIBUTE_DIRECTORY ) {
                  int r;
                  r=CheckDirInfo(CShellApp_app->end_path+find.cFileName);
                  if ((r>=0) && (r<=3)) {       /* vide, fichiers vides etc */
                    to_delete+=(CShellApp_app->end_path+find.cFileName+"\n");
                  } else {      /* non vide */
                    char iname[HTS_URLMAXSIZE*2],iname2[HTS_URLMAXSIZE*2];
                    strcpybuff(iname,CShellApp_app->end_path);
                    strcatbuff(iname,find.cFileName);
                    strcatbuff(iname,"\\");
                    strcpybuff(iname2,iname);
                    strcatbuff(iname,"index.html");
                    strcatbuff(iname2,"\\hts-cache\\winprofile.ini");
                    if (fexist(iname)) {
                      char hname[HTS_URLMAXSIZE*2];
                      escape_check_url(find.cFileName, hname, sizeof(hname));
                      // Body
                      //fprintf(fpo,toptemplate_body,
                      //  hname,
                      //  find.cFileName
                      //  );
                    }
                    
                    if ((fexist(iname)) || (fexist(iname2)) ) {
                      // vérifier existence de .whtt
                      strcpybuff(iname,CShellApp_app->end_path);
                      strcatbuff(iname,find.cFileName);
                      strcatbuff(iname,".whtt");
                      if (!fexist(iname)) {
                        FILE* fp=fopen(iname,"wb");
                        if (fp) fclose(fp);
                      }
                      
                    }
                  }
                } else {    /* effacer .whtt qui ne pointent vers rien */
                  CString iname=CShellApp_app->end_path+find.cFileName;
                  if (iname.Right(5).CompareNoCase(".whtt")==0) {
                    CString rname=iname.Left(iname.GetLength()-5)+"\\index.html";
                    CString rname2=iname.Left(iname.GetLength()-5)+"\\hts-cache\\winprofile.ini";
                    if ( (!fexist((char*)LPCTSTR(rname))) && (!fexist((char*)LPCTSTR(rname2))) ) {
                      remove(iname);
                    }
                  }
                }
        } while(FindNextFile(h,&find));
        FindClose(h);
        if (check_empty) {
          while(to_delete.GetLength()>0) {
            int pos=to_delete.Find('\n');
            if (pos) {
              CString path=to_delete.Left(pos);
              to_delete=to_delete.Mid(pos+1);
              CString str;
              str.Format(LANG_DELETEEMPTYCONF,(LPCTSTR)path);
              if (AfxMessageBox(str,MB_OKCANCEL)==IDOK) {
                /* éliminer au besoin le .whtt */
                DeleteFile(path+".whtt");
                if (!RemoveEmptyDir(path))
                  AfxMessageBox(LANG_ERRORDEL);
              }
            } else
              to_delete="";
          }
        }
      }
      // Footer
      //fprintf(fpo,toptemplate_footer,
      //  "<!-- Mirror and index made by HTTrack Website Copier/"HTTRACK_VERSION" "HTTRACK_AFF_AUTHORS" -->"
      //  );
      //fclose(fpo);
    }

    TStamp t_end = mtime_local();
    TStamp l_opt = t_opt - t_start;
    TStamp l_build = t_build - t_opt;
    TStamp l_dir = t_end - t_build;
    //CString a;
    //a.Format("opt=%dms build=%dms dir=%dms", (int)l_opt, (int)l_build, (int)l_dir);
    //(void) AfxMessageBox(a, MB_OK);
  }

  
  /*
  if (toptemplate_header)
    freet(toptemplate_header);
  if (toptemplate_body)
    freet(toptemplate_body);
  if (toptemplate_footer)
    freet(toptemplate_footer);
  */
}

/*
-1 : error
0 : directory is empty
1 : empty directories inside
2 : empty files inside
3 : 1 + 2
4 : not empty
*/
int CheckDirInfo(CString path) {
  CWaitCursor wait;
  
  if (path.Right(1)!="\\")
    path+="\\";
  
  // Pour FindFirstFile/FindNextFile
  WIN32_FIND_DATA find;
  HANDLE h = FindFirstFile(path+"*.*",&find);
  
  // accessible
  if (h!=INVALID_HANDLE_VALUE) {
    int return_code=0;
    do {
      if (!(find.dwFileAttributes  & FILE_ATTRIBUTE_SYSTEM )) {
        if (strcmp(find.cFileName,"..")) {
          if (strcmp(find.cFileName,".")) {
            if (find.dwFileAttributes  & FILE_ATTRIBUTE_DIRECTORY ) {
              return_code|=1;
              int r=CheckDirInfo(path+find.cFileName);
              if (r==4)
                return_code=4;
              else
                return_code|=r;
            } else {
              return_code|=2;
              if ((find.nFileSizeLow) || (find.nFileSizeHigh))
                return_code=4;
            }
          }
        }
      }
    } while(FindNextFile(h,&find) && !((return_code & 4)) );
    FindClose(h);
    return return_code;
  } else
    return -1;
}

/*
Remove Empty Dir
*/
BOOL RemoveEmptyDir(CString path) {
  CWaitCursor wait;
  
  SetCurrentDirectory("C:\\");
  
  if (path.Right(1)!="\\")
    path+="\\";
  
  // Pour FindFirstFile/FindNextFile
  WIN32_FIND_DATA find;
  HANDLE h = FindFirstFile(path+"*.*",&find);
  
  // accessible
  if (h!=INVALID_HANDLE_VALUE) {
    do {
      if (!(find.dwFileAttributes  & FILE_ATTRIBUTE_SYSTEM )) {
        if (strcmp(find.cFileName,"..")) {
          if (strcmp(find.cFileName,".")) {
            if (find.dwFileAttributes  & FILE_ATTRIBUTE_DIRECTORY ) {
              if (!RemoveEmptyDir(path+find.cFileName)) {
                FindClose(h);
                return 0;
              }
            } else {
              if ((!find.nFileSizeLow) && (!find.nFileSizeHigh))
                if (!DeleteFile(path+find.cFileName)) {
                  FindClose(h);
                  return 0;
                }
            }
          }
        }
      }
    } while(FindNextFile(h,&find));
    FindClose(h);
    
    SetCurrentDirectory("C:\\");
    return RemoveDirectory(path.Left(path.GetLength()-1));
  } else
    return 0;
  return TRUE;
}
