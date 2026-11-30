import os, sys, tempfile, unittest
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import relocate_bundle as r


class T(unittest.TestCase):
    def test_relocate(self):
        with tempfile.TemporaryDirectory() as t:
            b = os.path.join(t, "new", "bundle-windows-x86_64")
            h = b + ".host"
            os.makedirs(os.path.join(b, "deps", "lib", "pkgconfig"))
            os.makedirs(os.path.join(h, "bin"))
            old = "/home/x/actions-runner-3/_work/d/d/psprecomp/work/bundle-windows-x86_64"
            files = {
                os.path.join(h, "toolchain-cross.cmake"): 'set(CMAKE_AR "%s.host/bin/zig-ar" CACHE FILEPATH "")\nset(J "%s/toolchain.json")\n' % (old, old),
                os.path.join(b, "deps", "lib", "pkgconfig", "sdl2.pc"): "prefix=%s/deps\nlibdir=${prefix}/lib\n" % old,
                os.path.join(b, "deps.cmake"): "x ${CMAKE_CURRENT_LIST_DIR}/deps\n",
            }
            for p, s in files.items():
                open(p, "w").write(s)
            self.assertEqual(len(r.relocate(b)), 2)
            self.assertIn("prefix=%s/deps\n" % b, open(os.path.join(b, "deps", "lib", "pkgconfig", "sdl2.pc")).read())
            cm = open(os.path.join(h, "toolchain-cross.cmake")).read()
            self.assertIn('"%s/bin/zig-ar"' % h, cm)
            self.assertIn('"%s/toolchain.json"' % b, cm)
            self.assertNotIn("actions-runner", cm)
            self.assertEqual(r.relocate(b), [])   # idempotent


if __name__ == "__main__":
    unittest.main()
