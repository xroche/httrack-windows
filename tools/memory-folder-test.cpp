/* SPDX-License-Identifier: GPL-3.0-or-later
   Copyright (C) 2027 Xavier Roche and other contributors

   This table pins which MEMORY browser folders a process counts as its own.
   tools/test-memory-folder.py runs it. */

#include <stdio.h>
#include "../BrowserLogin/memory-folder.h"

static const struct {
  const wchar_t *name;
  unsigned long pid;
} cases[] = {
  {L"memory-1234", 1234},
  {L"memory-1234-1", 1234},
  {L"memory-1234-17", 1234},
  {L"memory-4294967295", 4294967295ul},
  {L"memory-4294967296", 0},
  {L"memory-99999999999999999999", 0},
  {L"memory-12345", 12345},
  {L"memory-123", 123},
  {L"memory-0", 0},
  {L"memory-0123", 0},
  {L"memory-", 0},
  {L"memory--1", 0},
  {L"memory-+12", 0},
  {L"memory-12-", 0},
  {L"memory-12-0", 0},
  {L"memory-12-x", 0},
  {L"memory-12x", 0},
  {L"memory-12.old", 0},
  {L"memory-12-3-4", 0},
  {L"memory-12 ", 0},
  {L"Memory-12", 0},
  {L"xmemory-12", 0},
  {L"default", 0},
  {L"", 0},
  {NULL, 0},
};

int main(void) {
  int fails = 0;
  const int n = (int) (sizeof(cases) / sizeof(cases[0]));

  for (int i = 0; i < n; i++) {
    const unsigned long got = memoryFolderPid(cases[i].name);

    if (got != cases[i].pid) {
      printf("FAIL: '%ls' gave %lu, expected %lu\n", cases[i].name ? cases[i].name : L"(null)",
             got, cases[i].pid);
      fails++;
    }
  }
  if (fails == 0)
    printf("memory folder ok on %d checks\n", n);
  return fails != 0;
}
