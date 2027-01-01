#version 450
layout(std140, set = 0, binding = 0) uniform PspUniforms {
    float u_mul;
};




layout(location = 0) in vec2 v_uv;
layout(location = 1) in vec4 v_col;
layout(location = 0) out vec4 o_col;
layout(set = 1, binding = 0) uniform sampler2D u_tex;

void main() { vec4 c = texture(u_tex, v_uv) * v_col; o_col = vec4(c.rgb * max(c.a, u_mul), c.a); }
