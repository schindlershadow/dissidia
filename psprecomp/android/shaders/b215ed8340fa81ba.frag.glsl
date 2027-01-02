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
    vec4 u_dz;
    vec4 u_pz;
};


layout(set = 1, binding = 0) uniform sampler2D u_depth;


float eye_z(float d) { float n = (d - u_dz.x) / (u_dz.y - u_dz.x) * 2.0 - 1.0; return (u_pz.y - n * u_pz.w) / (n * u_pz.z - u_pz.x); }
float gap() { return u_dz.z < 0.5 ? 100.0 : abs(eye_z(texelFetch(u_depth, ivec2(gl_FragCoord.xy), 0).r)) - abs(eye_z(gl_FragCoord.z)); }

float h2(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }
float noise(vec2 p) { vec2 i = floor(p), f = fract(p); f = f * f * (3.0 - 2.0 * f); return mix(mix(h2(i), h2(i + vec2(1, 0)), f.x), mix(h2(i + vec2(0, 1)), h2(i + vec2(1, 1)), f.x), f.y); }

layout(location = 0) in vec3 v_q;
layout(location = 1) in vec4 v_col;
layout(location = 0) out vec4 o_c;
void main() {
    vec2 s = v_q.xy * 1.6 + v_q.z * 7.3; float f = noise(s) * 0.62 + noise(s * 2.3) * 0.38;
    float a = v_col.a * (1.0 - smoothstep(0.2, 1.0, length(v_q.xy) + 0.55 * (f - 0.5))) * clamp(gap() * 2.0, 0.0, 1.0);
    o_c = vec4(v_col.rgb * (0.75 + 0.5 * f), 1.0) * a;
}
