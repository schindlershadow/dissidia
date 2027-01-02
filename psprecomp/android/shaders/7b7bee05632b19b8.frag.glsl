#version 450
layout(set = 1, binding = 0) uniform sampler2D t;
layout(location = 0) out vec4 o;
void main() {
    vec4 c = texelFetch(t, ivec2(int(gl_FragCoord.x), textureSize(t, 0).y - 1 - int(gl_FragCoord.y)), 0);
    o = vec4(mix(c.rgb / 12.92, pow((c.rgb + 0.055) / 1.055, vec3(2.4)), step(vec3(0.04045), c.rgb)), c.a);
}
