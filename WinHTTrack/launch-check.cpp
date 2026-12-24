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
#include <locale.h>
#include <wctype.h>
void splitTokensInArray(CSimpleArray<CString> &args, const CString &str);
CString launchWordShown(const CString &word);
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
BOOL launchWordsDangerous(const CString &urls, const CString &rules,
                          CSimpleArray<CString> *marked) {
  CSimpleArray<CString> words;
  char **list;                               // freet() nulls what it frees, so not const
  hts_boolean *marks;
  BOOL dangerous;
  int i;

  splitTokensInArray(words, urls);           // the split lance() makes of the two boxes
  splitTokensInArray(words, rules);
  /* an allocation failure counts as dangerous and marks every word */
  list = (char **) calloct(words.GetSize() + 1, sizeof(*list));
  marks = (hts_boolean *) calloct(words.GetSize() + 1, sizeof(*marks));
  dangerous = list == NULL || marks == NULL;
  for(i = 0 ; !dangerous && i < words.GetSize() ; i++) {
    if ((list[i] = strdupt_utf8(words[i])) == NULL)   // the bytes argv will carry
      dangerous = TRUE;
  }
  if (!dangerous)
    dangerous = hts_words_dangerous(words.GetSize(), (const char *const *) list, marks)
      ? TRUE : FALSE;
  for(i = 0 ; dangerous && i < words.GetSize() ; i++) {
    if (marks == NULL || list == NULL || list[i] == NULL || marks[i])
      marked->Add(words[i]);
  }
  if (list != NULL) {
    for(i = 0 ; i < words.GetSize() ; i++)
      freet(list[i]);
    freet(list);
  }
  freet(marks);
  return dangerous;
}

// see Shell.h
CString launchWordListShown(const CSimpleArray<CString> &words) {
  CString shown;
  int i;

  for(i = 0 ; i < words.GetSize() && i < 6 ; i++) {
    if (i > 0)
      shown += "\r\n\r\n";               /* a word that wraps must not look like two */
    shown += launchWordShown(words[i]);
  }
  if (i < words.GetSize()) {
    char more[64];

    snprintf(more, sizeof(more), "\r\n(%d more not shown)", words.GetSize() - i);
    shown += more;
  }
  return shown;
}

/* The box holds ANSI bytes, so decode them to UTF-16 to classify each character. The
   harness reads Latin-1, which is cp1252 outside 0x80-0x9F. */
#ifdef LAUNCH_CHECK_TEST
static int boxToWide(const char *s, int n, wchar_t *out) {
  for(int i = 0 ; i < n ; i++)
    out[i] = (unsigned char) s[i];
  return n;
}
static BOOL wideIsLetterOrDigit(wchar_t c) {
  static const BOOL init = setlocale(LC_CTYPE, "C.UTF-8") != NULL;

  return init && iswalnum((wint_t) c) ? TRUE : FALSE;
}
static CString wideToBox(wchar_t c) {
  return CString((char) c, 1);
}
#else
static int boxToWide(const char *s, int n, wchar_t *out) {
  return n > 0 ? MultiByteToWideChar(CP_ACP, MB_ERR_INVALID_CHARS, s, n, out, n) : 0;
}
static BOOL wideIsLetterOrDigit(wchar_t c) {
  WORD type = 0, mark = 0, dir = 0;

  /* a combining mark prints on top of the character before it, and a right-to-left letter
     reorders the word around it */
  return GetStringTypeW(CT_CTYPE1, &c, 1, &type) && (type & (C1_ALPHA | C1_DIGIT)) != 0
    && GetStringTypeW(CT_CTYPE3, &c, 1, &mark)
    && (mark & C3_NONSPACING) == 0           /* C3_DIACRITIC is set on a precomposed e-acute too */
    && GetStringTypeW(CT_CTYPE2, &c, 1, &dir) && dir != C2_RIGHTTOLEFT;
}
static CString wideToBox(wchar_t c) {
  char buf[8];
  const int n = WideCharToMultiByte(CP_ACP, 0, &c, 1, buf, sizeof(buf), NULL, NULL);

  return CString(buf, n > 0 ? n : 0);
}
#endif

