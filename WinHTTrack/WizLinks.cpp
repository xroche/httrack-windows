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
// WizLinks.cpp : implementation file
//

#include "stdafx.h"
#include "Shell.h"
#include "WizLinks.h"
#include "DarkMode.h"

extern "C" {
  #include "httrack-library.h"
}

#ifdef _DEBUG
#define new DEBUG_NEW
#undef THIS_FILE
static char THIS_FILE[] = __FILE__;
#endif
extern HICON httrack_icon;

/////////////////////////////////////////////////////////////////////////////
// WizLinks dialog


int WizHostScopes(const char* url, CStringArray& out)
{
  char scope[HTS_URLMAXSIZE];
  int k;

  for(k=0 ; hts_wizard_host_scope(url, k, scope, sizeof(scope)) ; k++)
    out.Add(scope);
  return k;
}


bool WizLinkAnswer(int lnk, int scope, char *dst, size_t dstsize)
{
  /* Radio rows 0..5 of IDD_wizard_lnk; the engine has no answer 3. */
  static const char *const fixed[] = { "0", "1", "2", "4", "5", "6" };
  int n = -1;

  if (dstsize == 0)
    return false;
  dst[0] = '\0';
  if (lnk >= 0 && lnk < (int) (sizeof(fixed) / sizeof(*fixed)))
    n = _snprintf_s(dst, dstsize, _TRUNCATE, "%s", fixed[lnk]);
  /* The last two rows carry the scope combo's index; an empty menu disables them. */
  else if ((lnk == 6 || lnk == 7) && scope >= 0)
    n = _snprintf_s(dst, dstsize, _TRUNCATE, "%d",
                    (lnk == 6 ? HTS_WIZARD_SCOPE_EXCLUDE : HTS_WIZARD_SCOPE_INCLUDE) + scope);
  if (n < 0)     /* a truncated answer would be a valid-looking different one */
    dst[0] = '\0';
  return n >= 0;
}


WizLinks::WizLinks(CWnd* pParent /*=NULL*/)
	: CDialog(WizLinks::IDD, pParent)
{
	//{{AFX_DATA_INIT(WizLinks)
	m_lnk = -1;
	m_scope = -1;
	m_url = _T("");
	//}}AFX_DATA_INIT
}


void WizLinks::DoDataExchange(CDataExchange* pDX)
{
	CDialog::DoDataExchange(pDX);
	//{{AFX_DATA_MAP(WizLinks)
	DDX_Radio(pDX, IDC_ch1, m_lnk);
	DDX_Control(pDX, IDC_hostscope, m_ctl_hostscope);
	DDX_CBIndex(pDX, IDC_hostscope, m_scope);
	DDX_Text(pDX, IDC_URL, m_url);
	//}}AFX_DATA_MAP
}


BEGIN_MESSAGE_MAP(WizLinks, CDialog)
	//{{AFX_MSG_MAP(WizLinks)
	ON_BN_CLICKED(IDskipall, Onskipall)
	ON_WM_DESTROY()
	ON_WM_TIMER()
	ON_WM_CTLCOLOR()
	ON_CBN_SELCHANGE(IDC_hostscope, OnSelchangeHostscope)
	//}}AFX_MSG_MAP
	ON_COMMAND(ID_HELP, OnHelp)
END_MESSAGE_MAP()

/////////////////////////////////////////////////////////////////////////////
// WizLinks message handlers

void WizLinks::Onskipall() 
{
	// TODO: Add your control notification handler code here
  EndDialog(IDskipall);	
}

