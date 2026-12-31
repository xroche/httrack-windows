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
// infoend.cpp : implementation file
//

#include "stdafx.h"
#include "DarkMode.h"
#include "Shell.h"
#include "infoend.h"
#include "iplog.h"
#include "NewProj.h"

extern CNewProj* dialog0;
extern "C" {
  #include "HTTrackInterface.h"
  //#include "htsbase.h"
  HTS_INLINE int fspc(FILE* fp,const char* type);
}
#include "htsinternal.h"  /* fconcat, CATBUFF_SIZE */

#ifdef _DEBUG
#define new DEBUG_NEW
#undef THIS_FILE
static char THIS_FILE[] = __FILE__;
#endif
extern HICON httrack_icon;

#include "winhttrack.h"
extern CWinHTTrackApp* this_app;

#include "inprogress.h"
extern Cinprogress* inprogress;

/* Externe C */
extern "C" {
  #include "HTTrackInterface.h"
};

// Helper
extern LaunchHelp* HtsHelper;

/* Main splitter frame */
#include "DialogContainer.h"
#include "splitter.h"
extern CSplitterFrame* this_CSplitterFrame;

/* Main WizTab frame */
#include "WizTab.h"
extern CWizTab* this_CWizTab;
extern CWizTab* this_intCWizTab2;

/* Objet lui même */
Cinfoend* this_Cinfoend=NULL;

/////////////////////////////////////////////////////////////////////////////
// Cinfoend dialog

IMPLEMENT_DYNCREATE(Cinfoend, CPropertyPage)

Cinfoend::Cinfoend()
	: CPropertyPage(Cinfoend::IDD)
{
  this_Cinfoend=this;
  tm=0;
	//{{AFX_DATA_INIT(Cinfoend)
	//}}AFX_DATA_INIT
}

Cinfoend::~Cinfoend() {
  this_Cinfoend=NULL;
}

void Cinfoend::DoDataExchange(CDataExchange* pDX)
{
	CPropertyPage::DoDataExchange(pDX);
	//{{AFX_DATA_MAP(Cinfoend)
	//}}AFX_DATA_MAP
}


BEGIN_MESSAGE_MAP(Cinfoend, CPropertyPage)
	//{{AFX_MSG_MAP(Cinfoend)
	ON_BN_CLICKED(IDlog, Onlog)
	ON_BN_CLICKED(IDbrowse, Onbrowse)
	ON_WM_HELPINFO()
	ON_WM_TIMER()
	ON_WM_DESTROY()
	ON_WM_SIZE()
	ON_WM_CTLCOLOR()
	//}}AFX_MSG_MAP
  ON_NOTIFY_EX( TTN_NEEDTEXT, 0, OnToolTipNotify )
  ON_COMMAND(ID_HELP_FINDER,OnHelpInfo2)
  ON_COMMAND(ID_HELP,OnHelpInfo2)
	ON_COMMAND(ID_DEFAULT_HELP,OnHelpInfo2)
END_MESSAGE_MAP()

/////////////////////////////////////////////////////////////////////////////
// Cinfoend message handlers

BOOL Cinfoend::OnInitDialog() 
{
  BuildLayout();
  UpdateData(false);      // force to call DoDataExchange

	//CPropertyPage::OnInitDialog();
	WhttDarkInitWindow(this);
	
  SetIcon(httrack_icon,false);
  SetIcon(httrack_icon,true);  
  EnableToolTips(true);     // TOOL TIPS
  //SetForegroundWindow();   // yop en premier plan!

  // Patcher l'interface pour les Français ;-)
  if (LANG_T(-1)) {    // Patcher en français
    //SetDlgItemTextCP(this, ,"");
    //SetWindowTextCP(this, LANG(LANG_D6) /*"Fin du miroir"*/);
    SetDlgItemTextCP(this, IDlog,LANG(LANG_D7) /*"Voir fichier d'audit"*/);
    SetDlgItemTextCP(this, IDbrowse,LANG(LANG_D8) /*"Lancer Web"*/);
    SetDlgItemTextCP(this_CWizTab, IDCANCEL,LANG_QUIT);
    //SetDlgItemTextCP(this, IDC_NewProject,LANG_D9);
    //SetDlgItemTextCP(this, IDOK,LANG_OK);
  }

  m_errors = 0;
  {
    hts_mirror_stats stats;
    WhttOptGuard guard;
    httrackp *const opt = guard.optIfAny();

    if (opt != NULL && HTS_GET_STATS_COPY(opt, &stats) == 1)
      m_errors = stats.stat.stat_errors;
  }
  if (m_errors) {
    SetDlgItemTextCP(this, IDlog,LANG_O14);
    tm=SetTimer(WM_TIMER,250,NULL);
  }

	return TRUE;
}

