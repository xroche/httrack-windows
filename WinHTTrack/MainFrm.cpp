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
// mainfrm.cpp : implementation of the CMainFrame class
//


#include "stdafx.h"
#include "mainfrm.h"
#include "resource.h"
#include "Shell.h"
#include "DarkMode.h"
#include "browser-login.h"


IMPLEMENT_DYNCREATE(CMainFrame, CMDIFrameWnd)
BEGIN_MESSAGE_MAP(CMainFrame, CMDIFrameWnd)
	//{{AFX_MSG_MAP(CMainFrame)
	ON_WM_CREATE()
	ON_WM_CLOSE()
	ON_WM_QUERYENDSESSION()
	ON_WM_ENDSESSION()
	ON_WM_TIMER()
	//}}AFX_MSG_MAP
END_MESSAGE_MAP()

static UINT BASED_CODE buttons[] =
{
	// same order as in the bitmap 'toolbar.bmp'
	ID_FILE_NEW, ID_FILE_OPEN, ID_FILE_SAVE, 0,
	ID_EDIT_CUT, ID_EDIT_COPY, ID_EDIT_PASTE, 0,
	ID_FILE_PRINT, ID_APP_ABOUT,
};

static UINT BASED_CODE indicators[] =
{
	0, ID_INDICATOR_CAPS, ID_INDICATOR_NUM, ID_INDICATOR_SCRL,
};

int CMainFrame::OnCreate(LPCREATESTRUCT lpCreateStruct)
{
	if (CMDIFrameWnd::OnCreate(lpCreateStruct) == -1)
		return -1;

	WhttDarkInitWindow(this);

/*
	if (!m_wndToolBar.CreateEx(this, TBSTYLE_FLAT, WS_CHILD | WS_VISIBLE | CBRS_TOP
		| CBRS_GRIPPER | CBRS_TOOLTIPS | CBRS_FLYBY | CBRS_SIZE_DYNAMIC) ||
		!m_wndToolBar.LoadToolBar(IDR_MAINFRAME))
	{
		TRACE0("Failed to create toolbar\n");
		return -1;      // fail to create
	}
*/

	if (!m_wndStatusBar.Create(this) ||
		!m_wndStatusBar.SetIndicators(indicators,
		  sizeof(indicators)/sizeof(UINT)))
	{
		TRACE0("Failed to create status bar\n");
		return -1;      // fail to create
	}

	// TODO: Delete these three lines if you don't want the toolbar to
	//  be dockable
	/*
	m_wndToolBar.EnableDocking(CBRS_ALIGN_ANY);
  EnableDocking(CBRS_ALIGN_ANY);
	DockControlBar(&m_wndToolBar);
*/

  return 0;
}

/////////////////////////////////////////////////////////////////////////////
// Helpers for saving/restoring window state

static TCHAR BASED_CODE szSection[] = _T("Settings");
static TCHAR BASED_CODE szWindowPos[] = _T("WindowPos");
static TCHAR szFormat[] = _T("%u,%u,%d,%d,%d,%d,%d,%d,%d,%d");

static BOOL PASCAL NEAR ReadWindowPlacement(LPWINDOWPLACEMENT pwp)
{
	CString strBuffer = AfxGetApp()->GetProfileString(szSection, szWindowPos);
	if (strBuffer.IsEmpty())
		return FALSE;

	WINDOWPLACEMENT wp;
	int nRead = _stscanf(strBuffer, szFormat,
		&wp.flags, &wp.showCmd,
		&wp.ptMinPosition.x, &wp.ptMinPosition.y,
		&wp.ptMaxPosition.x, &wp.ptMaxPosition.y,
		&wp.rcNormalPosition.left, &wp.rcNormalPosition.top,
		&wp.rcNormalPosition.right, &wp.rcNormalPosition.bottom);

	if (nRead != 10)
		return FALSE;

	wp.length = sizeof wp;
	*pwp = wp;
	return TRUE;
}

static void PASCAL NEAR WriteWindowPlacement(LPWINDOWPLACEMENT pwp)
	// write a window placement to settings section of app's ini file
{
	TCHAR szBuffer[sizeof("-32767")*8 + sizeof("65535")*2];

	wsprintf(szBuffer, szFormat,
		pwp->flags, pwp->showCmd,
		pwp->ptMinPosition.x, pwp->ptMinPosition.y,
		pwp->ptMaxPosition.x, pwp->ptMaxPosition.y,
		pwp->rcNormalPosition.left, pwp->rcNormalPosition.top,
		pwp->rcNormalPosition.right, pwp->rcNormalPosition.bottom);
	AfxGetApp()->WriteProfileString(szSection, szWindowPos, szBuffer);
}

