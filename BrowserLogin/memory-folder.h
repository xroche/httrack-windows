/* ------------------------------------------------------------ */
/*
HTTrack Website Copier, Offline Browser for Windows and Unix
Copyright (C) 2027 Xavier Roche and other contributors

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

/* Which MEMORY browser folders belong to which process. Kept out of WhttBrowserLogin.cpp
   so tools/test-memory-folder.py can compile it on Linux. */

#ifndef WHTT_MEMORY_FOLDER_H
#define WHTT_MEMORY_FOLDER_H

#include <stdint.h>
#include <wchar.h>

/* Reads "<digits>" with no sign or leading zero, at most 32 bits, into *VALUE. Returns the
   character after it, or NULL. */
static inline const wchar_t *memoryFolderNumber(const wchar_t *p, uint64_t *value) {
  uint64_t v = 0;
  const wchar_t *const start = p;

  if (*p == L'0')
    return NULL;
  while (*p >= L'0' && *p <= L'9') {
    v = v * 10 + (uint64_t) (*p - L'0');
    if (v > 0xFFFFFFFFu)
      return NULL;
    p++;
  }
  if (p == start)
    return NULL;
  *value = v;
  return p;
}

/* The process id in a MEMORY browser folder NAME, "memory-<pid>" or "memory-<pid>-<gen>",
   or 0 for any other name. */
static inline unsigned long memoryFolderPid(const wchar_t *name) {
  static const wchar_t prefix[] = L"memory-";
  uint64_t pid = 0, gen = 0;
  const size_t n = sizeof(prefix) / sizeof(prefix[0]) - 1;

  if (name == NULL || wcsncmp(name, prefix, n) != 0)
    return 0;

  const wchar_t *p = memoryFolderNumber(name + n, &pid);

  if (p != NULL && *p == L'-')
    p = memoryFolderNumber(p + 1, &gen);
  return p != NULL && *p == L'\0' ? (unsigned long) pid : 0;
}

#endif
