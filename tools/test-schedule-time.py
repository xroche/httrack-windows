#!/usr/bin/env python3
"""Build and run tools/schedule-time-test.cpp, and check that both readers of the
scheduled start time call the parser it tests."""

import os
import re
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

EXPECTED_LINE = "schedule time ok on 19 checks"


def source(name):
    text = open(os.path.join(ROOT, "WinHTTrack", name), encoding="utf-8").read()
    return re.sub(r"/\*.*?\*/|//[^\n]*", "", text, flags=re.S)


def main():
    shell = source("Shell.cpp")
    for field, top in (("hh", 23), ("mm", 59), ("ss", 59)):
        if not re.search(
            r"scheduleField\(ShellOptions->%s, %d, &\w\)" % (field, top), shell
        ):
            sys.exit(
                "Shell.cpp no longer reads the %s field with scheduleField()" % field
            )
    if re.search(r"sscanf\(ShellOptions->(hh|mm|ss)", shell):
        sys.exit("Shell.cpp reads a start-time field with sscanf() again")
    trans = source("trans.cpp")
    finish = re.search(
        r"^BOOL Ctrans::OnWizardFinish\( \)\n\{(.*?)^\}", trans, re.M | re.S
    )
    if finish is None or not re.search(
        r"!scheduleField\(hh, 23, &x\)\s*\|\|\s*!scheduleField\(mm, 59, &y\)"
        r"\s*\|\|\s*!scheduleField\(ss, 59, &z\)\)\) \{[^}]*return 0;",
        finish.group(1),
    ):
        sys.exit("Ctrans::OnWizardFinish() no longer refuses a start time out of range")

    cxx = os.environ.get("CXX") or ("clang++" if shutil.which("clang++") else "g++")
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "schedule-time-test")
        subprocess.run(
            [
                cxx,
                "-std=c++14",
                "-Wall",
                "-Wextra",
                "-Werror",
                "-fsanitize=address,undefined",
                "-fno-sanitize-recover=all",
                "-o",
                exe,
                os.path.join(ROOT, "tools", "schedule-time-test.cpp"),
                os.path.join(ROOT, "WinHTTrack", "schedule-time.cpp"),
            ],
            check=True,
        )
        out = subprocess.run([exe], stdout=subprocess.PIPE, text=True)
    sys.stdout.write(out.stdout)
    if out.returncode != 0 or out.stdout.strip() != EXPECTED_LINE:
        sys.exit("expected %r" % EXPECTED_LINE)


if __name__ == "__main__":
    main()
