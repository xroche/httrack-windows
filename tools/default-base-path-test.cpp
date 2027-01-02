/* SPDX-License-Identifier: GPL-3.0-or-later
   Copyright (C) 2027 Xavier Roche and other contributors

   Checks profileBasePath() off Windows. tools/test-default-base-path.py builds and runs it. */

#include <stdio.h>
#include <string.h>

#include "../WinHTTrack/default-base-path.h"

int main(void) {
  static const struct {
    const char *localized;
    const char *want;
  } cases[] = {
    { "C:\\My Web Sites", "P\\My Web Sites" },
    { "C:\\Mes Sites Web", "P\\Mes Sites Web" },
    { "C:\\\\My Web Sites", "P\\My Web Sites" },   /* an escape left doubled */
    { "d:/Mine websider", "P\\Mine websider" },
    { "C:\\Temp\\Projekty", "P\\Temp\\Projekty" },
    { "C:\\\x83\x5c", "P\\\x83\x5c" },             /* CP932 katakana, trail byte 0x5C */
    { "C:Foo", "P\\Foo" },                         /* drive-relative */
    { "My Web Sites", "P\\My Web Sites" },
    { "Mes Sites Web", "P\\My Web Sites" },
    { "\\\\server\\share", "P\\My Web Sites" },
    { "1:\\Sites", "P\\My Web Sites" },
    { "C:", "P\\My Web Sites" },
    { "C:\\", "P\\My Web Sites" },
    { "C:\\/\\", "P\\My Web Sites" },
    { "", "P\\My Web Sites" },
    { NULL, "P\\My Web Sites" },
  };
  int n = 0;

  for(size_t k = 0 ; k < sizeof(cases) / sizeof(cases[0]) ; k++) {
    const std::string got = profileBasePath("P", cases[k].localized);

    if (got != cases[k].want) {
      fprintf(stderr, "FAIL: \"%s\" gave \"%s\"\n",
              cases[k].localized != NULL ? cases[k].localized : "(null)", got.c_str());
      return 1;
    }
    n++;
  }
  if (profileBasePath("C:\\Users\\jo", "C:\\My Web Sites") != "C:\\Users\\jo\\My Web Sites") {
    fprintf(stderr, "FAIL: the profile is not kept as given\n");
    return 1;
  }
  n++;
  printf("default base path ok on %d checks\n", n);
  return 0;
}
