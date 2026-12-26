#version 460
#extension GL_EXT_ray_query : require
layout(std140, set = 0, binding = 0) uniform PspUniforms {
    vec2 u_size;
    vec2 u_step;
    mat4 u_proj;
    mat4 u_inv;
    vec2 u_dr;
    float u_clearz;
    float u_sky;
    vec2 u_fade;
    int u_depth_snap;
    int u_snap_split;
    mat4 u_view_inv;
    vec3 u_light_w;
    int u_sun;
    int u_fmask;
    int u_frame;
    float u_len;
    float u_rt_self_len;
    float u_rt_sky_dist;
    vec3 u_rt_sky;
    int u_env_on;
};


layout(location = 0) out vec2 v_uv;
void ge_gl_main() {
    vec2 p = vec2(float((gl_VertexIndex << 1) & 2), float(gl_VertexIndex & 2));
    v_uv = p;
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}

void main() {
    ge_gl_main();
    gl_Position.z = (gl_Position.z + gl_Position.w) * 0.5;
}
