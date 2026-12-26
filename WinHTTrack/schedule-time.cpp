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
/*       the time a scheduled mirror starts at                  */
/* Author: Xavier Roche                                         */
/* ------------------------------------------------------------ */

#include "schedule-time.h"

static bool blank(char c) {
  return c == ' ' || c == '\t';
}

/* Reads TEXT into *VALUE, refusing anything but blanks and digits up to MAX >= 9. */
static bool scheduleField(const char *text, int max, int *value) {
  int v = 0;

  while (blank(*text))
    text++;
  for(; *text >= '0' && *text <= '9' ; text++) {
    if (v > (max - (*text - '0')) / 10)
      return false;
    v = v * 10 + (*text - '0');
  }
  while (blank(*text))
    text++;
  if (*text != '\0')
    return false;
  *value = v;
  return true;
}

// see schedule-time.h
bool scheduleTime(const char *hh, const char *mm, const char *ss, int *hour, int *minute,
                  int *second) {
  int h, m, s;

  if (!scheduleField(hh, 23, &h) || !scheduleField(mm, 59, &m) || !scheduleField(ss, 59, &s))
    return false;
  *hour = h;
  *minute = m;
  *second = s;
  return true;
}
