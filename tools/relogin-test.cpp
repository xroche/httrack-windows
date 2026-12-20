/* SPDX-License-Identifier: GPL-3.0-or-later
   Copyright (C) 2026 Xavier Roche and other contributors

   Runs the --selftest cases of WinHTTrack/relogin.cpp off Windows, as the encoding job does:
   g++ -std=c++14 -Wall -Wextra -Werror -DRELOGIN_TEST -IWinHTTrack
     tools/relogin-test.cpp WinHTTrack/relogin.cpp && ./a.out */

#include <stdio.h>

#include "relogin.h"

int main() {
  char err[256];
  const int n = reloginCheckCases(err, sizeof(err));

  if (n == 0) {
    fprintf(stderr, "FAIL: %s\n", err);
    return 1;
  }
  printf("relogin ok on %d checks\n", n);
  return 0;
}
