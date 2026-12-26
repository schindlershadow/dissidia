// GLSL shared by the scene effects (psp_screenfx.cpp) and the test that compiles them (tests/test_vk_glsl.cpp).
#pragma once
#include <string>

const char* const k_vs = R"GLSL(
out vec2 v_uv;
void main() {
    vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));
    v_uv = p;
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
)GLSL";

// Shared by the passes.
const char* const k_common = R"GLSL(
in vec2 v_uv;
uniform sampler2D u_depth;
uniform vec2 u_size;        // full-resolution size of the depth texture
uniform vec2 u_step;        // one texel of the pass being drawn, in uv (the neighbours for normals / blur)
uniform mat4 u_proj;
uniform mat4 u_inv;
uniform vec2 u_dr;          // glDepthRange near, far
uniform float u_clearz;     // the cleared (background) depth
uniform float u_sky;        // depth_t above which a pixel is the sky dome / background
uniform vec2 u_fade;        // view distance where the effects start to fade out / are gone (the 16-bit depth is too coarse far away)

uniform int u_depth_snap;    // 0 = the old unsnapped read (PSPRECOMP_FX_DEPTH_SNAP=0, for comparison)
// The depth at uv, from one definite full-resolution texel. The passes run at half resolution, where a pixel's centre lies exactly on
// the border between two depth texels: nearest sampling then picks either one depending on the GPU's rounding (Adreno / Turnip did
// not do it consistently), so the normals rebuilt from neighbouring depths jumped in bands along pixel columns and depth contours,
// and AO and the ray-traced shadow's facing term drew evenly spaced lines on walls (RP6, render scale 2). The quarter-texel pull-back
// makes every read land inside a texel.
// The position is rebuilt at the same texel centre the depth came from (vpos): a depth from one place and a screen position from another
// put a point off its surface by up to half a texel's depth change, which is large on a floor seen at a low angle (lines across floors).
uniform int u_snap_split;   // debug PSPRECOMP_FX_SNAP_SPLIT=1
vec2 snap_uv(vec2 uv) { return u_depth_snap == 0 ? uv : (floor(uv * u_size - 0.25) + 0.5) / u_size; }
float wd_at(vec2 uv) { return texture(u_depth, snap_uv(uv)).r; }
float depth_t(float wd) { return (wd - u_dr.x) / (u_dr.y - u_dr.x); }   // 0 at the near plane, 1 at the far plane
uniform vec4 u_edge;        // a headset's lens: tangents at the picture's edges (ScreenFxScene::edge), all 0 on a flat screen
// Towards the edge of a lens nobody looks for these effects: gone from 50 degrees off its middle, where the passes then do nothing.
float lens_fade() { return u_edge.x == u_edge.z ? 1.0 : 1.0 - smoothstep(0.84, 1.19, length(mix(u_edge.xy, u_edge.zw, v_uv))); }
bool off_lens() { return lens_fade() <= 0.0; }
bool is_far(float wd) { return abs(wd - u_clearz) < 3.0 / 65535.0 || depth_t(wd) > u_sky; }
vec3 vpos(vec2 uv, float wd) {
    float z = depth_t(wd) * 2.0 - 1.0;
    vec2 ps = (u_snap_split != 0 && v_uv.x < 0.5) ? uv : snap_uv(uv);   // debug split: the left half rebuilds at the unsnapped point
    vec4 p = u_inv * vec4(ps * 2.0 - 1.0, z, 1.0);
    return p.xyz / p.w;
}
vec3 vpos(vec2 uv) { return vpos(uv, wd_at(uv)); }
// View-space z straight from the projection (no matrix product): used where only the depth along the view axis matters.
float vz(float wd) {
    float ndc = depth_t(wd) * 2.0 - 1.0;
    return (u_proj[3][2] - ndc * u_proj[3][3]) / (ndc * u_proj[2][3] - u_proj[2][2]);
}
float dist_fade(float lp) { return 1.0 - smoothstep(u_fade.x, u_fade.y, lp); }
// Surface normal from the depth neighbours (the side with the smaller jump on each axis), facing the camera.
vec3 normal_at(vec2 uv, vec3 P) {
    vec2 px = u_step;
    vec3 a = vpos(uv + vec2(px.x, 0.0)), b = vpos(uv - vec2(px.x, 0.0));
    vec3 c = vpos(uv + vec2(0.0, px.y)), d = vpos(uv - vec2(0.0, px.y));
    vec3 dx = abs(length(a) - length(P)) < abs(length(b) - length(P)) ? a - P : P - b;
    vec3 dy = abs(length(c) - length(P)) < abs(length(d) - length(P)) ? c - P : P - d;
    vec3 n = normalize(cross(dx, dy));
    if (dot(n, P) > 0.0) n = -n;      // the camera is at the origin
    return n;
}
float ign(vec2 p) { return fract(52.9829189 * fract(dot(p, vec2(0.06711056, 0.00583715)))); }
)GLSL";

