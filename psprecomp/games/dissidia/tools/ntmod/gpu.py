"""The builder's heaviest sums on the graphics card (wgpu: Vulkan, DirectX 12 or Metal; tools/requirements-gpu.txt). Every function
gives None where there is no card, no wgpu or the card fails: the caller then does the same sum on the processor. NTMOD_GPU=0: never."""
import os
import time

import numpy as np

_dev = [False, None]      # asked yet, the device
_pipes = {}

SKIN = """
struct Share { bone: u32, w: f32 }
struct Run { first: u32, count: u32, bones: u32, n: u32 }
@group(0) @binding(0) var<uniform> run: Run;
@group(0) @binding(1) var<storage, read> off: array<u32>;          // vertex -> its first share
@group(0) @binding(2) var<storage, read> share: array<Share>;
@group(0) @binding(3) var<storage, read> pos: array<vec4<f32>>;
@group(0) @binding(4) var<storage, read> mats: array<vec4<f32>>;   // (pose, bone, row)
fn at(v: u32, pose: u32) -> vec3<f32> {
    var a = vec4<f32>(); var b = vec4<f32>(); var c = vec4<f32>();
    for (var i = off[v]; i < off[v + 1u]; i++) {
        let s = share[i]; let m = (pose * run.bones + s.bone) * 3u;
        a += s.w * mats[m]; b += s.w * mats[m + 1u]; c += s.w * mats[m + 2u];
    }
    let p = pos[v];
    return vec3<f32>(dot(a, p), dot(b, p), dot(c, p));
}
"""
STRETCH = SKIN + """
struct Edge { a: u32, b: u32, rest2: f32, rest: f32 }
struct Worst { grow: f32, pose: i32 }
@group(0) @binding(5) var<storage, read> edges: array<Edge>;
@group(0) @binding(6) var<storage, read_write> worst: array<Worst>;
@compute @workgroup_size(64) fn main(@builtin(global_invocation_id) id: vec3<u32>) {
    if (id.x >= run.n) { return; }
    let e = edges[id.x]; var w = worst[id.x];
    for (var k = 0u; k < run.count; k++) {
        let d = at(e.a, k) - at(e.b, k); let l2 = dot(d, d);
        if (l2 > 3.24 * e.rest2) {
            let t = sqrt(l2) - e.rest;
            if (t > w.grow) { w = Worst(t, i32(run.first + k)); }
        }
    }
    worst[id.x] = w;
}
"""
DEPTH = SKIN + """
struct Contact { v: u32, a: u32, b: u32, c: u32, sh: vec3<f32>, side: f32 }
@group(0) @binding(5) var<storage, read> contacts: array<Contact>;
@group(0) @binding(6) var<storage, read_write> deep: array<f32>;
@compute @workgroup_size(64) fn main(@builtin(global_invocation_id) id: vec3<u32>) {
    if (id.x >= run.n) { return; }
    let c = contacts[id.x]; var d = deep[id.x];
    for (var k = 0u; k < run.count; k++) {
        let p = at(c.a, k); let q = at(c.b, k); let r = at(c.c, k);
        let n = cross(q - p, r - p);
        let o = p * c.sh.x + q * c.sh.y + r * c.sh.z - at(c.v, k);
        d = max(d, -c.side * dot(o, n / max(length(n), 1e-12)));
    }
    deep[id.x] = d;
}
"""
HITS = """
struct Run { reach: f32, m: u32, n: u32, pad: u32 }
@group(0) @binding(0) var<uniform> run: Run;
@group(0) @binding(1) var<storage, read> rays: array<vec4<f32>>;       // place, way
@group(0) @binding(2) var<storage, read> cand: array<i32>;             // (ray, m) triangles, -1: none
@group(0) @binding(3) var<storage, read> corners: array<vec4<f32>>;    // (triangle, 3)
@group(0) @binding(4) var<storage, read_write> hit: array<vec4<f32>>;  // distance (-1: none), candidate, u, v
@compute @workgroup_size(64) fn main(@builtin(global_invocation_id) id: vec3<u32>) {
    if (id.x >= run.n) { return; }
    let p = rays[2u * id.x].xyz; let w = rays[2u * id.x + 1u]; let N = w.xyz; var best = vec4<f32>(-1.0, 0.0, 0.0, 0.0);
    for (var k = 0u; k < run.m; k++) {
        let t = cand[id.x * run.m + k];
        if (t < 0) { continue; }
        let A = corners[3 * t].xyz; let e1 = corners[3 * t + 1].xyz - A; let e2 = corners[3 * t + 2].xyz - A;
        let h = cross(N, e2); let a = dot(e1, h);
        if (a == 0.0) { continue; }
        let s = p - A; let q = cross(s, e1); let u = dot(s, h) / a; let v = dot(N, q) / a; let g = dot(e2, q) / a;
        if (u > -0.01 && v > -0.01 && u + v < 1.01 && g > 1e-3 * run.reach && g < run.reach && w.w * dot(cross(e1, e2), N) > 0.0
            && (best.x < 0.0 || g < best.x)) { best = vec4<f32>(g, f32(k), u, v); }
    }
    hit[id.x] = best;
}
"""


