#version 450
// The last full-screen pass: like post.vert, turned to match how the panel is mounted.
layout(set = 0, binding = 3) uniform sampler2D hdrImage;
layout(push_constant) uniform PC { layout(offset = 16) vec4 area; vec4 turn; vec4 screen; vec4 sun; } pc; // sun: where in the picture, how strong, width over height
layout(location = 0) out vec2 vUV;
layout(location = 1) flat out float vSun; // how much of the sun is in plain sight
void main() {
    vec2 p = vec2((gl_VertexIndex << 1) & 2, gl_VertexIndex & 2);
    vUV = p;
    gl_Position = vec4(mat2(pc.turn.xy, pc.turn.zw) * (p * 2.0 - 1.0), 0.0, 1.0);
    vSun = 0.0;
    if (pc.sun.z > 0.0) {
        for (int i = 0; i < 9; i++) {
            float a = float(i) * 0.785398; vec2 o = i == 8 ? vec2(0.0) : vec2(cos(a) / pc.sun.w, sin(a)) * 0.014;
            vec2 q = pc.sun.xy + o; if (any(lessThan(q, vec2(0.0))) || any(greaterThan(q, vec2(1.0)))) continue;
            vec3 c = textureLod(hdrImage, min(q * pc.area.xy, pc.area.zw), 0.0).rgb; vSun += clamp((max(c.r, max(c.g, c.b)) - 5.0) / 14.0, 0.0, 1.0) / 9.0;
        }
        vSun *= pc.sun.z;
    }
}
