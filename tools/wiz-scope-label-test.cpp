/* SPDX-License-Identifier: GPL-3.0-or-later
   Copyright (C) 2026 Xavier Roche and other contributors

   WinHTTrack/wiz-scope-label.cpp, tested off Windows. Driven by tools/test-wiz-scope-label.py. */

#include <stdio.h>
#include <string.h>

#include "../WinHTTrack/wiz-scope-label.h"

static int fails = 0, checks = 0;

static void expect(const char *fmt, const char *host, size_t size, bool ok, const char *want)
{
  char dst[256];
  bool got;

  memset(dst, 'X', sizeof(dst));
  got = WizScopeLabel(fmt, host, dst, size);
  checks++;
  if (got != ok || strcmp(dst, want) != 0) {
    fprintf(stderr, "FAIL: fmt=\"%s\" host=\"%s\" size=%u: got %d \"%s\", want %d \"%s\"\n",
            fmt ? fmt : "(null)", host ? host : "(null)", (unsigned) size, got, dst, ok, want);
    fails++;
  }
}

int main(void)
{
  expect("Ignore %s and every host below it", "example.com", 256, true,
         "Ignore example.com and every host below it");
  expect("%s", "a&b.com", 256, true, "a&&b.com");          /* & would underline the next letter */
  expect("&Mirror %s", "x.org", 256, true, "&Mirror x.org"); /* the catalog's own mnemonic stays */
  expect("%s and %s", "h", 256, true, "h and %s");           /* only the first is filled */
  expect("100%d %s", "h", 256, true, "100%d h");             /* not a printf format */
  expect("no placeholder", "h", 256, true, "no placeholder");
  expect("", "h", 256, true, "");                            /* English: the caller keeps the .rc text */
  expect("ab%s", "cd", 5, true, "abcd");                     /* exactly fits */
  expect("ab%s", "cde", 5, false, "");                       /* one byte short */
  expect("%s", "a&", 3, false, "");                          /* the doubled & does not fit */
  expect(NULL, "h", 256, false, "");
  expect("%s", NULL, 256, false, "");
  if (fails != 0)
    return 1;
  printf("scope labels ok on %d checks\n", checks);
  return 0;
}
