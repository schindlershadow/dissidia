#version 450
layout(std140, set = 0, binding = 0) uniform PspUniforms {
    vec4 u_size;
    vec4 u_pose;
    float u_zoom;
};




layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 o_col;
layout(set = 1, binding = 0) uniform sampler2D u_tex;



float hash(vec2 p) { p = fract(p * vec2(123.34, 456.21)); p += dot(p, p + 45.32); return fract(p.x * p.y); }
float motes(vec2 p, float scale, float speed, float seed) {
    vec2 q = p * scale + vec2(sin(u_size.z * 0.21 + seed) * 0.35, u_size.z * speed);
    vec2 c = floor(q) + vec2(seed * 17.0, 0.0);
    vec2 f = fract(q) - 0.5;
    float r = hash(c);
    vec2 o = (vec2(hash(c + 3.1), hash(c + 7.7)) - 0.5) * 0.6;
    float size = mix(0.03, 0.09, hash(c + 1.7));
    float twinkle = 0.6 + 0.4 * sin(u_size.z * (0.6 + r) + r * 6.28);
    return step(0.45, r) * twinkle * (1.0 - smoothstep(0.0, size, length(f - o)));
}
void main() {
    vec2 size = u_size.xy;
    float s = u_size.w;
    vec2 mid = vec2(size.x * 0.5, size.y * 0.5 - 0.04 * s);
    vec2 px = (v_uv * size - mid) / u_zoom + mid;
    vec4 t = texture(u_tex, px / size);
    vec2 p = (px - mid) / s;
    vec3 col = t.rgb;
    col += vec3(0.05, 0.09, 0.20) * u_pose.y * exp(-dot(p, p) * 7.0) * (1.0 - t.a);
    float m = motes(p, 5.0, 0.10, 0.0) * 0.50 + motes(p, 9.0, 0.06, 1.0) * 0.28;
    col += vec3(0.55, 0.70, 1.00) * m * u_pose.x * (1.0 - t.a);
    if (u_pose.z >= 0.0) {
        float d = (p.x + p.y * 0.45 - mix(-0.35, 0.35, u_pose.z)) / 0.045;
        col += vec3(0.90, 0.95, 1.00) * exp(-d * d) * 0.38 * sin(3.14159 * u_pose.z) * t.a;
    }
    float line_y = size.y * 0.5 + 0.256 * s;
    float lx = (px.x - size.x * 0.5) / (0.11 * s);
    float thick = max(1.0, 0.0022 * s) * 0.5;
    float ln = (1.0 - smoothstep(thick, thick + 1.0, abs(px.y - line_y))) * smoothstep(0.0, 0.25, 1.0 - abs(lx));
    float hl = (lx - fract(u_size.z * 0.45) * 3.0 + 1.5) / 0.28;
    col += vec3(0.55, 0.68, 0.95) * ln * (0.16 + 0.75 * exp(-hl * hl)) * u_pose.x;
    col += (hash(v_uv * size) - 0.5) / 255.0;
    o_col = vec4(col, u_pose.w);
}
