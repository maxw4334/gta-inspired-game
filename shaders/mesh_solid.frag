#version 450
#extension GL_GOOGLE_include_directive : require
#define SOLID 1
layout(early_fragment_tests) in;
#include "common.glsl"
#include "mesh_body.glsl"
