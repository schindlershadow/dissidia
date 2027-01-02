#version 450
layout(std140, set = 0, binding = 0) uniform PspUniforms {
    vec4 u_fov;
    vec4 u_turn;
    vec4 u_eye;
    vec4 u_p[4];
};




layout(location = 0) out vec3 v_dir;
void ge_gl_main() {
    vec2 p = vec2(float((gl_VertexIndex << 1) & 2), float(gl_VertexIndex & 2));
    vec3 d = vec3(mix(u_fov.x, u_fov.y, p.x), mix(u_fov.w, u_fov.z, p.y), -1.0);
    v_dir = d + 2.0 * cross(u_turn.xyz, cross(u_turn.xyz, d) + u_turn.w * d);
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}

void main() {
    ge_gl_main();
    gl_Position.z = (gl_Position.z + gl_Position.w) * 0.5;
}
