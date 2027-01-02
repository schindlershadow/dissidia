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


layout(location = 0) in vec3 v_q;
layout(location = 1) in vec4 v_col;
layout(location = 0) out vec4 o_c;
void main() { float r = length(v_q.xy); o_c = vec4(v_col.rgb * (1.15 - 0.35 * r), 1.0) * v_col.a * (1.0 - smoothstep(0.25, 1.0, r)); }
