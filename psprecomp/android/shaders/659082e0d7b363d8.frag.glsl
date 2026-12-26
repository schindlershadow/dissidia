#version 450
layout(std140, set = 0, binding = 0) uniform PspUniforms {
    float psp_unused_;
};





layout(location = 0) in vec2 v_uv;
layout(set = 1, binding = 0) uniform sampler2D u_src;
layout(location = 0) out vec4 o_c;
void main() { o_c = texture(u_src, v_uv); }
