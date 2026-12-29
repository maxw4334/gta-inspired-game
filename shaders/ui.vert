#version 450
layout(location = 0) in vec2 inPos;   // pixels
layout(location = 1) in vec2 inUV;    // shape coords -1..1 (for circles/rings)
layout(location = 2) in vec2 inTex;   // texture coords (map modes)
layout(location = 3) in vec4 inColor;
layout(location = 4) in uvec4 inMode; // x: 0 solid, 1 circle, 2 ring, 3 map texture masked to circle, 4 map texture
layout(push_constant) uniform PC { vec4 screen; vec4 turn; } pc; // xy = 2/size; turn: the panel's rotation (columns)
layout(location = 0) out vec2 vUV;
layout(location = 1) out vec2 vTex;
layout(location = 2) out vec4 vColor;
layout(location = 3) flat out uvec4 vMode;
void main() {
    vUV = inUV; vTex = inTex; vColor = inColor; vMode = inMode;
    gl_Position = vec4(mat2(pc.turn.xy, pc.turn.zw) * (inPos * pc.screen.xy - 1.0), 0.0, 1.0);
}
