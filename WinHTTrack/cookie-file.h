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

#ifndef WHTT_COOKIE_FILE_H
#define WHTT_COOKIE_FILE_H

/* Returns TAIL under BASE, with the one separator BASE may already end in. Empty when
   BASE is, because a relative path would land wherever the program happens to sit. */
CString pathUnder(const CString &base, const CString &tail);

/* Returns the copy the GUI gives --cookies-file, inside the project's own cache. The
   engine loads a cookies.txt sitting in the project itself whether asked to or not, so a
   copy there would go on being preloaded after the user cleared the field. Empty when
   PROJECTPATH is, because there is then nowhere of ours to put it. */
CString cookieFileInProject(const CString &projectPath);

/* Shared with --selftest. See tools/cookie-file-test.cpp. Returns the number of checks
   run, or zero with ERR set. */
int cookieFileCheckCases(CString *err);

#endif