// see Shell.h
CString launchWordShown(const CString &word) {
  wchar_t *wide = (wchar_t *) calloct(word.GetLength() + 1, sizeof(wchar_t));
  const int n = wide != NULL ? boxToWide(word, word.GetLength(), wide) : 0;
  CString shown;
  int i;

  if (n == 0 && !word.IsEmpty()) {           /* no memory, or bytes the code page refuses */
    for(i = 0 ; i < word.GetLength() && i < 1000 ; i++) {
      const unsigned char c = (unsigned char) word[i];
      char hex[16];

      snprintf(hex, sizeof(hex), c >= 0x20 && c < 0x7F ? "%c" : "<0x%02X>", c);
      shown += hex;
    }
    if (i < word.GetLength()) {
      char more[64];

      snprintf(more, sizeof(more), " (%d more bytes not shown)", word.GetLength() - i);
      shown += more;
    }
    freet(wide);
    return shown;
  }
  for(i = 0 ; i < n && i < 1000 ; i++) {
    const wchar_t c = wide[i];
    /* the Hangul fillers are letters that render blank */
    const BOOL filler = c == 0x115F || c == 0x1160 || c == 0x3164 || c == 0xFFA0;

    if (c < 0x80 ? c >= 0x20 && c < 0x7F : !filler && wideIsLetterOrDigit(c)) {
      shown += wideToBox(c);
    } else {
      char hex[16];

      snprintf(hex, sizeof(hex), "<U+%04X>", (unsigned int) c);
      shown += hex;
    }
  }
  if (i < n) {
    char more[64];

    snprintf(more, sizeof(more), " (%d more characters not shown)", n - i);
    shown += more;
  }
  freet(wide);
  return shown;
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
  /* Words that make a launch refuse, in the Web Addresses and Scan Rules boxes. */
  static const struct { const char *urls, *rules, *marked; } dangerous[] = {
    { "https://a.example/\r\nhttps://b.example/", "", NULL },
    { "", "-*.gif\r\n+*.example.com/*\r\n-mime:application/*", NULL },
    { "-F Mozilla/5.0", "", NULL },                   /* a value is a word of its own */
    { "-V calc.exe", "", "-V calc.exe" },
    { "-V a.exe https://a.example/ -%W x.dll", "", "-V a.exe -%W x.dll" },
    { "https://a.example/ -%W x.dll", "", "-%W x.dll" },
    { "https://a.example/ -F", "", "-F" },
    { "https://a.example/\t-F Mozilla", "-V calc.exe", "-V calc.exe" },
    { "-V a.exe", "-%W x.dll", "-V a.exe -%W x.dll" },
    /* a browser login's bundle word, named after the registrable domain */
    { "https://www.example.com/a?to=https%3A%2F%2Fx&m=a@b.com#httrack-bundle=example.com",
      "", NULL },
    { "https://www.example.org/#httrack-bundle=example.com", "",
      "https://www.example.org/#httrack-bundle=example.com" },
    /* a proxy in the other box would see the login */
    { "https://www.example.com/#httrack-bundle=example.com", "-P proxy.example:8080",
      "https://www.example.com/#httrack-bundle=example.com" },
    { "localhost:8080 intranet:8000/wiki https://user:pw@a.example/ user:pw@a.example "
      "file:///C:/site/index.html", "", NULL },
    { NULL, NULL, NULL }
  };
  for(int k = 0 ; dangerous[k].urls != NULL ; k++) {
    CSimpleArray<CString> marked;
    CString words;
    const BOOL found = launchWordsDangerous(dangerous[k].urls, dangerous[k].rules, &marked);

    for(int i = 0 ; i < marked.GetSize() ; i++)
      words += CString(i > 0 ? " " : "") + marked[i];
    if (found != (dangerous[k].marked != NULL)
        || (found && words != dangerous[k].marked)) {
      char msg[1024];

      snprintf(msg, sizeof(msg), "launch danger of '%s' + '%s' marked '%s', expected '%s'",
               dangerous[k].urls, dangerous[k].rules, found ? (LPCSTR) words : "(nothing)",
               dangerous[k].marked != NULL ? dangerous[k].marked : "(nothing)");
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
  /* Cases for what the refusal shows of a word. */
  static const struct { const char *word; const char *shown; } shown[] = {
    { "https://user:pw@a.example/x", "https://user:pw@a.example/x" },   /* nothing hidden */
    { "-%W\x01x\x7F", "-%W<U+0001>x<U+007F>" },
    { "caf\xE9 \xA0\xAD\xA7", "caf\xE9 <U+00A0><U+00AD><U+00A7>" },  /* no-break space, soft hyphen, section sign */
    { NULL, NULL }
  };
  {
    CSimpleArray<CString> seven;

    for(int i = 0 ; i < 7 ; i++)
      seven.Add(CString((char) ('a' + i), 1) + (i == 0 ? "\x01" : ""));
    if (launchWordListShown(seven)
        != "a<U+0001>\r\n\r\nb\r\n\r\nc\r\n\r\nd\r\n\r\ne\r\n\r\nf\r\n(1 more not shown)") {
      *err = "a list of 7 words was not cut after 6";
      return 0;
    }
    nchecks++;
  }
  /* the cut counts the word's characters, not the escapes they become */
  {
    CString expected = CString('a', 990);

    for(int i = 0 ; i < 10 ; i++)
      expected += "<U+0001>";
    if (launchWordShown(CString('a', 990) + CString('\x01', 12))
        != expected + " (2 more characters not shown)") {
      *err = "a word of 1002 characters was not cut after 1000";
      return 0;
    }
    nchecks++;
  }
  for(int k = 0 ; shown[k].word != NULL ; k++) {
    const CString got = launchWordShown(shown[k].word);

    if (got != shown[k].shown) {
      char msg[1024];

      snprintf(msg, sizeof(msg), "launch word '%s' shown as '%s', expected '%s'",
               shown[k].word, (LPCSTR) got, shown[k].shown);
      *err = msg;
      return 0;
    }
    nchecks++;
  }
  return nchecks;
}
