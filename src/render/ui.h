#pragma once
// Immediate-mode 2D drawing into the renderer's overlay vertex list (pixels, origin top-left).
#include "render/renderer.h"

namespace ui {
void begin(std::vector<UIVertex>* out, float screenW, float screenH, float scale);
float scale();
vec2 screen();
void rect(float x, float y, float w, float h, vec4 color);
void circle(float cx, float cy, float r, vec4 color);
void ring(float cx, float cy, float r, vec4 color);
// Text with the built-in vector font. size = pixel height of capitals. align: 0 left, 1 centre, 2 right.
float text(float x, float y, const char* s, float size, vec4 color, int align = 0, bool shadow = true);
float textWidth(const char* s, float size);
// Circular minimap: draws the map texture rotated around a world point.
void minimap(float cx, float cy, float r, vec2 centerUV, float uvRadius, float rotation, float alpha);
// Axis-aligned textured map quad.
void mapRect(float x, float y, float w, float h, vec2 uv0, vec2 uv1, float alpha);
// The map in a rectangle, turned about a point of it: at (ax, ay) lies centerUV, uvPerPixel says how much of the map a pixel is.
void mapTurned(float x, float y, float w, float h, float ax, float ay, vec2 centerUV, float uvPerPixel, float rotation, vec4 tint);
// A piece of a ring, angles clockwise from up.
void sector(vec2 c, float r0, float r1, float a0, float a1, vec4 color);
// Arbitrary triangle (for arrows).
void triangle(vec2 a, vec2 b, vec2 c, vec4 color);
}
