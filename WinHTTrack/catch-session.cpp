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

/* CATCH_SESSION_TEST builds this off Windows for tools/catch-session-test.cpp. */
#ifdef CATCH_SESSION_TEST
#include "httrack-library.h"         /* first, so the engine's macros win over the stubs */
#include "htssafe.h"
#include "mfc-test-stubs.h"
#include "win32-thread-stubs.h"
#else
#include "stdafx.h"
extern "C" {
  #include "httrack-library.h"
  #include "htssafe.h"
}
#endif
#include "catch-session.h"

struct CatchSession {
  volatile LONG refs;                  // the caller's and the worker's
  T_SOC soc;
  HANDLE done;
  char adr[1024];
  int port;
  BOOL captured;
  char url[HTS_URLMAXSIZE*2];
  char method[32];
  char data[32768];
};

static void catchSessionUnref(CatchSession *s) {
  if (InterlockedDecrement(&s->refs) == 0) {
    CloseHandle(s->done);
    delete s;
  }
}

static DWORD WINAPI catchSessionRun(LPVOID arg) {
  CatchSession *s = (CatchSession *) arg;

  s->captured = catch_url_sized(s->soc, s->url, sizeof(s->url), s->method,
                                sizeof(s->method), s->data, sizeof(s->data)) ? TRUE : FALSE;
  closesocket(s->soc);
  SetEvent(s->done);
  catchSessionUnref(s);
  return 0;
}

// see catch-session.h
CatchSession *catchSessionStart(char *adr, size_t adr_size, int *port) {
  CatchSession *s = new CatchSession;
  HANDLE thread;

  memset(s, 0, sizeof(*s));
  s->refs = 2;
  s->soc = catch_url_init_std_sized(&s->port, s->adr, sizeof(s->adr));
  if (s->soc == INVALID_SOCKET) {
    delete s;
    return NULL;
  }
  s->done = CreateEvent(NULL, TRUE, FALSE, NULL);
  thread = s->done != NULL ? CreateThread(NULL, 0, catchSessionRun, s, 0, NULL) : NULL;
  if (thread == NULL) {
    closesocket(s->soc);
    if (s->done != NULL)
      CloseHandle(s->done);
    delete s;
    return NULL;
  }
  CloseHandle(thread);
  strlcpybuff(adr, s->adr, adr_size);
  *port = s->port;
  return s;
}

// see catch-session.h
HANDLE catchSessionDone(const CatchSession *s) {
  return s->done;
}

// see catch-session.h
BOOL catchSessionFinished(const CatchSession *s) {
  return WaitForSingleObject(s->done, 0) == WAIT_OBJECT_0;
}

/* Connects to the proxy at ADR and PORT. INVALID_SOCKET if nothing listens there. */
static T_SOC catchSessionConnect(const char *adr, int port) {
  struct addrinfo hints, *res = NULL;
  char sport[16];
  T_SOC c;

  memset(&hints, 0, sizeof(hints));
  hints.ai_family = AF_UNSPEC;
  hints.ai_socktype = SOCK_STREAM;
  hints.ai_flags = AI_NUMERICHOST | AI_NUMERICSERV;
  snprintf(sport, sizeof(sport), "%d", port);
  if (getaddrinfo(adr, sport, &hints, &res) != 0)
    return INVALID_SOCKET;
  c = (T_SOC) socket(res->ai_family, res->ai_socktype, res->ai_protocol);
  if (c != INVALID_SOCKET && connect(c, res->ai_addr, (int) res->ai_addrlen) != 0) {
    closesocket(c);
    c = INVALID_SOCKET;
  }
  freeaddrinfo(res);
  return c;
}

// see catch-session.h
BOOL catchSessionAbort(CatchSession *s, DWORD timeout_ms) {
  const T_SOC poke = catchSessionFinished(s) ? INVALID_SOCKET : catchSessionConnect(s->adr, s->port);
  BOOL finished;

  // Half-close, so the engine reads an empty request. A reset could fail accept(), which it retries forever.
  if (poke != INVALID_SOCKET)
    shutdown(poke, SD_SEND);
  finished = WaitForSingleObject(s->done, timeout_ms) == WAIT_OBJECT_0;
  if (poke != INVALID_SOCKET)
    closesocket(poke);
  return finished;
}

