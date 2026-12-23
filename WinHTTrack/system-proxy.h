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

#ifndef WHTT_SYSTEM_PROXY_H
#define WHTT_SYSTEM_PROXY_H

#include <stddef.h>

/* Writes to HOST the proxy host that the Internet Settings ProxyServer value SERVER sets
   for http, then https, as a NUL-terminated string of at most SIZE bytes. SERVER is either
   one "host:port" for every protocol or a list such as "http=a:80;https=b:443". The port
   is not part of HOST. Returns 0, with HOST empty, when there is no such proxy or it does
   not fit. */
int systemProxyHost(const char *server, char *host, size_t size);

#endif