def adapter():
    """the card to use, or None: a real one, the fast one of two"""
    if os.environ.get('NTMOD_GPU') == '0':
        return None
    try:
        import wgpu
        a = wgpu.gpu.request_adapter_sync(power_preference='high-performance')
        return a if a and a.info['adapter_type'] != 'CPU' else None
    except Exception:      # (no wgpu, no driver: whatever it is, the processor does it)
        return None


def device():
    if not _dev[0]:
        _dev[0] = True
        a = adapter()
        try:
            _dev[1] = a and a.request_device_sync(required_limits={k: a.limits[k] for k in ('max-storage-buffer-binding-size', 'max-buffer-size')})
        except Exception:
            pass
    return _dev[1]


def _guard(f):
    """a card that fails (memory, a lost device) is not asked again in this run"""
    def g(*a, **k):
        if device() is None:
            return None
        try:
            return f(*a, **k)
        except Exception as e:
            print('[ntmod] graphics card: %s; the processor goes on' % str(e).split('\n')[0], flush=True)
            _dev[1] = None
            return None
    return g


def _buffer(x):
    import wgpu
    x = np.ascontiguousarray(x)
    return device().create_buffer_with_data(data=x if x.nbytes else np.zeros(4, np.uint32), usage=wgpu.BufferUsage.STORAGE | wgpu.BufferUsage.COPY_SRC | wgpu.BufferUsage.COPY_DST)


