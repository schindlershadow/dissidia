#version 450
layout(std140, set = 0, binding = 0) uniform PspUniforms {
    mat4 u_to;
    int u_eye;
    mat4 u_proj;
    mat4 u_piece;
    float u_piece_mat;
    float u_byte;
    int u_fighters;
};





layout(location = 0) in vec4 a_clip;
layout(location = 1) in float a_mat;





layout(location = 0) out float v_mat;
void ge_gl_main() {
    vec4 c = u_piece_mat > 0.0 ? u_piece * vec4(a_clip.xyz, 1.0) : a_clip;
    v_mat = u_piece_mat > 0.0 ? u_piece_mat : a_mat;
    gl_Position = u_proj * (u_eye != 0 ? u_to * vec4(c.xy, 1.0, c.w) : c);
}

void main() {
    ge_gl_main();
    gl_Position.z = (gl_Position.z + gl_Position.w) * 0.5;
}
