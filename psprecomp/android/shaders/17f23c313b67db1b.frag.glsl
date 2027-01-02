#version 450
layout(std140, set = 0, binding = 0) uniform PspUniforms {
    mat4 u_proj;
    mat4 u_view;
    vec4 u_c;
    vec4 u_n;
    float u_age;
    int u_kind;
    vec3 u_box;
    vec2 u_dr;
};








float h1(float i, float k) { return fract(sin(i * 12.9898 + k * 78.233 + u_n.w * 3.17) * 43758.5453); }
void frame(vec3 n, out vec3 t, out vec3 b) { t = normalize(cross(n, abs(n.y) > 0.7 ? vec3(1.0, 0.0, 0.0) : vec3(0.0, 1.0, 0.0))); b = cross(n, t); }

layout(set = 1, binding = 0) uniform sampler2D u_depth;

float vz(vec2 uv) { float n = (texture(u_depth, uv).r - u_dr.x) / (u_dr.y - u_dr.x) * 2.0 - 1.0; return (u_proj[3][2] - n * u_proj[3][3]) / (n * u_proj[2][3] - u_proj[2][2]); }
vec3 vpos(vec2 uv) { float z = vz(uv), w = u_proj[2][3] * z + u_proj[3][3]; vec2 c = (uv * 2.0 - 1.0) * w; return vec3((c.x - u_proj[2][0] * z) / u_proj[0][0], (c.y - u_proj[2][1] * z) / u_proj[1][1], z); }
vec3 to_world(vec3 p) { return transpose(mat3(u_view)) * (p - u_view[3].xyz); }

layout(location = 0) in vec4 v_clip;

layout(location = 0) out vec4 o_c;
vec2 h2(vec2 p) { p += u_n.w; return fract(sin(vec2(dot(p, vec2(127.1, 311.7)), dot(p, vec2(269.5, 183.3)))) * 43758.5453); }
float noise(vec2 p) { vec2 i = floor(p), f = fract(p); f = f * f * (3.0 - 2.0 * f); return mix(mix(h2(i).x, h2(i + vec2(1, 0)).x, f.x), mix(h2(i + vec2(0, 1)).x, h2(i + vec2(1, 1)).x, f.x), f.y); }
// broken plates: x the distance to the nearest edge, yz the plate's own numbers
vec3 plates(vec2 p) {
    vec2 g = floor(p), f = fract(p), mr = vec2(0.0), id = vec2(0.0); float md = 8.0;
    for (int y = -1; y <= 1; ++y) for (int x = -1; x <= 1; ++x) { vec2 o = vec2(x, y), r = o + h2(g + o) - f; float d = dot(r, r); if (d < md) { md = d; mr = r; id = g + o; } }
    float e = 8.0;
    for (int y = -2; y <= 2; ++y) for (int x = -2; x <= 2; ++x) { vec2 o = vec2(x, y), r = o + h2(g + o) - f; if (dot(r - mr, r - mr) > 0.0001) e = min(e, dot(0.5 * (mr + r), normalize(r - mr))); }
    return vec3(e, h2(id + 17.0));
}
vec4 cracks(vec2 q, float px) {
    float r = length(q), a = atan(q.y, q.x), R = u_box.x * 0.92;
    vec2 w = q + 0.16 * (vec2(noise(q * 5.0), noise(q * 5.0 + 9.0)) - 0.5);
    vec3 v = plates(w * 1.9), v2 = plates(w * 5.0 + 31.0);
    float ray = 9.0; for (int i = 0; i < 9; ++i) {   // long cracks outwards
        float s = 6.2831853 * (float(i) + 0.75 * h1(float(i), 1.0)) / 9.0, len = R * (0.55 + 0.45 * h1(float(i), 2.0));
        float bend = 0.5 * (noise(vec2(r * 2.6, float(i) * 7.0)) - 0.5) + 0.22 * (noise(vec2(r * 9.0, float(i) * 3.0)) - 0.5), d = abs(sin(a - s - bend)) * r; if (cos(a - s - bend) < 0.0) d = r;
        ray = min(ray, d / max(0.05 * (1.0 - r / len), 0.0001) );
    }
    float grown = smoothstep(0.0, 0.09, u_age), in1 = 1.0 - smoothstep(R * 0.42, R * 0.62, r + 0.35 * (v.y - 0.5)), in2 = 1.0 - smoothstep(R * 0.16, R * 0.34, r + 0.25 * (v2.y - 0.5));
    float aa = px * 1.2;
    float l1 = (1.0 - smoothstep(0.028, 0.05 + aa * 1.9, v.x)) * in1, l2 = (1.0 - smoothstep(0.05, 0.09 + aa * 5.0, v2.x)) * in2, l3 = 1.0 - smoothstep(0.7, 1.0 + aa * 20.0, ray);
    float line = max(max(l1, l2), l3) * grown;
    float tilt = (v.y - 0.5) * in1 + (v2.z - 0.5) * 0.8 * in2;                    // every plate leans its own way
    float rim = (1.0 - smoothstep(0.05, 0.16, v.x)) * in1 * (1.0 - l1);           // its edge catches light
    float pit = 1.0 - smoothstep(0.0, R * 0.55, r);                               // scuffed middle
    float dark = clamp(line * 0.9 + max(-tilt, 0.0) * 0.55 + pit * 0.28, 0.0, 0.93), lit = clamp(max(tilt, 0.0) * 0.22 + rim * 0.10, 0.0, 0.5) * (1.0 - line);
    return vec4(vec3(0.93, 0.88, 0.8) * lit + vec3(0.03, 0.025, 0.02) * dark, max(dark, lit)) * grown;
}
// rings running outwards on water: the slope of the waves, lit from one side; the reflections bend with the picture's own ripples, so with these too
vec4 rings(vec2 q, vec3 P) {
    float r = length(q), R = u_box.x * 0.9 * (1.0 - exp(-1.5 * u_age)), w = 0.16 + 0.16 * u_age, x = (r - R) / w;
    float env = exp(-x * x * (x > 0.0 ? 1.6 : 0.22)), s = cos(x * 2.6) * env * smoothstep(0.02, 0.25, r) * (1.0 - smoothstep(u_box.x * 0.8, u_box.x, r));
    vec3 eye = normalize(transpose(mat3(u_view)) * -u_view[3].xyz - P); vec2 d = q / max(r, 0.01), l = normalize(vec2(0.6, 0.8));
    vec3 t, b; frame(u_n.xyz, t, b); vec2 e = vec2(dot(eye, t), dot(eye, b));
    float lit = s * (0.45 + 0.35 * dot(d, l) - 0.45 * dot(d, e)), up = clamp(lit, 0.0, 1.0), dn = clamp(-lit, 0.0, 1.0);
    return vec4(vec3(0.80, 0.92, 1.0) * up + vec3(0.02, 0.05, 0.09) * dn * 0.8, max(up, dn * 0.8));
}
void main() {
    vec2 uv = v_clip.xy / v_clip.w * 0.5 + 0.5; vec3 P = to_world(vpos(uv)), d = P - u_c.xyz, t, b; frame(u_n.xyz, t, b);
    float up = dot(d, u_n.xyz); vec2 q = vec2(dot(d, t), dot(d, b)); vec3 g = normalize(cross(dFdx(P), dFdy(P)));
    float px = max(length(dFdx(q)), length(dFdy(q)));
    if (up < u_box.y || up > u_box.z || length(q) > u_box.x || abs(dot(g, u_n.xyz)) < 0.6) discard;
    o_c = (u_kind == 1 ? rings(q, P) : cracks(q, px)) * u_c.w;
}
