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


layout(location = 0) out vec4 v_clip;
void ge_gl_main() {
    int f = gl_VertexIndex / 6, k = gl_VertexIndex % 6; vec2 q = vec2(k == 1 || k == 2 || k == 4 ? 1.0 : -1.0, k == 2 || k == 4 || k == 5 ? 1.0 : -1.0);
    float s = f % 2 == 0 ? 1.0 : -1.0; vec3 p = f < 2 ? vec3(q.x * s, q.y, s) : f < 4 ? vec3(s, q.x * s, q.y) : vec3(q.y, s, q.x * s);
    vec3 t, b; frame(u_n.xyz, t, b);
    v_clip = u_proj * u_view * vec4(u_c.xyz + (t * p.x + b * p.y) * u_box.x + u_n.xyz * mix(u_box.y, u_box.z, p.z * 0.5 + 0.5), 1.0);
    gl_Position = v_clip;
}

void main() {
    ge_gl_main();
    gl_Position.z = (gl_Position.z + gl_Position.w) * 0.5;
}
