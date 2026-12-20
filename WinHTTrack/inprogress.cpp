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
// inprogress.cpp : implementation file
//

#include "stdafx.h"
#include "DarkMode.h"
#include "Shell.h"
#include "browser-login.h"
#include "inprogress.h"
#include "about.h"
#include "iplog.h"

#include "NewProj.h"
//#include "option.h"

/* Externe C */
extern "C" {
  #include "HTTrackInterface.h"
}

#include "Wid1.h"
#include "EasyDropTarget.h"

#include "InfoUrl.h"

extern CNewProj* dialog0;
extern CMainTab* maintab;

extern int termine_requested;
extern int termine;
extern HICON httrack_icon;
extern int termine;

// Helper
extern LaunchHelp* HtsHelper;

// InfoUrl
extern CInfoUrl* _Cinprogress_inst;

#ifdef _DEBUG
#define new DEBUG_NEW
#undef THIS_FILE
static char THIS_FILE[] = __FILE__;
#endif

// Refresh
//extern int INFILLMEM_LOCKED;     // refresh mémoire en cours
extern InpInfo SInfo;
int inprogress_refresh();

// this app
#include "Winhttrack.h"
extern CWinHTTrackApp* this_app;


// objet
extern Cinprogress* inprogress;


/* pour la fin */
#include "DialogContainer.h"
#include "splitter.h"
extern CSplitterFrame* this_CSplitterFrame;
#include "infoend.h"
extern Cinfoend* this_Cinfoend;

/* Main WizTab frame */
#include "WizTab.h"
extern CWizTab* this_CWizTab;
extern CWizTab* this_intCWizTab;

// Pour la fin
char end_mirror_msg[8192]="";
char end_mirror_title[256]="";



/////////////////////////////////////////////////////////////////////////////
// Cinprogress dialog
IMPLEMENT_DYNCREATE(Cinprogress, CPropertyPage)


Cinprogress::Cinprogress()
	: CPropertyPage(Cinprogress::IDD)
{
  timer=0;
  m_reloginBusy=FALSE;
  m_reloadWaiting=FALSE;
  m_reloadTarget=0;
  m_reloadSince=0;
  m_tip[0]='\0';
  memset(element,0,sizeof(element));   // GetTip walks it, and OnInitDialog fills it later
  memset(m_drawn,0,sizeof(m_drawn));   // id 0: nothing to skip until a row is painted
  m_rowTop=m_rowPitch=m_rowHeight=0;   // zero pitch means "not measured yet"
  m_groupTop=m_groupGap=m_bottomSlack=0;
  m_rowsShown=NStatsBuffer;
  //{{AFX_DATA_INIT(Cinprogress)
	m_inphide = FALSE;
	//}}AFX_DATA_INIT
}

void Cinprogress::DoDataExchange(CDataExchange* pDX)
{
	CPropertyPage::DoDataExchange(pDX);
	//{{AFX_DATA_MAP(Cinprogress)
	DDX_Control(pDX, IDC_nn9, m_nn9);
	DDX_Control(pDX, IDC_nn8, m_nn8);
	DDX_Control(pDX, IDC_nn7, m_nn7);
	DDX_Control(pDX, IDC_nn6, m_nn6);
	DDX_Control(pDX, IDC_nn5, m_nn5);
	DDX_Control(pDX, IDC_nn4, m_nn4);
	DDX_Control(pDX, IDC_nn3, m_nn3);
	DDX_Control(pDX, IDC_nn2, m_nn2);
	DDX_Control(pDX, IDC_nn13, m_nn13);
	DDX_Control(pDX, IDC_nn12, m_nn12);
	DDX_Control(pDX, IDC_nn11, m_nn11);
	DDX_Control(pDX, IDC_nn10, m_nn10);
	DDX_Control(pDX, IDC_nn1, m_nn1);
	DDX_Control(pDX, IDC_nn0, m_nn0);
	DDX_Control(pDX, IDC_nm13, m_nm13);
	DDX_Control(pDX, IDC_nm12, m_nm12);
	DDX_Control(pDX, IDC_nm11, m_nm11);
	DDX_Control(pDX, IDC_nm10, m_nm10);
	DDX_Control(pDX, IDC_nm9, m_nm9);
	DDX_Control(pDX, IDC_nm8, m_nm8);
	DDX_Control(pDX, IDC_nm7, m_nm7);
	DDX_Control(pDX, IDC_nm6, m_nm6);
	DDX_Control(pDX, IDC_nm5, m_nm5);
	DDX_Control(pDX, IDC_nm4, m_nm4);
	DDX_Control(pDX, IDC_nm3, m_nm3);
	DDX_Control(pDX, IDC_nm2, m_nm2);
	DDX_Control(pDX, IDC_nm1, m_nm1);
	DDX_Control(pDX, IDC_nm0, m_nm0);
	DDX_Control(pDX, IDC_st13, m_st13);
	DDX_Control(pDX, IDC_st12, m_st12);
	DDX_Control(pDX, IDC_st11, m_st11);
	DDX_Control(pDX, IDC_st10, m_st10);
	DDX_Control(pDX, IDC_st9, m_st9);
	DDX_Control(pDX, IDC_st8, m_st8);
	DDX_Control(pDX, IDC_st7, m_st7);
	DDX_Control(pDX, IDC_st6, m_st6);
	DDX_Control(pDX, IDC_st5, m_st5);
	DDX_Control(pDX, IDC_st4, m_st4);
	DDX_Control(pDX, IDC_st3, m_st3);
	DDX_Control(pDX, IDC_st2, m_st2);
	DDX_Control(pDX, IDC_st1, m_st1);
	DDX_Control(pDX, IDC_st0, m_st0);
	DDX_Control(pDX, IDC_sk0, m_sk0);
	DDX_Control(pDX, IDC_sk1, m_sk1);
	DDX_Control(pDX, IDC_sk2, m_sk2);
	DDX_Control(pDX, IDC_sk3, m_sk3);
	DDX_Control(pDX, IDC_sk4, m_sk4);
	DDX_Control(pDX, IDC_sk5, m_sk5);
	DDX_Control(pDX, IDC_sk6, m_sk6);
	DDX_Control(pDX, IDC_sk7, m_sk7);
	DDX_Control(pDX, IDC_sk8, m_sk8);
	DDX_Control(pDX, IDC_sk9, m_sk9);
	DDX_Control(pDX, IDC_sk10, m_sk10);
	DDX_Control(pDX, IDC_sk11, m_sk11);
	DDX_Control(pDX, IDC_sk12, m_sk12);
	DDX_Control(pDX, IDC_sk13, m_sk13);
	DDX_Control(pDX, IDC_sl0, m_sl0);
	DDX_Control(pDX, IDC_sl1, m_sl1);
	DDX_Control(pDX, IDC_sl2, m_sl2);
	DDX_Control(pDX, IDC_sl3, m_sl3);
	DDX_Control(pDX, IDC_sl4, m_sl4);
	DDX_Control(pDX, IDC_sl5, m_sl5);
	DDX_Control(pDX, IDC_sl6, m_sl6);
	DDX_Control(pDX, IDC_sl7, m_sl7);
	DDX_Control(pDX, IDC_sl8, m_sl8);
	DDX_Control(pDX, IDC_sl9, m_sl9);
	DDX_Control(pDX, IDC_sl10, m_sl10);
	DDX_Control(pDX, IDC_sl11, m_sl11);
	DDX_Control(pDX, IDC_sl12, m_sl12);
	DDX_Control(pDX, IDC_sl13, m_sl13);
	DDX_Check(pDX, IDC_inphide, m_inphide);
	//}}AFX_DATA_MAP
}

