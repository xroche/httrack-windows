/* ------------------------------------------------------------ */
/*
HTTrack Website Copier, Offline Browser for Windows and Unix
Copyright (C) 2026 Xavier Roche and other contributors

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


/* ------------------------------------------------------------ */
/* File: WinHTTrack subroutines:                                */
/*       the "Capture URL" proxy, run on a worker thread        */
/* Author: Xavier Roche                                         */
/* ------------------------------------------------------------ */

#ifndef WHTT_CATCH_SESSION_H
#define WHTT_CATCH_SESSION_H

/* One capture: the worker blocks in the engine's catch_url_sized() and touches nothing
   but this context, which the caller and the worker each hold one reference to. */
typedef struct CatchSession CatchSession;

/* Listens on loopback and starts the worker. ADR and PORT receive the address the
   browser must use as its proxy. Returns NULL on failure. UI thread only. */
CatchSession *catchSessionStart(char *adr, size_t adr_size, int *port);

/* Signaled once the worker is back from the engine. Owned by the session. */
HANDLE catchSessionDone(const CatchSession *s);

/* Has the worker returned? Once TRUE, catchSessionResult() may be called. */
BOOL catchSessionFinished(const CatchSession *s);

/* Unblocks the engine's accept() with a connection that sends nothing, then waits up to
   TIMEOUT_MS for the worker. Returns TRUE if it finished. */
BOOL catchSessionAbort(CatchSession *s, DWORD timeout_ms);

/* After the worker finished: TRUE if a request was captured. *URL is the captured URL,
   or on failure the browser's address when the engine read one. *DATA is the request. */
BOOL catchSessionResult(const CatchSession *s, const char **url, const char **data);

/* Drops the caller's reference. The worker may still hold its own. */
void catchSessionRelease(CatchSession *s);

/* Runs a capture and an abort over loopback, returning the number of checks or 0 with
   *ERR naming the failure. For --selftest and tools/catch-session-test.cpp. */
int catchSessionCheckCases(CString *err);

#endif