BOOL WizLinks::OnInitDialog() 
{
	CDialog::OnInitDialog();
	WhttDarkInitWindow(this);
	
  SetIcon(httrack_icon,false);
  SetIcon(httrack_icon,true);  
	
  tm=SetTimer(WM_TIMER,1000,NULL);
  SetForegroundWindow();   // yop en premier plan!

  // Patcher l'interface pour les Français ;-)
  if (LANG_T(-1)) {    // Patcher en français
    //SetDlgItemTextCP(this, ,"");
    SetWindowTextCP(this, LANG(LANG_M1)); // "Un lien a été détecté");
    SetDlgItemTextCP(this, IDC_STATIC_rule,LANG(LANG_M2)); // "Choisir une règle:");
    SetDlgItemTextCP(this, IDC_ch1,LANG(LANG_M3)); // "Ignorer ce lien");
    SetDlgItemTextCP(this, IDC_ch2,LANG(LANG_M4)); // "Ignorer répertoire");
    SetDlgItemTextCP(this, IDC_ch3,LANG(LANG_M5)); // "Ignorer domaine");
    SetDlgItemTextCP(this, IDC_ch4,LANG(LANG_M6)); // "Prendre cette page uniquement");
    SetDlgItemTextCP(this, IDC_ch5,LANG(LANG_M7)); // "Miroir du site");
    SetDlgItemTextCP(this, IDC_ch6,LANG(LANG_M8)); // "Miroir du domaine entier");
    SetDlgItemTextCP(this, IDskipall,LANG(LANG_M9)); // "Ignorer tout");
    m_fmtExclude = LANG(LANG_M11);   // "Ignore %s and every host below it"
    m_fmtInclude = LANG(LANG_M10);   // "Mirror %s and every host below it"
    SetDlgItemTextLang(this, IDOK,LANG(LANG_OK));
  }

  // The engine splits the host, so the menu and the filter it later applies agree.
  // The combo is unsorted, so its index is the engine's k.
  {
    CStringArray scopes;
    const int n = WizHostScopes((LPCTSTR) m_url, scopes);
    int k;

    for(k=0 ; k<n ; k++)
      if (m_ctl_hostscope.AddString(scopes[k]) < 0)   // a dropped label shifts every later index
        break;
    if (k == 0) {
      GetDlgItem(IDC_ch7)->EnableWindow(FALSE);
      GetDlgItem(IDC_ch8)->EnableWindow(FALSE);
      m_ctl_hostscope.EnableWindow(FALSE);
    } else {
      m_ctl_hostscope.SetCurSel(0);
      UpdateScopeLabels();
    }
  }

	return TRUE;  // return TRUE unless you set the focus to a control
	              // EXCEPTION: OCX Property Pages should return FALSE
}

CString WizScopeLabel(const char *fmt, CString host)
{
  CString label = fmt;

  host.Replace("&", "&&");      // else a '&' in the host underlines the next letter
  label.Replace("%s", host);
  return label;
}

void WizLinks::UpdateScopeLabels()
{
  CString host;

  if (m_fmtExclude.IsEmpty())   // English keeps the .rc captions
    return;
  m_ctl_hostscope.GetLBText(m_ctl_hostscope.GetCurSel(), host);
  SetDlgItemTextLang(this, IDC_ch7, WizScopeLabel(m_fmtExclude, host));
  SetDlgItemTextLang(this, IDC_ch8, WizScopeLabel(m_fmtInclude, host));
}

void WizLinks::OnSelchangeHostscope()
{
  UpdateScopeLabels();
}

void WizLinks::OnDestroy() 
{
  if (tm!=0) {
    KillTimer(tm); 
    tm=-1; 
  }
	CDialog::OnDestroy();
}

void WizLinks::OnTimer(UINT_PTR nIDEvent) 
{
  wflag=!wflag;
	FlashWindow(wflag);
	CDialog::OnTimer(nIDEvent);
}


INT_PTR WizLinks::DoModal() 
{
	// TODO: Add your specialized code here and/or call the base class
	
	return CDialog::DoModal();
}

HBRUSH WizLinks::OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor)
{
  const HBRUSH brush = WhttDarkCtlColor(pDC, pWnd, nCtlColor);

  return brush != NULL ? brush : CDialog::OnCtlColor(pDC, pWnd, nCtlColor);
}
