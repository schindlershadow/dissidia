#version 450
layout(std140, set = 0, binding = 0) uniform PspUniforms {
    float psp_unused_;
};

layout(location = 0) out vec4 c; void main(){ float a = gl_FragCoord.x; for (int i = 0; i < 1000; i++) a = sin(a) + 1.0001; c = vec4(a); }
