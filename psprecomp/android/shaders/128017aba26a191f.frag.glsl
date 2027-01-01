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


float h2(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }
float noise(vec2 p) { vec2 i = floor(p), f = fract(p); f = f * f * (3.0 - 2.0 * f); return mix(mix(h2(i), h2(i + vec2(1, 0)), f.x), mix(h2(i + vec2(0, 1)), h2(i + vec2(1, 1)), f.x), f.y); }

layout(location = 0) in vec3 v_p;




layout(location = 0) out vec4 o_c;
void main() {
    vec2 q = v_p.xz - u_c.xz; float r = length(q), size = u_n.x; vec2 d = q / max(r, 0.01);
    if (r > size) discard;
    float wob = u_n.z > 0.0 ? (noise(d * 2.7 + u_n.w) - 0.5) * u_n.z : 0.0;
    float R = size * 0.88 * (1.0 - exp(-1.5 * u_age)) * (1.0 + 0.12 * wob), w = 0.14 + 0.15 * u_age, x = (r - R) / w;
    float env = exp(-x * x * (x > 0.0 ? 1.6 : 0.16)), px = fwidth(r) / w;
    float s = cos(x * (2.4 - 0.12 * min(x, 0.0))) * env * smoothstep(0.02, 0.25, r) * (1.0 - smoothstep(size * 0.8, size, r)) * (1.0 - smoothstep(0.6, 2.0, px));
    vec2 e = normalize(u_tint.xyz - v_p).xz;
    float lit = s * (0.45 + 0.35 * dot(d, vec2(0.6, 0.8)) - 0.45 * dot(d, e)), up = clamp(lit, 0.0, 1.0), dn = clamp(-lit, 0.0, 1.0) * 0.8;
    vec3 c = vec3(0.80, 0.92, 1.0) * up + vec3(0.02, 0.05, 0.09) * dn; float a = max(up, dn);
    if (u_n.y > 0.0) {
        float f = noise(v_p.xz * 5.0 + u_n.w) * 0.6 + noise(v_p.xz * 13.0 - u_n.w) * 0.4, band = smoothstep(-5.0, -0.5, x) * (1.0 - smoothstep(0.0, 1.2, x));
        f = smoothstep(0.42 + 0.35 * u_age, 0.75 + 0.35 * u_age, f) * band * u_n.y; c = mix(c, vec3(0.90, 0.96, 1.0), f); a = max(a, f);
    }
    o_c = vec4(c, a) * u_c.w;
}
