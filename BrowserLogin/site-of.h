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

/* The login window's notion of a site. Kept out of WhttBrowserLogin.cpp so
   tools/test-popup-url.py can compile it on Linux. */

#ifndef WHTT_SITE_OF_H
#define WHTT_SITE_OF_H

#include <string.h>

#include <string>

/* The scheme, host and port of an http or https URI, or "". Dropping the rest keeps no
   sign-in token or password. */
static inline std::string siteOf(const std::string &uri) {
  const size_t colon = uri.find("://");

  if (colon == std::string::npos
      || (_stricmp(uri.substr(0, colon).c_str(), "http") != 0
          && _stricmp(uri.substr(0, colon).c_str(), "https") != 0))
    return std::string();

  const size_t end = uri.find_first_of("/?#\\", colon + 3);
  const std::string authority =
    uri.substr(colon + 3, end == std::string::npos ? std::string::npos : end - colon - 3);

  return uri.substr(0, colon + 3) + authority.substr(authority.rfind('@') + 1);
}

/* The host of a siteOf() answer, without the port. */
static inline std::string hostOf(const std::string &site) {
  const size_t colon = site.find("://");
  std::string host = colon == std::string::npos ? site : site.substr(colon + 3);

  if (!host.empty() && host[0] == '[') {
    const size_t close = host.find(']');
    return close == std::string::npos ? host : host.substr(0, close + 1);
  }
  const size_t port = host.find(':');
  return port == std::string::npos ? host : host.substr(0, port);
}

/* May a popup open on URI, or go to it? Only an http or https address with a host loads. */
static inline bool popupUrlAllowed(const std::string &uri) {
  return !hostOf(siteOf(uri)).empty();
}

/* Is URI the blank page a popup may start on, before a sign-in script sends it on? */
static inline bool popupBlank(const std::string &uri) {
  return uri.empty() || uri == "about:blank";
}

#endif
