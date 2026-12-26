// Second and third step of the glow: blur along x, then along y (the including shader says which).
layout(set = 0, binding = SOURCE) uniform sampler2D source;
layout(push_constant) uniform PC { vec4 params; vec4 area; } pc;
layout(location = 0) in vec2 vUV;
layout(location = 0) out vec4 outColor;
vec3 at(vec2 uv) { uv = clamp(uv, vec2(0.0), pc.area.zw); return texture(source, uv).rgb; }
void main() { // a bell curve, params.y wide; each tap falls between two texels and reads both
    vec2 d = AXIS / vec2(textureSize(source, 0)), uv = vUV * pc.area.xy;
    float k = -0.5 / (pc.params.y * pc.params.y), sum = 1.0;
    vec3 c = at(uv);
    for (int i = 0; i < int(pc.params.x); i++) {
        float a = float(i * 2 + 1), wa = exp(k * a * a), wb = exp(k * (a + 1.0) * (a + 1.0)), w = wa + wb;
        vec2 o = d * (a + wb / w);
        c += (at(uv + o) + at(uv - o)) * w; sum += 2.0 * w;
    }
    outColor = vec4(c / sum, 1.0);
}
