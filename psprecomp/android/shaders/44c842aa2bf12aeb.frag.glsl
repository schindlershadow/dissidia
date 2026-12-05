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

float rcpLo(float a) { return uintBitsToFloat(0x7ef07ebbu - floatBitsToUint(a)); }
float rsqLo(float a) { return uintBitsToFloat(0x5f347d74u - (floatBitsToUint(a) >> 1u)); }
void easuTap(inout vec3 aC, inout float aW, vec2 off, vec2 dir, vec2 len, float lob, float clp, vec3 c) {
    vec2 v = vec2(off.x * dir.x + off.y * dir.y, off.x * -dir.y + off.y * dir.x);
    v *= len;
    float d2 = min(v.x * v.x + v.y * v.y, clp);
    float wB = 2.0 / 5.0 * d2 - 1.0;
    float wA = lob * d2 - 1.0;
    wB *= wB; wA *= wA;
    wB = 25.0 / 16.0 * wB - (25.0 / 16.0 - 1.0);
    float w = wB * wA;
    aC += c * w; aW += w;
}
void easuSet(inout vec2 dir, inout float len, vec2 pp, bool biS, bool biT, bool biU, bool biV, float lA, float lB, float lC, float lD, float lE) {
    float w = 0.0;
    if (biS) w = (1.0 - pp.x) * (1.0 - pp.y);
    if (biT) w = pp.x * (1.0 - pp.y);
    if (biU) w = (1.0 - pp.x) * pp.y;
    if (biV) w = pp.x * pp.y;
    float dc = lD - lC, cb = lC - lB;
    float lenX = rcpLo(max(abs(dc), abs(cb)));
    float dirX = lD - lB;
    dir.x += dirX * w;
    lenX = clamp(abs(dirX) * lenX, 0.0, 1.0);
    len += lenX * lenX * w;
    float ec = lE - lC, ca = lC - lA;
    float lenY = rcpLo(max(abs(ec), abs(ca)));
    float dirY = lE - lA;
    dir.y += dirY * w;
    lenY = clamp(abs(dirY) * lenY, 0.0, 1.0);
    len += lenY * lenY * w;
}
void main() {
    vec2 ip = floor(gl_FragCoord.xy - u_org);
    vec2 pp = ip * u_ratio + (0.5 * u_ratio - 0.5);
    vec2 fp = floor(pp);
    pp -= fp;
    ivec2 F = ivec2(fp);
    //       b c
    //   e f g h
    //   i j k l
    //       n o
    vec3 cb = ld(F + ivec2(0, -1)), cc = ld(F + ivec2(1, -1));
    vec3 ce = ld(F + ivec2(-1, 0)), cf = ld(F), cg = ld(F + ivec2(1, 0)), ch = ld(F + ivec2(2, 0));
    vec3 ci = ld(F + ivec2(-1, 1)), cj = ld(F + ivec2(0, 1)), ck = ld(F + ivec2(1, 1)), cl = ld(F + ivec2(2, 1));
    vec3 cn = ld(F + ivec2(0, 2)), co = ld(F + ivec2(1, 2));
    float bL = lum2(cb), cL = lum2(cc), eL = lum2(ce), fL = lum2(cf), gL = lum2(cg), hL = lum2(ch);
    float iL = lum2(ci), jL = lum2(cj), kL = lum2(ck), lL = lum2(cl), nL = lum2(cn), oL = lum2(co);
    vec2 dir = vec2(0.0);
    float len = 0.0;
    easuSet(dir, len, pp, true, false, false, false, bL, eL, fL, gL, jL);
    easuSet(dir, len, pp, false, true, false, false, cL, fL, gL, hL, kL);
    easuSet(dir, len, pp, false, false, true, false, fL, iL, jL, kL, nL);
    easuSet(dir, len, pp, false, false, false, true, gL, jL, kL, lL, oL);
    vec2 dir2 = dir * dir;
    float dirR = dir2.x + dir2.y;
    bool zro = dirR < 1.0 / 32768.0;
    dirR = rsqLo(dirR);
    dirR = zro ? 1.0 : dirR;
    dir.x = zro ? 1.0 : dir.x;
    dir *= vec2(dirR);
    len = len * 0.5;
    len *= len;
    float stretch = (dir.x * dir.x + dir.y * dir.y) * rcpLo(max(abs(dir.x), abs(dir.y)));
    vec2 len2 = vec2(1.0 + (stretch - 1.0) * len, 1.0 - 0.5 * len);
    float lob = 0.5 + ((1.0 / 4.0 - 0.04) - 0.5) * len;
    float clp = rcpLo(lob);
    vec3 min4 = min(min(cf, min(cg, cj)), ck);
    vec3 max4 = max(max(cf, max(cg, cj)), ck);
    vec3 aC = vec3(0.0);
    float aW = 0.0;
    easuTap(aC, aW, vec2( 0.0, -1.0) - pp, dir, len2, lob, clp, cb);
    easuTap(aC, aW, vec2( 1.0, -1.0) - pp, dir, len2, lob, clp, cc);
    easuTap(aC, aW, vec2(-1.0,  1.0) - pp, dir, len2, lob, clp, ci);
    easuTap(aC, aW, vec2( 0.0,  1.0) - pp, dir, len2, lob, clp, cj);
    easuTap(aC, aW, vec2( 0.0,  0.0) - pp, dir, len2, lob, clp, cf);
    easuTap(aC, aW, vec2(-1.0,  0.0) - pp, dir, len2, lob, clp, ce);
    easuTap(aC, aW, vec2( 1.0,  1.0) - pp, dir, len2, lob, clp, ck);
    easuTap(aC, aW, vec2( 2.0,  1.0) - pp, dir, len2, lob, clp, cl);
    easuTap(aC, aW, vec2( 2.0,  0.0) - pp, dir, len2, lob, clp, ch);
    easuTap(aC, aW, vec2( 1.0,  0.0) - pp, dir, len2, lob, clp, cg);
    easuTap(aC, aW, vec2( 1.0,  2.0) - pp, dir, len2, lob, clp, co);
    easuTap(aC, aW, vec2( 0.0,  2.0) - pp, dir, len2, lob, clp, cn);
    o_color = vec4(min(max4, max(min4, aC / aW)), 1.0);
}
