#version 450
layout(set = 0, binding = 4) uniform sampler2D mapImage;
layout(location = 0) in vec2 vUV;
layout(location = 1) in vec2 vTex;
layout(location = 2) in vec4 vColor;
layout(location = 3) flat in uvec4 vMode;
layout(location = 0) out vec4 outColor;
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
    outColor = c;
}
