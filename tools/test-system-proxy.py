#!/usr/bin/env python3
"""Build and run tools/system-proxy-test.cpp, and check that the proxy page calls the
parser it tests."""

import os
import re
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

EXPECTED_LINE = "system proxy ok on 48 checks"


def main():
    page = open(
        os.path.join(ROOT, "WinHTTrack", "OptionTab10.cpp"), encoding="utf-8"
    ).read()
    page = re.sub(r"/\*.*?\*/|//[^\n]*", "", page, flags=re.S)
    for pattern, why in (
        (
            r"if \(systemProxyHost\(data, host, sizeof\(host\)\)\)\s*"
            r"m_ctl_prox\.AddString\(host\);",
            "no longer offers the host systemProxyHost() picked",
        ),
        (
            r"int pos=proxyPortColon\(st\);",
            "no longer finds the port with proxyPortColon()",
        ),
        (
            r'"ProxyEnable".*?enabled!=0\) \{\s*datasize=sizeof\(data\)-1;',
            "no longer skips a proxy Windows has turned off",
        ),
    ):
        if not re.search(pattern, page, re.S):
            sys.exit("OptionTab10.cpp " + why)

    # clang's UBSan sees the null pointer offset an unclosed '[' would make, and gcc's does not.
    cxx = os.environ.get("CXX") or ("clang++" if shutil.which("clang++") else "g++")
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "system-proxy-test")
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
                os.path.join(ROOT, "tools", "system-proxy-test.cpp"),
                os.path.join(ROOT, "WinHTTrack", "system-proxy.cpp"),
            ],
            check=True,
        )
        out = subprocess.run([exe], stdout=subprocess.PIPE, text=True)
    sys.stdout.write(out.stdout)
    if out.returncode != 0 or out.stdout.strip() != EXPECTED_LINE:
        sys.exit("expected %r" % EXPECTED_LINE)


if __name__ == "__main__":
    main()
