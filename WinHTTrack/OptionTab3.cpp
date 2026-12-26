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
// OptionTab3.cpp : implementation file
//

#include "stdafx.h"
#include "Shell.h"
#include "OptionTab3.h"
#include "DarkMode.h"

#ifdef _DEBUG
#define new DEBUG_NEW
#undef THIS_FILE
static char THIS_FILE[] = __FILE__;
#endif

/////////////////////////////////////////////////////////////////////////////
// COptionTab3 property page

IMPLEMENT_DYNCREATE(COptionTab3, CPropertyPage)

/* Called again before each show: the page is built before a first run knows its
   language. The copy is page-owned, since a language change frees the hash string. */
void COptionTab3::SetLangTitle(void)
{
  const char *const title = LANG(LANG_IOPT3);
  /* English keeps the .rc caption, as it did when this ran only from the constructor. */
  if (LANG_T(-1) != 0 && title[0] != '\0') {
    m_strCaption = title;
    m_psp.pszTitle = m_strCaption;
    m_psp.dwFlags|=PSP_USETITLE;
  }
}

COptionTab3::COptionTab3() : CPropertyPage(COptionTab3::IDD)
{
  SetLangTitle();
  m_psp.dwFlags|=PSP_HASHELP;
  //
	//{{AFX_DATA_INIT(COptionTab3)
	m_filter = -1;
	m_travel = -1;
	m_travel2 = -1;
	m_windebug = FALSE;
	m_cache = FALSE;
	m_travel3 = -1;
	m_stripquery = _T("");
	m_typecheck = TYPECHECK_DEFAULT;
	//}}AFX_DATA_INIT
  // only the modify-on-the-fly path ever writes it, and OnInitDialog reads it
  modify = 0;
}

COptionTab3::~COptionTab3()
{
}

void COptionTab3::DoDataExchange(CDataExchange* pDX)
{
	CPropertyPage::DoDataExchange(pDX);
	//{{AFX_DATA_MAP(COptionTab3)
	DDX_Control(pDX, IDC_travel3, m_ctl_travel3);
	DDX_Control(pDX, IDC_travel2, m_ctl_travel2);
	DDX_Control(pDX, IDC_travel, m_ctl_travel);
	DDX_Control(pDX, IDC_filter, m_ctl_filter);
	DDX_CBIndex(pDX, IDC_filter, m_filter);
	DDX_CBIndex(pDX, IDC_travel, m_travel);
	DDX_CBIndex(pDX, IDC_travel2, m_travel2);
	DDX_Check(pDX, IDC_windebug, m_windebug);
	DDX_Check(pDX, IDC_Cache, m_cache);
	DDX_CBIndex(pDX, IDC_travel3, m_travel3);
	DDX_Text(pDX, IDC_stripquery, m_stripquery);
	DDX_CBIndex(pDX, IDC_typecheck, m_typecheck);
	//}}AFX_DATA_MAP
}


BEGIN_MESSAGE_MAP(COptionTab3, CPropertyPage)
	//{{AFX_MSG_MAP(COptionTab3)
	ON_WM_SIZE()
	ON_WM_CTLCOLOR()
	//}}AFX_MSG_MAP
  ON_NOTIFY_EX( TTN_NEEDTEXT, 0, OnToolTipNotify )
END_MESSAGE_MAP()

/////////////////////////////////////////////////////////////////////////////
// COptionTab3 message handlers

