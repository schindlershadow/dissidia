#version 450
layout(std140, set = 0, binding = 0) uniform PspUniforms {
    vec4 u_k;
};





layout(location = 0) in vec4 v_col;
layout(location = 1) in vec2 v_uv;
layout(set = 1, binding = 0) uniform sampler2D u_tex;
layout(location = 0) out vec4 o_col;
void main() {
    o_col = v_col * texture(u_tex, v_uv);
}
