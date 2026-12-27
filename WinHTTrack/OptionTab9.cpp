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
// OptionTab9.cpp : implementation file
//

#include "stdafx.h"
#include "Shell.h"
#include "OptionTab9.h"
#include "DarkMode.h"

#ifdef _DEBUG
#define new DEBUG_NEW
#undef THIS_FILE
static char THIS_FILE[] = __FILE__;
#endif

/////////////////////////////////////////////////////////////////////////////
// COptionTab9 property page

IMPLEMENT_DYNCREATE(COptionTab9, CPropertyPage)

/* Called again before each show: the page is built before a first run knows its
   language. The copy is page-owned, since a language change frees the hash string. */
void COptionTab9::SetLangTitle(void)
{
  const char *const title = LANG(LANG_IOPT9);
  /* English keeps the .rc caption, as it did when this ran only from the constructor. */
  if (LANG_T(-1) != 0 && title[0] != '\0') {
    m_strCaption = title;
    m_psp.pszTitle = m_strCaption;
    m_psp.dwFlags|=PSP_USETITLE;
  }
}

COptionTab9::COptionTab9() : CPropertyPage(COptionTab9::IDD)
{
  SetLangTitle();
  m_psp.dwFlags|=PSP_HASHELP;
  //
	//{{AFX_DATA_INIT(COptionTab9)
	m_index = FALSE;
	m_logf = FALSE;
	m_Cache2 = FALSE;
	m_logtype = -1;
	m_norecatch = FALSE;
	m_index2 = FALSE;
	m_index_mail = FALSE;
	m_warc = FALSE;
	m_warccdx = FALSE;
	m_wacz = FALSE;
	m_singlefile = FALSE;
	m_singlefilemax = _T("");
	m_changes = FALSE;
	m_warcmaxsize = _T("");
	m_manifest = FALSE;
	m_events = FALSE;
	//}}AFX_DATA_INIT
  // only the modify-on-the-fly path ever writes it, and OnInitDialog reads it
  modify = 0;
}

COptionTab9::~COptionTab9()
{
}

void COptionTab9::DoDataExchange(CDataExchange* pDX)
{
	CPropertyPage::DoDataExchange(pDX);
	//{{AFX_DATA_MAP(COptionTab9)
	DDX_Check(pDX, IDC_index, m_index);
	DDX_Check(pDX, IDC_logf, m_logf);
	DDX_Check(pDX, IDC_Cache2, m_Cache2);
	DDX_CBIndex(pDX, IDC_logtype, m_logtype);
	DDX_Check(pDX, IDC_norecatch, m_norecatch);
	DDX_Check(pDX, IDC_index2, m_index2);
	DDX_Check(pDX, IDC_index_mail, m_index_mail);
	DDX_Check(pDX, IDC_warc, m_warc);
	DDX_Check(pDX, IDC_warccdx, m_warccdx);
	DDX_Check(pDX, IDC_wacz, m_wacz);
	DDX_Check(pDX, IDC_singlefile, m_singlefile);
	DDX_Text(pDX, IDC_singlefilemax, m_singlefilemax);
	DDV_MaxChars(pDX, m_singlefilemax, 19);  // an LLint byte count is 19 digits at most
	DDX_Check(pDX, IDC_changes, m_changes);
	DDX_Text(pDX, IDC_warcmaxsize, m_warcmaxsize);
	DDV_MaxChars(pDX, m_warcmaxsize, 19);  // an LLint byte count is 19 digits at most
	DDX_Check(pDX, IDC_manifest, m_manifest);
	DDX_Check(pDX, IDC_events, m_events);
	//}}AFX_DATA_MAP
}


BEGIN_MESSAGE_MAP(COptionTab9, CPropertyPage)
	//{{AFX_MSG_MAP(COptionTab9)
	ON_WM_CTLCOLOR()
	//}}AFX_MSG_MAP
  ON_NOTIFY_EX( TTN_NEEDTEXT, 0, OnToolTipNotify )
  ON_BN_CLICKED(IDC_warc, OnGateClicked)
  ON_BN_CLICKED(IDC_singlefile, OnGateClicked)
END_MESSAGE_MAP()

/////////////////////////////////////////////////////////////////////////////
// COptionTab9 message handlers

void COptionTab9::OnGateClicked() 
{
  UpdateGatedControls();
}

