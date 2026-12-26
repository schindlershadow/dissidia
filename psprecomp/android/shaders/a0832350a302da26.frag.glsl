#version 450
layout(std140, set = 0, binding = 0) uniform PspUniforms {
    float u_sat;
    float u_bright;
    float u_contrast;
    int u_enc;
    float u_panel;
    float u_peak;
    float u_paper;
    float u_scrgb_nits;
    float u_boost;
    float u_gamut;
    vec4 u_test;
    int u_deband;
    vec4 u_grect;
};





layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 o_color;
layout(set = 1, binding = 0) uniform sampler2D u_scene;
layout(set = 1, binding = 1) uniform sampler2D u_comp;










layout(set = 1, binding = 2) uniform sampler2D u_glow;




vec3 srgb_to_lin(vec3 c) { return mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4)), step(vec3(0.04045), c)); }

vec3 pq_encode(vec3 nits) {
    vec3 y = clamp(nits / 10000.0, 0.0, 1.0);
    const float m1 = 0.1593017578125, m2 = 78.84375, c1 = 0.8359375, c2 = 18.8515625, c3 = 18.6875;
    vec3 p = pow(y, vec3(m1));
    return pow((c1 + c2 * p) / (1.0 + c3 * p), vec3(m2));
}

// How far the effects' light g raises a pixel (a factor per channel). top = its brightest SDR channel. Light counts from 0.6 (the
// stage's own faint light passes stay below) and levels off at about 1.5, so what the white hides stays hidden. The pixel leans
// towards the light's own hue on the way up, except where the light is white-hot (far above 1), which keeps the hue the game's
// artists saw. Without headroom (peak = paper white) nothing changes.
vec3 lift(vec3 lin, float top, vec3 g) {
    float light = max(g.r, max(g.g, g.b));
    float room = max(u_peak / u_paper - 1.0, 0.0);
    float amt = u_boost * smoothstep(0.45, 1.0, top) * (1.0 - exp(-2.5 * max(light - 0.6, 0.0)));
    float k = amt * min(room, 1.0) * exp(-1.2 * max(light - 1.0, 0.0));
    vec3 hue = min(lin, g / max(light, 1e-4) * max(lin.r, max(lin.g, lin.b)));
    return (1.0 + room * amt) * mix(vec3(1.0), hue / max(lin, vec3(1e-5)), k);
}

// The HDR page's test picture, t = 0..1 in its rectangle: a sheet of paper white with dark lines, a patch far above any display's
// maximum with a diamond at the peak setting (it vanishes when the setting reaches what the display can show), two sample glows.
vec3 test_picture(vec2 t, out vec3 c) {
    vec2 px = u_test.zw * vec2(textureSize(u_comp, 0));
    float a = px.x / px.y;
    vec2 p = vec2(t.x * a, t.y) - vec2(0.0, 0.5);   // unit = the height
    c = vec3(0.0);
    vec2 q = abs(p - vec2(a / 6.0, 0.0));
    if (q.x < a / 7.0 && q.y < 0.4) { c = vec3(q.x < a / 9.0 && q.y < 0.25 && fract(p.y * 6.0) < 0.35 ? 0.1 : 1.0); return vec3(1.0); }
    q = abs(p - vec2(a / 2.0, 0.0));
    if (q.x < a / 7.0 && q.y < 0.4) { c = vec3(1.0); return vec3((q.x + q.y < 0.28 ? u_peak : 10000.0) / u_paper); }
    float d0 = length(p - vec2(a * 0.76, 0.0)), d1 = length(p - vec2(a * 0.91, 0.0));
    vec3 g = 2.2 * (vec3(1.0, 0.45, 0.1) * exp(-14.0 * d0 * d0) + vec3(0.5, 0.25, 1.0) * exp(-14.0 * d1 * d1)) * smoothstep(0.5, 0.35, abs(p.y));
    c = min(g, 1.0);
    return lift(srgb_to_lin(c), max(c.r, max(c.g, c.b)), g);
}

float noise(vec2 p) { return fract(52.9829189 * fract(dot(p, vec2(0.06711056, 0.00583715)))); }

// The scene has 8 bits, which an HDR display shows as bands in dark skies and fog. Where four points around the pixel are all within
// 1.5 steps of it, there is only a gradient: take their average. Anything with detail stays as it is.
vec3 deband(vec3 c) {
    float a = 6.2831853 * noise(gl_FragCoord.xy), r = mix(4.0, 16.0, noise(gl_FragCoord.yx + 37.0));
    vec2 d = vec2(cos(a), sin(a)) * r / vec2(textureSize(u_scene, 0)), e = vec2(-d.y, d.x) * vec2(textureSize(u_scene, 0).yx) / vec2(textureSize(u_scene, 0));
    vec3 t0 = texture(u_scene, v_uv + d).rgb, t1 = texture(u_scene, v_uv - d).rgb, t2 = texture(u_scene, v_uv + e).rgb, t3 = texture(u_scene, v_uv - e).rgb;
    vec3 far = max(max(abs(t0 - c), abs(t1 - c)), max(abs(t2 - c), abs(t3 - c)));
    return mix(c, 0.25 * (t0 + t1 + t2 + t3), step(far, vec3(1.5 / 255.0)));
}

