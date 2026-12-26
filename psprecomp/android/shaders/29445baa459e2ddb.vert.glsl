#version 450
layout(std140, set = 0, binding = 0) uniform PspUniforms {
    mat4 u_m;
    vec4 u_at;
    vec4 u_x;
    vec4 u_y;
    vec4 u_uv;
    vec4 u_light;
};







layout(location = 0) out vec2 v_uv;
void ge_gl_main() {
    vec2 c = vec2(float(gl_VertexIndex & 1), float(gl_VertexIndex >> 1));
    v_uv = u_uv.xy + c * u_uv.zw;
    vec4 p = u_m * vec4(u_at.xyz + (c.x * 2.0 - 1.0) * u_x.xyz + (c.y * 2.0 - 1.0) * u_y.xyz, 1.0);
    gl_Position = vec4(p.xy, 0.0, p.w);
}

void main() {
    ge_gl_main();
    gl_Position.z = (gl_Position.z + gl_Position.w) * 0.5;
}
