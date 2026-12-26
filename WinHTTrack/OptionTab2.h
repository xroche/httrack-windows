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
#if !defined(AFX_OPTIONTAB2_H__E6FA3FE3_A5B5_11D3_A2B3_0000E84E7CA1__INCLUDED_)
#define AFX_OPTIONTAB2_H__E6FA3FE3_A5B5_11D3_A2B3_0000E84E7CA1__INCLUDED_

#if _MSC_VER >= 1000
#pragma once
#endif // _MSC_VER >= 1000

#include "BuildOptions.h"

// OptionTab2.h : header file
//

/////////////////////////////////////////////////////////////////////////////
// COptionTab2 dialog

#include "WndLayout.h"

class COptionTab2 : public CPropertyPage
{
	DECLARE_DYNCREATE(COptionTab2)

// Construction
public:
  void SetLangTitle(void);
	COptionTab2();
	~COptionTab2();
	CBuildOptions      Bopt;
  int modify;
  const char* GetTip(int id);


// Dialog Data
	//{{AFX_DATA(COptionTab2)
	enum { IDD = IDD_OPTION2 };
	CComboBox	m_ctl_build;
	CButton	m_buildopt;
	int		m_build;
	BOOL	m_dos;
	BOOL	m_errpage;
	BOOL	m_external;
	BOOL	m_nopurge;
	BOOL	m_hidepwd;
	BOOL	m_hidequery;
	BOOL	m_iso9660;
	BOOL	m_cleanurls;
	BOOL	m_keepext;
	//}}AFX_DATA


// Overrides
	// ClassWizard generate virtual function overrides
	//{{AFX_VIRTUAL(COptionTab2)
	protected:
	virtual void DoDataExchange(CDataExchange* pDX);    // DDX/DDV support
	virtual BOOL OnSetActive();
	//}}AFX_VIRTUAL

// Implementation
protected:
	CWndLayout m_layout;
	void BuildLayout();
	// Generated message map functions
	//{{AFX_MSG(COptionTab2)
	afx_msg void Onbuildopt();
	virtual BOOL OnInitDialog();
	afx_msg void OnSelchangebuild();
	afx_msg void OnNamingClicked();
	afx_msg void OnSize(UINT nType, int cx, int cy);
	afx_msg HBRUSH OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor);
	//}}AFX_MSG
  afx_msg BOOL OnToolTipNotify( UINT id, NMHDR * pNMHDR, LRESULT * pResult );
  /* Grey Clean URLs out while a setting the engine refuses it with is on, and say why. */
  void UpdateCleanUrls();
	DECLARE_MESSAGE_MAP()

};

//{{AFX_INSERT_LOCATION}}
// Microsoft Developer Studio will insert additional declarations immediately before the previous line.

#endif // !defined(AFX_OPTIONTAB2_H__E6FA3FE3_A5B5_11D3_A2B3_0000E84E7CA1__INCLUDED_)
