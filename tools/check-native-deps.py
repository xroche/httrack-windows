#!/usr/bin/env python3
"""Fail if a shipped native dependency is affected by a published vendor advisory.

Reads the resolved versions out of vcpkg's SPDX SBOMs, then checks OpenSSL's own
CVE-5.x feed. Exits non-zero on an advisory at or above --min-severity.

zlib, brotli and zstd go through OSV instead, which answers per-version when asked
for their upstream git repo, and for brotli also under PyPI. Every hit there blocks,
because OSV carries CVSS vectors rather than the severity words --min-severity ranks.

webview2 is only reported, because it is a Microsoft binary drop with no upstream
repo OSV can key on.
"""
import argparse
import json
import re
import sys
import urllib.request
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

FEED = "https://openssl-library.org/news/secjson/"
OSV = "https://api.osv.dev/v1/query"
RANK = {"low": 1, "moderate": 2, "high": 3, "critical": 4}
# Upstream repo per source port. OSV's GIT ecosystem does the version matching.
OSV_REPOS = {
    "brotli": "https://github.com/google/brotli",
    "zlib": "https://github.com/madler/zlib",
    "zstd": "https://github.com/facebook/zstd",
}
# Packages a port's advisories are also filed under, with upstream's version numbers.
# CVE-2026-111497 reached OSV for PyPI brotli only, so the GIT answer missed it.
OSV_ALSO = {"brotli": [{"name": "brotli", "ecosystem": "PyPI"}]}
# A version each port is known to be affected at in every package it is asked under,
# so a clean answer can be told apart from OSV no longer recognising the package.
OSV_CANARY = {"brotli": "1.0.7", "zlib": "1.2.3", "zstd": "1.4.9"}
UNGATED = ("webview2",)


def get(url):
    with urllib.request.urlopen(url, timeout=60) as r:
        return r.read()


def vkey(v):
    """OpenSSL version string to a comparable tuple, or None if unparseable."""
    m = re.match(r"^(\d+)\.(\d+)\.(\d+)([a-z]*)$", (v or "").strip())
    if not m:
        return None
    a, b, c, suf = m.groups()
    return (int(a), int(b), int(c), len(suf), tuple(map(ord, suf)))


def branch(v):
    """(major, minor) of a version string, or None. Tolerates unparseable tails
    like '3.6.0-beta1', so a same-branch bound can be recognised even when vkey fails."""
    m = re.match(r"^(\d+)\.(\d+)", (v or "").strip())
    return (int(m.group(1)), int(m.group(2))) if m else None


def resolved_versions(installed_dirs):
    """port -> version, read from vcpkg's per-package SPDX SBOMs.

    Recursive on purpose. MSBuild integration installs into
    vcpkg_installed/<triplet>/<triplet>/share/..., one level deeper than the CLI
    (microsoft/vcpkg#23306), so no fixed glob depth is right for both layouts.
    """
    found = {}
    for root in installed_dirs:
        # Fail closed on a missing or empty tree: a vanished engine layout would
        # otherwise scan only the other tree and pass, checking the wrong binaries.
        if not Path(root).is_dir():
            sys.exit(f"FATAL: --installed path '{root}' is missing -- partial scan is not clean")
        here = {}
        n = 0
        for sbom in Path(root).rglob("vcpkg.spdx.json"):
            # Build intermediates, not the installed tree that ships.
            if {"pkgs", "buildtrees", "packages"} & set(sbom.parts):
                continue
            doc = json.loads(sbom.read_text(encoding="utf-8"))
            port = sbom.parent.name
            for pkg in doc.get("packages", []):
                if pkg.get("SPDXID") == "SPDXRef-port":
                    ver = (pkg.get("versionInfo") or "").split("#")[0].strip()
                    if ver:
                        here.setdefault(port, set()).add(ver)
                        n += 1
        # Across roots the engine wins, which is why found is a setdefault below. Within
        # one root two triplets at different versions have no defensible winner, and
        # picking by directory order would let --expect-openssl agree with the wrong one.
        for port, vers in here.items():
            if len(vers) > 1:
                sys.exit(f"FATAL: '{root}' carries {port} at "
                         f"{', '.join(sorted(vers))} -- which one ships is undefined")
            found.setdefault(port, next(iter(vers)))
        if n == 0:
            sys.exit(f"FATAL: no SBOMs under '{root}' -- extraction is broken, not clean")
    return found


