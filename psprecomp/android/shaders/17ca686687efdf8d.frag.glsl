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
    vec2 u_inside;
    float u_deep;
    float u_layers;
    int u_blends__i;
    float u_crystal;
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
};
#define u_texture_enable (u_texture_enable__i != 0)
#define u_blends (u_blends__i != 0)
#define u_tex_rgba (u_tex_rgba__i != 0)
#define u_tex_double (u_tex_double__i != 0)
#define u_alpha_test_enable (u_alpha_test_enable__i != 0)
#define u_color_test_enable (u_color_test_enable__i != 0)
#define u_alpha_double (u_alpha_double__i != 0)






layout(location = 0) in vec2 v_texcoord;
layout(location = 1) in vec4 v_color;


layout(set = 1, binding = 0) uniform sampler2D u_texture;
#define DEPTH 0.1
#define FADE 40.0
#define STEPS 24
#define STEPS_MIN 10
#define SHADOW 5
#define SIDES 10
#define BAR 0.2

layout(location = 3) in vec3 v_fx_wpos;

layout(set = 1, binding = 1) uniform sampler2D u_height;




vec2 r_lo, r_hi;
float relief_z(vec2 uv, float lod) { return 1.0 - textureLod(u_height, clamp(uv, r_lo, r_hi), lod).r; }
float relief_ray(vec2 uv, float lod) { vec4 t = textureLod(u_height, clamp(uv, r_lo, r_hi), lod); return min(1.0 - t.r, t.a); }   // what the ray meets: nothing is shifted at a seam
float metal(vec2 uv, float lod) { return (textureLod(u_height, clamp(uv, r_lo, r_hi), lod).a * 255.0 - 128.0) / 127.0; }   // > 0: inside a bar, 1 = u_layers from its edge
#define C_SETS 5
#define C_PLANES 3
#define C_BACK 1
#define C_NEAR 45.0
#define C_FAR 80.0

layout(location = 2) in vec3 v_fx_opos;


float c_hash(vec3 p) { p = fract(p * vec3(0.1031, 0.1030, 0.0973)); p += dot(p, p.yzx + 33.33); return fract((p.x + p.y) * p.z); }
vec3 crystal_inside(vec3 p, vec3 r, float px) {   // shining faces, cracks, faces in the dark
    const vec3 N[5] = vec3[5](vec3(0.80, 0.10, 0.59), vec3(-0.53, 0.17, 0.83), vec3(0.96, -0.24, -0.14), vec3(0.26, 0.86, -0.44), vec3(-0.44, 0.62, 0.65));
    float light = 0.0, line = 0.0, dark = 0.0;
    for (int i = 0; i < C_SETS; i++) {
        vec3 n = N[i], a = normalize(cross(n, vec3(0.13, 0.98, 0.11))), b = cross(n, a);
        float f = 0.45 + 0.08 * float(i), at = dot(p, n) * f, go = dot(r, n) * f; if (abs(go) < 0.04) continue;
        float k = go > 0.0 ? ceil(at) : floor(at);
        for (int j = 0; j < C_PLANES; j++, k += sign(go)) {
            float t = (k - at) / go; if (t > 4.5) break;
            vec3 q = p + r * t; vec2 c = vec2(dot(q, a) * 0.62, dot(q, b) * 0.34) + vec2(k * 0.37, k * 0.71), id = floor(c); float h = c_hash(vec3(id + 50.0, k * 5.0 + float(i) + 100.0));
            if (h < 0.5) continue;
            vec2 l = c - id - 0.5; float w = h * 40.0, s = 0.22 + 0.26 * fract(h * 7.0); l = mat2(cos(w), -sin(w), sin(w), cos(w)) * l;
            float d = max(max(abs(l.x) * 0.95 + l.y * 0.5, -l.y * 1.1 + l.x * 0.25), l.y * 0.8 - l.x * 0.35), aa = clamp(px * (1.0 + 0.3 * t) * 0.8, 0.003, 0.2), inside = 1.0 - smoothstep(s - aa, s + aa, d); if (inside <= 0.0) continue;
            float deep = exp(-0.55 * t), turn = abs(sin(h * 60.0 + dot(r, a) * 5.0 + r.y * 3.0));   // each face flashes from its own side
            light += inside * deep * turn * turn * turn; dark += inside * deep * (1.0 - turn) * 0.24; line += inside * deep * smoothstep(s - 0.018 - 2.0 * aa, s - aa, d) / (1.0 + 30.0 * aa);
        }
    }
    return vec3(light, line, min(dark, 0.6));
}













// Stencil-to-alpha: >= 0 replaces the fragment alpha (GE stencil REPLACE/ZERO).

