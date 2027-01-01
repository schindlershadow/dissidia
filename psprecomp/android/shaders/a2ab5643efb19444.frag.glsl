#version 450
layout(std140, set = 2, binding = 0) uniform P { mat4 cur[2]; mat4 prev[2]; mat4 back[2]; vec4 k; vec4 range; } p;
layout(set = 1, binding = 0) uniform sampler2D depth;
layout(location = 0) in vec2 at;
layout(location = 0) out vec4 o;
void main() {
    ivec2 n = textureSize(depth, 0); float z = texelFetch(depth, clamp(ivec2(vec2(at.x, 1.0 - at.y) * vec2(n)), ivec2(0), n - 1), 0).r;
    z = clamp((z - p.range.x) / (p.range.y - p.range.x), 0.0, 1.0);
    int e = at.x < 0.5 ? 0 : 1; vec3 now = vec3(fract(at.x * 2.0) * 2.0 - 1.0, 1.0 - 2.0 * at.y, 2.0 * z - 1.0); vec4 q = p.back[e] * vec4(now, 1.0);
    vec3 m = q.w > 0.0 ? now - q.xyz / q.w : vec3(0.0); o = vec4(m.xy * p.range.zw, 0.5 * m.z, 0.0); gl_FragDepth = z;
}