def _run(code, head, buffers, n):
    import wgpu
    d = device()
    if code not in _pipes:
        _pipes[code] = d.create_compute_pipeline(layout='auto', compute=dict(module=d.create_shader_module(code=code), entry_point='main'))
    pipe = _pipes[code]
    u = d.create_buffer_with_data(data=head, usage=wgpu.BufferUsage.UNIFORM)
    group = d.create_bind_group(layout=pipe.get_bind_group_layout(0), entries=[dict(binding=i, resource=dict(buffer=b, offset=0, size=b.size)) for i, b in enumerate([u] + buffers)])
    enc = d.create_command_encoder(); p = enc.begin_compute_pass()
    p.set_pipeline(pipe); p.set_bind_group(0, group); p.dispatch_workgroups((n + 63) // 64); p.end()
    d.queue.submit([enc.finish()])


def _posed(code, D, pos, mats, items, out):
    """`code` over the items for all poses, some at a time (a slow card must answer within a second or two)"""
    v, b = np.nonzero(D); s = np.empty(len(v), [('b', '<u4'), ('w', '<f4')]); s['b'] = b; s['w'] = D[v, b]
    off = np.r_[0, np.cumsum(np.bincount(v, minlength=len(D)))].astype(np.uint32)
    fixed = [_buffer(off), _buffer(s), _buffer(pos.astype(np.float32))]; items = _buffer(items); res = _buffer(out); n = len(out)
    step = max(1, min(64, 20000000 // max(n, 1)))
    for i in range(0, len(mats), step):
        m = mats[i:i + step]
        _run(code, np.array([i, len(m), mats.shape[1], n], np.uint32), fixed + [_buffer(m.astype(np.float32)), items, res], n)
    return np.frombuffer(device().queue.read_buffer(res), out.dtype)[:n]


@_guard
def stretch(D, pos, mats, edges, rest2, rest):
    """each edge's most growth over all poses where it is over 1.8 times its length, and that pose (-1: none). D: (vertices, bones)
    weights, pos: (vertices, 4), mats: (poses, bones, 3, 4)"""
    e = np.empty(len(edges), [('a', '<u4'), ('b', '<u4'), ('r2', '<f4'), ('r', '<f4')])
    e['a'], e['b'], e['r2'], e['r'] = edges[:, 0], edges[:, 1], rest2, rest
    w = np.zeros(len(e), [('t', '<f4'), ('p', '<i4')]); w['p'] = -1
    w = _posed(STRETCH, D, pos, mats, e, w)
    return w['t'].astype(float), w['p'].astype(int)


@_guard
def depth(D, pos, mats, v, tri, sh, side):
    """per contact (vertex v against the point sh of a triangle): the most it stands out of it over all poses"""
    c = np.zeros((len(v), 8), np.float32); c.view(np.uint32)[:, 0] = v; c.view(np.uint32)[:, 1:4] = tri; c[:, 4:7] = sh; c[:, 7] = side
    return _posed(DEPTH, D, pos, mats, c, np.full(len(v), -1, np.float32)).astype(float)


@_guard
def hits(p, way, sign, cand, corners, reach):
    """rays against their own candidate triangles (-1: none) -> distance (inf: none), which candidate, u, v of the nearest that faces
    `sign` x way"""
    r = np.zeros((len(p), 2, 4), np.float32); r[:, 0, :3] = p; r[:, 1, :3] = way; r[:, 1, 3] = sign
    c = np.zeros(corners.shape[:2] + (4,), np.float32); c[..., :3] = corners; out = _buffer(np.zeros((len(p), 4), np.float32))
    head = np.zeros(1, [('r', '<f4'), ('m', '<u4'), ('n', '<u4'), ('x', '<u4')]); head['r'], head['m'], head['n'] = reach, cand.shape[1], len(p)
    _run(HITS, head, [_buffer(r), _buffer(cand.astype(np.int32)), _buffer(c), out], len(p))
    h = np.frombuffer(device().queue.read_buffer(out), np.float32).reshape(-1, 4).astype(float)
    return np.where(h[:, 0] < 0, np.inf, h[:, 0]), h[:, 1].astype(int), h[:, 2], h[:, 3]


def _depth_numpy(D, pos, mats, v, tri, sh, side):
    """`depth` on the processor (as layers.through does it), for `gain`"""
    deep = np.full(len(v), -1.0)
    for X in mats.reshape(len(mats), -1, 12):
        p = np.einsum('nij,nj->ni', (D @ X).reshape(-1, 3, 4), pos); a, b, c = p[tri[:, 0]], p[tri[:, 1]], p[tri[:, 2]]
        n = np.cross(b - a, c - a); n = n / np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-12)
        deep = np.maximum(deep, -side * (((p[tri] * sh[..., None]).sum(1) - p[v]) * n).sum(1))
    return deep


def gain():
    """how many times faster than one processor core the card does a sum the size of a build's, copies included (0: no card)"""
    if device() is None:
        return 0.0
    r = np.random.default_rng(1); n, bones, poses, m = 12000, 100, 24, 20000
    D = np.zeros((n, bones), np.float32); D[np.arange(n), r.integers(0, bones, n)] = 1
    a = (D, np.c_[r.random((n, 3)), np.ones(n)].astype(np.float32), r.random((poses, bones, 3, 4)).astype(np.float32), r.integers(0, n, m),
         r.integers(0, n, (m, 3)), r.dirichlet([1, 1, 1], m), np.ones(m))

    def best(f):
        out = []
        for _ in range(3):                # (the first one also builds the shader, and wakes the card)
            t = time.perf_counter()
            if f(*a) is None:
                return None
            out.append(time.perf_counter() - t)
        return min(out)
    card = best(depth)
    return best(_depth_numpy) / card if card else 0.0
