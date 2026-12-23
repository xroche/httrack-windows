/* ------------------------------------------------------------ */
/*
HTTrack Website Copier, Offline Browser for Windows and Unix
Copyright (C) 2026 Xavier Roche and other contributors

SPDX-License-Identifier: GPL-3.0-or-later

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program. If not, see <http://www.gnu.org/licenses/>.

Ethical use: we kindly ask that you NOT use this software to harvest email
addresses or to collect any other private information about people. Doing so
would dishonor our work and waste the many hours we have spent on it.

Please visit our Website: http://www.httrack.com
*/


/* ------------------------------------------------------------ */
/* File: WinHTTrack subroutines:                                */
/*       the words a mirror launch would hand the engine        */
/* Author: Xavier Roche                                         */
/* ------------------------------------------------------------ */

/* LAUNCH_CHECK_TEST builds this off Windows for tools/launch-check-test.cpp. */
#ifdef LAUNCH_CHECK_TEST
#include "httrack-library.h"         /* first, so the engine's macros win over the stubs */
#include "mfc-test-stubs.h"          /* CString and the arrays for a harness off Windows */
#define strdupt_utf8(s) strdupt(s)   /* the harness feeds UTF-8 already */
void splitTokensInArray(CSimpleArray<CString> &args, const CString &str);
#else
#include "stdafx.h"
#include "Shell.h"
extern "C" {
  #include "HTTrackInterface.h"
};
#endif

// see Shell.h
BOOL launchTokenRefused(const CString &field, CString *token) {
  CSimpleArray<CString> words;

  splitTokensInArray(words, field);          // the split lance() makes of the same box
  for(int i = 0 ; i < words.GetSize() ; i++) {
    char *utf8 = strdupt_utf8(words[i]);     // the bytes argv will carry; freet() nulls it
    const hts_live_result verdict = hts_check_option(utf8);

    freet(utf8);
    if (verdict != HTS_LIVE_OK) {
      *token = words[i];
      return TRUE;
    }
  }
  return FALSE;
}

// see Shell.h
BOOL launchWordUnsafe(const CString &field, CString *word) {
  CSimpleArray<CString> words;
  char **list;                               // freet() nulls what it frees, so not const
  int bad = 0;
  BOOL safe;
  int i;

  splitTokensInArray(words, field);          // the split lance() makes of the same box
  list = (char **) calloct(words.GetSize() + 1, sizeof(*list));
  safe = list != NULL;
  for(i = 0 ; safe && i < words.GetSize() ; i++) {
    if ((list[i] = strdupt_utf8(words[i])) == NULL) {   // the bytes argv will carry
      safe = FALSE;
      bad = i;
    }
  }
  if (safe)
    safe = hts_profile_words_safe(words.GetSize(), (const char *const *) list, &bad)
      ? TRUE : FALSE;
  if (list != NULL) {
    for(i = 0 ; i < words.GetSize() ; i++)
      freet(list[i]);
    freet(list);
  }
  if (!safe)
    *word = bad >= 0 && bad < words.GetSize() ? words[bad] : CString("");
  return !safe;
}

// see Shell.h
BOOL engineTakesValue(const char *option, const CString &value) {
  char *utf8 = strdupt_utf8(value);          // the bytes argv will carry; freet() nulls it
  char *words[] = { (char *) "winhttrack", (char *) option, utf8 };
  BOOL taken;

  if (utf8 == NULL)
    return FALSE;
  taken = hts_check_argv(3, words, NULL) == HTS_LIVE_OK;
  freet(utf8);
  return taken;
}

