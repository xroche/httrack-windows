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
/*       re-login during a crawl                                */
/* Author: Xavier Roche                                         */
/* ------------------------------------------------------------ */

#include "relogin.h"

#include <stdio.h>
#include <string.h>

ReloginTracker::ReloginTracker() {
  Reset();
}

void ReloginTracker::Reset() {
  count = 0;
  userPause = false;
  reloadHold = false;
}

ReloginTracker::Entry *ReloginTracker::Find(const char *bundle) {
  for (size_t i = 0; i < count; i++) {
    if (strcmp(entries[i].name, bundle) == 0)
      return &entries[i];
  }
  return NULL;
}

ReloginDecision ReloginTracker::OnChallenge(const char *bundle, const char *open,
                                            const char *login) {
  ReloginDecision d = {false, false};
  Entry *e;

  if (login == NULL)
    login = "";
  if (bundle == NULL || strlen(bundle) >= RELOGIN_NAME_MAX)
    return d;
  e = Find(bundle);
  if (e != NULL) {
    d.pause = e->state == Prompting;
    return d;
  }
  if (count >= RELOGIN_MAX_BUNDLES || strlen(open) >= RELOGIN_URL_MAX ||
      strlen(login) >= RELOGIN_URL_MAX)
    return d;
  e = &entries[count++];
  memcpy(e->name, bundle, strlen(bundle) + 1);
  memcpy(e->open, open, strlen(open) + 1);
  memcpy(e->login, login, strlen(login) + 1);
  e->taken = false;
  e->state = Prompting;
  d.pause = true;
  d.prompt = true;
  return d;
}

bool ReloginTracker::TakePrompt(ReloginPrompt *out) {
  for (size_t i = 0; i < count; i++) {
    Entry *const e = &entries[i];

    if (e->state == Prompting && !e->taken) {
      e->taken = true;
      memcpy(out->bundle, e->name, sizeof(out->bundle));
      memcpy(out->open, e->open, sizeof(out->open));
      memcpy(out->login, e->login, sizeof(out->login));
      return true;
    }
  }
  return false;
}

void ReloginTracker::Spend(const char *bundle) {
  Entry *const e = bundle != NULL ? Find(bundle) : NULL;

  if (e != NULL)
    e->state = Spent;
}

void ReloginTracker::Stop() {
  for (size_t i = 0; i < count; i++)
    entries[i].state = Spent;
  userPause = false;
  reloadHold = false;
}

bool ReloginTracker::ReloginHolds() const {
  if (reloadHold)
    return true;
  for (size_t i = 0; i < count; i++) {
    if (entries[i].state == Prompting)
      return true;
  }
  return false;
}

bool ReloginTracker::ShouldPause() const {
  return userPause || ReloginHolds();
}

/* Copies the N bytes at S and then the string T into OUT. FALSE when they do not fit. */
static bool joinInto(char *out, size_t out_size, const char *s, size_t n, const char *t) {
  const size_t tn = strlen(t);

  if (n >= out_size || tn >= out_size - n)
    return false;
  memcpy(out, s, n);
  memcpy(out + n, t, tn + 1);
  return true;
}

/* The length of the scheme of S with its "://", or 0 unless S is http or https. */
static size_t webScheme(const char *s) {
  if (strncmp(s, "http://", 7) == 0)
    return 7;
  if (strncmp(s, "https://", 8) == 0)
    return 8;
  return 0;
}

bool reloginOpenUrl(const char *url, const char *location, bool bot, char *out,
                    size_t out_size) {
  const size_t scheme = webScheme(url);
  size_t host, dir;

  if (scheme == 0)
    return false;
  /* The engine masks the password of URL, so a "user:***@" is dropped, not opened. */
  {
    const size_t auth = strcspn(url + scheme, "/?#@");

    if (url[scheme + auth] == '@') {
      char bare[RELOGIN_URL_MAX];

      if (!joinInto(bare, sizeof(bare), url, scheme, url + scheme + auth + 1))
        return false;
      return reloginOpenUrl(bare, location, bot, out, out_size);
    }
  }
  if (bot || location == NULL || location[0] == '\0')
    return joinInto(out, out_size, url, 0, url);
  if (webScheme(location) != 0)
    return joinInto(out, out_size, location, 0, location);
  host = scheme + strcspn(url + scheme, "/?#");
  /* "//host/path" keeps the scheme, "/path" the scheme and host. */
  if (location[0] == '/' && location[1] == '/')
    return joinInto(out, out_size, url, scheme - 2, location);
  if (location[0] == '/')
    return joinInto(out, out_size, url, host, location);
  /* "page" and "?q" resolve in the asked page's folder, or against the page itself. */
  dir = host + strcspn(url + host, "?#");
  if (location[0] == '?')
    return joinInto(out, out_size, url, dir, location);
  while (dir > host && url[dir - 1] != '/')
    dir--;
  if (dir == host) {
    const size_t n = strlen(location);

    if (!joinInto(out, out_size, url, host, "/") || n >= out_size - (host + 1))
      return false;
    memcpy(out + host + 1, location, n + 1);
    return true;
  }
  return joinInto(out, out_size, url, dir, location);
}

