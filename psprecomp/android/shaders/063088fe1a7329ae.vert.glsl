#version 450
layout(std140, set = 0, binding = 0) uniform PspUniforms {
    mat4 u_m;
    float u_light;
};

layout(location = 0) in vec3 a_pos;
layout(location = 1) in vec4 a_col;

layout(location = 0) out vec4 v_col;
void ge_gl_main() { v_col = a_col; vec4 p = u_m * vec4(a_pos, 1.0); gl_Position = vec4(p.xy, 0.0, p.w); }

void main() {
    ge_gl_main();
    gl_Position.z = (gl_Position.z + gl_Position.w) * 0.5;
}
