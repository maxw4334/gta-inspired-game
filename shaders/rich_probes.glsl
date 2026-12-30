// Bounced light: 32 x 8 x 32 probes stand round the camera, 6 m apart (5 m upwards). Each knows how much light arrives from which side:
// what a surface looking along each of the six axes would get (+x -x +y -y +z -z), one flat image each, x + 32 * height across, z down;
// in a of the first: frames so far, 0: the probe stands inside something.
const ivec3 PROBES = ivec3(32, 8, 32); const vec3 PROBE_GAP = vec3(6.0, 5.0, 6.0);
ivec2 probeTexel(ivec3 i) { return ivec2(i.x + PROBES.x * i.y, i.z); }
// What a wide open place gets, as the plain renderer has it: sky from above, the ground's light from below.
vec3 openLight(vec3 n) { return mix(g.ambientGround.rgb, g.ambientSky.rgb, n.y * 0.5 + 0.5); }
vec3 openRay(vec3 d) { return max(0.5 * (g.ambientSky.rgb + g.ambientGround.rgb) + 0.75 * (g.ambientSky.rgb - g.ambientGround.rgb) * d.y, vec3(0.0)); } // the same, by the ray
vec3 oldBounce(vec3 n) { return g.sunColor.rgb * g.sunDir.w * max(g.sunDir.y, 0.0) * vec3(0.074, 0.066, 0.055) * (1.0 - abs(n.y)); } // the estimate that stood in for bounces
// Direction n among the six: which image of each pair, and how much of it.
#define PROBE_READ(px, nx, py, ny, pz, nz, t, n) (texelFetch(px, t, 0).rgb * max(n.x, 0.0) * n.x + texelFetch(nx, t, 0).rgb * max(-n.x, 0.0) * -n.x + texelFetch(py, t, 0).rgb * max(n.y, 0.0) * n.y + texelFetch(ny, t, 0).rgb * max(-n.y, 0.0) * -n.y + texelFetch(pz, t, 0).rgb * max(n.z, 0.0) * n.z + texelFetch(nz, t, 0).rgb * max(-n.z, 0.0) * -n.z)
