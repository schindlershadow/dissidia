#!/usr/bin/env python3
"""The Emendatus checks of tagteam_test.py without a game or a patch: which patch they take, and that a machine without one (or without a save)
says SKIPPED instead of passing or crashing. Run: python3 test_emendatus_check.py"""
import argparse
import os
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import tagteam_test as t


class EmendatusCheck(unittest.TestCase):
    def setUp(self):
        d = tempfile.TemporaryDirectory()
        self.addCleanup(d.cleanup)
        self.dir = d.name
        old = os.environ.get('PSPRECOMP_TEST_XDELTA_DIR')
        os.environ['PSPRECOMP_TEST_XDELTA_DIR'] = self.dir
        self.addCleanup(lambda: os.environ.pop('PSPRECOMP_TEST_XDELTA_DIR') if old is None else os.environ.update(PSPRECOMP_TEST_XDELTA_DIR=old))
        self.args = argparse.Namespace(work=self.dir, env_extra=[], walk='fast')

    def patch(self, *names):
        for n in names:
            open(os.path.join(self.dir, n + '.xdelta'), 'w').close()

    def test_newest_by_date(self):
        self.patch('Emendatus9.1.26', 'Emendatus11.18.26', 'Emendatus12.5.26', 'Emendatus1.2.27')
        self.assertEqual(os.path.basename(t.emendatus_patch(self.dir)), 'Emendatus1.2.27.xdelta')

    def test_undated_name_never_wins(self):
        self.patch('Emendatus', 'Emendatus12.5.26')
        self.assertEqual(os.path.basename(t.emendatus_patch(self.dir)), 'Emendatus12.5.26.xdelta')

    def skipped(self):
        for check in (t.check_sp_emendatus, t.check_mp_emendatus_1v1, t.check_mp_emendatus_2v2, t.check_mp_emendatus_ffa_rb):
            ok, lines = check(self.args, os.path.join(self.dir, 'out'))
            self.assertTrue(ok and lines[0].startswith('SKIPPED'), (check.__name__, lines))

    def test_no_patch_is_skipped(self):
        self.skipped()

    def test_no_save_is_skipped(self):
        self.patch('Emendatus12.5.26')
        self.skipped()

    def test_1v1_sync(self):
        good = '[NETLINK] frame 900: 66 checks agreed, floor 900, 519 predicted, 45 rollbacks (wrong guesses: 28 buttons)'
        self.assertTrue(t.rb_1v1_sync([good])[0])
        self.assertFalse(t.rb_1v1_sync([])[0])   # linked, but nothing was ever compared
        self.assertFalse(t.rb_1v1_sync(['[NETLINK] frame 900: 66 checks agreed, 3 frames waited, 0 watching'])[0])   # lock step: rollback off
        self.assertFalse(t.rb_1v1_sync([good, '[ROLLBACK] check at frame 310 differs (00000001 here, 00000002 there): asking for a resync'])[0])   # repaired quietly by a resync

    def test_group_sync(self):
        good = '[ROLLBACK] running: 1800 frames tracked, undo 9 B / 2.0 lines per frame, scan 0.35 ms/frame; 1700 predicted frames, 140 rollbacks, 700 frames re-simulated (max depth 6, 2.0 ms)'
        self.assertTrue(t.rb_group_sync([good])[0])
        self.assertFalse(t.rb_group_sync([])[0])   # lock step: rollback off
        self.assertFalse(t.rb_group_sync([good.replace('140 rollbacks', '0 rollbacks')])[0])   # on, but never used
        self.assertFalse(t.rb_group_sync([good, '[ROLLBACK] check at frame 1192 differs with 02:91:34:e4:07:c0: asking the host for a resync'])[0])   # repaired quietly by a resync
        self.assertFalse(t.rb_group_sync([good, '[TTLOCK] frame 88 delivered in lock step outside a root pass'])[0])

    def test_failed_allocation_fails(self):
        on = '[XMOD] emendatus: on (0 function(s) in 0 module(s))'
        for bad in ('[MODELS] heap 0x09B90000 alloc(1335320) FAILED (heap end 0x0A610000, used 0xA65A70)', '[FXPOOL] effect pool alloc(1007648) FAILED: pool 7720960 B'):
            v = t.Verdict(); t.emendatus_log(v, 'A', [on, bad]); self.assertFalse(v.ok, bad)
        v = t.Verdict(); t.emendatus_log(v, 'A', [on]); self.assertTrue(v.ok)

    def test_summary_says_skipped(self):
        self.assertEqual(t.skip_reason(['SKIPPED: no patch']), 'no patch')
        self.assertIsNone(t.skip_reason(['PASS  installed', 'some note']))


if __name__ == '__main__':
    unittest.main()
