// What the desktop passes share: the images of the frame and how to read a place out of them.
layout(set = 1, binding = 0) uniform sampler2D sceneImage;
layout(set = 1, binding = 1) uniform sampler2D depthImage;
layout(set = 1, binding = 2) uniform sampler2D motionImage;
layout(set = 1, binding = 3) uniform sampler2D surfaceImage;
layout(set = 1, binding = 4) uniform sampler2D mirrorImage;
layout(set = 1, binding = 7) uniform sampler2D tracedImage;       // this frame's reflections, raw
layout(set = 1, binding = 8) uniform sampler2D tracedBefore;      // what they had come to by the last frame
layout(set = 1, binding = 9) uniform sampler2D tracedNow;         // and with this one laid over it
// size: xy pixels this pass makes, z how many drawn pixels go into one of them each way, w the near plane; how: x frame number, y steps, z share of the old image in use (x), w (y); more: free
layout(push_constant) uniform PC { vec4 size; vec4 how; vec4 more; } pc;
layout(location = 0) in vec2 vUV;

ivec2 lastPixel() { return ivec2(g.frame.xy) - 1; }
// Camera-relative place of a drawn pixel. z: as in the depth image (near plane / distance along the view).
vec3 placeOf(vec2 pixel, float z) { vec4 h = g.invViewProj * vec4(pixel * g.frame.zw * 2.0 - 1.0, z, 1.0); return h.xyz / h.w; }
vec3 onScreen(vec3 rel) { vec4 h = g.viewProj * vec4(rel, 1.0); return vec3((h.xy / h.w * 0.5 + 0.5) * g.frame.xy, h.z / h.w); }
float grain(vec2 p, float k) { p += 5.588238 * mod(k, 64.0); return fract(52.9829189 * fract(dot(p, vec2(0.06711056, 0.00583715)))); }
