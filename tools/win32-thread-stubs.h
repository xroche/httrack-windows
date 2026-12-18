/* SPDX-License-Identifier: GPL-3.0-or-later
   Copyright (C) 2026 Xavier Roche and other contributors

   The Win32 threads, events and sockets WinHTTrack/catch-session.cpp uses, over pthreads
   and BSD sockets, for tools/catch-session-test.cpp. Only a manual-reset event is
   reproduced, because that is the only kind the session creates. */

#ifndef WIN32_THREAD_STUBS_H
#define WIN32_THREAD_STUBS_H

#include <errno.h>
#include <netdb.h>
#include <pthread.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

typedef long LONG;
typedef unsigned long DWORD;
typedef void *LPVOID;
#define WINAPI
#define WAIT_OBJECT_0 0
#define WAIT_TIMEOUT 258
#define SD_SEND SHUT_WR
#define closesocket(s) close(s)
#define InterlockedDecrement(p) __sync_sub_and_fetch((p), 1)

struct Win32Event {
  pthread_mutex_t lock;
  pthread_cond_t cond;
  int set;
};
typedef Win32Event *HANDLE;

inline HANDLE CreateEvent(void *, BOOL, BOOL, const char *) {
  Win32Event *e = new Win32Event;

  pthread_mutex_init(&e->lock, NULL);
  pthread_cond_init(&e->cond, NULL);
  e->set = 0;
  return e;
}

inline BOOL SetEvent(HANDLE e) {
  pthread_mutex_lock(&e->lock);
  e->set = 1;
  pthread_cond_broadcast(&e->cond);
  pthread_mutex_unlock(&e->lock);
  return TRUE;
}

inline DWORD WaitForSingleObject(HANDLE e, DWORD ms) {
  struct timespec end;
  int rc = 0;

  clock_gettime(CLOCK_REALTIME, &end);
  end.tv_sec += ms / 1000;
  end.tv_nsec += (long) (ms % 1000) * 1000000L;
  if (end.tv_nsec >= 1000000000L) {
    end.tv_sec++;
    end.tv_nsec -= 1000000000L;
  }
  pthread_mutex_lock(&e->lock);
  while (!e->set && rc != ETIMEDOUT)
    rc = pthread_cond_timedwait(&e->cond, &e->lock, &end);
  rc = e->set ? WAIT_OBJECT_0 : WAIT_TIMEOUT;
  pthread_mutex_unlock(&e->lock);
  return (DWORD) rc;
}

/* A thread handle is only ever closed here, so it needs no identity. */
static Win32Event win32ThreadHandle;

inline BOOL CloseHandle(HANDLE e) {
  if (e != &win32ThreadHandle) {
    pthread_cond_destroy(&e->cond);
    pthread_mutex_destroy(&e->lock);
    delete e;
  }
  return TRUE;
}

struct Win32Start {
  DWORD (*fn)(LPVOID);
  LPVOID arg;
};

inline void *win32ThreadRun(void *p) {
  Win32Start start = *(Win32Start *) p;

  delete (Win32Start *) p;
  start.fn(start.arg);
  return NULL;
}

inline HANDLE CreateThread(void *, size_t, DWORD (*fn)(LPVOID), LPVOID arg, DWORD, DWORD *) {
  Win32Start *start = new Win32Start;
  pthread_t t;

  start->fn = fn;
  start->arg = arg;
  if (pthread_create(&t, NULL, win32ThreadRun, start) != 0) {
    delete start;
    return NULL;
  }
  pthread_detach(t);
  return &win32ThreadHandle;
}

#endif