bool reloginBundleAddress(const char *box, const char *bundle, char *out,
                          size_t out_size) {
  static const char suffix[] = "#httrack-bundle=";
  const char *p = box;

  while (*p != '\0') {
    const size_t len = strcspn(p, " \t\r\n");

    if (len > 0) {
      const char *const mark = strstr(p, suffix);

      if (mark != NULL && mark < p + len) {
        const char *const name = mark + sizeof(suffix) - 1;
        const size_t name_len = (size_t) (p + len - name);

        if (name_len == strlen(bundle) && memcmp(name, bundle, name_len) == 0)
          return joinInto(out, out_size, p, (size_t) (mark - p), "");
      }
      p += len;
    } else {
      p++;
    }
  }
  return false;
}

/* Fails the selftest with WHAT unless COND holds. */
#define RELOGIN_CHECK(cond, what)                    \
  do {                                               \
    n++;                                             \
    if (!(cond)) {                                   \
      snprintf(err, err_size, "check %d: %s", n, what); \
      return 0;                                      \
    }                                                \
  } while (0)

int reloginCheckCases(char *err, size_t err_size) {
  static ReloginTracker t;
  char name[RELOGIN_NAME_MAX + 1];
  ReloginDecision d;
  int n = 0;

  t.Reset();
  d = t.OnChallenge(NULL);
  RELOGIN_CHECK(!d.pause && !d.prompt, "no bundle continues");
  RELOGIN_CHECK(!t.ShouldPause(), "an ignored challenge holds no pause");

  d = t.OnChallenge("a.example");
  RELOGIN_CHECK(d.pause && d.prompt, "the first wall prompts");
  d = t.OnChallenge("a.example");
  RELOGIN_CHECK(d.pause && !d.prompt, "a second wall waits for the open browser");
  RELOGIN_CHECK(t.ShouldPause(), "an open browser holds the pause");

  d = t.OnChallenge("b.example");
  RELOGIN_CHECK(d.pause && d.prompt, "another bundle prompts on its own");
  t.Spend("a.example");
  RELOGIN_CHECK(t.ShouldPause(), "the other open browser still holds the pause");
  t.Spend("b.example");
  RELOGIN_CHECK(!t.ShouldPause(), "spent bundles hold no pause");

  d = t.OnChallenge("a.example");
  RELOGIN_CHECK(!d.pause && !d.prompt, "a spent bundle continues, so no loop");

  t.SetUserPause(true);
  RELOGIN_CHECK(t.ShouldPause() && !t.ReloginHolds(), "the user pause holds, alone");
  d = t.OnChallenge("c.example");
  t.Spend("c.example");
  RELOGIN_CHECK(t.ShouldPause() && t.UserPause(), "a re-login keeps the user pause");
  t.SetUserPause(false);
  RELOGIN_CHECK(!t.ShouldPause(), "releasing the user pause resumes");

  t.SetReloadHold(true);
  RELOGIN_CHECK(t.ShouldPause() && t.ReloginHolds(), "a reload not yet applied holds the pause");
  t.SetReloadHold(false);

  d = t.OnChallenge("d.example");
  t.SetUserPause(true);
  t.SetReloadHold(true);
  t.Stop();
  RELOGIN_CHECK(!t.ShouldPause() && !t.UserPause(), "a stop drops every hold");
  d = t.OnChallenge("d.example");
  RELOGIN_CHECK(!d.pause, "a bundle spent by a stop continues");

  memset(name, 'x', RELOGIN_NAME_MAX);
  name[RELOGIN_NAME_MAX] = '\0';
  d = t.OnChallenge(name);
  RELOGIN_CHECK(!d.pause, "an over-long name never pauses");

  t.Reset();
  for (int i = 0; i < RELOGIN_MAX_BUNDLES; i++) {
    snprintf(name, sizeof(name), "b%d", i);
    d = t.OnChallenge(name);
    t.Spend(name);
  }
  RELOGIN_CHECK(d.prompt, "the last tracked bundle still prompts");
  d = t.OnChallenge("one-too-many");
  RELOGIN_CHECK(!d.pause && !d.prompt, "a bundle past the table continues");

  t.SetUserPause(true);
  t.SetReloadHold(true);
  t.Reset();
  RELOGIN_CHECK(!t.ShouldPause() && !t.UserPause(), "a reset clears everything");
  d = t.OnChallenge("a.example");
  RELOGIN_CHECK(d.prompt, "a new mirror prompts again");
  d = t.OnChallenge("b.example");
  t.Spend("b.example");
  RELOGIN_CHECK(t.ShouldPause(), "an earlier open browser holds past a later spent one");

  {
    static ReloginPrompt p;
    static char longUrl[RELOGIN_URL_MAX + 1];

    t.Reset();
    t.OnChallenge("z.example", "https://z.example/");
    t.TakePrompt(&p);
    t.Reset();
    t.OnChallenge("a.example", "https://a.example/login", "https://a.example/signin");
    t.OnChallenge("a.example", "https://a.example/other", NULL);
    t.OnChallenge("b.example", "https://b.example/signin", NULL);
    RELOGIN_CHECK(t.TakePrompt(&p) && strcmp(p.bundle, "a.example") == 0 &&
                  strcmp(p.open, "https://a.example/login") == 0 &&
                  strcmp(p.login, "https://a.example/signin") == 0,
                  "the first prompt keeps the first wall's page and the login line");
    RELOGIN_CHECK(t.TakePrompt(&p) && strcmp(p.bundle, "b.example") == 0 &&
                  p.login[0] == '\0', "a bundle with no login line takes an empty one");
    RELOGIN_CHECK(!t.TakePrompt(&p), "a prompt is taken once");
    t.OnChallenge("c.example", "https://c.example/");
    t.Spend("c.example");
    RELOGIN_CHECK(!t.TakePrompt(&p), "a prompt spent before it was taken never opens");

    memset(longUrl, 'x', RELOGIN_URL_MAX);
    longUrl[RELOGIN_URL_MAX] = '\0';
    d = t.OnChallenge("d.example", longUrl, NULL);
    RELOGIN_CHECK(!d.pause && !t.TakePrompt(&p), "a page that does not fit continues");
    d = t.OnChallenge("e.example", "https://e.example/", longUrl);
    RELOGIN_CHECK(!d.pause && !t.TakePrompt(&p), "a login line that does not fit continues");
  }

  {
    static const struct {
      const char *url, *location;
      bool bot;
      const char *want;
    } open[] = {
      {"https://a.example/m/page?x=1", "https://sso.example/login", false,
       "https://sso.example/login"},
      {"https://a.example/m/page", "//sso.example/login", false, "https://sso.example/login"},
      {"https://a.example:8443/m/page", "/login?next=%2Fm", false,
       "https://a.example:8443/login?next=%2Fm"},
      {"https://a.example/m/page?x=1", "login", false, "https://a.example/m/login"},
      {"https://a.example/m/page?x=1", "?expired=1", false,
       "https://a.example/m/page?expired=1"},
      {"https://a.example", "login", false, "https://a.example/login"},
      {"http://a.example/m/", "", false, "http://a.example/m/"},
      {"https://a.example/m/page", "/login", true, "https://a.example/m/page"},
      {"ftp://a.example/m/page", "/login", false, NULL},
      {"https://me:***@a.example/m/page", "/login", false, "https://a.example/login"},
      {"https://me:***@a.example/m/page", "", true, "https://a.example/m/page"},
    };
    char out[RELOGIN_URL_MAX];

    for (size_t i = 0; i < sizeof(open) / sizeof(open[0]); i++) {
      const bool ok = reloginOpenUrl(open[i].url, open[i].location, open[i].bot, out,
                                     sizeof(out));

      RELOGIN_CHECK(open[i].want == NULL ? !ok : ok && strcmp(out, open[i].want) == 0,
                    open[i].url);
    }
    RELOGIN_CHECK(!reloginOpenUrl("https://a.example/", "/login", false, out, 20),
                  "an address that does not fit is refused");
  }

  {
    static const char box[] =
      "https://www.a.example/start#httrack-bundle=a.example\r\n"
      "  https://b.example/#httrack-bundle=b.example.org\t"
      "https://c.example/#httrack-bundle=b.example";
    char out[RELOGIN_URL_MAX];

    RELOGIN_CHECK(reloginBundleAddress(box, "a.example", out, sizeof(out)) &&
                  strcmp(out, "https://www.a.example/start") == 0,
                  "the address naming the bundle, without its fragment");
    RELOGIN_CHECK(reloginBundleAddress(box, "b.example", out, sizeof(out)) &&
                  strcmp(out, "https://c.example/") == 0,
                  "a longer name is not a match");
    RELOGIN_CHECK(!reloginBundleAddress(box, "b.example.org.uk", out, sizeof(out)),
                  "a shorter name is not a match");
    RELOGIN_CHECK(!reloginBundleAddress(box, "example", out, sizeof(out)),
                  "a name no address carries");
    RELOGIN_CHECK(!reloginBundleAddress(box, "a.example", out, 10),
                  "an address that does not fit is refused");
  }
  return n;
}
