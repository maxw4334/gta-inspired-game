#version 450
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
layout(location = 0) in vec2 vNdc;
layout(location = 0) out vec4 outColor;
void main() {
    vec4 a = g.invViewProj * vec4(vNdc, 0.5, 1.0);
    vec3 dir = normalize(a.xyz / a.w);
    vec3 col = skyColor(dir, true);
    // Soft procedural clouds
    if (dir.y > 0.0) {
        vec2 cp = dir.xz / (dir.y + 0.08) * 0.9 + vec2(g.camPos.w * 0.004, 0.0);
        float c = noise2(cp * 1.5) * 0.55 + noise2(cp * 3.7) * 0.3 + noise2(cp * 8.0) * 0.15;
        float cover = 0.55 - g.skyZenith.w * 0.35;
        float cloud = smoothstep(cover, cover + 0.25, c) * smoothstep(0.0, 0.25, dir.y);
        vec3 cloudLit = g.sunColor.rgb * 0.35 * g.sunDir.w + g.ambientSky.rgb * 1.2 + g.fogColor.rgb * 0.3;
        col = mix(col, cloudLit, cloud * 0.85);
    }
    outColor = vec4(col, 1.0);
}