def osv_packages(port):
    """The OSV packages to ask about port: its upstream repo first, then OSV_ALSO."""
    return [{"name": OSV_REPOS[port], "ecosystem": "GIT"}] + OSV_ALSO.get(port, [])


def osv_query(port, version, package):
    """Every OSV record affecting port at version in package, withdrawn ones dropped."""
    body = json.dumps({"version": version, "package": package}).encode()
    req = urllib.request.Request(OSV, data=body,
                                 headers={"Content-Type": "application/json"})
    try:
        with urllib.request.urlopen(req, timeout=60) as r:
            doc = json.load(r)
    # Transport and decode failures only. A wider catch would report a bug in here as
    # an OSV outage.
    except (OSError, ValueError) as e:
        sys.exit(f"FATAL: OSV query for {port} {version} failed: {e}")
    if not isinstance(doc.get("vulns", []), list):
        sys.exit(f"FATAL: OSV answered {port} {version} with no vulns list")
    return [v for v in doc.get("vulns", []) if not v.get("withdrawn")]


def parse_accept(spec):
    """port -> accepted advisory ids. A bare id belongs to openssl."""
    out = {}
    for item in spec.split(","):
        item = item.strip()
        if not item:
            continue
        port, _, ident = item.rpartition("=")
        out.setdefault(port.strip().lower() or "openssl", set()).add(ident.strip().upper())
    return out


def osv_id(vuln):
    """The CVE a record is known by, or OSV's own id when it carries none."""
    ids = [vuln.get("id", "")] + list(vuln.get("aliases") or [])
    cves = sorted(i for i in ids if i.upper().startswith("CVE-"))
    return (cves[0] if cves else vuln.get("id", "")).upper()


def advisories():
    """Every OpenSSL CVE record. The HTML listing is the only discovery path."""
    html = get(FEED).decode("utf-8", "replace")
    names = sorted(set(re.findall(r'href="(cve-\d{4}-\d+\.json)"', html)))
    # A layout change would yield an empty scan and a vacuous pass.
    if len(names) < 200:
        sys.exit(f"FATAL: advisory index yielded {len(names)} records, expected 200+")
    with ThreadPoolExecutor(max_workers=8) as ex:
        return list(ex.map(lambda n: json.loads(get(FEED + n)), names))