// see Shell.h
int launchCheckCases(CString *err) {
  static const struct { const char *field; const char *refused; } cases[] = {
    { "https://www.example.com/", NULL },
    { "", NULL },
    { " \r\n\t ", NULL },
    { "https://a.example/\r\nhttps://b.example/", NULL },
    { "https://a.example/x\"y", NULL },               /* a quote inside is data */
    { "https://caf\xE9.example/", NULL },             /* Latin-1, as the ANSI box holds it */
    { "\"https://www.example.com/\"", "\"https://www.example.com/\"" },
    { "https://a.example/ \"https://b.example/\"", "\"https://b.example/\"" },
    { "https://a.example/\r\n\"https://b.example/\"\r\n\"c\"", "\"https://b.example/\"" },
    { "\"\"", "\"\"" },
    { "--no-such-option", "--no-such-option" },
    /* a login bundle the address names */
    { "https://a.example/#httrack-bundle=a.example", NULL },
    { "https://a.example/#httrack-bundle=..", "https://a.example/#httrack-bundle=.." },
    /* the scan rules box */
    { "+*.png -*.gif", NULL },
    { "-*.gif\r\n+*.example.com/*\r\n-mime:application/*", NULL },
    { "+*.png \"-*.gif\"", "\"-*.gif\"" },
    { "\"+*.png\"", "\"+*.png\"" },
    { "-", "-" },
    { "+*.png\r\n+", "+" },
    { NULL, NULL }
  };
  int nchecks = 0;

  for(int k = 0 ; cases[k].field != NULL ; k++) {
    CString token;
    const BOOL refused = launchTokenRefused(cases[k].field, &token);

    if (refused != (cases[k].refused != NULL)
        || (refused && token != cases[k].refused)) {
      char msg[1024];

      snprintf(msg, sizeof(msg), "launch check of '%s' refused '%s', expected '%s'",
               cases[k].field, refused ? (LPCSTR) token : "(nothing)",
               cases[k].refused != NULL ? cases[k].refused : "(nothing)");
      *err = msg;
      return 0;
    }
    nchecks++;
  }
  /* The words a project file could not have written, which a launch asks about. */
  static const struct { const char *field; const char *unsafe; } unsafe[] = {
    { "https://a.example/\r\nhttps://b.example/", NULL },
    { "-*.gif\r\n+*.example.com/*\r\n-mime:application/*", NULL },
    { "-F Mozilla/5.0", NULL },                       /* a value is a word of its own */
    { "-V calc.exe", "-V" },
    { "https://a.example/ -%W x.dll", "-%W" },
    { "https://a.example/ -F", "-F" },
    { "https://a.example/\t-F Mozilla\r\n-V calc.exe", "-V" },
    { "https://a.example/#httrack-bundle=a.example", NULL },   /* its own host's login */
    { "https://b.example/#httrack-bundle=a.example", "https://b.example/#httrack-bundle=a.example" },
    { NULL, NULL }
  };
  for(int k = 0 ; unsafe[k].field != NULL ; k++) {
    CString word;
    const BOOL found = launchWordUnsafe(unsafe[k].field, &word);

    if (found != (unsafe[k].unsafe != NULL)
        || (found && word != unsafe[k].unsafe)) {
      char msg[1024];

      snprintf(msg, sizeof(msg), "launch safety of '%s' named '%s', expected '%s'",
               unsafe[k].field, found ? (LPCSTR) word : "(nothing)",
               unsafe[k].unsafe != NULL ? unsafe[k].unsafe : "(nothing)");
      *err = msg;
      return 0;
    }
    nchecks++;
  }
  /* A '-' value goes through unless the engine reads it as an option (#1425). */
  static const struct { const char *option; const char *value; BOOL taken; } values[] = {
    { "-F", "-O/etc", TRUE },
    { "-F", "-x", FALSE },
    { "-%F", "-abc", TRUE },
    { "-%R", "-ref", TRUE },
    { "-%l", "-en-us", TRUE },
    { "-%l", "-q", FALSE },
    { "-N", "-files/%n.%t", TRUE },
    { "-N", "-%h%p", FALSE },
    { "-N", "-x", FALSE },
    { NULL, NULL, FALSE }
  };
  for(int k = 0 ; values[k].option != NULL ; k++) {
    if (engineTakesValue(values[k].option, values[k].value) != values[k].taken) {
      char msg[256];

      snprintf(msg, sizeof(msg), "the engine %s '%s %s', expected the opposite",
               values[k].taken ? "refused" : "took", values[k].option, values[k].value);
      *err = msg;
      return 0;
    }
    nchecks++;
  }
  return nchecks;
}
