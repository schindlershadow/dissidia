#version 450
layout(std140, set = 0, binding = 0) uniform PspUniforms {
    vec4 u_wind;
    vec4 u_push[24];
    vec4 u_force[24];
    int u_xform;
    float u_psize;
    mat4 u_world;
    mat4 u_view;
    mat4 u_proj;
    vec4 u_uvxf;
    int u_skin;
    mat4 u_bones[8];
    int u_lit;
    int u_lflags;
    int u_nl;
    vec4 u_lc[4];
    vec4 u_lt[20];
    vec3 u_eyepos0;
    vec3 u_eyepos1;
    mat4 u_eye;
    mat4 u_eye1;
    float u_eye_scene;
    float u_eye_clip;
    int u_texture_enable__i;
    int u_tex_func;
    int u_tex_rgba__i;
    int u_tex_double__i;
    vec3 u_tex_env;
    int u_alpha_test_enable__i;
    int u_alpha_test_ref;
    int u_alpha_test_mask;
    int u_alpha_test_func;
    int u_color_test_enable__i;
    int u_color_test_func;
    ivec3 u_color_test_ref;
    ivec3 u_color_test_mask;
    int u_alpha_double__i;
    float u_alpha_override;
    vec4 u_tex_remap;
    vec2 u_eye_tex;
    vec3 u_ink;
};
#define u_texture_enable (u_texture_enable__i != 0)
#define u_tex_rgba (u_tex_rgba__i != 0)
#define u_tex_double (u_tex_double__i != 0)
#define u_alpha_test_enable (u_alpha_test_enable__i != 0)
#define u_color_test_enable (u_color_test_enable__i != 0)
#define u_alpha_double (u_alpha_double__i != 0)


layout(location = 0) in vec4 a_position;
layout(location = 1) in vec2 a_texcoord;
layout(location = 2) in vec4 a_color;
layout(location = 3) in vec3 a_normal;
layout(location = 4) in vec4 a_weights0;
layout(location = 5) in vec4 a_weights1;

layout(location = 0) out vec2 v_texcoord;
layout(location = 1) out vec4 v_color;
#ifdef PSP_FX
layout(location = 2) out vec3 v_fx_opos;     // model space (clip-space xyz on the passthrough path)
layout(location = 3) out vec3 v_fx_wpos;     // world space (0 on the passthrough path)
layout(location = 4) out vec3 v_fx_wnormal;  // world-space normal (0 without vertex normals)
layout(location = 5) out vec2 v_fx_uv;       // raw vertex UV
#endif

// u_xform == 0: a_position is already the final clip-space position (CPU
// transformed: through mode, rectangles, degenerate-matrix fallback).
// u_xform == 1: a_position is model space; the GE transform pipeline runs
// here (bone skinning -> world -> lighting -> view -> proj -> tex xform).





float wind_gust(float x, float z, float t) { float s = x * 0.87f + z * 0.49f, c = z * 0.87f - x * 0.49f; float a = 0.5f + 0.5f * sin(0.45f * s - 2.0f * t + 0.8f * sin(0.21f * c + 0.25f * t)); float b = 0.5f + 0.5f * sin(0.13f * s + 0.17f * c - 0.55f * t); return a * a * (0.45f + 0.55f * b); }
float wind_rustle(float x, float z, float t, float phase) { return 0.6f * sin(3.1f * t + phase + 0.5f * x) + 0.4f * sin(4.3f * t + 1.7f * phase + 0.6f * z); }
const vec2 WIND = vec2(0.87f, 0.49f);


// GE matrices are 4x3; they are uploaded padded to square mat4 (last row
// 0,0,0,1). Square mat4 uniforms and plain vec4 math are the best-trodden
// path on every driver (Apple's GLSL compiler has a history of non-square
// matrix bugs); the padding costs 4 floats per matrix.









// u_lc: 0 emissive.rgb, 1 material ambient rgb + alpha, 2 material diffuse rgb,
//       3 global ambient rgb + ambient alpha

// u_lt per light: 5 x vec4: pos.xyz+kind, dir.xyz+spotExp, att.xyz+spotCut,
//                 ambient.rgb, diffuse.rgb


