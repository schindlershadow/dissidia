#version 450
layout(std140, set = 0, binding = 0) uniform PspUniforms {
    mat4 u_m;
    vec4 u_at;
    vec4 u_x;
    vec4 u_y;
    vec4 u_uv;
    vec4 u_light;
};

layout(location = 0) in vec2 v_uv;
layout(set = 1, binding = 0) uniform sampler2D u_tex;

layout(location = 0) out vec4 o_color;
void main() { o_color = texture(u_tex, v_uv) * u_light; }
