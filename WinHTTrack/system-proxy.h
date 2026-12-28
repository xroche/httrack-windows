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

/* Copies to HOST, NUL-terminated in SIZE > 0 bytes, the host of the proxy that SERVER sets
   for http, else for https, else for every protocol. SERVER is the Internet Settings
   ProxyServer value, such as "proxy:8080" or "http=a:80;https=b:443". HOST holds no port.
   Returns false, with HOST empty, when there is no such host or it does not fit. */
bool systemProxyHost(const char *server, char *host, size_t size);

/* Returns the offset in the proxy field FIELD, "[login:password@]host[:port]", of the colon
   before the port, or -1 when there is none. Only the text after the last '@' is searched,
   and an IPv6 host needs brackets to carry a port. */
int proxyPortColon(const char *field);

#endif
