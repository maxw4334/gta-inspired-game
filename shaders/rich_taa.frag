#version 450
#extension GL_GOOGLE_include_directive : require
// Temporal anti-aliasing. Every frame is drawn a fraction of a pixel off from the last; here it is laid over what the frames before
// it have shown, moved to where things are now. That also makes a full-sized picture out of smaller ones.
// The inputs (colour, depth, motion, jitter, how fresh) are laid out as an upscaler such as DLSS wants them, so one can take this pass's place.
layout(set = 1, binding = 0) uniform sampler2D sceneImage;
layout(set = 1, binding = 1) uniform sampler2D depthImage;
layout(set = 1, binding = 2) uniform sampler2D motionImage;
layout(set = 1, binding = 5) uniform sampler2D beforeImage;
layout(set = 1, binding = 6) uniform sampler2D freshImage;
// size: xy pixels drawn, zw pixels made; how: xy this frame's offset in drawn pixels, z exposure, w 1: there is something to build on
layout(push_constant) uniform PC { vec4 size; vec4 how; } pc;
layout(location = 0) in vec2 vUV;
layout(location = 0) out vec4 outColor; // a: how many frames went into this pixel

// Blended in a space where a lamp doesn't outweigh everything around it.
vec3 press(vec3 c) { c = clamp(c, 0.0, 6.0e4) * pc.how.z; return c / (1.0 + max(c.r, max(c.g, c.b))); }
vec3 release(vec3 c) { return max(c, 0.0) / max(1.0 - max(c.r, max(c.g, c.b)), 2.0e-4) / pc.how.z; }
vec3 toYCC(vec3 c) { return vec3(dot(c, vec3(0.25, 0.5, 0.25)), 0.5 * (c.r - c.b), dot(c, vec3(-0.25, 0.5, -0.25))); }
vec3 toRGB(vec3 c) { float t = c.x - c.z; return vec3(t + c.y, c.x + c.z, t - c.y); }

// The old picture through a sharp filter (Catmull-Rom in five looks), or it would blur a little more with every frame.
vec4 sharpRead(vec2 uv, vec2 size) {
    vec2 at = uv * size, mid = floor(at - 0.5) + 0.5, f = at - mid;
    vec2 w0 = f * (-0.5 + f * (1.0 - 0.5 * f)), w1 = 1.0 + f * f * (-2.5 + 1.5 * f), w2 = f * (0.5 + f * (2.0 - 1.5 * f)), w3 = f * f * (-0.5 + 0.5 * f);
    vec2 w12 = w1 + w2, p0 = (mid - 1.0) / size, p3 = (mid + 2.0) / size, p12 = (mid + w2 / w12) / size;
    vec4 c = vec4(0.0); float s = 0.0, w;
#define LOOK(x, y, k) w = k; { vec4 t = textureLod(beforeImage, vec2(x, y), 0.0); c += vec4(press(t.rgb), t.a) * w; s += w; }
    LOOK(p12.x, p0.y, w12.x * w0.y) LOOK(p0.x, p12.y, w0.x * w12.y) LOOK(p12.x, p12.y, w12.x * w12.y) LOOK(p3.x, p12.y, w3.x * w12.y) LOOK(p12.x, p3.y, w12.x * w3.y)
    return vec4(max(c.rgb / s, 0.0), textureLod(beforeImage, uv, 0.0).a);
}

void main() {
    vec2 drawn = pc.size.xy, made = pc.size.zw;
    vec2 at = vUV * drawn + pc.how.xy;     // where in the drawn picture this spot came out
    ivec2 mid = ivec2(floor(at)), last = ivec2(drawn) - 1;
    float up = clamp(made.x / drawn.x, 1.0, 2.0);
    vec3 sum = vec3(0.0), m1 = vec3(0.0), m2 = vec3(0.0), lo = vec3(1e9), hi = vec3(-1e9); float weight = 0.0, best = 0.0, nearest = -1.0; ivec2 front = clamp(mid, ivec2(0), last);
    for (int y = -1; y <= 1; y++) for (int x = -1; x <= 1; x++) {
        ivec2 p = clamp(mid + ivec2(x, y), ivec2(0), last);
        vec3 c = toYCC(press(texelFetch(sceneImage, p, 0).rgb));
        vec2 d = (vec2(mid + ivec2(x, y)) + 0.5 - at) * up; float w = exp(-2.2 * dot(d, d));
        sum += c * w; weight += w; best = max(best, w);
        m1 += c; m2 += c * c; lo = min(lo, c); hi = max(hi, c);
        float z = texelFetch(depthImage, p, 0).r; if (z > nearest) { nearest = z; front = p; } // edges move with whatever is in front
    }
    vec3 now = weight > 1e-4 ? sum / weight : toYCC(press(texelFetch(sceneImage, clamp(mid, ivec2(0), last), 0).rgb));
    now = clamp(now, lo, hi);
    vec2 motion = texelFetch(motionImage, front, 0).xy, from = vUV - motion;
    if (pc.how.w < 0.5 || any(lessThan(from, vec2(0.0))) || any(greaterThan(from, vec2(1.0)))) { outColor = vec4(release(toRGB(now)), 1.0); return; }

    vec4 old = sharpRead(from, vec2(textureSize(beforeImage, 0)));
    float n = min(old.a, 32.0), speed = length(motion * made);
    // What can't have come from around here has been uncovered or has changed: pulled in to what is seen there now.
    m1 /= 9.0; vec3 dev = sqrt(max(m2 / 9.0 - m1 * m1, 0.0));
    float loose = mix(1.6, 1.0, clamp(speed * 0.15, 0.0, 1.0));
    vec3 a = max(lo, m1 - dev * loose), b = min(hi, m1 + dev * loose), h = toYCC(old.rgb);
    vec3 centre = 0.5 * (a + b), half_ = 0.5 * (b - a) + 1e-4, off = h - centre, far_ = abs(off / half_);
    float out_ = max(far_.x, max(far_.y, far_.z));
    if (out_ > 1.0) { h = centre + off / out_; n = mix(n, min(n, 5.0), clamp((out_ - 1.0) * 0.35, 0.0, 1.0)); }
    float fresh = texelFetch(freshImage, clamp(mid, ivec2(0), last), 0).r;
    n = min(n, mix(22.0, 8.0, clamp(speed / 24.0, 0.0, 1.0)));
    float k = 1.0 / (n + 1.0);
    if (up > 1.01) k *= clamp(best * 1.4 + 0.1, 0.0, 1.0); // no drawn pixel near this one this time
    k = max(k, clamp(fresh, 0.0, 1.0) * 0.75);
    outColor = vec4(release(toRGB(mix(h, now, k))), n + 1.0);
}
