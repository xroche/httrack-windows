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
/*       where the cookies.txt the engine preloads goes         */
/* Author: Xavier Roche                                         */
/* ------------------------------------------------------------ */

/* Its own unit so tools/cookie-file-test.cpp can compile it off Windows. */

#ifdef COOKIE_FILE_TEST
#include "mfc-test-stubs.h"       /* CString and CSimpleArray, as the harness sees them */
#include "cookie-file.h"
#else
#include "stdafx.h"
#include "cookie-file.h"
#endif

#include <stdio.h>

// see cookie-file.h
CString pathUnder(const CString &base, const CString &tail) {
  CString path = base;

  if (path.IsEmpty())
    return path;
  if (path.Right(1) != "\\" && path.Right(1) != "/")
    path += "\\";
  return path + tail;
}

// see cookie-file.h
CString cookieFileInProject(const CString &projectPath) {
  return pathUnder(projectPath, "hts-cache\\cookies.txt");
}

/* Both --selftest and tools/cookie-file-test.cpp call this, and both pin the count. */
int cookieFileCheckCases(CString *err) {
  char msg[1024];
  int nchecks = 0;

  /* These are the paths the copy must land on, so the engine overwrites ours and never
     the user's own file. */
  {
    static const struct { const char *project, *want; } homes[] = {
      { "C:\\web\\proj", "C:\\web\\proj\\hts-cache\\cookies.txt" },
      { "C:\\web\\proj\\", "C:\\web\\proj\\hts-cache\\cookies.txt" },
      { "C:/web/proj/", "C:/web/proj/hts-cache\\cookies.txt" },
      { "", "" }
    };

    for(int k=0 ; k<(int) (sizeof(homes) / sizeof(homes[0])) ; k++) {
      const CString got = cookieFileInProject(homes[k].project);

      if (got != homes[k].want) {
        snprintf(msg, sizeof(msg), "project '%s' gave '%s', expected '%s'",
                 homes[k].project, (LPCSTR) got, homes[k].want);
        *err = msg;
        return 0;
      }
      nchecks++;
    }
    /* A length cap anywhere in there would pass every row above, and silently drop the
       cookies of any project filed deep enough. */
    {
      const CString deep('d', 400);
      const CString got = cookieFileInProject(deep);

      if (got != deep + "\\hts-cache\\cookies.txt") {
        snprintf(msg, sizeof(msg), "a %d-byte project path gave %d bytes",
                 deep.GetLength(), got.GetLength());
        *err = msg;
        return 0;
      }
      nchecks++;
    }
  }

  return nchecks;
}
