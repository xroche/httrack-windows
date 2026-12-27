#!/usr/bin/env python3
"""Compile and run tools/cookie-file-test.cpp, then check that --selftest still runs the
same cases and that all three callers pin one count.

The GUI only builds under MSVC, so the --selftest run cannot be rerun in review and cannot
be mutated in a pull request. This is the half that runs on ubuntu.
"""

import argparse
import os
import re
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

EXPECTED_LINE = "cookie file ok on 5 checks"


def read(path):
    with open(path, encoding="utf-8") as f:
        return f.read()


def main():
    ap = argparse.ArgumentParser()
    # CI still passes it, and nothing here reads the engine any more.
    ap.add_argument("--engine", help="ignored")
    ap.add_argument("--cxx", default=os.environ.get("CXX", "g++"))
    args = ap.parse_args()

    checked = 0
    cases = read(os.path.join(ROOT, "WinHTTrack", "cookie-file.cpp"))

    # 1. --selftest has to still run the cases, or the Windows half stopped being checked.
    #    Anchored on the assignment, because a bare call can sit in a comment.
    selftest = read(os.path.join(ROOT, "WinHTTrack", "WinHTTrack.cpp"))
    if "const int nchecks = cookieFileCheckCases(&err);" not in selftest:
        sys.exit(
            "WinHTTrack.cpp no longer calls cookieFileCheckCases(): --selftest stopped "
            "running the cookie-file cases"
        )
    checked += 1

    # 2. All three expected counts have to agree, or one of them stops being a pin. The
    #    workflow matcher is in here because the pairing step in that same workflow
    #    compares only the text before the number.
    workflow = read(os.path.join(ROOT, ".github", "workflows", "windows-build.yml"))
    pins = {
        # Anchored on the call, because every --selftest block has an nchecks guard.
        "--selftest": re.search(
            r"cookieFileCheckCases\(&err\);[\s\S]*?nchecks != (\d+)\)", selftest
        ),
        "this harness": re.search(
            r"define CF_EXPECTED_CHECKS (\d+)",
            read(os.path.join(ROOT, "tools", "cookie-file-test.cpp")),
        ),
        "the workflow matcher": re.search(r"cookie file ok on (\d+) checks", workflow),
    }
    if any(m is None for m in pins.values()):
        sys.exit(
            "cannot read the expected check count from %s"
            % ", ".join(k for k, m in pins.items() if m is None)
        )
    wanted = re.search(r"cookie file ok on (\d+) checks", EXPECTED_LINE).group(1)
    disagree = {k: m.group(1) for k, m in pins.items() if m.group(1) != wanted}
    if disagree:
        sys.exit(
            "the expected check count is %s here, and %s"
            % (wanted, ", ".join("%s in %s" % (v, k) for k, v in disagree.items()))
        )
    checked += 1

    # 3. The count has to be the accumulator. A literal returned there would satisfy every
    #    pin with each case deleted, and no run of the C could tell the difference.
    if "\n  return nchecks;\n}\n" not in cases:
        sys.exit(
            "cookieFileCheckCases() no longer ends by returning nchecks: the printed "
            "count would hold whether or not the cases ran"
        )
    checked += 1

    print("%d source checks pass" % checked)

    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "cookie-file-test")
        subprocess.run(
            [
                args.cxx,
                "-std=c++14",
                "-Wall",
                "-Wextra",
                "-Werror",
                "-o",
                exe,
                os.path.join(ROOT, "tools", "cookie-file-test.cpp"),
                os.path.join(ROOT, "WinHTTrack", "cookie-file.cpp"),
                "-DCOOKIE_FILE_TEST",
                "-I" + os.path.join(ROOT, "tools"),
                "-I" + os.path.join(ROOT, "WinHTTrack"),
            ],
            check=True,
        )
        # stdout only: capturing stderr too would swallow the harness's own FAIL line into
        # the traceback, leaving a reader the count but not which case broke.
        out = subprocess.run(
            [exe], check=True, stdout=subprocess.PIPE, text=True
        ).stdout
        if EXPECTED_LINE not in out:
            sys.exit("the harness printed %r, with no %r in it" % (out, EXPECTED_LINE))
        sys.stdout.write(out)


if __name__ == "__main__":
    main()
