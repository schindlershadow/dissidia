#version 450
layout(std140, set = 0, binding = 0) uniform PspUniforms {
    vec2 u_isize;
    vec2 u_ratio;
    vec2 u_org;
    float u_rcas;
};





layout(set = 1, binding = 0) uniform sampler2D u_tex;




layout(location = 0) out vec4 o_color;
vec3 ld(ivec2 p) { return max(texelFetch(u_tex, clamp(p, ivec2(0), ivec2(u_isize) - ivec2(1)), 0).rgb, vec3(0.0)); }
float lum2(vec3 c) { return c.b * 0.5 + (c.r * 0.5 + c.g); }

float rcpMed(float a) { float b = uintBitsToFloat(0x7ef19fffu - floatBitsToUint(a)); return b * (-b * a + 2.0); }
void main() {
    ivec2 sp = ivec2(floor(gl_FragCoord.xy - u_org));
    vec3 b = ld(sp + ivec2(0, -1)), d = ld(sp + ivec2(-1, 0)), e = ld(sp), f = ld(sp + ivec2(1, 0)), h = ld(sp + ivec2(0, 1));
    float bL = lum2(b), dL = lum2(d), eL = lum2(e), fL = lum2(f), hL = lum2(h);
    vec3 mn4 = min(min(b, min(d, f)), h);
    vec3 mx4 = max(max(b, max(d, f)), h);
    vec2 peakC = vec2(1.0, -4.0);
    vec3 hitMin = min(mn4, e) * (vec3(rcpMed(4.0 * mx4.r), rcpMed(4.0 * mx4.g), rcpMed(4.0 * mx4.b)));
    vec3 hitMax = (peakC.x - max(mx4, e)) * vec3(rcpMed(4.0 * mn4.r + peakC.y), rcpMed(4.0 * mn4.g + peakC.y), rcpMed(4.0 * mn4.b + peakC.y));
    vec3 lobeV = max(-hitMin, hitMax);
    float lobe = max(-0.1875, min(max(lobeV.r, max(lobeV.g, lobeV.b)), 0.0)) * u_rcas;   // FSR_RCAS_LIMIT = 0.25 - 1/16
    float rcpL = rcpMed(4.0 * lobe + 1.0);
    o_color = vec4((lobe * (b + d + h + f) + e) * rcpL, 1.0);
}
