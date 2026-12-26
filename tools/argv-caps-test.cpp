/* SPDX-License-Identifier: GPL-3.0-or-later
   Copyright (C) 2026 Xavier Roche and other contributors

   The caps on what one option value may carry, tested off Windows. The GUI only builds
   under MSVC, so the --selftest run cannot be rerun by a reviewer and cannot be mutated
   in a pull request. This compiles WinHTTrack/argv-caps.cpp against a stub CString and
   calls the same argvCapsCheckCases() --selftest calls.

   Driven by tools/test-argv-caps.py. */

#include "mfc-test-stubs.h"

int argvCapsCheckCases(CString *err, int *nskipped);
BOOL isUserAgentArgument(const CString &value);
BOOL isFooterArgument(const CString &value);
BOOL isLangIsoArgument(const CString &value);
BOOL isRefererArgument(const CString &value);
CString mimePairArgument(CString ext, CString mime);

/* The engine's verdict, stubbed: the Windows --selftest asks the real one. This records
   the question so main() can check each field asks about its own option. */
static BOOL stubAnswer = TRUE;   /* yes, so only the GUI's own checks refuse here */
static int stubCalls = 0;
static CString stubOption, stubValue;

BOOL engineTakesValue(const char *option, const CString &value) {
  stubCalls++;
  stubOption = option;
  stubValue = value;
  return stubAnswer;
}

/* Does FITS ask the engine about OPTION for a '-' value, and follow its answer? */
static const char *wiringFault(BOOL (*fits)(const CString &), const char *option) {
  for (int answer = 0 ; answer < 2 ; answer++) {
    stubAnswer = answer;
    stubCalls = 0;
    if (fits("-v") != answer)
      return "ignored the engine's answer";
    if (stubCalls != 1 || stubOption != option || stubValue != "-v")
      return "asked the engine the wrong question";
  }
  stubCalls = 0;
  if (!fits("v") || stubCalls != 0)
    return "asked the engine about a value without a dash";
  return NULL;
}

/* Both callers pin the count, so a case deleted from argv-caps.cpp reds here as well. */
#define AC_EXPECTED_CHECKS 105

int main(void) {
  CString err;
  int nskipped = -1;
  const int nchecks = argvCapsCheckCases(&err, &nskipped);

  if (nchecks == 0) {
    fprintf(stderr, "FAIL: argv caps: %s\n", (const char *) err);
    return 1;
  }
  /* The stub codepage is a legacy one, so the accented case has to have run here. */
  if (nskipped != 0) {
    fprintf(stderr, "FAIL: argv caps skipped %d checks under a legacy codepage\n", nskipped);
    return 1;
  }
  if (nchecks != AC_EXPECTED_CHECKS) {
    fprintf(stderr, "FAIL: argv caps ran %d checks, expected %d\n",
            nchecks, AC_EXPECTED_CHECKS);
    return 1;
  }
  static const struct { BOOL (*fits)(const CString &); const char *option; } wiring[] = {
    { isUserAgentArgument, "-F" }, { isFooterArgument, "-%F" },
    { isLangIsoArgument, "-%l" }, { isRefererArgument, "-%R" }, { NULL, NULL }
  };
  for (int k = 0 ; wiring[k].fits != NULL ; k++) {
    const char *fault = wiringFault(wiring[k].fits, wiring[k].option);

    if (fault != NULL) {
      fprintf(stderr, "FAIL: the %s field %s\n", wiring[k].option, fault);
      return 1;
    }
  }
  stubAnswer = TRUE;
  if (mimePairArgument("-x", "y") != "-x=y" || stubOption != "--assume") {
    fprintf(stderr, "FAIL: a MIME pair did not ask the engine about --assume\n");
    return 1;
  }
  printf("argv caps ok on %d checks\n", nchecks);
  return 0;
}
