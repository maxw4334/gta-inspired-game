#version 450
#extension GL_GOOGLE_include_directive : require
layout(set = 0, binding = 4) uniform sampler2D mapImage;
layout(location = 0) in vec2 vUV;
layout(location = 1) in vec2 vTex;
layout(location = 2) in vec4 vColor;
layout(location = 3) flat in uvec4 vMode;
layout(push_constant) uniform PC { layout(offset = 32) vec4 screen; } pc;
layout(location = 0) out vec4 outColor;
#include "output.glsl"
void main() {
    vec4 c = vColor;
    uint m = vMode.x;
    if (m == 1u || m == 2u || m == 3u) {
        float r = length(vUV);
        float aa = max(fwidth(r) * 1.5, 0.001);
        float a = 1.0 - smoothstep(1.0 - aa, 1.0, r);
        if (m == 2u) a *= smoothstep(0.80 - aa, 0.80, r);
        c.a *= a;
    }
    if (m == 3u || m == 4u) c.rgb *= texture(mapImage, vTex).rgb;
    if (pc.screen.x > 0.5) c.rgb = toScreen(pow(c.rgb, vec3(2.2)), pc.screen);
    outColor = c;
}
