#!/usr/bin/env python3
"""Tests of release_notes.py (run: python3 test_release_notes.py)."""
import os
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import release_notes as rn  # noqa: E402

TABLE = "## Download ONE file\n| Your device | Download this |\n|---|---|\n| Windows PC | `x.exe` |\n"


def rel(tag, notes, **kw):
    d = {"tag_name": tag, "body": notes + "\n\n" + TABLE}
    d.update(kw)
    return d


class T(unittest.TestCase):
    def test_cut(self):
        self.assertEqual(rn.cut_notes("Hello\n\n" + TABLE), "Hello")
        self.assertEqual(rn.cut_notes("only notes"), "only notes")
        self.assertEqual(rn.cut_notes(TABLE), "")
        self.assertEqual(rn.cut_notes(None), "")

    def test_text(self):
        t = rn.to_text("## What's new\n- **Bold** item with `code` and [link](http://x)\n  - sub\n* star\n\n\n\nplain <!-- c -->")
        self.assertEqual(t, ["What's new", "• Bold item with code and link", "  • sub", "• star", "", "plain"])

    def test_build_selection(self):
        rels = [rel("v0.1.25", "- old"), rel("v0.1.26", "- cur"), rel("v0.1.27", "- a"), rel("v0.1.28", "- b"),
                rel("v0.1.29", "- future"), rel("v0.1.30", "- draft", draft=True), rel("junk", "- x")]
        out = rn.build(rels, "0.1.26", "0.1.28")
        self.assertEqual(out, "# v0.1.28\n• b\n\n# v0.1.27\n• a")
        self.assertEqual(rn.build(rels, "0.1.28", "0.1.28"), "")
        self.assertEqual(rn.build(rels, "0.1.9", "0.1.10"), "")   # numeric, not string, comparison
        self.assertEqual(rn.build({"message": "rate limited"}, "0.1.1", "0.1.2"), "")

    def test_caps(self):
        rels = [rel("v0.2.%d" % i, "- n%d" % i) for i in range(1, 9)]
        out = rn.build(rels, "0.2.0", "0.2.8")
        self.assertEqual(out.count("# v"), rn.MAX_VERSIONS)
        self.assertIn("older versions", out)
        self.assertLessEqual(len(rn.build([rel("v1.0.1", "\n".join("- l%d" % i for i in range(200)))], "1.0.0", "1.0.1").splitlines()), rn.MAX_LINES + 1)


if __name__ == "__main__":
    unittest.main()
