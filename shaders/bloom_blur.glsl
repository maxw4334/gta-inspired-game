// Second and third step of the glow: blur along x, then along y (the including shader says which).
layout(set = 0, binding = SOURCE) uniform sampler2D source;
layout(push_constant) uniform PC { vec4 params; vec4 area; } pc;
layout(location = 0) in vec2 vUV;
layout(location = 0) out vec4 outColor;
vec3 at(vec2 uv) { uv = clamp(uv, vec2(0.0), pc.area.zw); return texture(source, uv).rgb; }
void main() {
    vec2 d = AXIS / vec2(textureSize(source, 0)) * pc.params.y, uv = vUV * pc.area.xy;
    vec3 c = at(uv) * 0.1964825501511404;
    c += (at(uv + d * 1.411764705882353) + at(uv - d * 1.411764705882353)) * 0.2969069646728344;
    c += (at(uv + d * 3.2941176470588234) + at(uv - d * 3.2941176470588234)) * 0.09447039785044732;
    c += (at(uv + d * 5.176470588235294) + at(uv - d * 5.176470588235294)) * 0.010381362401148057;
    outColor = vec4(c, 1.0);
}
