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
#if !defined(AFX_INPROGRESS_H__BAF427E1_1910_11D2_A290_502047C1F032__INCLUDED_)
#define AFX_INPROGRESS_H__BAF427E1_1910_11D2_A290_502047C1F032__INCLUDED_

#if _MSC_VER >= 1000
#pragma once
#endif // _MSC_VER >= 1000
// inprogress.h : header file
//

#include "Shell.h"
#include "iplog.h"
#include "EasyDropTarget.h"
#include "WndLayout.h"


/* The option boxes a running mirror can take, as the option pages hold them. */
struct LiveOptionBoxes {
  BOOL testall, parseall, link, nopurge, noerrpage, external, remtimeout, remslow;
  CString sockets, othermax, maxhtml, sizemax, pausebytes, timeout, rateout,
          maxtime, maxrate, maxconn, retry, useragent;
  LiveOptionBoxes();
};

/* Spell each box as one command-line option, in a fixed order. An empty box gives the
   value DEFAULTS (a fresh hts_create_opt()) holds, which the mirror would start with. */
void LiveOptionArgs(const LiveOptionBoxes &boxes, const httrackp *defaults,
                    CStringArray &args);

class CMainTab;
/* The boxes of TAB that a running mirror can take. */
LiveOptionBoxes liveOptionBoxesOf(const CMainTab &tab);

/* Send to LIVE each entry of AFTER that differs from APPLIED at the same index, one
   hts_set_live_option() call each, and copy into APPLIED every entry the engine did not
   refuse. The caller holds WhttOptGuard. Returns the text to show the user, empty when
   the engine took every option as typed. */
CString SetLiveOptions(httrackp *live, CStringArray &applied, const CStringArray &after);

/////////////////////////////////////////////////////////////////////////////
// Cinprogress dialog

class Cinprogress : public CPropertyPage
{
private:
  CEasyDropTarget* drag;
// Construction
public:
	Cinprogress();           // protected constructor used by dynamic creation
	DECLARE_DYNCREATE(Cinprogress)
public:
  void StatsBuffer_cancel(int row);
  void StatsBuffer_info(int id);
  void StopTimer();
  void PollReloginReload();
  CStringArray m_liveApplied;        // the live options as the engine last took them
  BOOL m_reloginBusy;                // a re-login browser is open
  ReloginPrompt m_reloginPrompt;     // the re-login OnRelogin() is handling
  BOOL m_reloadWaiting;              // the engine has a re-login reload to apply
  unsigned int m_reloadTarget;       // the reload count that means it did
  DWORD m_reloadSince;               // when the last reload was asked