def hits(doc, ver, ver_branch):
    """(cve, severity) if ver is in an affected range, else None. severity is None
    when the record carries none in the expected place.

    Fails closed on a same-branch shape it cannot evaluate -- an open-ended affected
    range, or an unparseable bound on ver's own branch -- rather than skipping it, so
    a feed-shape drift surfaces as a finding instead of a silent clean. Cross-branch
    unparseable bounds (ancient 0.9.x/fips entries) still skip: fail-closing there
    would flag every modern version against pre-1.0 CVEs."""
    cna = doc.get("containers", {}).get("cna", {})
    cve = doc.get("cveMetadata", {}).get("cveId")
    sev = None
    for m in cna.get("metrics", []):
        text = m.get("other", {}).get("content", {}).get("text")
        if text:
            sev = text.strip().lower()  # the feed mixes 'Low' and 'LOW'
    for aff in cna.get("affected", []):
        if (aff.get("vendor"), aff.get("product")) != ("OpenSSL", "OpenSSL"):
            continue
        for rng in aff.get("versions", []):
            if rng.get("status") != "affected":
                continue
            lo_raw = rng.get("version")
            lo = vkey(lo_raw)
            if lo is None:
                # Unparseable lower bound: suspicious only if it names ver's branch.
                if branch(lo_raw) == ver_branch:
                    return cve, sev
                continue
            if not lo <= ver:
                continue
            hi_raw, hie_raw = rng.get("lessThan"), rng.get("lessThanOrEqual")
            if hi_raw:
                hi = vkey(hi_raw)
                if hi is None:
                    if branch(hi_raw) == ver_branch:
                        return cve, sev
                    continue
                if ver < hi:
                    return cve, sev
                continue
            if hie_raw:
                # CVE-2022-3996 is the one record bounding inclusively.
                hie = vkey(hie_raw)
                if hie is None:
                    if branch(hie_raw) == ver_branch:
                        return cve, sev
                    continue
                if ver <= hie:
                    return cve, sev
                continue
            # lo <= ver with no upper bound at all: open-ended affected range.
            return cve, sev
    # The feed drops a branch at end of life. One it never names, between two affected
    # branches, is counted as affected.
    ranges = [r for aff in cna.get("affected", [])
              if (aff.get("vendor"), aff.get("product")) == ("OpenSSL", "OpenSSL")
              for r in aff.get("versions", [])]
    named = {branch(r.get(k)) for r in ranges
             for k in ("version", "lessThan", "lessThanOrEqual")}
    affected = {branch(r.get("version")) for r in ranges if r.get("status") == "affected"}
    affected.discard(None)
    if ver_branch not in named and any(b < ver_branch for b in affected) \
            and any(b > ver_branch for b in affected):
        return cve, sev
    return None


