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

  /* Forgets everything, at the start of each mirror. */
  void Reset();

  /* A challenge came for BUNDLE, the covering bundle's name or NULL. TRIGGER says that
     the answer is a login wall or a bot challenge. Only the first challenge of a bundle
     prompts. Later ones pause while that browser is open, and continue once the bundle
     is spent. */
  ReloginDecision OnChallenge(const char *bundle, bool trigger);

  /* The browser for BUNDLE closed, whatever came of it. Call it BEFORE reloading the
     bundle: the engine fetches a paused URL again with no retry spent, so a spent bundle
     is what ends the loop. */
  void Spend(const char *bundle);

  /* Spends every bundle with an open browser, for a Stop. */
  void SpendAll();

  /* The user's own Pause, kept apart so a re-login never resumes it. */
  void SetUserPause(bool on) { userPause = on; }
  bool UserPause() const { return userPause; }

  /* Should the engine stay paused: a user pause, or a browser still open? */
  bool ShouldPause() const;

 private:
  enum State { Prompting, Spent };
  struct Entry {
    char name[RELOGIN_NAME_MAX];
    State state;
  };
  Entry *Find(const char *bundle);

  Entry entries[RELOGIN_MAX_BUNDLES];
  size_t count;
  bool userPause;
};

/* Shared with --selftest. Returns the number of checks run, or zero with ERR, of
   ERR_SIZE bytes, set. */
int reloginCheckCases(char *err, size_t err_size);

#endif
