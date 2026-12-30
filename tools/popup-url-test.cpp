/* SPDX-License-Identifier: GPL-3.0-or-later
   Copyright (C) 2026 Xavier Roche and other contributors

   This table pins which popup addresses the WebView2 login window loads.
   tools/test-popup-url.py runs it. */

#include <stdio.h>
#include <strings.h>
#define _stricmp strcasecmp
#include "../BrowserLogin/site-of.h"

static const struct {
  const char *uri;
  bool allowed;
} cases[] = {
  {"https://login.example/", true},
  {"http://login.example", true},
  {"HTTPS://login.example/x?y#z", true},
  {"https://user:pw@login.example:8443/", true},
  {"http://127.0.0.1:8080/popped", true},
  {"http://[::1]/", true},
  {"file:///C:/Windows/win.ini", false},
  {"data:text/html,<title>x</title>", false},
  {"javascript:alert(1)", false},
  {"about:blank", false},
  {"blob:https://login.example/1", false},
  {"ftp://login.example/", false},
  {"httpx://login.example/", false},
  {"http:login.example", false},
  {"https:///path", false},
  {"https://#x", false},
  {"https://\\x", false},
  {"https://a@b@/", false},
  {"https://u@:443/", false},
  {"http:/login.example", false},
  {"http", false},
  {"https", false},
  {"https://user@/", false},
  {"https://:443/", false},
  {"https://?q", false},
  {"", false},
};

/* The blank pages a popup may start on, before its first web load. */
static const struct {
  const char *uri;
  bool blank;
} blanks[] = {
  {"", true},
  {"about:blank", true},
  {"about:srcdoc", false},
  {"about:blank#x", false},
  {"javascript:void(0)", false},
  {"data:text/html,", false},
  {"https://login.example/", false},
};

int main(void) {
  int fails = 0;
  const int n = (int) (sizeof(cases) / sizeof(cases[0]));
  const int nb = (int) (sizeof(blanks) / sizeof(blanks[0]));

  for (int i = 0; i < n; i++)
    if (popupUrlAllowed(cases[i].uri) != cases[i].allowed) {
      printf("FAIL: %s should be %s\n", cases[i].uri, cases[i].allowed ? "allowed" : "refused");
      fails++;
    }
  for (int i = 0; i < nb; i++)
    if (popupBlank(blanks[i].uri) != blanks[i].blank) {
      printf("FAIL: blank '%s' should be %s\n", blanks[i].uri, blanks[i].blank ? "blank" : "not blank");
      fails++;
    }
  if (fails == 0)
    printf("popup url ok on %d checks\n", n + nb);
  return fails != 0;
}
