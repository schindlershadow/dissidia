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


layout(location = 0) out vec4 v_clip;
void ge_gl_main() { v_clip = vec4(vec2(float((gl_VertexIndex << 1) & 2), float(gl_VertexIndex & 2)) * 2.0 - 1.0, 0.0, 1.0); gl_Position = v_clip; }

void main() {
    ge_gl_main();
    gl_Position.z = (gl_Position.z + gl_Position.w) * 0.5;
}