void Cinfoend::Onlog() 
{
	char catbuff[CATBUFF_SIZE];
  char pathlog[HTS_URLMAXSIZE*2];
  strcpybuff(pathlog,dialog0->GetPath());
  Ciplog form;
  if (strlen(pathlog)>0)
  if ((pathlog[strlen(pathlog)-1]!='/') && (pathlog[strlen(pathlog)-1]!='\\'))
    strcatbuff(pathlog,"/");
  // fichier log existe ou on est télécommandé par un !
  if ( (fexist(fconcat(catbuff,sizeof(catbuff),pathlog,"hts-err.txt")))
    || (fexist(fconcat(catbuff,sizeof(catbuff),pathlog,"hts-log.txt"))) ) {
    strcpybuff(form.pathlog,pathlog);
    form.type_log = m_errors ? 0 : 1;   // 0 opens hts-err.txt, 1 hts-log.txt
    form.DoModal();
  } else {
    char s[HTS_URLMAXSIZE*2];
    sprintf(s,LANG(LANG_D1 /*"No log files in %s!"*/ ),pathlog);
    AfxMessageBox(s,MB_OK+MB_ICONEXCLAMATION);
  }
}

void Cinfoend::Onbrowse() 
{
	char catbuff[CATBUFF_SIZE];
  char pathlog[HTS_URLMAXSIZE*2];
  strcpybuff(pathlog,dialog0->GetPath());
  if (strlen(pathlog)==0)
    strcpybuff(pathlog,dialog0->GetPath());
  Ciplog form;
  if (strlen(pathlog)>0)
  if ((pathlog[strlen(pathlog)-1]!='/') && (pathlog[strlen(pathlog)-1]!='\\'))
    strcatbuff(pathlog,"\\");
  if ( fexist(fconcat(catbuff,sizeof(catbuff),pathlog,"index.html")) ) {
    ShellExecute(this->m_hWnd,"open",fconcat(catbuff,sizeof(catbuff),pathlog,"index.html"),"","",SW_RESTORE);	
  } else {
    char s[HTS_URLMAXSIZE*2];
    sprintf(s,LANG(LANG_D2 /*"No index.html file in %s!"*/ ),pathlog);
    AfxMessageBox(s,MB_OK+MB_ICONEXCLAMATION);
  }
}



// ------------------------------------------------------------
// TOOL TIPS
//
// ajouter dans le .cpp:
// remplacer les deux Wid1:: par le nom de la classe::
// dans la message map, ajouter
// ON_NOTIFY_EX( TTN_NEEDTEXT, 0, OnToolTipNotify )
// dans initdialog ajouter
// EnableToolTips(true);     // TOOL TIPS
//
// ajouter dans le .h:
// char* GetTip(int id);
// et en generated message map
// afx_msg BOOL OnToolTipNotify( UINT id, NMHDR * pNMHDR, LRESULT * pResult );
BOOL Cinfoend::OnToolTipNotify( UINT id, NMHDR * pNMHDR, LRESULT * pResult )
{
  TOOLTIPTEXT *pTTT = (TOOLTIPTEXT *)pNMHDR;
  UINT_PTR nID =pNMHDR->idFrom;
  if (pTTT->uFlags & TTF_IDISHWND)
  {
    // idFrom is actually the HWND of the tool
    nID = ::GetDlgCtrlID((HWND)nID);
    if(nID)
    {
      const char* st=GetTip((int)nID);
      if (st != NULL && *st) {
        pTTT->lpszText = (LPSTR)st;
        pTTT->hinst = AfxGetResourceHandle();
        return(TRUE);
      }
    }
  }
  return(FALSE);
}
const char* Cinfoend::GetTip(int ID)
{
  switch(ID) {
    case IDOK:     return LANG(LANG_D3 /*"Click to quit WinHTTrack"*/ ); break;
    case IDlog:    return LANG(LANG_D4 /*"View log files"*/ ); break;
    case IDbrowse: return LANG(LANG_D5 /*"Browse html start page"*/ ); break;
    //case : return ""; break;
  }
  return "";
}
// TOOL TIPS
// ------------------------------------------------------------