// see catch-session.h
BOOL catchSessionResult(const CatchSession *s, const char **url, const char **data) {
  *url = s->url;
  *data = s->data;
  return s->captured;
}

// see catch-session.h
void catchSessionRelease(CatchSession *s) {
  catchSessionUnref(s);
}

/* Plays the browser. Sends REQUEST, then reads until the proxy closes. */
static BOOL catchSessionSend(const char *adr, int port, const char *request) {
  char buf[512];
  const T_SOC c = catchSessionConnect(adr, port);
  BOOL sent = FALSE;

  if (c == INVALID_SOCKET)
    return FALSE;
  if (send(c, request, (int) strlen(request), 0) == (int) strlen(request)) {
    sent = TRUE;
    while(recv(c, buf, (int) sizeof(buf), 0) > 0) ;
  }
  closesocket(c);
  return sent;
}

/* Does anything still listen at ADR and PORT? Connects only, so a listener nobody
   accepts on cannot hang the caller. */
static BOOL catchSessionListening(const char *adr, int port) {
  const T_SOC c = catchSessionConnect(adr, port);

  if (c == INVALID_SOCKET)
    return FALSE;
  closesocket(c);
  return TRUE;
}

// see catch-session.h
int catchSessionCheckCases(CString *err) {
  char adr[1024];
  int port = 0;
  int nchecks = 0;
  const char *url, *data;
  CatchSession *s;

#define CATCH_CHECK(cond, what) do { \
    if (!(cond)) { *err = what; return 0; } \
    nchecks++; \
  } while(0)

  /* A browser's request is captured, and the worker reports it once done. */
  s = catchSessionStart(adr, sizeof(adr), &port);
  CATCH_CHECK(s != NULL, "capture: no proxy could listen");
  CATCH_CHECK(port > 0 && adr[0] != '\0', "capture: no proxy address");
  CATCH_CHECK(!catchSessionFinished(s), "capture: the worker finished with no browser");
  CATCH_CHECK(catchSessionSend(adr, port, "GET http://example.com/x HTTP/1.0\r\n\r\n"),
              "capture: the request could not be sent");
  CATCH_CHECK(WaitForSingleObject(catchSessionDone(s), 5000) == WAIT_OBJECT_0,
              "capture: the worker did not finish");
  CATCH_CHECK(catchSessionResult(s, &url, &data), "capture: the request was not captured");
  CATCH_CHECK(strcmp(url, "http://example.com/x") == 0, "capture: wrong URL");
  CATCH_CHECK(strncmp(data, "GET /x HTTP/1.0\r\n", 17) == 0, "capture: wrong request");
  CATCH_CHECK(!catchSessionListening(adr, port), "capture: the proxy still listens");
  catchSessionRelease(s);

  /* ABORT with no browser: the worker must come back, empty-handed. */
  s = catchSessionStart(adr, sizeof(adr), &port);
  CATCH_CHECK(s != NULL, "abort: no proxy could listen");
  CATCH_CHECK(WaitForSingleObject(catchSessionDone(s), 200) == WAIT_TIMEOUT,
              "abort: the worker finished with no browser");
  CATCH_CHECK(catchSessionAbort(s, 5000), "abort: the worker is still in accept()");
  CATCH_CHECK(catchSessionFinished(s), "abort: reported done before the worker was");
  CATCH_CHECK(!catchSessionResult(s, &url, &data), "abort: an empty request was captured");
  CATCH_CHECK(!catchSessionListening(adr, port), "abort: the proxy still listens");
  catchSessionRelease(s);

  /* The caller lets go first, as Oncapt does when its wait times out, so the worker frees. */
  s = catchSessionStart(adr, sizeof(adr), &port);
  CATCH_CHECK(s != NULL, "orphan: no proxy could listen");
  catchSessionRelease(s);
  CATCH_CHECK(catchSessionSend(adr, port, "GET http://example.com/y HTTP/1.0\r\n\r\n"),
              "orphan: the request could not be sent");
  {
    int i;

    for(i = 0 ; i < 50 && catchSessionListening(adr, port) ; i++)
      Sleep(100);
    CATCH_CHECK(i < 50, "orphan: the proxy still listens");
  }
#undef CATCH_CHECK
  return nchecks;
}
