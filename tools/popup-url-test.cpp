/* SPDX-License-Identifier: GPL-3.0-or-later
   Copyright (C) 2026 Xavier Roche and other contributors

   Which popup addresses the WebView2 login window loads. Driven by tools/test-popup-url.py. */

#include <stdio.h>
#include <wchar.h>
#define _wcsnicmp wcsncasecmp
#include "../BrowserLogin/popup-url.h"

static const struct {
  const wchar_t *uri;
  bool allowed;
} cases[] = {
  {L"https://login.example/", true},
  {L"http://login.example", true},
  {L"HTTPS://login.example/x?y#z", true},
  {L"https://user:pw@login.example:8443/", true},
  {L"http://127.0.0.1:8080/popped", true},
  {L"http://[::1]/", true},
  {L"file:///C:/Windows/win.ini", false},
  {L"data:text/html,<title>x</title>", false},
  {L"javascript:alert(1)", false},
  {L"about:blank", false},
  {L"blob:https://login.example/1", false},
  {L"ftp://login.example/", false},
  {L"httpx://login.example/", false},
  {L"http:login.example", false},
  {L"https:///path", false},
  {L"https://", false},
  {L"https://user@/", false},
  {L"https://:443/", false},
  {L"https://?q", false},
  {L"", false},
  {NULL, false},
};

int main(void) {
  int fails = 0;
  const int n = (int) (sizeof(cases) / sizeof(cases[0]));

  for (int i = 0; i < n; i++)
    if (popupUrlAllowed(cases[i].uri) != cases[i].allowed) {
      printf("FAIL: %ls should be %s\n", cases[i].uri ? cases[i].uri : L"(null)",
             cases[i].allowed ? "loaded" : "refused");
      fails++;
    }
  if (fails == 0)
    printf("popup url ok on %d checks\n", n);
  return fails != 0;
}
