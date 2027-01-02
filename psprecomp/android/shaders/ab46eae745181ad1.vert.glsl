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

layout(location = 0) out vec3 v_p;
void ge_main() {
    vec2 q = corner(gl_VertexIndex % 6) * u_n.x; v_p = u_c.xyz + vec3(q.x, 0.0, q.y);
    vec4 v = u_view * vec4(v_p, 1.0); v.xyz *= 0.997; gl_Position = u_proj * v;   // a little nearer than the water it lies on
}

#ifdef PSP_FX


layout(location = 1) flat out vec3 v_eyepos;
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
