#pragma once
#include "render/renderer.h"

// What every shader knows about the frame: shaders/common.glsl.
struct GlobalsUBO {
    mat4 viewProj, invViewProj, shadowMat[2];
    vec4 camPos, sunDir, sunColor, ambientSky, ambientGround, fogColor, skyZenith, moonDir, headlightPos, headlightDir, params, worldInfo;
    vec4 wind, cloudInfo, strike, weatherInfo;
    vec4 pointLight, pointColor;
    vec4 interiorMin, interiorMax;
    vec4 spotPos, spotDir;
    vec4 weatherInfo2, tunnel, tunnelInfo;
    vec4 localInfo;
    mat4 localMat[TILE_COUNT];
    vec4 lampPos[MAX_LAMP_SHADOWS], lampInfo[MAX_LAMP_SHADOWS];
    vec4 carPos[MAX_CAR_LIGHTS], carDir[MAX_CAR_LIGHTS];
    vec4 glintPos[MAX_GLINTS], glintCol[MAX_GLINTS], shadeInfo, dome, domeWork;
    uint32_t shade[SHADE_CELLS * SHADE_CELLS];
    mat4 reproj, steady; vec4 frame, jitter, voxelAt, probeAt, probeShift; // desktops (shaders/rich.glsl)
};
