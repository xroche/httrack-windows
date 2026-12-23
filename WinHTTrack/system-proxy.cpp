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

/* Does S start with the lowercase PREFIX of LEN bytes, ignoring ASCII case? */
static int prefixNoCase(const char *s, const char *prefix, size_t len) {
  for(size_t i = 0 ; i < len ; i++) {
    char c = s[i];

    if (c >= 'A' && c <= 'Z')
      c = (char) (c - 'A' + 'a');
    if (c != prefix[i])
      return 0;
  }
  return 1;
}

/* Copies the host of the "[scheme://]host[:port]" entry [p, end) to HOST. */
static int proxyEntryHost(const char *p, const char *end, char *host, size_t size) {
  const char *scheme = p;
  const char *stop;
  size_t len;

  while (scheme + 3 <= end && memcmp(scheme, "://", 3) != 0)
    scheme++;
  if (scheme + 3 <= end)
    p = scheme + 3;
  if (p < end && *p == '[') {             /* an IPv6 address keeps its brackets */
    stop = (const char *) memchr(p, ']', (size_t) (end - p));
    stop = stop != NULL ? stop + 1 : end;
  } else {
    stop = (const char *) memchr(p, ':', (size_t) (end - p));
    if (stop == NULL)
      stop = end;
  }
  len = (size_t) (stop - p);
  if (len == 0 || len >= size)
    return 0;
  memcpy(host, p, len);
  host[len] = '\0';
  return 1;
}

int systemProxyHost(const char *server, char *host, size_t size) {
  static const char *const wanted[] = { "http=", "https=" };

  if (size == 0)
    return 0;
  host[0] = '\0';
  if (server == NULL)
    return 0;
  for(size_t w = 0 ; w < sizeof(wanted) / sizeof(wanted[0]) ; w++) {
    const size_t wlen = strlen(wanted[w]);
    const char *p = server;

    while (*p != '\0') {
      const char *end;

      while (*p == ';' || *p == ' ')
        p++;
      end = p + strcspn(p, "; ");
      if (end == p)
        break;
      if (memchr(p, '=', (size_t) (end - p)) == NULL) {   /* one proxy for every protocol */
        return proxyEntryHost(p, end, host, size);
      } else if ((size_t) (end - p) > wlen && prefixNoCase(p, wanted[w], wlen)) {
        return proxyEntryHost(p + wlen, end, host, size);
      }
      p = end;
    }
  }
  return 0;
}