//const UINT wm_IcnRest = RegisterWindowMessage( FINDMSGSTRING );
#define wm_CEasyDropTargetCallback (WM_USER + 2)
#define wm_Timer (WM_USER + 3)
#define wm_MirrorFinished (WM_USER + 4)
BEGIN_MESSAGE_MAP(Cinprogress, CPropertyPage)
	//{{AFX_MSG_MAP(Cinprogress)
	ON_WM_CLOSE()
	ON_BN_CLICKED(IDC_sk0, Onsk0)
	ON_BN_CLICKED(IDC_sk1, Onsk1)
	ON_BN_CLICKED(IDC_sk2, Onsk2)
	ON_BN_CLICKED(IDC_sk3, Onsk3)
	ON_BN_CLICKED(IDC_sk4, Onsk4)
	ON_BN_CLICKED(IDC_sk5, Onsk5)
	ON_BN_CLICKED(IDC_sk6, Onsk6)
	ON_BN_CLICKED(IDC_sk7, Onsk7)
	ON_BN_CLICKED(IDC_sk8, Onsk8)
	ON_BN_CLICKED(IDC_sk9, Onsk9)
	ON_BN_CLICKED(IDCANCEL, OnEscape)
	ON_BN_CLICKED(IDC_ipabout, Onipabout)
	ON_WM_DESTROY()
	ON_WM_HELPINFO()
	ON_BN_CLICKED(IDC_sk10, Onsk10)
	ON_BN_CLICKED(IDC_sk11, Onsk11)
	ON_BN_CLICKED(IDC_sk12, Onsk12)
	ON_BN_CLICKED(IDC_sk13, Onsk13)
	ON_WM_CREATE()
	ON_BN_CLICKED(IDC_nm0, Onnm0)
	ON_BN_CLICKED(IDC_nm1, Onnm1)
	ON_BN_CLICKED(IDC_nm2, Onnm2)
	ON_BN_CLICKED(IDC_nm3, Onnm3)
	ON_BN_CLICKED(IDC_nm4, Onnm4)
	ON_BN_CLICKED(IDC_nm5, Onnm5)
	ON_BN_CLICKED(IDC_nm6, Onnm6)
	ON_BN_CLICKED(IDC_nm7, Onnm7)
	ON_BN_CLICKED(IDC_nm8, Onnm8)
	ON_BN_CLICKED(IDC_nm9, Onnm9)
	ON_BN_CLICKED(IDC_nm10, Onnm10)
	ON_BN_CLICKED(IDC_nm11, Onnm11)
	ON_BN_CLICKED(IDC_nm12, Onnm12)
	ON_BN_CLICKED(IDC_nm13, Onnm13)
	ON_BN_CLICKED(IDC_nn0, Onnm0)
	ON_BN_CLICKED(IDC_nn1, Onnm1)
	ON_BN_CLICKED(IDC_nn2, Onnm2)
	ON_BN_CLICKED(IDC_nn3, Onnm3)
	ON_BN_CLICKED(IDC_nn4, Onnm4)
	ON_BN_CLICKED(IDC_nn5, Onnm5)
	ON_BN_CLICKED(IDC_nn6, Onnm6)
	ON_BN_CLICKED(IDC_nn7, Onnm7)
	ON_BN_CLICKED(IDC_nn8, Onnm8)
	ON_BN_CLICKED(IDC_nn9, Onnm9)
	ON_BN_CLICKED(IDC_nn10, Onnm10)
	ON_BN_CLICKED(IDC_nn11, Onnm11)
	ON_BN_CLICKED(IDC_nn12, Onnm12)
	ON_BN_CLICKED(IDC_nn13, Onnm13)
  ON_BN_CLICKED(IDC_st0, Onst0)
	ON_BN_CLICKED(IDC_st1, Onst1)
	ON_BN_CLICKED(IDC_st2, Onst2)
	ON_BN_CLICKED(IDC_st3, Onst3)
	ON_BN_CLICKED(IDC_st4, Onst4)
	ON_BN_CLICKED(IDC_st5, Onst5)
	ON_BN_CLICKED(IDC_st6, Onst6)
	ON_BN_CLICKED(IDC_st7, Onst7)
	ON_BN_CLICKED(IDC_st8, Onst8)
	ON_BN_CLICKED(IDC_st9, Onst9)
	ON_BN_CLICKED(IDC_st10, Onst10)
	ON_BN_CLICKED(IDC_st11, Onst11)
	ON_BN_CLICKED(IDC_st12, Onst12)
	ON_BN_CLICKED(IDC_st13, Onst13)
	ON_WM_TIMER()
	ON_WM_SIZE()
	ON_BN_CLICKED(IDC_inphide, Oninphide)
	ON_WM_CTLCOLOR()
	//}}AFX_MSG_MAP
  ON_MESSAGE( wm_CEasyDropTargetCallback, DragDropText)
  ON_NOTIFY_EX( TTN_NEEDTEXT, 0, OnToolTipNotify )
  ON_BN_CLICKED(ID_ABOUT,Onipabout)
  ON_BN_CLICKED(ID_FILE_EXIT,OnStopall)
  ON_BN_CLICKED(ID_LOG_VIEWLOG,OniplogLog)
  ON_BN_CLICKED(ID_LOG_VIEWERRORLOG,OniplogErr)
  ON_BN_CLICKED(ID_LOG_VIEWTRANSFERS,OnViewTransfers)
  ON_BN_CLICKED(ID_FILE_PAUSE,OnPause)
  ON_BN_CLICKED(ID_OPTIONS_MODIFY,OnModifyOpt)
  ON_COMMAND(ID_HELP_FINDER,OnHelpInfo2)
  ON_COMMAND(ID_HELP,OnHelpInfo2)
	ON_COMMAND(ID_DEFAULT_HELP,OnHelpInfo2)
  // Fin du miroir
  ON_MESSAGE( wm_MirrorFinished, OnEndMirror)
  ON_MESSAGE( wm_Relogin, OnRelogin)
  END_MESSAGE_MAP()
//ON_REGISTERED_MESSAGE( wm_IcnRest, IconRestore )
/////////////////////////////////////////////////////////////////////////////
// Cinprogress message handlers

void Cinprogress::OnClose() 
{
  OnStopall();
}

