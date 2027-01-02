#version 450
layout(std140, set = 2, binding = 0) uniform P { mat4 cur[2]; mat4 prev[2]; mat4 back[2]; vec4 k; vec4 range; } p;
layout(location = 0) out vec2 at;
void main() { at = vec2(gl_VertexIndex == 1 ? 2.0 : 0.0, gl_VertexIndex == 2 ? 2.0 : 0.0); gl_Position = vec4(at * 2.0 - 1.0, 0.0, 1.0); }
