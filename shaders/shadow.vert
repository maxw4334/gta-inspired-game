#version 450
layout(location = 0) in vec3 inPos;
layout(location = 5) in vec4 iRow0;
layout(location = 6) in vec4 iRow1;
layout(location = 7) in vec4 iRow2;
layout(push_constant) uniform PC { mat4 lightMat; } pc;
void main() {
    vec4 p = vec4(inPos, 1.0);
    vec3 rel = vec3(dot(iRow0, p), dot(iRow1, p), dot(iRow2, p));
    gl_Position = pc.lightMat * vec4(rel, 1.0);
}