BOOL COptionTab3::OnInitDialog() 
{
	CPropertyPage::OnInitDialog();
	WhttDarkInitWindow(this);
  BuildLayout();
  EnableToolTips(true);     // TOOL TIPS
	
  // mode modif à la volée
  if (modify==1) {
    GetDlgItem(IDC_Cache)   ->ModifyStyle(0,WS_DISABLED);
    GetDlgItem(IDC_filter)  ->ModifyStyle(0,WS_DISABLED);
    GetDlgItem(IDC_travel)  ->ModifyStyle(0,WS_DISABLED);
    GetDlgItem(IDC_travel2) ->ModifyStyle(0,WS_DISABLED);
    GetDlgItem(IDC_travel3) ->ModifyStyle(0,WS_DISABLED);
    GetDlgItem(IDC_STATIC_warning) ->ModifyStyle(0,WS_DISABLED);
    GetDlgItem(IDC_STATIC_primf)   ->ModifyStyle(0,WS_DISABLED);
    GetDlgItem(IDC_STATIC_travel)  ->ModifyStyle(0,WS_DISABLED);
    GetDlgItem(IDC_STATIC_travel2) ->ModifyStyle(0,WS_DISABLED);
    GetDlgItem(IDC_stripquery)     ->ModifyStyle(0,WS_DISABLED);
    GetDlgItem(IDC_STATIC_stripquery)->ModifyStyle(0,WS_DISABLED);
    GetDlgItem(IDC_typecheck)      ->ModifyStyle(0,WS_DISABLED);
    GetDlgItem(IDC_STATIC_typecheck)->ModifyStyle(0,WS_DISABLED);
  } else {
    GetDlgItem(IDC_Cache)   ->ModifyStyle(WS_DISABLED,0);
    GetDlgItem(IDC_filter)  ->ModifyStyle(WS_DISABLED,0);
    GetDlgItem(IDC_travel)  ->ModifyStyle(WS_DISABLED,0);
    GetDlgItem(IDC_travel2) ->ModifyStyle(WS_DISABLED,0);
    GetDlgItem(IDC_STATIC_warning) ->ModifyStyle(WS_DISABLED,0);
    GetDlgItem(IDC_STATIC_primf)   ->ModifyStyle(WS_DISABLED,0);
    GetDlgItem(IDC_STATIC_travel)  ->ModifyStyle(WS_DISABLED,0);
    GetDlgItem(IDC_STATIC_travel2) ->ModifyStyle(WS_DISABLED,0);
    GetDlgItem(IDC_STATIC_travel3) ->ModifyStyle(WS_DISABLED,0);
    GetDlgItem(IDC_stripquery)     ->ModifyStyle(WS_DISABLED,0);
    GetDlgItem(IDC_STATIC_stripquery)->ModifyStyle(WS_DISABLED,0);
    GetDlgItem(IDC_typecheck)      ->ModifyStyle(WS_DISABLED,0);
    GetDlgItem(IDC_STATIC_typecheck)->ModifyStyle(WS_DISABLED,0);
  }
  
  // Patcher l'interface pour les Français ;-)
  if (LANG_T(-1)) {    // Patcher en français
    SetDlgItemTextCP(this, IDC_Cache,LANG(LANG_I34)); // "Utiliser un cache");
    SetDlgItemTextCP(this, IDC_STATIC_primf,LANG(LANG_I39)); // "Filtre primaire");
    SetDlgItemTextCP(this, IDC_STATIC_travel,LANG(LANG_I40)); // "Mode de parcours");
    SetDlgItemTextCP(this, IDC_STATIC_travel2,LANG(LANG_I40b)); // "Mode de parcours");
    SetDlgItemTextCP(this, IDC_STATIC_warning,LANG(LANG_I40c));
    SetDlgItemTextCP(this, IDC_STATIC_travel3,LANG(LANG_I40e));
    SetDlgItemTextCP(this, IDC_STATIC_stripquery,LANG(LANG_STRIPQUERY));
    SetDlgItemTextCP(this, IDC_windebug,LANG_I40d);  // Activate debug mode (winhttrack.log)
    SetCombo(this,IDC_filter,LISTDEF_4);
    SetCombo(this,IDC_travel,LISTDEF_5);
    SetCombo(this,IDC_travel2,LISTDEF_6);
    SetCombo(this,IDC_travel3,LISTDEF_11);
  }

  // in every language, because the .rc holds no entries for it; DDX selected an empty combo
  SetDlgItemTextLang(this, IDC_STATIC_typecheck, LANG_TYPECHECK);
  SetCombo(this, IDC_typecheck, LANG_TYPECHECKLIST);
  ((CComboBox *) GetDlgItem(IDC_typecheck))->SetCurSel(m_typecheck);
	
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
BOOL COptionTab3::OnToolTipNotify( UINT id, NMHDR * pNMHDR, LRESULT * pResult )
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
const char* COptionTab3::GetTip(int ID)
{
  switch(ID) {
    case IDC_Cache:   return LANG(LANG_I5); break; // "Use a cache for updates and retries","Utiliser un cache pour les mise à jour et reprises"); break;
    case IDC_filter:  return LANG(LANG_I10); break; // "Select file types to be saved on disk","Sélection des types de fichier à sauver"); break;
    case IDC_travel:  return LANG(LANG_I11); break; // "Select the travel direction in the site","Sélection de la direction du miroir"); break;
    case IDC_travel2:  return LANG(LANG_I11b); break; // "Select the travel direction in the site","Sélection de la direction du miroir"); break;
    case IDC_travel3:  return LANG(LANG_I11c); break;
    case IDC_windebug: return LANG_I1h; break;
    case IDC_stripquery: return LANG(LANG_STRIPQUERYTIP); break;
    case IDC_typecheck: return LANG_TYPECHECKTIP;
  }
  return "";
}
// TOOL TIPS
// ------------------------------------------------------------


void COptionTab3::BuildLayout()
{
  /* Two columns, each taking half the extra width. */
  m_layout.Reset(this);
  m_layout.AddId(this, IDC_STATIC_warning, 0, 100);
  m_layout.AddId(this, IDC_filter, 0, 50);
  m_layout.AddId(this, IDC_travel, 0, 50);
  m_layout.AddId(this, IDC_travel3, 0, 50);
  m_layout.AddId(this, IDC_STATIC_travel2, 50, 50);
  m_layout.AddId(this, IDC_travel2, 50, 50);
  m_layout.AddId(this, IDC_STATIC_stripquery, 50, 50);
  m_layout.AddId(this, IDC_stripquery, 50, 50);
}

void COptionTab3::OnSize(UINT nType, int cx, int cy)
{
  CPropertyPage::OnSize(nType, cx, cy);
  m_layout.Apply(cx, cy);
}

HBRUSH COptionTab3::OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor)
{
  const HBRUSH brush = WhttDarkCtlColor(pDC, pWnd, nCtlColor);

  return brush != NULL ? brush : CPropertyPage::OnCtlColor(pDC, pWnd, nCtlColor);
}
