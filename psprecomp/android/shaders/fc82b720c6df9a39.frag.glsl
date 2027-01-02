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

layout(set = 1, binding = 0) uniform sampler2D u_depth;

float vz(vec2 uv) { float n = (texture(u_depth, uv).r - u_dr.x) / (u_dr.y - u_dr.x) * 2.0 - 1.0; return (u_proj[3][2] - n * u_proj[3][3]) / (n * u_proj[2][3] - u_proj[2][2]); }
vec3 vpos(vec2 uv) { float z = vz(uv), w = u_proj[2][3] * z + u_proj[3][3]; vec2 c = (uv * 2.0 - 1.0) * w; return vec3((c.x - u_proj[2][0] * z) / u_proj[0][0], (c.y - u_proj[2][1] * z) / u_proj[1][1], z); }
vec3 to_world(vec3 p) { return transpose(mat3(u_view)) * (p - u_view[3].xyz); }

layout(location = 0) in vec4 v_clip;
layout(location = 1) in vec2 v_q;
layout(location = 2) in vec4 v_col;
layout(location = 3) in vec3 v_more;
layout(location = 0) out vec4 o_c;
float h(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }
float noise(vec2 p) { vec2 i = floor(p), f = fract(p); f = f * f * (3.0 - 2.0 * f); return mix(mix(h(i), h(i + vec2(1, 0)), f.x), mix(h(i + vec2(0, 1)), h(i + vec2(1, 1)), f.x), f.y); }
void main() {
    float gap = abs(vz(v_clip.xy / v_clip.w * 0.5 + 0.5)) - abs(v_more.x), a = v_col.a;
    if (gap < 0.0) discard;
    if (u_kind == 0 || u_kind == 3) {
        vec2 s = v_q * 1.6 + v_more.z * 7.3; float f = noise(s) * 0.6 + noise(s * 2.3) * 0.3 + noise(s * 5.0) * 0.1;
        a *= (1.0 - smoothstep(0.25, 1.0, length(v_q) + 0.55 * (f - 0.5))) * clamp(gap / v_more.y, 0.0, 1.0) * clamp((abs(v_more.x) - 1.0) / 2.0, 0.0, 1.0);
        o_c = vec4(v_col.rgb * (0.75 + 0.5 * f), 1.0) * a;
    } else if (u_kind == 4) { float r = length(v_q); o_c = vec4(v_col.rgb * a * (exp(-r * r * 9.0) * 1.6 + 0.35 * max(1.0 - r, 0.0)), 0.0);   // glows: adds light
    } else if (u_kind == 5) { vec2 q = v_q / vec2(1.0, 1.0); a *= 1.0 - smoothstep(0.75, 1.0, length(q)); o_c = vec4(v_col.rgb, 1.0) * a;
    } else o_c = vec4(v_col.rgb, 1.0) * a * (u_kind == 2 ? 1.0 - smoothstep(0.4, 1.0, abs(v_q.y)) : 1.0);
}
