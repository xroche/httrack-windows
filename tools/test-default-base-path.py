#!/usr/bin/env python3
"""Build and run tools/default-base-path-test.cpp, and pin the body of
WhttDefaultBasePath() that calls the function it tests."""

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


# The body of WhttDefaultBasePath() with comments dropped and whitespace squeezed.
BODY = (
    "if (WhttPortable()) { const CString dir = WhttAppDir(); if (dir.GetLength() != 0) "
    'return dir + "Websites"; } const CString old = LANG(LANG_S20); '
    "if (WhttIsDirectory(old)) return old; char profile[MAX_PATH]; "
    "if (FAILED(SHGetFolderPathA(NULL, CSIDL_PROFILE, NULL, SHGFP_TYPE_CURRENT, profile)) "
    "|| !WhttIsDirectory(profile)) return old; "
    "return profileBasePath(profile, old).c_str();"
)


def main():
    body = re.search(
        r"^CString WhttDefaultBasePath\(\) \{\n(.*?)^\}",
        source("Shell.cpp"),
        re.M | re.S,
    )
    if body is None or " ".join(body.group(1).split()) != BODY:
        sys.exit("WhttDefaultBasePath() changed: update BODY here and the test cases")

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
