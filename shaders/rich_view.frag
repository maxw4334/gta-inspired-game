#version 450
#extension GL_GOOGLE_include_directive : require
#define RICH 1
#include "common.glsl"
#include "rich_post.glsl"
// Debug (BK_VIEW): 1 motion, 2 directions, 3 roughness and kind, 4 how strong a mirror, 5 raw reflections, 6 how sure they are, 7 settled reflections, 8 bounced light, 9 the colour it falls on
layout(set = 1, binding = 23) uniform sampler2D baseImage;
layout(set = 1, binding = 26) uniform sampler2D lightNow;
layout(location = 0) out vec4 outColor;
void main() {
    ivec2 p = ivec2(gl_FragCoord.xy), q = ivec2(gl_FragCoord.xy / pc.size.z); int k = int(pc.more.x + 0.5); vec3 c = vec3(0.0);
    vec4 s = texelFetch(surfaceImage, p, 0);
    if (k == 1) c = vec3(texelFetch(motionImage, p, 0).xy * g.frame.xy * 0.05 + 0.5, 0.5);
    else if (k == 2) c = unpackDir(s.xy) * 0.5 + 0.5;
    else if (k == 3) c = vec3(s.z, s.a, 0.0);
    else if (k == 4) c = vec3(texelFetch(mirrorImage, p, 0).a);
    else if (k == 5) { vec4 t = texelFetch(tracedImage, q, 0); c = t.rgb * t.a; }
    else if (k == 6) { float a = texelFetch(tracedNow, q, 0).a; c = vec3(1.0 - a, a, 0.0) * step(0.012, texelFetch(mirrorImage, p, 0).a); }
    else if (k == 7) c = texelFetch(tracedNow, q, 0).rgb;
    else if (k == 8) c = texelFetch(lightNow, ivec2(gl_FragCoord.xy * 0.5), 0).rgb;
    else if (k == 9) c = texelFetch(baseImage, p, 0).rgb;
    outColor = vec4(c / max(pc.more.y, 0.01), 1.0);
}
