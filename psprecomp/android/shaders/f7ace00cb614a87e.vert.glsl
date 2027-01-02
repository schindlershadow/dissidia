#version 450
layout(std140, set = 0, binding = 0) uniform PspUniforms {
    float psp_unused_;
};

void ge_gl_main(){ gl_Position = vec4((gl_VertexIndex & 1) * 4 - 1, (gl_VertexIndex & 2) * 2 - 1, 0, 1); }

void main() {
    ge_gl_main();
    gl_Position.z = (gl_Position.z + gl_Position.w) * 0.5;
}
