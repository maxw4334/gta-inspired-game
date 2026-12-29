#version 450
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
#include "wind.glsl"
layout(location = 0) in vec3 inPos;
layout(location = 4) in uvec4 inParams;
layout(location = 5) in vec4 iRow0;
layout(location = 6) in vec4 iRow1;
layout(location = 7) in vec4 iRow2;
layout(push_constant) uniform PC { mat4 lightMat; } pc;
void main() {
    vec4 p = vec4(inPos, 1.0);
    vec3 rel = vec3(dot(iRow0, p), dot(iRow1, p), dot(iRow2, p));
    bool leaf = inParams.x == 7u && inParams.z != 2u;
    if (leaf || (inParams.x == 0u && inParams.z == 7u)) rel = windSway(rel, inPos, leaf);
    gl_Position = pc.lightMat * vec4(rel, 1.0);
}
