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
/*       re-login during a crawl: which challenge pauses, and   */
/*       who holds the pause                                    */
/* Author: Xavier Roche                                         */
/* ------------------------------------------------------------ */

#ifndef WHTT_RELOGIN_H
#define WHTT_RELOGIN_H

#include <stddef.h>

/* Bundles a crawl can track. A bundle past this never pauses the crawl. */
#define RELOGIN_MAX_BUNDLES 64

/* A bundle name holds fewer bytes than this, as in the engine. */
#define RELOGIN_NAME_MAX 128

/* An address a re-login keeps holds fewer bytes than this. */
#define RELOGIN_URL_MAX 2048

/* A browser the user interface must open for one bundle. */
struct ReloginPrompt {
  char bundle[RELOGIN_NAME_MAX];
  char target[RELOGIN_URL_MAX];      /* the page the browser opens, in UTF-8 */
  char login[RELOGIN_URL_MAX];       /* the bundle's login line, "" when it has none */
  char bundle_url[RELOGIN_URL_MAX];  /* the start URL that names the bundle */
};

/* What one challenge asks of the crawl and of the user interface. */
struct ReloginDecision {
  bool pause;   /* Should the hook return HTS_CHALLENGE_PAUSE? */
  bool prompt;  /* Must the user interface open the browser for this bundle? */
};

/* The re-login state of one mirror. A login refreshes every host of its bundle, so all
   limits are per bundle. It takes no lock: the caller serializes every call. */
class ReloginTracker {
 public:
  ReloginTracker();

  void Reset();

  /* A login wall or a bot check came for BUNDLE. The first one prompts, keeping the
     hts_challenge fields for TakePrompt(), where NULL reads as "". Later ones pause while
     that browser is open, and continue once Spend() spends the bundle. */
  ReloginDecision OnChallenge(const char *bundle, const char *target = NULL,
                              const char *login = NULL, const char *bundle_url = NULL);

  /* Copies the oldest prompt not yet taken into OUT and marks it taken. FALSE when none
     is waiting. */
  bool TakePrompt(ReloginPrompt *out);

  /* The browser for BUNDLE closed, whatever came of it. Call it BEFORE reloading the
     bundle: the engine fetches a paused URL again with no retry spent, so a spent bundle
     is what ends the loop. */
  void Spend(const char *bundle);

  /* A Stop: spends every bundle, drops every hold, and refuses later prompts, so the
     crawl never waits. */
  void Stop();

  /* The user's own Pause, kept apart so a re-login never resumes it. */
  void SetUserPause(bool on) { userPause = on; }
  bool UserPause() const { return userPause; }

  /* Holds the pause from the end of a re-login until the engine applied its reload. */
  void SetReloadHold(bool on) { reloadHold = on; }

  /* Does a re-login hold the pause: a browser still open, or a reload the engine has
     not applied yet? */
  bool ReloginHolds() const;

  /* Should the engine stay paused: a user pause, or a re-login hold? */
  bool ShouldPause() const;

 private:
  enum State { Prompting, Spent };
  struct Entry {
    char name[RELOGIN_NAME_MAX];
    State state;
    bool taken;
    char target[RELOGIN_URL_MAX];
    char login[RELOGIN_URL_MAX];
    char bundle_url[RELOGIN_URL_MAX];
  };
  Entry *Find(const char *bundle);

  Entry entries[RELOGIN_MAX_BUNDLES];
  size_t count;
  bool userPause;
  bool reloadHold;
  bool stopped;
};

/* Is URL an http or https address? A re-login browser opens nothing else, because the
   page comes from a server's redirect. */
bool reloginWebUrl(const char *url);

/* Should a challenge pause the crawl for a re-login? BUNDLE and BUNDLE_URL come from the
   hook, WALL says the answer was a login page or a bot check, and TARGET must be a web
   page. A bundle with no start URL cannot be written back, so it never pauses. */
bool reloginWanted(const char *bundle, const char *bundle_url, bool wall,
                   const char *target);

/* Shared with --selftest. Returns the number of checks run, or zero with ERR, of
   ERR_SIZE bytes, set. */
int reloginCheckCases(char *err, size_t err_size);

#endif
