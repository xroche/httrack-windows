/* SPDX-License-Identifier: GPL-3.0-or-later
   Copyright (C) 2026 Xavier Roche and other contributors

   Checks scheduleTime() off Windows. tools/test-schedule-time.py builds and runs it. */

#include <stdio.h>

#include "../WinHTTrack/schedule-time.h"

int main(void) {
  static const struct {
    const char *hh, *mm, *ss;
    bool ok;
    int h, m, s;
  } cases[] = {
    { "10", "", "", true, 10, 0, 0 },
    { "10", "  ", "\t", true, 10, 0, 0 },
    { "0", "0", "0", true, 0, 0, 0 },
    { "7", "07", "5", true, 7, 7, 5 },
    { "23", "59", "59", true, 23, 59, 59 },
    { " 5 ", "1", "2", true, 5, 1, 2 },
    { "24", "0", "0", false, -1, -1, -1 },
    { "1", "60", "0", false, -1, -1, -1 },
    { "1", "0", "60", false, -1, -1, -1 },
    { "1", "99", "0", false, -1, -1, -1 },
    { "1", "-1", "0", false, -1, -1, -1 },
    { "1", "+1", "0", false, -1, -1, -1 },
    { "1", "1a", "0", false, -1, -1, -1 },
    { "a", "0", "0", false, -1, -1, -1 },
    { "1", "1 2", "0", false, -1, -1, -1 },
    { "1", "0", "99999999999999999999", false, -1, -1, -1 },
    { "1", "0", "00000000000000000059", true, 1, 0, 59 },
  };
  int n = 0;

  for(size_t k = 0 ; k < sizeof(cases) / sizeof(cases[0]) ; k++) {
    int h = -1, m = -1, s = -1;
    const bool ok = scheduleTime(cases[k].hh, cases[k].mm, cases[k].ss, &h, &m, &s);

    if (ok != cases[k].ok || h != cases[k].h || m != cases[k].m || s != cases[k].s) {
      fprintf(stderr, "FAIL: \"%s:%s:%s\" gave %d:%d:%d (%d)\n", cases[k].hh, cases[k].mm,
              cases[k].ss, h, m, s, (int) ok);
      return 1;
    }
    n++;
  }
  printf("schedule time ok on %d checks\n", n);
  return 0;
}
