#version 450
// The last full-screen pass: like post.vert, turned to match how the panel is mounted.
layout(push_constant) uniform PC { layout(offset = 32) vec4 turn; } pc;
layout(location = 0) out vec2 vUV;
void main() {
    vec2 p = vec2((gl_VertexIndex << 1) & 2, gl_VertexIndex & 2);
    vUV = p;
    gl_Position = vec4(mat2(pc.turn.xy, pc.turn.zw) * (p * 2.0 - 1.0), 0.0, 1.0);
}
