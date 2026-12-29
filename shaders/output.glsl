// From display light (linear BT.709, 1.0 = paper white) to what the screen's format takes.
// screen: x 0 SDR, 1 HDR10, 2 scRGB; y paper white, z peak (nits)
vec3 pqEncode(vec3 nits) {
    vec3 y = pow(clamp(nits / 10000.0, 0.0, 1.0), vec3(0.1593017578125));
    return pow((0.8359375 + 18.8515625 * y) / (1.0 + 18.6875 * y), vec3(78.84375));
}
vec3 toScreen(vec3 c, vec4 screen) {
    if (screen.x < 0.5) return pow(clamp(c, 0.0, 1.0), vec3(1.0 / 2.2));
    c = min(max(c, 0.0) * screen.y, screen.z);
    if (screen.x > 1.5) return c / 80.0;
    return pqEncode(mat3(0.6274, 0.0691, 0.0164, 0.3293, 0.9195, 0.0880, 0.0433, 0.0114, 0.8956) * c);
}
