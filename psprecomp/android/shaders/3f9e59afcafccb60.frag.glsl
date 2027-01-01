#version 450
layout(std140, set = 0, binding = 0) uniform PspUniforms {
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
    int u_texture_enable__i;
    int u_tex_func;
    int u_tex_rgba__i;
    int u_tex_double__i;
    vec3 u_tex_env;
    int u_alpha_double__i;
    int u_alpha_test_enable__i;
    int u_alpha_test_ref;
    int u_alpha_test_mask;
    int u_alpha_test_func;
    float u_fx_time;
    float u_fx_ticks;
    float u_fx_age;
    float u_fx_age_ticks;
    float u_fx_life_ticks;
    float u_fx_progress;
    mat4 u_fx_world;
    mat4 u_fx_view;
    mat4 u_fx_proj;
    vec3 u_fx_camera;
    vec3 u_fx_origin;
    vec2 u_fx_screen_size;
    vec4 u_fx_viewport;
    int u_fx_has_world;
    int u_fx_has_normal;
    float u_fx_env_scale;
};
#define u_texture_enable (u_texture_enable__i != 0)
#define u_tex_rgba (u_tex_rgba__i != 0)
#define u_tex_double (u_tex_double__i != 0)
#define u_alpha_double (u_alpha_double__i != 0)
#define u_alpha_test_enable (u_alpha_test_enable__i != 0)

// ---- psprecomp FX shader preamble (psp_fx_manifest.cpp) ----
layout(location = 0) in vec2 v_texcoord;     // GE texture coordinates (after the GE UV scale/offset)
layout(location = 1) in vec4 v_color;        // GE vertex colour (after lighting): the FEP colour/alpha keys
layout(location = 2) in vec3 v_fx_opos;      // model-space position (GPU-transform draws; clip-space xyz otherwise)
layout(location = 3) in vec3 v_fx_wpos;      // world-space position (0 on CPU-transformed draws)
layout(location = 4) in vec3 v_fx_wnormal;   // world-space vertex normal (0 when the vertex has none)
layout(location = 5) in vec2 v_fx_uv;        // raw vertex UV (before the GE UV scale/offset)

layout(set = 1, binding = 0) uniform sampler2D u_texture;


























layout(set = 1, binding = 1) uniform sampler2D u_fx_screen;


layout(location = 0) out vec4 frag_color;

#define texture2D texture

// The colour the uber-shader would produce before alpha/colour test.
vec4 fx_ge_color() {
    vec4 color = v_color;
    if (u_texture_enable) {
        vec4 tex = texture(u_texture, v_texcoord);
        if (u_tex_func == 0) { color.rgb *= tex.rgb; if (u_tex_rgba) color.a *= tex.a; }
        else if (u_tex_func == 1) { color.rgb = u_tex_rgba ? mix(color.rgb, tex.rgb, tex.a) : tex.rgb; }
        else if (u_tex_func == 2) { color.rgb = mix(color.rgb, u_tex_env, tex.rgb); if (u_tex_rgba) color.a *= tex.a; }
        else if (u_tex_func == 3) { color.rgb = tex.rgb; if (u_tex_rgba) color.a = tex.a; }
        else if (u_tex_func == 4) { color.rgb += tex.rgb; if (u_tex_rgba) color.a *= tex.a; }
        if (u_tex_double) color.rgb = min(color.rgb * 2.0, vec3(1.0));
    }
    return color;
}
// Envelope / tint driven by the FEP colour keys, in the game's own scale: the
// GE's colour doubling (0x80 = 1.0) and 2*src-alpha blend factors applied.
float fx_env() { return clamp(v_color.a * u_fx_env_scale, 0.0, 1.0); }
vec3 fx_tint() { return u_tex_double ? v_color.rgb * 2.0 : v_color.rgb; }
// Lab-style UV: the mesh's own UV on 3D draws, the GE texture coordinates on sprites.
vec2 fx_uv() { return u_fx_has_world != 0 ? v_fx_uv : v_texcoord; }
// Eye direction (towards the camera) and surface normal in world space. Without
// vertex normals the normal is taken from the mesh origin (right for spheres).
vec3 fx_view_dir() { return u_fx_has_world != 0 ? normalize(u_fx_camera - v_fx_wpos) : vec3(0.0, 0.0, 1.0); }
vec3 fx_normal() {
    if (u_fx_has_normal != 0 && dot(v_fx_wnormal, v_fx_wnormal) > 1e-12) return normalize(v_fx_wnormal);
    if (u_fx_has_world != 0) { vec3 d = v_fx_wpos - u_fx_origin; if (dot(d, d) > 1e-12) return normalize(d); }
    return vec3(0.0, 0.0, 1.0);
}
// 1 at the silhouette, 0 facing the camera (three.js labs: 1 - |dot(N, V)|).
float fx_rim() { return 1.0 - abs(dot(fx_normal(), fx_view_dir())); }
vec2 fx_screen_uv() { return gl_FragCoord.xy / u_fx_screen_size; }
float fx_saturate(float x) { return clamp(x, 0.0, 1.0); }
float fx_ease(float t) { t = clamp(t, 0.0, 1.0); return t * t * (3.0 - 2.0 * t); }
// ---- end of preamble ----
#line 1
vec4 fx_shade() {
    vec4 b = fx_ge_color();
    if (u_fx_has_world == 0) return b;
    b.rgb *= 0.5 + 0.5 * abs(mat3(u_fx_view) * fx_view_dir());
    b.rgb *= 0.9 + 0.1 * sin(u_fx_time);
    return b;
}


// ---- psprecomp FX shader epilogue ----
void main() {
    vec4 c = fx_shade();
    // Without it a clear texel still writes depth (an eyelid's open cell hides the eyeball drawn after it).
    if (u_alpha_test_enable) {
        int a = int(clamp(c.a, 0.0, 1.0) * 255.0 + 0.5) & u_alpha_test_mask;
        int r = u_alpha_test_ref & u_alpha_test_mask;
        int f = u_alpha_test_func;
        bool pass = f == 1 || (f == 2 && a == r) || (f == 3 && a != r) || (f == 4 && a < r) ||
                    (f == 5 && a <= r) || (f == 6 && a > r) || (f == 7 && a >= r);
        if (!pass) discard;
    }
    if (u_alpha_double) c.a = min(c.a * 2.0, 1.0);
    frag_color = c;
}