// The stage's sky as seen so far (k_fs_env fills it), by world direction. Needs `uniform sampler2D u_env`.
const char* const k_sky_map = R"GLSL(uniform int u_env_on;
// The sky seen in world direction d. A direction never on screen yet (overhead, behind the camera) falls back to the same
// bearing nearer the horizon, which the camera sees most. rgb is the colour, a how sure (0: not seen at all).
vec4 sky_map(vec3 d) {
    if (u_env_on == 0) return vec4(0.0);
    float az = atan(d.z, d.x);
    float el = asin(clamp(d.y, -1.0, 1.0));
    vec3 acc = vec3(0.0);
    float aa = 0.0;
    for (int i = 0; i < 4; ++i) {
        float e = el * (1.0 - float(i) / 3.0 * 0.85);
        vec4 s = texture(u_env, vec2(az / 6.2831853 + 0.5, e / 3.14159265 + 0.5));
        if (s.a > 0.02) {
            float c = min(1.0, s.a * 1.5) * (1.0 - aa);
            acc += s.rgb / s.a * c;
            aa += c;
        }
        if (aa > 0.95) break;
    }
    return aa > 0.0 ? vec4(acc / aa, aa) : vec4(0.0);
}
)GLSL";

// ---- Path-traced light trial (PSPRECOMP_RT_GI=1): one bounce of indirect light, averaged over frames ----
// Trace (half resolution): rgb = the light one random ray per pixel finds, a = the pixel's distance (0 = sky, no light).
const char* const k_fs_gi = R"GLSL(
layout(location = 0) out vec4 o_gi;
uniform accelerationStructureEXT u_tlas;
uniform sampler2D u_color;   // half-resolution scene, alpha = the fighter mask
uniform sampler2D u_env;
uniform mat4 u_view_inv;
uniform vec3 u_light_w;
uniform int u_sun;
uniform int u_fmask;
uniform int u_frame;
uniform float u_len;         // ray length, world units
uniform float u_rt_self_len;
uniform float u_rt_sky_dist;
uniform vec3 u_rt_sky;
//@SKY_MAP
bool fighter_at(vec2 uv) { float b = texture(u_color, uv).a * 255.0; return (b > 0.5 && b < 1.5) || (b > 31.5 && mod(floor(b + 0.5), 4.0) == 3.0); }
void main() {
    float wd = wd_at(v_uv);
    o_gi = vec4(0.0);
    if (is_far(wd)) return;
    vec3 P = vpos(v_uv, wd);
    float lp = length(P);
    vec3 n = normal_at(v_uv, P);
    float r1 = fract(ign(gl_FragCoord.xy) + float(u_frame) * 0.61803399);
    float r2 = fract(ign(gl_FragCoord.yx + vec2(47.0, 113.0)) + float(u_frame) * 0.75487767);
    float r3 = fract(ign(gl_FragCoord.xy + vec2(91.0, 29.0)) + float(u_frame) * 0.56984029);
    float z = r1 * 2.0 - 1.0, s = sqrt(max(1.0 - z * z, 0.0));
    vec3 R = normalize(n * 1.001 + vec3(cos(r2 * 6.2831853) * s, sin(r2 * 6.2831853) * s, z));   // cosine-weighted
    vec3 O = P + n * (0.01 + 0.004 * lp);
    vec3 Ow = (u_view_inv * vec4(O, 1.0)).xyz, Rw = normalize((u_view_inv * vec4(R, 0.0)).xyz);
    bool self_f = u_fmask != 0 && fighter_at(v_uv);
    vec3 col = vec3(0.0);
    bool found = false;
    float tmin = 0.0;
    for (int pass = 0; pass < 4; ++pass) {
        rayQueryEXT rq;
        rayQueryInitializeEXT(rq, u_tlas, gl_RayFlagsOpaqueEXT, 0x1, Ow, tmin, Rw, u_len);
        while (rayQueryProceedEXT(rq)) {}
        if (rayQueryGetIntersectionTypeEXT(rq, true) == gl_RayQueryCommittedIntersectionNoneEXT) break;
        float t = rayQueryGetIntersectionTEXT(rq, true);
        uint pc = rt_tri_col[rayQueryGetIntersectionInstanceCustomIndexEXT(rq, true) + rayQueryGetIntersectionPrimitiveIndexEXT(rq, true)];
        tmin = t + 0.05;
        if (self_f && (pc & 0x01000000u) != 0u && t < u_rt_self_len) continue;   // a fighter's own body
        vec3 H = O + R * t;
        float lh = length(H);
        if (lh >= u_rt_sky_dist) break;                                         // the sky dome
        vec4 ch = u_proj * vec4(H, 1.0);
        if (ch.w > 1e-5) {
            vec2 uvh = ch.xy / ch.w * 0.5 + 0.5;
            if (uvh.x > 0.0 && uvh.x < 1.0 && uvh.y > 0.0 && uvh.y < 1.0) {
                float wdh = wd_at(uvh);
                float ls = is_far(wdh) ? 1e9 : length(vpos(uvh, wdh));
                if (abs(ls - lh) < 0.03 * lh + 0.05) { col = texture(u_color, uvh).rgb; found = true; break; }   // visible: the shaded colour
                if (ls > lh * 1.04 + 0.3) continue;                             // the picture shows what is behind: a see-through texel
            }
        }
        if (r3 > float(pc >> 24) / 255.0) { r3 = (r3 - float(pc >> 24) / 255.0) / max(1.0 - float(pc >> 24) / 255.0, 1e-3); continue; }   // a cut-out card lets its uncovered share of the rays through
        float sun = 1.0;
        if (u_sun != 0) {
            rayQueryEXT rs;
            rayQueryInitializeEXT(rs, u_tlas, gl_RayFlagsTerminateOnFirstHitEXT | gl_RayFlagsOpaqueEXT, 0x1, Ow + Rw * (t - 0.05), 0.0, u_light_w, 40.0);
            while (rayQueryProceedEXT(rs)) {}
            if (rayQueryGetIntersectionTypeEXT(rs, true) != gl_RayQueryCommittedIntersectionNoneEXT) sun = 0.0;
        }
        col = vec3(float(pc & 255u), float((pc >> 8) & 255u), float((pc >> 16) & 255u)) / 255.0 * (0.3 + 0.7 * sun);
        found = true;
        break;
    }
    if (!found) { vec4 sm = sky_map(Rw); col = mix(u_rt_sky, sm.rgb, sm.a); }
    o_gi = vec4(min(col, vec3(4.0)), lp);
}
)GLSL";
inline std::string rt_gi_source() {
    std::string s = k_fs_gi;
    const std::string m = "//@SKY_MAP\n";
    return s.replace(s.find(m), m.size(), k_sky_map);
}
// Average with the last frames, where the same point was on screen then at the distance it should have had.
const char* const k_fs_gi_temporal = R"GLSL(
layout(location = 0) out vec4 o_gi;
uniform sampler2D u_cur;
uniform sampler2D u_hist;
uniform mat4 u_to_prev;      // view space -> last frame's view space
uniform mat4 u_prev_proj;
uniform float u_keep;        // share of the history (0 = drop it)
void main() {
    vec4 c = texture(u_cur, v_uv);
    o_gi = c;
    if (c.a <= 0.0 || u_keep <= 0.0) return;
    vec3 Q = (u_to_prev * vec4(vpos(v_uv), 1.0)).xyz;
    vec4 cl = u_prev_proj * vec4(Q, 1.0);
    if (cl.w <= 1e-5) return;
    vec2 uv = cl.xy / cl.w * 0.5 + 0.5;
    if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0) return;
    vec4 h = texture(u_hist, uv);
    if (abs(h.a - length(Q)) < 0.05 * length(Q)) o_gi.rgb = mix(c.rgb, h.rgb, u_keep);
}
)GLSL";
const char* const k_fs_gi_blur = R"GLSL(
layout(location = 0) out vec4 o_gi;
uniform sampler2D u_gi;
uniform vec2 u_dir;
void main() {
    vec4 c = texture(u_gi, v_uv);
    o_gi = c;
    if (c.a <= 0.0) return;
    vec3 acc = c.rgb * 0.375;
    float ws = 0.375;
    for (int i = -2; i <= 2; ++i) {
        if (i == 0) continue;
        vec4 s = texture(u_gi, v_uv + u_dir * float(i));
        float w = (abs(i) == 1 ? 0.25 : 0.0625) * (abs(s.a - c.a) < 0.04 * c.a ? 1.0 : 0.0);
        acc += s.rgb * w;
        ws += w;
    }
    o_gi.rgb = acc / ws;
}
)GLSL";
// The picture's average light, one texel, blended in slowly (u_w): a stage's overall light is painted into it already, only what differs from the average counts.
const char* const k_fs_gi_mean = R"GLSL(
layout(location = 0) out vec4 o_mean;
uniform sampler2D u_gi;
uniform float u_w;
void main() {
    vec4 acc = vec4(0.0);
    for (int y = 0; y < 9; ++y) for (int x = 0; x < 16; ++x) {
        vec4 s = texture(u_gi, (vec2(float(x), float(y)) + 0.5) / vec2(16.0, 9.0));
        if (s.a > 0.0) acc += vec4(s.rgb, 1.0);
    }
    if (acc.a < 1.0) discard;
    o_mean = vec4(acc.rgb / acc.a, u_w);
}
)GLSL";
// Scales the picture (blend 2 x dst x this, so up to 2x). u_show: the light itself instead.
const char* const k_fs_gi_apply = R"GLSL(
layout(location = 0) out vec4 o_col;
uniform sampler2D u_gi;
uniform vec2 u_half;
uniform sampler2D u_mean;
uniform float u_amt;
uniform int u_show;
uniform int u_split;
void main() {
    o_col = vec4(u_show != 0 ? vec3(0.0) : vec3(0.5), 1.0);
    float wd = wd_at(v_uv);
    if (is_far(wd) || (u_split != 0 && v_uv.x < 0.5)) return;
    float lp = length(vpos(v_uv, wd));
    vec2 f = v_uv * u_half - 0.5, b = floor(f), t = f - b;
    vec3 acc = vec3(0.0);
    float ws = 0.0;
    for (int i = 0; i < 4; ++i) {   // the four half-resolution texels around the pixel, those at its own distance
        vec2 o = vec2(float(i & 1), float(i >> 1));
        vec4 s = texture(u_gi, (b + o + 0.5) / u_half);
        float w = mix(1.0 - t.x, t.x, o.x) * mix(1.0 - t.y, t.y, o.y) * (s.a > 0.0 ? 1.0 / (1e-3 + abs(s.a - lp) / lp) : 0.0);
        acc += s.rgb * w;
        ws += w;
    }
    if (ws <= 0.0) return;
    acc /= ws;
    if (u_show != 0) { o_col.rgb = acc; return; }
    o_col.rgb = mix(vec3(1.0), clamp(1.0 + u_amt * (acc / (texture(u_mean, vec2(0.5)).rgb + 0.02) - 1.0), 0.6, 1.6), dist_fade(lp)) * 0.5;
}
)GLSL";
