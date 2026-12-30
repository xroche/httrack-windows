/* SPDX-License-Identifier: GPL-3.0-or-later
   Copyright (C) 2026 Xavier Roche and other contributors

   Which addresses a login page may open as a popup. Kept apart from WhttBrowserLogin.cpp
   so tools/test-popup-url.py can compile it off Windows. */

#ifndef WHTT_POPUP_URL_H
#define WHTT_POPUP_URL_H

#include <wchar.h>

/* Is URI an http or https address with a host? A popup loads with Navigate(), which skips
   the checks a link click gets, so file:, data:, javascript: and the rest are refused. */
static inline bool popupUrlAllowed(const wchar_t *uri) {
  static const wchar_t *const schemes[] = {L"http://", L"https://"};

  if (uri == NULL)
    return false;
  for (const wchar_t *scheme : schemes) {
    const size_t n = wcslen(scheme);

    if (_wcsnicmp(uri, scheme, n) != 0)
      continue;
    /* The host ends the authority's userinfo and comes before its port. */
    const wchar_t *const authority = uri + n;
    const size_t end = wcscspn(authority, L"/?#\\");
    const wchar_t *host = authority;

    for (size_t i = 0; i < end; i++)
      if (authority[i] == L'@')
        host = authority + i + 1;
    return host < authority + end && *host != L':';
  }
  return false;
}

#endif
