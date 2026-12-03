#version 450
layout(std140, set = 0, binding = 0) uniform PspUniforms {
    vec4 u_k;
};





layout(location = 0) in vec2 a_pos;
layout(location = 1) in vec4 a_col;
layout(location = 0) out vec4 v_col;
layout(location = 1) out vec2 v_uv;

void ge_gl_main() {
    v_col = a_col * u_k;
    v_uv = a_pos * 0.5 + 0.5;
    gl_Position = vec4(a_pos, 0.0, 1.0);
}

void main() {
    ge_gl_main();
    gl_Position.z = (gl_Position.z + gl_Position.w) * 0.5;
}
