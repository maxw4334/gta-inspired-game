#pragma once
#include "render/renderer.h"

// Time of day → sun/moon/sky lighting (single-scattering atmosphere evaluated on the CPU).
Lighting computeLighting(float hours, float clouds, float rain, float storm = 0.f);
