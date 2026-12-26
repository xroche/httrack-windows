/* SPDX-License-Identifier: GPL-3.0-or-later
   Copyright (C) 2026 Xavier Roche and other contributors

   Checks scheduleField() off Windows. tools/test-schedule-time.py builds and runs it. */

#include <stdio.h>

#include "../WinHTTrack/schedule-time.h"

int main(void) {
  static const struct { const char *text; int max; bool ok; int value; } cases[] = {
    { "", 59, true, 0 },
    { "  ", 59, true, 0 },
    { "0", 59, true, 0 },
    { "7", 59, true, 7 },
    { "07", 59, true, 7 },
    { "59", 59, true, 59 },
    { "60", 59, false, -1 },
    { "99", 59, false, -1 },
    { "23", 23, true, 23 },
    { "24", 23, false, -1 },
    { " 5 ", 59, true, 5 },
    { "7", 5, false, -1 },  /* one digit above a one-digit max */
    { "-1", 59, false, -1 },
    { "+1", 59, false, -1 },
    { "1a", 59, false, -1 },
    { "a", 59, false, -1 },
    { "1 2", 59, false, -1 },
    { "99999999999999999999", 59, false, -1 },
    { "00000000000000000059", 59, true, 59 },
  };
  int n = 0;

  for(size_t k = 0 ; k < sizeof(cases) / sizeof(cases[0]) ; k++) {
    int value = -1;
    const bool ok = scheduleField(cases[k].text, cases[k].max, &value);

    if (ok != cases[k].ok || value != cases[k].value) {
      fprintf(stderr, "FAIL: \"%s\" under %d gave %d (%d), wanted %d (%d)\n", cases[k].text,
              cases[k].max, value, (int) ok, cases[k].value, (int) cases[k].ok);
      return 1;
    }
    n++;
  }
  printf("schedule time ok on %d checks\n", n);
  return 0;
}
