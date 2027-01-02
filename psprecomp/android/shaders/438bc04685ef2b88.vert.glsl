#version 450
layout(std140, set = 2, binding = 0) uniform P { mat4 cur[2]; mat4 prev[2]; mat4 back[2]; vec4 k; vec4 range; } p;
layout(std140, set = 0, binding = 0) uniform D { mat4 w[2]; mat4 b[16]; ivec4 skin; } d;
layout(location = 0) in vec4 a;
layout(location = 4) in vec4 w0;
layout(location = 5) in vec4 w1;
layout(location = 0) out vec4 now;
layout(location = 1) out vec4 was;
vec4 at(float t) {
    vec3 s = a.xyz;
    if (d.skin.x > 0) {
        s = vec3(0.0);
        for (int i = 0; i < d.skin.x; i++) { float w = i < 4 ? w0[i] : w1[i - 4]; if (w != 0.0) s += w * ((d.b[i] + (d.b[i + 8] - d.b[i]) * t) * vec4(a.xyz, 1.0)).xyz; }
    }
    return vec4(((d.w[0] + (d.w[1] - d.w[0]) * t) * vec4(s, 1.0)).xyz, 1.0);
}
void main() {
    int e = gl_InstanceIndex; float side = e == 0 ? -1.0 : 1.0;
    now = p.cur[e] * at(p.k.x); was = p.prev[e] * at(p.k.y);
    float z = now.z + p.k[2 + e];
    gl_ClipDistance[0] = now.w + side * now.x;
    gl_Position = vec4(0.5 * (now.x + side * now.w), -now.y, 0.5 * (z + now.w), now.w);
}
