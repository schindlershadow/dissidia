#!/usr/bin/env python3
"""Release notes shown before an update (the part of a GitHub release body above the auto-made download table).

  release_notes.py --file releases.json --current 0.1.26 --version 0.1.27     (releases.json = GET /repos/OWNER/REPO/releases, saved by the caller)
  release_notes.py --current 0.1.26 --version 0.1.27 [--api URL]              (fetches it itself; desktop only, the Android app's Python has no DNS)

Prints plain text: "# vX.Y.Z" before each version (newest first, only versions newer than --current and up to --version), "• " for list
items, headings and **bold** reduced to plain lines. Prints nothing and exits 0 when there is nothing to show (offline, no notes).
Python 3 standard library only.
"""
import argparse
import json
import os
import re
import sys
import urllib.request

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from update import version_key  # noqa: E402

API = "https://api.github.com/repos/schindlershadow/dissidia/releases?per_page=15"
TABLE = re.compile(r"^#+\s*Download ONE file\b", re.I | re.M)   # release/make_notes.py INSTALL: everything from here is the auto download table
MAX_VERSIONS = 5
MAX_LINES = 80


def cut_notes(body):
    """the hand-written part of a release body"""
    m = TABLE.search(body or "")
    return (body[:m.start()] if m else (body or "")).strip()


def to_text(md):
    """simple markdown -> plain lines: headings become their text, '- x' / '* x' become '• x', **bold**, `code`, [t](url) become plain"""
    out = []
    for line in md.replace("\r", "").splitlines():
        s = line.rstrip()
        s = re.sub(r"<!--.*?-->", "", s)
        s = re.sub(r"\[([^\]]+)\]\([^)]*\)", r"\1", s)
        s = re.sub(r"(\*\*|__)(.+?)\1", r"\2", s)
        s = re.sub(r"`([^`]*)`", r"\1", s)
        m = re.match(r"^\s*(#+)\s*(.*)$", s)
        if m:
            s = m.group(2).strip()
            out.append("")
            if s:
                out.append(s)
            continue
        m = re.match(r"^(\s*)[-*+]\s+(.*)$", s)
        if m:
            s = ("  " if len(m.group(1)) >= 2 else "") + "• " + m.group(2)
        out.append(s)
    text = re.sub(r"\n{3,}", "\n\n", "\n".join(out)).strip()
    return text.splitlines()


def build(releases, current, version, max_versions=MAX_VERSIONS, max_lines=MAX_LINES):
    """the notes of every release newer than `current` and not newer than `version`, newest first ("" = none)"""
    sel = []
    for r in releases if isinstance(releases, list) else []:
        tag = str(r.get("tag_name", ""))
        if not re.fullmatch(r"v?\d+(\.\d+)*", tag) or r.get("draft") or r.get("prerelease"):
            continue
        if version_key(current) < version_key(tag) <= version_key(version):
            sel.append((version_key(tag), tag, r.get("body") or ""))
    sel.sort(reverse=True)
    lines = []
    for _, tag, body in sel[:max_versions]:
        text = to_text(cut_notes(body))
        if not text:
            continue
        lines += ["# " + ("v" + tag.lstrip("v"))] + text + [""]
    if len(sel) > max_versions:
        lines.append("(older versions: see the releases page)")
    if len(lines) > max_lines:
        lines = lines[:max_lines] + ["..."]
    return "\n".join(lines).strip()


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--file")
    ap.add_argument("--api", default=API)
    ap.add_argument("--current", required=True)
    ap.add_argument("--version", required=True)
    a = ap.parse_args(argv)
    try:
        if a.file:
            data = json.load(open(a.file, encoding="utf-8"))
        else:
            req = urllib.request.Request(a.api, headers={"User-Agent": "psprecomp-updater/1", "Accept": "application/vnd.github+json"})
            with urllib.request.urlopen(req, timeout=8) as r:
                data = json.loads(r.read().decode("utf-8"))
        text = build(data, a.current, a.version)
    except Exception:  # noqa: BLE001  (notes are a courtesy: never an error)
        text = ""
    if text:
        print(text)
    return 0


if __name__ == "__main__":
    sys.exit(main())
