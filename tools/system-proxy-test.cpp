/* SPDX-License-Identifier: GPL-3.0-or-later
   Copyright (C) 2026 Xavier Roche and other contributors

   Checks systemProxyHost() and proxyPortColon() off Windows.
   tools/test-system-proxy.py builds and runs it. */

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
    { "proxy.example:8080", sizeof "proxy.example", "proxy.example" },     /* fits exactly */
    { "proxy.example:8080", sizeof "proxy.example" - 1, "" },             /* a byte short */
    { "ftp=c.example:21\thttp=a.example:80", 64, "a.example" },
    { "https=b.example:443;a.example:80", 64, "b.example" },
    { "a.example:80;http=b.example:80", 64, "b.example" },
    { ":80;http=a.example:1", 64, "a.example" },
    { "http=a.example:80://c.example", 64, "a.example" },
    { "http=a.example/path:80", 64, "a.example" },
    { "socks://s.example:1080", 64, "" },
    { "https://b.example:443", 64, "b.example" },
    { "a.example:1 b.example:2", 64, "a.example" },
    { "http==x.example:1", 64, "" },
    { "http=[::1", 64, "" },
    { "tt[", 64, "" },
    { "http=[x/y]:80", 64, "" },
    { "http://user:pass@h.example:80", 64, "" },
    { "http=a\x01b:80", 64, "" },
    { "http=;https=b.example:443", 64, "b.example" },
    { "http=socks://x;https=b.example:2", 64, "b.example" },
    { "ftp=c.example:1\rhttp=a.example:2", 64, "a.example" },
    { "ftp=c.example:1\nhttp=a.example:2", 64, "a.example" },
    { "http=a.example:80;https=http://b.example:1", 64, "a.example" },
  };
  int n = 0;

  for(size_t k = 0 ; k < sizeof(cases) / sizeof(cases[0]) ; k++) {
    char host[64];
    const bool got = systemProxyHost(cases[k].server, host, cases[k].size);

    if (strcmp(host, cases[k].host) != 0 || got != (cases[k].host[0] != '\0')) {
      fprintf(stderr, "FAIL: \"%s\" in %u bytes gave \"%s\" (%d), wanted \"%s\"\n",
              cases[k].server, (unsigned) cases[k].size, host,
              (int) got, cases[k].host);
      return 1;
    }
    n++;
  }
  static const struct { const char *field; int colon; } fields[] = {
    { "proxy.lan:8080", 9 },
    { "proxy.lan", -1 },
    { "user:pass@proxy.lan:3128", 19 },
    { "user:pass@proxy.lan", -1 },
    { "u:p:w@proxy.lan:1", 15 },
    { "u@p:w@proxy.lan", -1 },
    { "u:p@[::1]:8080", 9 },
    { "[::1]", -1 },
    { "[::1]x", -1 },
    { "[::1", -1 },
    { "fe80::1", -1 },
    { "", -1 },
    { "proxy.lan:", 9 },
    { "user:secret", -1 },
    { "u:p@proxy.lan:80x", -1 },
    { "u:p@[::1]:x", -1 },
  };
  for(size_t k = 0 ; k < sizeof(fields) / sizeof(fields[0]) ; k++) {
    const int got = proxyPortColon(fields[k].field);

    if (got != fields[k].colon) {
      fprintf(stderr, "FAIL: port colon of \"%s\" at %d, wanted %d\n",
              fields[k].field, got, fields[k].colon);
      return 1;
    }
    n++;
  }
  printf("system proxy ok on %d checks\n", n);
  return 0;
}
