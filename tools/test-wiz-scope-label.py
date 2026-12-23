#!/usr/bin/env python3
"""Check that each host-scope row of the "Link detected" dialog gets the catalog string
that says what the row does, and that both labels follow the selected host.

Radio 6 (IDC_ch7) excludes the host and radio 7 (IDC_ch8) mirrors it, so a swap makes the
dialog do the opposite of its label. lang.def comes from the engine, so --engine points
at its checkout.
"""

import argparse
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ROWS = {"m_fmtExclude": ("IDC_ch7", "Ignore"), "m_fmtInclude": ("IDC_ch8", "Mirror")}


def read(path):
    with open(path, encoding="utf-8", errors="replace") as f:
        return f.read()


def lang_def(text):
    lines = text.splitlines()
    return {
        lines[i]: lines[i + 1]
        for i in range(len(lines) - 1)
        if lines[i].startswith("LANG_")
    }


def problems(dialog, strings, rc):
    found = []
    if "lnk == 6 ? HTS_WIZARD_SCOPE_EXCLUDE : HTS_WIZARD_SCOPE_INCLUDE" not in dialog:
        found.append("WizLinkAnswer() no longer maps radio 6 to exclude")
    for member, (ctl, verb) in ROWS.items():
        m = re.search(r"\b%s = LANG\((LANG_\w+)\)" % member, dialog)
        text = strings.get(m.group(1), "") if m else ""
        if not text.startswith(verb):
            found.append(
                "%s does not take a lang.def string starting with %s" % (member, verb)
            )
        wiring = (
            r"label = %s;\s*label\.Replace\(\"%%s\", host\);\s*"
            r"SetDlgItemTextLang\(this, %s, label\);"
        )
        if not re.search(wiring % (member, ctl), dialog):
            found.append("%s is not the label written to %s" % (member, ctl))
        m = re.search(r'CONTROL\s+"([^"]*)",%s,' % ctl, rc)
        if m is None or not m.group(1).startswith(verb):
            found.append("the .rc caption of %s does not start with %s" % (ctl, verb))
    # The labels are filled when the dialog opens and each time the host changes.
    for call in (
        r"SetCurSel\(0\);\s*UpdateScopeLabels\(\);",
        r"ON_CBN_SELCHANGE\(IDC_hostscope, OnSelchangeHostscope\)",
        r"OnSelchangeHostscope\(\)\s*\{\s*UpdateScopeLabels\(\);",
    ):
        if not re.search(call, dialog):
            found.append("the labels are not refreshed: no match for %s" % call)
    return found


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument(
        "--engine",
        default=os.path.join(os.path.dirname(ROOT), "httrack"),
        help="the engine checkout holding lang.def",
    )
    args = ap.parse_args()

    lang_path = os.path.join(args.engine, "lang.def")
    if not os.path.exists(lang_path):
        sys.exit(
            "%s: no engine lang.def. Check the engine out, or pass --engine."
            % lang_path
        )
    strings = lang_def(read(lang_path))
    dialog = read(os.path.join(ROOT, "WinHTTrack", "WizLinks.cpp"))
    rc = read(os.path.join(ROOT, "WinHTTrack", "WinHTTrack.rc"))

    found = problems(dialog, strings, rc)
    if found:
        sys.exit("\n".join(found))

    # Controls: each way of breaking the dialog has to fail.
    swap = {
        "LANG_M10": "LANG_M11",
        "LANG_M11": "LANG_M10",
        "IDC_ch7": "IDC_ch8",
        "IDC_ch8": "IDC_ch7",
    }
    mutants = {
        "strings swapped": re.sub(r"LANG_M1[01]\b", lambda m: swap[m.group()], dialog),
        "rows swapped": re.sub(r"IDC_ch[78]\b", lambda m: swap[m.group()], dialog),
        "never refreshed": dialog.replace("UpdateScopeLabels();", ";"),
    }
    for what, mutant in mutants.items():
        if mutant == dialog or not problems(mutant, strings, rc):
            sys.exit("the check passed with the %s, so it checks nothing" % what)
    print("scope rows ok on %d checks and %d controls" % (len(ROWS), len(mutants)))


if __name__ == "__main__":
    main()
