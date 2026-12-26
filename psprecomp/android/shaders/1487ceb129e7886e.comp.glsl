#version 460
#extension GL_EXT_ray_query : require
layout(local_size_x = 64) in;
layout(set = 0, binding = 0) uniform accelerationStructureEXT tlas;
layout(set = 0, binding = 1, std430) readonly buffer Pts { float p[]; } pts;
layout(set = 0, binding = 2, std430) writeonly buffer Out { uint o[]; } outb;
layout(push_constant) uniform PC { vec4 dir_maxd; float bias; uint n; } pc;
void main() {
    uint i = gl_GlobalInvocationID.x;
    if (i >= pc.n) return;
    vec3 o = vec3(pts.p[3u * i], pts.p[3u * i + 1u], pts.p[3u * i + 2u]);
    rayQueryEXT rq;
    rayQueryInitializeEXT(rq, tlas, gl_RayFlagsTerminateOnFirstHitEXT | gl_RayFlagsOpaqueEXT, 0xFF, o, pc.bias, pc.dir_maxd.xyz, pc.dir_maxd.w);
    while (rayQueryProceedEXT(rq)) {}
    outb.o[i] = rayQueryGetIntersectionTypeEXT(rq, true) != gl_RayQueryCommittedIntersectionNoneEXT ? 1u : 0u;
}
