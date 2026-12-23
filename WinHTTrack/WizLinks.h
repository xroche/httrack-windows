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
#if !defined(AFX_WIZLINKS_H__1D129B83_1981_11D2_A290_60D144C12802__INCLUDED_)
#define AFX_WIZLINKS_H__1D129B83_1981_11D2_A290_60D144C12802__INCLUDED_

#if _MSC_VER >= 1000
#pragma once
#endif // _MSC_VER >= 1000
// WizLinks.h : header file
//

/////////////////////////////////////////////////////////////////////////////
// WizLinks dialog

// Append to out the host scopes the engine offers for url, widest last, and return
// how many. None for an IP literal, so an empty menu is normal.
// Public only for --selftest.
int WizHostScopes(const char* url, CStringArray& out);

// Write into dst (one byte at least) the wizard answer for radio row lnk and scope
// row scope, -1 when unset. False, and dst emptied, if the pair means nothing.
// Public only for --selftest.
bool WizLinkAnswer(int lnk, int scope, char *dst, size_t dstsize);

// Return the catalog label fmt with its %s naming host. Public only for --selftest.
CString WizScopeLabel(const char *fmt, CString host);

class WizLinks : public CDialog
{
  // gestion timer flash
  bool wflag; 
  UINT_PTR tm;

// Construction
public:
	WizLinks(CWnd* pParent = NULL);   // standard constructor

// Dialog Data
	//{{AFX_DATA(WizLinks)
	enum { IDD = IDD_wizard_lnk };
	CComboBox	m_ctl_hostscope;
	int		m_lnk;
	int		m_scope;
	CString	m_url;
	//}}AFX_DATA


// Overrides
	// ClassWizard generated virtual function overrides
	//{{AFX_VIRTUAL(WizLinks)
	public:
	virtual INT_PTR DoModal();
	protected:
	virtual void DoDataExchange(CDataExchange* pDX);    // DDX/DDV support
	//}}AFX_VIRTUAL

// Implementation
protected:
	// Catalog labels of the exclude (IDC_ch7) and include (IDC_ch8) rows, empty in English.
	CString m_fmtExclude, m_fmtInclude;
	// Write the selected host into both labels.
	void UpdateScopeLabels();

	// Generated message map functions
	//{{AFX_MSG(WizLinks)
	afx_msg void Onskipall();
	virtual BOOL OnInitDialog();
	afx_msg void OnDestroy();
	afx_msg void OnTimer(UINT_PTR nIDEvent);
	afx_msg HBRUSH OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor);
	afx_msg void OnSelchangeHostscope();
	//}}AFX_MSG
	DECLARE_MESSAGE_MAP()
};

//{{AFX_INSERT_LOCATION}}
// Microsoft Developer Studio will insert additional declarations immediately before the previous line.

#endif // !defined(AFX_WIZLINKS_H__1D129B83_1981_11D2_A290_60D144C12802__INCLUDED_)
