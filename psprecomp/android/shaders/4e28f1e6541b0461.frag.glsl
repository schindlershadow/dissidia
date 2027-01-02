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





layout(location = 0) in float v_mat;


layout(location = 0) out vec4 o_color;
void main() {
    float b = floor(v_mat + 0.5);
    bool fighter = b == 1.0 || (b >= 32.0 && mod(b, 4.0) == 3.0);   // fighter_tri_materials
    if (fighter != (u_fighters != 0)) discard;
    // the fighters' pass keeps its depth in rgb (24 bits): the resolve then samples one depth texture only
    vec3 z = vec3(0.0);
    if (u_fighters != 0) { z = fract(gl_FragCoord.z * vec3(1.0, 255.0, 65025.0)); z -= z.yzz * vec3(1.0 / 255.0, 1.0 / 255.0, 0.0); }
    if (u_fighters != 0 && v_mat < b) b = min(b, 1.0);   // this side of a triangle is not metal
    o_color = vec4(z, b * u_byte);
}