void Cinprogress::Onsk0()  {
  StatsBuffer_cancel(0);
}
void Cinprogress::Onsk1()  {
  StatsBuffer_cancel(1);
}
void Cinprogress::Onsk2()  {
  StatsBuffer_cancel(2);
}
void Cinprogress::Onsk3()  {
  StatsBuffer_cancel(3);
}
void Cinprogress::Onsk4()  {
  StatsBuffer_cancel(4);
}
void Cinprogress::Onsk5()  {
  StatsBuffer_cancel(5);
}
void Cinprogress::Onsk6()  {
  StatsBuffer_cancel(6);
}
void Cinprogress::Onsk7()  {
  StatsBuffer_cancel(7);
}
void Cinprogress::Onsk8()  {
  StatsBuffer_cancel(8);
}
void Cinprogress::Onsk9()  {
  StatsBuffer_cancel(9);
}
void Cinprogress::Onsk10()  {
  StatsBuffer_cancel(10);
}
void Cinprogress::Onsk11()  {
  StatsBuffer_cancel(11);
}
void Cinprogress::Onsk12()  {
  StatsBuffer_cancel(12);
}
void Cinprogress::Onsk13()  {
  StatsBuffer_cancel(13);
}


// Capture des static
void Cinprogress::Onnm0()  { StatsBuffer_info(0); }
void Cinprogress::Onnm1()  { StatsBuffer_info(1); }
void Cinprogress::Onnm2()  { StatsBuffer_info(2); }
void Cinprogress::Onnm3()  { StatsBuffer_info(3); }
void Cinprogress::Onnm4()  { StatsBuffer_info(4); }
void Cinprogress::Onnm5()  { StatsBuffer_info(5); }
void Cinprogress::Onnm6()  { StatsBuffer_info(6); }
void Cinprogress::Onnm7()  { StatsBuffer_info(7); }
void Cinprogress::Onnm8()  { StatsBuffer_info(8); }
void Cinprogress::Onnm9()  { StatsBuffer_info(9); }
void Cinprogress::Onnm10() { StatsBuffer_info(10); }
void Cinprogress::Onnm11() { StatsBuffer_info(11); }
void Cinprogress::Onnm12() { StatsBuffer_info(12); }
void Cinprogress::Onnm13() { StatsBuffer_info(13); }

void Cinprogress::Onst0()  { StatsBuffer_info(0); }
void Cinprogress::Onst1()  { StatsBuffer_info(1); }
void Cinprogress::Onst2()  { StatsBuffer_info(2); }
void Cinprogress::Onst3()  { StatsBuffer_info(3); }
void Cinprogress::Onst4()  { StatsBuffer_info(4); }
void Cinprogress::Onst5()  { StatsBuffer_info(5); }
void Cinprogress::Onst6()  { StatsBuffer_info(6); }
void Cinprogress::Onst7()  { StatsBuffer_info(7); }
void Cinprogress::Onst8()  { StatsBuffer_info(8); }
void Cinprogress::Onst9()  { StatsBuffer_info(9); }
void Cinprogress::Onst10() { StatsBuffer_info(10); }
void Cinprogress::Onst11() { StatsBuffer_info(11); }
void Cinprogress::Onst12() { StatsBuffer_info(12); }
void Cinprogress::Onst13() { StatsBuffer_info(13); }

// touche escape
void Cinprogress::OnEscape() { 
  OnStopall();
}

void Cinprogress::OnStopall() 
{
  this_CSplitterFrame->CheckRestore();
  if (AfxMessageBox(
    LANG(LANG_H1 /*"Stop WinHTTrack?",
           "Stopper WinHTTrack?"*/)
    ,MB_OKCANCEL+MB_ICONQUESTION)==IDOK) {
    /* Nothing to stop before the engine claims the mirror, and the user already answered. */
    (void) RequestMirrorStop();
  }
}

void Cinprogress::Onipabout() 
{
  Cabout about;
  about.DoModal();
}

void Cinprogress::OnDestroy() 
{
  //((CWnd*)this)->m_pCtrlCont->OnUIActivate(NULL);
  WHTT_LOCK();
  termine_requested=1;    // quit!
  WHTT_UNLOCK();
  StopTimer();
  if (BackAffLog)
  if (form.m_hWnd)
    form.EndDialog(IDOK);       // terminer!
  this_CSplitterFrame->CheckRestore();
  //Sleep(150);             // évite les problèmes d'accès à m_hWnd juste avant le destroy
  CPropertyPage::OnDestroy();
}

