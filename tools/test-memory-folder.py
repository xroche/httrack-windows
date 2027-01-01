#!/usr/bin/env python3
"""Build and run tools/memory-folder-test.cpp, check that the DLL deletes its MEMORY
browser folders when their browser exits, and prove both checks fail when the code is
broken."""
import os
import re
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
HEADER = os.path.join(ROOT, "BrowserLogin", "memory-folder.h")
EXPECTED_LINE = "memory folder ok on 25 checks"


def build_and_run(tmp, header_text):
    os.makedirs(os.path.join(tmp, "BrowserLogin"), exist_ok=True)
    os.makedirs(os.path.join(tmp, "tools"), exist_ok=True)
    with open(
        os.path.join(tmp, "BrowserLogin", "memory-folder.h"), "w", encoding="utf-8"
    ) as f:
        f.write(header_text)
    shutil.copy(
        os.path.join(ROOT, "tools", "memory-folder-test.cpp"),
        os.path.join(tmp, "tools"),
    )
    cxx = os.environ.get("CXX") or ("clang++" if shutil.which("clang++") else "g++")
    exe = os.path.join(tmp, "memory-folder-test")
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
            os.path.join(tmp, "tools", "memory-folder-test.cpp"),
        ],
        check=True,
    )
    return subprocess.run([exe], stdout=subprocess.PIPE, text=True)


# Each check the delete wiring must pass: (what it guards, regex on the DLL
# with its comments stripped).
WIRING = (
    (
        "a dropped MEMORY environment is kept until its browser exits",
        r"if \(it->second->memory && it->second->env\)\s*"
        r"g_retired\.push_back\(it->second\);\s*return g_envs\.erase\(it\);",
    ),
    (
        "an unused environment goes through dropEnv()",
        r"if \(used\)\s*\+\+it;\s*else\s*it = dropEnv\(it\);",
    ),
    (
        "a keeper whose browser died drops its environment through dropEnv()",
        r"if \(env != g_envs\.end\(\) && !env->second->creating\)\s*dropEnv\(env\);"
        r"\s*else if \(env == g_envs\.end\(\)\)"
        r"\s*removeIdleMemoryFolder\(k->folder\);",
    ),
    (
        "forget(MEMORY) drops its environment through dropEnv()",
        r"wipesDied\(key, false\);\s*dropEnv\(lowerKey\(folder\)\);"
        r"\s*gone = deleteWithin\(folder, wait_ms\);",
    ),
    (
        "the browser exit of a dropped environment deletes its folder",
        r"if \(retired != g_retired\.end\(\)\) \{\s*g_retired\.erase\(retired\);"
        r"\s*removeIdleMemoryFolder\(dead->folder\);\s*return S_OK;\s*\}",
    ),
    (
        "the folder is kept while an environment, keeper, session or browser uses it",
        r"if \(g_envs\.count\(lower\) != 0\)\s*return;"
        r"\s*for \(const auto &k : g_keepers\) \{\s*"
        r"if \(lowerKey\(k\.second->folder\) == lower\)\s*return;\s*\}"
        r"\s*for \(const auto &s : g_sessions\) \{\s*"
        r"if \(lowerKey\(s\.second->folder\) == lower\)\s*return;\s*\}"
        r"\s*for \(const auto &r : g_retired\) \{\s*"
        r"if \(lowerKey\(r->folder\) == lower\)\s*return;\s*\}"
        r"\s*const DWORD attr = GetFileAttributesW\(folder\.c_str\(\)\);",
    ),
    (
        "the next load never follows a junction named memory-N",
        r"\|\| \(found\.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT\)"
        r" \|\| pid == 0",
    ),
    (
        "the idle delete never follows a junction",
        r"if \(attr != INVALID_FILE_ATTRIBUTES && "
        r"\(attr & FILE_ATTRIBUTE_REPARSE_POINT\)\)\s*return;\s*"
        r"if \(removeTree\(folder\) && g_deferred\.erase\(lower\) != 0\)"
        r"\s*savePending\(\);",
    ),
    (
        "the next load sweeps by the same parser",
        r"const unsigned long pid = memoryFolderPid\(found\.cFileName\);",
    ),
)


def strip_comments(text):
    return re.sub(r"/\*.*?\*/|//[^\n]*", "", text, flags=re.S)


def wiring_error(dll):
    """Returns the first wiring check DLL fails, or None."""
    for what, pattern in WIRING:
        if not re.search(pattern, dll):
            return what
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
            "no folder delete on browser exit",
            r"g_retired\.erase\(retired\);\s*removeIdleMemoryFolder\(dead->folder\);",
            "g_retired.erase(retired);",
        ),
        (
            "no environment kept for its exit",
            r"g_retired\.push_back\(it->second\);",
            ";",
        ),
        (
            "a plain erase of an unused environment",
            r"it = dropEnv\(it\);",
            "it = g_envs.erase(it);",
        ),
        (
            "a plain erase for a dead keeper",
            r"dropEnv\(env\);",
            "g_envs.erase(env);",
        ),
        (
            "no delete when the browser exit came before the keeper's",
            r"else if \(env == g_envs\.end\(\)\)"
            r"\s*removeIdleMemoryFolder\(k->folder\);",
            "",
        ),
        (
            "a plain erase in forget(MEMORY)",
            r"dropEnv\(lowerKey\(folder\)\);",
            "g_envs.erase(lowerKey(folder));",
        ),
        (
            "a folder deleted under a live session",
            r"if \(lowerKey\(s\.second->folder\) == lower\)\s*return;",
            ";",
        ),
        (
            "a junction followed by the sweep",
            r"\s*\|\| \(found\.dwFileAttributes " r"& FILE_ATTRIBUTE_REPARSE_POINT\)",
            "",
        ),
        (
            "a junction followed by the idle delete",
            r"if \(attr != INVALID_FILE_ATTRIBUTES && "
            r"\(attr & FILE_ATTRIBUTE_REPARSE_POINT\)\)\s*return;",
            "",
        ),
        (
            "a folder deleted under a retired browser",
            r"if \(lowerKey\(r->folder\) == lower\)\s*return;",
            ";",
        ),
        (
            "a folder deleted under a live environment",
            r"if \(g_envs\.count\(lower\) != 0\)\s*return;",
            ";",
        ),
        (
            "a folder deleted under a live keeper",
            r"if \(lowerKey\(k\.second->folder\) == lower\)",
            "if (false)",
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
    # Each broken parser must fail the cases: (what it allows, regex, replacement,
    # FAIL lines expected).
    mutants = (
        (
            "a trailing suffix",
            r"return p != NULL && \*p == L'\\0' \? ",
            "return p != NULL ? ",
            ("FAIL: 'memory-12x'", "FAIL: 'memory-12.old'"),
        ),
        (
            "a leading zero",
            r"if \(\*p == L'0'\)\s*return NULL;",
            "",
            ("FAIL: 'memory-0123'",),
        ),
        (
            "an out-of-range pid",
            r"if \(v > 0xFFFFFFFFu\)\s*return NULL;",
            "",
            ("FAIL: 'memory-4294967296'",),
        ),
        (
            "an empty generation",
            r"if \(p == start\)\s*return NULL;",
            "(void) start;",
            ("FAIL: 'memory-12-'",),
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
