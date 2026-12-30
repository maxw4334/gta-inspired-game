#version 450
#extension GL_GOOGLE_include_directive : require
#define RICH 1
#include "common.glsl"
#include "rich_post.glsl"
layout(set = 1, binding = 23) uniform sampler2D baseImage;
layout(set = 1, binding = 26) uniform sampler2D lightNow;
// Adds the bounced light to the picture: the colour of the surface times the light that arrives.
layout(location = 0) out vec4 outColor;
void main() {
    ivec2 p = ivec2(gl_FragCoord.xy); vec4 base = texelFetch(baseImage, p, 0); if (base.a < 0.5) discard;
    float z = texelFetch(depthImage, p, 0).r, w = 0.0; vec3 n = unpackDir(texelFetch(surfaceImage, p, 0).xy), here = placeOf(vec2(p) + 0.5, z), sum = vec3(0.0); float dist = length(here);
    vec2 at = gl_FragCoord.xy / pc.size.z - 0.5; ivec2 c = ivec2(floor(at)); vec2 f = at - vec2(c);
    for (int i = 0; i < 4; i++) {
        ivec2 o = ivec2(i & 1, i >> 1), q = clamp(c + o, ivec2(0), ivec2(pc.size.xy) - 1), d = min(ivec2((vec2(q) + 0.5) * pc.size.z), lastPixel());
        vec4 l = texelFetch(lightNow, q, 0); if (l.a < 0.5) continue;
        float k = (o.x == 1 ? f.x : 1.0 - f.x) * (o.y == 1 ? f.y : 1.0 - f.y) + 1e-3; vec3 there = placeOf(vec2(d) + 0.5, texelFetch(depthImage, d, 0).r);
        k *= max(1e-3, 1.0 - abs(dot(there - here, n)) / (0.03 + 0.01 * dist)) * max(1e-3, dot(n, unpackDir(texelFetch(surfaceImage, d, 0).xy)) * 4.0 - 3.0);
        sum += l.rgb * k; w += k;
    }
    vec3 E = w > 0.0 ? sum / w : mix(g.ambientGround.rgb, g.ambientSky.rgb, n.y * 0.5 + 0.5);
    outColor = vec4(base.rgb * base.rgb * E * fogKeep(here), 0.0);
}
