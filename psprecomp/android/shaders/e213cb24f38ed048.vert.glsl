#version 450
layout(std140, set = 0, binding = 0) uniform PspUniforms {
    mat4 u_proj;
    mat4 u_view;
    vec4 u_c;
    vec4 u_n;
    float u_age;
    int u_kind;
    vec2 u_dr;
};








float h1(float i, float k) { return fract(sin(i * 12.9898 + k * 78.233 + u_n.w * 3.17) * 43758.5453); }
void frame(vec3 n, out vec3 t, out vec3 b) { t = normalize(cross(n, abs(n.y) > 0.7 ? vec3(1.0, 0.0, 0.0) : vec3(0.0, 1.0, 0.0))); b = cross(n, t); }

layout(location = 0) out vec4 v_clip;
layout(location = 1) out vec2 v_q;
layout(location = 2) out vec4 v_col;
layout(location = 3) out vec3 v_more;   // more: view depth, softness, number
void ge_gl_main() {
    float i = float(gl_VertexIndex / 6); int k = gl_VertexIndex % 6; vec2 q = vec2(k == 1 || k == 2 || k == 4 ? 1.0 : -1.0, k == 2 || k == 4 || k == 5 ? 1.0 : -1.0);
    vec3 t, b, n = u_n.xyz, p; frame(n, t, b); float a = 6.2831853 * h1(i, 1.0), size; vec3 d = t * cos(a) + b * sin(a); vec2 turn = vec2(1.0, 0.0);
    if (u_kind == 0) {          // dust: rolls outwards along the surface and thins out
        float life = 1.1 + 0.9 * h1(i, 2.0), g = 1.0 - exp(-3.2 * u_age), x = clamp(u_age / life, 0.0, 1.0);
        p = u_c.xyz + d * (0.3 + (0.6 + 2.2 * h1(i, 3.0)) * g) + n * (0.12 + 0.9 * h1(i, 4.0) * g) + vec3(0.0, 0.3 * u_age, 0.0);
        size = (0.35 + 0.95 * g) * (0.7 + 0.6 * h1(i, 5.0)); float s = 0.75 + 0.25 * h1(i, 6.0);
        v_col = vec4(vec3(0.66, 0.61, 0.54) * s, 0.2 * pow(1.0 - x, 1.4) * smoothstep(0.0, 0.05, u_age)); v_more.y = 0.5;
    } else if (u_kind == 2) {   // water drops: thrown up in a crown, drawn out along their way
        vec3 v0 = vec3(0.0, 1.6 + 3.6 * h1(i, 3.0), 0.0) + d * (0.7 + 1.7 * h1(i, 4.0)); v0 *= 0.45 + 0.55 * u_c.w;
        p = u_c.xyz + d * 0.25 * u_c.w + v0 * u_age + vec3(0.0, -5.5 * u_age * u_age, 0.0); vec3 vv = mat3(u_view) * (v0 + vec3(0.0, -11.0 * u_age, 0.0));
        size = (0.018 + 0.03 * h1(i, 5.0)) * (p.y > u_c.y - 0.02 ? 1.0 : 0.0); turn = normalize(vv.xy + vec2(0.001, 0.0)); q.x *= 1.0 + 0.45 * length(vv.xy);
        v_col = vec4(vec3(0.86, 0.94, 1.0) * (0.7 + 0.3 * h1(i, 6.0)), 0.85); v_more.y = 0.0;
    } else if (u_kind == 3) {   // spray
        float life = 0.35 + 0.4 * h1(i, 2.0), x = clamp(u_age / life, 0.0, 1.0);
        p = u_c.xyz + d * (0.2 + 1.3 * h1(i, 3.0) * x) * u_c.w + vec3(0.0, (0.15 + 0.9 * h1(i, 4.0) * x * (1.6 - x)) * u_c.w, 0.0); size = (0.2 + 0.4 * x) * (0.5 + 0.5 * u_c.w);
        v_col = vec4(0.82, 0.90, 0.96, 0.3 * (1.0 - x)); v_more.y = 0.2;
    } else if (u_kind == 4 || u_kind == 5) {   // in the air all around the camera: a box that wraps, so there are always the same few
        vec3 L = u_kind == 4 ? vec3(26.0, 11.0, 26.0) : vec3(24.0, 10.0, 24.0), at = vec3(h1(i, 1.0), h1(i, 2.0), h1(i, 3.0)) * L; float s = 0.6 + 0.8 * h1(i, 4.0), w = u_age * s + 40.0 * h1(i, 5.0);
        at += u_kind == 4 ? vec3(0.9 * u_age + 0.7 * sin(w * 1.1), 1.5 * s * u_age, 0.3 * u_age + 0.7 * cos(w * 0.8)) : vec3(1.3 * u_age + 0.8 * sin(w * 1.3), -0.85 * s * u_age, 0.5 * u_age + 0.8 * cos(w * 1.0));
        vec3 r = mod(at - u_c.xyz, L) - 0.5 * L; p = u_c.xyz + r; float dist = length((u_view * vec4(p, 1.0)).xyz), edge = 1.0 - smoothstep(0.36, 0.5, max(max(abs(r.x) / L.x, abs(r.y) / L.y), abs(r.z) / L.z));
        edge *= smoothstep(2.0, 4.5, dist);    // none right in front of the camera
        if (u_kind == 4) { float fl = 0.55 + 0.45 * sin(w * 9.0 + 20.0 * h1(i, 6.0)); size = 0.05 + 0.10 * h1(i, 7.0) * h1(i, 7.0) + 0.003 * dist; v_col = vec4(mix(vec3(1.0, 0.28, 0.04), vec3(1.0, 0.72, 0.25), h1(i, 8.0)), edge * fl); }
        else { float r2 = w * 2.1; size = 0.085 + 0.06 * h1(i, 7.0); turn = vec2(cos(r2), sin(r2)); q.y *= 0.18 + 0.5 * abs(sin(w * 2.7)); float g = h1(i, 8.0); v_col = vec4(g < 0.45 ? vec3(0.95, 0.74, 0.80) : g < 0.75 ? vec3(0.98, 0.93, 0.90) : vec3(0.62, 0.70, 0.30), edge); v_col.rgb *= 0.72 + 0.28 * sin(w * 2.7); }
        v_more.y = 0.0;
    } else {                    // chips: thrown off, tumbling, gone after a second
        float x = clamp(u_age / (0.7 + 0.5 * h1(i, 2.0)), 0.0, 1.0);
        p = u_c.xyz + n * 0.1 + (n * (2.0 + 4.5 * h1(i, 3.0)) + d * (0.8 + 3.2 * h1(i, 4.0))) * u_age + vec3(0.0, 1.5 * u_age - 6.5 * u_age * u_age, 0.0);
        size = (0.02 + 0.055 * h1(i, 5.0)) * (x < 1.0 ? 1.0 : 0.0); float r = u_age * (6.0 + 14.0 * h1(i, 7.0)); turn = vec2(cos(r), sin(r)); q.y *= 0.65;
        v_col = vec4(vec3(0.42, 0.39, 0.35) * (0.6 + 0.8 * h1(i, 6.0)), 1.0 - x * x); v_more.y = 0.0;
    }
    vec2 q0 = u_kind == 5 ? vec2(k == 1 || k == 2 || k == 4 ? 1.0 : -1.0, k == 2 || k == 4 || k == 5 ? 1.0 : -1.0) : q;
    vec4 v = u_view * vec4(p, 1.0); v.xy += vec2(q.x * turn.x - q.y * turn.y, q.x * turn.y + q.y * turn.x) * size;
    v_col.a *= u_c.w; v_q = q0; v_more.x = v.z; v_more.z = i; v_clip = u_proj * v; gl_Position = v_clip;
}

void main() {
    ge_gl_main();
    gl_Position.z = (gl_Position.z + gl_Position.w) * 0.5;
}