  t_DrawnTransfer m_drawn[NStatsBuffer];  // what each row showed when painted, under WhttMutex
  CWnd* element[5][NStatsBuffer];    // ici 10=NStatsBuffer -- les éléments (status nom slide bouton)
  CWndLayout m_layout;               // anchors the row grid to the panel width
	//Cinprogress(CWnd* pParent = NULL);   // standard constructor
  CWinThread * BackAffLog;
  Ciplog form;
  char pathlog[256];

// Dialog Data
	//{{AFX_DATA(Cinprogress)
	enum { IDD = IDD_inprogress };
	CStatic	m_nn9;
	CStatic	m_nn8;
	CStatic	m_nn7;
	CStatic	m_nn6;
	CStatic	m_nn5;
	CStatic	m_nn4;
	CStatic	m_nn3;
	CStatic	m_nn2;
	CStatic	m_nn13;
	CStatic	m_nn12;
	CStatic	m_nn11;
	CStatic	m_nn10;
	CStatic	m_nn1;
	CStatic	m_nn0;
	CEdit	m_nm13;
	CEdit	m_nm12;
	CEdit	m_nm11;
	CEdit	m_nm10;
	CEdit	m_nm9;
	CEdit	m_nm8;
	CEdit	m_nm7;
	CEdit	m_nm6;
	CEdit	m_nm5;
	CEdit	m_nm4;
	CEdit	m_nm3;
	CEdit	m_nm2;
	CEdit	m_nm1;
	CEdit	m_nm0;
	CEdit	m_st13;
	CEdit	m_st12;
	CEdit	m_st11;
	CEdit	m_st10;
	CEdit	m_st9;
	CEdit	m_st8;
	CEdit	m_st7;
	CEdit	m_st6;
	CEdit	m_st5;
	CEdit	m_st4;
	CEdit	m_st3;
	CEdit	m_st2;
	CEdit	m_st1;
	CEdit	m_st0;
	CButton	m_sk0;
	CButton	m_sk1;
	CButton	m_sk2;
	CButton	m_sk3;
	CButton	m_sk4;
	CButton	m_sk5;
	CButton	m_sk6;
	CButton	m_sk7;
	CButton	m_sk8;
	CButton	m_sk9;
	CButton	m_sk10;
	CButton	m_sk11;
	CButton	m_sk12;
	CButton	m_sk13;
	CProgressCtrl	m_sl0;
	CProgressCtrl	m_sl1;
	CProgressCtrl	m_sl2;
	CProgressCtrl	m_sl3;
	CProgressCtrl	m_sl4;
	CProgressCtrl	m_sl5;
	CProgressCtrl	m_sl6;
	CProgressCtrl	m_sl7;
	CProgressCtrl	m_sl8;
	CProgressCtrl	m_sl9;
	CProgressCtrl	m_sl10;
	CProgressCtrl	m_sl11;
	CProgressCtrl	m_sl12;
	CProgressCtrl	m_sl13;
	BOOL	m_inphide;
	//}}AFX_DATA

// Overrides
	// ClassWizard generated virtual function overrides
	//{{AFX_VIRTUAL(Cinprogress)
	public:
	virtual BOOL DestroyWindow();
	virtual BOOL OnSetActive();
	protected:
	virtual void DoDataExchange(CDataExchange* pDX);    // DDX/DDV support
	//}}AFX_VIRTUAL

// Implementation
protected:
  const char* GetTip(int id);
  /* Untruncated URL of a transfer row, in the tooltip's codepage; empty if the row
     is idle. Valid until the next call. */
  const char* RowTip(int row);
  char m_tip[HTS_URLMAXSIZE*4];
  /* The transfer grid adapts to the panel height: rows that will not fit are hidden
     rather than making the whole panel scroll. Geometry is measured from the template
     at run time, so it stays right at any DPI. */
  int RowsThatFit(int cy) const;
  void ApplyRowVisibility();
  int m_rowTop, m_rowPitch, m_rowHeight;   /* first row's top, row spacing, row height */
  int m_groupTop, m_groupGap;              /* Actions frame top, and its gap under the last row */
  int m_bottomSlack;                       /* page height left below the Actions frame */
  int m_rowsShown;
  void OnHelpInfo2();
  UINT_PTR timer;
  void StartTimer();
  void OnStopall();

public:
	// Generated message map functions
	//{{AFX_MSG(Cinprogress)
	afx_msg void OnClose();
	afx_msg void Onsk0();
	afx_msg void Onsk1();
	afx_msg void Onsk2();
	afx_msg void Onsk3();
	afx_msg void Onsk4();
	afx_msg void Onsk5();
	afx_msg void Onsk6();
	afx_msg void Onsk7();
	afx_msg void Onsk8();
	afx_msg void Onsk9();
	afx_msg void OnEscape();
	afx_msg void Onipabout();
	afx_msg void OnDestroy();
	virtual BOOL OnInitDialog();
	afx_msg BOOL OnHelpInfo(HELPINFO* dummy);
	afx_msg void Onsk10();
	afx_msg void Onsk11();
	afx_msg void Onsk12();
	afx_msg void Onsk13();
	afx_msg int OnCreate(LPCREATESTRUCT lpCreateStruct);
	afx_msg void Onnm0();
	afx_msg void Onnm1();
	afx_msg void Onnm2();
	afx_msg void Onnm3();
	afx_msg void Onnm4();
	afx_msg void Onnm5();
	afx_msg void Onnm6();
	afx_msg void Onnm7();
	afx_msg void Onnm8();
	afx_msg void Onnm9();
	afx_msg void Onnm10();
	afx_msg void Onnm11();
	afx_msg void Onnm12();
	afx_msg void Onnm13();
	afx_msg void Onst0();
	afx_msg void Onst1();
	afx_msg void Onst2();
	afx_msg void Onst3();
	afx_msg void Onst4();
	afx_msg void Onst5();
	afx_msg void Onst6();
	afx_msg void Onst7();
	afx_msg void Onst8();
	afx_msg void Onst9();
	afx_msg void Onst10();
	afx_msg void Onst11();
	afx_msg void Onst12();
	afx_msg void Onst13();
	afx_msg void OnTimer(UINT_PTR nIDEvent);
	afx_msg void OnSize(UINT nType, int cx, int cy);
	afx_msg void Oninphide();
	afx_msg HBRUSH OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor);
	//}}AFX_MSG
  afx_msg LRESULT DragDropText(WPARAM wParam,LPARAM lParam);
  afx_msg LRESULT OnRelogin(WPARAM wParam,LPARAM lParam);
  afx_msg BOOL OnToolTipNotify( UINT id, NMHDR * pNMHDR, LRESULT * pResult );
  //afx_msg LONG IconRestore(HWND,UINT,WPARAM,LPARAM);
  afx_msg void OnPause();
  afx_msg void OnViewTransfers();
  afx_msg void OnModifyOpt();
  LRESULT OnEndMirror(WPARAM,LPARAM);
	DECLARE_MESSAGE_MAP()
  BOOL OnQueryCancel( );

  public:
	afx_msg void Oniplog(int);
	afx_msg void OniplogLog();
	afx_msg void OniplogErr();
};

//{{AFX_INSERT_LOCATION}}
// Microsoft Developer Studio will insert additional declarations immediately before the previous line.

#endif // !defined(AFX_INPROGRESS_H__BAF427E1_1910_11D2_A290_502047C1F032__INCLUDED_)