// FBO-as-texture remap: (sx, sy, flip, 0). Identity = (1,1,0,0).


layout(location = 0) out vec4 frag_color;

void main() {
    vec4 color = v_color;

    if (u_texture_enable) {
        vec2 tc = v_texcoord * u_tex_remap.xy;
        if (u_tex_remap.z > 0.5) tc.y = 1.0 - tc.y - u_tex_remap.w;
        vec2 r_dx = dFdx(tc), r_dy = dFdy(tc), r_uv = tc;

        float r_shade = 1.0, r_top = 1.0, r_dark = 1.0, r_own = 1.0; vec2 r_low = tc; vec3 r_fill = vec3(0.0); bool r_two = false;
        {
            vec3 px = dFdx(v_fx_wpos), py = dFdy(v_fx_wpos), n = cross(px, py);
            vec2 tx = r_dx, ty = r_dy, size = vec2(textureSize(u_texture, 0));
            vec3 eye = -(transpose(mat3(u_view)) * u_view[3].xyz), v = v_fx_wpos - eye;
            float dist = length(v), fade = clamp(1.5 - dist / FADE, 0.0, 1.0);
            if (u_blends) fade *= clamp(2.6 * color.a - 1.56, 0.0, 1.0);                 // a see-through wall (glass, a light) stays as it is painted; one that fades away flattens
            if (dot(n, n) > 0.0 && fade > 0.0) {
                v /= dist; n = normalize(n); if (dot(n, v) > 0.0) n = -n;
                vec3 ga = cross(py, n), gb = cross(n, px); float det = dot(px, ga);   // world offset along the surface -> texture offset
                ga /= det; gb /= det;
                float lod = max(0.0, 0.5 * log2(max(dot(tx * size, tx * size), dot(ty * size, ty * size))));
                vec2 hs = vec2(textureSize(u_height, 0));
                float l = max(0.0, lod - log2(size.x / hs.x));
                vec2 edge = min(vec2(exp2(l) * 0.5) / hs, vec2(0.25));
                r_lo = mix(vec2(-1e4), floor(tc) + edge, u_inside); r_hi = mix(vec2(1e4), floor(tc) + 1.0 - edge, u_inside);
                float depth = DEPTH * u_deep * fade, down = max(-dot(v, n), 0.2);
                vec3 along = (v + n * -dot(v, n)) * (depth / down);                  // surface offset of the ray over the whole depth
                vec2 duv = tx * dot(along, ga) + ty * dot(along, gb);
                const vec3 sun = vec3(0.3995, 0.799, 0.4494);
                vec3 L = normalize(sun + n * max(0.0, 0.55 - dot(sun, n)));          // every surface gets light at a slant
                vec3 lalong = L - n * dot(L, n);
                vec2 luv = tx * dot(lalong, ga) + ty * dot(lalong, gb);
              if (u_layers > 0.0) {
                // two layers with straight sides: the metal on top, BAR of the depth thick, and the ground far below it, in the metal's shadow
                float aa = 0.5 * clamp(max(length(tx), length(ty)) / u_layers, 0.02, 1.0), m = metal(tc, l), on = min(fade * 1.2, 1.0);
                r_two = true; r_top = smoothstep(-aa, aa, m);
                float tilt = m - metal(tc + luv * (0.12 * u_layers / max(length(luv), 1e-6)), l);
                r_shade = mix(1.0, clamp(1.0 + 4.0 * tilt * (1.0 - smoothstep(0.0, 0.25, m)), 0.55, 1.5), on);   // a rounded edge: bright towards the light
                if (r_top < 1.0) {
                    r_low = tc + duv; r_dark = 0.0;
                    for (int i = 1; i <= SIDES; i++) {
                        vec2 q = tc + duv * (BAR * float(i) / float(SIDES));
                        if (metal(q, l) > 0.0) { r_low = q; r_dark = 0.45; break; }                              // the side of a bar
                    }
                    if (r_dark == 0.0) {                                                                       // the ground: what the metal hides of it is filled in
                        r_dark = 0.8 - 0.5 * smoothstep(-0.25, 0.1, metal(r_low + luv * (depth / max(dot(L, n), 0.2)), l));
                        r_own = 1.0 - smoothstep(-0.25, -0.12, metal(r_low, l));
                    }
                    r_low = mix(r_low, clamp(r_low, min(tc, r_lo), max(tc, r_hi)), u_inside);
                    r_fill = textureLod(u_height, r_low, l).rgb; r_dark = mix(1.0, r_dark, on); r_own = mix(1.0, r_own, on);
                }
              } else {
                float z = 0.0, dz = 1.0 / mix(float(STEPS), float(STEPS_MIN), down), h = relief_ray(tc, l), ph = h, pz = 0.0;
                for (int i = 0; i < STEPS && z < h; i++) { pz = z; ph = h; z += dz; h = relief_ray(tc + duv * z, l); }
                float a = ph - pz, b = z - h, t = a + b > 1e-5 ? clamp(a / (a + b), 0.0, 1.0) : 0.0;
                z = min(mix(pz, z, t), 1.0);
                tc = mix(tc + duv * z, clamp(tc + duv * z, min(tc, r_lo), max(tc, r_hi)), u_inside);
                float e = exp2(l) / max(hs.x, hs.y), room = smoothstep(0.0, 0.3, textureLod(u_height, clamp(tc, r_lo, r_hi), l).a);
                z = relief_z(tc, l);                                                 // lit by the shape alone, up to a seam: that is most of what one sees of the depth
#if SHADOW > 0
                vec2 g0 = max(tc - e, min(tc, r_lo)), g1 = min(tc + e, max(tc, r_hi));   // at the edge of the picture: the slope on its own side
                vec2 g = vec2(relief_z(vec2(g0.x, tc.y), l) - relief_z(vec2(g1.x, tc.y), l), relief_z(vec2(tc.x, g0.y), l) - relief_z(vec2(tc.x, g1.y), l)) / max(g1 - g0, vec2(1e-6));
                vec3 grad = ga * dot(g, tx) + gb * dot(g, ty);
                vec3 m = normalize(n - grad * depth);
                luv *= depth / max(dot(L, n), 0.2);
                float sh = 0.0;
                if (z > 0.1) for (int i = 1; i <= SHADOW; i++) { float q = z * float(i) / float(SHADOW + 1); sh = max(sh, (z - q) - relief_z(tc + luv * q, l)); }
                float lit = clamp(dot(m, L) / max(dot(n, L), 0.3), 0.0, 1.8) * (1.0 - 0.75 * room * smoothstep(0.0, 0.25, sh));   // (a neighbour's shadow is not known here)
#else
                // the slope towards the light alone: one read a soft texel away on that side
                float ll = max(length(luv), 1e-6), lit = clamp(1.0 + (relief_z(tc + luv * (e * 1.5 / ll), l) - z) * depth * ll / (e * 1.5) / max(dot(n, L), 0.3), 0.0, 1.8);
#endif
                r_shade = mix(1.0, (0.35 + 0.65 * lit) * mix(1.0, 0.85, z), min(fade * 1.2, 1.0));
              }
            }
        }
        vec4 tex = textureGrad(u_texture, tc, r_dx, r_dy);
        if (r_two) { tex.rgb = mix(mix(r_fill, textureGrad(u_texture, r_low, r_dx, r_dy).rgb, r_own) * r_dark, tex.rgb * r_shade, r_top); r_shade = 1.0; }

        // Texture function (GE tex func), PPSSPP semantics: the RGBA
        // bit says whether texture alpha participates; colour doubling
        // scales the result (0x80 == 1.0 convention, used by Square Enix).
        if (u_tex_func == 0) {
            // MODULATE
            color.rgb = color.rgb * tex.rgb;
            if (u_tex_rgba) color.a *= tex.a;
        } else if (u_tex_func == 1) {
            // DECAL
            color.rgb = u_tex_rgba ? mix(color.rgb, tex.rgb, tex.a) : tex.rgb;
        } else if (u_tex_func == 2) {
            // BLEND with env colour
            color.rgb = mix(color.rgb, u_tex_env, tex.rgb);
            if (u_tex_rgba) color.a *= tex.a;
        } else if (u_tex_func == 3) {
            // REPLACE
            color.rgb = tex.rgb;
            if (u_tex_rgba) color.a = tex.a;
        } else if (u_tex_func == 4) {
            // ADD
            color.rgb = color.rgb + tex.rgb;
            if (u_tex_rgba) color.a *= tex.a;
        }
        color.rgb *= r_shade;

        {
            vec3 px = dFdx(v_fx_wpos), py = dFdy(v_fx_wpos), n = cross(px, py), v = v_fx_wpos + transpose(mat3(u_view)) * u_view[3].xyz; float dist = length(v), far = 1.0 - smoothstep(C_NEAR, C_FAR, dist);
            if (u_blends) far *= clamp(2.6 * color.a - 1.56, 0.0, 1.0);                  // one that fades in front of the camera stays as it is painted
            if (dot(n, n) > 0.0 && far > 0.0) {
                v /= dist; n = normalize(n); if (dot(n, v) > 0.0) n = -n;
                vec3 r = refract(v, n, 1.0 / 1.5), size = vec3(length(u_world[0].xyz), length(u_world[1].xyz), length(u_world[2].xyz)); float rim = pow(1.0 - max(-dot(v, n), 0.0), 4.0);
                vec3 deep = crystal_inside(v_fx_opos * size, vec3(dot(r, u_world[0].xyz), dot(r, u_world[1].xyz), dot(r, u_world[2].xyz)) / size, max(length(px), length(py)));
                vec3 lit = v_color.rgb, own = lit * textureLod(u_texture, r_uv, max(log2(float(textureSize(u_texture, 0).x)) - 4.0, 0.0)).rgb, back = u_crystal > 0.0 ? own : mix(color.rgb, own, -u_crystal);   // own: its colour around here. Several parts: a faint one keeps their painted shade
#if C_BACK
                if (u_crystal > 0.0) {   // its far side: the same picture, further away and bent
                    vec3 ga = cross(py, n), gb = cross(n, px); float det = dot(px, ga); vec3 o = (r - n * dot(r, n)) * (1.6 / max(-dot(r, n), 0.3));
                    back = lit * textureGrad(u_texture, r_uv + r_dx * (dot(o, ga) / det) + r_dy * (dot(o, gb) / det) + vec2(0.37, 0.21), r_dx * 1.5, r_dy * 1.5).rgb;
                }
#endif
                const vec3 grey = vec3(0.3, 0.5, 0.2); float bright = dot(color.rgb, grey), scale = u_tex_double ? 0.5 : 1.0, top = max(own.r, max(own.g, own.b));
                float keep = max(smoothstep(0.6, 0.95, bright / scale), smoothstep(1.15, 2.0, bright / max(dot(own, grey), 0.02)));   // its bright edges stay on the surface
                vec3 hue = own / max(top, 0.05);
                vec3 seen = mix(own, back, 0.6) * 0.95 * (1.0 - deep.z) + (hue * deep.x * 0.45 + mix(hue, vec3(1.0), 0.4) * deep.y * 0.35) * (0.45 + 0.55 * top) * scale;
                float much = abs(u_crystal);
                color.rgb = mix(color.rgb, seen, much * far * (1.0 - 0.75 * keep) * (1.0 - rim)) + mix(hue, vec3(1.0), 0.6) * rim * 0.28 * much * far * scale;
            }
        }
        if (u_tex_double) color.rgb = min(color.rgb * 2.0, vec3(1.0));
    }

    // Alpha test: (alpha & mask) <func> (ref & mask), integer 0..255.
    if (u_alpha_test_enable) {
        int a = int(clamp(color.a, 0.0, 1.0) * 255.0 + 0.5) & u_alpha_test_mask;
        int ref = u_alpha_test_ref & u_alpha_test_mask;
        bool pass = true;

        if (u_alpha_test_func == 0) {
            pass = false;                  // NEVER
        } else if (u_alpha_test_func == 1) {
            pass = true;                   // ALWAYS
        } else if (u_alpha_test_func == 2) {
            pass = (a == ref);             // EQUAL
        } else if (u_alpha_test_func == 3) {
            pass = (a != ref);             // NOTEQUAL
        } else if (u_alpha_test_func == 4) {
            pass = (a < ref);              // LESS
        } else if (u_alpha_test_func == 5) {
            pass = (a <= ref);             // LEQUAL
        } else if (u_alpha_test_func == 6) {
            pass = (a > ref);              // GREATER
        } else if (u_alpha_test_func == 7) {
            pass = (a >= ref);             // GEQUAL
        }

        if (!pass) discard;
    }

    // Colour test: (rgb & mask) <func> (ref & mask), compared as a whole
    // 24-bit colour; only NEVER/ALWAYS/EQUAL/NOTEQUAL exist.
    if (u_color_test_enable) {
        ivec3 c = ivec3(clamp(color.rgb, vec3(0.0), vec3(1.0)) * 255.0 + 0.5)
                  & u_color_test_mask;
        ivec3 r = u_color_test_ref & u_color_test_mask;
        bool eq = (c == r);
        bool pass = true;
        if (u_color_test_func == 0) pass = false;
        else if (u_color_test_func == 2) pass = eq;
        else if (u_color_test_func == 3) pass = !eq;
        if (!pass) discard;
    }

    // GE 2*src-alpha blend factors: GL_SRC_ALPHA with doubled, clamped alpha.
    if (u_alpha_double) color.a = min(color.a * 2.0, 1.0);
    if (u_alpha_override > 0.5) color.a = u_alpha_override - 1.0;

    // fp16 scene targets (HDR Scene) do not clamp like RGBA8: an un-blended draw must still write 0..1, so the LDR look is
    // unchanged and only blending (additive effects) can take the picture above 1.0.
    frag_color = clamp(color, 0.0, 1.0);
}
