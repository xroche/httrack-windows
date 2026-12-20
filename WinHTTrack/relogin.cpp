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
}

ReloginTracker::Entry *ReloginTracker::Find(const char *bundle) {
  for (size_t i = 0; i < count; i++) {
    if (strcmp(entries[i].name, bundle) == 0)
      return &entries[i];
  }
  return NULL;
}

ReloginDecision ReloginTracker::OnChallenge(const char *bundle, bool trigger) {
  ReloginDecision d = {false, false};
  Entry *e;

  if (bundle == NULL || !trigger || strlen(bundle) >= RELOGIN_NAME_MAX)
    return d;
  e = Find(bundle);
  if (e != NULL) {
    d.pause = e->state == Prompting;
    return d;
  }
  if (count >= RELOGIN_MAX_BUNDLES)
    return d;
  e = &entries[count++];
  memcpy(e->name, bundle, strlen(bundle) + 1);
  e->state = Prompting;
  d.pause = true;
  d.prompt = true;
  return d;
}

void ReloginTracker::Spend(const char *bundle) {
  Entry *const e = bundle != NULL ? Find(bundle) : NULL;

  if (e != NULL)
    e->state = Spent;
}

void ReloginTracker::SpendAll() {
  for (size_t i = 0; i < count; i++)
    entries[i].state = Spent;
}

bool ReloginTracker::ShouldPause() const {
  if (userPause)
    return true;
  for (size_t i = 0; i < count; i++) {
    if (entries[i].state == Prompting)
      return true;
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
  d = t.OnChallenge(NULL, true);
  RELOGIN_CHECK(!d.pause && !d.prompt, "no bundle continues");
  d = t.OnChallenge("a.example", false);
  RELOGIN_CHECK(!d.pause && !d.prompt, "no trigger continues");
  RELOGIN_CHECK(!t.ShouldPause(), "an ignored challenge holds no pause");

  d = t.OnChallenge("a.example", true);
  RELOGIN_CHECK(d.pause && d.prompt, "the first wall prompts");
  d = t.OnChallenge("a.example", true);
  RELOGIN_CHECK(d.pause && !d.prompt, "a second wall waits for the open browser");
  RELOGIN_CHECK(t.ShouldPause(), "an open browser holds the pause");

  d = t.OnChallenge("b.example", true);
  RELOGIN_CHECK(d.pause && d.prompt, "another bundle prompts on its own");
  t.Spend("a.example");
  RELOGIN_CHECK(t.ShouldPause(), "the other open browser still holds the pause");
  t.Spend("b.example");
  RELOGIN_CHECK(!t.ShouldPause(), "spent bundles hold no pause");

  d = t.OnChallenge("a.example", true);
  RELOGIN_CHECK(!d.pause && !d.prompt, "a spent bundle continues, so no loop");

  t.SetUserPause(true);
  RELOGIN_CHECK(t.ShouldPause(), "the user pause holds");
  d = t.OnChallenge("c.example", true);
  t.Spend("c.example");
  RELOGIN_CHECK(t.ShouldPause() && t.UserPause(), "a re-login keeps the user pause");
  t.SetUserPause(false);
  RELOGIN_CHECK(!t.ShouldPause(), "releasing the user pause resumes");

  d = t.OnChallenge("d.example", true);
  t.SpendAll();
  RELOGIN_CHECK(!t.ShouldPause(), "a stop spends every open browser");
  d = t.OnChallenge("d.example", true);
  RELOGIN_CHECK(!d.pause, "a bundle spent by a stop continues");

  memset(name, 'x', RELOGIN_NAME_MAX);
  name[RELOGIN_NAME_MAX] = '\0';
  d = t.OnChallenge(name, true);
  RELOGIN_CHECK(!d.pause, "an over-long name never pauses");

  t.Reset();
  for (int i = 0; i < RELOGIN_MAX_BUNDLES; i++) {
    snprintf(name, sizeof(name), "b%d", i);
    d = t.OnChallenge(name, true);
    t.Spend(name);
  }
  RELOGIN_CHECK(d.prompt, "the last tracked bundle still prompts");
  d = t.OnChallenge("one-too-many", true);
  RELOGIN_CHECK(!d.pause && !d.prompt, "a bundle past the table continues");

  t.Reset();
  RELOGIN_CHECK(!t.ShouldPause() && !t.UserPause(), "a reset clears everything");
  d = t.OnChallenge("a.example", true);
  RELOGIN_CHECK(d.prompt, "a new mirror prompts again");
  return n;
}
