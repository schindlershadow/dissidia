#version 450
layout(std140, set = 2, binding = 0) uniform P { mat4 cur[2]; mat4 prev[2]; mat4 back[2]; vec4 k; vec4 range; } p;
layout(location = 0) in vec4 now;
layout(location = 1) in vec4 was;
layout(location = 0) out vec4 o;
void main() { vec3 m = was.w > 0.01 ? now.xyz / now.w - was.xyz / was.w : vec3(0.0); o = vec4(m.xy * p.range.zw, 0.5 * m.z, 0.0); }
