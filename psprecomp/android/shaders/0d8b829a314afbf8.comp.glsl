#version 450
layout(local_size_x = 64) in;
struct Job { uint dst; uint n; uint kind; uint pad; vec4 a[4]; vec4 b[4]; };
layout(set = 0, binding = 0, std430) writeonly buffer Dst { vec4 d[]; } dst;
layout(set = 0, binding = 1, std430) readonly buffer Jobs { Job j[]; } jobs;
layout(push_constant) uniform PC { float t; uint n; uint kind; uint projs; mat4 turn; } pc;   // kind 0: the blend; 2..4: the late turn of that kind of job
void main() {
    uint i = gl_GlobalInvocationID.x;
    if (i >= pc.n) return;
    uint to = jobs.j[i].dst, n = jobs.j[i].n, kind = jobs.j[i].kind;
    if (kind >= 10u) {
        if (pc.kind != 9u) return;
        uint s = pc.projs - (jobs.j[i].pad & 0xffffu);
        mat4 m;
        for (uint k = 0u; k < 4u; ++k) m[k] = (jobs.j[i].pad >> 16) == 0u ? jobs.j[s].a[k] : jobs.j[s].b[k];
        for (uint k = 0u; k < n; ++k) {
            if (kind == 10u) { dst.d[to + k] = m[k]; continue; }
            vec3 a = jobs.j[i].a[k].xyz, b = jobs.j[i].b[k].xyz;
            dst.d[to + k].xyz = (m * vec4(a + (b - a) * pc.t, kind == 12u ? 1.0 : 0.0)).xyz;
        }
        return;
    }
    if (kind == 9u) {   // the eyes of the picture shown: pc.projs is the table's first entry, it counts down
        if (pc.kind != 9u) return;
        uint s = pc.projs - jobs.j[i].pad, c = uint(jobs.j[i].a[0].x);
        for (uint k = 0u; k < n; ++k) { uint q = c + k; dst.d[to + k] = q < 4u ? jobs.j[s].a[q] : jobs.j[s].b[q - 4u]; }
        return;
    }
    if (pc.kind == 9u) return;
    if (kind >= 2u) {
        bool turns = jobs.j[i].pad < 32u && ((pc.projs >> jobs.j[i].pad) & 1u) != 0u;   // (else no projection's)
        if (pc.kind != (turns ? (kind >= 5u ? 2u : kind) : 0u)) return;
        if (kind >= 7u) {
            mat4 a, b;
            for (uint k = 0u; k < 4u; ++k) { a[k] = jobs.j[i].a[k]; b[k] = jobs.j[i].b[k]; }
            if (kind == 8u) { a = inverse(a); b = inverse(b); }
            mat4 v = a + (b - a) * pc.t;
            if (turns) v = pc.turn * v;
            if (kind == 8u) v = inverse(v);
            for (uint k = 0u; k < 4u; ++k) dst.d[to + k] = v[k];
            return;
        }
        if (kind >= 5u) {
            for (uint k = 0u; k < n; ++k) {
                vec3 a = jobs.j[i].a[k].xyz, b = jobs.j[i].b[k].xyz, o = a + (b - a) * pc.t;
                dst.d[to + k].xyz = turns ? (pc.turn * vec4(o, kind == 6u ? 1.0 : 0.0)).xyz : o;
            }
            return;
        }
        if (turns) {
            mat4 m;
            for (uint k = 0u; k < 4u; ++k) { vec4 a = jobs.j[i].a[k], b = jobs.j[i].b[k]; m[k] = a + (b - a) * pc.t; }
            for (uint k = 0u; k < 4u; ++k) dst.d[to + k] = m * pc.turn[k];
            return;
        }
    } else if (pc.kind != 0u) return;
    if (kind == 1u) {   // psp_turn_axes (psp_turn.h)
        for (uint k = 0u; k < 3u; ++k) {
            vec3 a = jobs.j[i].a[k].xyz, b = jobs.j[i].b[k].xyz, o = a + (b - a) * pc.t;
            float aa = dot(a, a), bb = dot(b, b), ab = dot(a, b);
            if (aa > 0.0 && bb > 0.0 && !(ab > 0.0 && ab * ab >= 0.9801 * aa * bb)) {
                float la = sqrt(aa), lb = sqrt(bb), l = la + (lb - la) * pc.t, oo = dot(o, o);
                o = oo > 0.01 * l * l ? o * (l / sqrt(oo)) : pc.t < 0.5 ? a * (l / la) : b * (l / lb);
            }
            dst.d[to + k] = vec4(o, 0.0);
        }
        vec3 p = jobs.j[i].a[3].xyz, q = jobs.j[i].b[3].xyz;
        dst.d[to + 3u] = vec4(p + (q - p) * pc.t, 1.0);
        return;
    }
    for (uint k = 0u; k < n; ++k) { vec4 a = jobs.j[i].a[k], b = jobs.j[i].b[k]; dst.d[to + k] = a + (b - a) * pc.t; }
}
