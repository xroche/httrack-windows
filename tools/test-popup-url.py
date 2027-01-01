#!/usr/bin/env python3
"""Build and run tools/popup-url-test.cpp, check that the WebView2 popup code
calls the predicate it tests and that every login browser refuses downloads,
permissions and certificate errors, and prove the checks fail when the code is broken.
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
HEADER = os.path.join(ROOT, "BrowserLogin", "site-of.h")
EXPECTED_LINE = "popup url ok on 33 checks"


def build_and_run(tmp, header_text):
    os.makedirs(os.path.join(tmp, "BrowserLogin"), exist_ok=True)
    os.makedirs(os.path.join(tmp, "tools"), exist_ok=True)
    with open(
        os.path.join(tmp, "BrowserLogin", "site-of.h"), "w", encoding="utf-8"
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


# Each check the popup wiring must pass: (what it guards, regex on the comment-free DLL).
WIRING = (
    (
        "the NewWindowRequested handler opens only a web address or a blank page",
        r"if \(!s \|\| s->state != Session::Open\s*"
        r"\|\| !\(popupUrlAllowed\(target\) \|\| popupBlank\(target\)\)\)"
        r"\s*args->put_Handled\(TRUE\);\s*else\s*openPopup\(",
    ),
    (
        "a popup goes only to a web address, or to a blank page before one",
        r"if \(!popupUrlAllowed\(target\)\) \{\s*if \(p->webStarted \|\| "
        r"!popupBlank\(target\)\)\s*args->put_Cancel\(TRUE\);\s*return S_OK;\s*\}"
        r"\s*p->webStarted = true;",
    ),
    (
        "a popup shows only once a web page loaded in it",
        r"if \(!\(success \|\| status > 0\) \|\| p->committed != nav"
        r" \|\| !popupUrlAllowed\(here\)\)\s*return S_OK;\s*p->shown = true;"
        r"\s*ShowWindow\(p->frame, SW_SHOW\);",
    ),
    (
        "a commit counts only for a navigation the popup allowed",
        r"if \(p && SUCCEEDED\(args->get_NavigationId\(&nav\)\)"
        r" && p->opening\.count\(nav\) != 0\)\s*p->committed = nav;",
    ),
    (
        "a popup's own window.open() goes through the same check",
        r"watchNewWindow\(id, p->webview\.Get\(\), p->frame\);\s*\}",
    ),
    (
        "a popup is watched before it loads its first address",
        r"watchPopup\(id, p\);\s*if \(FAILED\(args->put_NewWindow\(",
    ),
    (
        "a download is cancelled",
        r"if \(SUCCEEDED\(webview->QueryInterface\(IID_PPV_ARGS\(&webview4\)\)\)\)\s*"
        r"webview4->add_DownloadStarting\(\s*Callback<[^>]*>\(\s*"
        r"\[\]\([^)]*\) -> HRESULT \{\s*args->put_Cancel\(TRUE\);\s*return S_OK;",
    ),
    (
        "a permission request is denied",
        r"webview->add_PermissionRequested\(\s*Callback<[^>]*>\(\s*"
        r"\[\]\([^)]*\) -> HRESULT \{\s*args->put_State\("
        r"COREWEBVIEW2_PERMISSION_STATE_DENY\);\s*return S_OK;",
    ),
    (
        "a certificate error cancels the load",
        r"if \(SUCCEEDED\(webview->QueryInterface\(IID_PPV_ARGS\(&webview14\)\)\)\)\s*"
        r"webview14->add_ServerCertificateErrorDetected\(\s*Callback<[^>]*>\(\s*"
        r"\[id\]\([^)]*\)\s*-> HRESULT \{[^}]*?args->put_Action\("
        r"COREWEBVIEW2_SERVER_CERTIFICATE_ERROR_ACTION_CANCEL\);",
    ),
    (
        "a cancelled certificate error is reported to the session",
        r"ERROR_ACTION_CANCEL\);\s*if \(s && s->state == Session::Open[^{]*"
        r"isCertError\(error, &reason\)[^{]*\{[^}]*"
        r'pushInfo\(s, "tls-error", host \+ " " \+ reason\);\s*\}\s*return S_OK;',
    ),
    (
        "the login browser refuses downloads, permissions and certificate errors",
        r"static void watchBrowser\(const std::shared_ptr<Session> &s\) \{\s*"
        r"const hts_browser_login_id id = s->id;\s*EventRegistrationToken token;\s*"
        r"refuseExtras\(s->webview\.Get\(\), id\);",
    ),
    (
        "a popup refuses downloads, permissions and certificate errors",
        r"static void watchPopup\([^)]*\) \{\s*const std::weak_ptr<Popup> weak = p;\s*"
        r"EventRegistrationToken token;\s*refuseExtras\(p->webview\.Get\(\), p->session\);",
    ),
)


def strip_comments(text):
    return re.sub(r"/\*.*?\*/|//[^\n]*", "", text, flags=re.S)


def wiring_error(dll):
    """Returns the first wiring check DLL fails, or None."""
    for what, pattern in WIRING:
        if not re.search(pattern, dll):
            return what
    if len(re.findall(r"ShowWindow\(p->frame, SW_SHOW", dll)) != 1 or re.search(
        r"SWP_SHOWWINDOW|BL_POPUP_CLASS[^;]*WS_VISIBLE", dll
    ):
        return "nothing else shows a popup"
    for event in (
        "DownloadStarting",
        "PermissionRequested",
        "ServerCertificateErrorDetected",
    ):
        if len(re.findall(r"add_%s\(" % event, dll)) != 1:
            return "only refuseExtras() handles %s" % event
    if re.search(r"ACTION_ALWAYS_ALLOW|PERMISSION_STATE_ALLOW", dll):
        return "nothing allows a certificate error or a permission"
    if len(re.findall(r"add_NewWindowRequested\(", dll)) != 1:
        return "every window.open() goes through watchNewWindow()"
    handler = re.search(r"add_NewWindowRequested\((.*?)&token\);", dll, re.S)
    if handler is None or "->Navigate(" in handler.group(1):
        return "the NewWindowRequested handler loads no address itself"
    return None


def main():
    dll = strip_comments(
        open(
            os.path.join(ROOT, "BrowserLogin", "WhttBrowserLogin.cpp"), encoding="utf-8"
        ).read()
    )
    err = wiring_error(dll)
    if err:
        sys.exit("wiring check failed: " + err)
    # Each broken wiring must fail its check: (what breaks, regex, replacement).
    wiring_mutants = (
        (
            "no check on the popup's own navigations",
            r"if \(!popupUrlAllowed\(target\)\) \{",
            "if (false) {",
        ),
        (
            "the popup watched after its first load",
            r"watchPopup\(id, p\);\s*(if \(FAILED\(args->put_NewWindow\([^\n]*\n"
            r"[^\n]*\n[^\n]*\n\s*\})",
            r"\1\n  watchPopup(id, p);",
        ),
        (
            "every popup address opened",
            r"\s*\|\| !\(popupUrlAllowed\(target\) \|\| popupBlank\(target\)\)\)",
            ")",
        ),
        (
            "a blank page allowed after the first web load",
            r"p->webStarted \|\| ",
            "",
        ),
        (
            "any page allowed before the first web load",
            r" \|\| !popupBlank\(target\)\)\s*args->put_Cancel",
            ") args->put_Cancel",
        ),
        (
            "the opener navigating to the popup's address",
            r"openPopup\(s, sender, args, owner\);",
            'openPopup(s, sender, args, owner), sender->Navigate(L"x");',
        ),
        (
            "a popup shown before its first page loads",
            r" \|\| !popupUrlAllowed\(here\)",
            "",
        ),
        (
            "a popup shown when its first load put no page in it",
            r" \|\| p->committed != nav",
            "",
        ),
        (
            "a commit recorded for a refused navigation",
            r" && p->opening\.count\(nav\) != 0\)",
            ")",
        ),
        (
            "a popup shown as soon as it is watched",
            r"watchPopup\(id, p\);",
            "watchPopup(id, p), ShowWindow(p->frame, SW_SHOW);",
        ),
        (
            "a popup's own window.open() left to WebView2",
            r"\n\s*watchNewWindow\(id, p->webview\.Get\(\), p->frame\);",
            "",
        ),
        (
            "a download left to WebView2",
            r"args->put_Cancel\(TRUE\);\s*return S_OK;\s*\}\)\s*\.Get\(\),\s*&token\);"
            r"\s*webview->add_PermissionRequested",
            "return S_OK; }).Get(), &token);\n  webview->add_PermissionRequested",
        ),
        (
            "no DownloadStarting handler",
            r"if \(SUCCEEDED\(webview->QueryInterface\(IID_PPV_ARGS\(&webview4\)\)\)\)",
            "if (false)",
        ),
        (
            "a permission left to the user",
            r"args->put_State\(COREWEBVIEW2_PERMISSION_STATE_DENY\);",
            "",
        ),
        (
            "no PermissionRequested handler",
            r"webview->add_PermissionRequested\(",
            "webview->add_Dummy(",
        ),
        (
            "a certificate error left to the interstitial",
            r"ERROR_ACTION_CANCEL",
            "ERROR_ACTION_DEFAULT",
        ),
        (
            "a certificate error always allowed",
            r"ERROR_ACTION_CANCEL",
            "ERROR_ACTION_ALWAYS_ALLOW",
        ),
        (
            "no ServerCertificateErrorDetected handler",
            r"if \(SUCCEEDED\(webview->QueryInterface\("
            r"IID_PPV_ARGS\(&webview14\)\)\)\)",
            "if (false)",
        ),
        (
            "the login browser without refuseExtras()",
            r"\n\s*refuseExtras\(s->webview\.Get\(\), id\);",
            "",
        ),
        (
            "a popup without refuseExtras()",
            r"\n\s*refuseExtras\(p->webview\.Get\(\), p->session\);",
            "",
        ),
        (
            "a cancelled certificate error left unreported",
            r'(ERROR_ACTION_CANCEL\);[^}]*?)pushInfo\(s, "tls-error", host \+ " " \+ reason\);',
            r"\1",
        ),
        (
            "a second permission handler that allows",
            r"(\n\s*watchNewWindow\(id, p->webview\.Get\(\), p->frame\);)",
            r"\n  p->webview->add_PermissionRequested(NULL, &token);\1",
        ),
        (
            "a second window.open() handler",
            r"(\n\s*watchNewWindow\(id, p->webview\.Get\(\), p->frame\);)",
            r"\n  p->webview->add_NewWindowRequested(NULL, &token);\1",
        ),
    )
    for name, pattern, repl in wiring_mutants:
        mutant, count = re.subn(pattern, repl, dll)
        if count != 1:
            sys.exit("cannot build the wiring negative control: %s" % name)
        if wiring_error(mutant) is None:
            sys.exit("the wiring check passes with %s" % name)
        print("negative control: %s fails the wiring check" % name)

    header = open(HEADER, encoding="utf-8").read()
    with tempfile.TemporaryDirectory() as tmp:
        out = build_and_run(tmp, header)
    sys.stdout.write(out.stdout)
    if out.returncode != 0 or out.stdout.strip() != EXPECTED_LINE:
        sys.exit("expected %r" % EXPECTED_LINE)
    # Each broken check must fail the cases: (what it allows, regex, replacement,
    # FAIL lines expected).
    mutants = (
        (
            "every scheme",
            r"if \(colon == std::string::npos\s*\|\|[^;]*\)\)"
            r"\s*return std::string\(\);",
            "if (colon == std::string::npos)\n    return std::string();",
            ("FAIL: ftp:", "FAIL: blob:"),
        ),
        (
            "an empty host",
            r"return !hostOf\(siteOf\(uri\)\)\.empty\(\);",
            "return !siteOf(uri).empty();",
            ("FAIL: https:///path", "FAIL: https://:443/"),
        ),
        (
            "every about: page as blank",
            r'uri == "about:blank"',
            'uri.compare(0, 6, "about:") == 0',
            ("FAIL: blank 'about:srcdoc'", "FAIL: blank 'about:blank#x'"),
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
