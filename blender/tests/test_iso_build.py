"""Building a patched ISO never harms the source ISO.   python3 blender/tests/test_iso_build.py   (no Blender, no game files)"""
import importlib.util, os, struct, sys, tempfile, threading, unittest

HERE = os.path.dirname(os.path.abspath(__file__))
_s = importlib.util.spec_from_file_location('dfx_iso', os.path.join(HERE, '..', 'io_scene_dissidia', 'dfx', 'iso.py'))
I = importlib.util.module_from_spec(_s); _s.loader.exec_module(I)
S = I.SECTOR


def tiny_iso(path):
    def rec(name, lba, size, d=0):
        l = 33 + len(name) + (1 - len(name) % 2)
        r = bytearray(l); r[0] = l; r[25] = 2 if d else 0; r[32] = len(name); r[33:33 + len(name)] = name
        struct.pack_into('<I', r, 2, lba); struct.pack_into('<I', r, 10, size)
        return bytes(r)
    img = bytearray(S * 40)

    def put(l, b):
        img[l * S:l * S + len(b)] = b
    pv = bytearray(S); struct.pack_into('<I', pv, 80, 40); root = rec(b'\0', 18, S, 1); pv[156:156 + len(root)] = root; put(16, pv)
    put(18, rec(b'PSP_GAME', 19, S, 1)); put(19, rec(b'USRDIR', 20, S, 1)); put(20, rec(b'DATA', 21, S, 1))
    put(21, rec(b'PACKAGE_INFO.BIN;1', 22, 28) + rec(b'PACKAGE.BIN;1', 24, S) + rec(b'Z.BIN;1', 26, S))
    put(22, b'\0\0\0\0pack' + struct.pack('<II', 1, 0) + struct.pack('<III', I.dhash('obj/a.gmo'), 0, S | 1 << 28))
    put(24, b'A' * S); put(26, b'Z' * S)
    with open(path, 'wb') as f:
        f.write(img)


class Build(unittest.TestCase):
    def setUp(self):
        t = tempfile.TemporaryDirectory(); self.addCleanup(t.cleanup)
        self.d = t.name; self.src = os.path.join(t.name, 'src.iso'); tiny_iso(self.src)
        self.orig = open(self.src, 'rb').read()

    def build(self, out, **kw):
        return I.build_patched_iso(self.src, out, replace={'obj/a.gmo': b'B' * 100}, **kw)

    def refused(self, out):
        try:                                          # (a copy of the source onto itself never ends: stop it at the first progress step)
            with self.assertRaises(ValueError):
                self.build(out, progress=lambda x: (_ for _ in ()).throw(RuntimeError('started writing')))
        finally:
            self.assertEqual(open(self.src, 'rb').read(), self.orig, 'the source ISO changed')

    def test_symlink_to_the_source(self):
        out = os.path.join(self.d, 'link.iso'); os.symlink(self.src, out); self.refused(out)

    def test_hard_link_to_the_source(self):
        out = os.path.join(self.d, 'hard.iso'); os.link(self.src, out); self.refused(out)

    def test_same_path(self):
        self.refused(self.src)

    def test_builds(self):
        out = os.path.join(self.d, 'out.iso'); self.build(out)
        self.assertEqual(I.IsoPackage(out).read('obj/a.gmo'), b'B' * 100)
        self.assertEqual(sorted(os.listdir(self.d)), ['out.iso', 'src.iso'])

    def test_a_failed_build_leaves_the_last_one(self):
        out = os.path.join(self.d, 'out.iso')
        with open(out, 'wb') as f:
            f.write(b'last build')
        with self.assertRaises(RuntimeError):
            self.build(out, progress=lambda x: (_ for _ in ()).throw(RuntimeError('disk full')))
        self.assertEqual(open(out, 'rb').read(), b'last build')
        self.assertEqual(sorted(os.listdir(self.d)), ['out.iso', 'src.iso'])


if __name__ == '__main__':
    unittest.main()