// Appel aide
void Cinfoend::OnHelpInfo2() {
  (void) OnHelpInfo(NULL);
}

BOOL Cinfoend::OnHelpInfo(HELPINFO* dummy) 
{
  //return CPropertyPage::OnHelpInfo(pHelpInfo);
  HtsHelper->HelpTopic("step-done");
  return true;
  //AfxGetApp()->WinHelp(0,HELP_FINDER);    // Index du fichier Hlp
  //return true;
}

void Cinfoend::OnBye() 
{
  //this_CSplitterFrame->SetNewView(0,1,RUNTIME_CLASS(CDialogContainer));	
  // // // this_CWizTab2->DestroyWindow(); // crash!!

  //delete this_intCWizTab2->m_tabprogress;  // agh..
  //this_intCWizTab2->m_tabprogress=NULL; inprogress=NULL; this_app->m_tabprogress=NULL;    // re agh..

  /* tout effacer */
  //##while(this_intCWizTab2->GetPageCount()>0)
  //##  this_intCWizTab2->RemovePage(0);
  
  //##this_intCWizTab2=NULL;
  GetMainWindow()->SendMessage(WM_COMMAND,wm_ViewRestart,0);
}

BOOL Cinfoend::OnQueryCancel( ) {
  //if (AfxMessageBox(LANG(LANG_J1),MB_OKCANCEL)==IDOK) {
  /* Envoyer un WM_CLOSE à notre fenêtre principale */
  GetMainWindow()->SendMessage(WM_CLOSE,0,0);
  //}
  return FALSE;
}

BOOL Cinfoend::OnSetActive( ) {
  // détruire ICI sinon crash!!!!
  WHTT_LOCATION("Infoend");
  if (this_intCWizTab2) {
    this_intCWizTab2->DestroyWindow();
    delete this_intCWizTab2;
    this_intCWizTab2=NULL;
  }

  this_CWizTab->SetWizardButtons(PSWIZB_FINISH);
  /* Empty means a finished mirror, which LANG_F18b names (#176). */
  SetWindowTextCP(this_app->GetMainWnd(),
                  end_mirror_title[0] != '\0' ? end_mirror_title : LANG_F18b);
  SetDlgItemTextCP(this_CWizTab, IDCANCEL,LANG_QUIT);
  return 1;
}

BOOL Cinfoend::OnWizardFinish( ) {
  OnBye();
	return 0;
}


void Cinfoend::OnTimer(UINT_PTR nIDEvent) 
{
  static BOOL wflag=FALSE;

  wflag=!wflag;

  CWnd* wnd=GetDlgItem(IDlog);
  if (wnd) {
    CString st="";
    if (wflag)
      st=LANG_O14;
    SetDlgItemTextCP(this, IDlog,st);
  }
  
	CPropertyPage::OnTimer(nIDEvent);
}

void Cinfoend::OnDestroy() 
{
  if (tm!=0) {
    KillTimer(tm); 
    tm=-1; 
  }
	CPropertyPage::OnDestroy();
}

void Cinfoend::BuildLayout()
{
  m_layout.Reset(this);
  m_layout.AddId(this, IDC_infoend, 0, 100, 0, 100);
  m_layout.AddId(this, IDlog, 0, 0, 100, 0);
  m_layout.AddId(this, IDbrowse, 0, 0, 100, 0);
}

void Cinfoend::OnSize(UINT nType, int cx, int cy)
{
  CPropertyPage::OnSize(nType, cx, cy);
  m_layout.Apply(cx, cy);
}

HBRUSH Cinfoend::OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor)
{
  const HBRUSH brush = WhttDarkCtlColor(pDC, pWnd, nCtlColor);

  return brush != NULL ? brush : CPropertyPage::OnCtlColor(pDC, pWnd, nCtlColor);
}