BOOL Cinprogress::OnInitDialog() 
{
  m_inphide=TRUE;
  UpdateData(false);      // force to call DoDataExchange
  inprogress=this;
  WhttReloginSetWindow(m_hWnd);
  m_liveApplied.RemoveAll();    // a new mirror, so the first options dialog sets it

  memset(&SInfo, 0, sizeof(SInfo));

  BackAffLog=NULL;
  strcpybuff(pathlog,"");

	//CPropertyPage::OnInitDialog();
	WhttDarkInitWindow(this);
  EnableToolTips(true);     // TOOL TIPS

  // initialisation des champs pour les redraws en boucle
  element[0][0]=&m_st0;
  element[0][1]=&m_st1;
  element[0][2]=&m_st2;
  element[0][3]=&m_st3;
  element[0][4]=&m_st4;
  element[0][5]=&m_st5;
  element[0][6]=&m_st6;
  element[0][7]=&m_st7;
  element[0][8]=&m_st8;
  element[0][9]=&m_st9;
  element[0][10]=&m_st10;
  element[0][11]=&m_st11;
  element[0][12]=&m_st12;
  element[0][13]=&m_st13;

  element[1][0]=&m_nm0;
  element[1][1]=&m_nm1;
  element[1][2]=&m_nm2;
  element[1][3]=&m_nm3;
  element[1][4]=&m_nm4;
  element[1][5]=&m_nm5;
  element[1][6]=&m_nm6;
  element[1][7]=&m_nm7;
  element[1][8]=&m_nm8;
  element[1][9]=&m_nm9;
  element[1][10]=&m_nm10;
  element[1][11]=&m_nm11;
  element[1][12]=&m_nm12;
  element[1][13]=&m_nm13;

  // rajouté
  element[4][0]=&m_nn0;
  element[4][1]=&m_nn1;
  element[4][2]=&m_nn2;
  element[4][3]=&m_nn3;
  element[4][4]=&m_nn4;
  element[4][5]=&m_nn5;
  element[4][6]=&m_nn6;
  element[4][7]=&m_nn7;
  element[4][8]=&m_nn8;
  element[4][9]=&m_nn9;
  element[4][10]=&m_nn10;
  element[4][11]=&m_nn11;
  element[4][12]=&m_nn12;
  element[4][13]=&m_nn13;

  element[2][0]=&m_sl0;
  element[2][1]=&m_sl1;
  element[2][2]=&m_sl2;
  element[2][3]=&m_sl3;
  element[2][4]=&m_sl4;
  element[2][5]=&m_sl5;
  element[2][6]=&m_sl6;
  element[2][7]=&m_sl7;
  element[2][8]=&m_sl8;
  element[2][9]=&m_sl9;
  element[2][10]=&m_sl10;
  element[2][11]=&m_sl11;
  element[2][12]=&m_sl12;
  element[2][13]=&m_sl13;

  element[3][0]=&m_sk0;
  element[3][1]=&m_sk1;
  element[3][2]=&m_sk2;
  element[3][3]=&m_sk3;
  element[3][4]=&m_sk4;
  element[3][5]=&m_sk5;
  element[3][6]=&m_sk6;
  element[3][7]=&m_sk7;
  element[3][8]=&m_sk8;
  element[3][9]=&m_sk9;
  element[3][10]=&m_sk10;
  element[3][11]=&m_sk11;
  element[3][12]=&m_sk12;
  element[3][13]=&m_sk13;

  /* Where the panel's extra width goes. The two text columns, which are the ones that
     clip, split it evenly; the bar and the SKIP button ride along at the right edge.
     Height is deliberately left alone: the row count is fixed at NStatsBuffer. */
  m_layout.Reset(this);
  m_layout.AddId(this, IDC_inforun, 0, 100);
  m_layout.AddId(this, IDC_STATIC_informations, 0, 100);
  m_layout.AddId(this, IDC_STATIC_actions, 0, 100);
  {
    /* Second column of the statistics block, so it does not strand at the left. */
    static const UINT stats[] = {
      IDC_STATIC_scanned, IDC_i2, IDC_STATIC_written, IDC_i6,
      IDC_STATIC_updated, IDC_i7, IDC_STATIC_errors,  IDC_i5
    };
    for(int i=0 ; i<(int)_countof(stats) ; i++)
      m_layout.AddId(this, stats[i], 50, 0);
  }
  for(int row=0 ; row<NStatsBuffer ; row++) {
    m_layout.Add(element[1][row],   0, 50);   /* URL      */
    m_layout.Add(element[4][row],  50, 50);   /* filename */
    m_layout.Add(element[2][row], 100,  0);   /* bar      */
    m_layout.Add(element[3][row], 100,  0);   /* SKIP     */
  }

  /* Row spacing and margins, taken from the template rather than from dialog units,
     so the arithmetic below holds at any DPI. */
  {
    CRect page, r0, r1, group;
    GetClientRect(page);
    element[0][0]->GetWindowRect(r0);    ScreenToClient(r0);
    element[0][1]->GetWindowRect(r1);    ScreenToClient(r1);
    GetDlgItem(IDC_STATIC_actions)->GetWindowRect(group);
    ScreenToClient(group);
    m_rowTop     = r0.top;
    m_rowPitch   = r1.top - r0.top;
    m_rowHeight  = r0.Height();
    m_groupTop   = group.top;
    m_bottomSlack = page.Height() - group.bottom;
    m_rowsShown  = RowsThatFit(page.Height());
    m_groupGap   = group.bottom - (m_rowTop + (m_rowsShown-1)*m_rowPitch + m_rowHeight);
  }

  /* Init checkbox */
  CMenu* m;
  if (m = AfxGetApp()->GetMainWnd()->GetMenu()) {
    m->CheckMenuItem(ID_FILE_PAUSE,MF_UNCHECKED);
  }

  // Patcher l'interface pour les Français ;-)
  if (LANG_T(-1)) {    // Patcher en français
    //SetDlgItemTextCP(this, ,"");
    SetDlgItemTextCP(this, IDC_STATIC_bytes,LANG(LANG_H8) /*"Octets sauvés:"*/);
    SetDlgItemTextCP(this, IDC_STATIC_scanned,LANG(LANG_H9) /*"Liens parcourus:"*/);
    SetDlgItemTextCP(this, IDC_STATIC_time,LANG(LANG_H10) /*"Temps:"*/);
    SetDlgItemTextCP(this, IDC_STATIC_sockets,LANG(LANG_H11) /*"Connexions:"*/);
    SetDlgItemTextCP(this, IDC_inphide,LANG(LANG_H12) /*"En cours:"*/);
    SetDlgItemTextCP(this, IDC_STATIC_informations,LANG_H16);   
    SetDlgItemTextCP(this, IDC_STATIC_written,LANG_H17);   
    SetDlgItemTextCP(this, IDC_STATIC_updated,LANG_H18);   
    SetDlgItemTextCP(this, IDC_STATIC_errors,LANG_H19);    
    SetDlgItemTextCP(this, IDC_STATIC_inprog,LANG_H20);    
    //SetDlgItemTextCP(this, IDC_hide,LANG(LANG_H13) /*"Cacher"*/);
    SetDlgItemTextCP(this, IDC_STATIC_trate,LANG(LANG_H14) /*"Taux transfert"*/);
    for(int i=0;i<NStatsBuffer;i++)
      SetWindowTextCP(element[3][i], LANG(LANG_H15));
  }

  /*
  {
    LOGFONT lf;
    if (element[0][0]->GetFont()->GetLogFont(&lf)) {
      CFont* fnt = new CFont();
      if (fnt->CreateFont(lf.lfHeight,0,0,0,FW_DONTCARE,0,0,0,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,DEFAULT_QUALITY,DEFAULT_PITCH,"Fixedsys")) {
        int i;
        for (i=0;i<NStatsBuffer; i++) {
          element[0][i]->SetFont(fnt,true);
          element[1][i]->SetFont(fnt,true);
        }
      }
    }
  }
  */

  SetIcon(httrack_icon,false);
  SetIcon(httrack_icon,true);  

  if (ShellOptions != NULL && ShellOptions->choixdeb[0] == '!')
    Oniplog(0);           // ouvrir log

  // Lancer timer!
  StartTimer();

	return TRUE;  // return TRUE unless you set the focus to a control
	              // EXCEPTION: OCX Property Pages should return FALSE
}

int Cinprogress::RowsThatFit(int cy) const
{
  if (m_rowPitch <= 0)
    return NStatsBuffer;
  const int room = cy - m_bottomSlack - m_rowTop - m_rowHeight;
  const int rows = 1 + (room > 0 ? room / m_rowPitch : 0);
  return min(rows, NStatsBuffer);
}

/* A row is on screen only when the Actions box is open and the row fits. Same style
   juggling as Oninphide, which is the other writer of these bits. */
void Cinprogress::ApplyRowVisibility()
{
  const BOOL open = IsDlgButtonChecked(IDC_inphide);
  for(int row=0 ; row<NStatsBuffer ; row++) {
    const BOOL show = open && row < m_rowsShown;
    for(int col=0 ; col<5 ; col++) {
      CWnd* const w = element[col][row];
      if (w == NULL || w->m_hWnd == NULL)
        continue;
      if (show) {
        w->ModifyStyle(WS_DISABLED,0);
        w->ModifyStyle(0,WS_VISIBLE);
      } else {
        w->ModifyStyle(0,WS_DISABLED);
        w->ModifyStyle(WS_VISIBLE,0);
      }
    }
  }
}

