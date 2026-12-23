/* SPDX-License-Identifier: GPL-3.0-or-later
   Copyright (C) 2026 Xavier Roche and other contributors

   Checks systemProxyHost() off Windows. tools/test-system-proxy.py builds and runs it. */

#include <stdio.h>
#include <string.h>

#include "../WinHTTrack/system-proxy.h"

int main(void) {
  static const struct { const char *server; size_t size; const char *host; } cases[] = {
    { "proxy.example:8080", 64, "proxy.example" },
    { "proxy.example", 64, "proxy.example" },
    { "http://proxy.example:3128", 64, "proxy.example" },
    { "[2001:db8::1]:8080", 64, "[2001:db8::1]" },
    { "http=a.example:80;https=b.example:443", 64, "a.example" },
    { "https=b.example:443;http=a.example:80", 64, "a.example" },
    { "HTTP=a.example:80", 64, "a.example" },
    { "https=b.example:443;ftp=c.example:21", 64, "b.example" },
    { "socks=s.example:1080", 64, "" },
    { "ftp=c.example:21 http=a.example:80", 64, "a.example" },
    { "httpx=x.example:1;http=a.example:80", 64, "a.example" },
    { "http=:80", 64, "" },
    { "", 64, "" },
    { ";;", 64, "" },
    { "proxy.example:8080", 14, "proxy.example" },
    { "proxy.example:8080", 13, "" },
    { NULL, 64, "" },
  };
  int n = 0;

  for(size_t k = 0 ; k < sizeof(cases) / sizeof(cases[0]) ; k++) {
    char host[64];
    const int got = systemProxyHost(cases[k].server, host, cases[k].size);

    if (strcmp(host, cases[k].host) != 0 || got != (cases[k].host[0] != '\0')) {
      fprintf(stderr, "FAIL: \"%s\" in %u bytes gave \"%s\" (%d), wanted \"%s\"\n",
              cases[k].server ? cases[k].server : "(null)", (unsigned) cases[k].size, host,
              got, cases[k].host);
      return 1;
    }
    n++;
  }
  printf("system proxy ok on %d checks\n", n);
  return 0;
}
