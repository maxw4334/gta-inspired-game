// Rays through the triangles of the world, on graphics cards that can follow them (src/render/rays.cpp). Leaves, wires and people are not in there.
#extension GL_EXT_ray_query : require
#extension GL_EXT_buffer_reference : require
#extension GL_EXT_buffer_reference_uvec2 : require
layout(set = 1, binding = 28) uniform accelerationStructureEXT world_;
layout(buffer_reference, std430, buffer_reference_align = 4) readonly buffer Verts { uint v[]; }; // position 3, normal, colour, uv 2, params: eight words each
layout(buffer_reference, std430, buffer_reference_align = 4) readonly buffer Inds { uint i[]; };
struct Thing { uvec2 verts, inds; vec4 color, params; };
layout(set = 1, binding = 29, std430) readonly buffer Things { Thing things[]; };

bool blocked(vec3 from, vec3 dir, float near_, float far_) {
    rayQueryEXT q; rayQueryInitializeEXT(q, world_, gl_RayFlagsOpaqueEXT | gl_RayFlagsTerminateOnFirstHitEXT, 0xff, from, near_, dir, far_);
    rayQueryProceedEXT(q);
    return rayQueryGetIntersectionTypeEXT(q, true) != gl_RayQueryCommittedIntersectionNoneEXT;
}
struct Met { bool any; float t; vec3 n, col; vec2 uv; uvec4 mat; vec4 inst; };
Met follow(vec3 from, vec3 dir, float near_, float far_) {
    Met m; m.any = false; m.t = far_;
    rayQueryEXT q; rayQueryInitializeEXT(q, world_, gl_RayFlagsOpaqueEXT, 0xff, from, near_, dir, far_);
    while (rayQueryProceedEXT(q)) {}
    if (rayQueryGetIntersectionTypeEXT(q, true) == gl_RayQueryCommittedIntersectionNoneEXT) return m;
    Thing th = things[rayQueryGetIntersectionInstanceCustomIndexEXT(q, true)]; int p = rayQueryGetIntersectionPrimitiveIndexEXT(q, true) * 3;
    vec2 b = rayQueryGetIntersectionBarycentricsEXT(q, true); vec3 k = vec3(1.0 - b.x - b.y, b);
    Inds I = Inds(th.inds); Verts V = Verts(th.verts); vec3 n = vec3(0.0), c = vec3(0.0); vec2 uv = vec2(0.0);
    for (int j = 0; j < 3; j++) { uint a = I.i[p + j] * 8u; n += unpackSnorm4x8(V.v[a + 3u]).xyz * k[j]; c += pow(unpackUnorm4x8(V.v[a + 4u]).rgb, vec3(2.2)) * k[j]; uv += uintBitsToFloat(uvec2(V.v[a + 5u], V.v[a + 6u])) * k[j]; if (j == 0) { uint w = V.v[a + 7u]; m.mat = uvec4(w & 255u, w >> 8 & 255u, w >> 16 & 255u, w >> 24); } }
    m.any = true; m.t = rayQueryGetIntersectionTEXT(q, true); m.n = normalize(mat3(rayQueryGetIntersectionObjectToWorldEXT(q, true)) * n); if (dot(m.n, dir) > 0.0) m.n = -m.n;
    m.col = c * th.color.rgb; m.uv = uv; m.inst = th.params;
    return m;
}
