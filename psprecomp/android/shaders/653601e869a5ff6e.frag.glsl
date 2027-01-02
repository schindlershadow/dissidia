#version 450
layout(std140, set = 0, binding = 0) uniform PspUniforms {
    mat4 u_proj;
    mat4 u_view;
    vec4 u_c;
    vec4 u_n;
    vec4 u_tint;
    float u_age;
    vec4 u_b;
    vec4 u_move;
    vec4 u_size;
    vec4 u_band;
    vec4 u_who[4];
    vec4 u_from;
    int u_shape;
    vec3 u_eyepos0;
    vec3 u_eyepos1;
    mat4 u_eye;
    mat4 u_eye1;
    float u_eye_scene;
    float u_eye_clip;
};


float h2(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }
float noise(vec2 p) { vec2 i = floor(p), f = fract(p); f = f * f * (3.0 - 2.0 * f); return mix(mix(h2(i), h2(i + vec2(1, 0)), f.x), mix(h2(i + vec2(0, 1)), h2(i + vec2(1, 1)), f.x), f.y); }

layout(location = 0) in vec3 v_q;
layout(location = 1) in vec4 v_col;


layout(location = 0) out vec4 o_c;
void main() {
    vec2 q = v_q.xy; float r = length(q), i = floor(v_q.z), m; vec3 c = v_col.rgb;
    if (u_shape == 0) m = 1.0 - smoothstep(0.1, 1.0, r);
    else if (u_shape == 1 || u_shape == 9) { m = exp(-r * r * 9.0) + 0.22 * max(1.0 - r, 0.0); c = mix(c, vec3(1.0), 0.6 * exp(-r * r * 40.0)); }
    else if (u_shape == 2) m = (exp(-r * r * 40.0) + 0.7 * exp(-abs(q.y) * 22.0) * max(1.0 - abs(q.x), 0.0) + 0.7 * exp(-abs(q.x) * 22.0) * max(1.0 - abs(q.y), 0.0)) * max(1.0 - r, 0.0);
    else if (u_shape == 3) { float y = q.y - 0.5 * sin(q.x * 2.4 + i * 2.3) * (0.4 + 0.6 * q.x * 0.5 + 0.3), e = 1.0 - q.x * q.x; m = (0.75 * exp(-y * y * 40.0) + 0.35 * exp(-y * y * 9.0)) * e * (1.0 - smoothstep(0.8, 1.0, abs(q.y))); }
    else if (u_shape == 4) { vec2 s = q * vec2(1.9, 1.1) + i * 7.3; float f = noise(s) * 0.6 + noise(s * 2.4) * 0.4; m = (1.0 - smoothstep(0.1, 1.0, r + 0.7 * (f - 0.5))) * (0.5 + f); }
    else if (u_shape == 5) {   // pointed at both ends, a darker rib
        float wide = 0.44 * pow(max(1.0 - q.x * q.x, 0.0), 0.75) * (1.0 - 0.25 * q.x), aa = fwidth(q.y) + 0.02; m = 1.0 - smoothstep(wide - aa, wide + aa, abs(q.y)); c *= 0.78 + 0.22 * smoothstep(0.02, 0.10, abs(q.y)) - 0.15 * q.y;
    } else if (u_shape == 6) { // round, narrow at the stalk, a notch at the tip
        float x = q.x * 0.5 + 0.5, wide = 0.62 * sqrt(max(x, 0.0)) * sqrt(max(1.0 - pow(x, 5.0), 0.0)), aa = fwidth(q.y) + 0.02; m = (1.0 - smoothstep(wide - aa, wide + aa, abs(q.y))) * smoothstep(0.0, 0.12, (0.86 - q.x) + abs(q.y) * 0.6); c *= 0.82 + 0.18 * x;
    } else if (u_shape == 7) { vec2 e = fwidth(q) + 0.02, b = 1.0 - smoothstep(vec2(0.9, 0.55) - e, vec2(0.9, 0.55) + e, abs(q)); m = b.x * b.y; }
    else if (u_shape == 8) {   // a seed on its stalk under a tuft
        float tuft = max(1.0 - length(q - vec2(0.35, 0.0)) / 0.62, 0.0), an = atan(q.y, q.x + 0.25); m = 0.55 * tuft * (0.55 + 0.45 * cos(an * 16.0)) + 0.8 * exp(-abs(q.y) * 26.0) * step(-0.8, q.x) * step(q.x, 0.2) + exp(-dot(q - vec2(-0.75, 0.0), q - vec2(-0.75, 0.0)) * 160.0);
    } else m = exp(-q.y * q.y * 14.0) * max(1.0 - abs(q.x), 0.0);
    float a = clamp(m, 0.0, 1.0) * v_col.a; o_c = vec4(c * a, a * (1.0 - u_b.w));
}