def main():
    ap = argparse.ArgumentParser()
    # Build gate reads SBOMs from an installed tree; the weekly scan has no build and
    # passes a bare version resolved from the pinned baseline. Exactly one is required.
    src = ap.add_mutually_exclusive_group(required=True)
    src.add_argument("--installed", nargs="+",
                     help="vcpkg_installed directories to scan")
    src.add_argument("--openssl-version",
                     help="check this OpenSSL version directly, without a build")
    ap.add_argument("--min-severity", default="moderate", choices=RANK,
                    help="OpenSSL floor; the OSV-gated ports block on any hit")
    ap.add_argument("--expect-openssl",
                    help="version the pinned baseline promised; mismatch is fatal")
    ap.add_argument("--accept", default="",
                    help="comma-separated port=ID acceptances; a bare ID means openssl")
    args = ap.parse_args()

    if args.openssl_version:
        ossl = args.openssl_version.strip()
        print(f"  checking openssl {ossl}")
    else:
        versions = resolved_versions(args.installed)
        if not versions:
            sys.exit("FATAL: no vcpkg SBOMs found -- extraction is broken, not clean")
        for port, ver in sorted(versions.items()):
            print(f"  resolved {port} {ver}")
        ossl = versions.get("openssl")
        if not ossl:
            sys.exit("FATAL: openssl not found in the installed tree")

    if args.expect_openssl and args.expect_openssl != ossl:
        sys.exit(f"FATAL: baseline promised openssl {args.expect_openssl}, "
                 f"installed tree has {ossl}")

    accepted = parse_accept(args.accept)
    # A misspelt port would otherwise sit in the list forever, accepting nothing.
    unknown = sorted(set(accepted) - {"openssl"} - set(OSV_REPOS))
    if unknown:
        sys.exit(f"FATAL: --accept names port(s) nothing scans: {', '.join(unknown)}")
    matched = {}
    # port -> the version judged. A port this run cannot judge stays out, or the
    # OpenSSL-only weekly watch would call every zlib entry spent.
    scanned = {"openssl": ossl}
    osv_blocking = []
    if args.installed:
        # Skipping a port scans nothing and prints clean, so an absent one is fatal.
        # If the engine really did drop it, take it out of OSV_REPOS in the same change.
        missing = sorted(set(OSV_REPOS) - set(versions))
        if missing:
            sys.exit(f"FATAL: no SBOM resolved for {', '.join(missing)} -- they would "
                     f"go unscanned; drop them from OSV_REPOS if they no longer ship")
        for port in sorted(OSV_REPOS):
            scanned[port] = versions[port]
            # One CVE filed under two packages counts once.
            by_id = {}
            for pkg in osv_packages(port):
                recs = osv_query(port, versions[port], pkg)
                # Only an empty answer can be vacuous, so this costs a request just there.
                if not recs and not osv_query(port, OSV_CANARY[port], pkg):
                    sys.exit(f"FATAL: OSV reports nothing for {port} {versions[port]} and "
                             f"nothing for {OSV_CANARY[port]} either, so it does not know "
                             f"{pkg['name']} on {pkg['ecosystem']} -- the clean answer "
                             f"proves nothing")
                for vuln in recs:
                    by_id.setdefault(osv_id(vuln), vuln)
            found = list(by_id.values())
            print(f"  osv {port} {versions[port]}: {len(found)} record(s)")
            for vuln in found:
                ident = osv_id(vuln)
                if ident in accepted.get(port, ()):
                    matched.setdefault(port, set()).add(ident)
                    print(f"::warning::{ident} ({port}) accepted by policy")
                else:
                    osv_blocking.append((ident, port, versions[port]))
        for port in UNGATED:
            if port in versions:
                print(f"::notice::{port} {versions[port]} is not CVE-checked "
                      f"(no upstream repo OSV can key on); review manually")

    ver = vkey(ossl)
    if ver is None:
        sys.exit(f"FATAL: cannot parse openssl version {ossl!r}")
    ver_branch = (ver[0], ver[1])

    floor = RANK[args.min_severity]
    blocking, noted = [], []
    for doc in advisories():
        h = hits(doc, ver, ver_branch)
        if not h:
            continue
        cve, sev = h
        if cve.upper() in accepted.get("openssl", ()):
            matched.setdefault("openssl", set()).add(cve.upper())
            print(f"::warning::{cve} ({sev}) accepted by policy")
        # A severity this table cannot rank is not a low one. Missing, misspelt and
        # merely new all block, because scoring an unknown string as 0 puts it below
        # every floor: 83 of the feed's 297 records say "unknown" today.
        elif sev is None or sev not in RANK or RANK[sev] >= floor:
            blocking.append((cve, sev or "unrated"))
        else:
            noted.append((cve, sev))

    for cve, sev in sorted(noted):
        print(f"::warning::openssl {ossl} affected by {cve} ({sev}), below threshold")
    for cve, sev in sorted(blocking):
        print(f"::error::openssl {ossl} affected by {cve} ({sev})")
    for ident, port, pver in sorted(osv_blocking):
        print(f"::error::{port} {pver} affected by {ident}")

    # An ID that stops matching vanishes from the output; nothing marks the acceptance spent.
    stale = sorted((p, i) for p in scanned
                   for i in accepted.get(p, set()) - matched.get(p, set()))
    for port, ident in stale:
        print(f"::error::{ident} is accepted but no longer applies to {port} "
              f"{scanned[port]}; drop it from SECURITY_ACCEPTED_CVES")

    if blocking or osv_blocking or stale:
        why = []
        if blocking:
            why.append(f"{len(blocking)} advisory(ies) at or above {args.min_severity}")
        if osv_blocking:
            why.append(f"{len(osv_blocking)} OSV advisory(ies)")
        if stale:
            why.append(f"{len(stale)} spent acceptance(s)")
        sys.exit(", ".join(why))
    print(f"openssl {ossl}: clean at >= {args.min_severity} "
          f"({len(noted)} below threshold, "
          f"{sum(len(v) for v in matched.values())} accepted)")


if __name__ == "__main__":
    main()