/////////////////////////////////////////////////////////////////////////////

void CMainFrame::InitialShowWindow(UINT nCmdShow)
{
	WINDOWPLACEMENT wp;
	if (!ReadWindowPlacement(&wp))
	{
		/* Maximized, but give the restored size something as well: with no explicit
		   rcNormalPosition the frame keeps CW_USEDEFAULT, so the first un-maximize
		   drops to a small window however large the screen is. */
		CRect work;
		if (!::SystemParametersInfo(SPI_GETWORKAREA, 0, &work, 0))
			work.SetRect(0, 0, ::GetSystemMetrics(SM_CXSCREEN), ::GetSystemMetrics(SM_CYSCREEN));
		CRect normal(0, 0, work.Width()*3/4, work.Height()*3/4);
		normal.OffsetRect(work.left + (work.Width() - normal.Width())/2,
		                  work.top + (work.Height() - normal.Height())/2);

		WINDOWPLACEMENT init;
		init.length = sizeof(init);
		init.flags = 0;
		init.showCmd = SW_SHOWMAXIMIZED;   /* by default, maximized */
		init.ptMinPosition = CPoint(-1, -1);
		init.ptMaxPosition = CPoint(-1, -1);
		init.rcNormalPosition = normal;
		SetWindowPlacement(&init);
		return;
	}
	if (nCmdShow != SW_SHOWNORMAL)
		wp.showCmd = nCmdShow;
	SetWindowPlacement(&wp);
	ShowWindow(wp.showCmd);
}

/* Ticks while a close waits for a browser login to end. */
#define LOGIN_TEARDOWN_TIMER 0x4c47
#define LOGIN_TEARDOWN_MS 50

void CMainFrame::OnClose()
{
	/* The login window is owned by this one, so it must end first. The timer, rather
	   than a wait, lets the login's own end run. */
	if (browserLoginBusy())
	{
		browserLoginCloseOpen();
		SetTimer(LOGIN_TEARDOWN_TIMER, LOGIN_TEARDOWN_MS, NULL);
		return;
	}
	/* A tick left armed would post a second close into the question below. */
	KillTimer(LOGIN_TEARDOWN_TIMER);
	// before it is destroyed, save the position of the window
	WINDOWPLACEMENT wp;
	wp.length = sizeof wp;
	if (GetWindowPlacement(&wp))
	{
		wp.flags = 0;
		if (IsZoomed())
			wp.flags |= WPF_RESTORETOMAXIMIZED;
		// and write it to the .INI file
		WriteWindowPlacement(&wp);
	}

  /* Ask question (exit) ? */
  if (
    (strcmp(WhttLocation,"FirstInfo") == 0)
    ||
    (strcmp(WhttLocation,"Wid1") == 0)
    ||
    (strcmp(WhttLocation,"Infoend") == 0)
    ) {
    /* Direct */
 	  CMDIFrameWnd::OnClose();
  } else {
    if (AfxMessageBox(LANG(LANG_J1),MB_OKCANCEL)==IDOK)
  	  CMDIFrameWnd::OnClose();
  }
}

/* A logoff otherwise kills the engine mid-write. Asked here, not at WM_ENDSESSION,
   because the engine's only unwind time is the rest of the shutdown sequence.
   A shutdown cancelled after this point still leaves the mirror stopping. */
BOOL CMainFrame::OnQueryEndSession()
{
	const BOOL ending = CMDIFrameWnd::OnQueryEndSession();
	SessionEndStop(ending);
	return ending;
}

/* Asks the login to close on each tick, then closes this window. */
void CMainFrame::OnTimer(UINT_PTR nIDEvent)
{
	if (nIDEvent != LOGIN_TEARDOWN_TIMER)
	{
		CMDIFrameWnd::OnTimer(nIDEvent);
		return;
	}
	if (browserLoginBusy())
	{
		browserLoginCloseOpen();
		return;
	}
	KillTimer(LOGIN_TEARDOWN_TIMER);
	PostMessage(WM_CLOSE);
}

void CMainFrame::OnEndSession(BOOL bEnding)
{
	if (bEnding)
		browserLoginCloseOpen();   /* best effort, because the process ends on return */
	SessionEndStop(bEnding);   /* the end that skipped the query */
	CMDIFrameWnd::OnEndSession(bEnding);
}
