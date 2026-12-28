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
/*       the proxy Windows is set to use                        */
/* Author: Xavier Roche                                         */
/* ------------------------------------------------------------ */

#include "system-proxy.h"

#include <string.h>

#include "ascii-nocase.h"

static bool isSeparator(char c) {
  return c == ';' || c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

/* Can C appear in a host name or inside an IPv6 address's brackets? */
static bool isHostByte(char c) {
  return (unsigned char) c > ' ' && strchr("=[]/@", c) == NULL;
}

/* Copies the host of the "[http[s]://]host[:port][/path]" entry [p, end) to HOST. */
static bool proxyEntryHost(const char *p, const char *end, char *host, size_t size) {
  const char *const colon = (const char *) memchr(p, ':', (size_t) (end - p));
  const char *stop;
  size_t len;

  if (memchr(p, '@', (size_t) (end - p)) != NULL)   /* a user name, not a host */
    return false;
  if (colon != NULL && colon[1] == '/' && colon[2] == '/') {
    if (!startsWithNoCase(p, "http:") && !startsWithNoCase(p, "https:"))
      return false;                       /* a socks:// or ftp:// proxy */
    p = colon + 3;
  }
  if (p < end && *p == '[') {             /* an IPv6 address keeps its brackets */
    stop = (const char *) memchr(p, ']', (size_t) (end - p));
    if (stop == NULL)
      return false;
    stop++;
  } else {
    stop = p;
    while (stop < end && *stop != ':' && *stop != '/')
      stop++;
  }
  len = (size_t) (stop - p);
  if (len == 0 || len >= size)
    return false;
  for(const char *c = *p == '[' ? p + 1 : p ; c < (*p == '[' ? stop - 1 : stop) ; c++)
    if (!isHostByte(*c))
      return false;
  memcpy(host, p, len);
  host[len] = '\0';
  return true;
}

bool systemProxyHost(const char *server, char *host, size_t size) {
  static const char *const wanted[] = { "http=", "https=" };
  const char *any = NULL, *anyEnd = NULL;

  host[0] = '\0';
  for(size_t w = 0 ; w < sizeof(wanted) / sizeof(wanted[0]) ; w++) {
    const char *p = server;

    for(;;) {
      const char *end;

      while (isSeparator(*p))
        p++;
      if (*p == '\0')
        break;
      end = p;
      while (*end != '\0' && !isSeparator(*end))
        end++;
      const size_t len = (size_t) (end - p);
      if (memchr(p, '=', len) == NULL) {
        if (any == NULL) {                /* an entry without '=' serves every protocol */
          any = p;
          anyEnd = end;
        }
      } else if (startsWithNoCase(p, wanted[w])
                 && proxyEntryHost(p + strlen(wanted[w]), end, host, size)) {
        return true;
      }
      p = end;
    }
  }
  return any != NULL && proxyEntryHost(any, anyEnd, host, size);
}

int proxyPortColon(const char *field) {
  const char *const at = strrchr(field, '@');
  const char *const host = at != NULL ? at + 1 : field;
  const char *colon;

  if (*host == '[') {
    const char *const end = strchr(host, ']');
    colon = end != NULL && end[1] == ':' ? end + 1 : NULL;
  } else {
    colon = strchr(host, ':');
    if (colon != NULL && strchr(colon + 1, ':') != NULL)
      colon = NULL;                       /* a bare IPv6 address */
  }
  if (colon == NULL || colon[1 + strspn(colon + 1, "0123456789")] != '\0')
    return -1;                            /* a password being typed, not a port */
  return (int) (colon - field);
}
