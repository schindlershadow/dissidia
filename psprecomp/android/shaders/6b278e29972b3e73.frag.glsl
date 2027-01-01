#version 450
layout(std140, set = 0, binding = 0) uniform PspUniforms {
    mat4 u_proj;
    mat4 u_view;
    vec4 u_c;
    vec4 u_n;
    float u_age;
    int u_kind;
    vec2 u_dr;
    vec4 u_who[4];
};








float h1(float i, float k) { return fract(sin(i * 12.9898 + k * 78.233 + u_n.w * 3.17) * 43758.5453); }
void frame(vec3 n, out vec3 t, out vec3 b) { t = normalize(cross(n, abs(n.y) > 0.7 ? vec3(1.0, 0.0, 0.0) : vec3(0.0, 1.0, 0.0))); b = cross(n, t); }

layout(set = 1, binding = 0) uniform sampler2D u_depth;

float vz(vec2 uv) { float n = (texture(u_depth, uv).r - u_dr.x) / (u_dr.y - u_dr.x) * 2.0 - 1.0; return (u_proj[3][2] - n * u_proj[3][3]) / (n * u_proj[2][3] - u_proj[2][2]); }
vec3 vpos(vec2 uv) { float z = vz(uv), w = u_proj[2][3] * z + u_proj[3][3]; vec2 c = (uv * 2.0 - 1.0) * w; return vec3((c.x - u_proj[2][0] * z) / u_proj[0][0], (c.y - u_proj[2][1] * z) / u_proj[1][1], z); }
vec3 to_world(vec3 p) { return transpose(mat3(u_view)) * (p - u_view[3].xyz); }

layout(location = 0) in vec4 v_clip;

layout(location = 0) out vec4 o_c;
float h(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }
float noise(vec2 p) { vec2 i = floor(p), f = fract(p); f = f * f * (3.0 - 2.0 * f); return mix(mix(h(i), h(i + vec2(1, 0)), f.x), mix(h(i + vec2(0, 1)), h(i + vec2(1, 1)), f.x), f.y); }
void main() {
    vec3 E = transpose(mat3(u_view)) * -u_view[3].xyz, P = to_world(vpos(v_clip.xy * 0.5 + 0.5)), d = P - E; float len = length(d); d /= len; len = min(len, 60.0);
    float y0 = u_c.y, top = y0 + 1.7, a = 0.0, b = len;     // the part of the look inside the layer
    if (abs(d.y) > 0.0001) { float s0 = (y0 - 0.3 - E.y) / d.y, s1 = (top - E.y) / d.y; a = max(a, min(s0, s1)); b = min(b, max(s0, s1)); } else if (E.y > top) discard;
    if (b <= a) discard;
    float sum = 0.0, st = (b - a) / 8.0, j = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
    for (int i = 0; i < 8; ++i) {
        vec3 p = E + d * (a + (float(i) + j) * st); vec2 q = p.xz * 0.28 + vec2(u_age * 0.10, u_age * 0.05);
        float n = noise(q) * 0.6 + noise(q * 2.3 - u_age * 0.07) * 0.3 + noise(q * 5.1 + u_age * 0.1) * 0.1, rho = smoothstep(0.25, 0.8, n) * exp(-max(p.y - y0, 0.0) * 2.2);
        for (int k = 0; k < 4; ++k) rho *= mix(1.0, 0.25 + 0.75 * smoothstep(0.5, 2.2, length(p.xz - u_who[k].xz)), u_who[k].w);
        sum += rho * smoothstep(1.5, 6.0, a + (float(i) + j) * st);
    }
    float f = (1.0 - exp(-sum * st * 0.55)) * 0.62 * u_c.w; o_c = vec4(vec3(0.66, 0.67, 0.76) * f, f);
}
