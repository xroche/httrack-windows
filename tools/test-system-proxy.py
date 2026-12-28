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

EXPECTED_LINE = "system proxy ok on 52 checks"


def main():
    page = open(
        os.path.join(ROOT, "WinHTTrack", "OptionTab10.cpp"), encoding="utf-8"
    ).read()
    page = re.sub(r"/\*.*?\*/|//[^\n]*", "", page, flags=re.S)
    keystroke = re.search(r"void COptionTab10::OnChangeprox\(\).*?\n}", page, re.S)
    if not keystroke or "proxyPortColon" in keystroke.group(0):
        sys.exit("OptionTab10.cpp splits the port on every keystroke again")
    for pattern, why in (
        (
            r"if \(systemProxyHost\(data, host, sizeof\(host\)\)\)\s*"
            r"m_ctl_prox\.AddString\(host\);",
            "no longer offers the host systemProxyHost() picked",
        ),
        (
            r"void COptionTab10::TakePortFromProxy\(\)\s*\{\s*CString st;\s*"
            r"GetDlgItemText\(IDC_prox,st\);\s*"
            r"const int pos=proxyPortColon\(st\);\s*if \(pos>=0\) \{\s*"
            r"const CString port=st\.Mid\(pos\+1\);\s*"
            r"SetDlgItemTextCP\(this, IDC_prox,st\.Left\(pos\)\);\s*"
            r"if \(port\.GetLength\(\)\)\s*"
            r"SetDlgItemTextCP\(this, IDC_portprox,port\);\s*"
            r"OnChangeprox\(\);\s*\}\s*\}",
            "no longer moves the port with proxyPortColon()",
        ),
        (
            r"ON_CBN_KILLFOCUS\(IDC_prox, TakePortFromProxy\)",
            "no longer moves the port when the proxy field loses focus",
        ),
        (
            r"DoDataExchange\(CDataExchange\* pDX\)\s*\{\s*"
            r"CPropertyPage::DoDataExchange\(pDX\);\s*"
            r"if \(pDX->m_bSaveAndValidate\)\s*TakePortFromProxy\(\);",
            "no longer moves the port when the page saves",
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