void Cinprogress::OnSize(UINT nType, int cx, int cy)
{
  CPropertyPage::OnSize(nType, cx, cy);
  m_layout.Apply(cx, cy);

  if (m_rowPitch <= 0)     /* before OnInitDialog recorded the geometry */
    return;
  m_rowsShown = RowsThatFit(cy);
  ApplyRowVisibility();

  /* Close the Actions frame under the last row on screen, rather than leaving it
     hanging over empty space or past the bottom of the panel. */
  CWnd* const box = GetDlgItem(IDC_STATIC_actions);
  if (box != NULL && box->m_hWnd != NULL) {
    CRect r;
    box->GetWindowRect(r);
    ScreenToClient(r);
    const int bottom = m_rowTop + (m_rowsShown-1)*m_rowPitch + m_rowHeight + m_groupGap;
    box->SetWindowPos(NULL, r.left, m_groupTop, r.Width(), bottom - m_groupTop,
                      SWP_NOZORDER|SWP_NOACTIVATE);
  }
  Invalidate(TRUE);
}

void Cinprogress::StartTimer() {
  if (!timer) {
    timer=SetTimer(WM_TIMER,HTS_SLEEP_WIN,NULL);
  }
}
void Cinprogress::StopTimer() {
  if (timer) {
    KillTimer(timer);
    timer=0;
  }
}

UINT AffLog( LPVOID pP ) {
  Cinprogress* inp = (Cinprogress*) pP;
  if (inp != NULL) {
    inp->form.m_iplog=(CString) "No log report";
    inp->form.DoModal();
    inp->BackAffLog = NULL;
  }
  return 0;    // thread completed successfully
}

// log pour fichiers d'erreur et de log
void Cinprogress::OniplogLog() {
  Oniplog(0);
}
void Cinprogress::OniplogErr() {
  Oniplog(1);
}

void Cinprogress::Oniplog(int mode)  {
	char catbuff[CATBUFF_SIZE];
  if (!BackAffLog) {  // pas encore lancé
    strcpybuff(pathlog,dialog0->GetPath());
    if (strlen(pathlog)>0)
    if ((pathlog[strlen(pathlog)-1]!='/') && (pathlog[strlen(pathlog)-1]!='\\'))
      strcatbuff(pathlog,"/");
    // fichier log existe ou on est télécommandé par un !
    if ( (fexist(fconcat(catbuff,sizeof(catbuff),pathlog,"hts-err.txt")))
      || (fexist(fconcat(catbuff,sizeof(catbuff),pathlog,"hts-log.txt")))
      || (ShellOptions != NULL && ShellOptions->choixdeb[0]=='!') ) {
      if (mode)
        form.type_log=0;
      else
        form.type_log=1;
      strcpybuff(form.pathlog,pathlog);
      BackAffLog = AfxBeginThread(AffLog,this);
    } else {
      char s[1024];
      sprintf(s,LANG(LANG_H2 /*"No log files in %s!","Aucun fichier d'audit dans %s!"*/),pathlog);
      AfxMessageBox(s,MB_OK+MB_ICONEXCLAMATION);
    }
  }
}

void Cinprogress::OnViewTransfers() 
{
  StatsBuffer_info(0);
}

void Cinprogress::OnPause() 
{
	{
		WhttOptGuard guard;
		if (guard.live() == NULL)
			return;
	}
	/* The user's flag, not the engine's: a re-login may hold the engine paused too. */
	const BOOL paused = !WhttUserPause();

	WhttSetUserPause(paused);
	CMenu* m;
	if (m = AfxGetApp()->GetMainWnd()->GetMenu()) {
		if (paused)
			m->CheckMenuItem(ID_FILE_PAUSE,MF_CHECKED);
		else
			m->CheckMenuItem(ID_FILE_PAUSE,MF_UNCHECKED);
	}
}

LiveOptionBoxes::LiveOptionBoxes()
  : testall(FALSE), parseall(FALSE), link(FALSE), nopurge(FALSE), noerrpage(FALSE),
    external(FALSE), remtimeout(FALSE), remslow(FALSE) {
}

/* The box as typed, or DEF when it is empty. A negative DEF gives 0, because the
   command line takes no -1 and the engine reads 0 as no limit too. */
static CString boxOr(const CString &box, LLint def) {
  CString s = box;

  s.Trim();
  if (s.IsEmpty())
    s.Format(LLintP, def < 0 ? (LLint) 0 : def);
  return s;
}

void LiveOptionArgs(const LiveOptionBoxes &b, const httrackp *defaults,
                    CStringArray &args) {
  CString s;

  args.RemoveAll();
  args.Add(b.testall ? "-t" : "-t0");
  args.Add(b.parseall ? "-%P" : "-%P0");
  args.Add(b.link ? "-n" : "-n0");
  args.Add(b.nopurge ? "-X0" : "-X");
  args.Add(b.noerrpage ? "-o0" : "-o");
  args.Add(b.external ? "-x" : "-x0");
  s.Format("-H%d", (b.remtimeout ? 1 : 0) + (b.remslow ? 2 : 0));
  args.Add(s);
  args.Add("-c" + boxOr(b.sockets, defaults->maxsoc));
  args.Add("-m" + boxOr(b.othermax, defaults->maxfile_nonhtml) + ","
           + boxOr(b.maxhtml, defaults->maxfile_html));
  args.Add("-M" + boxOr(b.sizemax, defaults->maxsite));
  args.Add("-G" + boxOr(b.pausebytes, defaults->fragment));
  args.Add("-T" + boxOr(b.timeout, defaults->timeout));
  args.Add("-J" + boxOr(b.rateout, defaults->rateout));
  args.Add("-E" + boxOr(b.maxtime, defaults->maxtime));
  args.Add("-A" + boxOr(b.maxrate, defaults->maxrate));
  s = b.maxconn;
  s.Trim();
  if (s.IsEmpty())
    s.Format("%g", (double) defaults->maxconn);
  args.Add("-%c" + s);
  args.Add("-R" + boxOr(b.retry, defaults->retry));
  args.Add("-F" + (b.useragent.IsEmpty() ? CString(StringBuff(defaults->user_agent))
                                         : b.useragent));
}

