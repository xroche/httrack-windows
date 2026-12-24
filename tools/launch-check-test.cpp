/* SPDX-License-Identifier: GPL-3.0-or-later
   Copyright (C) 2026 Xavier Roche and other contributors

   Runs the launchCheckCases() --selftest runs, off Windows, against a libhttrack built
   from the engine. Local only, because CI does not build the engine library here. Run:
   g++ -std=c++14 -Wall -Wextra -Werror -DLAUNCH_CHECK_TEST -DRULES_SPLIT_TEST -Itools
     -I<engine>/src -I<engine-build> tools/launch-check-test.cpp WinHTTrack/launch-check.cpp
     WinHTTrack/rules-split.cpp -L<engine-build>/src/.libs -lhttrack
     -Wl,-rpath,<engine-build>/src/.libs && ./a.out */

#include "httrack-library.h"
#include "mfc-test-stubs.h"

int launchCheckCases(CString *err);

int main(void) {
  CString err;
  hts_init();                    /* as InitInstance() does: a bundle name needs the suffix list */
  const int n = launchCheckCases(&err);

  if (n == 0) {
    fprintf(stderr, "FAIL: %s\n", (const char *) err);
    return 1;
  }
  printf("launch check ok on %d checks\n", n);
  return 0;
}
