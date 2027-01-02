#!/usr/bin/env python3
"""Build and run tools/default-base-path-test.cpp, and check that WhttDefaultBasePath()
calls the function it tests."""

import os
import re
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

EXPECTED_LINE = "default base path ok on 17 checks"


def source(name):
    text = open(os.path.join(ROOT, "WinHTTrack", name), encoding="utf-8").read()
    return re.sub(r"/\*.*?\*/|//[^\n]*", "", text, flags=re.S)


def main():
    body = re.search(
        r"^CString WhttDefaultBasePath\(\) \{\n(.*?)^\}",
        source("Shell.cpp"),
        re.M | re.S,
    )
    if body is None or not re.search(
        r"CSIDL_PROFILE.*return profileBasePath\(profile, old\)\.c_str\(\);",
        body.group(1),
        re.S,
    ):
        sys.exit(
            "WhttDefaultBasePath() no longer builds the path with profileBasePath()"
        )

    cxx = os.environ.get("CXX") or ("clang++" if shutil.which("clang++") else "g++")
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "default-base-path-test")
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
                os.path.join(ROOT, "tools", "default-base-path-test.cpp"),
                os.path.join(ROOT, "WinHTTrack", "default-base-path.cpp"),
            ],
            check=True,
        )
        out = subprocess.run([exe], stdout=subprocess.PIPE, text=True)
    sys.stdout.write(out.stdout)
    if out.returncode != 0 or out.stdout.strip() != EXPECTED_LINE:
        sys.exit("expected %r" % EXPECTED_LINE)


if __name__ == "__main__":
    main()
