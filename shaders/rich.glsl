// What desktops write beside the colour of the world, for the passes that come after it (temporal anti-aliasing, reflections, bounced light).
// Motion: how far this spot has moved over the picture since the last one, in shares of its size (now minus then), without the jitter.
#define motionOf(before) motionFrom(before, gl_FragCoord.xy)
vec2 motionFrom(vec4 before, vec2 pixel) {
    vec2 now = pixel * g.frame.zw * 2.0 - 1.0 - g.jitter.xy;
    return before.w > 0.001 ? clamp((now - before.xy / before.w) * 0.5, -2.0, 2.0) : vec2(0.0);
}
// A direction in two numbers.
vec2 packDir(vec3 n) {
    n /= abs(n.x) + abs(n.y) + abs(n.z);
    vec2 p = n.y >= 0.0 ? n.xz : (1.0 - abs(n.zx)) * vec2(n.x >= 0.0 ? 1.0 : -1.0, n.z >= 0.0 ? 1.0 : -1.0);
    return p * 0.5 + 0.5;
}
vec3 unpackDir(vec2 e) {
    e = e * 2.0 - 1.0; vec3 n = vec3(e.x, 1.0 - abs(e.x) - abs(e.y), e.y); float t = max(-n.y, 0.0);
    n.x += n.x >= 0.0 ? -t : t; n.z += n.z >= 0.0 ? -t : t;
    return normalize(n);
}
// Last number of the surface image: what kind of thing is there.
const float KIND_NONE = 0.0, KIND_STILL = 1.0 / 3.0, KIND_MOVES = 2.0 / 3.0, KIND_WATER = 1.0;
