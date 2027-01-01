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

/* Which queued folder a load of the login DLL may delete. Kept out of
   WhttBrowserLogin.cpp so tools/test-pending-delete.py can compile it on Linux. */

#ifndef WHTT_PENDING_DELETE_H
#define WHTT_PENDING_DELETE_H

#include <wctype.h>

#include <string>

/* The file forget() leaves in a folder it could not delete, and the only proof a line of
   pending-delete.txt names a folder this DLL chose to delete. */
#define WHTT_DELETE_MARK L"httrack-delete-me.txt"

static inline std::wstring pendingLower(const std::wstring &s) {
  std::wstring out = s;

  for (size_t i = 0; i < out.size(); i++)
    out[i] = (wchar_t) towlower((wint_t) out[i]);
  return out;
}

/* Is DIR an absolute drive path in the one spelling GetFullPathNameW gives, below the
   drive root? Anything else could name a folder other than the one it reads as. */
static inline bool pendingPathOk(const std::wstring &dir) {
  if (dir.size() < 4 || !iswalpha((wint_t) dir[0]) || dir[1] != L':' || dir[2] != L'\\')
    return false;

  size_t start = 3;

  for (;;) {
    size_t end = dir.find(L'\\', start);
    if (end == std::wstring::npos)
      end = dir.size();

    const std::wstring part = dir.substr(start, end - start);

    /* A trailing dot also refuses "." and "..". */
    if (part.empty() || part.back() == L'.' || part.back() == L' '
        || part.find_first_of(L"/:*?\"<>|") != std::wstring::npos)
      return false;
    for (size_t i = 0; i < part.size(); i++) {
      if (part[i] < 0x20)
        return false;
    }
    if (end == dir.size())
      return true;
    start = end + 1;
  }
}

/* Is NAME one of the folders resolveProfile() puts in our root, "default" or "memory-PID"
   with an optional "-GEN"? */
static inline bool pendingOwnName(const std::wstring &name) {
  if (name == L"default")
    return true;
  if (name.compare(0, 7, L"memory-") != 0)
    return false;

  size_t i = 7, digits = 0;

  for (; i < name.size() && iswdigit((wint_t) name[i]); i++)
    digits++;
  if (digits == 0)
    return false;
  if (i == name.size())
    return true;
  if (name[i] != L'-' || i + 1 == name.size())
    return false;
  for (i++; i < name.size(); i++) {
    if (!iswdigit((wint_t) name[i]))
      return false;
  }
  return true;
}

/* May a load delete DIR, a line of pending-delete.txt? ROOT is the DLL's own folder, MARKED
   says DIR holds WHTT_DELETE_MARK, and LINK that DIR is a reparse point. Only a folder
   forget() marked, or one of our own fixed folders, passes. */
static inline bool pendingMayDelete(const std::wstring &dir, const std::wstring &root,
                                    bool marked, bool link) {
  if (link || !pendingPathOk(dir) || !pendingPathOk(root))
    return false;

  const std::wstring d = pendingLower(dir), r = pendingLower(root);

  /* Deleting our root, or a folder holding it, would take every profile with it. */
  if (d == r || r.compare(0, d.size() + 1, d + L"\\") == 0)
    return false;
  if (marked)
    return true;
  return d.compare(0, r.size() + 1, r + L"\\") == 0
         && pendingOwnName(d.substr(r.size() + 1));
}

#endif
