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
    vec4 u_relief;
    float u_relief_from;
    vec4 u_relief_dbg;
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
#define u_tex_rgba (u_tex_rgba__i != 0)
#define u_tex_double (u_tex_double__i != 0)
#define u_alpha_test_enable (u_alpha_test_enable__i != 0)
#define u_color_test_enable (u_color_test_enable__i != 0)
#define u_alpha_double (u_alpha_double__i != 0)



layout(location = 0) in vec2 v_texcoord;
layout(location = 1) in vec4 v_color;


layout(set = 1, binding = 0) uniform sampler2D u_texture;

layout(location = 3) in vec3 v_fx_wpos;





float relief_y(vec2 uv, float lod) { return dot(textureLod(u_texture, uv, lod).rgb, vec3(0.299, 0.587, 0.114)); }
// depth of the surface under a texture point, 0 = the painted surface, 1 = deepest; k = brightness around it, gain
float relief_z(vec2 uv, float lod, vec2 k) { return clamp(0.5 - (relief_y(uv, lod) - k.x) * k.y, 0.0, 1.0); }













// Stencil-to-alpha: >= 0 replaces the fragment alpha (GE stencil REPLACE/ZERO).

// FBO-as-texture remap: (sx, sy, flip, 0). Identity = (1,1,0,0).


layout(location = 0) out vec4 frag_color;

void main() {
    gl_FragDepth = gl_FragCoord.z;
    vec4 color = v_color;

    if (u_texture_enable) {
        vec2 tc = v_texcoord * u_tex_remap.xy;
        if (u_tex_remap.z > 0.5) tc.y = 1.0 - tc.y - u_tex_remap.w;
        vec2 r_dx = dFdx(tc), r_dy = dFdy(tc);

        float r_shade = 1.0, r_h = 1.0;
        if (u_relief.w > 0.0 && gl_FragCoord.x >= u_relief_from) {
            vec3 px = dFdx(v_fx_wpos), py = dFdy(v_fx_wpos), n = cross(px, py);
            vec2 tx = dFdx(tc), ty = dFdy(tc), size = vec2(textureSize(u_texture, 0));
            vec3 eye = -(transpose(mat3(u_view)) * u_view[3].xyz), v = v_fx_wpos - eye;
            float dist = length(v), fade = u_relief.w * clamp(1.5 - dist / 40.0, 0.0, 1.0);
            if (dot(n, n) > 0.0 && fade > 0.0) {
                v /= dist; n = normalize(n); if (dot(n, v) > 0.0) n = -n;
                vec3 ga = cross(py, n), gb = cross(n, px); float det = dot(px, ga);   // world offset along the surface -> texture offset
                ga /= det; gb /= det;
                float lod = max(0.0, 0.5 * log2(max(dot(tx * size, tx * size), dot(ty * size, ty * size))));
                float l = max(lod + 0.5, log2(max(size.x, size.y)) - 7.0);   // about 128 texels across the texture, softer far away
                float around = relief_y(tc, l + 3.0);
                vec2 k = vec2(around, 0.9 / (around + 0.08));
                float depth = u_relief_dbg.x * fade, down = max(-dot(v, n), 0.2);
                vec3 along = (v + n * -dot(v, n)) * (depth / down);                  // surface offset of the ray over the whole depth
                vec2 duv = tx * dot(along, ga) + ty * dot(along, gb);
                float steps = mix(24.0, 10.0, down), z = 0.0, dz = 1.0 / steps, h = relief_z(tc, l, k), ph = h, pz = 0.0;
                for (int i = 0; i < 24 && z < h; i++) { pz = z; ph = h; z += dz; h = relief_z(tc + duv * z, l, k); }
                float a = ph - pz, b = z - h, t = a + b > 1e-5 ? clamp(a / (a + b), 0.0, 1.0) : 0.0;
                z = min(mix(pz, z, t), 1.0);
                tc += duv * z;
                // slope there, from the heights two soft texels apart
                float e = exp2(l) / max(size.x, size.y);
                vec2 du = vec2(e, 0.0), dv = vec2(0.0, e);
                vec2 g = vec2(relief_z(tc - du, l, k) - relief_z(tc + du, l, k), relief_z(tc - dv, l, k) - relief_z(tc + dv, l, k)) / (2.0 * e);
                vec3 grad = ga * dot(g, tx) + gb * dot(g, ty);
                vec3 m = normalize(n - grad * depth);
                vec3 L = normalize(u_relief.xyz + n * max(0.0, 0.55 - dot(u_relief.xyz, n)));   // every surface gets light at a slant
                vec3 lalong = (L - n * dot(L, n)) * (depth / max(dot(L, n), 0.2));
                vec2 luv = tx * dot(lalong, ga) + ty * dot(lalong, gb);
                float sh = 0.0;
                if (z > 0.1) for (int i = 1; i <= 5; i++) { float q = z * float(i) / 6.0; sh = max(sh, (z - q) - relief_z(tc + luv * q, l, k)); }
                float lit = clamp(dot(m, L) / max(dot(n, L), 0.3), 0.0, 1.8) * (1.0 - 0.75 * smoothstep(0.0, 0.25, sh));
                r_shade = mix(1.0, (0.35 + 0.65 * lit) * mix(1.0, 0.7, z), min(fade * 1.2, 1.0)); r_h = 1.0 - z;
                vec4 c0 = u_proj * (u_view * vec4(v_fx_wpos, 1.0)), c1 = u_proj * (u_view * vec4(v_fx_wpos + v * (z * depth / down), 1.0));
                if (c1.w > 0.0) gl_FragDepth = clamp(gl_FragCoord.z + (c1.z / c1.w - c0.z / c0.w) * u_relief_dbg.z, 0.0, 1.0);
            }
        }
        vec4 tex = textureGrad(u_texture, tc, r_dx, r_dy);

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
        color.rgb = u_relief_dbg.y > 0.5 ? vec3(r_h * (u_tex_double ? 0.5 : 1.0)) : color.rgb * r_shade;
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
