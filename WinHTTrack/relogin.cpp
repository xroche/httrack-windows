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
  stopped = false;
}

ReloginTracker::Entry *ReloginTracker::Find(const char *bundle) {
  for (size_t i = 0; i < count; i++) {
    if (strcmp(entries[i].name, bundle) == 0)
      return &entries[i];
  }
  return NULL;
}

ReloginDecision ReloginTracker::OnChallenge(const char *bundle, const char *target,
                                            const char *login, const char *bundle_url) {
  ReloginDecision d = {false, false};
  Entry *e;

  if (target == NULL)
    target = "";
  if (login == NULL)
    login = "";
  if (bundle_url == NULL)
    bundle_url = "";
  if (stopped || bundle == NULL || strlen(bundle) >= RELOGIN_NAME_MAX)
    return d;
  e = Find(bundle);
  if (e != NULL) {
    d.pause = e->state == Prompting;
    return d;
  }
  if (count >= RELOGIN_MAX_BUNDLES || strlen(target) >= RELOGIN_URL_MAX ||
      strlen(login) >= RELOGIN_URL_MAX || strlen(bundle_url) >= RELOGIN_URL_MAX)
    return d;
  e = &entries[count++];
  memcpy(e->name, bundle, strlen(bundle) + 1);
  memcpy(e->target, target, strlen(target) + 1);
  memcpy(e->login, login, strlen(login) + 1);
  memcpy(e->bundle_url, bundle_url, strlen(bundle_url) + 1);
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
      memcpy(out->target, e->target, sizeof(out->target));
      memcpy(out->login, e->login, sizeof(out->login));
      memcpy(out->bundle_url, e->bundle_url, sizeof(out->bundle_url));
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
  stopped = true;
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

/* Does S start with PREFIX, in any case? PREFIX is lower case. */
static bool startsWithNoCase(const char *s, const char *prefix) {
  for (; *prefix != '\0'; s++, prefix++) {
    const char c = *s >= 'A' && *s <= 'Z' ? (char) (*s - 'A' + 'a') : *s;

    if (c != *prefix)
      return false;
  }
  return true;
}

bool reloginWebUrl(const char *url) {
  return url != NULL &&
         (startsWithNoCase(url, "http://") || startsWithNoCase(url, "https://"));
}

bool reloginWanted(const char *bundle, const char *bundle_url, bool wall,
                   const char *target) {
  return bundle != NULL && bundle_url != NULL && bundle_url[0] != '\0' && wall &&
         reloginWebUrl(target);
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
  d = t.OnChallenge("new.example");
  RELOGIN_CHECK(!d.pause && !d.prompt, "a bundle first seen after a stop continues");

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
    t.OnChallenge("a.example", "https://a.example/login", "https://a.example/signin",
                  "https://www.a.example/start");
    t.OnChallenge("a.example", "https://a.example/other", NULL, "https://a.example/");
    t.OnChallenge("b.example", "https://b.example/signin", NULL);
    RELOGIN_CHECK(t.TakePrompt(&p) && strcmp(p.bundle, "a.example") == 0 &&
                  strcmp(p.target, "https://a.example/login") == 0 &&
                  strcmp(p.login, "https://a.example/signin") == 0 &&
                  strcmp(p.bundle_url, "https://www.a.example/start") == 0,
                  "the first prompt keeps the first wall's target, login line and bundle URL");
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
    d = t.OnChallenge("f.example", "https://f.example/", NULL, longUrl);
    RELOGIN_CHECK(!d.pause && !t.TakePrompt(&p), "a bundle URL that does not fit continues");
  }

  {
    static const struct {
      const char *url;
      bool web;
    } web[] = {
      {"https://a.example/login", true},
      {"HTTP://a.example/", true},
      {"ftp://a.example/", false},
      {"file:///C:/Windows/win.ini", false},
      {"javascript:alert(1)", false},
      {"https:/a.example/", false},
      {"http:/a.example/", false},
      {"", false},
    };

    for (size_t i = 0; i < sizeof(web) / sizeof(web[0]); i++)
      RELOGIN_CHECK(reloginWebUrl(web[i].url) == web[i].web, web[i].url);
    RELOGIN_CHECK(!reloginWebUrl(NULL), "no page is not a web page");
  }

  {
    static const char page[] = "https://a.example/login";
    static const char start[] = "https://www.a.example/";

    RELOGIN_CHECK(reloginWanted("a.example", start, true, page), "a login wall pauses");
    RELOGIN_CHECK(!reloginWanted(NULL, start, true, page), "no bundle never pauses");
    RELOGIN_CHECK(!reloginWanted("a.example", NULL, true, page) &&
                  !reloginWanted("a.example", "", true, page),
                  "a bundle with no start URL never pauses");
    RELOGIN_CHECK(!reloginWanted("a.example", start, false, page),
                  "a redirect elsewhere never pauses");
    RELOGIN_CHECK(!reloginWanted("a.example", start, true, "ftp://a.example/"),
                  "a target that is not a web page never pauses");
  }
  return n;
}