CString SetLiveOptions(httrackp *live, CStringArray &applied, const CStringArray &after) {
  CString refused, lowered, report;

  if (applied.GetSize() < after.GetSize())
    applied.SetSize(after.GetSize());
  for(INT_PTR i = 0 ; i < after.GetSize() ; i++) {
    if (after[i] == applied[i])
      continue;
    char *arg = strdupt_utf8(after[i]);   // freet() nulls it, so not const
    const hts_live_result got =
      arg != NULL ? hts_set_live_option(live, arg) : HTS_LIVE_BAD_VALUE;
    freet(arg);
    switch (got) {
    case HTS_LIVE_OK:
    case HTS_LIVE_NOT_LIVE:     // the mirror ended meanwhile
      applied[i] = after[i];
      break;
    case HTS_LIVE_CLAMPED:
      applied[i] = after[i];
      lowered += "\r\n    " + after[i];
      break;
    default:
      refused += "\r\n    " + after[i];
      break;
    }
  }
  if (!refused.IsEmpty())
    report = "These options were refused and did not change:" + refused;
  if (!lowered.IsEmpty()) {
    CString caps;
    caps.Format("\r\nThe mirror now uses at most %d connections, %d bytes/s and "
                "%g new connections per second.",
                live->maxsoc, live->maxrate, (double) live->maxconn);
    if (!report.IsEmpty())
      report += "\r\n\r\n";
    report += "These options were lowered to the safety limits:" + lowered + caps;
  }
  return report;
}

LiveOptionBoxes liveOptionBoxesOf(const CMainTab &tab) {
  LiveOptionBoxes b;

  b.testall = tab.m_option1.m_testall;
  b.parseall = tab.m_option1.m_parseall;
  b.link = tab.m_option1.m_link;
  b.nopurge = tab.m_option2.m_nopurge;
  b.noerrpage = tab.m_option2.m_errpage;
  b.external = tab.m_option2.m_external;
  b.remtimeout = tab.m_option4.m_remt;
  b.remslow = tab.m_option4.m_rems;
  b.sockets = tab.m_option4.m_connexion;
  b.timeout = tab.m_option4.m_timeout;
  b.rateout = tab.m_option4.m_rate;
  b.retry = tab.m_option4.m_retry;
  b.othermax = tab.m_option5.m_othermax;
  b.maxhtml = tab.m_option5.m_maxhtml;
  b.sizemax = tab.m_option5.m_sizemax;
  b.pausebytes = tab.m_option5.m_pausebytes;
  b.maxtime = tab.m_option5.m_maxtime;
  b.maxrate = tab.m_option5.m_maxrate;
  b.maxconn = tab.m_option5.m_maxconn;
  // the value the start of a mirror would pass, so a refused one means the default
  b.useragent = optionValue(tab.m_option6.m_user, isUserAgentArgument);
  return b;
}

// modif options
void Cinprogress::OnModifyOpt() 
{
  //
  maintab->m_option1.modify=
    maintab->m_option2.modify=
    maintab->m_option3.modify=
    maintab->m_option7.modify=
    maintab->m_option8.modify=
    maintab->m_option9.modify=
    maintab->m_option11.modify=
    maintab->m_option10.modify=1;    // mode modification
  /* Cancel does not restore the pages here, as CShellApp::OptPannel does, so a rule
     typed and then cancelled would reach the engine on a later OK. */
  const CString savedRules = maintab->m_option7.m_url2;

  maintab->m_option7.m_rulesAtOpen = savedRules;

  httrackp *const defaults = hts_create_opt();
  assert(defaults->size_httrackp >= sizeof(httrackp));
  CStringArray after;
  // The boxes match the engine only before the first DoModal: Cancel leaves an edit in them.
  if (m_liveApplied.IsEmpty())
    LiveOptionArgs(liveOptionBoxesOf(*maintab), defaults, m_liveApplied);

  if (maintab->DoModal() == IDOK) {
    CString report;

    LiveOptionArgs(liveOptionBoxesOf(*maintab), defaults, after);
		{
			WhttOptGuard guard;
			httrackp *const live = guard.live();
			if (live != NULL) {
				report = SetLiveOptions(live, m_liveApplied, after);
				// replaces the whole box, so send only when it changed. A box the engine
				// refuses goes back, or it would promise rules the mirror does not have and
				// the next OK would see nothing to resend.
				if (maintab->m_option7.m_url2 != savedRules
				    && !setLiveScanRules(live, maintab->m_option7.m_url2))
					maintab->m_option7.m_url2 = savedRules;
			}
		}
    if (!report.IsEmpty())
      AfxMessageBox(report, MB_OK|MB_ICONEXCLAMATION);
  } else
    maintab->m_option7.m_url2 = savedRules;
  hts_free_opt(defaults);
  maintab->m_option1.modify=
    maintab->m_option2.modify=
    maintab->m_option3.modify=
    maintab->m_option7.modify=
    maintab->m_option8.modify=
    maintab->m_option9.modify=
    maintab->m_option11.modify=
    maintab->m_option10.modify=0;
}



// canceller un lien manuellement
void Cinprogress::StatsBuffer_cancel(int row) {
  t_DrawnTransfer drawn[NStatsBuffer];
  WHTT_LOCK();
  memcpy(drawn, m_drawn, sizeof(drawn));
  WHTT_UNLOCK();
  WhttOptGuard guard;
  httrackp *const opt = guard.live();
  switch (SkipDrawnRow(opt, drawn, NStatsBuffer, row, hts_cancel_transfer)) {
  case WHTT_SKIP_SCAN:
    if (hts_is_testing(opt))
      hts_cancel_test(opt);
    hts_cancel_parsing(opt);
    break;
  case WHTT_SKIP_REFUSED:
    ATLTRACE(__FUNCTION__ " : transfer %u in slot %d not queued\r\n", drawn[row].id, drawn[row].slot);
    break;
  default:
    break;
  }
}
void Cinprogress::StatsBuffer_info(int id) {
  WHTT_LOCK();
  if ((!termine) && (!termine_requested) && (inprogress->m_hWnd)) {
    if (SInfo.stat_time>0) {
      if (StatsBuffer[id].etat[0]) {
        CInfoUrl box;
        box.id=id;
        _Cinprogress_inst=&box;
        WHTT_UNLOCK();
        {
          box.DoModal();
          _Cinprogress_inst=NULL;
        }
        return;
      }
    }
  }
  WHTT_UNLOCK();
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
BOOL Cinprogress::OnToolTipNotify( UINT id, NMHDR * pNMHDR, LRESULT * pResult )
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
        // A whole URL on one line runs off the screen; a width makes the tip wrap.
        ::SendMessage(pNMHDR->hwndFrom, TTM_SETMAXTIPWIDTH, 0, 600);
        pTTT->lpszText = (LPSTR)st;
        pTTT->hinst = AfxGetResourceHandle();
        return(TRUE);
      }
    }
  }
  return(FALSE);
}
const char* Cinprogress::RowTip(int row)
{
  char url[HTS_URLMAXSIZE*4+8];
  url[0]='\0';
  m_tip[0]='\0';
  if (row < 0 || row >= NStatsBuffer)
    return m_tip;
  // Compose under the lock: the engine thread rewrites these fields on every refresh.
  WHTT_LOCK();
  if (StatsBuffer[row].etat[0] != '\0') {   // idle slot otherwise
    strncatbuff(url,StatsBuffer[row].url_adr,HTS_URLMAXSIZE*2-1);
    if (StatsBuffer[row].url_fil[0] != '/')
      strcatbuff(url,"/");
    strncatbuff(url,StatsBuffer[row].url_fil,HTS_URLMAXSIZE*2-1);
  }
  WHTT_UNLOCK();
  CopyTextUTF8ToCP(m_tip,sizeof(m_tip),url);   // engine strings are UTF-8, the tip is ANSI
  return m_tip;
}

