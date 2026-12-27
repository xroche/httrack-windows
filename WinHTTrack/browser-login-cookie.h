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
/*       one cookie a browser login brought back                */
/* Author: Xavier Roche                                         */
/* ------------------------------------------------------------ */

#ifndef WHTT_BROWSER_LOGIN_COOKIE_H
#define WHTT_BROWSER_LOGIN_COOKIE_H

#include "htsbrowserlogin.h"

/* One harvested cookie, its strings UTF-8 as the helper DLL gave them. The engine
   decides which cookies a bundle keeps, so nothing here is filtered. */
struct BrowserLoginCookie {
  CString name, value, domain, path;
  /* Seconds since the epoch, or -1 for a session cookie. The engine reads 0 as expired. */
  int64_t expires = -1;
  int32_t secure = 0, httpOnly = 0, hostOnly = 0, sameSite = 0;
};

/* Returns a copy of COOKIE, whose strings live only for the DLL's callback. */
BrowserLoginCookie browserLoginCookieCopy(const hts_browser_login_cookie *cookie);

/* Fills VIEW with C for the engine. VIEW points into C, so C must outlive it. */
void browserLoginCookieView(const BrowserLoginCookie &c, hts_browser_login_cookie *view);

#endif
