"""Who may use the Move Studio link.   python3 blender/tests/test_studio_link.py   (a stub bpy: no Blender)"""
import importlib.util, json, os, sys, tempfile, threading, types, unittest, urllib.error, urllib.parse, urllib.request
from http.server import ThreadingHTTPServer

HERE = os.path.dirname(os.path.abspath(__file__))
sys.modules['bpy'] = types.ModuleType('bpy')
sys.modules['bpy'].context = types.SimpleNamespace(window_manager=None)
_s = importlib.util.spec_from_file_location('studio_link', os.path.join(HERE, '..', 'io_scene_dissidia', 'studio_link.py'))
L = importlib.util.module_from_spec(_s); _s.loader.exec_module(L)


class Link(unittest.TestCase):
    def setUp(self):
        t = tempfile.TemporaryDirectory(); self.addCleanup(t.cleanup)
        self.md = os.path.join(t.name, 'mods'); os.makedirs(os.path.join(self.md, 'hero', 'models'))
        self.ran = []
        L._mods_dir = lambda: self.md
        L._version = lambda: '1.0.0'
        for kind in ('_open', '_own_model', '_own_weapon'):
            setattr(L, kind, lambda q, kind=kind: self.ran.append((kind, q)) or {'ok': True})
        L._offer_key()                                                   # as Blender's timer does from the start
        self.srv = ThreadingHTTPServer(('127.0.0.1', 0), L._Handler); self.srv.daemon_threads = True
        L.PORT = self.srv.server_port
        threading.Thread(target=self.srv.serve_forever, daemon=True).start()
        self.stop = threading.Event(); self.pump = threading.Thread(target=self._run); self.pump.start()

    def _run(self):
        while not self.stop.wait(0.01):
            L._pump()

    def tearDown(self):
        self.stop.set(); self.pump.join(); self.srv.shutdown(); self.srv.server_close()

    def key(self):
        with open(os.path.join(self.md, 'studio-link.key')) as f:
            return f.read().strip()

    def get(self, path, q=None, method='GET', **headers):
        h = {'Origin': 'null'}; h.update({k.replace('_', '-'): v for k, v in headers.items()})
        u = 'http://127.0.0.1:%d%s?%s' % (self.srv.server_port, path, urllib.parse.urlencode(q or {}))
        r = urllib.request.Request(u, headers={k: v for k, v in h.items() if v is not None}, method=method)
        try:
            with urllib.request.urlopen(r, timeout=5) as a:
                return a.status, a.headers['Access-Control-Allow-Origin'], a.read().decode()
        except urllib.error.HTTPError as e:
            return e.code, e.headers['Access-Control-Allow-Origin'], e.read().decode()

    def test_the_studio(self):
        code, cors, body = self.get('/open', {'mod': 'hero', 'rig': 'models/a.gmo', 'key': self.key()})
        self.assertEqual((code, cors, json.loads(body)), (200, 'null', {'ok': True}))
        self.assertEqual(self.ran[0][0], '_open')

    def test_the_key_stays_the_same_and_is_long(self):
        k = self.key(); self.assertGreaterEqual(len(k), 32); L._KEYS.clear(); L._offer_key(); self.assertEqual(self.key(), k)

    def test_a_website(self):
        for origin in ('https://evil.example', None):                    # (None: <img src> and other plain requests)
            for path in ('/ping', '/open', '/own_model', '/own_weapon', '/job'):
                code, cors, body = self.get(path, {'mod': 'hero', 'key': self.key()}, Origin=origin)
                self.assertEqual((code, cors), (403, None), path); self.assertNotIn(self.md, body)
        self.assertEqual(self.get('/open', method='OPTIONS', Origin='https://evil.example')[:2], (403, None))
        self.assertEqual(self.ran, [])

    def test_a_website_by_another_host_name(self):
        self.assertEqual(self.get('/open', {'mod': 'hero', 'key': self.key()}, Host='evil.example')[0], 403)
        self.assertEqual(self.ran, [])

    def test_a_sandboxed_frame_has_origin_null_but_no_key(self):
        for key in ({}, {'key': ''}, {'key': 'guess'}, {'key': 'gu\u00e9ss'}):
            for path in ('/ping', '/open', '/own_model', '/own_weapon'):
                code, _, body = self.get(path, dict(key, mod='hero'))
                self.assertFalse(json.loads(body)['ok']); self.assertNotIn(self.md, body)
        self.assertEqual(self.ran, [])

    def test_names_stay_in_the_mod_folder(self):
        for q in ({'mod': '../x'}, {'mod': '..'}, {'mod': '/etc'}, {'mod': 'a\\b'}, {'mod': 'hero', 'assist': '../../x.gmo'},
                  {'mod': 'hero', 'assist': '/x.gmo'}, {'mod': 'hero', 'assist': 'models/../../x.gmo'}, {'mod': 'hero', 'assist': 'C:\\x.gmo'}):
            self.assertFalse(json.loads(self.get('/own_model', dict(q, key=self.key()))[2])['ok'], q)
        self.assertEqual(self.ran, [])
        self.assertTrue(json.loads(self.get('/own_model', {'mod': 'hero', 'assist': 'models/p_a_1p_a.gmo', 'key': self.key()})[2])['ok'])

    def test_no_mods_folder_set(self):
        self.md = ''
        self.assertIn('mods folder', json.loads(self.get('/open', {'mod': 'hero', 'key': 'x'})[2])['message'])


if __name__ == '__main__':
    unittest.main()
