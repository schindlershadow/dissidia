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
    vec4 u_dz;
    vec4 u_pz;
};








float h1(float i, float k) { return fract(sin(i * 12.9898 + k * 78.233 + u_n.w * 3.17) * 43758.5453); }
void frame(vec3 n, out vec3 t, out vec3 b) { t = normalize(cross(n, abs(n.y) > 0.7 ? vec3(1.0, 0.0, 0.0) : vec3(0.0, 1.0, 0.0))); b = cross(n, t); }
vec2 corner(int k) { return vec2(k == 1 || k == 2 || k == 4 ? 1.0 : -1.0, k == 2 || k == 4 || k == 5 ? 1.0 : -1.0); }

layout(location = 0) out vec3 v_q;          // corner, number
layout(location = 1) out vec4 v_col;
void ge_main() {
    float i = float(gl_VertexIndex / 6); vec2 q = corner(gl_VertexIndex % 6);
    vec3 n = normalize(u_n.xyz), t, b; frame(n, t, b);
    float a = 6.2831853 * h1(i, 1.0), haze = step(0.67, h1(i, 7.0)), life = mix(1.0 + 0.8 * h1(i, 2.0), 2.4 + 1.2 * h1(i, 2.0), haze);
    float g = 1.0 - exp(-3.0 * u_age), x = clamp(u_age / life, 0.0, 1.0); vec3 d = t * cos(a) + b * sin(a);
    vec3 p = u_c.xyz + d * (0.4 + (0.7 + 2.3 * h1(i, 3.0)) * g) + n * (0.15 + 0.8 * h1(i, 4.0) * g) + vec3(0.0, 0.22 * u_age, 0.0);
    float size = (0.35 + 0.95 * g + 0.25 * haze * u_age) * (0.7 + 0.6 * h1(i, 5.0));
    v_col = vec4(u_tint.rgb * (0.8 + 0.3 * h1(i, 6.0)), u_c.w * mix(0.20, 0.10, haze) * pow(1.0 - x, 1.4) * smoothstep(0.02, 0.10, u_age));
    vec4 v = u_view * vec4(p, 1.0); v_col.a *= clamp((abs(v.z) - 1.0) / 2.0, 0.0, 1.0);   // none in front of the lens
    if (v_col.a < 0.002) size = 0.0;
    v.xy += q * size; v_q = vec3(q, i); gl_Position = u_proj * v;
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
