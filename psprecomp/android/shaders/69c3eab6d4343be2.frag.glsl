#version 450
layout(std140, set = 0, binding = 0) uniform PspUniforms {
    vec4 u_fov;
    vec4 u_turn;
    vec4 u_eye;
    vec4 u_p[4];
};


layout(location = 0) in vec3 v_dir;


layout(location = 0) out vec4 o_color;
float hash(vec2 p) { p = fract(p * vec2(0.1031, 0.1130)); p += dot(p, p.yx + 33.33); return fract((p.x + p.y) * p.x); }
float noise(vec2 p) {
    vec2 i = floor(p), f = fract(p); f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash(i), hash(i + vec2(1.0, 0.0)), f.x), mix(hash(i + vec2(0.0, 1.0)), hash(i + vec2(1.0, 1.0)), f.x), f.y);
}
const vec3 kHorizon = vec3(0.80, 0.84, 0.90);
vec3 sky(vec3 d, float detail) {
    float up = max(d.y, 0.0);
    vec3 c = mix(kHorizon, vec3(0.27, 0.39, 0.66), pow(up, 0.6));
    vec2 q = d.xz / (up + 0.22) * 1.3 + vec2(u_p[0].x * 0.012, 0.0);
    float cloud = noise(q) * 0.55 + (detail > 0.5 ? noise(q * 2.3 + 7.0) * 0.28 + noise(q * 5.1 + 3.0) * 0.17 : 0.22);
    c = mix(c, vec3(0.90, 0.92, 0.96), smoothstep(0.45, 0.85, cloud) * 0.55 * smoothstep(0.02, 0.25, up));
    float ahead = max(dot(d, normalize(vec3(0.0, 0.10, -1.0))), 0.0);
    float flash = u_p[0].y < 0.0 ? 0.0 : exp(-u_p[0].y * 1.1);
    c += vec3(0.15, 0.13, 0.08) * (pow(ahead, 5.0) + flash * pow(ahead, 2.0));   // light behind the logo, brighter for a moment when the figures come
    return c;
}
float rings(vec2 p, float t) { float r = length(p), at = t * 1.5; return t < 0.0 ? 0.0 : sin((r - at) * 7.0) * exp(-abs(r - at) * 1.6) * exp(-t * 0.28); }
void main() {
    vec3 d = normalize(v_dir), c;
    if (d.y >= 0.0) c = sky(d, 1.0);
    else {
        float high = max(u_eye.y - u_p[0].z, 0.25), t = high / max(-d.y, 0.002), time = u_p[0].x;
        vec2 p = u_eye.xz + d.xz * t;
        float near = exp(-t * 0.09);
        vec2 n = vec2(noise(p * 1.7 + vec2(time * 0.22, time * 0.13)) - 0.5, noise(p * 1.9 - vec2(time * 0.17, time * 0.2) + 19.0) - 0.5) * 0.16;
        float r = rings(p - vec2(-2.4, -6.8), u_p[0].y) + rings(p - vec2(3.0, -8.2), u_p[0].y - 0.35) + 0.6 * rings(p - vec2(0.0, -3.2), mod(time, 9.0));
        n += normalize(p - vec2(0.0, -6.0) + vec2(0.001)) * r * 0.10;
        n *= near;
        vec3 m = reflect(d, normalize(vec3(n.x, 1.0, n.y))); m.y = abs(m.y);
        float clear = pow(1.0 - min(-d.y, 1.0), 2.5);
        c = mix(vec3(0.34, 0.46, 0.63), sky(m, 0.0), 0.35 + 0.65 * clear);
        c += vec3(0.10) * max(r, 0.0) * near;
        c = mix(kHorizon, c, exp(-t * 0.035));
    }
    o_color = vec4(clamp(c + vec3((hash(gl_FragCoord.xy) - 0.5) / 160.0), 0.0, 1.0) * u_eye.w, 1.0);
}
