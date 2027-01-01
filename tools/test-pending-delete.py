#!/usr/bin/env python3
"""Build and run tools/pending-delete-test.cpp, check that the login DLL asks
pendingMayDelete() before it deletes a queued folder, and prove both checks fail
when the code is broken."""
import os
import re
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
HEADER = os.path.join(ROOT, "BrowserLogin", "pending-delete.h")
EXPECTED_LINE = "pending delete ok on 44 checks"


def build_and_run(tmp, header_text):
    os.makedirs(os.path.join(tmp, "BrowserLogin"), exist_ok=True)
    os.makedirs(os.path.join(tmp, "tools"), exist_ok=True)
    with open(
        os.path.join(tmp, "BrowserLogin", "pending-delete.h"), "w", encoding="utf-8"
    ) as f:
        f.write(header_text)
    shutil.copy(
        os.path.join(ROOT, "tools", "pending-delete-test.cpp"),
        os.path.join(tmp, "tools"),
    )
    cxx = os.environ.get("CXX") or ("clang++" if shutil.which("clang++") else "g++")
    exe = os.path.join(tmp, "pending-delete-test")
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
            os.path.join(tmp, "tools", "pending-delete-test.cpp"),
        ],
        check=True,
    )
    return subprocess.run([exe], stdout=subprocess.PIPE, text=True)


def strip_comments(text):
    return re.sub(r"/\*.*?\*/|//[^\n]*", "", text, flags=re.S)


def body_of(dll, name):
    m = re.search(r"^static [^\n(]*\b%s\([^)]*\) \{\n.*?^\}$" % name, dll, re.M | re.S)
    return m.group(0) if m else None


def wiring_error(dll):
    """Returns the first wiring check DLL fails, or None."""
    pending = body_of(dll, "processPending")
    if pending is None:
        return "processPending() is still there"
    if not re.search(
        r"if \(!pendingMayDelete\(dir, ownRoot\(\), hasDeleteMark\(dir\), "
        r"isReparse\(dir\)\)\) \{[^{}]*\} else if \(!removeTree\(dir\)\) \{"
        r"\s*markForDelete\(dir\);\s*g_deferred\[lowerKey\(dir\)\] = dir;",
        pending,
    ):
        return "a queued line is deleted only once pendingMayDelete() allows it"
    calls = re.findall(r"removeTree\(([^)]*)\)", pending)
    if calls != ["dir", 'root + L"\\\\" + found.cFileName']:
        return "processPending() deletes nothing else (it calls removeTree on %r)" % (
            calls,
        )
    if len(re.findall(r"\bg_deferred\[", dll)) != 2:
        return "only forget() and a refused retry queue a folder"
    forget = body_of(dll, "apiForget")
    if forget is None or not re.search(
        r"if \(!gone\) \{\s*markForDelete\(folder\);\s*g_deferred\[", forget
    ):
        return "forget() marks every folder it queues"
    for name in ("markForDelete", "hasDeleteMark"):
        body = body_of(dll, name)
        if body is None or len(re.findall(r'L"\\\\" WHTT_DELETE_MARK\)', body)) != 1:
            return "%s() names the file WHTT_DELETE_MARK names" % name
    if len(re.findall(r"httrack-delete-me", dll)) != 0:
        return "the DLL spells the mark only through WHTT_DELETE_MARK"
    still = body_of(dll, "stillDeferred")
    if still is None or not re.search(
        r"if \(!removeTree\(it->second\)\) \{\s*markForDelete\(it->second\);", still
    ):
        return "a failed retry marks its folder again"
    return None


