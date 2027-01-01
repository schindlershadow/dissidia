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








float h1(float i, float k) { return fract(sin(i * 12.9898 + k * 78.233 + u_n.w * 3.17) * 43758.5453); }
void frame(vec3 n, out vec3 t, out vec3 b) { t = normalize(cross(n, abs(n.y) > 0.7 ? vec3(1.0, 0.0, 0.0) : vec3(0.0, 1.0, 0.0))); b = cross(n, t); }
vec2 corner(int k) { return vec2(k == 1 || k == 2 || k == 4 ? 1.0 : -1.0, k == 2 || k == 4 || k == 5 ? 1.0 : -1.0); }

float wind_gust(float x, float z, float t) { float s = x * 0.87f + z * 0.49f, c = z * 0.87f - x * 0.49f; float a = 0.5f + 0.5f * sin(0.45f * s - 2.0f * t + 0.8f * sin(0.21f * c + 0.25f * t)); float b = 0.5f + 0.5f * sin(0.13f * s + 0.17f * c - 0.55f * t); return a * a * (0.45f + 0.55f * b); }
float wind_rustle(float x, float z, float t, float phase) { return 0.6f * sin(3.1f * t + phase + 0.5f * x) + 0.4f * sin(4.3f * t + 1.7f * phase + 0.6f * z); }
const vec2 WIND = vec2(0.87f, 0.49f);
float gust(vec3 p, float t) { return 0.8 * (wind_gust(p.x, p.z, t) - 0.35); }








layout(location = 0) out vec3 v_q;
layout(location = 1) out vec4 v_col;
void ge_main() {
    int bead = u_shape == 9 ? gl_VertexIndex / 6 % 8 : 0; float i = float(u_shape == 9 ? gl_VertexIndex / 48 : gl_VertexIndex / 6), k = float(bead); vec2 q = corner(gl_VertexIndex % 6);
    float s = 0.6 + 0.8 * h1(i, 4.0), w0 = 40.0 * h1(i, 5.0), t = u_age - k * 0.09, w = t * s + w0; vec3 L = u_n.xyz;
    vec3 way = u_move.xyz * s, at = vec3(h1(i, 1.0), h1(i, 2.0), h1(i, 3.0)) * L + way * t + u_move.w * vec3(sin(w * 1.1), 0.6 * sin(w * 0.73 + 1.0), cos(w * 0.8));
    way += u_move.w * s * vec3(1.1 * cos(w * 1.1), 0.44 * cos(w * 0.73 + 1.0), -0.8 * sin(w * 0.8));
    vec3 carried = vec3(WIND.x, 0.0, WIND.y) * u_band.z * s; at += carried * t; way += carried;
    vec3 r = mod(at - u_c.xyz, L) - 0.5 * L, p = u_c.xyz + r; p += carried * gust(p, t);
    vec3 v = (u_view * vec4(p, 1.0)).xyz; float dist = length(v);
    float a = u_band.w * (1.0 - smoothstep(0.36, 0.5, max(max(abs(r.x) / L.x, abs(r.y) / L.y), abs(r.z) / L.z))) * smoothstep(1.8, 4.5, dist);   // none in front of the lens
    if (u_band.y > u_band.x) a *= smoothstep(u_band.x, u_band.x + 0.3, p.y) * (1.0 - smoothstep(mix(u_band.x, u_band.y, 0.4), u_band.y, p.y));
    for (int j = 0; j < 4; j++) if (u_who[j].w > 0.0) {   // and little in front of a fighter
        vec3 d = u_who[j].xyz - u_from.xyz; float along = clamp(dot(p - u_from.xyz, d) / dot(d, d), 0.0, 1.0); a *= mix(1.0, 0.25 + 0.75 * smoothstep(0.5, 1.5, length(p - u_from.xyz - along * d)), along < 1.0 ? 1.0 : 0.0);
    }
    a *= mix(1.0, pow(0.5 + 0.5 * sin(w * u_size.w), 1.0 + 14.0 * u_size.z) * (1.0 + u_size.z), min(1.0, u_size.z * 2.0));
    float size = mix(u_size.x, u_size.y, h1(i, 7.0) * h1(i, 7.0)), least = 0.0016 * dist; if (size < least) { a *= size / least; size = least; }
    vec3 col = mix(u_tint.rgb, u_b.rgb, h1(i, 8.0)); vec2 turn = vec2(1.0, 0.0);
    if (u_shape == 3 || u_shape == 4 || u_shape == 10) {   // drawn out along its way
        vec3 go = mat3(u_view) * way; float len = length(go.xy), far = clamp(len / max(length(go), 0.001), 0.4, 1.0); if (len > 0.001) turn = go.xy / len;
        q.x *= (u_shape == 3 ? 4.0 : u_shape == 4 ? 2.4 : 7.0) * far;
    } else if (u_shape >= 5 && u_shape <= 8) {             // turns and tumbles
        float r2 = w * (u_shape == 8 ? 0.6 : 1.9), flip = cos(w * 2.7); turn = vec2(cos(r2), sin(r2)); if (u_shape != 8) { q.y *= 0.2 + 0.8 * abs(flip); col *= 0.80 + 0.20 * flip; }
    } else if (u_shape == 9) { size *= 1.0 - 0.09 * k; a *= bead == 0 ? 1.0 : 0.34 * (1.0 - k / 8.0); }
    if (a < 0.003) size = 0.0;
    q *= size; v.xy += vec2(q.x * turn.x - q.y * turn.y, q.x * turn.y + q.y * turn.x);
    v_q = vec3(corner(gl_VertexIndex % 6), i + 0.5); v_col = vec4(col, a); gl_Position = u_proj * vec4(v, 1.0);
}

#ifdef PSP_FX


layout(location = 2) flat out vec3 v_eyepos;
#endif




void ge_gl_main() { ge_main(); vec4 p = gl_Position; if (u_eye_scene > 0.5) p.z = 1.0;
#ifdef PSP_FX
v_eyepos = gl_InstanceIndex == 0 ? u_eyepos0 : u_eyepos1;
#endif
p = (gl_InstanceIndex == 0 ? u_eye : u_eye1) * p; gl_Position = p; gl_ClipDistance[0] = u_eye_clip > 0.5 ? (gl_InstanceIndex == 0 ? -p.x : p.x) : 1.0; }

void main() {
    ge_gl_main();
    gl_Position.z = (gl_Position.z + gl_Position.w) * 0.5;
}
