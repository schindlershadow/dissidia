#version 450
layout(std140, set = 0, binding = 0) uniform PspUniforms {
    mat4 u_m;
    float u_light;
};

layout(location = 0) in vec4 v_col;

layout(location = 0) out vec4 o_color;
void main() { o_color = vec4(v_col.rgb * u_light, v_col.a); }
