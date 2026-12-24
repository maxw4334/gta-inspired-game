#version 450
// First step of the glow: the bright parts of the picture, at a quarter of its size.
layout(set = 0, binding = 3) uniform sampler2D hdrImage;
layout(push_constant) uniform PC { vec4 params; vec4 area; } pc; // area: used part of the image (xy), last texel centre (zw)
layout(location = 0) in vec2 vUV;
layout(location = 0) out vec4 outColor;
vec3 bright(vec2 uv) { return clamp(texture(hdrImage, min(uv, pc.area.zw)).rgb - 1.5, 0.0, 2.0); }
void main() {
    vec2 px = 1.0 / vec2(textureSize(hdrImage, 0)), uv = vUV * pc.area.xy;
    outColor = vec4(0.25 * (bright(uv - px) + bright(uv + px) + bright(uv + vec2(px.x, -px.y)) + bright(uv + vec2(-px.x, px.y))), 1.0);
}
