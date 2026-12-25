#version 450
#extension GL_GOOGLE_include_directive : require
#include "skin.glsl"
layout(location = 0) in vec3 inPos;
layout(location = 3) in uvec4 inJoints;
layout(location = 4) in vec4 inWeights;
layout(location = 6) in uint inSkin;
layout(push_constant) uniform PC { mat4 lightMat; } pc;
void main() {
    vec4 a, b, c, p = vec4(inPos, 1.0);
    skinMatrix(inSkin, inJoints, inWeights, a, b, c);
    gl_Position = pc.lightMat * vec4(dot(a, p), dot(b, p), dot(c, p), 1.0);
}
