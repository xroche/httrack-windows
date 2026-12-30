#!/usr/bin/env python3
"""Build and run tools/popup-url-test.cpp, check that the WebView2 popup handler
calls the predicate it tests, and prove the cases fail when either check is dropped."""
import os
import re
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
HEADER = os.path.join(ROOT, "BrowserLogin", "popup-url.h")
EXPECTED_LINE = "popup url ok on 21 checks"


def run(tmp, header_text):
    os.makedirs(os.path.join(tmp, "BrowserLogin"), exist_ok=True)
    os.makedirs(os.path.join(tmp, "tools"), exist_ok=True)
    with open(
        os.path.join(tmp, "BrowserLogin", "popup-url.h"), "w", encoding="utf-8"
    ) as f:
        f.write(header_text)
    shutil.copy(
        os.path.join(ROOT, "tools", "popup-url-test.cpp"), os.path.join(tmp, "tools")
    )
    cxx = os.environ.get("CXX") or ("clang++" if shutil.which("clang++") else "g++")
    exe = os.path.join(tmp, "popup-url-test")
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
            os.path.join(tmp, "tools", "popup-url-test.cpp"),
        ],
        check=True,
    )
    return subprocess.run([exe], stdout=subprocess.PIPE, text=True)


def main():
    dll = open(
        os.path.join(ROOT, "BrowserLogin", "WhttBrowserLogin.cpp"), encoding="utf-8"
    ).read()
    handler = re.search(r"add_NewWindowRequested\((.*?)&token\);", dll, re.S)
    if handler is None or not re.search(
        r"if \(SUCCEEDED\(args->get_Uri\(&uri\)\) && popupUrlAllowed\(uri\)\)"
        r"\s*sender->Navigate\(uri\);",
        handler.group(1),
    ):
        sys.exit(
            "the NewWindowRequested handler no longer checks popupUrlAllowed()"
            " before Navigate()"
        )
    if len(re.findall(r"->Navigate\(", handler.group(1))) != 1:
        sys.exit(
            "the NewWindowRequested handler navigates on a path"
            " popupUrlAllowed() does not guard"
        )

    header = open(HEADER, encoding="utf-8").read()
    with tempfile.TemporaryDirectory() as tmp:
        out = run(tmp, header)
    sys.stdout.write(out.stdout)
    if out.returncode != 0 or out.stdout.strip() != EXPECTED_LINE:
        sys.exit("expected %r" % EXPECTED_LINE)
    # Negative controls: break one check at a time, and the cases must notice.
    mutants = (
        (
            "every scheme",
            r"(popupUrlAllowed\(const wchar_t \*uri\) \{)",
            r"\1\n  return uri != NULL;",
            ("FAIL: file:", "FAIL: javascript:"),
        ),
        (
            "an empty host",
            r"return host < authority \+ end && \*host != L':';",
            "return host <= authority + end;",
            ("FAIL: https:///path", "FAIL: https://:443/"),
        ),
    )
    for name, pattern, repl, wants in mutants:
        mutant, count = re.subn(pattern, repl, header)
        if count != 1:
            sys.exit("cannot build the %s negative control" % name)
        with tempfile.TemporaryDirectory() as tmp:
            bad = run(tmp, mutant)
        if bad.returncode == 0 or not all(w in bad.stdout for w in wants):
            sys.exit("the cases pass with %s allowed:\n%s" % (name, bad.stdout))
        print("negative control: allowing %s fails the cases" % name)


if __name__ == "__main__":
    main()
