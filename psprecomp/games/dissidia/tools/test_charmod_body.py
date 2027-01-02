"""charmod.apply_body: two outfits on the same rig keep the bodies of their own (skins/<skin>/<stem>.skin)"""
import os
import sys
import tempfile
import types

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, os.path.join(HERE, '..', '..', '..', '..', 'blender', 'io_scene_dissidia')]
import charmod  # noqa: E402

sys.modules['charmod_gmo'] = types.SimpleNamespace(skin_from_bytes=lambda b: b, apply_skin=lambda rig, sk: rig + sk, mesh_sections=lambda m: 1)
with tempfile.TemporaryDirectory() as root:
    os.makedirs(os.path.join(root, 'skins', 'nt'))
    for c in (b'1p', b'3p'):
        open(os.path.join(root, 'skins', 'nt', 'p_x_%s.skin' % c.decode()), 'wb').write(c)
    cache = {}
    assert [charmod.apply_body({}, root, 'obj/p_x_%s.gmo' % c, b'rig', 'nt', None, cache) for c in ('1p', '3p', '1p')] == [b'rig1p', b'rig3p', b'rig1p']
print('ok')