void main() {
    vec3 c = texture(u_comp, v_uv).rgb;
    vec3 sc = texture(u_scene, v_uv).rgb;
    // Pixels the overlays changed (HUD, menus, dialogs) stay at SDR level; only the 3D picture is expanded.
    const bool scene_px = max(abs(c.r - sc.r), max(abs(c.g - sc.g), abs(c.b - sc.b))) < (2.5 / 255.0);
    float raw = c.g;
    if (u_deband != 0 && u_enc != 0 && scene_px) c = deband(c);
    // Grade, in display (gamma) space.
    c = clamp((c - 0.5) * u_contrast + 0.5, 0.0, 1.0);
    c = pow(c, vec3(1.0 / u_bright));
    float l = dot(c, vec3(0.299, 0.587, 0.114));
    c = clamp(mix(vec3(l), c, u_sat), 0.0, 1.0);
    if (u_enc == 0) { o_color = vec4(c, 1.0); return; }
    // HDR. The picture is the SDR one at paper white; only the light of the effects changes it (lift).
    vec3 lin = srgb_to_lin(c);
    vec3 gain = vec3(1.0);
    vec2 g_uv = (v_uv - u_grect.xy) / max(u_grect.zw, vec2(1e-6));
    if (scene_px && u_boost > 0.0 && u_grect.z > 0.0 && all(greaterThanEqual(g_uv, vec2(0.0))) && all(lessThanEqual(g_uv, vec2(1.0))))
        gain = lift(lin, max(sc.r, max(sc.g, sc.b)), texture(u_glow, g_uv).rgb);
    vec2 t_uv = (v_uv - u_test.xy) / max(u_test.zw, vec2(1e-6));
    if (u_test.z > 0.0 && all(greaterThanEqual(t_uv, vec2(0.0))) && all(lessThanEqual(t_uv, vec2(1.0)))) {
        gain = test_picture(t_uv, c);
        lin = srgb_to_lin(c);
    }
    if (u_enc == 3) {   // the panel is at full brightness: scale the picture down to the user's level. A pure power keeps its tones.
        c *= pow(min(u_panel * gain, 1.0), vec3(1.0 / 2.2));
        float n = noise(gl_FragCoord.xy) - 0.5;   // hides steps in dark gradients
        o_color = vec4(clamp(c + n / 1023.0, 0.0, 1.0), 1.0);
        return;
    }
    // Colour: a wide-gamut panel shows plain sRGB colour dull next to its own SDR mode (the compositor stretches SDR colour to the
    // panel gamut, but not HDR content). u_gamut stretches the picture the same way, treating the PSP's RGB as Display-P3 by that amount.
    // Matrices are written column by column. scRGB (enc 1) takes BT.709 primaries and may go negative; HDR10 (enc 2) takes BT.2020.
    const mat3 p3_to_709 = mat3(1.2249401, -0.0420569, -0.0196376,  -0.2249404, 1.0420571, -0.0786361,  0.0, 0.0, 1.0982735);
    const mat3 p3_to_2020 = mat3(0.7538330, 0.0457438, -0.0012110,  0.1985970, 0.9417770, 0.0176042,  0.0475700, 0.0124792, 0.9836070);
    const mat3 srgb_to_2020 = mat3(0.6274040, 0.0690970, 0.0163916,  0.3292820, 0.9195400, 0.0880132,  0.0433136, 0.0113612, 0.8955950);
    if (u_enc == 1) lin = mix(lin, p3_to_709 * lin, u_gamut);
    else lin = mix(srgb_to_2020 * lin, p3_to_2020 * lin, u_gamut);
    vec3 nits = lin * u_paper * gain;
    if (u_enc == 1) o_color = vec4(nits / u_scrgb_nits, 1.0);   // scRGB: 1.0 = 80 nits (Android: 1.0 = SDR white, so paper white is the system's)
    else o_color = vec4(pq_encode(nits) + (noise(gl_FragCoord.xy) - 0.5) / 1023.0, 1.0);
    if (u_deband == 2) o_color.a = srgb_to_lin(vec3(raw)).g * gain.g * u_paper / u_scrgb_nits;
}
