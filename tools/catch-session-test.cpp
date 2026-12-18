/* SPDX-License-Identifier: GPL-3.0-or-later
   Copyright (C) 2026 Xavier Roche and other contributors

   Runs the catchSessionCheckCases() --selftest runs, off Windows, against a libhttrack
   built from the engine. Local only, because CI does not build the engine library here.
   Run:
   g++ -std=c++14 -Wall -Wextra -Werror -pthread -DCATCH_SESSION_TEST -Itools -IWinHTTrack
     -I<engine>/src -I<engine-build> tools/catch-session-test.cpp
     WinHTTrack/catch-session.cpp -L<engine-build>/src/.libs -lhttrack
     -Wl,-rpath,<engine-build>/src/.libs && ./a.out */

#include "mfc-test-stubs.h"

int catchSessionCheckCases(CString *err);

int main(void) {
  CString err;
  const int n = catchSessionCheckCases(&err);

  if (n == 0) {
    fprintf(stderr, "FAIL: %s\n", (const char *) err);
    return 1;
  }
  printf("url capture ok on %d checks\n", n);
  return 0;
}
