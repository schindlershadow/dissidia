#version 450
layout(std140, set = 0, binding = 0) uniform PspUniforms {
    mat4 u_proj;
    mat4 u_view;
    vec4 u_c;
    vec4 u_n;
    vec4 u_tint;
    float u_age;
    vec3 u_eyepos0;
    vec3 u_eyepos1;
    mat4 u_eye;
    mat4 u_eye1;
    float u_eye_scene;
    float u_eye_clip;
};








float h1(float i, float k) { return fract(sin(i * 12.9898 + k * 78.233 + u_n.w * 3.17) * 43758.5453); }
void frame(vec3 n, out vec3 t, out vec3 b) { t = normalize(cross(n, abs(n.y) > 0.7 ? vec3(1.0, 0.0, 0.0) : vec3(0.0, 1.0, 0.0))); b = cross(n, t); }
vec2 corner(int k) { return vec2(k == 1 || k == 2 || k == 4 ? 1.0 : -1.0, k == 2 || k == 4 || k == 5 ? 1.0 : -1.0); }

layout(location = 0) out vec3 v_q;
layout(location = 1) out vec4 v_col;
void ge_main() {
    float i = float(gl_VertexIndex / 6); vec2 q = corner(gl_VertexIndex % 6);
    float a = 6.2831853 * h1(i, 1.0), k = 0.45 + 0.55 * u_c.w, big = h1(i, 5.0); vec3 d = vec3(cos(a), 0.0, sin(a));
    vec3 v0 = (vec3(0.0, 1.4 + 3.4 * h1(i, 3.0), 0.0) + d * (0.6 + 1.5 * h1(i, 4.0))) * k, p = u_c.xyz + d * 0.25 * u_c.w + v0 * u_age + vec3(0.0, -5.5 * u_age * u_age, 0.0);
    vec3 v = (u_view * vec4(p, 1.0)).xyz, go = mat3(u_view) * (v0 + vec3(0.0, -11.0 * u_age, 0.0));
    float size = 0.016 + 0.030 * big * big, dist = abs(v.z), least = 0.0016 * dist, see = min(size / least, 1.0); size = max(size, least);   // never thinner than a pixel
    v_col = vec4(vec3(0.80, 0.90, 0.98) * (0.75 + 0.35 * h1(i, 6.0)), 0.75 * see * smoothstep(0.6, 1.6, dist) * smoothstep(0.0, 0.04, u_age));
    if (p.y < u_c.y) size = 0.0;
    float len = length(go.xy); vec2 t = len > 0.01 ? go.xy / len : vec2(1.0, 0.0); q.x *= 1.0 + min(0.12 * len, 0.6); q *= size;
    v.xy += vec2(q.x * t.x - q.y * t.y, q.x * t.y + q.y * t.x); v_q = vec3(corner(gl_VertexIndex % 6), i); gl_Position = u_proj * vec4(v, 1.0);
}

#ifdef PSP_FX


layout(location = 2) flat out vec3 v_eyepos;
#endif




void ge_gl_main() { ge_main(); vec4 p = gl_Position; if (u_eye_scene > 0.5) p.z = 1.0;
#ifdef PSP_FX
v_eyepos = gl_InstanceIndex == 0 ? u_eyepos0 : u_eyepos1;
#endif
p = (gl_InstanceIndex == 0 ? u_eye : u_eye1) * p; gl_Position = p; gl_ClipDistance[0] = u_eye_clip > 0.5 ? (gl_InstanceIndex == 0 ? -p.x : p.x) : 1.0; }

void main() {
    ge_gl_main();
    gl_Position.z = (gl_Position.z + gl_Position.w) * 0.5;
}