vec4 ge_lighting(vec3 wpos, vec3 nrm, vec4 vcol) {
    bool upd_amb = (u_lflags & 1) != 0;
    bool upd_dif = (u_lflags & 2) != 0;
    bool have_n  = (u_lflags & 4) != 0;
    vec3 mamb = upd_amb ? vcol.rgb : u_lc[1].rgb;
    float malpha = upd_amb ? vcol.a : u_lc[1].a;
    vec3 mdif = upd_dif ? vcol.rgb : u_lc[2].rgb;
    vec3 outc = u_lc[0].rgb + u_lc[3].rgb * mamb;
    float alpha = u_lc[3].a * malpha;

    vec3 n = vec3(0.0);
    if (have_n) {
        n = mat3(u_world) * nrm;
        float len = length(n);
        if (len > 1e-8) n /= len;
    }
    for (int i = 0; i < u_nl; i++) {
        vec4 lp = u_lt[i * 5 + 0];
        vec4 ld = u_lt[i * 5 + 1];
        vec4 la = u_lt[i * 5 + 2];
        int kind = int(lp.w + 0.5);
        vec3 L;
        float scale = 1.0;
        if (kind == 0) {
            L = lp.xyz;
            float len = length(L);
            if (len > 1e-8) L /= len;
        } else {
            L = lp.xyz - wpos;
            float d = length(L);
            if (d > 1e-8) L /= d;
            float att = la.x + la.y * d + la.z * d * d;
            scale = att > 1e-8 ? min(1.0 / att, 1.0) : 1.0;
            if (kind == 2) {
                float dl = length(ld.xyz);
                float ang = 0.0;
                if (dl > 1e-8) ang = -dot(L, ld.xyz) / dl;
                if (ang >= la.w) {
                    float a = max(ang, 0.0);
                    scale *= (ld.w == 0.0) ? 1.0 : pow(a, ld.w);
                } else {
                    scale = 0.0;
                }
            }
        }
        float ndl = have_n ? max(dot(n, L), 0.0) : 0.0;
        outc += scale * (u_lt[i * 5 + 3].rgb * mamb + u_lt[i * 5 + 4].rgb * mdif * ndl);
    }
    // Quantise to 8 bits exactly like the CPU path did.
    outc = floor(clamp(outc, 0.0, 1.0) * 255.0 + 0.5) / 255.0;
    alpha = floor(clamp(alpha, 0.0, 1.0) * 255.0 + 0.5) / 255.0;
    return vec4(outc, alpha);
}

void ge_main() {
    gl_PointSize = u_psize > 0.0 ? u_psize : 1.0;
    if (u_xform == 0) {
        gl_Position = a_position;
        v_texcoord = a_texcoord;
        v_color = a_color;
#ifdef PSP_FX
        v_fx_opos = a_position.xyz;
        v_fx_wpos = vec3(0.0);
        v_fx_wnormal = vec3(0.0);
        v_fx_uv = a_texcoord;
#endif
        return;
    }
    vec3 p = a_position.xyz;
    vec3 n = a_normal;
    if (u_skin > 0) {
        vec3 sp = vec3(0.0);
        vec3 sn = vec3(0.0);
        for (int k = 0; k < u_skin; k++) {
            float w = (k < 4) ? a_weights0[k] : a_weights1[k - 4];
            if (w == 0.0) continue;
            mat4 m = u_bones[k];
            sp += w * (m * vec4(p, 1.0)).xyz;
            sn += w * (mat3(m) * n);
        }
        p = sp;
        n = sn;
    }
    vec3 wpos = (u_world * vec4(p, 1.0)).xyz;

    float shine = 1.0;
    {
        float d = length((u_view * vec4(wpos, 1.0)).xyz), t = a_weights0.x;
        float share = clamp((u_wind.y - d) / (0.75 * u_wind.y), 0.0, 1.0);
        float grown = clamp((share - a_weights0.y) * 8.0, 0.0, 1.0) * smoothstep(0.8, 2.2, d);
        vec3 off = a_normal * grown; off.xz *= 1.0 + 0.03 * d;   // fewer blades far away, but wider ones
        float h = off.y, down = 0.0; vec2 away = vec2(0.0);   // pressed down, away from what presses
        for (int i = 0; i < int(u_wind.z); ++i) {
            vec2 to = wpos.xz - u_push[i].xz; float l = length(to), r = u_push[i].w; bool ring = u_force[i].y > 0.5;
            if (l >= r) continue;
            float f = u_force[i].x * (1.0 - smoothstep(ring ? r * 0.8 : r * 0.35, r, l)) * (ring ? smoothstep(r * 0.4, r * 0.8, l) : 1.0) * (1.0 - smoothstep(0.6, 1.5, abs(wpos.y - u_push[i].y)));
            away += to / max(l, 0.05) * f; down = max(down, f);
        }
        float own = a_weights0.y * 40.0, gust = wind_gust(wpos.x, wpos.z, u_wind.x - 0.4 * fract(own));   // each blade a little later than the next
        float bend = (0.08 + 1.05 * gust + (0.06 + 0.2 * gust) * wind_rustle(wpos.x, wpos.z, u_wind.x, own)) * (1.0 - 0.75 * down);
        off.y = h * (1.0 - 0.35 * t * bend * bend) * (1.0 - 0.93 * down);
        off.xz += WIND * (h * t * bend) + away / max(length(away), 1.0) * h * 0.95;
        shine += 0.4 * t * gust * (1.0 - down);   // a bent blade shows its flat side to the sky: gusts are seen from afar
        wpos += off; n = vec3(0.0, 1.0, 0.0);
    }
    vec4 col = a_color;
    if (u_lit != 0) col = ge_lighting(wpos, n, a_color);
    vec3 vpos = (u_view * vec4(wpos, 1.0)).xyz;
    gl_Position = u_proj * vec4(vpos, 1.0);
    v_texcoord = a_texcoord * u_uvxf.xy + u_uvxf.zw;
    v_color = col;
    v_color.rgb *= shine;
#ifdef PSP_FX
    v_fx_opos = p;
    v_fx_wpos = wpos;
    v_fx_wnormal = mat3(u_world) * n;
    v_fx_uv = a_texcoord;
#endif
}

#ifdef PSP_FX


layout(location = 6) flat out vec3 v_eyepos;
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