const char* Cinprogress::GetTip(int ID)
{
  // Match against element[][], not the ID: the row IDs are not contiguous.
  for(int col=0 ; col<5 ; col++) {
    for(int row=0 ; row<NStatsBuffer ; row++) {
      if (element[col][row] != NULL && element[col][row]->m_hWnd != NULL
          && element[col][row]->GetDlgCtrlID() == ID) {
        if (col == 3)   // SKIP: row 0 also interrupts parsing
          return LANG(row == 0 ? LANG_H6 : LANG_H7);
        return RowTip(row);   // state, URL and filename cells: show what got clipped
      }
    }
  }
  return "";
}
// TOOL TIPS
// ------------------------------------------------------------



// Appel aide
void Cinprogress::OnHelpInfo2() {
  (void)OnHelpInfo(NULL);
}

BOOL Cinprogress::OnHelpInfo(HELPINFO* dummy) 
{
  //return CPropertyPage::OnHelpInfo(pHelpInfo);
  HtsHelper->Help();
  return true;
  //AfxGetApp()->WinHelp(0,HELP_FINDER);    // Index du fichier Hlp
  //return true;
}


int Cinprogress::OnCreate(LPCREATESTRUCT lpCreateStruct) 
{
	if (CPropertyPage::OnCreate(lpCreateStruct) == -1)
		return -1;

  // Drag&Drop
  drag=new CEasyDropTarget(this);
  if (drag->IsRegistered()) {
    drag->SetTextCallback(wm_CEasyDropTargetCallback);
  }
	
	return 0;
}


// Message from CEasyDropTarget
LRESULT Cinprogress::DragDropText(WPARAM wParam,LPARAM lParam) {
  if (lParam) {
    CString st=*((CString*) lParam);
    CLIPFORMAT cfFormat = (CLIPFORMAT) wParam;
    st=Wid1::TextToUrl(st,cfFormat);
    if (st=="")
      AfxMessageBox(LANG(LANG_DIAL11),MB_SYSTEMMODAL);
    else {
      CString aff=LANG(LANG_DIAL12);
      if (AfxMessageBox(aff+st,MB_SYSTEMMODAL|MB_YESNO|MB_ICONQUESTION)==IDYES) {
        BOOL added=FALSE;
        const BOOL holdForLogin=WhttReloginHolds();
        char** tab=CEasyDropTarget::StringToArray(st);
        {
          WhttOptGuard guard;
          httrackp *const opt = guard.live();
          if (tab != NULL && opt != NULL && hts_addurl(opt, tab)) {
            added=TRUE;
            /* Lets the add run, unless a login browser needs the crawl held. */
            if (!holdForLogin)
              hts_setpause(opt, 0);
          }
        }
        if (added) {
          int i=0;
          /* It polls without the guard, or the Sleep below stalls the mirror's end. */
          for(;;) {
            int pending;
            {
              WhttOptGuard guard;
              httrackp *const opt = guard.live();
              pending = (opt != NULL) ? hts_addurl(opt, NULL) : 0;
            }
            if (!pending || !(i<100))
              break;
            Sleep(100);
            i++;
          }
          if (!(i<100)) {
            {
              WhttOptGuard guard;
              httrackp *const opt = guard.live();
              if (opt != NULL)
                hts_resetaddurl(opt);
            }
            AfxMessageBox(LANG(LANG_DIAL13));
          }
          WhttApplyPause();      // restore any pause
        } else {
          AfxMessageBox(LANG(LANG_DIAL13));
        }
        if (tab != NULL)
          CEasyDropTarget::ReleaseStringToArray(tab);
        tab=NULL;
      }
    }
  }
  return 0;
}

/* How long the crawl waits for the engine to apply a re-login's reload. */
#define RELOGIN_RELOAD_WAIT_MS 30000

/* Writes one line into the running mirror's log, as hts_log_print() does. */
static void reloginLog(int type, const char *fmt, ...) {
  char line[1024];
  va_list args;

  va_start(args, fmt);
  _vsnprintf_s(line, sizeof(line), _TRUNCATE, fmt, args);
  va_end(args);
  WhttOptGuard guard;
  httrackp *const opt = guard.live();
  if (opt != NULL)
    hts_log_print(opt, type, "%s", line);
}

/* Opens the browser for each re-login the challenge hook asked for, rewrites the bundle,
   and has the engine reload it. The crawl stays paused until OnTimer() sees the reload. */
LRESULT Cinprogress::OnRelogin(WPARAM wParam,LPARAM lParam) {
  ReloginPrompt &p = m_reloginPrompt;

  /* The browser pumps messages, so a second post arrives while it is open. */
  if (m_reloginBusy)
    return 0;
  m_reloginBusy = TRUE;
  while (WhttReloginTake(&p)) {
    BrowserLoginHarvest got;
    char address[RELOGIN_URL_MAX];
    const char *const login = p.login[0] != '\0' ? p.login : NULL;
    const BrowserLoginState ready = browserLoginLoad();

    if (ready != BrowserLoginReady) {
      reloginLog(LOG_WARNING, "Login for %s not renewed: %s", p.bundle,
                 browserLoginWhy(ready));
      WhttReloginGiveUp(p.bundle);
      continue;
    }
    /* Reuse the first login's profile, so the user may still be signed in. */
    const WhttBrowserLoginResult result =
      browserLoginRun(AfxGetMainWnd()->m_hWnd, p.open,
                      browserLoginProfileDir(browserLoginUserDir(), GetCurrentProcessId()),
                      got);
    if (result != WhttBrowserLoginDone) {
      reloginLog(LOG_WARNING, "Login for %s not renewed: %s", p.bundle,
                 browserLoginRunWhy(result));
      WhttReloginGiveUp(p.bundle);
      continue;
    }
    /* The landed page may sit on another site, and would name another bundle. */
    if (!reloginBundleAddress(browserLoginUtf8(ShellOptions->url), p.bundle, address,
                              sizeof(address))) {
      reloginLog(LOG_WARNING, "Login for %s not renewed: no start address names it",
                 p.bundle);
      WhttReloginGiveUp(p.bundle);
      continue;
    }
    /* The engine writes the file it names before it says the name, so ask first. */
    const BrowserLoginBundleInfo named =
      browserLoginMakeBundle(got, BrowserLoginCheckOnly, CString(), address, login);
    if (named.ok && named.name != p.bundle) {
      reloginLog(LOG_WARNING, "Login for %s not renewed: the address names %s", p.bundle,
                 (LPCSTR) named.name);
      WhttReloginGiveUp(p.bundle);
      continue;
    }
    const BrowserLoginBundleInfo made = named.ok
      ? browserLoginMakeBundle(got, BrowserLoginWriteFile, dialog0->GetPath0(), address, login)
      : named;
    if (!made.ok) {
      reloginLog(LOG_WARNING, "Login for %s not renewed: %s", p.bundle,
                 (LPCSTR) made.error);
      WhttReloginGiveUp(p.bundle);
      continue;
    }
    /* Spend it first, or a login that does not hold would prompt for ever. The hold it
       sets ends in PollReloginReload(), or below when no reload was queued. */
    WhttReloginReloading(p.bundle);
    BOOL queued = FALSE;
    {
      WhttOptGuard guard;
      httrackp *const opt = guard.live();
      unsigned int done = 0;

      if (opt != NULL) {
        (void) hts_reload_status(opt, &done, NULL, 0);
        queued = hts_reload_bundles(opt) == HTS_LIVE_OK;
      }
      if (queued) {
        m_reloadWaiting = TRUE;
        m_reloadTarget = done + 1;
        m_reloadSince = GetTickCount();
      }
    }
    if (queued) {
      reloginLog(LOG_NOTICE, "Login for %s renewed, reloading it", p.bundle);
    } else {
      reloginLog(LOG_WARNING, "Login for %s renewed, but the crawl could not reload it",
                 p.bundle);
      if (!m_reloadWaiting)
        WhttReloginReloaded();
    }
  }
  m_reloginBusy = FALSE;
  return 0;
}