def main():
    with open(
        os.path.join(ROOT, "BrowserLogin", "WhttBrowserLogin.cpp"), encoding="utf-8"
    ) as f:
        dll = strip_comments(f.read())
    err = wiring_error(dll)
    if err:
        sys.exit("wiring check failed: " + err)
    # Each broken wiring must fail its check: (what breaks, regex, replacement).
    wiring_mutants = (
        (
            "a queued line deleted with no check",
            r"if \(!pendingMayDelete\([^\n]*\) \{",
            "if (false) {",
        ),
        (
            "every line taken as marked",
            r"hasDeleteMark\(dir\), isReparse",
            "true, isReparse",
        ),
        (
            "a junction followed",
            r"isReparse\(dir\)\)\)",
            "false))",
        ),
        (
            "a second delete of the queued line",
            r"(\n\s*markForDelete\(dir\);)",
            r"\n        removeTree(dir);\1",
        ),
        (
            "the mark written under another name",
            r"(markForDelete\(const std::wstring &folder\) \{[^}]*?)WHTT_DELETE_MARK",
            r'\1L"delete-me.txt"',
        ),
        (
            "the mark read under another name",
            r"(hasDeleteMark\(const std::wstring &dir\) \{[^}]*?)WHTT_DELETE_MARK",
            r'\1L"delete-me.txt"',
        ),
        (
            "forget() queuing an unmarked folder",
            r"if \(!gone\) \{\s*markForDelete\(folder\);",
            "if (!gone) {",
        ),
        (
            "a failed retry left unmarked",
            r"\{\s*markForDelete\(it->second\);",
            "{",
        ),
        (
            "another path into the queue",
            r"(static void savePending\(void\) \{)",
            r'\1\n  g_deferred[L"x"] = L"C:\\\\";',
        ),
    )
    for name, pattern, repl in wiring_mutants:
        mutant, count = re.subn(pattern, repl, dll)
        if count != 1:
            sys.exit("cannot build the wiring negative control: %s" % name)
        if wiring_error(mutant) is None:
            sys.exit("the wiring check passes with %s" % name)
        print("negative control: %s fails the wiring check" % name)

    with open(HEADER, encoding="utf-8") as f:
        header = f.read()
    with tempfile.TemporaryDirectory() as tmp:
        out = build_and_run(tmp, header)
    sys.stdout.write(out.stdout)
    if out.returncode != 0 or out.stdout.strip() != EXPECTED_LINE:
        sys.exit("expected %r" % EXPECTED_LINE)
    # Each broken rule must fail the cases: (what it allows, regex, replacement,
    # FAIL lines expected).
    mutants = (
        (
            "a junction",
            r"if \(link \|\| ",
            "if ((void) link, ",
            ("FAIL: case 41 ", "FAIL: case 42 "),
        ),
        (
            "our root and the folders above it",
            r"if \(d == r \|\| [^\n]*\n\s*return false;",
            "",
            ("FAIL: case 14 ", "FAIL: case 17 "),
        ),
        (
            "any folder under our root",
            r"\n\s*&& pendingOwnName\(d\.substr\(r\.size\(\) \+ 1\)\)",
            "",
            ("FAIL: case 38 ", "FAIL: case 39 "),
        ),
        (
            "an unmarked folder anywhere",
            r'return d\.compare\(0, r\.size\(\) \+ 1, r \+ L"[^"]*"\) == 0'
            r"\s*&& pendingOwnName\([^;]*;",
            "return true;",
            ("FAIL: case 8 ", "FAIL: case 9 ", "FAIL: case 10 "),
        ),
        (
            "a path with no drive",
            r"\|\| dir\[1\] != L':' \|\| dir\[2\] != L'\\\\'\)",
            ")",
            ("FAIL: case 18 ", "FAIL: case 21 "),
        ),
        (
            "a trailing dot, or a dot component",
            r" \|\| part\.back\(\) == L'\.'",
            "",
            ("FAIL: case 27 ", "FAIL: case 28 ", "FAIL: case 29 "),
        ),
    )
    for name, pattern, repl, wants in mutants:
        mutant, count = re.subn(pattern, repl, header)
        if count != 1:
            sys.exit("cannot build the %s negative control" % name)
        with tempfile.TemporaryDirectory() as tmp:
            bad = build_and_run(tmp, mutant)
        if bad.returncode == 0 or not all(w in bad.stdout for w in wants):
            sys.exit("the cases pass with %s allowed:\n%s" % (name, bad.stdout))
        print("negative control: allowing %s fails the cases" % name)


if __name__ == "__main__":
    main()
