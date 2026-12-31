"""Writing into a mod folder.   python3 blender/tests/test_files.py   (no Blender)"""
import importlib.util, json, os, tempfile, unittest
from pathlib import Path

HERE = os.path.dirname(os.path.abspath(__file__))
_s = importlib.util.spec_from_file_location('files', os.path.join(HERE, '..', 'io_scene_dissidia', 'dfx', 'files.py'))
F = importlib.util.module_from_spec(_s); _s.loader.exec_module(F)


def put(root, files):
    for rel, text in files.items():
        p = os.path.join(root, rel); os.makedirs(os.path.dirname(p), exist_ok=True)
        with open(p, 'w', encoding='utf-8') as f:
            f.write(text if isinstance(text, str) else json.dumps(text))


def names(root):
    return sorted(os.path.relpath(os.path.join(d, f), root) for d, _, fs in os.walk(root) for f in fs)


class Files(unittest.TestCase):
    def setUp(self):
        t = tempfile.TemporaryDirectory(); self.addCleanup(t.cleanup); self.t = t.name

    def test_a_failed_write_leaves_the_old_file(self):
        p = os.path.join(self.t, 'mod.json'); put(self.t, {'mod.json': 'old'})
        with self.assertRaises(TypeError):
            F.write_json(p, {'a': object()})
        with self.assertRaises(TypeError):
            F.write_file(p, 'text, not bytes')
        self.assertEqual(Path(p).read_text(), 'old'); self.assertEqual(names(self.t), ['mod.json'])
        F.write_json(p, {'é': 1}); self.assertEqual(Path(p).read_text(encoding='utf-8'), '{\n "é": 1\n}\n')

    def test_inside(self):
        put(self.t, {'mod/models/a.gmo': 'x', 'other/b.gmo': 'x'}); root = os.path.join(self.t, 'mod')
        self.assertEqual(F.inside(root, 'models/a.gmo'), os.path.join(root, 'models/a.gmo'))
        for bad in ('models/../../other/b.gmo', '../other/b.gmo', os.path.join(self.t, 'other/b.gmo'), '', '.', None, 5, 'models\\..\\..\\other\\b.gmo', 'C:/x'):
            self.assertIsNone(F.inside(root, bad), bad)
        os.symlink(os.path.join(self.t, 'other'), os.path.join(root, 'link'))
        self.assertIsNone(F.inside(root, 'link/b.gmo'))

    def test_sync_keeps_what_it_did_not_make(self):
        new, was, dst = (os.path.join(self.t, x) for x in ('new', 'was', 'dst'))
        put(new, {'moves.json': '2', 'timelines/1.json': 'a'})
        put(was, {'moves.json': '1', 'timelines/1.json': 'a', 'timelines/2.json': 'b'})
        put(dst, {'moves.json': '1', 'timelines/1.json': 'a', 'timelines/2.json': 'b', 'notes.txt': 'mine', 'timelines/1.json.bak': 'mine'})
        self.assertEqual(sorted(F.sync_dir(new, dst, was)), ['moves.json', os.path.join('timelines', '2.json') + ' (removed)'])
        self.assertEqual(names(dst), sorted(['moves.json', 'notes.txt', os.path.join('timelines', '1.json'), os.path.join('timelines', '1.json.bak')]))

    def test_notes_survive(self):
        old = {'motion': 1, '_note': 'file', 'ranged': [{'op': 'hit', 'at': 1, '_note': 'first'}, {'op': 'fx', 'at': 2, '_comp': 'c'}, {'op': 'hit', 'at': 9, '_note': 'moved'}]}
        new = {'motion': 1, 'ranged': [{'op': 'new', 'at': 0}, {'op': 'hit', 'at': 1}, {'op': 'fx', 'at': 2}, {'op': 'fx', 'at': 2}, {'op': 'hit', 'at': 7}]}
        self.assertTrue(F.keep_notes(old, new))
        self.assertEqual(new['_note'], 'file')
        self.assertEqual([{k: v for k, v in e.items() if k[0] == '_'} for e in new['ranged']], [{}, {'_note': 'first'}, {'_comp': 'c'}, {}, {}])
        a = {'e': [{'op': 'x', '_note': 'old'}]}; b = {'e': [{'op': 'x', '_note': 'made'}]}
        self.assertFalse(F.keep_notes(a, b)); self.assertEqual(b['e'][0]['_note'], 'made')


if __name__ == '__main__':
    unittest.main()