/* Resumes the crawl once the engine applied the re-login's reload, or gave up on it. */
void Cinprogress::PollReloginReload() {
  char error[256];
  unsigned int done = 0;
  BOOL loaded = TRUE, finished = TRUE;

  WhttResumeOrphanPause();
  if (!m_reloadWaiting)
    return;
  error[0] = '\0';
  {
    WhttOptGuard guard;
    httrackp *const opt = guard.live();

    if (opt != NULL) {
      loaded = hts_reload_status(opt, &done, error, sizeof(error)) ? TRUE : FALSE;
      finished = done >= m_reloadTarget;
    }
  }
  if (finished) {
    if (!loaded)
      reloginLog(LOG_WARNING, "Login reload failed: %s", error);
  } else if (GetTickCount() - m_reloadSince >= RELOGIN_RELOAD_WAIT_MS) {
    reloginLog(LOG_WARNING, "Login reload not applied after %d seconds",
               RELOGIN_RELOAD_WAIT_MS / 1000);
  } else {
    return;
  }
  m_reloadWaiting = FALSE;
  WhttReloginReloaded();
}

// Refresh
void Cinprogress::OnTimer(UINT_PTR nIDEvent) 
{
  WHTT_LOCK();
  if (!termine) {
    if (SInfo.refresh) {
      {
        WhttOptGuard guard;
        httrackp *const opt = guard.live();
        if (opt != NULL)
          hts_is_parsing(opt, 0);        // refresh demandé si en mode parsing
      }
      // while(INFILLMEM_LOCKED) Sleep(10);    // attendre au cas où
      if (!termine)
        inprogress_refresh();        // on refresh!
    }
    SInfo.ask_refresh=1;
  }
  WHTT_UNLOCK();
  PollReloginReload();
  CPropertyPage::OnTimer(nIDEvent);
}

BOOL Cinprogress::DestroyWindow() 
{
  StopTimer();
  WhttReloginSetWindow(NULL);
  inprogress=NULL;
  delete drag;
	return CPropertyPage::DestroyWindow();
}

// Fin

LRESULT Cinprogress::OnEndMirror(WPARAM /* wP*/, LPARAM /*lP*/) {
  // A panel open mid-mirror (Options, View transfers) runs a nested modal loop on
  // this thread; tearing the view down now would free it under a live DoModal().
  // Close it and re-post so teardown runs only after that loop has unwound.
  if (maintab != NULL && maintab->m_hWnd != NULL) {
    maintab->EndDialog(IDCANCEL);
    PostMessage(wm_MirrorFinished);
    return S_OK;
  }
  if (_Cinprogress_inst != NULL && _Cinprogress_inst->m_hWnd != NULL) {
    _Cinprogress_inst->EndDialog(IDCANCEL);
    PostMessage(wm_MirrorFinished);
    return S_OK;
  }

  //this_CSplitterFrame->SetNewView(0,1,RUNTIME_CLASS(Cinfoend));

  // Copie de trans.cpp
  this_CWizTab->ModifyStyle(WS_VISIBLE,0,0);
  this_CWizTab->RedrawWindow();
  //
  //{
  //  CWizTab* tmp;
  //  tmp=this_CWizTab;
  this_CWizTab=this_intCWizTab;
  //  this_CWizTab2=tmp;
  //}
  //
  this_CWizTab->ModifyStyle(0,WS_VISIBLE,0);
  this_CWizTab->ModifyStyle(WS_DISABLED,0,0);
  this_CSplitterFrame->RedrawWindow();
  // Fin de Copie de trans.cpp

  this_CWizTab->EndInProgress();
  if (IsWindow(this_Cinfoend->m_hWnd))
    SetDlgItemTextCP(this_Cinfoend, IDC_infoend,end_mirror_msg);

  /* The engine reconciles the cache generations at abort since #1636; deleting new.* here broke resume. */
  BOOL noConnection;
  {
    WhttOptGuard guard;
    noConnection = (guard.optIfAny() != NULL && hts_is_exiting(guard.optIfAny()) == 2);
  }
  if (noConnection) {     /* No connection! */
    AfxMessageBox(LANG_F22c );
  }
  return S_OK;
}

BOOL Cinprogress::OnQueryCancel( ) {
  OnStopall();
  //this_CSplitterFrame->SetNewView(0,1,RUNTIME_CLASS(CDialogContainer));
  return FALSE;
}


void Cinprogress::Oninphide() 
{
  /* Checked opens the panel. ModifyStyle takes (remove, add), which the old comments
     here had backwards. */
  int status=IsDlgButtonChecked(IDC_inphide);
  if (status) {
    GetDlgItem(IDC_STATIC_actions)->ModifyStyle(WS_DISABLED,0);
    GetDlgItem(IDC_STATIC_actions)->ModifyStyle(0,WS_VISIBLE);
  } else {
    GetDlgItem(IDC_STATIC_actions)->ModifyStyle(0,WS_DISABLED);
    GetDlgItem(IDC_STATIC_actions)->ModifyStyle(WS_VISIBLE,0);
  }
  ApplyRowVisibility();   // honours both this checkbox and how many rows fit
  RedrawWindow();
}

BOOL Cinprogress::OnSetActive() 
{
  WHTT_LOCATION("inprogress");
	return CPropertyPage::OnSetActive();
}

HBRUSH Cinprogress::OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor)
{
  const HBRUSH brush = WhttDarkCtlColor(pDC, pWnd, nCtlColor);

  return brush != NULL ? brush : CPropertyPage::OnCtlColor(pDC, pWnd, nCtlColor);
}
