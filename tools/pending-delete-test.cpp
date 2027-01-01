/* SPDX-License-Identifier: GPL-3.0-or-later
   Copyright (C) 2027 Xavier Roche and other contributors

   This table pins which lines of pending-delete.txt a load of the login DLL acts on.
   tools/test-pending-delete.py runs it. */

#include <stdio.h>
#include "../BrowserLogin/pending-delete.h"

#define ROOT L"C:\\Users\\u\\AppData\\Local\\HTTrack\\browser-login"

static const struct {
  const wchar_t *dir;
  bool marked, link, allowed;
} cases[] = {
  /* What forget() queues today. */
  {L"C:\\Users\\u\\Documents\\keep", true, false, true},
  {L"D:\\profiles\\fresh one", true, false, true},
  {ROOT L"\\default", true, false, true},
  {ROOT L"\\memory-1234", true, false, true},
  /* An older DLL's line for one of our own folders, with no mark. */
  {ROOT L"\\default", false, false, true},
  {ROOT L"\\memory-1234", false, false, true},
  {ROOT L"\\memory-1234-2", false, false, true},
  {L"c:\\users\\u\\appdata\\local\\httrack\\BROWSER-LOGIN\\Default", false, false, true},
  /* An older DLL's line for a folder the user chose: no mark, so it stays. */
  {L"C:\\Users\\u\\Documents\\keep", false, false, false},
  /* Forged lines. */
  {L"C:\\Users\\u\\Documents", false, false, false},
  {L"C:\\Windows", false, false, false},
  {L"C:\\", true, false, false},
  {L"C:", true, false, false},
  {L"", true, false, false},
  {ROOT, true, false, false},
  {ROOT L"\\", true, false, false},
  {L"C:\\Users\\u\\AppData\\Local\\HTTrack", true, false, false},
  {L"C:\\Users\\u", true, false, false},
  {L"keep", true, false, false},
  {L"..\\keep", true, false, false},
  {L"\\Users\\u\\keep", true, false, false},
  {L"C:keep", true, false, false},
  {L"\\\\server\\share\\keep", true, false, false},
  {L"\\\\?\\C:\\keep", true, false, false},
  {L"C:/Users/u/keep", true, false, false},
  {L"C:\\Users\\u\\keep\\", true, false, false},
  {L"C:\\Users\\\\u", true, false, false},
  {L"C:\\Users\\u\\..", true, false, false},
  {L"C:\\Users\\u\\.", true, false, false},
  {L"C:\\Users\\u.", true, false, false},
  {L"C:\\Users\\u ", true, false, false},
  {L"C:\\Users\\u\\keep\r", true, false, false},
  {L"C:\\Users\\u\\keep:stream", true, false, false},
  {L"C:\\Users\\u\\k*", true, false, false},
  {ROOT L"\\memory-1234\\..\\..", false, false, false},
  {ROOT L"\\memory-", false, false, false},
  {ROOT L"\\memory-12-", false, false, false},
  {ROOT L"\\memory-12x", false, false, false},
  {ROOT L"\\defaults", false, false, false},
  {ROOT L"\\default\\sub", false, false, false},
  {ROOT L"-evil\\default", false, false, false},
  /* A junction leads out of the tree. */
  {L"C:\\Users\\u\\Documents\\keep", true, true, false},
  {ROOT L"\\default", false, true, false},
};

int main(void) {
  int fails = 0;
  const int n = (int) (sizeof(cases) / sizeof(cases[0]));

  for (int i = 0; i < n; i++)
    if (pendingMayDelete(cases[i].dir, ROOT, cases[i].marked, cases[i].link) != cases[i].allowed) {
      printf("FAIL: case %d '%ls' marked=%d link=%d should be %s\n", i, cases[i].dir,
             cases[i].marked, cases[i].link, cases[i].allowed ? "deleted" : "kept");
      fails++;
    }
  if (pendingMayDelete(L"C:\\Users\\u\\keep", L"", true, false)
      || pendingMayDelete(L"C:\\Users\\u\\keep", L"relative\\root", true, false)) {
    printf("FAIL: a root that is not an absolute path must refuse every line\n");
    fails++;
  }
  if (fails == 0)
    printf("pending delete ok on %d checks\n", n + 1);
  return fails != 0;
}