// see OptionTab9.h
void COptionTab9::UpdateGatedControls() 
{
  if (modify == 1)   // a running mirror already disabled the whole page
    return;

  const BOOL warc = IsDlgButtonChecked(IDC_warc);
  const BOOL singlefile = IsDlgButtonChecked(IDC_singlefile);

  // EnableWindow, not the ModifyStyle above: this one runs with the page on screen
  GetDlgItem(IDC_warccdx)->EnableWindow(warc);
  GetDlgItem(IDC_wacz)->EnableWindow(warc);
  GetDlgItem(IDC_warcmaxsize)->EnableWindow(warc);
  GetDlgItem(IDC_STATIC_warcmaxsize)->EnableWindow(warc);
  GetDlgItem(IDC_manifest)->EnableWindow(!singlefile);
  GetDlgItem(IDC_index_mail)->EnableWindow(!singlefile);
  GetDlgItem(IDC_singlefilemax)->EnableWindow(singlefile);
  GetDlgItem(IDC_STATIC_singlefilemax)->EnableWindow(singlefile);
}

BOOL COptionTab9::OnInitDialog() 
{
	CDialog::OnInitDialog();
	WhttDarkInitWindow(this);
  EnableToolTips(true);     // TOOL TIPS

  if (LANG_T(-1)) {    // Patcher en français
    SetDlgItemTextCP(this, IDC_index,LANG(LANG_I35)); // "Faire un index");
    SetDlgItemTextCP(this, IDC_index2,LANG(LANG_I35b));
    SetDlgItemTextCP(this, IDC_index_mail,LANG(LANG_I35c));
    SetDlgItemTextCP(this, IDC_logf,LANG(LANG_I36)); // "Fichiers d'audit");
    SetDlgItemTextCP(this, IDC_Cache2,LANG(LANG_I61));
    SetDlgItemTextCP(this, IDC_norecatch,LANG(LANG_I34b));
    SetDlgItemTextLang(this, IDC_warc,LANG(LANG_WARC));
    SetDlgItemTextLang(this, IDC_warccdx,LANG(LANG_WARCCDX));
    SetDlgItemTextLang(this, IDC_wacz,LANG(LANG_WACZ));
    SetDlgItemTextLang(this, IDC_singlefile,LANG(LANG_SINGLEFILE));
    SetDlgItemTextLang(this, IDC_STATIC_singlefilemax,LANG(LANG_SINGLEFILEMAX));
    SetDlgItemTextLang(this, IDC_changes,LANG(LANG_CHANGES));
    SetCombo(this,IDC_logtype,LISTDEF_9);
  }  

  // mode modif à la volée
  if (modify==1) {
    GetDlgItem(IDC_norecatch)->ModifyStyle(0,WS_DISABLED);
    GetDlgItem(IDC_index)   ->ModifyStyle(0,WS_DISABLED);
    GetDlgItem(IDC_index2)  ->ModifyStyle(0,WS_DISABLED);
    GetDlgItem(IDC_index_mail)->ModifyStyle(0,WS_DISABLED);
    GetDlgItem(IDC_logf)    ->ModifyStyle(0,WS_DISABLED);
    GetDlgItem(IDC_Cache2)  ->ModifyStyle(0,WS_DISABLED);
    GetDlgItem(IDC_warc)    ->ModifyStyle(0,WS_DISABLED);
    GetDlgItem(IDC_warccdx) ->ModifyStyle(0,WS_DISABLED);
    GetDlgItem(IDC_wacz)    ->ModifyStyle(0,WS_DISABLED);
    GetDlgItem(IDC_singlefile)->ModifyStyle(0,WS_DISABLED);
    GetDlgItem(IDC_singlefilemax)->ModifyStyle(0,WS_DISABLED);
    GetDlgItem(IDC_STATIC_singlefilemax)->ModifyStyle(0,WS_DISABLED);
    GetDlgItem(IDC_changes) ->ModifyStyle(0,WS_DISABLED);
    GetDlgItem(IDC_logtype) ->ModifyStyle(0,WS_DISABLED);
    GetDlgItem(IDC_warcmaxsize)->ModifyStyle(0,WS_DISABLED);
    GetDlgItem(IDC_STATIC_warcmaxsize)->ModifyStyle(0,WS_DISABLED);
    GetDlgItem(IDC_manifest)->ModifyStyle(0,WS_DISABLED);
    GetDlgItem(IDC_events)  ->ModifyStyle(0,WS_DISABLED);
  } else {
    GetDlgItem(IDC_norecatch)->ModifyStyle(WS_DISABLED,0);
    GetDlgItem(IDC_index)   ->ModifyStyle(WS_DISABLED,0);
    GetDlgItem(IDC_index2)  ->ModifyStyle(WS_DISABLED,0);
    GetDlgItem(IDC_index_mail)->ModifyStyle(WS_DISABLED,0);
    GetDlgItem(IDC_logf)    ->ModifyStyle(WS_DISABLED,0);
    GetDlgItem(IDC_Cache2)  ->ModifyStyle(WS_DISABLED,0);
    GetDlgItem(IDC_warc)    ->ModifyStyle(WS_DISABLED,0);
    GetDlgItem(IDC_warccdx) ->ModifyStyle(WS_DISABLED,0);
    GetDlgItem(IDC_wacz)    ->ModifyStyle(WS_DISABLED,0);
    GetDlgItem(IDC_singlefile)->ModifyStyle(WS_DISABLED,0);
    GetDlgItem(IDC_singlefilemax)->ModifyStyle(WS_DISABLED,0);
    GetDlgItem(IDC_STATIC_singlefilemax)->ModifyStyle(WS_DISABLED,0);
    GetDlgItem(IDC_changes) ->ModifyStyle(WS_DISABLED,0);
    GetDlgItem(IDC_logtype) ->ModifyStyle(WS_DISABLED,0);
    GetDlgItem(IDC_warcmaxsize)->ModifyStyle(WS_DISABLED,0);
    GetDlgItem(IDC_STATIC_warcmaxsize)->ModifyStyle(WS_DISABLED,0);
    GetDlgItem(IDC_manifest)->ModifyStyle(WS_DISABLED,0);
    GetDlgItem(IDC_events)  ->ModifyStyle(WS_DISABLED,0);
  }

  // after the LANG_T(-1) block, which would overwrite them
  SetDlgItemTextLang(this, IDC_STATIC_warcmaxsize, LANG_WARCMAXSIZE);
  SetDlgItemTextLang(this, IDC_manifest, LANG_MANIFEST);
  SetDlgItemTextLang(this, IDC_events, LANG_EVENTS);

  UpdateGatedControls();

	return TRUE;  // return TRUE unless you set the focus to a control
	              // EXCEPTION: OCX Property Pages should return FALSE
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
BOOL COptionTab9::OnToolTipNotify( UINT id, NMHDR * pNMHDR, LRESULT * pResult )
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
const char* COptionTab9::GetTip(int ID)
{
  switch(ID) {
    case IDC_norecatch: return LANG(LANG_I5b); break;
    case IDC_index:   return LANG(LANG_I6); break; // "Create a start page","Générer une page de départ"); break;
    case IDC_index2:   return LANG(LANG_I6b); break; // "Create a start page","Générer une page de départ"); break;
    case IDC_index_mail:   // the manifest's text fits: "Not available with self-contained pages."
      return (modify != 1 && !GetDlgItem(IDC_index_mail)->IsWindowEnabled())
        ? LANG(LANG_MANIFESTBLOCKED) : LANG(LANG_I6c); break;
    case IDC_logf:    return LANG(LANG_I7); break; // "Create log files for error and info report","Générer des fichiers d'audit pour les erreurs et les messages"); break;
    case IDC_Cache2:  return LANG(LANG_I1e); break;
    case IDC_warc:    return LANG(LANG_WARCTIP); break;
    case IDC_warccdx: return LANG(LANG_WARCCDXTIP); break;
    case IDC_wacz:    return LANG(LANG_WACZTIP); break;
    case IDC_singlefile: return LANG(LANG_SINGLEFILETIP); break;
    case IDC_singlefilemax: return LANG(LANG_SINGLEFILEMAXTIP); break;
    case IDC_changes: return LANG(LANG_CHANGESTIP); break;
    case IDC_logtype: return LANG(LANG_I1f); break;
    case IDC_warcmaxsize: return LANG(LANG_WARCMAXSIZETIP); break;
    case IDC_manifest:   // MFC still shows a tip over a disabled control
      return (modify != 1 && !GetDlgItem(IDC_manifest)->IsWindowEnabled())
        ? LANG(LANG_MANIFESTBLOCKED) : LANG(LANG_MANIFESTTIP); break;
    case IDC_events: return LANG(LANG_EVENTSTIP); break;
  }
  return "";
}
// TOOL TIPS
// ------------------------------------------------------------

HBRUSH COptionTab9::OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor)
{
  const HBRUSH brush = WhttDarkCtlColor(pDC, pWnd, nCtlColor);

  return brush != NULL ? brush : CPropertyPage::OnCtlColor(pDC, pWnd, nCtlColor);
}
