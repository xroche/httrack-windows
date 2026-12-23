#!/usr/bin/env python3
"""Compile and run tools/wiz-scope-label-test.cpp, and check that each host-scope row of
the "Link detected" dialog gets the catalog string that says what the row does.

Radio 6 (IDC_ch7) excludes the host and radio 7 (IDC_ch8) mirrors it, so a swap there
makes the dialog do the opposite of its label. lang.def is the engine's, so --engine says
where it is checked out.
"""

import argparse
import os
import re
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
EXPECTED_LINE = "scope labels ok on 12 checks"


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


def row_problems(dialog, strings, rc):
    """What is wrong with the row wiring, as a list of messages."""
    problems = []
    rows = {
        "m_fmtExclude": ("IDC_ch7", "Ignore"),
        "m_fmtInclude": ("IDC_ch8", "Mirror"),
    }
    # WizLinkAnswer() maps radio 6 to exclude, and DDX_Radio counts from IDC_ch1.
    if not re.search(
        r"lnk == 6 \? HTS_WIZARD_SCOPE_EXCLUDE : HTS_WIZARD_SCOPE_INCLUDE", dialog
    ):
        problems.append("WizLinkAnswer() no longer maps radio 6 to exclude")
    for member, (ctl, verb) in rows.items():
        m = re.search(r"\b%s = LANG\((LANG_\w+)\)" % member, dialog)
        if m is None:
            problems.append("%s is not set from a LANG_ string" % member)
            continue
        text = strings.get(m.group(1), "")
        if not text.startswith(verb):
            problems.append(
                '%s takes %s, "%s", which does not start with %s'
                % (member, m.group(1), text, verb)
            )
        if not re.search(
            r"WizScopeLabel\(%s, host, label, sizeof\(label\)\)\)\s*\n\s*"
            r"SetDlgItemTextLang\(this, %s, label\)" % (member, ctl),
            dialog,
        ):
            problems.append("%s is not the label written to %s" % (member, ctl))
        m = re.search(r'CONTROL\s+"([^"]*)",%s,' % ctl, rc)
        if m is None or not m.group(1).startswith(verb):
            problems.append(
                "the .rc caption of %s does not start with %s" % (ctl, verb)
            )
    return problems


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument(
        "--engine",
        default=os.path.join(os.path.dirname(ROOT), "httrack"),
        help="the engine checkout holding lang.def",
    )
    ap.add_argument("--cxx", default=os.environ.get("CXX", "g++"))
    args = ap.parse_args()

    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "wiz-scope-label-test")
        subprocess.run(
            [
                args.cxx,
                "-Wall",
                "-Wextra",
                "-Werror",
                "-o",
                exe,
                os.path.join(ROOT, "tools", "wiz-scope-label-test.cpp"),
                os.path.join(ROOT, "WinHTTrack", "wiz-scope-label.cpp"),
            ],
            check=True,
        )
        out = subprocess.run(
            [exe], check=True, capture_output=True, text=True
        ).stdout.strip()
    if out != EXPECTED_LINE:
        sys.exit("expected %r, got %r" % (EXPECTED_LINE, out))

    lang_path = os.path.join(args.engine, "lang.def")
    if not os.path.exists(lang_path):
        sys.exit(
            "%s: no engine lang.def. Check the engine out, or pass --engine."
            % lang_path
        )
    strings = lang_def(read(lang_path))
    dialog = read(os.path.join(ROOT, "WinHTTrack", "WizLinks.cpp"))
    rc = read(os.path.join(ROOT, "WinHTTrack", "WinHTTrack.rc"))

    problems = row_problems(dialog, strings, rc)
    if problems:
        sys.exit("\n".join(problems))
    # Control: the swap this guards against has to be caught.
    swapped = (
        dialog.replace("LANG(LANG_M11)", "LANG(@)")
        .replace("LANG(LANG_M10)", "LANG(LANG_M11)")
        .replace("LANG(@)", "LANG(LANG_M10)")
    )
    if swapped == dialog or not row_problems(swapped, strings, rc):
        sys.exit("the row check did not catch swapped strings, so it checks nothing")
    print(out)
    print("scope rows ok: exclude says Ignore, include says Mirror")


if __name__ == "__main__":
    main()
